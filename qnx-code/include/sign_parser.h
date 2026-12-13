/*
 * sign_parser.h - Traffic sign names and AI detection line parsing.
 */

#ifndef QNX_SDV_SIGN_PARSER_H
#define QNX_SDV_SIGN_PARSER_H

#include <stdbool.h>

#include "types.h"

/* Ignores case, spaces, '_' and '-'. Returns SIGN_NONE if unknown. */
TrafficSign identify_sign(const char *sign);

const char *sign_name(TrafficSign sign);

/*
 * SIGN and CLASS prefixes require an adjacent colon or equals sign.
 * CONF and CONFIDENCE require a colon or equals before the decimal value.
 * The FIFO timestamp is removed before this parser runs. Examples:
 *   12:30:05 | STOP | Conf: 0.93
 *   STOP | Conf: 93%
 *   Sign: No Entry | Confidence = 0.88
 *   speed-limit conf:0.75
 */
bool parse_detection(const char *line,
                     TrafficSign *sign,
                     float *confidence);

#endif /* QNX_SDV_SIGN_PARSER_H */
