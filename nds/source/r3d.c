#include <string.h>
#include <math.h>
#include <nds.h>
#include "r3d.h"
#include "sprite_data.h"

static int zi;   // 그린 순서 → 깊이 (나중에 그린 것이 앞)
static int cur_alpha = -1, trans_id = 1;
static bool tex_on;
static inline void tex_off(void) {
    if (tex_on) { GFX_TEX_FORMAT = 0; tex_on = false; }
}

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

void r3_begin(void) {
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrthof32(0, inttof32(2), floattof32(1.5f), 0, floattof32(0.1f), inttof32(8));
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    zi = -31000;
    cur_alpha = -1;
}

void r3_end(void) { tex_off(); glFlush(GL_TRANS_MANUALSORT); }   // 반투명(스프라이트 테두리)도 그린 순서대로



static void fmt(int alpha) {
    tex_off();
    if (alpha >= 31) {
        if (cur_alpha != 31) glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(0));
        cur_alpha = 31;
    } else {
        trans_id = trans_id % 60 + 1;   // 반투명끼리 같은 ID면 겹쳐 그려지지 않는다
        glPolyFmt(POLY_ALPHA(alpha < 1 ? 1 : alpha) | POLY_CULL_NONE | POLY_ID(trans_id));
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

static v16 nextz(void) {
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

void r3_quad(V2 a, V2 b, V2 c, V2 d, Col col, int alpha) {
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

void r3_rect(float x, float y, float w, float h, Col col, int alpha) {
    r3_quad(v2(x, y), v2(x + w, y), v2(x + w, y + h), v2(x, y + h), col, alpha);
}

// 소프트 AA 선: 가운데 불투명 + 양옆에 반투명 띠 두 겹 (하드웨어 AA 가 없는 에뮬레이터에서도 계단이 부드럽게)
void r3_line_aa(float x0, float y0, float x1, float y1, float w, Col col) {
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

void r3_line(float x0, float y0, float x1, float y1, float w, Col col, int alpha) {
    float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
    if (l2 < 0.0001f) return;
    float k = w * 0.5f / sqrtf(l2);   // 나눗셈 한 번
    float nx = -dy * k, ny = dx * k;
    r3_quad(v2(x0 + nx, y0 + ny), v2(x1 + nx, y1 + ny), v2(x1 - nx, y1 - ny), v2(x0 - nx, y0 - ny), col, alpha);
}

// 원 꼭짓점 표 (FPU가 없어서 매번 sin/cos 계산하면 느리다)
static float C8[9][2], C12[13][2];
static void circle_tables(void) {
    for (int i = 0; i <= 8; i++) { C8[i][0] = cosf(6.2831853f * i / 8); C8[i][1] = sinf(6.2831853f * i / 8); }
    for (int i = 0; i <= 12; i++) { C12[i][0] = cosf(6.2831853f * i / 12); C12[i][1] = sinf(6.2831853f * i / 12); }
}

void r3_ellipse(float cx, float cy, float rx, float ry, Col col, int alpha) {
    if (rx < 0.3f) return;
    int seg = rx > 6 ? 12 : 8;
    float (*T)[2] = seg == 12 ? C12 : C8;
    fmt(alpha);
    v16 z = nextz();
    // 중심 + 이웃 세 점 = 볼록 사각형. 삼각형보다 꼭짓점이 적다
    v16 X[13], Y[13];
    for (int i = 0; i <= seg; i++) { X[i] = cx16(cx + T[i][0] * rx); Y[i] = cx16(cy + T[i][1] * ry); }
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
void r3_ellipse_m(float cx, float cy, float r, const float *m, Col col, int alpha) {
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

static bool in_tri(V2 p, V2 a, V2 b, V2 c) {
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

// VRAM B·D 각 512×256 A3I5. 최대 160×128 칸 6개씩, 실제 자세 영역만 전송한다.
#define MAX_SLOTS SLOT_TOTAL
static const uint8_t *pending[MAX_SLOTS];
static uint8_t pending_w[MAX_SLOTS], pending_h[MAX_SLOTS];
static uint8_t resident_w[MAX_SLOTS], resident_h[MAX_SLOTS];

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
    vramSetBankB(VRAM_B_LCD);
    vramSetBankD(VRAM_D_LCD);
    dmaFillHalfWords(0, VRAM_B, 128 * 1024);
    dmaFillHalfWords(0, VRAM_D, 128 * 1024);
    memset(resident_w, 0, sizeof(resident_w));
    memset(resident_h, 0, sizeof(resident_h));
    (void)hair;   // 머리 장식 타일은 쓰지 않는다 (그림에 머리카락 포함)
    vramSetBankB(VRAM_B_TEXTURE_SLOT0);   // 텍스처 주소 0
    vramSetBankD(VRAM_D_TEXTURE_SLOT1);   // 텍스처 주소 0x20000
}

void r3_slot_set(int slot, const uint8_t *frame, int w, int h) {
    if (slot >= 0 && slot < MAX_SLOTS && w > 0 && w <= SLOT_W && h > 0 && h <= SLOT_H) {
        pending[slot] = frame; pending_w[slot] = w; pending_h[slot] = h;
    }
}

// 빈 최대 칸 전체를 복사하지 않고 실제 자세 영역만 보내 전송량을 줄인다.
uint32_t r3_flush_dbg[2];
#define FLUSH_MAX SLOT_TOTAL   // 영역 크기가 달라지므로 새 프레임을 일부만 올리면 이전 그림의 잔상이 보인다
void r3_stream_flush(void) {
    bool any[2] = {false, false};
    static int rr;   // 다음에 먼저 볼 칸 (밀린 칸이 굶지 않게 돌아가며)
    const uint8_t *now[MAX_SLOTS] = {0};
    int cnt = 0;
    for (int k = 0; k < MAX_SLOTS && cnt < FLUSH_MAX; k++) {
        int i = (rr + k) % MAX_SLOTS;
        if (!pending[i]) continue;
        now[i] = pending[i];
        pending[i] = 0;
        any[slot_bank(i)] = true;
        cnt++;
        if (cnt == FLUSH_MAX) rr = (i + 1) % MAX_SLOTS;
    }
    if (!any[0] && !any[1]) return;
    if (any[0]) vramSetBankB(VRAM_B_LCD);
    if (any[1]) vramSetBankD(VRAM_D_LCD);
    extern uint32_t r3_flush_dbg[2];
    uint32_t t0 = cpuGetTiming();
    for (int i = 0; i < MAX_SLOTS; i++)
        if (now[i]) {
            uint16_t *base = (uint16_t *)(slot_bank(i) ? VRAM_D : VRAM_B);
            int u = (int)slot_u(i), v = (int)slot_v(i);
            int w = pending_w[i], h = pending_h[i];
            // 큰 자세에서 작은 자세로 바뀔 때 남은 옛 그림을 지운다.
            for (int y = 0; y < resident_h[i]; y++) {
                int x = y < h ? w : 0;
                if (x < resident_w[i])
                    dmaFillHalfWords(0, (uint8_t *)base + (v + y) * 512 + u + x, resident_w[i] - x);
            }
            copy_rect(base, now[i], u, v, w, h);
            resident_w[i] = w; resident_h[i] = h;
        }
    uint32_t dt_ = (cpuGetTiming() - t0) / 34;
    if (dt_ > r3_flush_dbg[0]) r3_flush_dbg[0] = dt_;
    r3_flush_dbg[1] += cnt;
    if (any[0]) vramSetBankB(VRAM_B_TEXTURE_SLOT0);
    if (any[1]) vramSetBankD(VRAM_D_TEXTURE_SLOT1);
}

void r3_pal_upload(const uint16_t *pals, int count) {
    vramSetBankE(VRAM_E_LCD);
    DC_FlushRange(pals, count * SPR_PAL_COLORS * 2);
    dmaCopy(pals, VRAM_E, count * SPR_PAL_COLORS * 2);
    vramSetBankE(VRAM_E_TEX_PALETTE);
}

#define TEX_FMT ((6u << 20) | (5u << 23) | (1u << 26))   // 512x256, A3I5 (색 32 + 알파 8단계)
static uint32_t tex_base;   // 텍스처 뱅크 시작 주소 (8바이트 단위)
void r3_sprite_bank(int bank) { tex_base = bank ? (0x20000u >> 3) : 0; }

void r3_sprite(const V2 q[4], float u0, float v0, float u1, float v1, int pal, int alpha) {
    static int spr_id;
    glPolyFmt(POLY_ALPHA(alpha) | POLY_CULL_NONE | POLY_ID(1 + (spr_id++ % 62)));   // 반투명 테두리끼리 겹쳐도 그려지게 스프라이트마다 다른 ID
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
