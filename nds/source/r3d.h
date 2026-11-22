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
void r3_rect(float x, float y, float w, float h, Col col, int alpha);
void r3_line(float x0, float y0, float x1, float y1, float w, Col col, int alpha);
void r3_circle(float cx, float cy, float r, Col col, int alpha);
void r3_ellipse(float cx, float cy, float rx, float ry, Col col, int alpha);
void r3_poly(const V2 *p, int n, Col col, int alpha);

// 텍스처 스프라이트: VRAM B(512x512 4bpp)에 선수마다 한 칸(48x56). 프레임은 메인 RAM에서 칸으로 스트리밍
#define SLOT_W 48
#define SLOT_H 56
#define SLOT_HAIR_V 448
void r3_tex_init(const uint8_t *hair64x16);
void r3_slot_set(int slot, const uint8_t *frame);   // 다음 수직 귀선 때 그 칸을 이 프레임으로
void r3_stream_flush(void);                         // 수직 귀선 직후 호출
static inline float slot_u(int slot) { return (slot % 10) * SLOT_W; }
static inline float slot_v(int slot) { return (slot / 10) * SLOT_H; }
void r3_pal_upload(const uint16_t *pals, int count);
// q: 왼위·오위·오아래·왼아래, (u0,v0)-(u1,v1) 텍셀. u0 > u1 이면 좌우 반전
void r3_sprite(const V2 q[4], float u0, float v0, float u1, float v1, int pal, int alpha);
