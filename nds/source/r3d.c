#include <string.h>
#include <math.h>
#include <nds.h>
#include "r3d.h"
#include "sprite_data.h"
#include "texpack.h"

#ifdef M3D
static bool cut_on;
#endif
static int zi;   // 그린 순서 → 깊이 (나중에 그린 것이 앞)
static int cur_alpha = -1, trans_id = 1;
static bool tex_on;
static inline void tex_off(void) {
    if (tex_on) { GFX_TEX_FORMAT = 0; tex_on = false; }
}

static int back;            // 이번 화면 그림을 채우는 뱅크 (0 = VRAM B, 1 = VRAM D)
static bool back_open, scene_ready;
static int cut_wait;        // 3D 컷신 첫 장면까지 3D 화면을 꺼 둔다
int r3_hw[3];               // 칩이 직접 센 면·꼭짓점의 최대, 그리기가 화면을 못 따라간 횟수 (에뮬레이터는 0)
uint32_t r3_peak;           // L 표시: 켠 뒤로 한 화면에 가장 많이 쓴 면 (어림)
uint32_t r3_flush_dbg[2];   // L 표시: 한 화면에 올린 시간 최대(µs), 올린 장수
static uint32_t up_us;
static int spr_id;
static void circle_tables(void);

void r3_init(void) {
    circle_tables();
    glInit();
    glEnable(GL_BLEND);
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_ANTIALIAS);        // 다각형 가장자리 하드웨어 AA: 코트 선·바닥·네트의 계단을 부드럽게
    glClearColor(0, 0, 0, 0);      // 알파 0: 3D 없는 곳은 뒤 배경(BG3)이 보인다
    glClearPolyID(63);
    glClearDepth(GL_MAX_DEPTH);
    glViewport(0, 0, 255, 191);
}

HOT void r3_begin(void) {
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrthof32(0, inttof32(2), floattof32(1.5f), 0, floattof32(0.1f), inttof32(8));
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    zi = -31000;
    cur_alpha = -1;
    trans_id = spr_id = 0;   // 반투명 번호를 화면마다 처음부터: 이어서 세면 테두리·그림자가 우연히 같은 번호가 되는 화면만 빠져 떨렸다
    back = tp_begin();
#ifdef M3D
    r3_live_begin();
    if (cut_on) glClearPolyID(63);      // 득점 컷신은 제 윤곽선 설정을 쓴다
    else if (r3_live_on()) { glEnable(GL_OUTLINE); glClearPolyID(0); for (int i = 1; i < 8; i++) glSetOutlineColor(i, RGB15(7, 5, 8)); glSetOutlineColor(0, RGB15(12, 14, 24)); }
    else { glDisable(GL_OUTLINE); glClearPolyID(63); }
#endif
}
#ifdef M3D
void r3_actor(const V2 q[4], bool flip, const R3Actor *a) {
    if (!r3_live_on()) return;
    r3_live_depth(&zi); r3_live_draw(q, flip, a);
    tex_on = true; cur_alpha = -1;
}
#endif

void r3_end(void) {
#ifdef M3D
    r3_live_wait();
#endif
    tex_off(); scene_ready = true;
#ifdef M3D
    // L 표시: 이번 화면이 쓴 면 과 꼭짓점의 어림 (한도 2048·6144). 실제 기기에서는 아래 r3_present 가 칩이 센 값으로 바꾼다. 넘치면 나중에 그린 것부터 사라진다
    if (r3_live_on()) { uint32_t n = (uint32_t)r3_live_polys(), v = (uint32_t)r3_live_verts(); if (n > r3_flush_dbg[0]) r3_flush_dbg[0] = n; if (n > r3_peak) r3_peak = n; if (v > r3_flush_dbg[1]) r3_flush_dbg[1] = v; }
#endif
}
// 그림을 채운 뱅크를 텍스처로 되돌리고 화면 바꾸기를 신청한다. 다음 수직 귀선에 자리·그림이 함께 바뀐다
HOT void r3_present(void) {
    if (back_open) { if (back) vramSetBankD(VRAM_D_TEXTURE_SLOT1); else vramSetBankB(VRAM_B_TEXTURE_SLOT0); back_open = false; }
#ifndef M3D
    if (up_us > r3_flush_dbg[0]) r3_flush_dbg[0] = up_us;
#endif
    up_us = 0;
    if (!scene_ready) return;   // 이번에 그린 게 없으면 지금 화면을 그대로 둔다
    scene_ready = false;
    if (cut_wait && !--cut_wait) setBrightness(1, 0);
#ifdef M3D
    if (r3_live_on() && !(GFX_STATUS & (1 << 27)) && GFX_POLYGON_RAM_USAGE) { r3_hw[0] = maxi(r3_hw[0], GFX_POLYGON_RAM_USAGE); r3_hw[1] = maxi(r3_hw[1], GFX_VERTEX_RAM_USAGE); if (GFX_CONTROL & (1 << 12)) { r3_hw[2]++; GFX_CONTROL |= 1 << 12; } }
#endif
    glFlush(GL_TRANS_MANUALSORT);   // 반투명(스프라이트 테두리)도 그린 순서대로
}

#ifdef M3D
#define GX_WAIT r3_live_wait()
#else
#define GX_WAIT ((void)0)
#endif
HOT static void fmt(int alpha) {
    GX_WAIT;
    tex_off();
    if (alpha >= 31) {
        if (cur_alpha != 31) glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(0));
        cur_alpha = 31;
    } else {
        trans_id = trans_id % 38 + 1;   // 반투명끼리 같은 ID면 겹쳐 그려지지 않는다
        glPolyFmt(POLY_ALPHA(alpha < 1 ? 1 : alpha) | POLY_CULL_NONE | POLY_ID(24 + trans_id));
        cur_alpha = alpha;
    }
}

// 화면 픽셀 → v16 (1.0 = 64px 이므로 x*64). 나눗셈 없이 곱셈 한 번.
static inline v16 cx16(float x) {
    int v = (int)(x * 32.0f);   // 1.0 = 128px → ±1000px 까지
    return v > 32000 ? 32000 : (v < -32000 ? -32000 : v);
}

#ifdef M3D
#define NV r3_scene_vtx++;
#else
#define NV
#endif
static inline void vtx(V2 p, v16 z) { NV glVertex3v16(cx16(p.x), cx16(p.y), z); }
static inline void vtxi(v16 x, v16 y, v16 z) { NV glVertex3v16(x, y, z); }

HOT static v16 nextz(void) {
    zi += 9;   // 약 0.0022
    return (v16)zi;
}

HOT void r3_tri(V2 a, V2 b, V2 c, Col col, int alpha) {
    fmt(alpha);
    v16 z = nextz();
    glBegin(GL_TRIANGLES);
    glColor3b(col.r, col.g, col.b);
    vtx(a, z); vtx(b, z); vtx(c, z);
    glEnd();
}

HOT void r3_quad(V2 a, V2 b, V2 c, V2 d, Col col, int alpha) {
    fmt(alpha);
    v16 z = nextz();
    glBegin(GL_QUADS);
    glColor3b(col.r, col.g, col.b);
    vtx(a, z); vtx(b, z); vtx(c, z); vtx(d, z);
    glEnd();
}

// 꼭짓점마다 다른 색 (조명 그라데이션): DS 3D가 면 안을 부드럽게 보간한다
HOT void r3_quad_g(V2 a, V2 b, V2 c, V2 d, Col ca, Col cb, Col cc, Col cd) {
    fmt(31);
    v16 z = nextz();
    glBegin(GL_QUADS);
    glColor3b(ca.r, ca.g, ca.b); vtx(a, z);
    glColor3b(cb.r, cb.g, cb.b); vtx(b, z);
    glColor3b(cc.r, cc.g, cc.b); vtx(c, z);
    glColor3b(cd.r, cd.g, cd.b); vtx(d, z);
    glEnd();
}

HOT void r3_quad_xy(const int16_t p[8], Col col) {
    fmt(31);
    v16 z = nextz();
    glBegin(GL_QUADS);
    glColor3b(col.r, col.g, col.b);
    vtxi(p[0], p[1], z); vtxi(p[2], p[3], z); vtxi(p[4], p[5], z); vtxi(p[6], p[7], z);
    glEnd();
}

HOT void r3_quad_gxy(const int16_t p[8], Col ca, Col cb, Col cc, Col cd) {
    fmt(31);
    v16 z = nextz();
    glBegin(GL_QUADS);
    glColor3b(ca.r, ca.g, ca.b); vtxi(p[0], p[1], z);
    glColor3b(cb.r, cb.g, cb.b); vtxi(p[2], p[3], z);
    glColor3b(cc.r, cc.g, cc.b); vtxi(p[4], p[5], z);
    glColor3b(cd.r, cd.g, cd.b); vtxi(p[6], p[7], z);
    glEnd();
}

HOT void r3_rect(float x, float y, float w, float h, Col col, int alpha) {
    r3_quad(v2(x, y), v2(x + w, y), v2(x + w, y + h), v2(x, y + h), col, alpha);
}

// 소프트 AA 선: 가운데 불투명 + 양옆에 반투명 띠 두 겹 (하드웨어 AA 가 없는 에뮬레이터에서도 계단이 부드럽게)
HOT void r3_line_aa(float x0, float y0, float x1, float y1, float w, Col col) {
    float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
    if (l2 < 0.0001f) return;
    float k = 1.0f / sqrtf(l2);
    float nx = -dy * k, ny = dx * k, h = w * 0.5f, g = h + 1.0f;
    // 가운데 불투명 + 양옆 반투명 한 겹 (제곱근 한 번)
    fmt(31);
    v16 z = nextz();
    glBegin(GL_QUADS);
    glColor3b(col.r, col.g, col.b);
    vtx(v2(x0 + nx * h, y0 + ny * h), z); vtx(v2(x1 + nx * h, y1 + ny * h), z); vtx(v2(x1 - nx * h, y1 - ny * h), z); vtx(v2(x0 - nx * h, y0 - ny * h), z);
    glEnd();
    fmt(12);
    z = nextz();
    glBegin(GL_QUADS);
    glColor3b(col.r, col.g, col.b);
    vtx(v2(x0 + nx * h, y0 + ny * h), z); vtx(v2(x1 + nx * h, y1 + ny * h), z); vtx(v2(x1 + nx * g, y1 + ny * g), z); vtx(v2(x0 + nx * g, y0 + ny * g), z);
    vtx(v2(x0 - nx * h, y0 - ny * h), z); vtx(v2(x1 - nx * h, y1 - ny * h), z); vtx(v2(x1 - nx * g, y1 - ny * g), z); vtx(v2(x0 - nx * g, y0 - ny * g), z);
    glEnd();
}

HOT void r3_line(float x0, float y0, float x1, float y1, float w, Col col, int alpha) {
    float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
    if (l2 < 0.0001f) return;
    float k = w * 0.5f / sqrtf(l2);   // 나눗셈 한 번
    float nx = -dy * k, ny = dx * k;
    r3_quad(v2(x0 + nx, y0 + ny), v2(x1 + nx, y1 + ny), v2(x1 - nx, y1 - ny), v2(x0 - nx, y0 - ny), col, alpha);
}

// 원 꼭짓점 표 (FPU가 없어서 매번 sin/cos 계산하면 느리다)
static float C8[9][2];
static int16_t I8[9][2], I12[13][2];   // 4096 = 1
static void circle_tables(void) {
    for (int i = 0; i <= 8; i++) {
        C8[i][0] = cosf(6.2831853f * i / 8); C8[i][1] = sinf(6.2831853f * i / 8);
        I8[i][0] = (int16_t)(C8[i][0] * 4096); I8[i][1] = (int16_t)(C8[i][1] * 4096);
    }
    for (int i = 0; i <= 12; i++) { I12[i][0] = (int16_t)(cosf(6.2831853f * i / 12) * 4096); I12[i][1] = (int16_t)(sinf(6.2831853f * i / 12) * 4096); }
}

HOT void r3_ellipse(float cx, float cy, float rx, float ry, Col col, int alpha) {
    if (rx < 0.3f) return;
    int seg = rx > 6 ? 12 : 8;
    const int16_t (*T)[2] = seg == 12 ? (const int16_t (*)[2])I12 : (const int16_t (*)[2])I8;
    fmt(alpha);
    v16 z = nextz();
    // 중심 + 이웃 세 점 = 볼록 사각형. 삼각형보다 꼭짓점이 적다. 점은 정수로 계산 (그림자 13개가 1.5ms 걸렸다)
    v16 X[13], Y[13];
    int ox = cx16(cx), oy = cx16(cy), ax = cx16(rx), ay = cx16(ry);
    for (int i = 0; i <= seg; i++) { X[i] = (v16)(ox + ((T[i][0] * ax) >> 12)); Y[i] = (v16)(oy + ((T[i][1] * ay) >> 12)); }
    v16 ccx = cx16(cx), ccy = cx16(cy);
    glBegin(GL_QUADS);
    glColor3b(col.r, col.g, col.b);
    for (int i = 0; i < seg; i += 2) {
        vtxi(ccx, ccy, z); vtxi(X[i], Y[i], z); vtxi(X[i + 1], Y[i + 1], z); vtxi(X[i + 2], Y[i + 2], z);
    }
    glEnd();
}

void r3_circle(float cx, float cy, float r, Col col, int alpha) { r3_ellipse(cx, cy, r, r, col, alpha); }

// 변형 타원: r3_ellipse 와 같은 묶음 사각형 4개 (한 번의 glBegin). 꼭짓점은 단위원 표 C8 에 행렬을 곱한다
HOT void r3_ellipse_m(float cx, float cy, float r, const float *m, Col col, int alpha) {
    if (r < 0.3f) return;
    fmt(alpha);
    v16 z = nextz();
    v16 X[9], Y[9];
    for (int i = 0; i <= 8; i++) { X[i] = cx16(cx + r * (m[0] * C8[i][0] + m[1] * C8[i][1])); Y[i] = cx16(cy + r * (m[2] * C8[i][0] + m[3] * C8[i][1])); }
    v16 ccx = cx16(cx), ccy = cx16(cy);
    glBegin(GL_QUADS);
    glColor3b(col.r, col.g, col.b);
    for (int i = 0; i < 8; i += 2) {
        vtxi(ccx, ccy, z); vtxi(X[i], Y[i], z); vtxi(X[i + 1], Y[i + 1], z); vtxi(X[i + 2], Y[i + 2], z);
    }
    glEnd();
}


static float cross2(V2 o, V2 a, V2 b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); }

HOT static bool in_tri(V2 p, V2 a, V2 b, V2 c) {
    float d1 = cross2(a, b, p), d2 = cross2(b, c, p), d3 = cross2(c, a, p);
    bool neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
    return !(neg && pos);
}

// 오목 다각형도 그린다 (귀 자르기 삼각분할, 점 24개까지)
void r3_poly(const V2 *p, int n, Col col, int alpha) {
    if (n < 3 || n > 24) return;
    int idx[24], m = n;
    float area = 0;
    for (int i = 0; i < n; i++) { idx[i] = i; area += p[i].x * p[(i + 1) % n].y - p[(i + 1) % n].x * p[i].y; }
    float sgn = area > 0 ? 1.0f : -1.0f;
    fmt(alpha);
    v16 z = nextz();
    glBegin(GL_TRIANGLES);
    glColor3b(col.r, col.g, col.b);
    int guard = 0;
    while (m > 3 && guard++ < 200) {
        bool cut = false;
        for (int i = 0; i < m; i++) {
            V2 a = p[idx[(i + m - 1) % m]], b = p[idx[i]], c = p[idx[(i + 1) % m]];
            if (cross2(a, b, c) * sgn <= 0) continue;
            bool inside = false;
            for (int k = 0; k < m && !inside; k++) {
                int v = idx[k];
                if (v == idx[(i + m - 1) % m] || v == idx[i] || v == idx[(i + 1) % m]) continue;
                inside = in_tri(p[v], a, b, c);
            }
            if (inside) continue;
            vtx(a, z); vtx(b, z); vtx(c, z);
            for (int k = i; k < m - 1; k++) idx[k] = idx[k + 1];
            m--;
            cut = true;
            break;
        }
        if (!cut) break;
    }
    if (m >= 3) { vtx(p[idx[0]], z); vtx(p[idx[1]], z); vtx(p[idx[2]], z); }
    glEnd();
}

static void copy_rect(uint16_t *dst, const uint8_t *src, int u, int v, int w, int h) {   // 8비트 텍셀, 512 폭
    // vblank 안에 끝내야 해서 빠르게: 한 줄씩 32비트 복사 (16비트 루프는 4장에 4ms 넘게 걸렸다)
    // 원본은 바뀌지 않는 ROM 데이터라 캐시 비우기 없이 DMA로 (CPU 복사는 캐시 미스로 장당 0.5ms 걸렸다)
    if (!((uintptr_t)src & 3) && !(w & 3) && !(u & 3)) {
        for (int y = 0; y < h; y++) dmaCopyWords(3, src + y * w, (uint8_t *)dst + (v + y) * 512 + u, w);
        return;
    }
    for (int y = 0; y < h; y++) memcpy((uint8_t *)dst + (v + y) * 512 + u, src + y * w, w);
}

void r3_tex_init(const uint8_t *hair) {
    (void)hair;   // 머리 장식 타일은 쓰지 않는다 (그림에 머리카락 포함)
    vramSetBankB(VRAM_B_LCD);
    vramSetBankD(VRAM_D_LCD);
    dmaFillHalfWords(0, VRAM_B, 128 * 1024);
    dmaFillHalfWords(0, VRAM_D, 128 * 1024);
    vramSetBankB(VRAM_B_TEXTURE_SLOT0);   // 텍스처 주소 0
    vramSetBankD(VRAM_D_TEXTURE_SLOT1);   // 텍스처 주소 0x20000
    back_open = false;
    tp_reset();
#ifdef M3D
    if (r3_live_on()) r3_live_vram();
#endif
}

int r3_tex_place(int frame, int w, int h, int *u, int *v) {
#ifdef M3D
    if (r3_live_on()) return -1;      // 뱅크는 3D 선수 그림이 쓰고 있다
#endif
    return tp_place(frame, w, h, u, v);
}

// 쉬는 뱅크에 바로 올린다. 화면에 나가는 뱅크와 달라서 수직 귀선을 기다릴 필요가 없다
HOT void r3_tex_put(const uint8_t *px, int w, int h, int u, int v) {
    uint32_t t0 = cpuGetTiming();
    if (!back_open) { if (back) vramSetBankD(VRAM_D_LCD); else vramSetBankB(VRAM_B_LCD); back_open = true; }
    uint16_t *base = (uint16_t *)(back ? VRAM_D : VRAM_B);
    copy_rect(base, px, u, v, w, h);
    int gap = u + w + 4 <= TP_W ? 4 : 0;   // 오른쪽·아래 투명 띠
    if (gap) for (int y = 0; y < h; y++) *(volatile uint32_t *)((uint8_t *)base + (v + y) * TP_W + u + w) = 0;
    if (v + h < TP_H) dmaFillHalfWords(0, (uint8_t *)base + (v + h) * TP_W + u, w + gap);
    up_us += (cpuGetTiming() - t0) / 34;
    r3_flush_dbg[1]++;
}

void r3_pal_upload(const uint16_t *pals, int count) {
    vramSetBankE(VRAM_E_LCD);
    DC_FlushRange(pals, count * SPR_PAL_COLORS * 2);
    dmaCopy(pals, VRAM_E, count * SPR_PAL_COLORS * 2);
    vramSetBankE(VRAM_E_TEX_PALETTE);
}

#define TEX_FMT ((6u << 20) | (5u << 23) | (1u << 26))   // 512x256, A3I5 (색 32 + 알파 8단계)
static uint32_t tex_base;   // 텍스처 뱅크 시작 주소 (8바이트 단위)
void r3_sprite_bank(void) { tex_base = back ? (0x20000u >> 3) : 0; }

HOT void r3_sprite(const V2 q[4], float u0, float v0, float u1, float v1, int pal, int alpha) {
    GX_WAIT;
    glPolyFmt(POLY_ALPHA(alpha) | POLY_CULL_NONE | POLY_ID(1 + (spr_id++ % 24)));   // 반투명 테두리끼리 겹쳐도 그려지게 스프라이트마다 다른 ID
    cur_alpha = -1;
    GFX_TEX_FORMAT = TEX_FMT | tex_base;
    tex_on = true;
    GFX_PAL_FORMAT = pal * (SPR_PAL_COLORS / 8);   // 팔레트 주소 단위는 16바이트
    v16 z = nextz();
    glBegin(GL_QUADS);
    glColor3b(255, 255, 255);
    glTexCoord2t16(inttot16((int)u0), inttot16((int)v0)); vtx(q[0], z);
    glTexCoord2t16(inttot16((int)u1), inttot16((int)v0)); vtx(q[1], z);
    glTexCoord2t16(inttot16((int)u1), inttot16((int)v1)); vtx(q[2], z);
    glTexCoord2t16(inttot16((int)u0), inttot16((int)v1)); vtx(q[3], z);
    glEnd();
}


// ─────────────────────────────── 3D 컷신 선수 (cut3d.c). 컷신 동안 스프라이트 뱅크 두 장(256KB)을 모델 그림이 쓴다
#include "cut3d.h"
#include "live3d_data.h"
#ifdef M3D
#include <stdio.h>
#include <stdlib.h>
#define CUT_PAL0 0x1000   // 팔레트 뱅크에서 선수 팔레트(2KB) 다음 자리
typedef struct { int16_t p[3]; int8_t n[3], pad; uint8_t b[3], w[3]; } CutVert;
typedef struct { uint16_t v; int16_t s, t; } CutCorner;
typedef struct { uint32_t nt; uint16_t tw, th; uint32_t off; uint8_t pal[16][4]; } CutPart;
typedef struct { int nv, nt, np; CutVert *v; CutCorner *t; CutPart part[4]; uint32_t fmt[4]; int pal[4]; } CutModel;
static CutModel cm[3];
static uint8_t *cfr;       // 자세마다: 초점거리·공·뼈 행렬
static int cnf, cnb;
static int16_t *cpos;      // 이번 화면의 꼭짓점 (자리 3, 띠 자리 3)
static int16_t (*cmat)[12];
static bool cut_on;
#define CFR_SIZE (16 + cnb * 24)
void r3_cut_free(void) {
    for (int i = 0; i < 3; i++) { free(cm[i].v); free(cm[i].t); }
    memset(cm, 0, sizeof(cm));
    free(cfr); free(cpos); free(cmat); cfr = NULL; cpos = NULL; cmat = NULL;
    if (cut_on) { glDisable(GL_OUTLINE); glEnable(GL_ANTIALIAS); r3_tex_init(0); }
    cut_on = false;
}
static bool rd(FILE *f, uint32_t off, void *d, uint32_t n) { return fseek(f, (long)off, SEEK_SET) == 0 && fread(d, 1, n, f) == n; }
bool r3_cut_load(int kind, const uint8_t jersey[3], const uint8_t hair[3], int skin, int num, int kit, const Look *look) {
    (void)num; int style = look->hair;
    r3_cut_free();
    FILE *f = fopen("nitro:/cut3d.bin", "rb");
    if (!f) return false;
    setvbuf(f, NULL, _IONBF, 0);
    uint32_t h[6 + 3 * LOOK_HAIRS];      // 표지·장수·뼈·자세 자리, 옷 표, 장비 구역 그림, 모델 표
    bool ok = rd(f, 0, h, sizeof(h)) && h[0] == 0x44335443;
    if (ok) { cnf = CUT_KIND_FRAMES; cnb = (int)h[2]; ok = (cfr = malloc((size_t)cnf * CFR_SIZE)) && rd(f, h[3] + (uint32_t)(kind * cnf * CFR_SIZE), cfr, (uint32_t)(cnf * CFR_SIZE)); }
    int maxv = 0;
    for (int m = 0; ok && m < 3; m++) {
        uint32_t q[5];
        ok = rd(f, h[6 + style * 3 + m], q, 20) && q[4] <= 4;
        if (!ok) break;
        CutModel *c = &cm[m];
        c->nv = (int)q[0]; c->nt = (int)q[1]; c->np = (int)q[4];
        maxv = maxi(maxv, c->nv);
        ok = (c->v = malloc((size_t)c->nv * sizeof(CutVert))) && (c->t = malloc((size_t)c->nt * 3 * sizeof(CutCorner))) && rd(f, q[2], c->v, (uint32_t)c->nv * sizeof(CutVert)) &&
             rd(f, q[3], c->t, (uint32_t)c->nt * 3 * sizeof(CutCorner)) && rd(f, h[6 + style * 3 + m] + 20, c->part, (uint32_t)c->np * sizeof(CutPart));
    }
    ok = ok && (cpos = malloc((size_t)maxv * 12)) && (cmat = malloc((size_t)cnb * 24));
    uint8_t *tmp = ok ? malloc(16384) : NULL;      // 뒤쪽 절반은 장비 구역
    if (!tmp) { fclose(f); r3_cut_free(); return false; }
    setBrightness(1, 16); swiWaitForVBlank();      // 뱅크를 갈아 끼우는 동안 앞 화면의 선수가 깨져 보인다: 하얗게 번쩍여 덮고 첫 장면을 낼 때 걷는다
    cut_wait = 2;
    // 그림 → 텍스처 뱅크 두 장 (한 그림이 뱅크 경계를 넘지 않게)
    vramSetBankB(VRAM_B_LCD); vramSetBankD(VRAM_D_LCD); vramSetBankE(VRAM_E_LCD);
    cut_on = true;
    uint32_t used[2] = {0, 0};
    int np = 0;
    static const uint8_t SK[3][3] = {{255, 255, 255}, {228, 197, 162}, {152, 112, 82}};
    for (int m = 0; m < 3; m++)
        for (int p = 0; p < cm[m].np; p++, np++) {
            CutPart *q = &cm[m].part[p];
            uint32_t n = q->tw * q->th / 2u;
            int b = used[0] + n <= 0x20000 ? 0 : 1;
            if (used[b] + n > 0x20000) { ok = false; break; }
            uint8_t *dst = (uint8_t *)(b ? VRAM_D : VRAM_B) + used[b];
            uint32_t src = q->off;
            if (p == 0 && m != CUT_EYE) {      // 몸: 팀 무늬를 그려 둔 그림으로 (mkcut3d.py 의 옷 표: 무늬 일곱 × 전신·상반신)
                struct { uint32_t off; uint8_t pal[16][4]; } w;
                ok = rd(f, h[4] + (uint32_t)(((kit & 7) * 2 + (m == CUT_BUST)) * sizeof(w)), &w, sizeof(w));
                src = w.off; memcpy(q->pal, w.pal, sizeof(w.pal));
            }
            int rgb[16][3];
            for (int i = 0; i < 16; i++) {
                const uint8_t *c = q->pal[i];
                int r = c[1], g = c[2], bb = c[3];
                if (c[0] == 1 || c[0] == 2) { const uint8_t *k = c[0] == 1 ? jersey : hair; r = k[0] * c[1] >> 7; g = k[1] * c[1] >> 7; bb = k[2] * c[1] >> 7; }
                else if (c[0] == 3) { const uint8_t *k = SK[skin % 3]; r = r * k[0] / 255; g = g * k[1] / 255; bb = bb * k[2] / 255; }
                else if (c[0] == 12) { static const uint8_t DARK[3] = {40, 38, 50}, WHITE[3] = {250, 248, 246}; const uint8_t *k = look->band == BAND_TEAM ? L3_KIT[kit & 7].c[kit >> 3][0] : look->band == BAND_BLACK ? DARK : WHITE; r = k[0] * c[1] >> 7; g = k[1] * c[1] >> 7; bb = k[2] * c[1] >> 7; }
                else if (c[0] >= 4) { const uint8_t *k = L3_KIT[kit & 7].c[kit >> 3][c[0] - 4]; r = k[0] * c[1] >> 7; g = k[1] * c[1] >> 7; bb = k[2] * c[1] >> 7; }
                rgb[i][0] = r; rgb[i][1] = g; rgb[i][2] = bb;
                VRAM_E[(CUT_PAL0 + np * 32) / 2 + i] = (uint16_t)((mini(255, r) >> 3) | ((mini(255, g) >> 3) << 5) | ((mini(255, bb) >> 3) << 10));
            }
            // 장비: 팔다리 토막(mkcut3d.py 의 구역 그림)에 든 점을, 그 토막에 입을 천과 가장 가까운 색 번호로 바꾼다
            int8_t sub[13]; bool wear = p == 0 && m != CUT_EYE, band = look->band && q->pal[14][0] == 12;
            int edge = look->band == BAND_TOWEL ? 3 : look->band == BAND_THIN ? 1 : 2;      // 헤어밴드 너비
            for (int z = 0; wear && z < 12; z++) {
                int id = z < 8 ? L3_LEG[look->leg][z][3] : L3_ARM[look->arm][z - 8][3], best = 1 << 30;
                static const int BASE[3][3] = {{251, 228, 217}, {240, 238, 238}, {34, 34, 44}};
                sub[z + 1] = -1;
                if (z < 8 && id < 5) continue;      // 맨다리는 그대로
                for (int i = 0; i < 16; i++) {
                    int d = 0;
                    for (int a = 0; a < 3; a++) { int c = id < 5 ? BASE[0][a] * SK[skin % 3][a] / 255 : id < 10 ? L3_KIT[kit & 7].c[kit >> 3][0][a] : BASE[id < 28 ? 1 : 2][a]; d += (c - rgb[i][a]) * (c - rgb[i][a]); }
                    if (d < best) { best = d; sub[z + 1] = (int8_t)i; }
                }
            }
            for (uint32_t o = 0; o < n && ok; o += 8192) {
                uint32_t k = n - o < 8192 ? n - o : 8192;
                ok = rd(f, src + o, tmp, k) && (!wear || rd(f, h[5] + (m == CUT_BUST ? n : 0) + o, tmp + 8192, k)) && (!band || rd(f, src + n + o / 2, tmp + 8192, k / 2));
                for (uint32_t i = 0; band && i < k * 2; i++) {      // 띠 자리의 점(2비트)을 띠 색으로, 가장자리는 어둡게
                    int z = tmp[8192 + (i >> 2)] >> ((i & 3) * 2) & 3;
                    if (z && z <= edge) { int v = z == edge && edge > 1 ? 15 : 14, s = (i & 1) * 4; tmp[i >> 1] = (uint8_t)((tmp[i >> 1] & ~(15 << s)) | v << s); }
                }
                for (uint32_t i = 0; wear && i < k; i++) {
                    int z = tmp[8192 + i];
                    if (!z) continue;
                    if ((z & 15) && sub[z & 15] >= 0) tmp[i] = (uint8_t)((tmp[i] & 0xF0) | sub[z & 15]);
                    if ((z >> 4) && sub[z >> 4] >= 0) tmp[i] = (uint8_t)((tmp[i] & 0x0F) | sub[z >> 4] << 4);
                }
                DC_FlushRange(tmp, k); dmaCopyWords(3, tmp, dst + o, k);
            }
            int ls = 0, lt = 0;
            while ((8 << ls) < q->tw) ls++;
            while ((8 << lt) < q->th) lt++;
            cm[m].fmt[p] = ((b * 0x20000u + used[b]) >> 3) | ((uint32_t)ls << 20) | ((uint32_t)lt << 23) | (3u << 26);
            used[b] += (n + 7) & ~7u;
            cm[m].pal[p] = (CUT_PAL0 + np * 32) >> 4;
        }
    free(tmp); fclose(f);
    vramSetBankB(VRAM_B_TEXTURE_SLOT0); vramSetBankD(VRAM_D_TEXTURE_SLOT1); vramSetBankE(VRAM_E_TEX_PALETTE);
    back_open = false;
    if (!ok) { cut_wait = 0; setBrightness(1, 0); r3_cut_free(); return false; }
    glDisable(GL_ANTIALIAS);
    glEnable(GL_OUTLINE);
    return true;
}
static const uint8_t *cframe(float f) { int k = (int)f; return cfr + (k < 0 ? 0 : k >= cnf ? cnf - 1 : k) * CFR_SIZE; }
bool r3_cut_ball(float frame, float o[3]) {
    if (!cfr) return false;
    const float *a = (const float *)cframe(frame), *b = (const float *)cframe(frame >= 19 ? (int)frame : frame + 1);
    float u = frame - (int)frame, x = lerpf(a[1], b[1], u), y = lerpf(a[2], b[2], u), z = -lerpf(a[3], b[3], u), fo = lerpf(a[0], b[0], u);
    if (z < .1f) return false;
    o[0] = 128 + x * fo / z; o[1] = 96 - y * fo / z; o[2] = .105f * fo / z;
    return true;
}
// 꼭짓점마다 뼈 셋까지 섞어 화면 앞 공간으로 옮긴다 (정수 .12). 띠는 법선 쪽으로 화면 몇 픽셀만큼 부풀린 자리
HOT static void cut_skin(const CutModel *c, int rim) {
    const CutVert *v = c->v;
    int16_t *o = cpos;
    for (int i = c->nv; i--; v++, o += 6) {
        int x = 0, y = 0, z = 0;
        for (int k = 0; k < 3 && v->w[k]; k++) {
            const int16_t *m = cmat[v->b[k]];
            int w = v->w[k];
            x += (((m[0] * v->p[0] + m[1] * v->p[1] + m[2] * v->p[2]) >> 12) + m[3]) * w;
            y += (((m[4] * v->p[0] + m[5] * v->p[1] + m[6] * v->p[2]) >> 12) + m[7]) * w;
            z += (((m[8] * v->p[0] + m[9] * v->p[1] + m[10] * v->p[2]) >> 12) + m[11]) * w;
        }
        o[0] = (int16_t)(x >> 7); o[1] = (int16_t)(y >> 7); o[2] = (int16_t)(z >> 7);
        if (rim) {
            const int16_t *m = cmat[v->b[0]];
            int d = (-o[2] * rim) >> 12;                                         // 이 깊이에서의 띠 두께
            o[3] = (int16_t)(o[0] + ((((m[0] * v->n[0] + m[1] * v->n[1] + m[2] * v->n[2]) >> 12) * d) >> 7));
            o[4] = (int16_t)(o[1] + ((((m[4] * v->n[0] + m[5] * v->n[1] + m[6] * v->n[2]) >> 12) * d) >> 7));
            o[5] = (int16_t)(o[2] + ((((m[8] * v->n[0] + m[9] * v->n[1] + m[10] * v->n[2]) >> 12) * d) >> 7));
            for (int k = 3; k < 6; k++) o[k] = (int16_t)(o[k] + o[k] / 40);      // 보이는 자리는 그대로 두고 깊이만 몸 뒤로: 겹친 천 사이로 띠가 비집고 나오지 않게
        }
    }
}
HOT static void cut_tris(const CutCorner *t, int n, bool rim, bool tex) {
    const int16_t *base = cpos + (rim ? 3 : 0);
    glBegin(GL_TRIANGLES);
    for (n *= 3; n--; t++) {
        const int16_t *p = base + t->v * 6;
        if (tex) glTexCoord2t16(t->s, t->t);
        glVertex3v16(p[0], p[1], p[2]);
    }
    glEnd();
}
void r3_cut_char(int view, const CutView *v, const V2 *clip, int n) {
    (void)view; (void)clip; (void)n;
    const CutModel *c = &cm[v->shot];
    if (!c->v) return;
    int p0 = v->shot == CUT_EYE ? 1 : 0;      // 눈 장면에서는 몸(첫 부분)을 그리지 않는다: 든 팔이 띠 끝에 걸린다
    const uint8_t *a = cframe(v->frame), *b = cframe(v->frame >= 19 ? (int)v->frame : v->frame + 1);
    int u = (int)((v->frame - (int)v->frame) * 256);
    const int16_t *ma = (const int16_t *)(a + 16), *mb = (const int16_t *)(b + 16);
    int16_t *mo = &cmat[0][0];
    for (int i = 0; i < cnb * 12; i++) mo[i] = (int16_t)(ma[i] + (((mb[i] - ma[i]) * u) >> 8));
    float fo = lerpf(((const float *)a)[0], ((const float *)b)[0], u * (1 / 256.0f)), s = v->scale;
    cut_skin(c, v->rim_px > 0 ? (int)(v->rim_px * 4096 / (fo * s)) : 0);
    // 원근 투영 + 화면에서 키우고 옮기기
    const float N = .2f, F = 20;
    m4x4 m;
    memset(&m, 0, sizeof(m));
    m.m[0] = floattof32(s * fo / 128); m.m[5] = floattof32(s * fo / 96);
    m.m[8] = -floattof32((v->cx + (128 - v->cx) * s + v->ox) / 128 - 1); m.m[9] = -floattof32(1 - (v->cy + (96 - v->cy) * s + v->oy) / 96);
    m.m[10] = floattof32((F + N) / (N - F)); m.m[11] = -inttof32(1); m.m[14] = floattof32(2 * F * N / (N - F));
    glMatrixMode(GL_PROJECTION); glLoadMatrix4x4(&m);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glSetOutlineColor(0, v->sil ? RGB15(v->fill.r >> 3, v->fill.g >> 3, v->fill.b >> 3) : RGB15(3, 3, 4));
    glSetOutlineColor(1, RGB15(v->rim.r >> 3, v->rim.g >> 3, v->rim.b >> 3));
    if (v->rim_px > 0) {
        GFX_TEX_FORMAT = 0;
        glPolyFmt(POLY_ALPHA(31) | POLY_CULL_FRONT | POLY_ID(8));
        glColor3b(v->rim.r, v->rim.g, v->rim.b);
        cut_tris(c->t, c->nt, true, false);
    }
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_BACK | POLY_ID(1));
    if (v->sil) { GFX_TEX_FORMAT = 0; glColor3b(v->fill.r, v->fill.g, v->fill.b); cut_tris(c->t, c->nt, false, false); }
    else {
        const CutCorner *t = c->t;
        glColor3b(255, 255, 255);
        if (p0) t += c->part[0].nt * 3;
        for (int p = p0; p < c->np; p++) { GFX_TEX_FORMAT = c->fmt[p]; GFX_PAL_FORMAT = (uint32_t)c->pal[p]; cut_tris(t, (int)c->part[p].nt, false, true); t += c->part[p].nt * 3; }
    }
    tex_on = true; tex_off();
    cur_alpha = -1;
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    glOrthof32(0, inttof32(2), floattof32(1.5f), 0, floattof32(0.1f), inttof32(8));
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
}
void r3_cut_front(void) { zi = -8000; }
#else
const uint8_t *r3_kit_rgb(int kit, bool libero) { static const uint8_t z[3]; (void)kit; (void)libero; return z; }
int r3_kit(const char *sn) { (void)sn; return 0; }
bool r3_cut_load(int kind, const uint8_t j[3], const uint8_t h[3], int skin, int num, int kit, const Look *look) { (void)kind; (void)look; (void)j; (void)h; (void)skin; (void)num; (void)kit; return false; }
void r3_cut_char(int view, const CutView *v, const V2 *clip, int n) { (void)view; (void)v; (void)clip; (void)n; }
bool r3_cut_ball(float f, float o[3]) { (void)f; (void)o; return false; }
void r3_cut_front(void) {}
void r3_cut_free(void) {}
#endif
