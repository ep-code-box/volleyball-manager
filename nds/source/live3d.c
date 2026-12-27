// DS 경기 선수 실시간 3D (2026-12-23 사용자 "Ds도 3d로 하는걸로"). 재료는 tools/mkds3d.py → nitro:/live3d.bin
// CPU 는 뼈 자세(정수 사원수)만 계산하고, 꼭짓점 변환·조명·뒷면 버리기는 3D 칩이 한다. 삼각형 묶음은 미리 만든 명령 목록을 DMA 로 보낸다
#if defined(M3D) && !defined(SPIKE_HOST)
#include <nds.h>
#include <malloc.h>
#include "r3d.h"
int r3_models;
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "live3d_data.h"
#include "hero3d_data.h"
#define NIDS 26
#define L3_HI_MAX 0      // 경기에서 고급 모델로 그릴 수. 2026-12-23 사용자 결정: 좋은 모델은 컷신에서만, 경기는 모두 같은 보통 모델 (2026-12-24: 하이라이트 주인공은 좋은 모델, 아래 r3_hero_load)
typedef struct { uint16_t first, n; uint32_t loop; } L3Clip;
typedef struct { int16_t t, p[3], q[L3_BONES][4]; } L3Key;      // 시각(되풀이 1/16384 바퀴, 아니면 1/4096초), 골반 자리(1/4096m), 뼈마다 선 자세에서 돈 만큼(1/16384)
typedef struct { int16_t q[L3_BONES][4], p[3]; int16_t clip; uint8_t w, expr; uint32_t seen; } L3Body;
static uint8_t *mem;            // 동작·뼈·그리기 목록
static uint32_t sec[32][2], nsec, mem0;
static const L3Clip *clips;
static const L3Key *keys;
static const int16_t (*boff)[3], (*brest)[3];
static L3Body *bodies, *from;
static uint32_t frame_no;
static int kit_of[2];
static uint16_t pal[NIDS * 64];      // 선수마다 몸 32색 + 머리 32색
#define NTEX (2 * L3_LODS + L3_LODS * L3_STYLES * L3_EXPR)
static uint32_t texaddr[NTEX];
static int hero_id = -1, hero_now;      // 이번 화면에 주인공을 좋은 모델로 그렸나
static int on_last, on_now, act_now, act_last, hi_now;      // 이번·지난 화면에 보인 선수, 그중 공을 다루는 선수, 고급 모델로 그린 수
static bool want_hi;
int r3_scene_vtx;      // 선수 말고 다른 것들이 쓴 꼭짓점 (r3d.c)
static int scene_last;
static bool tex_in;
#define PAL0 0x2000
static const void *S(int i) { return mem + sec[i][0] - mem0; }
bool r3_live_load(void) {
    if (r3_models) return true;
    FILE *f = fopen("nitro:/live3d.bin", "rb");
    if (!f) return false;
    uint32_t h[2];
    bool ok = fread(h, 4, 2, f) == 2 && h[0] == 0x3344534C && h[1] <= 32 && fread(sec, 8, h[1], f) == h[1];
    if (ok) {
        nsec = h[1]; mem0 = sec[0][0];
        uint32_t end = sec[L3_SEC_TEX][0];      // 뒤 두 칸(그림)은 비디오 메모리로 바로 간다
        mem = memalign(32, end - mem0); bodies = calloc(NIDS, sizeof(L3Body)); from = calloc(NIDS, sizeof(L3Body));
        ok = mem && bodies && from && fseek(f, (long)mem0, SEEK_SET) == 0 && fread(mem, 1, end - mem0, f) == end - mem0;
        if (ok) DC_FlushRange(mem, end - mem0);
    }
    fclose(f);
    if (!ok) { free(mem); free(bodies); free(from); mem = NULL; return false; }
    clips = S(0); keys = S(1); boff = S(2); brest = boff + L3_BONES;
    for (int i = 0; i < NIDS; i++) bodies[i].clip = -1;
    r3_models = 1;
    return true;
}
// 그림을 뱅크 두 장에 올린다 (경기 동안 바뀌지 않는다). 컷신·이야기 화면이 뱅크를 쓰고 나면 다시 부른다
void r3_live_vram(void) {
    if (!r3_models) return;
    hero_id = -1;
    FILE *f = fopen("nitro:/live3d.bin", "rb"); uint8_t *tmp = memalign(32, 8192);
    if (!f || !tmp) { if (f) fclose(f); free(tmp); return; }
    setvbuf(f, NULL, _IONBF, 0);
    vramSetBankB(VRAM_B_LCD); vramSetBankD(VRAM_D_LCD);
    uint32_t at = 0;
    for (int i = 0; i < NTEX; i++) {
        int j = i - 2 * L3_LODS, half = L3_STYLES * L3_EXPR;      // 몸: 단계 × 팀, 머리: 단계 × 머리 모양 × 표정
        if (L3_HI_MAX == 0 && (j < 0 ? i >= 2 : j >= half)) { texaddr[i] = 0; continue; }      // 안 쓰는 고급 그림은 올리지 않는다: 그 자리에 하이라이트 주인공이 들어간다
        uint32_t n = j < 0 ? L3_BODY_BYTES : j < half ? L3_HEAD_BYTES0 : L3_HEAD_BYTES1;
        uint32_t off = j < 0 ? sec[L3_SEC_TEX][0] + (uint32_t)(i / 2 * L3_KITS + kit_of[i & 1]) * n : sec[L3_SEC_TEX + 1][0] + (j < half ? (uint32_t)j * n : (uint32_t)half * L3_HEAD_BYTES0 + (uint32_t)(j - half) * n);
        texaddr[i] = at;
        uint8_t *dst = at < 0x20000 ? (uint8_t *)VRAM_B + at : (uint8_t *)VRAM_D + (at - 0x20000);
        fseek(f, (long)off, SEEK_SET);
        for (uint32_t o = 0; o < n; o += 8192) { uint32_t k = n - o < 8192 ? n - o : 8192; fread(tmp, 1, k, f); DC_FlushRange(tmp, k); dmaCopyWords(3, tmp, dst + o, k); }
        at += n;
    }
    vramSetBankB(VRAM_B_TEXTURE_SLOT0); vramSetBankD(VRAM_D_TEXTURE_SLOT1);
    free(tmp); fclose(f); tex_in = true;
}
// 하이라이트 주인공 (tools/mkhero.py): 장면이 시작될 때 한 사람만 좋은 모델로 올린다. 몸·손 그림은 뱅크 D, 얼굴 그림과 색표는 경기용 것을 그대로 쓴다
static uint8_t *hero_buf; static uint32_t hero_l[4];      // 명령 묶음: 머리, 몸, 손, 목·귀 피부
void r3_hero_load(int id, int style, int kit) {
    hero_id = -1;
    if (!tex_in) return;
    FILE *f = fopen("nitro:/hero3d.bin", "rb");
    if (!f) return;
    setvbuf(f, NULL, _IONBF, 0);
    uint32_t h[1 + HERO_N], len[4], sum = 0;
    bool ok = fread(h, 4, 1 + HERO_N, f) == 1 + HERO_N && h[0] == 0x4F524548;
    const uint32_t *t = h + 1, L[4] = {t[style], t[HERO_BODY], t[HERO_HAND], t[HERO_SKIN + style]};
    for (int i = 0; ok && i < 4; i++) { fseek(f, (long)L[i], SEEK_SET); ok = fread(&len[i], 4, 1, f) == 1; hero_l[i] = sum; sum += (len[i] + 1) * 4; }
    r3_live_wait(); free(hero_buf); hero_buf = ok ? memalign(32, sum) : NULL;
    uint8_t *tmp = hero_buf ? memalign(32, 8192) : NULL;
    if (!tmp) { fclose(f); return; }
    for (int i = 0; ok && i < 4; i++) { fseek(f, (long)L[i], SEEK_SET); ok = fread(hero_buf + hero_l[i], 4, len[i] + 1, f) == len[i] + 1; }
    DC_FlushRange(hero_buf, sum);
    const uint32_t src[2] = {t[HERO_KIT] + (uint32_t)(kit & 7) * HERO_KIT_BYTES, t[HERO_HTEX]}, n[2] = {HERO_KIT_BYTES, HERO_HTEX_BYTES};
    vramSetBankD(VRAM_D_LCD);      // 경기용 그림은 뱅크 B 안에 다 들어가므로(r3_live_vram) 화면은 깨지지 않는다
    for (int i = 0; ok && i < 2; i++) {
        fseek(f, (long)src[i], SEEK_SET);
        for (uint32_t o = 0; o < n[i] && ok; o += 8192) { ok = fread(tmp, 1, 8192, f) == 8192; DC_FlushRange(tmp, 8192); dmaCopyWords(3, tmp, (uint8_t *)VRAM_D + i * 0x10000 + o, 8192); }
    }
    vramSetBankD(VRAM_D_TEXTURE_SLOT1);
    free(tmp); fclose(f);
    if (ok) hero_id = id;
}
void r3_live_drop(void) { tex_in = false; hero_id = -1; }
bool r3_live_on(void) { return tex_in; }
const uint8_t *r3_kit_rgb(int kit, bool libero) { return L3_KIT[kit].c[libero][0]; }
int r3_kit(const char *sn) { for (int i = 0; i < L3_KITS; i++) if (!strncmp(sn, L3_KIT[i].sn, 3)) return i; return 0; }
void r3_live_team(int team, const char *sn) { kit_of[team] = r3_kit(sn); }
static uint16_t c5(int r, int g, int b) { if (r > 255) r = 255; if (g > 255) g = 255; if (b > 255) b = 255; return (uint16_t)(r >> 3 | (g >> 3) << 5 | (b >> 3) << 10); }
void r3_live_player(int id, int team, bool libero, int skin, const uint8_t hair[3]) {
    static const uint8_t SK[3][3] = {{250, 222, 206}, {222, 170, 132}, {146, 96, 68}}, HB[L3_HEAD_COLS][4] = L3_HEAD_PAL, BB[32][5] = L3_BODY_PAL;
    uint16_t *b = &pal[id * 64], *h = b + 32;
    const uint8_t (*k)[3] = L3_KIT[kit_of[team]].c[libero];
    const uint8_t *s = SK[skin % 3];
    for (int i = 0; i < 32; i++) {
        const uint8_t *m = BB[i], *c = m[0] == 0 ? s : m[0] < 8 ? k[m[0] - 1] : NULL;
        b[i] = c ? c5((c[0] * m[1] >> 7) + m[4], (c[1] * m[2] >> 7) + m[4], (c[2] * m[3] >> 7) + m[4]) : c5(m[1], m[2], m[3]);
    }
    for (int i = 0; i < L3_HEAD_COLS; i++) {
        const uint8_t *c = HB[i];
        int w = c[1] > 64 ? (c[1] - 64) * 29 >> 6 : 0;      // 밝은 단계에는 흰빛을 조금
        h[i] = c[0] == 1 ? c5(c[1] * s[0] / 252, c[2] * s[1] / 237, c[3] * s[2] / 231) : c[0] == 2 ? c5(c[1] * hair[0] / 64 + w, c[2] * hair[1] / 64 + w, c[3] * hair[2] / 64 + w) : c5(c[1], c[2], c[3]);
    }
}
void r3_live_pal(void) {
    DC_FlushRange(pal, sizeof(pal)); vramSetBankE(VRAM_E_LCD); dmaCopy(pal, (uint8_t *)VRAM_E + PAL0, sizeof(pal)); vramSetBankE(VRAM_E_TEX_PALETTE);
}
void r3_live_expr(int id, int e) { if (id < NIDS && bodies) bodies[id].expr = (uint8_t)e; }
// 화면마다 한 번: 빛과 만화풍 두 단 명암표
void r3_live_begin(void) {
    if (!tex_in) return;
    frame_no++;
    act_last = act_now; scene_last = r3_scene_vtx > 900 ? r3_scene_vtx : 900;      // 컷신에서 돌아온 첫 화면은 지난 값이 0 이다: 코트·네트 몫을 늘 남겨 둔다
    on_last = on_now;
    on_now = act_now = hi_now = hero_now = r3_scene_vtx = 0;
    static const int T[2] = {RGB15(28, 25, 26), RGB15(31, 31, 31)};
    for (int i = 0; i < 32; i++) GFX_TOON_TABLE[i] = (uint16_t)T[i >= 5];
    glLight(0, RGB15(31, 31, 31), floattov10(L3_LX), floattov10(L3_LY), floattov10(L3_LZ));
    GFX_DIFFUSE_AMBIENT = 0x7FFF; GFX_SPECULAR_EMISSION = 0;
}
HOT __attribute__((noinline)) static void pose(L3Body *b, L3Body *old, int c, float t) {
    const L3Clip *cl = &clips[c]; const L3Key *k = keys + cl->first;
    int tt = (int)(t * (cl->loop ? 16384.0f : 4096.0f)), lo = 0, hi = cl->n - 1;
    while (hi - lo > 1) { int m = (lo + hi) >> 1; if (k[m].t <= tt) lo = m; else hi = m; }
    const L3Key *a = k + lo, *z = k + hi;
    int d = z->t - a->t, u = d > 0 ? ((tt - a->t) << 12) / d : 0;
    u = u < 0 ? 0 : u > 4096 ? 4096 : u;
    if (b->clip != c) {
        b->w = b->clip < 0 || b->seen + 3 < frame_no ? 0 : 3;      // 동작이 바뀌면 세 화면(0.1초) 동안 앞 자세에서 이어진다
        if (b->w) { memcpy(old->q, b->q, sizeof(b->q)); memcpy(old->p, b->p, sizeof(b->p)); }
        b->clip = (int16_t)c;
    } else if (b->seen != frame_no && b->w) b->w--;
    b->seen = frame_no;
    int mix = b->w * 1024;      // 앞 자세가 남은 비율
    for (int i = 0; i < 3; i++) { int v = a->p[i] + (((z->p[i] - a->p[i]) * u) >> 12); b->p[i] = (int16_t)(v + (((old->p[i] - v) * mix) >> 12)); }
    for (int j = 0; j < L3_BONES; j++) {
        const int16_t *p = a->q[j], *q = z->q[j]; int16_t *o = b->q[j]; int v[4];
        int s = p[0] * q[0] + p[1] * q[1] + p[2] * q[2] + p[3] * q[3] < 0 ? -1 : 1;
        for (int i = 0; i < 4; i++) v[i] = p[i] + (((s * q[i] - p[i]) * u) >> 12);
        if (mix) {
            const int16_t *r = old->q[j]; int e = v[0] * r[0] + v[1] * r[1] + v[2] * r[2] + v[3] * r[3] < 0 ? -1 : 1;
            for (int i = 0; i < 4; i++) v[i] += ((e * r[i] - v[i]) * mix) >> 12;
            int n = (v[0] * v[0] + v[1] * v[1] + v[2] * v[2] + v[3] * v[3]) >> 14, g = 24576 - (n >> 1); g = (g * (49152 - ((n * ((g * g) >> 14)) >> 14))) >> 15;      // 1/√n (뉴턴 한 번)
            for (int i = 0; i < 4; i++) v[i] = (v[i] * g) >> 14;
        }
        for (int i = 0; i < 4; i++) o[i] = (int16_t)v[i];
    }
}
// 명령 묶음을 3D 칩에 보낸다. DS 에는 다른 DMA 통로가 함께 돌면 GX FIFO 전송이 깨지는 버그가 있어 네 통로가 모두 빌 때까지 기다린다
// (Nitro Engine NEDisplayList.c). 끝나기를 기다리지 않으므로, 3D 명령을 쓰기 전에는 꼭 r3_live_wait()
static void list(const uint32_t *l) {
    while ((DMA_CR(0) | DMA_CR(1) | DMA_CR(2) | DMA_CR(3)) & DMA_BUSY) ;
    DMA_SRC(0) = (uint32_t)(l + 1); DMA_DEST(0) = (uint32_t)&GFX_FIFO; DMA_CR(0) = DMA_FIFO | l[0];
}
static int zslot; void r3_live_depth(int *zi) { zslot = *zi; *zi += 1100; }
uint32_t r3_live_us[2];
static int expect = 12;
void r3_live_expect(int n) { expect = n; }
void r3_live_near(bool on) { want_hi = on; }
int r3_live_polys(void) { return hero_now * (HERO_FRONT - L3_FRONT0) + on_now * L3_FRONT0 + hi_now * (L3_FRONT1 - L3_FRONT0) + r3_scene_vtx / 4; }
int r3_live_verts(void) { return hero_now * (HERO_VERT - L3_VERT0) + on_now * L3_VERT0 + hi_now * (L3_VERT1 - L3_VERT0) + r3_scene_vtx; }
// 뼈 자세 → 위치 행렬 (행 벡터 순서 4x3). 앞 선수의 묶음이 3D 칩에서 그려지는 동안 CPU 는 여기까지 미리 계산한다
HOT __attribute__((noinline)) static void skeleton(const L3Body *b, int32_t T[L3_BONES][12]) {
    int P[L3_BONES][3], M[L3_BONES][9];
    for (int j = 0; j < L3_BONES; j++) {
        int x = b->q[j][0], y = b->q[j][1], z = b->q[j][2], w = b->q[j][3];
        int xx = x * x >> 15, yy = y * y >> 15, zz = z * z >> 15, xy = x * y >> 15, xz = x * z >> 15, yz = y * z >> 15, wx = w * x >> 15, wy = w * y >> 15, wz = w * z >> 15;      // 두 배 값이 1/4096 단위
        int *m = M[j], *p = P[j], par = L3_PAR[j];
        m[0] = 4096 - yy - zz; m[1] = xy - wz; m[2] = xz + wy; m[3] = xy + wz; m[4] = 4096 - xx - zz; m[5] = yz - wx; m[6] = xz - wy; m[7] = yz + wx; m[8] = 4096 - xx - yy;
        const int16_t *r = brest[j]; int32_t *t = T[j];
        if (par < 0) { p[0] = b->p[0]; p[1] = b->p[1]; p[2] = b->p[2]; }
        else { const int *g = M[par], *e = P[par]; const int16_t *o = boff[j]; for (int i = 0; i < 3; i++) p[i] = e[i] + ((g[i * 3] * o[0] + g[i * 3 + 1] * o[1] + g[i * 3 + 2] * o[2]) >> 12); }
        for (int i = 0; i < 3; i++) { t[i] = m[i * 3]; t[3 + i] = m[i * 3 + 1]; t[6 + i] = m[i * 3 + 2]; t[9 + i] = p[i] - ((m[i * 3] * r[0] + m[i * 3 + 1] * r[1] + m[i * 3 + 2] * r[2]) >> 12); }
    }
}
HOT __attribute__((noinline)) static void load_bones(const int32_t T[][12], int n) {
    for (int j = 0; j < n; j++) {
        const int32_t *t = T[j];
        MATRIX_RESTORE = 30;
        for (int i = 0; i < 12; i += 4) { MATRIX_MULT4x3 = t[i]; MATRIX_MULT4x3 = t[i + 1]; MATRIX_MULT4x3 = t[i + 2]; MATRIX_MULT4x3 = t[i + 3]; }
        MATRIX_STORE = j;
    }
}
void r3_live_draw(const V2 q[4], bool flip, const R3Actor *a) {
    uint32_t t0 = cpuGetTiming();
    int id = (int)a->id, c = (int)a->clip, st = (int)a->style % L3_STYLES;
    L3Body *b = &bodies[id];
    // 화면 밖이면 그리지 않는다 (칸은 4m 폭이라 몸이 닿을 수 있는 가운데만 본다)
    float mx = (q[0].x + q[1].x + q[2].x + q[3].x) * .25f, hw = (q[1].x - q[0].x) * .36f;
    if (mx + hw < 0 || mx - hw > 256 || q[3].y < 0 || q[0].y > 192) return;
    // 고급 모델: 공을 다루는 선수 먼저, 그다음 카메라에 가까운 선수부터 (뒤에서 앞으로 그리므로 나중 순서). 면 2048·꼭짓점 6144 한도에서 남는 만큼만
    static int room;
    if (!on_now) {
        int n = expect, f = (1960 - scene_last / 4 - n * L3_FRONT0) / (L3_FRONT1 - L3_FRONT0), v = (5900 - scene_last - n * L3_VERT0) / (L3_VERT1 - L3_VERT0);
        room = f < v ? f : v; if (room > L3_HI_MAX) room = L3_HI_MAX;
    }
    on_now++; act_now += want_hi;
    if (on_now > expect) room--;      // 어림보다 많이 나오면 그만큼 고급 모델을 줄인다
    bool hi = hi_now < room && (want_hi || expect - on_now < room - act_last);
    hi_now += hi;
    int32_t T[L3_BONES + HERO_PAIRS][12];
    pose(b, &from[id], c, a->t);
    skeleton(b, T);
    // 하이라이트 주인공: 면 한도에 들어갈 때만. 한 장면 안에서 좋은 모델과 보통 모델을 오가지 않게, 한 번 못 들어가면 그 장면 끝까지 보통 모델
    bool hero = a->hero > 0 && id == hero_id;
    if (hero) {
        static int shot, age, deny;
        if (shot != (int)a->hero) { shot = (int)a->hero; age = 0; deny = 0; }
        int rest = (age >= 2 && on_last < expect ? on_last : expect) - 1;      // 함께 그릴 선수: 어림(expect)은 넉넉하므로 지난 화면에 실제로 그린 수로. 장면이 막 바뀐 두 화면은 앞 장면의 수라서 어림을 쓴다
        bool fit = 1960 - scene_last / 4 - rest * L3_FRONT0 >= HERO_FRONT && 6000 - scene_last - rest * L3_VERT0 >= HERO_VERT;
        if (++age > 4 && !fit) deny = 1;
        hero = fit && !deny;
    }
    if (hero) for (int i = 0; i < HERO_PAIRS; i++) for (int k = 0; k < 12; k++) T[L3_BONES + i][k] = (T[HERO_PAIR[i][0]][k] + T[HERO_PAIR[i][1]][k]) >> 1;
    hero_now += hero;
    // 투영: 선수 칸 네 모서리(기울임·눌림 포함) 그대로의 아핀 변환. 깊이는 이 선수 몫의 얇은 층 안에서만 쓴다
    float ex = (q[1].x - q[0].x) * (1 / R3_CELL_W), ey = (q[1].y - q[0].y) * (1 / R3_CELL_W), gx = (q[0].x - q[3].x) * (1 / R3_CELL_H), gy = (q[0].y - q[3].y) * (1 / R3_CELL_H);
    float ox = (q[2].x + q[3].x) * .5f + gx * R3_CELL_UNDER, oy = (q[2].y + q[3].y) * .5f + gy * R3_CELL_UNDER;
    if (flip) { ex = -ex; ey = -ey; }
    #define X(v) ((int)((v) * (4096 / 128.0f)))
    #define Y(v) ((int)((v) * (-4096 / 96.0f)))
    int pr[6] = {X(ex), Y(ey), X(gx), Y(gy), X(ox) - 4096, Y(oy) + 4096};
    // 바탕: 카메라 × 돌아선 각도
    static int CAM[3][3] = L3_CAMI; static float cam_p;      // 하이라이트 카메라가 높거나 낮으면 내려다보는 각도를 바꾼다
    if (cam_p != a->pitch) {
        static const int BASE[3][3] = L3_CAMI;
        cam_p = a->pitch;
        float p = 0.13963f + cam_p, sp = sinf(p) * 4096, cp = cosf(p) * 4096; const float cy = 0.96593f, sy = 0.25882f;
        const float M[3][3] = {{sy * 4096, 0, cy * 4096}, {cy * sp, cp, -sy * sp}, {-cy * cp, sp, sy * cp}};
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) CAM[i][j] = cam_p == 0 ? BASE[i][j] : (int)M[i][j];
    }
    int ang = (int)(a->turn * (32768 / 6.2831853f)), cs = cosLerp((int16_t)ang), sn = sinLerp((int16_t)ang), R[3][3];
    for (int i = 0; i < 3; i++) { R[0][i] = (CAM[i][0] * cs - CAM[i][2] * sn) >> 12; R[1][i] = CAM[i][1]; R[2][i] = (CAM[i][0] * sn + CAM[i][2] * cs) >> 12; }
    uint32_t t1 = cpuGetTiming(); r3_live_us[0] += t1 - t0;
    r3_live_wait();      // 여기부터 3D 명령
    glMatrixMode(GL_PROJECTION); glPushMatrix();
    MATRIX_LOAD4x4 = pr[0]; MATRIX_LOAD4x4 = pr[1]; MATRIX_LOAD4x4 = 0; MATRIX_LOAD4x4 = 0;
    MATRIX_LOAD4x4 = pr[2]; MATRIX_LOAD4x4 = pr[3]; MATRIX_LOAD4x4 = 0; MATRIX_LOAD4x4 = 0;
    MATRIX_LOAD4x4 = 0; MATRIX_LOAD4x4 = 0; MATRIX_LOAD4x4 = -(1100 * 1037 >> 12) * 10 / 26; MATRIX_LOAD4x4 = 0;
    MATRIX_LOAD4x4 = pr[4]; MATRIX_LOAD4x4 = pr[5]; MATRIX_LOAD4x4 = -4200 - (((zslot + 550) * 1037) >> 12); MATRIX_LOAD4x4 = 4096;
    glMatrixMode(GL_MODELVIEW);
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) MATRIX_LOAD4x3 = R[i][j];
    MATRIX_LOAD4x3 = 0; MATRIX_LOAD4x3 = 0; MATRIX_LOAD4x3 = 0;
    MATRIX_STORE = 30;
    load_bones(T, hero ? L3_BONES + HERO_PAIRS : L3_BONES);
    glPolyFmt(POLY_ALPHA(31) | (flip ? POLY_CULL_FRONT : POLY_CULL_BACK) | POLY_ID(8 + id % 32) | POLY_TOON_HIGHLIGHT | POLY_FORMAT_LIGHT0);
    if (hero) {
        GFX_TEX_FORMAT = L3_HEAD0_FMT | (texaddr[2 * L3_LODS + st * L3_EXPR + b->expr] >> 3); GFX_PAL_FORMAT = (PAL0 + id * 128 + 64) >> 4;
        list((const uint32_t *)(hero_buf + hero_l[0])); list((const uint32_t *)(hero_buf + hero_l[3])); r3_live_wait();      // 피부는 머리 색표를 함께 쓴다
        GFX_PAL_FORMAT = (PAL0 + id * 128) >> 4;      // 몸·손의 그림 자리는 묶음 안에 들어 있다
        list((const uint32_t *)(hero_buf + hero_l[1])); list((const uint32_t *)(hero_buf + hero_l[2]));
        r3_live_us[1] += cpuGetTiming() - t1;
        return;
    }
    // 짧은 머리를 먼저 보내고 기다린 다음, 긴 몸은 보내 놓고 돌아간다. 몸 묶음 끝에 행렬을 되돌리는 명령까지 들어 있다
    GFX_TEX_FORMAT = (hi ? L3_HEAD1_FMT : L3_HEAD0_FMT) | (texaddr[2 * L3_LODS + (hi * L3_STYLES + st) * L3_EXPR + b->expr] >> 3); GFX_PAL_FORMAT = (PAL0 + id * 128 + 64) >> 4;
    list(S(L3_SEC_HEAD + st * L3_LODS + hi));
    r3_live_wait();
    GFX_TEX_FORMAT = L3_BODY_FMT | (texaddr[hi * 2 + (id >= 12)] >> 3); GFX_PAL_FORMAT = (PAL0 + id * 128) >> 4;
    list(S(L3_SEC_BODY + hi));
    r3_live_us[1] += cpuGetTiming() - t1;
}
#endif
