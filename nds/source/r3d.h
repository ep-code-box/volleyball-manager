// 위 화면 3D 하드웨어로 2D 도형 그리기 (화면 좌표 직교 투영, 그린 순서대로 앞에 온다)
#pragma once
#include "common.h"

typedef struct { uint8_t r, g, b; } Col;
static inline Col col_hex(uint32_t h) { Col c = {(h >> 16) & 255, (h >> 8) & 255, h & 255}; return c; }
static inline Col col_rgb(const uint8_t c[3]) { Col o = {c[0], c[1], c[2]}; return o; }
static inline Col col_mul(Col c, float k) {
    int r = (int)(c.r * k), g = (int)(c.g * k), b = (int)(c.b * k);
    Col o = {r > 255 ? 255 : r, g > 255 ? 255 : g, b > 255 ? 255 : b};
    return o;
}

void r3_init(void);
void r3_begin(void);
void r3_end(void);
void r3_tri(V2 a, V2 b, V2 c, Col col, int alpha);
void r3_quad(V2 a, V2 b, V2 c, V2 d, Col col, int alpha);
void r3_quad_g(V2 a, V2 b, V2 c, V2 d, Col ca, Col cb, Col cc, Col cd);   // 꼭짓점 색 보간
void r3_rect(float x, float y, float w, float h, Col col, int alpha);
void r3_line(float x0, float y0, float x1, float y1, float w, Col col, int alpha);
void r3_line_aa(float x0, float y0, float x1, float y1, float w, Col col);   // 양옆 반투명 띠로 부드러운 선
void r3_circle(float cx, float cy, float r, Col col, int alpha);
void r3_ellipse(float cx, float cy, float rx, float ry, Col col, int alpha);
void r3_ellipse_m(float cx, float cy, float r, const float *m, Col col, int alpha);   // 단위원을 2x2 행렬 m 으로 변형한 타원 (공 찌그러짐·늘어남)
void r3_poly(const V2 *p, int n, Col col, int alpha);

// 텍스처 스프라이트: 텍스처 뱅크 2개(VRAM B = 0번, VRAM D = 1번, 각 512x256 A3I5 8비트)에 최대 칸 160x128 을 6개씩 (테두리 반투명).
// 프레임은 메인 RAM에서 칸으로 스트리밍. 헤어 장식 타일은 0번 뱅크 v=448
#define SLOT_W 160
#define SLOT_H 128
#define SLOT_COLS 3
#define SLOTS_PER_BANK 6
#define SLOT_TOTAL 12
#define SLOT_HAIR_V 448
void r3_tex_init(const uint8_t *hair64x16);
void r3_slot_set(int slot, const uint8_t *frame, int w, int h);   // 다음 수직 귀선 때 그 칸을 이 프레임으로
void r3_stream_flush(void);                         // 수직 귀선 직후 호출
static inline int slot_bank(int slot) { return slot / SLOTS_PER_BANK; }
static inline float slot_u(int slot) { return (slot % SLOTS_PER_BANK % SLOT_COLS) * SLOT_W; }
static inline float slot_v(int slot) { return (slot % SLOTS_PER_BANK / SLOT_COLS) * SLOT_H; }
void r3_sprite_bank(int bank);                      // 다음 r3_sprite 가 쓸 텍스처 뱅크
void r3_pal_upload(const uint16_t *pals, int count);
// q: 왼위·오위·오아래·왼아래, (u0,v0)-(u1,v1) 텍셀. u0 > u1 이면 좌우 반전
void r3_sprite(const V2 q[4], float u0, float v0, float u1, float v1, int pal, int alpha);
