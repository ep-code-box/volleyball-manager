#include "texpack.h"
#include <string.h>

typedef struct { int16_t x, w, y, row; } Col_;   // 세로 기둥: 낮은 그림(다이빙 등)은 한 기둥에 위아래로 쌓는다
static TexSpot spot[2][TP_MAX];
static int nspot[2], cur, nold;
static TexSpot old[TP_MAX];
static Col_ cols[TP_MAX];
static int ncol, rowx[2];
int tp_fail;

void tp_reset(void) { nspot[0] = nspot[1] = nold = ncol = 0; rowx[0] = rowx[1] = 0; }

int tp_begin(void) {
    cur ^= 1;
    nold = nspot[cur];
    memcpy(old, spot[cur], sizeof(TexSpot) * nold);   // 두 화면 전에 이 뱅크에 있던 것: 같은 자리에 같은 그림이면 다시 안 올린다
    nspot[cur] = ncol = 0; rowx[0] = rowx[1] = 0;
    return cur;
}

int tp_place(int frame, int w, int h, int *u, int *v) {
    TexSpot *s = spot[cur];
    for (int i = 0; i < nspot[cur]; i++)
        if (s[i].frame == frame) { *u = s[i].u; *v = s[i].v; return 0; }   // 같은 그림을 쓰는 선수끼리 나눠 쓴다
    int cw = w + 4, ch = h + 1;   // 오른쪽·아래 투명 띠: 확대해 그리는 에뮬레이터에서 이웃 그림이 새어 나오지 않게
    int x = -1, y = 0;
    for (int i = 0; i < ncol && x < 0; i++)
        if (cw <= cols[i].w && cols[i].y + ch <= TP_ROW) { x = cols[i].x; y = cols[i].row * TP_ROW + cols[i].y; cols[i].y += ch; }
    for (int r = 0; r < 2 && x < 0; r++)
        if (rowx[r] + w <= TP_W && h <= TP_ROW && ncol < TP_MAX) {
            x = rowx[r]; y = r * TP_ROW; rowx[r] += cw;
            cols[ncol++] = (Col_){(int16_t)x, (int16_t)cw, (int16_t)ch, (int16_t)r};
        }
    if (x < 0 || nspot[cur] >= TP_MAX) { tp_fail++; return -1; }
    s[nspot[cur]++] = (TexSpot){(int16_t)frame, (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h};
    *u = x; *v = y;
    for (int i = 0; i < nold; i++)
        if (old[i].frame == frame && old[i].u == x && old[i].v == y) return 0;
    return 1;
}
