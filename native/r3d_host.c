// PC(Godot) 판 r3d: NDS 3D 하드웨어 대신 소프트웨어로 그린다 (nds/source/r3d.h 와 같은 API)
// 화면 좌표 256x192 를 R3_SCALE 배로 키운 RGBA 버퍼에 그린 순서대로 알파 섞기.
// 스프라이트는 A3I5 텍스처(색 번호 5비트 + 알파 3비트)를 쌍선형으로 읽어 NDS 보다 매끈하게.
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "r3d.h"
#include "sprite_data.h"
#include "live3d_data.h"
const uint8_t *r3_kit_rgb(int kit, bool libero) { return L3_KIT[kit].c[libero][0]; }
int r3_kit(const char *sn) { for (int i = 0; i < L3_KITS; i++) if (!strncmp(sn, L3_KIT[i].sn, 3)) return i; return 0; }

int r3_scale = 3;
static int FW, FH;
static float *fb;                       // RGBA float (0~1), 미리 곱한 알파
static uint8_t bank[2][512 * 256];      // 텍스처 뱅크 (A3I5)
static uint16_t tpal[64 * SPR_PAL_COLORS];   // NDS와 같은 선수별 팔레트 간격
static int cur_bank;
static int back;
#include "texpack.h"
uint32_t r3_flush_dbg[2];
int r3_gpu;        // 1 이면 GPU 모드 (아래 'GPU 모드' 설명)
static int gv_n;   // GPU 모드에서 이번 프레임 꼭짓점 수

float *r3_host_fb(int *w, int *h) { *w = FW; *h = FH; return fb; }

void r3_init(void) {
    FW = 256 * r3_scale; FH = 192 * r3_scale;
    free(fb);
    fb = calloc((size_t)FW * FH * 4, sizeof(float));
}

static int nactors;
void r3_begin(void) { gv_n = 0; nactors = 0; back = tp_begin(); if (!r3_gpu) memset(fb, 0, (size_t)FW * FH * 4 * sizeof(float)); }
static void shadow_flush(void);
void r3_end(void) { shadow_flush(); }

static inline float c15f(uint16_t c, int sh) { return ((c >> sh) & 31) / 31.0f; }

// 삼각형 채우기: 꼭짓점 색(rgb)·알파, 텍스처 좌표 (tex 가 있으면)
typedef struct { float x, y, r, g, b, u, v; } Vx;

static void sample(float u, float v, int pal, float out[4]) {   // 쌍선형, 미리 곱한 알파
    float fu = u - 0.5f, fv = v - 0.5f;
    int x0 = (int)floorf(fu), y0 = (int)floorf(fv);
    float tx = fu - x0, ty = fv - y0;
    float acc[4] = {0, 0, 0, 0};
    for (int k = 0; k < 4; k++) {
        int x = x0 + (k & 1), y = y0 + (k >> 1);
        float w = ((k & 1) ? tx : 1 - tx) * ((k >> 1) ? ty : 1 - ty);
        if (x < 0 || y < 0 || x >= 512 || y >= 256) continue;
        uint8_t t = bank[cur_bank][y * 512 + x];
        int a3 = t >> 5;
        if (!a3) continue;
        float a = a3 / 7.0f;
        uint16_t c = tpal[(pal * SPR_PAL_COLORS + (t & 31)) & (64 * SPR_PAL_COLORS - 1)];
        acc[0] += c15f(c, 0) * a * w; acc[1] += c15f(c, 5) * a * w; acc[2] += c15f(c, 10) * a * w; acc[3] += a * w;
    }
    memcpy(out, acc, sizeof(acc));
}

// ── GPU 모드 (2026-11-30 맥 최적화): 소프트웨어로 칠하지 않고 삼각형 목록만 기록해 Godot 가 GPU 로 그린다.
// 소프트웨어 칠하기가 프레임 시간의 85%(배율3 평균 7ms, 최악 13ms)였다. 목록은 Godot Variant 직렬화 형식으로 내보낸다
// (bytes_to_var 로 바로 PackedVector2Array·PackedColorArray 가 된다). 검사 도구(contact·core_shot)는 소프트웨어 그대로
#define GPU_MAXV (8192 * 3)
static float gv_pos[GPU_MAXV][2], gv_col[GPU_MAXV][4], gv_uv[GPU_MAXV][2];
static bool tex_dirty = true;
static void gpu_vert(Vx p, float alpha, bool tex, int pal) {
    if (gv_n >= GPU_MAXV) return;
    gv_pos[gv_n][0] = p.x; gv_pos[gv_n][1] = p.y;
    if (tex) {   // 텍스처: 색 자리에 팔레트 줄·뱅크·알파를 싣는다 (셰이더가 색 번호 → 팔레트)
        gv_col[gv_n][0] = (float)(pal & 63) / 255.0f; gv_col[gv_n][1] = (float)cur_bank; gv_col[gv_n][2] = 0; gv_col[gv_n][3] = alpha;
        gv_uv[gv_n][0] = p.u; gv_uv[gv_n][1] = p.v;
    } else {     // 단색: 미리 곱한 알파, UV 는 -1 (셰이더가 단색으로 구분)
        gv_col[gv_n][0] = p.r * alpha; gv_col[gv_n][1] = p.g * alpha; gv_col[gv_n][2] = p.b * alpha; gv_col[gv_n][3] = alpha;
        gv_uv[gv_n][0] = -1; gv_uv[gv_n][1] = -1;
    }
    gv_n++;
}
static void put_u32(uint8_t **o, uint32_t v) { memcpy(*o, &v, 4); *o += 4; }
// 내보내기: [PackedVector2Array 위치][PackedColorArray 색][PackedVector2Array UV] 각각 Variant 직렬화. 반환 바이트 수
int r3_gpu_export(uint8_t *out, int cap) {
    int need = 3 * 8 + gv_n * (8 + 16 + 8);
    if (cap < need) return 0;
    uint8_t *o = out;
    put_u32(&o, 35); put_u32(&o, (uint32_t)gv_n); memcpy(o, gv_pos, (size_t)gv_n * 8); o += gv_n * 8;
    put_u32(&o, 37); put_u32(&o, (uint32_t)gv_n); memcpy(o, gv_col, (size_t)gv_n * 16); o += gv_n * 16;
    put_u32(&o, 35); put_u32(&o, (uint32_t)gv_n); memcpy(o, gv_uv, (size_t)gv_n * 8); o += gv_n * 8;
    return (int)(o - out);
}
int r3_gpu_count(void) { return gv_n; }
// 텍스처 뱅크 두 장(512x256 A3I5) + 팔레트(64줄 x 32색 RGBA8). 바뀐 게 없으면 0
int r3_gpu_tex(uint8_t *out, int cap) {
    int need = 2 * 512 * 256 + 64 * 32 * 4;
    if (cap < need || !tex_dirty) return 0;
    memcpy(out, bank, 2 * 512 * 256);
    uint8_t *p = out + 2 * 512 * 256;
    for (int i = 0; i < 64 * 32; i++) {
        uint16_t c = tpal[(i / 32) * SPR_PAL_COLORS + (i % 32)];
        p[i * 4] = (uint8_t)(((c & 31) * 255) / 31); p[i * 4 + 1] = (uint8_t)((((c >> 5) & 31) * 255) / 31);
        p[i * 4 + 2] = (uint8_t)((((c >> 10) & 31) * 255) / 31); p[i * 4 + 3] = 255;
    }
    tex_dirty = false;
    return need;
}

static void tri(Vx a, Vx b, Vx c, float alpha, bool tex, int pal) {
    if (r3_gpu) { gpu_vert(a, alpha, tex, pal); gpu_vert(b, alpha, tex, pal); gpu_vert(c, alpha, tex, pal); return; }
    float S = (float)r3_scale;
    a.x *= S; a.y *= S; b.x *= S; b.y *= S; c.x *= S; c.y *= S;
    float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (fabsf(area) < 1e-6f) return;
    int x0 = (int)floorf(fminf(a.x, fminf(b.x, c.x))), x1 = (int)ceilf(fmaxf(a.x, fmaxf(b.x, c.x)));
    int y0 = (int)floorf(fminf(a.y, fminf(b.y, c.y))), y1 = (int)ceilf(fmaxf(a.y, fmaxf(b.y, c.y)));
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > FW) x1 = FW;
    if (y1 > FH) y1 = FH;
    float ia = 1.0f / area;
    for (int y = y0; y < y1; y++) {
        float py = y + 0.5f;
        for (int x = x0; x < x1; x++) {
            float px = x + 0.5f;
            float w0 = ((b.x - px) * (c.y - py) - (b.y - py) * (c.x - px)) * ia;
            float w1 = ((c.x - px) * (a.y - py) - (c.y - py) * (a.x - px)) * ia;
            float w2 = 1 - w0 - w1;
            if (w0 < -1e-5f || w1 < -1e-5f || w2 < -1e-5f) continue;
            float s[4];
            if (tex) {
                sample(a.u * w0 + b.u * w1 + c.u * w2, a.v * w0 + b.v * w1 + c.v * w2, pal, s);
                for (int k = 0; k < 4; k++) s[k] *= alpha;
            } else {
                s[3] = alpha;
                s[0] = (a.r * w0 + b.r * w1 + c.r * w2) * alpha;
                s[1] = (a.g * w0 + b.g * w1 + c.g * w2) * alpha;
                s[2] = (a.b * w0 + b.b * w1 + c.b * w2) * alpha;
            }
            if (s[3] <= 0.0f) continue;
            float *d = fb + ((size_t)y * FW + x) * 4, k = 1 - s[3];
            d[0] = s[0] + d[0] * k; d[1] = s[1] + d[1] * k; d[2] = s[2] + d[2] * k; d[3] = s[3] + d[3] * k;
        }
    }
}

static inline Vx vx(V2 p, Col c) { Vx o = {p.x, p.y, c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, 0, 0}; return o; }
static inline float al(int alpha) { return (alpha >= 31 ? 31 : (alpha < 1 ? 1 : alpha)) / 31.0f; }

void r3_tri(V2 a, V2 b, V2 c, Col col, int alpha) { tri(vx(a, col), vx(b, col), vx(c, col), al(alpha), false, 0); }

void r3_quad(V2 a, V2 b, V2 c, V2 d, Col col, int alpha) {
    // 한 다각형처럼: 두 삼각형이 맞닿는 대각선이 반투명에서 두 번 섞이지 않도록 (경계는 한쪽만 채운다: 근사)
    tri(vx(a, col), vx(b, col), vx(c, col), al(alpha), false, 0);
    tri(vx(a, col), vx(c, col), vx(d, col), al(alpha), false, 0);
}

void r3_quad_g(V2 a, V2 b, V2 c, V2 d, Col ca, Col cb, Col cc, Col cd) {
    tri(vx(a, ca), vx(b, cb), vx(c, cc), 1, false, 0);
    tri(vx(a, ca), vx(c, cc), vx(d, cd), 1, false, 0);
}

void r3_rect(float x, float y, float w, float h, Col col, int alpha) {
    r3_quad(v2(x, y), v2(x + w, y), v2(x + w, y + h), v2(x, y + h), col, alpha);
}

void r3_line(float x0, float y0, float x1, float y1, float w, Col col, int alpha) {
    float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
    if (l2 < 0.0001f) return;
    float k = w * 0.5f / sqrtf(l2), nx = -dy * k, ny = dx * k;
    r3_quad(v2(x0 + nx, y0 + ny), v2(x1 + nx, y1 + ny), v2(x1 - nx, y1 - ny), v2(x0 - nx, y0 - ny), col, alpha);
}

static V2 fx2(const int16_t *p) { return v2(p[0] / (float)R3_FX, p[1] / (float)R3_FX); }
void r3_quad_xy(const int16_t p[8], Col c) { r3_quad(fx2(p), fx2(p + 2), fx2(p + 4), fx2(p + 6), c, 31); }
void r3_quad_gxy(const int16_t p[8], Col a, Col b, Col c, Col d) { r3_quad_g(fx2(p), fx2(p + 2), fx2(p + 4), fx2(p + 6), a, b, c, d); }

void r3_line_aa(float x0, float y0, float x1, float y1, float w, Col col) {
    float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
    if (l2 < 0.0001f) return;
    float k = 1.0f / sqrtf(l2), nx = -dy * k, ny = dx * k, h = w * 0.5f, g = h + 1.0f;
    r3_quad(v2(x0 + nx * h, y0 + ny * h), v2(x1 + nx * h, y1 + ny * h), v2(x1 - nx * h, y1 - ny * h), v2(x0 - nx * h, y0 - ny * h), col, 31);
    r3_quad(v2(x0 + nx * h, y0 + ny * h), v2(x1 + nx * h, y1 + ny * h), v2(x1 + nx * g, y1 + ny * g), v2(x0 + nx * g, y0 + ny * g), col, 12);
    r3_quad(v2(x0 - nx * h, y0 - ny * h), v2(x1 - nx * h, y1 - ny * h), v2(x1 - nx * g, y1 - ny * g), v2(x0 - nx * g, y0 - ny * g), col, 12);
}

void r3_ellipse(float cx, float cy, float rx, float ry, Col col, int alpha) {
    if (rx < 0.3f) return;
    int seg = rx > 6 ? 24 : 16;   // PC 는 넉넉하게 (NDS 12/8)
    V2 c = v2(cx, cy);
    for (int i = 0; i < seg; i++) {
        float a0 = 6.2831853f * i / seg, a1 = 6.2831853f * (i + 1) / seg;
        r3_tri(c, v2(cx + cosf(a0) * rx, cy + sinf(a0) * ry), v2(cx + cosf(a1) * rx, cy + sinf(a1) * ry), col, alpha);
    }
}

void r3_circle(float cx, float cy, float r, Col col, int alpha) { r3_ellipse(cx, cy, r, r, col, alpha); }

void r3_ellipse_m(float cx, float cy, float r, const float *m, Col col, int alpha) {
    if (r < 0.3f) return;
    V2 c = v2(cx, cy);
    int seg = 16;
    for (int i = 0; i < seg; i++) {
        float a0 = 6.2831853f * i / seg, a1 = 6.2831853f * (i + 1) / seg;
        float c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
        r3_tri(c, v2(cx + r * (m[0] * c0 + m[1] * s0), cy + r * (m[2] * c0 + m[3] * s0)),
                  v2(cx + r * (m[0] * c1 + m[1] * s1), cy + r * (m[2] * c1 + m[3] * s1)), col, alpha);
    }
}


static float cross2(V2 o, V2 a, V2 b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); }
static bool in_tri(V2 p, V2 a, V2 b, V2 c) {
    float d1 = cross2(a, b, p), d2 = cross2(b, c, p), d3 = cross2(c, a, p);
    bool neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
    return !(neg && pos);
}

void r3_poly(const V2 *p, int n, Col col, int alpha) {   // 귀 자르기 (NDS 판과 같은 방식)
    if (n < 3 || n > 24) return;
    int idx[24], m = n;
    float area = 0;
    for (int i = 0; i < n; i++) { idx[i] = i; area += p[i].x * p[(i + 1) % n].y - p[(i + 1) % n].x * p[i].y; }
    float sgn = area > 0 ? 1.0f : -1.0f;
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
            r3_tri(a, b, c, col, alpha);
            for (int k = i; k < m - 1; k++) idx[k] = idx[k + 1];
            m--;
            cut = true;
            break;
        }
        if (!cut) break;
    }
    if (m >= 3) r3_tri(p[idx[0]], p[idx[1]], p[idx[2]], col, alpha);
}

void r3_tex_init(const uint8_t *hair) { (void)hair; tex_dirty = true; memset(bank, 0, sizeof(bank)); tp_reset(); }
int r3_tex_place(int frame, int w, int h, int *u, int *v) { return tp_place(frame, w, h, u, v); }
void r3_tex_put(const uint8_t *px, int w, int h, int u, int v) {   // NDS 와 같은 자리·같은 투명 띠
    uint8_t *b = bank[back];
    int gap = u + w + 4 <= TP_W ? 4 : 0;
    for (int y = 0; y < h; y++) { memcpy(b + (v + y) * TP_W + u, px + y * w, w); memset(b + (v + y) * TP_W + u + w, 0, gap); }
    if (v + h < TP_H) memset(b + (v + h) * TP_W + u, 0, w + gap);
    tex_dirty = true;
}

int r3_models;
static R3Actor actors[16];
static int nactors;
void r3_actor(const V2 q[4], bool flip, const R3Actor *a) {
    if (nactors >= 16) return;
    int k = nactors++, n0 = gv_n;
    actors[k] = *a;
    float u0 = (k % 4) / 4.0f, v0 = (k / 4) / 4.0f, u1 = u0 + 0.25f, v1 = v0 + 0.25f;   // 4x4 칸
    bool hero = a->hero > 0;      // 주인공은 한 칸을 크게 따로 그린 그림에서 읽는다 (players3d.gd hero)
    if (hero) { u0 = v0 = 0; u1 = v1 = 1; }
    if (flip) { float s = u0; u0 = u1; u1 = s; }
    r3_sprite(q, u0, v0, u1, v1, 0, 31);
    for (int i = n0; i < gv_n; i++) gv_col[i][1] = hero, gv_col[i][2] = 1;   // 셰이더가 모델 그림에서 읽게
}
// 그림자: 선수와 같은 칸을 검게 바닥 네모에 붙인다. 선수보다 먼저 그려야 하므로 따로 모았다가 r3_end 에서 표시해 둔 자리에 끼운다
static float sh_pos[96][2], sh_col[96][4], sh_uv[96][2];
static int sh_n, sh_at = -1;
void r3_shadow_mark(void) { sh_at = gv_n; sh_n = 0; }
void r3_actor_shadow(const V2 q[4], bool flip, float alpha) {
    if (!nactors || sh_at < 0 || sh_n + 6 > 96) return;
    int k = nactors - 1;
    float u0 = (k % 4) / 4.0f, v0 = (k / 4) / 4.0f, u1 = u0 + 0.25f, v1 = v0 + 0.25f;
    if (flip) { float s = u0; u0 = u1; u1 = s; }
    static const int T[6] = {0, 1, 2, 0, 2, 3};
    float U[4] = {u0, u1, u1, u0}, V[4] = {v0, v0, v1, v1};
    for (int i = 0; i < 6; i++, sh_n++) {
        int c = T[i];
        sh_pos[sh_n][0] = q[c].x; sh_pos[sh_n][1] = q[c].y; sh_uv[sh_n][0] = U[c]; sh_uv[sh_n][1] = V[c];
        sh_col[sh_n][0] = 1; sh_col[sh_n][1] = 0; sh_col[sh_n][2] = 1; sh_col[sh_n][3] = alpha;   // r = 1: 셰이더가 검은 그림자로
    }
}
static void shadow_flush(void) {
    if (sh_at >= 0 && sh_n && gv_n + sh_n <= GPU_MAXV) {
        size_t m = (size_t)(gv_n - sh_at);
        memmove(gv_pos + sh_at + sh_n, gv_pos + sh_at, m * sizeof(gv_pos[0])); memcpy(gv_pos + sh_at, sh_pos, (size_t)sh_n * sizeof(sh_pos[0]));
        memmove(gv_col + sh_at + sh_n, gv_col + sh_at, m * sizeof(gv_col[0])); memcpy(gv_col + sh_at, sh_col, (size_t)sh_n * sizeof(sh_col[0]));
        memmove(gv_uv + sh_at + sh_n, gv_uv + sh_at, m * sizeof(gv_uv[0])); memcpy(gv_uv + sh_at, sh_uv, (size_t)sh_n * sizeof(sh_uv[0]));
        gv_n += sh_n;
    }
    sh_at = -1; sh_n = 0;
}
int r3_actor_export(uint8_t *out) { memcpy(out, actors, (size_t)nactors * sizeof(R3Actor)); return nactors; }

void r3_pal_upload(const uint16_t *pals, int count) {
    if (count > 64) count = 64;
    memcpy(tpal, pals, (size_t)count * SPR_PAL_COLORS * 2);
    tex_dirty = true;
}

void r3_sprite_bank(void) { cur_bank = back; }

void r3_sprite(const V2 q[4], float u0, float v0, float u1, float v1, int pal, int alpha) {
    Vx a = {q[0].x, q[0].y, 1, 1, 1, u0, v0}, b = {q[1].x, q[1].y, 1, 1, 1, u1, v0};
    Vx c = {q[2].x, q[2].y, 1, 1, 1, u1, v1}, d = {q[3].x, q[3].y, 1, 1, 1, u0, v1};
    tri(a, b, c, al(alpha), true, pal);
    tri(a, c, d, al(alpha), true, pal);
}

// ─────────────────────────────── 3D 컷신 (cut3d.c): 선수는 Godot 이 원래 모델로 그린다 (scripts/cut3d.gd). 여기서는 무엇을 그릴지만 넘긴다
#include <stdio.h>
#include "cut3d.h"
typedef struct { float on, shot, frame, sil, fill[3], rim[3], rim_px, shadow[3], shx, shy; } CutOut;      // 16칸
static struct { float n, style, skin, num, jersey[3], hair[3], kit, leg, arm, band; CutOut v[2]; } cut_out;
static struct { float hips[3], cam[12], focal, ball[3]; } cut_fr[128];
static int cut_nf;
static int cut_kind;
bool r3_cut_load(int kind, const uint8_t j[3], const uint8_t h[3], int skin, int num, int kit, const Look *look) {
    if (!r3_models || !cut_nf) return false;
    memset(&cut_out, 0, sizeof(cut_out));
    cut_kind = kind;
    cut_out.n = 1; cut_out.style = look->hair; cut_out.leg = look->leg; cut_out.arm = look->arm; cut_out.band = look->band; cut_out.skin = skin; cut_out.num = num; cut_out.kit = kit;
    for (int i = 0; i < 3; i++) { cut_out.jersey[i] = j[i]; cut_out.hair[i] = h[i]; }
    return true;
}
void r3_cut_free(void) { cut_out.n = 0; cut_out.v[0].on = cut_out.v[1].on = 0; }
void r3_cut_front(void) {}
int r3_cut_frames(const uint8_t *in, int n) { if (n > 128) n = 128; memcpy(cut_fr, in, (size_t)n * sizeof(cut_fr[0])); cut_nf = n; return n; }      // Godot 이 cut.bin 에서 읽어 넘긴다
int r3_cut_export(uint8_t *o) { memcpy(o, &cut_out, sizeof(cut_out)); cut_out.v[0].on = cut_out.v[1].on = 0; return (int)(sizeof(cut_out) / 4); }
bool r3_cut_ball(float f, float o[3]) {
    int a = (int)f, b = f < 19 ? a + 1 : a;
    float u = f - a;
    a += cut_kind * CUT_KIND_FRAMES; b += cut_kind * CUT_KIND_FRAMES;
    if (a < 0 || a >= cut_nf) return false;
    float x = lerpf(cut_fr[a].ball[0], cut_fr[b].ball[0], u), y = lerpf(cut_fr[a].ball[1], cut_fr[b].ball[1], u), z = -lerpf(cut_fr[a].ball[2], cut_fr[b].ball[2], u), fo = lerpf(cut_fr[a].focal, cut_fr[b].focal, u);
    if (z < .1f) return false;
    o[0] = 128 + x * fo / z; o[1] = 96 - y * fo / z; o[2] = .105f * fo / z;
    return true;
}
void r3_cut_char(int view, const CutView *v, const V2 *clip, int n) {
    CutOut *c = &cut_out.v[view & 1];
    *c = (CutOut){1, v->shot, v->frame + cut_kind * CUT_KIND_FRAMES, v->sil, {v->fill.r, v->fill.g, v->fill.b}, {v->rim.r, v->rim.g, v->rim.b}, v->rim_px / v->scale, {v->shadow.r, v->shadow.g, v->shadow.b}, v->shx / v->scale, v->shy / v->scale};
    static const V2 FULL[4] = {{0, 0}, {256, 0}, {256, 192}, {0, 192}};
    if (!clip) { clip = FULL; n = 4; }
    int n0 = gv_n;
    r3_poly(clip, n, (Col){255, 255, 255}, 31);
    for (int i = n0; i < gv_n; i++) {      // 화면 자리 → 선수 그림 자리
        gv_uv[i][0] = 1000 + ((gv_pos[i][0] - v->cx - v->ox) / v->scale + v->cx) / 256;      // 1000: 셰이더가 컷신 선수로 알아본다 (음수는 단색 표시라 겹치지 않게)
        gv_uv[i][1] = ((gv_pos[i][1] - v->cy - v->oy) / v->scale + v->cy) / 192;
        gv_col[i][0] = 0; gv_col[i][1] = view ? 1.0f : .5f; gv_col[i][2] = 1; gv_col[i][3] = 1;
    }
}
