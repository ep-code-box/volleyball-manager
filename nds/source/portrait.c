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
    portrait_blit_rect(c,id,x,y,PT_W,PT_H,base,lit);
}

void portrait_blit_rect(Canvas *c, int id, int x, int y, int w, int h, int base, bool lit) {
    if (id < 0 || id >= PT_COUNT || w <= 0 || h <= 0) return;
    static uint8_t src[PT_W * PT_H] __attribute__((aligned(4)));
    swiDecompressLZSSWram(PORTRAIT_LZ + PORTRAIT_OFF[id], src);
    cv_mark(c, y, y + h);
    for (int j = 0; j < h; j++) {
        int yy = y + j;
        if (yy < 0 || yy >= c->h) continue;
        for (int i = 0; i < w; i++) {
            int xx = x + i;
            if (xx >= 0 && xx < c->w)
                c->px[yy * c->w + xx] = (uint8_t)(src[(j * PT_H / h) * PT_W + i * PT_W / w] + base);
        }
    }
    cv_bevel(c, x - 3, y - 3, w + 6, h + 6, lit);
}
