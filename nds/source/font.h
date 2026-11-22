// 비트맵 폰트 (Galmuri11 / Galmuri11-Condensed, OFL)
#pragma once
#include <stdint.h>

typedef struct {
    uint16_t cp;
    int8_t adv, w, h, xo, yo;
    uint32_t off;
} Glyph;

typedef struct {
    const Glyph *g;
    int n;
    const uint8_t *bits;
} Font;

extern const Font FONT_REG;    // 한글 12px 폭
extern const Font FONT_COND;   // 한글 8px 폭 (좁은 글씨)
