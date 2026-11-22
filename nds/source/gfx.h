// 8bpp 비트맵 캔버스 (RAM 백버퍼 → VRAM DMA). VRAM은 8비트 쓰기가 안 되므로 RAM에 그린다.
#pragma once
#include <stdint.h>
#include "font.h"

typedef struct { uint8_t *px; int w, h; } Canvas;

// 팔레트 인덱스 (위·아래 화면 공통)
enum {
    C_CLEAR = 0, C_WHITE, C_GOLD, C_DIM, C_HUD, C_PANEL, C_ROW, C_BLACK,
    C_T0, C_T0L, C_T0D, C_T1, C_T1L, C_T1D,
    C_RED, C_GREEN, C_CAT_ATK, C_CAT_DEF, C_CAT_SRV, C_CAT_MEN,
    C_CARD, C_BTN, C_BTN_LINE, C_GOLD_D, C_LIVE, C_BALL, C_BALL2, C_FLOOR, C_COURT, C_COURT2, C_LINE, C_GRAY,
    C_CROWD0 = 40,   // 40~55 관중 색
};

void pal_init(uint16_t *pal, const uint8_t t0[3], const uint8_t t1[3]);

void cv_clear(Canvas *c, uint8_t col);
void cv_rect(Canvas *c, int x, int y, int w, int h, uint8_t col);
void cv_frame(Canvas *c, int x, int y, int w, int h, uint8_t col);
void cv_line(Canvas *c, int x0, int y0, int x1, int y1, uint8_t col);
void cv_circle(Canvas *c, int cx, int cy, int r, uint8_t col);
void cv_dot(Canvas *c, int x, int y, uint8_t col);

int text_w(const Font *f, const char *s);
// y = 줄 위쪽. maxw > 0 이면 넘치는 글자는 자른다. 반환: 그린 폭
int cv_text(Canvas *c, const Font *f, int x, int y, const char *s, uint8_t col, int maxw);
void cv_text_c(Canvas *c, const Font *f, int x, int w, int y, const char *s, uint8_t col);   // 가운데
void cv_text_r(Canvas *c, const Font *f, int right, int y, const char *s, uint8_t col);      // 오른쪽 정렬
void cv_text_o(Canvas *c, const Font *f, int x, int y, const char *s, uint8_t col, uint8_t outline); // 테두리
void cv_text_big(Canvas *c, const Font *f, int x, int y, const char *s, uint8_t col, uint8_t outline, int scale);
// 띄어쓰기 단위 줄바꿈. 반환: 그린 줄 수
int cv_text_wrap(Canvas *c, const Font *f, int x, int y, int w, int line_h, int max_lines, const char *s, uint8_t col);
