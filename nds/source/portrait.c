#include <nds.h>
#include "portrait.h"
#if !defined(SPIKE_HOST) && !defined(SPR_IN_RAM)
#include <stdio.h>
// 한 장만 롬에서 읽는다 (초상 전체가 1MB 라 실행 메모리에 올려 두면 3D 컷신이 못 들어간다)
static const uint8_t *pt_lz(int id) {
    static uint8_t buf[PORTRAIT_LZ_MAX] __attribute__((aligned(4)));
    static FILE *f;
    static const uint8_t none[4] __attribute__((aligned(4))) = {0x10, 0, 0, 0};
    if (!f) { f = fopen("nitro:/portrait.bin", "rb"); if (!f) return none; setvbuf(f, NULL, _IONBF, 0); }
    fseek(f, (long)PORTRAIT_OFF[id], SEEK_SET);
    return fread(buf, 1, sizeof(buf), f) ? buf : none;
}
#else
#define pt_lz(id) (PORTRAIT_LZ + PORTRAIT_OFF[id])
#endif

// 색은 모아 두었다가 프레임 끝에 한꺼번에 바꾼다: 먼저 바꾸면 새 얼굴을 푸는 동안 앞 얼굴이 새 색으로 번쩍인다
static uint16_t pend[256 - PT_BASE0];
static bool pend_on[2];
void portrait_pal_commit(void) {
    for (int k = 0; k < 2; k++) {
        if (!pend_on[k]) continue;
        pend_on[k] = false;
        int b = k ? PT_BASE1 : PT_BASE0;
        for (int i = 0; i < PT_NCOL; i++) BG_PALETTE[b + i] = pend[b - PT_BASE0 + i];
    }
}
void portrait_pal(int id, int base, int dim) {
    if (id < 0 || id >= PT_COUNT) return;
    for (int i = 0; i < PT_NCOL; i++) {
        uint16_t c = PORTRAIT_PAL[id][i];
        int r = (c & 31) * dim / 100, g = ((c >> 5) & 31) * dim / 100, b = ((c >> 10) & 31) * dim / 100;
        pend[base - PT_BASE0 + i] = (uint16_t)(r | (g << 5) | (b << 10));
    }
    pend_on[base == PT_BASE1] = true;
}

void portrait_blit(Canvas *c, int id, int x, int y, int base, bool lit) {
    portrait_blit_rect(c,id,x,y,PT_W,PT_H,base,lit);
}

void portrait_blit_rect(Canvas *c, int id, int x, int y, int w, int h, int base, bool lit) {
    if (id < 0 || id >= PT_COUNT || w <= 0 || h <= 0) return;
    static uint8_t src[PT_W * PT_H] __attribute__((aligned(4)));
    swiDecompressLZSSWram(pt_lz(id), src);
    cv_mark(c, y, y + h);
    // 줄이지 않고 원래 점 그대로 잘라 넣는다 (점을 골라 줄이면 선이 끊겨 DS 에서 깨져 보였다. 2026-12-23): 가로는 가운데, 세로는 머리 위부터
    int ox = (PT_W - w) / 2, oy = (PT_H - h) / 10;
    for (int j = 0; j < h; j++) {
        int yy = y + j, sy = j + oy;
        if (yy < 0 || yy >= c->h || sy < 0 || sy >= PT_H) continue;
        for (int i = 0; i < w; i++) {
            int xx = x + i, sx = i + ox;
            if (xx >= 0 && xx < c->w && sx >= 0 && sx < PT_W) c->px[yy * c->w + xx] = (uint8_t)(src[sy * PT_W + sx] + base);
        }
    }
    cv_bevel(c, x - 3, y - 3, w + 6, h + 6, lit);
}
