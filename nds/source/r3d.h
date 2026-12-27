// 위 화면 3D 하드웨어로 2D 도형 그리기 (화면 좌표 직교 투영, 그린 순서대로 앞에 온다)
#pragma once
#include "common.h"
#include "look.h"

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
void r3_present(void);   // NDS 전용 (main.c): 다음 수직 귀선에 화면 바꾸기 신청
void r3_tri(V2 a, V2 b, V2 c, Col col, int alpha);
void r3_quad(V2 a, V2 b, V2 c, V2 d, Col col, int alpha);
void r3_quad_g(V2 a, V2 b, V2 c, V2 d, Col ca, Col cb, Col cc, Col cd);   // 꼭짓점 색 보간
// 정수 좌표(1/32 픽셀) 사각형: 소수 계산 없이 많이 그릴 때 (공 무늬·바닥). xy = 네 점의 x,y
#define R3_FX 32
// 매 화면 수십 번 부르는 함수: CPU 옆 빠른 메모리(ITCM 32KB)에 ARM 명령으로 둔다. PC 판에서는 아무 뜻이 없다
#if defined(SPIKE_HOST)
#define HOT
#else
#define HOT ITCM_CODE __attribute__((target("arm")))
#endif
void r3_quad_xy(const int16_t xy[8], Col col);
void r3_quad_gxy(const int16_t xy[8], Col ca, Col cb, Col cc, Col cd);
void r3_rect(float x, float y, float w, float h, Col col, int alpha);
void r3_line(float x0, float y0, float x1, float y1, float w, Col col, int alpha);
void r3_line_aa(float x0, float y0, float x1, float y1, float w, Col col);   // 양옆 반투명 띠로 부드러운 선
void r3_circle(float cx, float cy, float r, Col col, int alpha);
void r3_ellipse(float cx, float cy, float rx, float ry, Col col, int alpha);
void r3_ellipse_m(float cx, float cy, float r, const float *m, Col col, int alpha);   // 단위원을 2x2 행렬 m 으로 변형한 타원 (공 찌그러짐·늘어남)
void r3_poly(const V2 *p, int n, Col col, int alpha);

// 텍스처 스프라이트: 512x256 A3I5(테두리 반투명) 뱅크 두 장(VRAM B·D)을 화면마다 번갈아 쓴다 (texpack.h)
void r3_tex_init(const uint8_t *hair64x16);
int r3_tex_place(int frame, int w, int h, int *u, int *v);   // 이번 화면에서 이 그림이 놓일 자리. 1이면 r3_tex_put 으로 올린다
void r3_tex_put(const uint8_t *px, int w, int h, int u, int v);
void r3_sprite_bank(void);                          // 다음 r3_sprite 가 이번 화면의 뱅크를 쓰게
// 선수를 그림 대신 살아 있는 3D 모델로 그린다. DS 는 가벼운 모델을 바로 그리고(live3d.c), PC 는 (Godot 이 모델을 움직여 한 칸씩 그려 두고, 게임은 그 칸을 화면에 붙인다)
#define R3_CELL_W 4.0f      // 한 칸의 크기(m)와 바닥점의 자리: scripts/players3d.gd 와 같아야 한다
#define R3_CELL_H 3.0f
#define R3_CELL_UNDER 0.5f
typedef struct { float id, clip, t, skin, jersey[3], hair[3], style, turn, num, pitch, kit, expr, hero, leg, arm, band; } R3Actor;   // 누가(팀*12+번호) 어떤 동작의 몇 초째인가, 피부·상의·머리색·머리 모양(look.h), 화면 안쪽으로 돌아선 각도(라디안), 등번호(좌우로 뒤집어 붙일 때는 음수), 팀 옷(r3_kit, 리베로는 +8), 표정(face_of), 하이라이트 주인공인가 (좋은 모델·큰 해상도로 그린다)
#if defined(SPIKE_HOST) || defined(M3D)
extern int r3_models;       // 1 이면 모델로 그린다
#else
#define r3_models 0          // 예전 그림 판에는 모델이 없다
#endif
void r3_actor(const V2 q[4], bool flip, const R3Actor *a);
const uint8_t *r3_kit_rgb(int kit, bool libero);   // 그 옷의 바탕색
int r3_kit(const char *short_name);                 // 팀 줄임말 → 옷 번호 (nds/art/kits.json 순서)
#ifndef SPIKE_HOST
#include <nds.h>
bool r3_live_load(void);                           // 모델·동작을 읽는다 (한 번). 실패하면 예전 그림으로 그린다
void r3_live_team(int team, const char *short_name); // 이번 경기 팀 옷을 올린다
void r3_live_player(int id, int team, bool libero, int skin, const uint8_t hair[3], const Look *look);
void r3_live_hair(int id, int hair);                // 그 선수의 머리 모양 (r3_live_vram 전에)
void r3_live_pal(void);
void r3_live_expr(int id, int expr);               // 표정: 0 집중 1 기합 2 이 악물기 3 놀람 4 웃음 5 아쉬움
void r3_live_vram(void);                           // 그림을 텍스처 뱅크에 올린다
void r3_live_drop(void);                           // 뱅크를 그림 선수(이야기 화면)에게 돌려준다
bool r3_live_on(void);
void r3_live_begin(void);
void r3_hero_load(int id, int style, int kit);      // 하이라이트 주인공 한 사람을 좋은 모델로
void r3_live_depth(int *zi);
void r3_live_draw(const V2 q[4], bool flip, const R3Actor *a);
extern uint32_t r3_live_us[2];
void r3_live_expect(int n);                         // 이번 화면에 보일 선수 수 (주인공 모델이 들어갈 자리를 정한다)
int r3_live_polys(void);
int r3_live_verts(void);
extern int r3_hw[3];
// 선수 묶음은 뒤에서 DMA 가 보낸다. 3D 명령을 쓰는 함수는 먼저 이것부터 부른다
static inline void r3_live_wait(void) { while (DMA_CR(0) & DMA_BUSY) ; }
extern int r3_scene_vtx;
#else
void r3_shadow_mark(void);                          // 선수 그림자가 들어갈 차례 (바닥 다음, 선수 앞)
void r3_actor_shadow(const V2 q[4], bool flip, float alpha);   // 방금 r3_actor 로 그린 선수의 모습을 바닥에 눕힌 그림자
#endif
void r3_pal_upload(const uint16_t *pals, int count);
// q: 왼위·오위·오아래·왼아래, (u0,v0)-(u1,v1) 텍셀. u0 > u1 이면 좌우 반전
void r3_sprite(const V2 q[4], float u0, float v0, float u1, float v1, int pal, int alpha);
