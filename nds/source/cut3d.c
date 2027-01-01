// 스파이크 컷신 (2026-12-22): 도약 → 유리 조각 컷인 → 타격 → 마무리. 시안은 work/cut3d_20261222
// 배경은 다각형으로만 그린다. PC 는 r3d 다각형(매끈하게), NDS 는 비트맵에 직접 칠한다 (3D 칩은 선수 한 명이 다 쓴다)
#include <nds.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cut3d.h"
#include "cut3d_data.h"
#include "view.h"
#include "sound.h"

// ─────────────────────────────── 색: BG 팔레트 64~ (경기 중 관중석이 쓰는 자리. 끝나면 관중석이 다시 채운다)
enum { CK = 64, CW, CT, CTD, CTL, CTK, CTM, CDK, CG, CH1, CH2, CH3, CH4, CC_END };
static Col pal[CC_END - CK];
static const Team *tm;
static const Player *pl;
static Canvas *cv[3];      // 0 뒤(BG3) 1 앞(HUD) 2 stash (DS: 다음 장면을 미리 그려 둔다)
static int layer, kind;
static float cue_at;           // 여기까지 소리를 냈다
static bool bg_new;
// NDS 는 배경을 바뀌는 순간에만 다시 그린다 (매번 그리면 한 장에 50ms 가 넘었다). PC 는 늘 그린다
#ifdef SPIKE_HOST
static bool once(int key) { (void)key; return true; }
#else
static int last_key;
static bool once(int key) { bool n = key != last_key; last_key = key; bg_new = n; return n; }
#endif
#ifndef SPIKE_HOST
static uint8_t *stash;         // 멈춘 앞 그림(유리 조각의 바탕)을 담아 두고 복사해 쓴다
static int stash_id;           // 거기 든 그림: 1 유리 바탕, 2~4 금이 번진 단계
static int stash_at, card_at;  // 미리 그리기: 다음에 할 걸음 (한 장에 몰면 15~20ms 가 튀어 30장을 깬다)
static uint8_t head[256];      // 관중 머리 윤곽 (칸마다 높이)
#endif

static Col mixc(Col a, Col b, float u) { return (Col){(uint8_t)(a.r + (b.r - a.r) * u), (uint8_t)(a.g + (b.g - a.g) * u), (uint8_t)(a.b + (b.b - a.b) * u)}; }
static Col C(int i) { return pal[i - CK]; }
static void colors(void) {
    const Col K = {12, 10, 16}, W = {250, 248, 242};
    Col T = col_rgb(tm->rgb);
    if (T.r + T.g + T.b > 640) T = col_rgb(tm->rgb2);      // 흰 원정 유니폼: 배경은 원래 팀 색으로
    static const Col SK[3] = {{251, 228, 217}, {224, 176, 138}, {150, 100, 70}};
    Col s = SK[pl->skin % 3];
    const Col p[] = {K, W, T, mixc(T, K, .38f), mixc(T, W, .35f), mixc(T, K, .82f), mixc(T, K, .55f), mixc(T, K, .72f), mixc(W, K, .28f), K, col_mul(s, .74f), col_mul(s, .9f), s};
    memcpy(pal, p, sizeof(p));
    for (int i = CK; i < CC_END; i++) { Col c = C(i); BG_PALETTE[i] = (uint16_t)((c.r >> 3) | ((c.g >> 3) << 5) | ((c.b >> 3) << 10)); }
}

// ─────────────────────────────── 다각형. 좌표는 시안과 같은 가로 960 기준 (세로는 -90~630 이 화면)
#define SX(x) ((x) * 0.266667f)
#define SY(y) (((y) + 90) * 0.266667f)
#ifdef SPIKE_HOST
static void poly(const V2 *p, int n, int c) { V2 q[24]; for (int i = 0; i < n; i++) q[i] = v2(SX(p[i].x), SY(p[i].y)); r3_poly(q, n, C(c), 31); }
static void clear(int c) { r3_rect(0, 0, 256, 192, C(c), 31); }
#else
__attribute__((target("arm"), optimize("O3"))) static void poly(const V2 *p, int n, int c) {      // 가로줄 채우기 (오목해도 된다)
    Canvas *cv_ = cv[layer];
    int X[24], Y[24], y0 = 1 << 20, y1 = -(1 << 20);
    for (int i = 0; i < n; i++) { X[i] = (int)(SX(p[i].x) * 256); Y[i] = (int)(SY(p[i].y) * 256); y0 = mini(y0, Y[i]); y1 = maxi(y1, Y[i]); }
    int a = maxi(0, (y0 + 127) >> 8), b = mini(191, (y1 - 128) >> 8);
    if (a > b) return;
    int ey0[24], ey1[24], ex[24], sl[24], ne = 0;
    for (int i = 0; i < n; i++) {
        int j = i + 1 < n ? i + 1 : 0, u = Y[i] < Y[j] ? i : j, d = u == i ? j : i;
        int s = maxi(a, (Y[u] + 127) >> 8), e = mini(b, ((Y[d] + 127) >> 8) - 1);
        if (Y[u] == Y[d] || s > e) continue;
        int k = div64((int64_t)(X[d] - X[u]) << 12, Y[d] - Y[u]);                 // 기울기 .12 (나눗셈 장치)
        ey0[ne] = s; ey1[ne] = e; ex[ne] = X[u] + (int)(((int64_t)((s << 8) + 128 - Y[u]) * k) >> 12); sl[ne] = k; ne++;
    }
    cv_mark(cv_, a, b + 1);
    for (int y = a; y <= b; y++) {
        int xs[24], m = 0;
        for (int i = 0; i < ne; i++) if (y >= ey0[i] && y <= ey1[i]) {
            int x = ex[i]; ex[i] += sl[i] >> 4;
            int k = m++;
            while (k > 0 && xs[k - 1] > x) { xs[k] = xs[k - 1]; k--; }
            xs[k] = x;
        }
        uint8_t *r = cv_->px + y * 256;
        for (int k = 0; k + 1 < m; k += 2) {
            int l = maxi(0, (xs[k] + 128) >> 8), h = mini(256, (xs[k + 1] + 128) >> 8);
            if (h > l) memset(r + l, c, (size_t)(h - l));
        }
    }
}
static void clear(int c) { cv_mark(cv[layer], 0, 192); memset(cv[layer]->px, c, 256 * 192); }
#endif
static void quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, int c) { V2 p[4] = {{x0, y0}, {x1, y1}, {x2, y2}, {x3, y3}}; poly(p, 4, c); }
static void line_ext(float x0, float y0, float x1, float y1, float w, float ext, int c) {      // 끝을 굵기의 ext 배만큼 내민 선
    float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
    if (l < .01f) return;
    dx *= w / l; dy *= w / l;
    float ex = dx * ext, ey = dy * ext, nx = dx * .5f, ny = dy * .5f;
    quad(x0 - ex - ny, y0 - ey + nx, x0 - ex + ny, y0 - ey - nx, x1 + ex + ny, y1 + ey - nx, x1 + ex - ny, y1 + ey + nx, c);
}
static void line(float x0, float y0, float x1, float y1, float w, int c) { line_ext(x0, y0, x1, y1, w, .5f, c); }
static uint32_t rs;
static float rn(float a, float b) { rs = rs * 1664525u + 1013904223u; return a + (b - a) * ((rs >> 8) * (1 / 16777216.0f)); }
static float ez(float u) { u = clampf(u, 0, 1); u = 1 - u; return 1 - u * u * u; }

// 점무늬: 크기 = ax+by+c (0~1)
static void tone(float ax, float by, float c0, int col) {
#ifdef SPIKE_HOST
    const float st = 12.5f;
    for (int j = -2; j < 62; j++)
        for (int i = -1; i < 79; i++) {
            float x = (i + (j & 1) * .5f) * st, y = -90 + j * st, r = clampf(ax * x + by * y + c0, 0, 1) * st * .74f;
            if (r > 1.0f) quad(x - r, y, x, y - r * .8f, x + r, y, x, y + r * .8f, col);
        }
#else
    static const uint8_t M[4][8] = {{12, 6, 2, 6, 12, 16, 16, 16}, {8, 3, 1, 3, 8, 14, 16, 14}, {12, 16, 16, 16, 12, 6, 2, 6}, {8, 14, 16, 14, 8, 3, 1, 3}};   // 45도로 엇갈린 점
    static uint32_t K[4][17][2];      // 줄·크기마다 여덟 점 가운데 칠할 자리: 한 점씩 견주지 않고 네 점을 한꺼번에 쓴다
    if (!K[0][16][0]) for (int y = 0; y < 4; y++) for (int k = 1; k <= 16; k++) for (int i = 0; i < 8; i++) if (M[y][i] <= k) K[y][k][i >> 2] |= 0xFFu << ((i & 3) * 8);
    Canvas *c = cv[layer]; cv_mark(c, 0, 192);
    const uint32_t ink = (uint32_t)col * 0x01010101u;
    int ia = (int)(ax * 3.75f * 8 * 4096 * 16), ib = (int)(by * 3.75f * 4096 * 16), v0 = (int)((c0 + by * -90) * 4096 * 16);
    for (int y = 0; y < 192; y++, v0 += ib) {
        if (v0 <= 0 && v0 + ia * 31 <= 0) continue;
        int v = v0; uint32_t *r = (uint32_t *)(void *)(c->px + y * 256); const uint32_t (*m)[2] = (const uint32_t (*)[2])K[y & 3];
        for (int x = 0; x < 32; x++, v += ia, r += 2) {
            int k = v >> 12;
            if (k <= 0) continue;
            if (k >= 16) { r[0] = r[1] = ink; continue; }
            const uint32_t a = m[k][0], b = m[k][1];
            r[0] = (r[0] & ~a) | (ink & a); r[1] = (r[1] & ~b) | (ink & b);
        }
    }
#endif
}
static void burst(float cx, float cy, int col, int n, float r0, float r1, float wid, int seed) {
    rs = (uint32_t)seed * 7919u + 17;
    for (int i = 0; i < n; i++) {
        float a = (i + rn(-.4f, .4f)) / n * 6.2831853f, w = wid * rn(.5f, 1.4f), l = r1 * rn(.7f, 1.2f), r = r0 * rn(.8f, 1.3f);
        V2 p[3] = {{cx + r * cosf(a), cy + r * sinf(a)}, {cx + l * cosf(a - w), cy + l * sinf(a - w)}, {cx + l * cosf(a + w), cy + l * sinf(a + w)}};
        poly(p, 3, col);
    }
}

// ─────────────────────────────── 굵은 획으로 만든 숫자·글자 (100 높이 칸)
typedef struct { int8_t x0, y0, x1, y1; } St;
static const St DG[10][6] = {
    {{12, 10, 48, 10}, {48, 10, 48, 90}, {48, 90, 12, 90}, {12, 90, 12, 10}}, {{14, 28, 28, 18}, {34, 10, 34, 90}},
    {{10, 10, 50, 10}, {50, 10, 50, 48}, {50, 48, 12, 52}, {12, 52, 12, 90}, {12, 90, 50, 90}}, {{10, 10, 50, 10}, {50, 10, 50, 90}, {50, 90, 10, 90}, {20, 49, 50, 49}},
    {{12, 10, 12, 58}, {12, 58, 54, 58}, {42, 10, 42, 90}}, {{50, 10, 12, 10}, {12, 10, 12, 48}, {12, 48, 48, 48}, {48, 48, 48, 90}, {48, 90, 10, 90}},
    {{48, 10, 12, 10}, {12, 10, 12, 90}, {12, 90, 48, 90}, {48, 90, 48, 48}, {48, 48, 12, 48}}, {{10, 10, 50, 10}, {50, 10, 26, 90}},
    {{12, 10, 48, 10}, {48, 10, 48, 90}, {48, 90, 12, 90}, {12, 90, 12, 10}, {12, 49, 48, 49}}, {{48, 49, 12, 49}, {12, 49, 12, 10}, {12, 10, 48, 10}, {48, 10, 48, 90}, {48, 90, 12, 90}}};
enum { G_SEU, G_PA, G_I, G_KEU, G_E, G_DI, G_GEU, G_BEUL, G_RO, G_KING };
static const St HG[10][13] = {      // 스 파 이 크 에 디 그 블 로 킹
    {{50, 6, 16, 52}, {50, 6, 84, 52}, {8, 82, 92, 82}},
    {{6, 20, 56, 20}, {8, 76, 58, 74}, {20, 22, 20, 74}, {43, 22, 43, 74}, {80, 4, 80, 96}, {80, 48, 96, 48}},
    {{20, 26, 36, 20}, {36, 20, 50, 30}, {50, 30, 52, 54}, {52, 54, 40, 70}, {40, 70, 24, 68}, {24, 68, 13, 54}, {13, 54, 14, 36}, {14, 36, 20, 26}, {82, 4, 82, 96}},
    {{14, 12, 80, 12}, {80, 12, 72, 58}, {18, 36, 74, 34}, {8, 84, 92, 84}},
    {{14, 30, 27, 24}, {27, 24, 39, 33}, {39, 33, 41, 54}, {41, 54, 31, 68}, {31, 68, 17, 66}, {17, 66, 8, 54}, {8, 54, 9, 38}, {9, 38, 14, 30}, {44, 47, 62, 47}, {64, 8, 64, 92}, {88, 4, 88, 96}},
    {{10, 22, 58, 22}, {12, 22, 12, 74}, {12, 74, 60, 71}, {82, 4, 82, 96}},
    {{16, 14, 80, 14}, {78, 14, 68, 62}, {8, 84, 92, 84}},
    {{24, 4, 24, 32}, {76, 4, 76, 32}, {24, 18, 76, 18}, {24, 32, 76, 32}, {6, 48, 94, 48}, {22, 64, 78, 64}, {76, 64, 76, 78}, {76, 78, 24, 79}, {24, 79, 24, 94}, {22, 94, 80, 94}},
    {{18, 8, 80, 8}, {78, 8, 78, 28}, {78, 28, 22, 30}, {22, 30, 22, 50}, {20, 50, 82, 50}, {50, 54, 50, 82}, {6, 86, 94, 86}},
    {{8, 10, 56, 10}, {55, 10, 46, 46}, {10, 28, 52, 27}, {82, 4, 82, 52}, {34, 66, 50, 60}, {50, 60, 66, 66}, {66, 66, 70, 78}, {70, 78, 62, 91}, {62, 91, 46, 95}, {46, 95, 32, 88}, {32, 88, 29, 76}, {29, 76, 34, 66}}};
static const struct { uint8_t n, g[4]; } WORD[4] = {{4, {G_SEU, G_PA, G_I, G_KEU}}, {3, {G_E, G_I, G_SEU}}, {2, {G_DI, G_GEU}}, {3, {G_BEUL, G_RO, G_KING}}};
static void strokes(const St *s, int n, float x, float y, float h, float w, float skew, int col) {
    float k = h * .01f;
    for (int i = 0; i < n; i++) {
        if (!(s[i].x0 | s[i].y0 | s[i].x1 | s[i].y1)) break;
        int ax = s[i].x1 - s[i].x0, ay = s[i].y1 - s[i].y0;
        bool curve = ax * ax + ay * ay < 700 && ax * ax > 4 && ay * ay > 4;      // 동그라미를 이루는 짧은 빗금: 이음매가 톱니가 되지 않게 조금만 내민다
        line_ext(x + (s[i].x0 - s[i].y0 * skew) * k, y + s[i].y0 * k, x + (s[i].x1 - s[i].y1 * skew) * k, y + s[i].y1 * k, w, curve ? .22f : .5f, col);
    }
}
static void number(int v, float x, float y, float h, float w, float skew, int col) {
    if (v > 9) { strokes(DG[v / 10 % 10], 6, x, y, h, w, skew, col); x += h * .72f; }
    strokes(DG[v % 10], 6, x, y, h, w, skew, col);
}

// ─────────────────────────────── 갈라진 유리: 맞은 점에서 뻗는 금과 그 사이 조각
#define SN 13
#define SR 5
static V2 grid[SN][SR + 1];
static float crack_r[SN][SR];      // 맞은 점에서 떨어진 거리
static void cracks(float cx, float cy, int seed) {
    static const float R[SR + 1] = {0, 60, 170, 340, 620, 1300};
    static float kx, ky; static int ks = -1;
    if (seed == ks && cx == kx && cy == ky) return;      // 같은 금을 장마다 다시 셈하지 않는다
    kx = cx; ky = cy; ks = seed;
    rs = (uint32_t)seed * 104729u + 5;
    for (int i = 0; i < SN; i++) {
        float a = (i + rn(-.36f, .36f)) / SN * 6.2831853f;
        for (int k = 0; k <= SR; k++) { float r = R[k] * rn(.75f, 1.25f), b = a + (k ? rn(-.1f, .1f) : 0); grid[i][k] = v2(cx + r * cosf(b), cy + r * sinf(b)); }
    }
    for (int i = 0; i < SN; i++) for (int k = 0; k < SR; k++) crack_r[i][k] = hypotf(grid[i][k].x - cx, grid[i][k].y - cy);
}
static void crack_lines(float rmin, float rmax, float w, int col, int i0, int i1) {      // 거리가 rmin~rmax 인 조각, 살 i0~i1-1
    for (int i = i0; i < i1; i++)
        for (int k = 0; k < SR; k++) {
            V2 a = grid[i][k], b = grid[i][k + 1], d = grid[(i + 1) % SN][k + 1];
            const float r = crack_r[i][k];
            if (r < rmin || r > rmax) continue;
            line(a.x, a.y, b.x, b.y, w, col);
            line(b.x, b.y, d.x, d.y, w, col);
        }
}

// 유리 조각 창: 흰 테 + 검은 테
static void frame_poly(const V2 *p, int n, float grow, int col) {
    V2 q[12];
    for (int i = 0; i < n; i++) {      // 양옆 변을 바깥으로 민 교점
        V2 a = p[(i + n - 1) % n], b = p[i], c = p[(i + 1) % n];
        float ux = b.x - a.x, uy = b.y - a.y, vx = c.x - b.x, vy = c.y - b.y, lu = hypotf(ux, uy), lv = hypotf(vx, vy);
        ux /= lu; uy /= lu; vx /= lv; vy /= lv;
        float nx = uy + vy, ny = -ux - vx, d = 1 + ux * vx + uy * vy;
        q[i] = v2(b.x + nx * grow / maxf(d, .35f), b.y + ny * grow / maxf(d, .35f));
    }
    poly(q, n, col);
}
#ifndef SPIKE_HOST
static void hole(const V2 *p, int n) { poly(p, n, 0); }      // 앞 그림에 구멍: 뒤의 3D·배경이 보인다
#endif

#ifndef SPIKE_HOST
static void crowd_profile(void) {      // 관중 실루엣을 칸마다의 높이로 한 번만 만든다
    rs = 77; memset(head, 0, sizeof(head));
    for (float x = -20; x < 980;) {
        float r = rn(9, 14), f = rn(0, 1); int c = (int)SX(x), w = (int)(SX(r) + .5f), h = (int)(SX(r * 2.1f) + .5f);
        for (int k = -w - 1; k <= w + 1; k++) if (c + k >= 0 && c + k < 256) head[c + k] = (uint8_t)maxi(head[c + k], k < -w || k > w ? 1 : h - (k * k * 2) / maxi(1, w));
        if (f < .3f) for (int k = 0; k < 2; k++) if (c + w + 1 + k >= 0 && c + w + 1 + k < 256) head[c + w + 1 + k] = (uint8_t)(h + 4 + k * 2);
        x += r * rn(2.0f, 2.9f);
    }
}
static void crowd(float y0, float slope, float t) {
    int by = (int)(SY(y0) * 256), sl = (int)(slope * 256); (void)t;
    Canvas *c = cv[layer];
    int a = maxi(0, (mini(by, by + sl * 255) >> 8) - 16), b = mini(191, maxi(by, by + sl * 255) >> 8);
    for (int y = a; y <= b; y++) {
        uint8_t *r = c->px + y * 256; int v = by - (y << 8);
        for (int x = 0; x < 256; x++, v += sl) if (v <= head[x] << 8) r[x] = CK;
    }
}
#else
static void crowd(float y0, float slope, float t) {
    rs = 77;
    for (float x = -20; x < 980;) {
        float r = rn(9, 14), y = y0 + slope * x + sinf(t * 9 + x) * 3, f = rn(0, 1);
        V2 p[8] = {{x - r * 1.5f, y + 12}, {x - r * 1.5f, y - 3}, {x - r * .7f, y - 6}, {x - r * .9f, y - r * 1.5f}, {x, y - r * 2.1f}, {x + r * .9f, y - r * 1.5f}, {x + r * .7f, y - 6}, {x + r * 1.5f, y + 12}};
        poly(p, 8, CK);
        if (f < .3f) line(x + r, y, x + r * 2.2f, y - r * 3.4f + sinf(t * 14 + x) * 5, 6, CK);
        x += r * rn(2.0f, 2.9f);
    }
}
#endif

static CutView base_view(int shot, float f) { return (CutView){.shot = shot, .frame = f, .rim = C(CW), .rim_px = 1.9f, .scale = 1, .cx = 128, .cy = 96}; }
static void ball_in(float f, float ang, float k) {
    float b[3];
    if (!r3_cut_ball(f, b)) return;
    r3_circle(b[0], b[1], b[2] * k + 1.8f, C(CW), 31);
    view_ball_at(b[0], b[1], b[2] * k, ang);
}

// ─────────────────────────────── 미리 그리기 (DS): 앞 장면이 도는 동안 다음 장면의 멈춘 그림을 한 걸음씩 그려 둔다
#ifndef SPIKE_HOST
static void glass_step(void) {      // 유리 조각의 바탕: 도약 장면 동안
    if (!stash || stash_id == 1) return;
    const int was = layer; layer = 2;
    if (stash_at == 0) { clear(CDK); quad(-100, -100, 250, -100, -40, 640, -400, 640, CTK); }
    else if (stash_at == 1) cracks(610, 250, 8);
    else crack_lines(-1, 2000, 4, CTM, stash_at - 2, stash_at - 1);
    if (++stash_at == SN + 2) { stash_id = 1; stash_at = 0; }
    layer = was;
}
static void crack_step(float hx, float hy, int id) {      // 타격: 맞은 점에서 번지는 금. 단계마다 늘어난 만큼만 덧그린다
    static const float R[5] = {0, 0, 230, 600, 1500};
    if (!stash || stash_id >= id) return;
    const int was = layer; layer = 2;
    if (stash_id < 2) { clear(C_CLEAR); cracks(hx, hy, 5); crack_lines(40, R[2], 4, CK, 0, SN); stash_id = 2; }
    while (stash_id < id) {
        for (int i = 0; i < SN; i++) for (int k = 0; k < SR; k++) if (crack_r[i][k] > R[stash_id] && crack_r[i][k] <= R[stash_id + 1] && crack_r[i][k] >= 40) {
            const V2 a = grid[i][k], b = grid[i][k + 1], d = grid[(i + 1) % SN][k + 1]; line(a.x, a.y, b.x, b.y, 4, CK); line(b.x, b.y, d.x, d.y, 4, CK);
        }
        stash_id++;
    }
    layer = was;
}
#endif

// ─────────────────────────────── 1 도약
static void shot_jump(float i) {
    float u = clampf(i / 19, 0, 1);
    layer = 0;
    clear(CT);
    quad(288 - u * 70, -100, 595 - u * 70, -100, 150 - u * 120, 640, -200 - u * 120, 640, CTL);
    number(pl->num, (pl->num > 9 ? 450 : 590) - u * 46, -50 + u * 50, 420, 82, .22f, CTD);
    tone(-.00055f, .00303f, -.91f, CK);
    for (int k = 0; k < 9; k++) {
        rs = (uint32_t)k * 7577u + 3;
        rn(0, 1);
        float x = rn(0, 960), a = rn(0, 1), b = rn(1.6f, 2.6f), y = (fmodf(a + u * b, 1.3f) - .2f) * 740 - 90, l = rn(90, 240);
        V2 p[3] = {{x, y}, {x + 8, y + l * .5f}, {x - l * .12f, y + l}};
        if (kind == CUT3_DIG) { float a0 = 960 - y * 1.3f, b0 = x * .55f - 60; p[0] = v2(a0, b0); p[1] = v2(a0 - l * .7f, b0 + 8); p[2] = v2(a0 - l * 1.4f, b0 + l * .1f); }      // 몸을 날릴 때는 옆으로
        poly(p, 3, k % 2 ? CK : CW);
    }
    float y0 = 500 + u * 70;
    crowd(y0 + 8, -.06f, u * .6f);
    quad(-10, y0, 970, y0 - 60, 970, 640, -10, 640, CK);
    CutView v = base_view(CUT_FULL, minf(i, 19));
    v.scale = 1 + .05f * u; v.shadow = C(CTD); v.shx = 3.2f; v.shy = 2.4f;
    if (i < 3) { v.sil = true; v.fill = C((int)i == 1 ? CW : CK); v.shx = 0; v.rim_px = 0; }
    r3_cut_char(0, &v, 0, 0);
    r3_cut_front();
    ball_in(minf(i, 19), 3.6f - i * .3f, 1);
#ifndef SPIKE_HOST
    glass_step();
#endif
}

// ─────────────────────────────── 2 유리 조각 컷인
static void off(V2 *d, const V2 *s, int n, float dx, float dy) { for (int i = 0; i < n; i++) d[i] = v2(s[i].x + dx, s[i].y + dy); }
static void shot_glass(float i) {
    static const V2 EYE[8] = {{-40, 250}, {300, 190}, {330, 206}, {1000, 116}, {1000, 322}, {520, 386}, {470, 366}, {-40, 430}};
    static const V2 FACE[8] = {{-40, 250}, {300, 190}, {330, 206}, {886, 131}, {886, 338}, {520, 386}, {470, 366}, {-40, 430}};      // 얼굴은 여기까지 (오른쪽 끝에는 든 팔이 걸린다)
    static const V2 HAND[4] = {{20, -110}, {382, -110}, {300, 196}, {60, 238}}, BALL[4] = {{600, 372}, {990, 300}, {990, 640}, {670, 640}};
    float dxe = (1 - ez(i / 4)) * 1100, dxh = (1 - ez((i - 1) / 3)) * -520, dyb = (1 - ez((i - 3) / 3)) * 460, u = i / 12;
    V2 e[8], fc[8], h[4], b[4];
    off(e, EYE, 8, dxe, 0); off(fc, FACE, 8, dxe, 0); off(h, HAND, 4, dxh, 0); off(b, BALL, 4, 0, dyb);
#ifdef SPIKE_HOST
    cracks(610, 250, 8);
#endif
    CutView v = base_view(CUT_EYE, 20);
    v.rim_px = 0; v.scale = 1.20f + .05f * u; v.ox = SX(-50 + dxe); v.oy = 0;
    float bx = 790, by = 440 + dyb, br = SX(108);
#ifdef SPIKE_HOST
    clear(CDK);
    quad(-100, -100, 250, -100, -40, 640, -400, 640, CTK);
    crack_lines(-1, 2000, 3, CTM, 0, SN);
    frame_poly(h, 4, 15, CK); frame_poly(h, 4, 9, CW); poly(h, 4, CT);
    // 손 조각: 타격 자세의 손을 크게
    CutView hv = base_view(CUT_FULL, 23 - kind * CUT_KIND_FRAMES);      // 손은 늘 스파이크의 펼친 손
    hv.scale = 1.75f; hv.cx = SX(469); hv.cy = SY(110); hv.ox = SX(330 - 469 + dxh - 130); hv.oy = SY(120) - SY(110); hv.rim = C(CK); hv.rim_px = 1.4f;
    V2 hs[4], es[8];
    for (int k = 0; k < 4; k++) hs[k] = v2(SX(h[k].x), SY(h[k].y));
    for (int k = 0; k < 8; k++) es[k] = v2(SX(fc[k].x), SY(fc[k].y));
    if (i >= 1) r3_cut_char(1, &hv, hs, 4);
    if (i >= 3) { frame_poly(b, 4, 15, CK); frame_poly(b, 4, 9, CW); poly(b, 4, CW); }
    if (i >= 3) {
        for (int k = 0; k < 7; k++) {      // 조각 안의 햇살: 공에서 아래·옆으로만 (조각 밖으로 나가지 않게)
            float a0 = -.10f + k * .47f, a1 = a0 + .2f; V2 p[3] = {{bx, by}, {bx + cosf(a0) * 180, by + sinf(a0) * 178}, {bx + cosf(a1) * 180, by + sinf(a1) * 178}};
            for (int q = 1; q < 3; q++) { p[q].x = clampf(p[q].x, 672, 985); p[q].y = minf(p[q].y, 636); }
            poly(p, 3, CT);
        }
        r3_circle(SX(bx), SY(by), br + 1, C(CK), 31); view_ball_at(SX(bx), SY(by), br, .6f + u * 2);
    }
    frame_poly(e, 8, 17, CK); frame_poly(e, 8, 10, CW); poly(e, 8, CTK);
    { V2 g[4] = {{620 + dxe, 176}, {1000 + dxe, 122}, {1000 + dxe, 318}, {600 + dxe, 372}}; poly(g, 4, CTM); }
    r3_cut_char(0, &v, es, 8);
#else
    (void)fc;
    layer = 0;      // 구멍으로 보일 뒤 그림: 공 조각이 다 올라오면 멈춘다
    once(i < 8 ? 100 + (int)i : 108);
    if (bg_new) { clear(CTM); tone(.0011f, 0, -.30f, CK); }
    if (bg_new && i >= 3) { poly(b, 4, CW); burst(bx, by, CT, 14, 20, 300, .11f, 4); }
    r3_cut_char(0, &v, 0, 0);
    r3_cut_front();
    if (i >= 3) { r3_circle(SX(bx), SY(by), br + 1, C(CK), 31); view_ball_at(SX(bx), SY(by), br, .6f + u * 2); }
    layer = 1;
    if (stash) { while (stash_id != 1) glass_step(); cv_mark(cv[1], 0, 192); memcpy(cv[1]->px, stash, 256 * 192); }
    else {
        clear(CDK);
        quad(-100, -100, 250, -100, -40, 640, -400, 640, CTK);
        cracks(610, 250, 8);
        crack_lines(-1, 2000, 4, CTM, 0, SN);
    }
    if (i >= 1) {
        frame_poly(h, 4, 15, CK); frame_poly(h, 4, 9, CW); poly(h, 4, CT);
        int x0 = (int)SX(150 + dxh), y0 = 14; Canvas *c = cv[1];
        for (int y = 0; y < CUT_HAND_H; y++) for (int x = 0; x < CUT_HAND_W; x++) {
            int k = CUT_HAND[y * CUT_HAND_W + x], xx = x0 - 22 + x, yy = y0 + y;
            if (k && xx >= 0 && xx < 256 && yy < 74 - (xx - 10) / 6) c->px[yy * 256 + xx] = (uint8_t)(CH1 + k - 1);
        }
    }
    if (i >= 3) { frame_poly(b, 4, 15, CK); frame_poly(b, 4, 9, CW); hole(b, 4); }
    frame_poly(e, 8, 17, CK); frame_poly(e, 8, 10, CW); hole(e, 8);
#endif
}

#ifndef SPIKE_HOST
static void card_step(void);
#endif
// ─────────────────────────────── 3 타격
static void shot_hit(float i) {
    float b[3] = {126, 48, 14};
    r3_cut_ball(23, b);
    float hx = b[0] / .266667f, hy = b[1] / .266667f - 90;
    layer = 0;
    if (i < 4) {
        int f = 21 + (int)(i * .5f);
        if (once(200 + (int)i / 2)) { clear(CK); burst(hx, hy, CTM, 20, 120, 1100, .045f, (int)i); }
        CutView v = base_view(CUT_FULL, f);
        v.sil = true; v.fill = C(CT); v.rim_px = 0;
        r3_cut_char(0, &v, 0, 0);
        r3_cut_front();
        ball_in(f, .4f, 1);
#ifndef SPIKE_HOST
        if (i >= 1) crack_step(hx, hy, 2);
        if (i >= 3) { v = base_view(CUT_FULL, 23); v.rim_px = 1.7f; v.scale = 1.16f; r3_cut_warm(&v); }
#endif
        return;
    }
    i -= 4;
    bool inv = i < 2;
    float z = 1.16f - .12f * ez(i / 6), s = (float)(((int)i * 37) % 7 - 3) * maxf(0, 9 - i) * .7f;
    if (once(inv ? 210 : i < 5 ? 211 : 212)) {
        clear(inv ? CK : CW);
        burst(hx, hy, CT, 22, 70 + i * 7, 1300, .075f, 2);
        burst(hx, hy, inv ? CW : CK, 13, 190 + i * 9, 1300, .028f, 9);
    }
    CutView v = base_view(CUT_FULL, 23);
    v.sil = true; v.fill = C(inv ? CW : CK); v.rim = C(inv ? CK : CT); v.rim_px = 1.7f; v.scale = z; v.cx = b[0]; v.cy = b[1]; v.ox = SX(s);
    r3_cut_char(0, &v, 0, 0);
    r3_cut_front();
    float br = b[2] * (1.12f - .1f * ez(i / 3));
    r3_circle(b[0], b[1], br + 2, C(CK), 31);
    view_ball_at(b[0], b[1], br, .4f + i * .02f);
#ifndef SPIKE_HOST
    if (i >= 1 && i < 2) { v.scale = 1.16f - .12f * ez((i + 1) / 6); r3_cut_warm(&v); }      // 다음 장은 배경·금을 함께 새로 그린다: 바깥선 자세를 미리
#endif
    if (i < 2) return;
    layer = 1;
#ifndef SPIKE_HOST
    int id = i < 3 ? 2 : i < 5 ? 3 : 4;
    if (stash) { crack_step(hx, hy, id); cv_mark(cv[1], 0, 192); memcpy(cv[1]->px, stash, 256 * 192); }
    else { cracks(hx, hy, 5); crack_lines(40, id == 2 ? 230 : id == 3 ? 600 : 1500, 4, CK, 0, SN); }
    if (i >= 6 && !bg_new) card_step();      // 마무리 바탕을 뒤 그림 자리에 미리 그린다. 내보내는 것은 마무리의 첫 장이다 (bg_new)
    if (i >= 8) { v = base_view(CUT_BUST, 24); v.scale = 1; v.rim_px = 2.6f; r3_cut_warm(&v); }
#else
    cracks(hx, hy, 5); crack_lines(40, (i - 1) * 230, 4, CK, 0, SN);
#endif
}

// ─────────────────────────────── 4 마무리
static void card_part(int k) {      // 마무리의 바탕을 세 걸음으로
    if (k == 0) {
    clear(CW);
    quad(250, -100, 970, -100, 970, 480, 330, 640, CT);
    quad(250, -100, 330, 640, 100, 640, 180, -100, CT);
    quad(480, -100, 720, -100, 310, 640, 150, 640, CTD);
    } else if (k == 1) {
    tone(.00192f, .00111f, -1.30f, CTD);
    quad(-10, 540, 970, 440, 970, 640, -10, 640, CK);
    } else {
    // 작은 조각: 도약 실루엣
    static const V2 PN[4] = {{212, 76}, {470, 24}, {520, 310}, {300, 372}};
    frame_poly(PN, 4, 13, CK); frame_poly(PN, 4, 7, CW); poly(PN, 4, CG);
    static const float RY[6][4] = {{250, 90, 300, 82}, {410, 44, 452, 36}, {486, 150, 498, 210}, {240, 170, 256, 220}, {300, 350, 352, 356}, {440, 326, 490, 316}};
    for (int k = 0; k < 6; k++) { V2 p[3] = {{362, 215}, {RY[k][0], RY[k][1]}, {RY[k][2], RY[k][3]}}; poly(p, 3, CK); }
    for (int k = CUT_SIL_N[kind]; k < CUT_SIL_N[kind + 1]; k++) {
        V2 p[3];
        for (int q = 0; q < 3; q++) { const int16_t *c = CUT_SIL_V[CUT_SIL_T[k][q]]; p[q] = v2(372 + c[0], 196 + c[1]); }
        poly(p, 3, CK);
    }
    }
}
#ifndef SPIKE_HOST
static void card_step(void) { if (card_at >= 3) return; const int was = layer; layer = 0; card_part(card_at++); layer = was; }
#endif
static void card_back(float i, int g0, int g1) {      // i = 99: 글자 g0~g1 만
    layer = 0;
    if (i > 90) goto word;
#ifndef SPIKE_HOST
    while (card_at < 3) card_step();
#else
    card_part(0); card_part(1); card_part(2);
#endif
word:;
    int nw = WORD[kind].n;
    float gh = nw == 4 ? 138 : nw == 3 ? 182 : 226, gs = nw == 4 ? 158 : nw == 3 ? 212 : 262;
    for (int k = 0; k < nw; k++) {      // 세로로 떨어지는 큰 글자
        if (i < 2 + k || k < g0 || k >= g1) continue;
        int g = WORD[kind].g[k];
        float q = ez((i - 2 - k) / 4), x = 26 + (k & 1) * 14 - (1 - q) * 320, y = -66 + k * gs, w = gh * (g == G_BEUL || g == G_KING ? .115f : g == G_RO || g == G_E ? .14f : .18f), sk = (k & 1) ? -.05f : .06f;
        strokes(HG[g], 13, x, y, gh, w + 23, sk, CK);
        strokes(HG[g], 13, x, y, gh, w, sk, CW);
    }
}
static void shot_card(float i, Canvas *hud) {
    float u = clampf(i / 25, 0, 1), b[3] = {126, 48, 14};
#ifdef SPIKE_HOST
    card_back(i, 0, 9);
#else      // 바탕은 한 번, 글자는 제 차례에 하나씩 찍는다
    int step = i < 2 ? 0 : mini(WORD[kind].n, (int)(i - 1));
    if (last_key < 300) { once(300); card_back(-1, 0, 9); for (int k = 0; k < step; k++) card_back(99, k, k + 1); last_key = 300 + step; bg_new = true; }
    else if (last_key != 300 + step) { for (int k = last_key - 300; k < step; k++) card_back(99, k, k + 1); once(300 + step); }
    else bg_new = false;
#endif
    CutView v = base_view(CUT_BUST, 24);
    v.scale = 1.0f + .04f * u; v.rim_px = 2.6f; v.shadow = C(CK); v.shx = 4.2f; v.shy = 3.2f; v.ox = SX(150 + (1 - ez((i - 1) / 6)) * 420 - u * 14); v.oy = 6;
    r3_cut_char(0, &v, 0, 0);
    r3_cut_front();
    layer = 1;
    if (i >= 8) {      // 이름표
        float x = 690 + (1 - ez((i - 8) / 5)) * 600;
        quad(x - 226, 510, x + 262, 458, x + 230, 556, x - 258, 608, CW);
        quad(x - 236, 502, x + 254, 450, x + 222, 546, x - 268, 598, CK);
        number(pl->num, x - 212, 514, 74, 16, .12f, CT);
        int tx = (int)SX(x - 84), ty = (int)SY(481), w1 = text_w(&FONT_REG, pl->name), big = w1 * 2 < 84;
        if (tx < 256) {
            if (big) cv_text_big(hud, &FONT_REG, tx, ty, pl->name, CW, 0, 2);
            else cv_text(hud, &FONT_REG, tx, ty + 2, pl->name, CW, 0);
            if (big) cv_text(hud, &FONT_COND, tx + w1 * 2 + 5, ty - 2, tm->short_name, CTL, 0);
            else cv_text(hud, &FONT_COND, tx, ty + 14, tm->name, CTL, 250 - tx);
        }
    }
    if (i < 9) {      // 깨진 조각들이 날아간다
        r3_cut_ball(23, b);
        float hx = b[0] / .266667f, hy = b[1] / .266667f - 90, w = i / 8;
        cracks(hx, hy, 5);
        for (int a = 0; a < SN; a++)
            for (int k = 0; k < SR; k++) {
                V2 q[4] = {grid[a][k], grid[a][k + 1], grid[(a + 1) % SN][k + 1], grid[(a + 1) % SN][k]};
                float cx = (q[0].x + q[1].x + q[2].x + q[3].x) * .25f, cy = (q[0].y + q[1].y + q[2].y + q[3].y) * .25f, dx = cx - hx, dy = cy - hy, g = hypotf(dx, dy) + 1;
                float ox = dx / g * w * w * 1000 + dx * w * .6f, oy = dy / g * w * w * 800 + w * w * 340 + dy * w * .4f, sc = 1 - w * .55f;
                V2 p[4], o[4];
                for (int m = 0; m < 4; m++) { p[m] = v2((q[m].x - cx) * sc + cx + ox, (q[m].y - cy) * sc + cy + oy); o[m] = v2((q[m].x - cx) * (sc + .05f) + cx + ox, (q[m].y - cy) * (sc + .05f) + cy + oy); }
#ifdef SPIKE_HOST
                poly(o, 4, CK);
#else
                (void)o;
                float mx = maxf(maxf(p[0].x, p[1].x), maxf(p[2].x, p[3].x)), mn = minf(minf(p[0].x, p[1].x), minf(p[2].x, p[3].x)); if (mx < 0 || mn > 960) continue;
#endif
                poly(p, 4, (a * 5 + k * 3) % 3 == 0 ? CT : (a + k) % 4 == 0 ? CK : CW);
            }
    }
}

bool cut3_start(int k, const Team *t, const Player *p) {
#ifndef SPIKE_HOST
    crowd_profile(); stash_id = stash_at = card_at = 0;
    if (!stash) stash = malloc(256 * 192);      // 없으면 매번 그린다 (느릴 뿐)
#endif
#ifndef SPIKE_HOST
    last_key = -1;
#endif
    Col hc = col_rgb(p->hair_rgb);
    uint8_t h[3] = {hc.r, hc.g, hc.b};
    Look lk = look_of(p);
    if (!r3_cut_load(k, p->pos == POS_L ? t->lib_rgb : t->rgb, h, p->skin, p->num, r3_kit(t->short_name) + ((p->pos == POS_L) != t->away ? 8 : 0), &lk)) return false;
    tm = t; pl = p; kind = k; cue_at = -1;
    colors();
    return true;
}
float cut3_len(void) { return 95 / 30.0f; }
void cut3_end(void) {
    r3_cut_free();
#ifndef SPIKE_HOST
    free(stash); stash = NULL;
#endif
}

bool cut3_draw(float t, Canvas *hud, Canvas *bg) {
    cv[0] = bg; cv[1] = hud;
#ifndef SPIKE_HOST
    static Canvas sc; sc = (Canvas){stash, 256, 192}; cv[2] = &sc;
#endif
    colors();
    bg_new = true;
    float i = t * 30;
    {   // 장면에 맞춘 소리
        static const struct { float at; int8_t id; float vol, pan; } CUE[] = {{0, SND_C_JUMP, .9f, 0}, {20, SND_C_SLASH, .9f, .5f}, {21, SND_C_SLASH, .6f, -.6f}, {23, SND_C_SLASH, .6f, .4f},
            {33, SND_C_SLASH, .5f, 0}, {37, SND_C_IMPACT, 1, 0}, {39, SND_C_GLASS, .6f, 0}, {46, SND_C_GLASS, .9f, 0}, {54, SND_C_NAME, .8f, .2f}};
        for (unsigned k = 0; k < sizeof(CUE) / sizeof(CUE[0]); k++) if (cue_at < CUE[k].at && i >= CUE[k].at) snd(CUE[k].id, CUE[k].vol, CUE[k].pan);
        for (int k = 0; k < WORD[kind].n; k++) if (cue_at < 49 + k && i >= 49 + k) snd(SND_C_STAMP, 1, -.4f);
        cue_at = i;
    }
    if (i < 20) shot_jump(i);
    else if (i < 33) shot_glass(i - 20);
    else if (i < 46) shot_hit(i - 33);
    else shot_card(i - 46, hud);
    return bg_new;
}
