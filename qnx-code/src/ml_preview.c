#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <time.h>
#include <string.h>
#include "ml_preview.h"
#include "sign_parser.h"
#include "config.h"

bool ml_preview_read(const char *path, TrafficSign *sign, float *confidence)
{
    /* Independent cache per consumer. No file can refresh motor heartbeat. */
    static _Thread_local struct stat previous;
    static _Thread_local uint64_t expires_at;
    static _Thread_local bool seen, eligible;
    struct timespec mono;
    if (clock_gettime(CLOCK_MONOTONIC, &mono) != 0) return false;
    uint64_t tick = (uint64_t)mono.tv_sec * 1000000ULL + mono.tv_nsec / 1000;
    char buf[512];
    struct stat before, after;
    int fd = open(path, O_RDONLY | O_NONBLOCK);
    if (fd < 0) return false;
    bool ok = false;
    if (fstat(fd, &before) == 0 && S_ISREG(before.st_mode) &&
        before.st_size > 0 && before.st_size < (off_t)sizeof(buf)) {
        ssize_t n = read(fd, buf, sizeof(buf)-1);
        time_t now = time(NULL);
        if (n == before.st_size && fstat(fd, &after) == 0 &&
            before.st_size == after.st_size && before.st_mtime == after.st_mtime &&
            !memchr(buf, '\0', (size_t)n)) {
            bool changed = !seen || previous.st_ino != after.st_ino ||
                previous.st_dev != after.st_dev || previous.st_mtime != after.st_mtime ||
                previous.st_size != after.st_size;
            if (changed) {
                /* Initial snapshot must be recent; subsequent updates must also
                 * pass wall age on arrival. Never extend an unchanged snapshot. */
                eligible = now != (time_t)-1 && difftime(now, after.st_mtime) >= 0 &&
                    difftime(now, after.st_mtime) <= SDV_ML_PREVIEW_TIMEOUT_S;
                previous = after; expires_at = tick; seen = true;
                if (eligible) {
                    uint64_t age = (uint64_t)difftime(now, after.st_mtime) * 1000000ULL;
                    expires_at = tick + SDV_ML_PREVIEW_TIMEOUT_S * 1000000ULL - age;
                }
            }
            if (!eligible || tick >= expires_at) { close(fd); return false; }
            buf[n] = '\0';
            while (n > 0 && (buf[n-1] == '\n' || buf[n-1] == '\r')) buf[--n] = '\0';
            if (!strchr(buf, '\n') && !strchr(buf, '\r')) {
                if (!strcmp(buf, "NONE")) { *sign = SIGN_NONE; *confidence = 0; ok = true; }
                else ok = parse_detection(buf, sign, confidence) && *confidence >= SDV_ML_CONF_MIN;
            }
        }
    }
    close(fd);
    return ok;
}
