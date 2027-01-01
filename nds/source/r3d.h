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

#ifndef SPIKE_HOST
#include <nds.h>
// 소수 ↔ 정수(소수점 아래 q 비트). DS 에는 소수 장치가 없어 곱하고 바꾸는 함수를 거치면 80박자가 넘는다: 지수만 옮겨 바로 바꾼다.
// 0 쪽으로 자르므로 f2q(x, 5) 는 (int)(x * 32) 와 같은 값이다
static inline int f2q(float x, int q) {
    union { float f; uint32_t u; } v = {x};
    const int s = 150 - q - (int)(v.u >> 23 & 255); const uint32_t m = (v.u & 0x7FFFFF) | 0x800000;
    const int r = s >= 0 ? s < 32 ? (int)(m >> s) : 0 : s > -8 ? (int)(m << -s) : 0x7FFFFFFF;
    return (int32_t)v.u < 0 ? -r : r;
}
static inline float q2f(int i, int q) {      // ARM 명령으로 둔 함수에서만 쓴다 (clz)
    if (!i) return 0;
    union { uint32_t u; float f; } v; const uint32_t a = i < 0 ? (uint32_t)-i : (uint32_t)i; const int z = __builtin_clz(a); const uint32_t n = a << z;
    v.u = ((uint32_t)(157 - z - q) << 23) + (n >> 8) + (n >> 7 & 1);
    if (i < 0) v.u |= 0x80000000u;
    return v.f;
}
static inline int mulsh(int a, int b, int s) { return (int)((int64_t)a * b >> s); }
// 나눗셈·제곱근 장치. 인터럽트에서는 쓰지 않는다
static inline int div64q(int64_t n, int d) { REG_DIVCNT = DIV_64_32; REG_DIV_NUMER = n; REG_DIV_DENOM_L = d; while (REG_DIVCNT & DIV_BUSY) ; return REG_DIV_RESULT_L; }
static inline uint32_t sqrt64q(uint64_t n) { REG_SQRTCNT = SQRT_64; REG_SQRT_PARAM_L = (uint32_t)n; REG_SQRT_PARAM_H = (uint32_t)(n >> 32); while (REG_SQRTCNT & SQRT_BUSY) ; return REG_SQRT_RESULT; }
#endif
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
// 한 장에 한 번만 도는 긴 함수: ARM 명령으로 두되 자리는 보통 메모리에 (되풀이가 적어 ITCM 에 둔 이득이 없다)
#if defined(SPIKE_HOST)
#define HOTRAM
#else
#define HOTRAM __attribute__((target("arm"), noinline))
#endif
void r3_quad_xy(const int16_t xy[8], Col col);
void r3_quad_gxy(const int16_t xy[8], Col ca, Col cb, Col cc, Col cd);
void r3_rect(float x, float y, float w, float h, Col col, int alpha);
void r3_line(float x0, float y0, float x1, float y1, float w, Col col, int alpha);
void r3_line_aa(float x0, float y0, float x1, float y1, float w, Col col);   // 양옆 반투명 띠로 부드러운 선
#ifndef SPIKE_HOST
void r3_ellipse_i(int ox, int oy, int ax, int ay, int seg, Col col, int alpha);      // 1/32 픽셀 정수로 받는 타원 (조각 8 또는 12)
#endif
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
// 동작이 바뀔 때 앞 자세에서 이어지는 시간과 섞는 비율 (규격 N9). PC 판(scripts/players3d.gd 의 BLEND)과 같은 식을 정수로 쓴다:
//  0.10초, 낮은 자세에서 일어설 때는 솟는 높이가 10cm 를 넘는 만큼 더 길게 (30cm 에 0.15초, 모두 0.25초까지). 시간은 1/60초 단위라 초당 몇 장을 그리든 같다.
//  예전 DS 는 높이와 상관없이 세 화면 동안 고르게 이었다: 받는 자세(엉덩이 0.59~0.79m)에서 걸음(1.0m)으로 넘어갈 때 한 화면에 엉덩이가 11cm 씩 솟았다 (2027-01-01)
#ifndef R3_BLEND_BASE
#define R3_BLEND_BASE 6       // 1/60초
#endif
#ifndef R3_BLEND_RISE
#define R3_BLEND_RISE 30      // 솟는 높이 1m 마다 더하는 1/60초
#endif
static inline int r3_blend_len(int rise) {      // rise: 새 자세 골반 높이 − 앞 자세 골반 높이 (1/4096 m)
    int e = rise - 410; e = e < 0 ? 0 : e > 1229 ? 1229 : e;
    return R3_BLEND_BASE + (e * R3_BLEND_RISE + 2048) / 4096;
}
static inline int r3_blend_mix(int e, int len) {      // 동작이 바뀌고 e (1/60초) 지났을 때 앞 자세가 남은 비율 (0~4096). 부드럽게 풀린다
    if (len <= 0 || e >= len) return 0;
    if (e < 0) e = 0;
    int x = (e << 12) / len, w = ((x * x >> 12) * (12288 - 2 * x)) >> 12;
    return 4096 - w;
}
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
void r3_live_vblank(void);                          // 수직 귀선에 부른다: 읽어 둔 주인공 그림 조각을 올린다
void r3_live_depth(int *zi);
void r3_live_draw(const V2 q[4], bool flip, const R3Actor *a);
extern uint32_t r3_live_us[2];
void r3_live_expect(int n);                         // 이번 화면에 보일 선수 수 (주인공 모델이 들어갈 자리를 정한다)
int r3_live_polys(void);
int r3_live_verts(void);
extern int r3_hw[3];
// 선수 묶음은 뒤에서 DMA 가 보낸다. 3D 명령을 쓰는 함수는 먼저 이것부터 부른다
extern volatile uint8_t r3_gx_busy;
static inline void r3_live_wait(void) { while (r3_gx_busy) ; }
bool r3_live_sent(void);                            // 세운 묶음이 모두 3D 칩까지 갔나 (수직 귀선 인터럽트에서 묻는다)
void r3_live_list(const uint32_t *l, uint32_t tex, uint32_t pal);      // 명령 묶음을 줄에 세운다 (live3d.c). 앞 묶음이 끝나면 인터럽트가 이어서 보낸다
int r3_actor_slot(void);                            // 선수 한 명의 깊이 자리를 미리 떼어 둔다: 그물·공을 먼저 그려도 앞뒤는 차례대로다
void r3_actor_use(int slot);                        // 다음 r3_actor 가 그 자리를 쓴다
extern int r3_scene_vtx;
// 세상 좌표(m)의 면을 3D 칩의 원근으로 그린다 (하이라이트 카메라의 바닥). 화면 밖과 카메라 뒤는 칩이 자른다: 소수로 투영하고 자르던 것이 한 장에 7~12ms 였다
// 화면 좌표로 그리는 다른 것들과 섞이도록 깊이는 그린 순서로 준다: r3_cam_layer() 를 부를 때마다 한 겹 앞으로 온다
typedef struct { int16_t x, y, z; uint8_t out; Col c; } GP;
void r3_cam_begin(const float m[3][4]);             // 화면 가로·세로·깊이(w)를 만드는 식 (x, y, z, 1 의 계수)
void r3_cam_layer(void);
GP r3_cam_point(float x, float y, float z, Col c);
void r3_cam_face(const GP *a, const GP *b, const GP *c, const GP *d);
void r3_cam_end(void);
#else
void r3_shadow_mark(void);                          // 선수 그림자가 들어갈 차례 (바닥 다음, 선수 앞)
void r3_actor_shadow(const V2 q[4], bool flip, float alpha);   // 방금 r3_actor 로 그린 선수의 모습을 바닥에 눕힌 그림자
#endif
void r3_pal_upload(const uint16_t *pals, int count);
// q: 왼위·오위·오아래·왼아래, (u0,v0)-(u1,v1) 텍셀. u0 > u1 이면 좌우 반전
void r3_sprite(const V2 q[4], float u0, float v0, float u1, float v1, int pal, int alpha);
