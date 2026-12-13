/*
 * sign_parser.c - Traffic sign names and AI detection line parsing.
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "sign_parser.h"

TrafficSign identify_sign(const char *sign)
{
    static const struct
    {
        const char *key;
        TrafficSign sign;

    } table[] =
    {
        {"NOENTRY",            SIGN_NO_ENTRY},
        {"PEDESTRIANCROSSING", SIGN_PEDESTRIAN},
        {"PEDESTRIAN",         SIGN_PEDESTRIAN},
        {"SPEEDBUMP",          SIGN_SPEED_BUMP},
        {"SPEEDBUMB",          SIGN_SPEED_BUMP},
        {"SPEEDBREAKER",       SIGN_SPEED_BUMP},
        {"SPEEDHUMP",          SIGN_SPEED_BUMP},
        {"STOP",               SIGN_STOP},
        {"STOPSIGN",           SIGN_STOP},
        {"SPEEDLIMIT",         SIGN_SPEED_LIMIT},
        {"SPEEDLIMIT30",       SIGN_SPEED_LIMIT}
    };

    char key[64];
    size_t n = 0;

    for (; *sign && n < sizeof(key) - 1; sign++)
    {
        if (isalnum((unsigned char)*sign))
            key[n++] = (char)toupper((unsigned char)*sign);
        else if (!isspace((unsigned char)*sign) && *sign != '_' && *sign != '-')
            return SIGN_NONE;
    }

    key[n] = '\0';

    for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++)
    {
        if (strcmp(key, table[i].key) == 0)
            return table[i].sign;
    }

    return SIGN_NONE;
}

const char *sign_name(TrafficSign sign)
{
    switch (sign)
    {
    case SIGN_NO_ENTRY:    return "NO_ENTRY";
    case SIGN_PEDESTRIAN:  return "PEDESTRIAN_CROSSING";
    case SIGN_SPEED_BUMP:  return "SPEED_BUMP";
    case SIGN_STOP:        return "STOP";
    case SIGN_SPEED_LIMIT: return "SPEED_LIMIT";
    default:               return "NONE";
    }
}

bool parse_detection(
    const char *line,
    TrafficSign *sign,
    float *confidence)
{
    char text[512];

    snprintf(text, sizeof(text), "%s", line);

    for (char *p = text; *p; p++)
        *p = (char)toupper((unsigned char)*p);

    /* Confidence */

    char *c = strstr(text, "CONF");

    if (c)
    {
        const char *start = c;
        while (start > text && isspace((unsigned char)start[-1])) start--;
        if (start > text && start[-1] != '|' && start == c) return false;
    }
    if (!c)
        return false;

    char *num = c + 4;

    if (strncmp(num, "IDENCE", 6) == 0)
        num += 6;
    while (isspace((unsigned char)*num)) num++;
    if (*num != ':' && *num != '=') return false;
    num++;
    while (isspace((unsigned char)*num)) num++;
    if (!isdigit((unsigned char)*num) && *num != '.') return false;

    char *decimal_end = num;
    while (isdigit((unsigned char)*decimal_end)) decimal_end++;
    if (*decimal_end == '.')
    {
        decimal_end++;
        while (isdigit((unsigned char)*decimal_end)) decimal_end++;
    }
    char *end;

    double value = strtod(num, &end);

    if (end == num || end != decimal_end)
        return false;

    while (isspace((unsigned char)*end))
        end++;

    const bool percent = *end == '%';
    if (percent)
        end++;
    while (isspace((unsigned char)*end))
        end++;
    if (*end != '\0' && *end != '|')
        return false;

    if (percent)
        value /= 100.0;

    if (!(value >= 0.0 && value <= 1.0))
        return false;

    /* Reject another known sign after confidence; metadata is allowed. */
    for (char *tail = strchr(end, '|'); tail;) {
        char *next = strchr(tail + 1, '|');
        char label[64];
        size_t n = next ? (size_t)(next - tail - 1) : strlen(tail + 1);
        if (n < sizeof(label)) {
            memcpy(label, tail + 1, n); label[n] = 0;
            if (identify_sign(label) != SIGN_NONE) return false;
        }
        tail = next;
    }

    /* Label: first '|' field that is a known sign */

    *c = '\0';

    TrafficSign found = SIGN_NONE;

    char *field = text;

    while (field)
    {
        char *bar = strchr(field, '|');

        if (bar)
            *bar = '\0';

        /* Drop prefixes such as "SIGN:" or "CLASS=" */

        char *label = field;

        while (isspace((unsigned char)*label)) label++;
        if (!strncmp(label, "SIGN:", 5) || !strncmp(label, "SIGN=", 5))
            label += 5;
        else if (!strncmp(label, "CLASS:", 6) || !strncmp(label, "CLASS=", 6))
            label += 6;
        TrafficSign candidate = identify_sign(label);
        if (candidate != SIGN_NONE)
        {
            if (found != SIGN_NONE) return false;
            found = candidate;
        }

        field = bar ? bar + 1 : NULL;
    }

    if (found == SIGN_NONE)
        return false;

    *sign = found;
    *confidence = (float)value;

    return true;
}
