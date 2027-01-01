// 8bpp 비트맵 캔버스 (RAM 백버퍼 → VRAM DMA). VRAM은 8비트 쓰기가 안 되므로 RAM에 그린다.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "font.h"

// track: 그린 줄을 줄 단위 비트(dr)로 기억해서 지우기·VRAM 복사를 그 줄만 한다 (경기 HUD는 위 점수판·아래 자막뿐이고 가운데는 비어 있다)
// cr: 마지막 cv_clear가 지운 줄 (지난 프레임에 그렸던 줄 — VRAM에서도 지워야 한다)
typedef struct { uint8_t *px; int w, h; bool track; uint32_t dr[6], cr[6]; uint16_t gen; } Canvas;      // gen: 지우고 새로 그릴 때마다 는다. 지난 장과 같으면 그림이 그대로라 보내지 않아도 된다 (main.c)
static inline void cv_mark(Canvas *c, int y0, int y1) {
    if (!c->track) return;
    if (y0 < 0) y0 = 0;
    if (y1 > 192) y1 = 192;
    for (int y = y0; y < y1; y++) c->dr[y >> 5] |= 1u << (y & 31);
}

// 팔레트 인덱스 (위·아래 화면 공통)
enum {
    C_CLEAR = 0, C_WHITE, C_GOLD, C_DIM, C_HUD, C_PANEL, C_ROW, C_BLACK,
    C_T0, C_T0L, C_T0D, C_T1, C_T1L, C_T1D,
    C_RED, C_GREEN, C_CAT_ATK, C_CAT_DEF, C_CAT_SRV, C_CAT_MEN,
    C_CARD, C_BTN, C_BTN_LINE, C_GOLD_D, C_LIVE, C_BALL, C_BALL2, C_FLOOR, C_COURT, C_COURT2, C_LINE, C_GRAY,
    C_CROWD0 = 40,   // 40~55 관중 색
    C_T0M = 56, C_T1M,   // 56~57 팀 색을 섞은 남색 면 (아래 화면·경기 중에만)
    C_ORN_L = 60, C_ORN, C_ORN_D, C_NAVY_L,   // 60~63 장식: 밝은 금·금·짙은 금·밝은 남색 (두 화면 모두 비어 있는 칸)
};

void pal_init(uint16_t *pal, const uint8_t t0[3], const uint8_t t1[3]);

void cv_clear(Canvas *c, uint8_t col);
void cv_rect(Canvas *c, int x, int y, int w, int h, uint8_t col);
void cv_frame(Canvas *c, int x, int y, int w, int h, uint8_t col);
// 9분할 UI 틀 (tools/mkui.py). fill: 안쪽 채울 색, 0 이면 안쪽은 그리지 않는다 (아래 유리·배경이 보인다)
struct Skin;
void cv_skin(Canvas *c, const struct Skin *sk, int x, int y, int w, int h, uint8_t fill);
void cv_button(Canvas *c, int x, int y, int w, int h, uint8_t fill);   // 높이에 맞는 버튼 틀 (낮으면 작은 칸 틀)
// 모서리를 둥글린 면·테두리 (r 0~3): 모든 판·버튼·카드가 이 모양을 같이 쓴다
void cv_round(Canvas *c, int x, int y, int w, int h, int r, uint8_t col);
void cv_round_frame(Canvas *c, int x, int y, int w, int h, int r, uint8_t col);
void cv_line(Canvas *c, int x0, int y0, int x1, int y1, uint8_t col);
void cv_circle(Canvas *c, int cx, int cy, int r, uint8_t col);
void cv_dot(Canvas *c, int x, int y, uint8_t col);
// 평행사변형 (TV 중계 그래픽): 윗줄이 오른쪽으로 slant 만큼 밀린다 (아래로 갈수록 왼쪽, 2줄에 1픽셀)
void cv_para(Canvas *c, int x, int y, int w, int h, int slant, uint8_t col);
// 초상 테: 바깥 어두운 선 1 + 흰 테 2. lit=false 면 회색
void cv_bevel(Canvas *c, int x, int y, int w, int h, bool lit);

// ── 경기장 표지 (유니폼 사선·코트 선·등번호 숫자)
int cv_num_w(int n, int scale);
void cv_num(Canvas *c, int x, int y, int n, uint8_t col, int scale);                              // 등번호 숫자 10x15 (scale 배)
void cv_sash(Canvas *c, int x, int y, int w, int h, uint8_t col, uint8_t trail);                  // 오른쪽 끝이 비스듬한 띠 (위쪽이 h/2 만큼 더 길다)
void cv_title(Canvas *c, const Font *f, int h, const char *s, uint8_t tc, uint8_t ink, int right); // 머리띠 (제목 — 설명)
void cv_gauge(Canvas *c, int x, int y, int w, int h, int v, uint8_t col, uint8_t back);           // 칸 게이지 (v: 채운 픽셀)
void cv_court_bg(Canvas *c, int x, int y, int w, int h, uint8_t col);
enum { IC_BALL, IC_WHISTLE, IC_TALK, IC_FIND, IC_GO, IC_FAST, IC_BOARD, IC_SKIP, IC_FILM, IC_CHECK, IC_COUNT };
void cv_icon(Canvas *c, int x, int y, int k, uint8_t col);
uint8_t cv_ink(const uint8_t rgb[3]);   // 팀 색 위 글자색 (흰색 또는 검정)

int text_w(const Font *f, const char *s);
// y = 줄 위쪽. maxw > 0 이면 넘치는 글자는 자른다. 반환: 그린 폭
int cv_text(Canvas *c, const Font *f, int x, int y, const char *s, uint8_t col, int maxw);
void cv_text_c(Canvas *c, const Font *f, int x, int w, int y, const char *s, uint8_t col);   // 가운데
void cv_text_r(Canvas *c, const Font *f, int right, int y, const char *s, uint8_t col);      // 오른쪽 정렬
void cv_text_o(Canvas *c, const Font *f, int x, int y, const char *s, uint8_t col, uint8_t outline); // 테두리
void cv_text_big(Canvas *c, const Font *f, int x, int y, const char *s, uint8_t col, uint8_t outline, int scale);
// 띄어쓰기 단위 줄바꿈. 반환: 그린 줄 수
int cv_text_wrap(Canvas *c, const Font *f, int x, int y, int w, int line_h, int max_lines, const char *s, uint8_t col);
