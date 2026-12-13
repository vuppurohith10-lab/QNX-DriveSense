/*
 * gfx.h - Buffered text and rectangle rendering with a 3x5 font.
 */

#ifndef QNX_SDV_GFX_H
#define QNX_SDV_GFX_H

#include <stdbool.h>
#include <stdint.h>

int buffered_text(int x, int y,
                  int w, int h,
                  const char *text,
                  uint16_t fg,
                  uint16_t bg,
                  int scale,
                  bool center);

int fill_rect(int x, int y,
              int w, int h,
              uint16_t color);

#endif /* QNX_SDV_GFX_H */
