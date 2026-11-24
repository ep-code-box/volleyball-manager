#include <nds.h>
#include "portrait.h"

void portrait_pal(int id, int base, int dim) {
    if (id < 0 || id >= PT_COUNT) return;
    for (int i = 0; i < PT_NCOL; i++) {
        uint16_t c = PORTRAIT_PAL[id][i];
        int r = (c & 31) * dim / 100, g = ((c >> 5) & 31) * dim / 100, b = ((c >> 10) & 31) * dim / 100;
        BG_PALETTE[base + i] = (uint16_t)(r | (g << 5) | (b << 10));
    }
}

void portrait_blit(Canvas *c, int id, int x, int y, int base, bool lit) {
    if (id < 0 || id >= PT_COUNT) return;
    static uint8_t src[PT_W * PT_H] __attribute__((aligned(4)));
    swiDecompressLZSSWram(PORTRAIT_LZ + PORTRAIT_OFF[id], src);
    cv_mark(c, y, y + PT_H);
    for (int j = 0; j < PT_H; j++) {
        int yy = y + j;
        if (yy < 0 || yy >= c->h) continue;
        uint8_t *dst = c->px + yy * c->w + x;
        for (int i = 0; i < PT_W; i++) dst[i] = (uint8_t)(src[j * PT_W + i] + base);
    }
    cv_frame(c, x - 1, y - 1, PT_W + 2, PT_H + 2, lit ? C_GOLD_D : C_GRAY);
}
