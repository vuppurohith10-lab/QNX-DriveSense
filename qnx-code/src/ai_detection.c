#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "ai_detection.h"
#include "config.h"
#include "shared.h"
#include "sign_parser.h"
#include "timeutil.h"
#include "traffic_sign.h"

/* One producer writes one short, newline-terminated record per inference. */
static void accept_frame(char *record, uint64_t last_seen[SIGN_COUNT], uint64_t *newest)
{
    if (!isdigit((unsigned char)record[0])) return;
    errno = 0;
    char *payload;
    uint64_t captured = strtoull(record, &payload, 10);
    uint64_t now = now_us();
    if (errno || *payload != ' ' || !captured || captured > now || now - captured > SDV_AI_TIMEOUT_US) return;
    if (captured < *newest) return;
    payload++;
    bool accepted = false;
    if (strcmp(payload, "NONE") != 0)
    {
        TrafficSign sign;
        float confidence;
        if (!parse_detection(payload, &sign, &confidence)) return;
        if (confidence >= SDV_ML_CONF_MIN)
        {
            accepted = true;
            bool encounter = !last_seen[sign] ||
                (captured > last_seen[sign] && captured - last_seen[sign] > SDV_SIGN_ENCOUNTER_GAP_US);
            apply_traffic_sign(sign, confidence, encounter || sign == SIGN_PEDESTRIAN ||
                               sign == SIGN_NO_ENTRY || sign == SIGN_SPEED_LIMIT);
            last_seen[sign] = captured;
        }
    }
    bool same_frame = captured == *newest;
    *newest = captured;
    pthread_mutex_lock(&state_lock);
    if (!accepted && !(same_frame && vehicle.detected_sign != SIGN_NONE)) {
        vehicle.detected_sign = SIGN_NONE;
        vehicle.confidence = 0;
        snprintf(vehicle.sign, sizeof(vehicle.sign), "NONE");
        vehicle.sign_time = now;
    }
    if (captured > vehicle.frame_time) vehicle.frame_time = captured;
    pthread_mutex_unlock(&state_lock);
}

/* ---- latest.txt polling (same behaviour as the working single-file driver) ---- */
typedef struct { char line[512]; long offset; bool is_last; struct timespec mtime; } Detection;

static int read_last_detection(Detection *out)
{
    int fd = open(SDV_ML_PREVIEW_FILE, O_RDONLY | O_NONBLOCK);
    if (fd < 0) return -1;
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) { close(fd); return -1; }
    FILE *fp = fdopen(fd, "r");
    if (!fp) { close(fd); return -1; }
    memset(out, 0, sizeof(*out));
    out->mtime = st.st_mtim;
    char line[512];
    if (st.st_size > 4096 && fseek(fp, -4096L, SEEK_END) == 0)
        (void)fgets(line, sizeof(line), fp); /* skip partial first line */
    long position = ftell(fp);
    while (fgets(line, sizeof(line), fp))
    {
        bool blank = line[strspn(line, " \t\r\n")] == '\0';
        char upper[512];
        size_t i;
        for (i = 0; line[i]; i++) upper[i] = (char)toupper((unsigned char)line[i]);
        upper[i] = '\0';
        if (strstr(upper, "CONF")) {
            snprintf(out->line, sizeof(out->line), "%s", line);
            out->offset = position;
            out->is_last = true;
        } else if (!blank) out->is_last = false;
        position = ftell(fp);
    }
    fclose(fp);
    return out->line[0] ? 0 : -1;
}

static bool is_new_detection(const Detection *now, const Detection *old)
{
    if (strcmp(now->line, old->line) != 0 || now->offset != old->offset) return true;
    return now->is_last && (now->mtime.tv_sec != old->mtime.tv_sec ||
                            now->mtime.tv_nsec != old->mtime.tv_nsec);
}

/* File mode: latest.txt drives signs; there is no heartbeat requirement. */
static void file_mode(void)
{
    Detection previous, current;
    memset(&previous, 0, sizeof(previous));
    (void)read_last_detection(&previous); /* ignore a leftover detection */
    TrafficSign last_sign = SIGN_NONE;
    uint64_t last_detection = 0;
    worker_online(W_AI);
    fprintf(stderr, "AI file mode: %s\n", SDV_ML_PREVIEW_FILE);
    while (running)
    {
        uint64_t now = now_us();
        if (read_last_detection(&current) == 0 && is_new_detection(&current, &previous))
        {
            previous = current;
            TrafficSign sign;
            float confidence;
            if (parse_detection(current.line, &sign, &confidence))
            {
                bool encounter = sign != last_sign || now - last_detection > SDV_SIGN_ENCOUNTER_GAP_US;
                apply_traffic_sign(sign, confidence, encounter || sign == SIGN_PEDESTRIAN ||
                                   sign == SIGN_STOP || sign == SIGN_NO_ENTRY);
                last_sign = sign;
                last_detection = now;
            }
        }
        delay_us(SDV_ML_PERIOD_US);
    }
}

void *ml_thread(void *arg)
{
    (void)arg;
    uint64_t last_seen[SIGN_COUNT] = {0};
    uint64_t newest = 0; /* Retained across writer disconnects. */
    char record[512], chunk[4096];
    size_t used = 0;
    bool discard = false;
    const char *path = getenv("SDV_FIFO");
    if (!path || !*path) {
        file_mode();
        return NULL;
    }
    if (!strcmp(path, "default")) path = SDV_ML_FILE;
    uint64_t next_warning = 0;
    int fd = -1;
    while (running)
    {
        if (fd < 0)
        {
            if (mkfifo(path, 0660) < 0 && errno != EEXIST)
            {
                uint64_t now = now_us();
                if (now >= next_warning)
                {
                    fprintf(stderr, "AI FIFO unavailable: %s (check path, permissions and file type)\n", path);
                    next_warning = now + 5000000ULL;
                }
                delay_ms(250);
                continue;
            }
            fd = open(path, O_RDONLY | O_NONBLOCK);
            struct stat st;
            if (fd < 0 || fstat(fd, &st) || !S_ISFIFO(st.st_mode))
            {
                if (fd >= 0) close(fd);
                fd = -1;
                uint64_t now = now_us();
                if (now >= next_warning)
                {
                    fprintf(stderr, "AI FIFO unavailable: %s (check path, permissions and file type)\n", path);
                    next_warning = now + 5000000ULL;
                }
                delay_ms(250);
                continue;
            }
        }
        worker_online(W_AI);
        ssize_t n = read(fd, chunk, sizeof(chunk));
        if (n > 0)
        {
            for (ssize_t i = 0; i < n; i++)
            {
                if (chunk[i] == '\n')
                {
                    record[used] = '\0';
                    if (!discard) accept_frame(record, last_seen, &newest);
                    used = 0;
                    discard = false;
                }
                else if (chunk[i] == '\0' || used == sizeof(record) - 1)
                    discard = true;
                else if (!discard)
                    record[used++] = chunk[i];
            }
            continue;
        }
        if (n == 0 || (errno != EAGAIN && errno != EINTR))
        {
            pthread_mutex_lock(&state_lock);
            vehicle.frame_time = 0;
            pthread_mutex_unlock(&state_lock);
            used = 0;
            discard = false;
            if (n < 0) { close(fd); fd = -1; }
        }
        delay_ms(10);
    }
    if (fd >= 0) close(fd);
    return NULL;
}
