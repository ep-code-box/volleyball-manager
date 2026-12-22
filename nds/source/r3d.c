#include <string.h>
#include <math.h>
#include <nds.h>
#include "r3d.h"
#include "sprite_data.h"
#include "texpack.h"

static int zi;   // 그린 순서 → 깊이 (나중에 그린 것이 앞)
static int cur_alpha = -1, trans_id = 1;
static bool tex_on;
static inline void tex_off(void) {
    if (tex_on) { GFX_TEX_FORMAT = 0; tex_on = false; }
}

static int back;            // 이번 화면 그림을 채우는 뱅크 (0 = VRAM B, 1 = VRAM D)
static bool back_open, scene_ready;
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
}

void r3_end(void) { tex_off(); scene_ready = true; }
// 그림을 채운 뱅크를 텍스처로 되돌리고 화면 바꾸기를 신청한다. 다음 수직 귀선에 자리·그림이 함께 바뀐다
HOT void r3_present(void) {
    if (back_open) { if (back) vramSetBankD(VRAM_D_TEXTURE_SLOT1); else vramSetBankB(VRAM_B_TEXTURE_SLOT0); back_open = false; }
    if (up_us > r3_flush_dbg[0]) r3_flush_dbg[0] = up_us;
    up_us = 0;
    if (!scene_ready) return;   // 이번에 그린 게 없으면 지금 화면을 그대로 둔다
    scene_ready = false;
    glFlush(GL_TRANS_MANUALSORT);   // 반투명(스프라이트 테두리)도 그린 순서대로
}

HOT static void fmt(int alpha) {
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

static inline void vtx(V2 p, v16 z) { glVertex3v16(cx16(p.x), cx16(p.y), z); }
static inline void vtxi(v16 x, v16 y, v16 z) { glVertex3v16(x, y, z); }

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
}

int r3_tex_place(int frame, int w, int h, int *u, int *v) { return tp_place(frame, w, h, u, v); }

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
