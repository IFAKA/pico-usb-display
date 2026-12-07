// Software drawing into a RGB332 / RGB565 frame buffer. Colours are always RGB332 bytes.
#pragma once
#include <stdint.h>

typedef struct { uint8_t *buf; uint16_t w, h; uint8_t fmt; } gfx_t;
enum { C_BLACK = 0x00, C_WHITE = 0xFF, C_RED = 0xE0, C_GREEN = 0x1C, C_BLUE = 0x03,
       C_YELLOW = 0xFC, C_CYAN = 0x1F, C_MAGENTA = 0xE3, C_GRAY = 0x6D, C_DARK = 0x25 };

void gfx_init(void);
void gfx_rect(gfx_t *g, int x, int y, int w, int h, uint8_t c);
void gfx_text(gfx_t *g, int x, int y, const char *s, uint8_t c, int scale);  // 5x7 font, upper case
int  gfx_text_width(const char *s, int scale);
void gfx_pattern(gfx_t *g, uint32_t t);
void gfx_pattern_at(gfx_t *g, uint32_t t, int y0);  // same pattern, g is a strip whose first row is screen row y0  // full-screen moving colour pattern
