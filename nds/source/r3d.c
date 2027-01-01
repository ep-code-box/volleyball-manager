#include <string.h>
#include <math.h>
#include <nds.h>
#include "task.h"
#include "r3d.h"
#include "sprite_data.h"
#include "texpack.h"

#ifdef M3D
static bool cut_on;
#define HOT2D      // 그림 선수를 올리고 그리는 함수는 이야기 화면만 쓴다: 빠른 메모리(ITCM) 1.7KB 를 경기 쪽에 비워 준다
#else
#define HOT2D HOT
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
#ifdef M3D
    r3_live_wait();
#endif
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
static int use_slot; static bool use_on;
int r3_actor_slot(void) { const int z = zi; zi += 1100; return z; }
void r3_actor_use(int slot) { use_slot = slot; use_on = true; }
void r3_actor(const V2 q[4], bool flip, const R3Actor *a) {
    if (!r3_live_on()) return;
    if (use_on) { int z = use_slot; use_on = false; r3_live_depth(&z); } else r3_live_depth(&zi);
    r3_live_draw(q, flip, a);
    tex_on = true; cur_alpha = -1;
}
#endif

void r3_end(void) {
#ifdef M3D
    tex_on = false;      // 선수 묶음이 아직 나가는 중일 수 있다: 그림 끄기는 r3_present 의 끝 묶음에 들어 있다
#else
    tex_off();
#endif
    scene_ready = true;
#ifdef M3D
    // L 표시: 이번 화면이 쓴 면 과 꼭짓점의 어림 (한도 2048·6144). 실제 기기에서는 아래 r3_present 가 칩이 센 값으로 바꾼다. 넘치면 나중에 그린 것부터 사라진다
    if (r3_live_on()) { uint32_t n = (uint32_t)r3_live_polys(), v = (uint32_t)r3_live_verts(); if (n > r3_flush_dbg[0]) r3_flush_dbg[0] = n; if (n > r3_peak) r3_peak = n; if (v > r3_flush_dbg[1]) r3_flush_dbg[1] = v; }
#endif
}
// 그림을 채운 뱅크를 텍스처로 되돌리고 화면 바꾸기를 신청한다. 다음 수직 귀선에 자리·그림이 함께 바뀐다
HOT2D void r3_present(void) {
    if (back_open) { if (back) vramSetBankD(VRAM_D_TEXTURE_SLOT1); else vramSetBankB(VRAM_B_TEXTURE_SLOT0); back_open = false; }
#ifndef M3D
    if (up_us > r3_flush_dbg[0]) r3_flush_dbg[0] = up_us;
#endif
    up_us = 0;
    if (!scene_ready) return;   // 이번에 그린 게 없으면 지금 화면을 그대로 둔다
    scene_ready = false;
    if (cut_wait && !--cut_wait) setBrightness(1, 0);
#ifdef M3D
    if (r3_live_on() && !r3_gx_busy && !(GFX_STATUS & (1 << 27)) && GFX_POLYGON_RAM_USAGE) { r3_hw[0] = maxi(r3_hw[0], GFX_POLYGON_RAM_USAGE); r3_hw[1] = maxi(r3_hw[1], GFX_VERTEX_RAM_USAGE); if (GFX_CONTROL & (1 << 12)) { r3_hw[2]++; GFX_CONTROL |= 1 << 12; } }
#endif
    // 반투명(스프라이트 테두리)도 그린 순서대로
#ifdef M3D
    static uint32_t tail[4] __attribute__((aligned(32))) = {3, 0x502A, 0, GL_TRANS_MANUALSORT};      // 그림 끄기, 화면 바꾸기: 선수 묶음들 뒤에 줄 세운다
    static bool sent;
    if (!sent) { sent = true; DC_FlushRange(tail, sizeof(tail)); }
    r3_live_list(tail, 0, 0);
#else
    glFlush(GL_TRANS_MANUALSORT);
#endif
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
HOT __attribute__((noinline)) static v16 cx16(float x) {
    int v = f2q(x, 5);   // (int)(x * 32). 1.0 = 128px → ±1000px 까지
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

void r3_tri(V2 a, V2 b, V2 c, Col col, int alpha) {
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
void r3_quad_g(V2 a, V2 b, V2 c, V2 d, Col ca, Col cb, Col cc, Col cd) {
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

void r3_rect(float x, float y, float w, float h, Col col, int alpha) {
    r3_quad(v2(x, y), v2(x + w, y), v2(x + w, y + h), v2(x, y + h), col, alpha);
}

HOT __attribute__((noinline)) static int px12(float x) { return f2q(x, 12); }      // 픽셀 → 1/4096 픽셀
static inline v16 q16x(int q) { const int v = q / 128; return v > 32000 ? 32000 : v < -32000 ? -32000 : v; }      // 1/4096 픽셀 → 칩 좌표
#define VQ(px, py) vtxi(q16x(px), q16x(py), z)
// 선의 옆 방향(1/65536). 너무 짧으면 거짓
static inline __attribute__((always_inline)) bool line_side(int dx, int dy, int *nx, int *ny) {
    const uint64_t l2 = (uint64_t)((int64_t)dx * dx + (int64_t)dy * dy);
    if (l2 < 1678) return false;      // 0.0001 픽셀²
    const int l = (int)sqrt64q(l2);
    *nx = div64q((int64_t)-dy << 16, l); *ny = div64q((int64_t)dx << 16, l);
    return true;
}
// 소프트 AA 선: 가운데 불투명 + 양옆에 반투명 띠 (하드웨어 AA 가 없는 에뮬레이터에서도 계단이 부드럽게). 셈은 1/4096 픽셀 정수로
HOT void r3_line_aa(float x0, float y0, float x1, float y1, float w, Col col) {
    const int ax = px12(x0), ay = px12(y0), bx = px12(x1), by = px12(y1), h = f2q(w, 11); int nx, ny;
    if (!line_side(bx - ax, by - ay, &nx, &ny)) return;
    const int hx = nx * h >> 16, hy = ny * h >> 16, gx = hx + (nx >> 4), gy = hy + (ny >> 4);
    fmt(31);
    v16 z = nextz();
    glBegin(GL_QUADS);
    glColor3b(col.r, col.g, col.b);
    VQ(ax + hx, ay + hy); VQ(bx + hx, by + hy); VQ(bx - hx, by - hy); VQ(ax - hx, ay - hy);
    glEnd();
    fmt(12);
    z = nextz();
    glBegin(GL_QUADS);
    glColor3b(col.r, col.g, col.b);
    VQ(ax + hx, ay + hy); VQ(bx + hx, by + hy); VQ(bx + gx, by + gy); VQ(ax + gx, ay + gy);
    VQ(ax - hx, ay - hy); VQ(bx - hx, by - hy); VQ(bx - gx, by - gy); VQ(ax - gx, ay - gy);
    glEnd();
}

HOT void r3_line(float x0, float y0, float x1, float y1, float w, Col col, int alpha) {
    const int ax = px12(x0), ay = px12(y0), bx = px12(x1), by = px12(y1), h = f2q(w, 11); int nx, ny;
    if (!line_side(bx - ax, by - ay, &nx, &ny)) return;
    const int hx = nx * h >> 16, hy = ny * h >> 16;
    fmt(alpha);
    v16 z = nextz();
    glBegin(GL_QUADS);
    glColor3b(col.r, col.g, col.b);
    VQ(ax + hx, ay + hy); VQ(bx + hx, by + hy); VQ(bx - hx, by - hy); VQ(ax - hx, ay - hy);
    glEnd();
}

#ifdef M3D
// 꼭짓점은 1/4 로 줄여 넣고(±8m 가 한도라 ±32m 까지) 식은 32배로 키운다: 칩의 소수점 아래 12비트를 알뜰히 쓴다
static int32_t cam_m[4][3];
void r3_cam_begin(const float m[3][4]) {
    for (int k = 0; k < 3; k++) for (int i = 0; i < 4; i++) cam_m[i][k] = (int32_t)(m[k][i] * (i < 3 ? 4 * 32 * 4096.0f : 32 * 4096.0f));
    fmt(31);
    glMatrixMode(GL_PROJECTION); glPushMatrix();
}
void r3_cam_layer(void) {
    const int nz = -4200 - ((nextz() * 1037) >> 12);      // 화면 좌표로 그릴 때와 같은 깊이 (r3_begin 의 glOrthof32)
    for (int i = 0; i < 4; i++) { MATRIX_LOAD4x4 = cam_m[i][0]; MATRIX_LOAD4x4 = cam_m[i][1]; MATRIX_LOAD4x4 = (int32_t)((int64_t)cam_m[i][2] * nz >> 12); MATRIX_LOAD4x4 = cam_m[i][2]; }
}
HOTRAM GP r3_cam_point(float x, float y, float z, Col c) {
    GP g = {(int16_t)(x * 1024), (int16_t)(y * 1024), (int16_t)(z * 1024), 0, c}; int v[3];
    for (int k = 0; k < 3; k++) v[k] = (cam_m[0][k] >> 8) * g.x + (cam_m[1][k] >> 8) * g.y + (cam_m[2][k] >> 8) * g.z + (cam_m[3][k] << 4);
    g.out = (uint8_t)((v[0] < -v[2]) | (v[0] > v[2]) << 1 | (v[1] < -v[2]) << 2 | (v[1] > v[2]) << 3);
    return g;
}
HOTRAM void r3_cam_face(const GP *a, const GP *b, const GP *c, const GP *d) {
    if (a->out & b->out & c->out & d->out) return;      // 네 점이 모두 화면의 한쪽 밖이다
    const GP *q[4] = {a, b, c, d};
    glBegin(GL_QUADS);
    for (int i = 0; i < 4; i++) { glColor3b(q[i]->c.r, q[i]->c.g, q[i]->c.b); vtxi(q[i]->x, q[i]->y, q[i]->z); }
    glEnd();
}
void r3_cam_end(void) { glPopMatrix(1); glMatrixMode(GL_MODELVIEW); }
#endif

// 원 꼭짓점 표 (FPU가 없어서 매번 sin/cos 계산하면 느리다)
static int16_t I8[9][2], I12[13][2];   // 4096 = 1
static void circle_tables(void) {
    for (int i = 0; i <= 8; i++) {
        I8[i][0] = (int16_t)(cosf(6.2831853f * i / 8) * 4096); I8[i][1] = (int16_t)(sinf(6.2831853f * i / 8) * 4096);
    }
    for (int i = 0; i <= 12; i++) { I12[i][0] = (int16_t)(cosf(6.2831853f * i / 12) * 4096); I12[i][1] = (int16_t)(sinf(6.2831853f * i / 12) * 4096); }
}

HOT void r3_ellipse_i(int ox, int oy, int ax, int ay, int seg, Col col, int alpha) {
    const int16_t (*T)[2] = seg == 12 ? (const int16_t (*)[2])I12 : (const int16_t (*)[2])I8;
    fmt(alpha);
    v16 z = nextz();
    // 중심 + 이웃 세 점 = 볼록 사각형. 삼각형보다 꼭짓점이 적다. 점은 정수로 계산 (그림자 13개가 1.5ms 걸렸다)
    v16 X[13], Y[13];
    for (int i = 0; i <= seg; i++) { X[i] = (v16)(ox + ((T[i][0] * ax) >> 12)); Y[i] = (v16)(oy + ((T[i][1] * ay) >> 12)); }
    glBegin(GL_QUADS);
    glColor3b(col.r, col.g, col.b);
    for (int i = 0; i < seg; i += 2) {
        vtxi((v16)ox, (v16)oy, z); vtxi(X[i], Y[i], z); vtxi(X[i + 1], Y[i + 1], z); vtxi(X[i + 2], Y[i + 2], z);
    }
    glEnd();
}
void r3_ellipse(float cx, float cy, float rx, float ry, Col col, int alpha) {
    if (rx < 0.3f) return;
    r3_ellipse_i(cx16(cx), cx16(cy), cx16(rx), cx16(ry), rx > 6 ? 12 : 8, col, alpha);
}

void r3_circle(float cx, float cy, float r, Col col, int alpha) { r3_ellipse(cx, cy, r, r, col, alpha); }

// 변형 타원: r3_ellipse 와 같은 묶음 사각형 4개 (한 번의 glBegin). 꼭짓점은 단위원 표 I8 에 행렬을 곱한다
HOTRAM void r3_ellipse_m(float cx, float cy, float r, const float *m, Col col, int alpha) {
    if (r < 0.3f) return;
    fmt(alpha);
    v16 z = nextz();
    v16 X[9], Y[9];
    const int ox = f2q(cx, 12), oy = f2q(cy, 12), rq = f2q(r, 12), m0 = mulsh(f2q(m[0], 12), rq, 12), m1 = mulsh(f2q(m[1], 12), rq, 12), m2 = mulsh(f2q(m[2], 12), rq, 12), m3 = mulsh(f2q(m[3], 12), rq, 12);
    for (int i = 0; i <= 8; i++) { X[i] = q16x(ox + ((m0 * I8[i][0] + m1 * I8[i][1]) >> 12)); Y[i] = q16x(oy + ((m2 * I8[i][0] + m3 * I8[i][1]) >> 12)); }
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
    GX_WAIT;
    vramSetBankB(VRAM_B_LCD);
    vramSetBankD(VRAM_D_LCD);
#ifdef M3D
    if (!r3_live_on())      // 3D 선수 그림으로 곧 다시 채울 때는 지우지 않는다
#endif
    { dmaFillHalfWords(0, VRAM_B, 128 * 1024); dmaFillHalfWords(0, VRAM_D, 128 * 1024); }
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
HOT2D void r3_tex_put(const uint8_t *px, int w, int h, int u, int v) {
    uint32_t t0 = cpuGetTiming();
    GX_WAIT;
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
    GX_WAIT;
    vramSetBankE(VRAM_E_LCD);
    DC_FlushRange(pals, count * SPR_PAL_COLORS * 2);
    dmaCopy(pals, VRAM_E, count * SPR_PAL_COLORS * 2);
    vramSetBankE(VRAM_E_TEX_PALETTE);
}

#define TEX_FMT ((6u << 20) | (5u << 23) | (1u << 26))   // 512x256, A3I5 (색 32 + 알파 8단계)
static uint32_t tex_base;   // 텍스처 뱅크 시작 주소 (8바이트 단위)
void r3_sprite_bank(void) { tex_base = back ? (0x20000u >> 3) : 0; }

HOT2D void r3_sprite(const V2 q[4], float u0, float v0, float u1, float v1, int pal, int alpha) {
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
#include <malloc.h>
#define CUT_PAL0 0x1000   // 팔레트 뱅크에서 선수 팔레트(2KB) 다음 자리
typedef struct { int16_t p[3]; int8_t n[3], pad; uint8_t b[3], w[3]; } CutVert;
typedef struct { uint16_t v; int16_t s, t; } CutCorner;
typedef struct { uint32_t nt; uint16_t tw, th; uint32_t off; uint8_t pal[16][4]; } CutPart;
typedef struct { uint32_t st; uint16_t at, n; } CutStrip;      // 그림 자리, cpos 안의 자리(바이트), 1 = 새 띠의 첫 점
typedef struct { int nv, nt, np; CutVert *v; CutCorner *t; CutStrip *s; int ns[5]; CutPart part[4]; uint32_t fmt[4]; int pal[4]; } CutModel;      // s: 부분마다 ns[부분]~ns[부분+1]
static CutModel cm[3];
static uint8_t *cfr;       // 자세마다: 초점거리·공·뼈 행렬
static int cnf, cnb;
static uint32_t *cpos;     // 이번 화면의 꼭짓점: 칩에 쓸 두 낱말씩 (자리, 띠 자리)
static struct { const CutModel *c; float frame; int rim; } cpos_of;      // cpos 에 든 자세. 멈춘 자세(유리·타격·이름표)는 다시 셈하지 않는다
static int16_t (*cmat)[12];
static bool cut_on;
#define CFR_SIZE (16 + cnb * 24)
void r3_cut_free(void) {
    for (int i = 0; i < 3; i++) { free(cm[i].v); free(cm[i].t); free(cm[i].s); }
    memset(cm, 0, sizeof(cm));
    free(cfr); free(cpos); free(cmat); cfr = NULL; cpos = NULL; cmat = NULL; cpos_of.c = NULL;
    if (cut_on) { glDisable(GL_OUTLINE); glEnable(GL_ANTIALIAS); r3_tex_init(0); }
    cut_on = false;
}
static bool rd(FILE *f, uint32_t off, void *d, uint32_t n) {
    bool ok = fseek(f, (long)off, SEEK_SET) == 0;
    for (uint32_t o = 0; ok && o < n; o += 4096) { const uint32_t k = n - o < 4096 ? n - o : 4096; ok = fread((uint8_t *)d + o, 1, k, f) == k; task_breath(); }
    return ok;
}
// 삼각형들을 이어지는 띠로 보낸다: 낱개로는 점이 면마다 셋인데 띠로는 한둘이면 된다. 잇는 차례는 미리 구해 둔 표(tools/mkcutstrip.py)를 읽고, 표가 없거나 맞지 않으면 낱개 그대로다
static bool cut_strips(CutModel *c, FILE *g, int k) {
    struct { uint32_t at; uint16_t n[4]; } h; uint16_t *ix = NULL; int n = 0;
    if (g && rd(g, 8 + (uint32_t)k * sizeof(h), &h, sizeof(h))) {
        n = h.n[0] + h.n[1] + h.n[2] + h.n[3];
        if (!(ix = malloc((size_t)n * 2)) || !rd(g, h.at, ix, (uint32_t)n * 2)) { free(ix); ix = NULL; }
    }
    if (!ix) { n = c->nt * 3; for (int p = 0; p < 4; p++) h.n[p] = (uint16_t)(p < c->np ? c->part[p].nt * 3 : 0); }
    CutStrip *s = c->s = malloc((size_t)n * sizeof(CutStrip));
    for (int i = 0; s && i < n; i++) {
        const int j = ix ? ix[i] : i % 3 ? i : i | 0x8000; const CutCorner *a = &c->t[j & 0x7FFF];
        if ((i & 511) == 511) task_breath();
        s[i] = (CutStrip){(uint16_t)a->s | (uint32_t)(uint16_t)a->t << 16, (uint16_t)(a->v * 16), (uint16_t)(j >> 15)};
    }
    c->ns[0] = 0; for (int p = 0; p < 4; p++) c->ns[p + 1] = c->ns[p] + h.n[p];
    free(ix); free(c->t); c->t = NULL;
    return s != NULL;
}
bool r3_cut_load(int kind, const uint8_t jersey[3], const uint8_t hair[3], int skin, int num, int kit, const Look *look) {
    (void)num; int style = look->hair;
    GX_WAIT;
    r3_cut_free();
    FILE *f = fopen("nitro:/cut3d.bin", "rb");
    if (!f) return false;
    setvbuf(f, NULL, _IONBF, 0);
    uint32_t h[6 + 3 * LOOK_HAIRS];      // 표지·장수·뼈·자세 자리, 옷 표, 장비 구역 그림, 모델 표
    bool ok = rd(f, 0, h, sizeof(h)) && h[0] == 0x44335443;
    if (ok) { cnf = CUT_KIND_FRAMES; cnb = (int)h[2]; ok = (cfr = malloc((size_t)cnf * CFR_SIZE)) && rd(f, h[3] + (uint32_t)(kind * cnf * CFR_SIZE), cfr, (uint32_t)(cnf * CFR_SIZE)); }
    FILE *g = fopen("nitro:/cutstrip.bin", "rb"); uint32_t gh[2];
    if (g) { setvbuf(g, NULL, _IONBF, 0); fseek(f, 0, SEEK_END); if (fread(gh, 4, 2, g) != 2 || gh[0] != 0x54535443 || gh[1] != (uint32_t)ftell(f)) { fclose(g); g = NULL; } }
    int maxv = 0;
    for (int m = 0; ok && m < 3; m++) {
        uint32_t q[5];
        ok = rd(f, h[6 + style * 3 + m], q, 20) && q[4] <= 4;
        if (!ok) break;
        CutModel *c = &cm[m];
        c->nv = (int)q[0]; c->nt = (int)q[1]; c->np = (int)q[4];
        maxv = maxi(maxv, c->nv);
        ok = (c->v = malloc((size_t)c->nv * sizeof(CutVert))) && (c->t = malloc((size_t)c->nt * 3 * sizeof(CutCorner))) && rd(f, q[2], c->v, (uint32_t)c->nv * sizeof(CutVert)) &&
             rd(f, q[3], c->t, (uint32_t)c->nt * 3 * sizeof(CutCorner)) && rd(f, h[6 + style * 3 + m] + 20, c->part, (uint32_t)c->np * sizeof(CutPart)) && cut_strips(c, g, style * 3 + m);
        task_breath();
    }
    if (g) fclose(g);
    ok = ok && (cpos = memalign(32, (size_t)maxv * 16)) && (cmat = malloc((size_t)cnb * 24));
    uint8_t *tmp = ok ? malloc(16384) : NULL;      // 뒤쪽 절반은 장비 구역
    if (!tmp) { fclose(f); r3_cut_free(); return false; }
    setBrightness(1, 16); if (task_inside()) task_pause(); else swiWaitForVBlank();      // 뱅크를 갈아 끼우는 동안 앞 화면의 선수가 깨져 보인다: 하얗게 번쩍여 덮고 첫 장면을 낼 때 걷는다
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
                DC_FlushRange(tmp, k); dmaCopyWords(3, tmp, dst + o, k); task_breath();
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
// (noinline: 부르는 쪽에 합쳐지면 빠른 메모리를 벗어나 보통 메모리의 Thumb 코드가 된다)
#define XY(x, y) ((uint32_t)(uint16_t)(x) | (uint32_t)(y) << 16)
HOT static __attribute__((noinline)) void cut_skin(const CutModel *c, int rim) {
    const CutVert *v = c->v;
    uint32_t *o = cpos;
    for (int i = c->nv; i--; v++, o += 4) {
        const int px = v->p[0], py = v->p[1], pz = v->p[2];
        const int16_t *m = cmat[v->b[0]]; int w = v->w[0];
        int x = ((m[0] * px + m[1] * py + m[2] * pz) >> 12) + m[3], y = ((m[4] * px + m[5] * py + m[6] * pz) >> 12) + m[7], z = ((m[8] * px + m[9] * py + m[10] * pz) >> 12) + m[11];
        if (w != 128) {
            x *= w; y *= w; z *= w;
            for (int k = 1; k < 3 && (w = v->w[k]) != 0; k++) {
                const int16_t *q = cmat[v->b[k]];
                x += (((q[0] * px + q[1] * py + q[2] * pz) >> 12) + q[3]) * w;
                y += (((q[4] * px + q[5] * py + q[6] * pz) >> 12) + q[7]) * w;
                z += (((q[8] * px + q[9] * py + q[10] * pz) >> 12) + q[11]) * w;
            }
            x >>= 7; y >>= 7; z >>= 7;
        }
        x = (int16_t)x; y = (int16_t)y; z = (int16_t)z;
        o[0] = XY(x, y); o[1] = (uint16_t)z;
        if (rim) {
            const int nx = v->n[0], ny = v->n[1], nz = v->n[2], d = (-z * rim) >> 12;      // 이 깊이에서의 띠 두께
            x = (int16_t)(x + ((((m[0] * nx + m[1] * ny + m[2] * nz) >> 12) * d) >> 7));
            y = (int16_t)(y + ((((m[4] * nx + m[5] * ny + m[6] * nz) >> 12) * d) >> 7));
            z = (int16_t)(z + ((((m[8] * nx + m[9] * ny + m[10] * nz) >> 12) * d) >> 7));
            x += x / 40; y += y / 40; z += z / 40;      // 보이는 자리는 그대로 두고 깊이만 몸 뒤로: 겹친 천 사이로 띠가 비집고 나오지 않게
            o[2] = XY(x, y); o[3] = (uint16_t)z;
        }
    }
}
HOT static __attribute__((noinline)) void cut_tris(const CutStrip *s, const CutStrip *e, bool rim, bool tex) {
    const uint8_t *base = (const uint8_t *)(cpos + (rim ? 2 : 0));
    for (; s < e; s++) {
        if (s->n) GFX_BEGIN = GL_TRIANGLE_STRIP;
        const uint32_t *p = (const uint32_t *)(base + s->at);
        if (tex) GFX_TEX_COORD = s->st;
        GFX_VERTEX16 = p[0]; GFX_VERTEX16 = p[1];
    }
    glEnd();
}
// 자세를 셈해 cpos 에 담는다. 돌려주는 값은 그 자세의 초점 거리. 한가한 장에 다음 장면의 자세로 미리 불러 두면 그 장면의 첫 장이 가볍다
static float cut_pose(const CutModel *c, const CutView *v) {
    const uint8_t *a = cframe(v->frame), *b = cframe(v->frame >= 19 ? (int)v->frame : v->frame + 1);
    int u = (int)((v->frame - (int)v->frame) * 256);
    const int16_t *ma = (const int16_t *)(a + 16), *mb = (const int16_t *)(b + 16);
    float fo = lerpf(((const float *)a)[0], ((const float *)b)[0], u * (1 / 256.0f));
    const int rim = v->rim_px > 0 ? (int)(v->rim_px * 4096 / (fo * v->scale)) : 0;
    if (cpos_of.c != c || cpos_of.frame != v->frame || (rim && cpos_of.rim != rim)) {
        int16_t *mo = &cmat[0][0];
        for (int i = 0; i < cnb * 12; i++) mo[i] = (int16_t)(ma[i] + (((mb[i] - ma[i]) * u) >> 8));
        cut_skin(c, rim);
        cpos_of.c = c; cpos_of.frame = v->frame; cpos_of.rim = rim;
    }
    return fo;
}
void r3_cut_warm(const CutView *v) { if (cm[v->shot].s) cut_pose(&cm[v->shot], v); }
void r3_cut_char(int view, const CutView *v, const V2 *clip, int n) {
    (void)view; (void)clip; (void)n;
    const CutModel *c = &cm[v->shot];
    if (!c->s) return;
    int p0 = v->shot == CUT_EYE ? 1 : 0;      // 눈 장면에서는 몸(첫 부분)을 그리지 않는다: 든 팔이 띠 끝에 걸린다
    const float fo = cut_pose(c, v), s = v->scale;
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
        cut_tris(c->s, c->s + c->ns[4], true, false);
    }
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_BACK | POLY_ID(1));
    if (v->sil) { GFX_TEX_FORMAT = 0; glColor3b(v->fill.r, v->fill.g, v->fill.b); cut_tris(c->s, c->s + c->ns[4], false, false); }
    else {
        glColor3b(255, 255, 255);
        for (int p = p0; p < c->np; p++) { GFX_TEX_FORMAT = c->fmt[p]; GFX_PAL_FORMAT = (uint32_t)c->pal[p]; cut_tris(c->s + c->ns[p], c->s + c->ns[p + 1], false, true); }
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
