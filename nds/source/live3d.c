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
#include "look.h"
#define NIDS 26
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
#define BPAL 96                     // 몸 색표 칸 (장비 구역까지, 16의 배수). 그 뒤 32칸이 머리
#define PALN (BPAL + 32)
static uint16_t pal[NIDS * PALN];   // 선수마다
static uint32_t texbody[2], texhead[L3_HEADS][L3_EXPR];      // 머리 그림은 이번 경기에 나오는 모양만 올린다
static uint8_t hair_of[NIDS];
static int hero_id = -1, hero_now;      // 이번 화면에 주인공을 좋은 모델로 그렸나
static int on_last, on_now;      // 이번·지난 화면에 보인 선수 수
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
    // 먼저 두 팀 옷, 그다음 머리. 선발부터 올려 뱅크 B 를 채우고, 넘치면 뱅크 D 끝의 빈자리(주인공이 쓰지 않는 40KB)에 둔다
    uint32_t at = 0; uint8_t order[L3_HEADS], n = 0; bool seen[L3_HEADS] = {0};
    for (int i = 0; i < 12; i++) for (int t = 0; t < 2; t++) { int h = L3_HEAD_OF[hair_of[t * 12 + i]]; if (!seen[h]) { seen[h] = true; order[n++] = (uint8_t)h; } }
    for (int i = 0; i < 2 + n; i++) {
        uint32_t size = i < 2 ? L3_BODY_BYTES : L3_HEAD_BYTES * L3_EXPR, off = i < 2 ? sec[L3_SEC_TEX][0] + (uint32_t)kit_of[i] * size : sec[L3_SEC_TEX + 1][0] + (uint32_t)order[i - 2] * size;
        if (at < 0x20000 && at + size > 0x20000) at = 0x36000;
        if (i < 2) texbody[i] = at; else for (int e = 0; e < L3_EXPR; e++) texhead[order[i - 2]][e] = at + (uint32_t)e * L3_HEAD_BYTES;
        uint8_t *dst = at < 0x20000 ? (uint8_t *)VRAM_B + at : (uint8_t *)VRAM_D + (at - 0x20000);
        fseek(f, (long)off, SEEK_SET);
        for (uint32_t o = 0; o < size; o += 8192) { uint32_t k = size - o < 8192 ? size - o : 8192; fread(tmp, 1, k, f); DC_FlushRange(tmp, k); dmaCopyWords(3, tmp, dst + o, k); }
        at += size;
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
    vramSetBankD(VRAM_D_LCD);      // 선발의 그림은 뱅크 B 에 있으므로(r3_live_vram) 화면은 깨지지 않는다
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
void r3_live_hair(int id, int hair) { hair_of[id] = (uint8_t)(hair % L3_STYLES); }
void r3_live_player(int id, int team, bool libero, int skin, const uint8_t hair[3], const Look *lk) {
    static const uint8_t SK[3][3] = {{250, 222, 206}, {222, 170, 132}, {146, 96, 68}}, HB[L3_HEAD_COLS][4] = L3_HEAD_PAL, BB[L3_BODY_COLS][5] = L3_BODY_PAL;
    uint16_t *b = &pal[id * PALN], *h = b + BPAL;
    const uint8_t (*k)[3] = L3_KIT[kit_of[team]].c[libero];
    const uint8_t *s = SK[skin % 3];
    for (int i = 0; i < L3_ZONE0; i++) {
        const uint8_t *m = BB[i], *c = m[0] == 0 ? s : m[0] < 8 ? k[m[0] - 1] : NULL;
        b[i] = c ? c5((c[0] * m[1] >> 7) + m[4], (c[1] * m[2] >> 7) + m[4], (c[2] * m[3] >> 7) + m[4]) : c5(m[1], m[2], m[3]);
    }
    for (int z = 0; z < 12; z++) for (int l = 0; l < 5; l++) b[L3_ZONE0 + z * 5 + l] = b[z < 8 ? L3_LEG[lk->leg][z][l] : L3_ARM[lk->arm][z - 8][l]];      // 장비: 구역 색만 바꾼다
    for (int i = 0; i < L3_HEAD_COLS; i++) {
        const uint8_t *c = HB[i];
        int w = c[1] > 64 ? (c[1] - 64) * 29 >> 6 : 0;      // 밝은 단계에는 흰빛을 조금
        h[i] = c[0] == 1 ? c5(c[1] * s[0] / 252, c[2] * s[1] / 237, c[3] * s[2] / 231) : c[0] == 2 ? c5(c[1] * hair[0] / 64 + w, c[2] * hair[1] / 64 + w, c[3] * hair[2] / 64 + w) : c5(c[1], c[2], c[3]);
    }
    if (lk->band) {      // 헤어밴드: 25~28 가운데 띠, 29~31 은 넓은 수건만
        static const uint8_t DARK[3] = {54, 52, 66}, WHITE[3] = {250, 248, 246}, K[7] = {95, 110, 122, 128, 102, 118, 128};
        const uint8_t *c = lk->band == BAND_TEAM ? k[0] : lk->band == BAND_BLACK ? DARK : WHITE;
        for (int i = 0; i < (lk->band == BAND_TOWEL ? 7 : 4); i++) h[25 + i] = c5(c[0] * K[i] >> 7, c[1] * K[i] >> 7, c[2] * K[i] >> 7);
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
    scene_last = r3_scene_vtx > 900 ? r3_scene_vtx : 900;      // 컷신에서 돌아온 첫 화면은 지난 값이 0 이다: 코트·네트 몫을 늘 남겨 둔다
    on_last = on_now;
    on_now = hero_now = r3_scene_vtx = 0;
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
int r3_live_polys(void) { return hero_now * (HERO_FRONT - L3_FRONT) + on_now * L3_FRONT + r3_scene_vtx / 4; }
int r3_live_verts(void) { return hero_now * (HERO_VERT - L3_VERT) + on_now * L3_VERT + r3_scene_vtx; }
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
    on_now++;
    int32_t T[L3_BONES + HERO_PAIRS][12];
    pose(b, &from[id], c, a->t);
    skeleton(b, T);
    // 하이라이트 주인공: 면 한도에 들어갈 때만. 한 장면 안에서 좋은 모델과 보통 모델을 오가지 않게, 한 번 못 들어가면 그 장면 끝까지 보통 모델
    bool hero = a->hero > 0 && id == hero_id;
    if (hero) {
        static int shot, age, deny;
        if (shot != (int)a->hero) { shot = (int)a->hero; age = 0; deny = 0; }
        int rest = (age >= 2 && on_last < expect ? on_last : expect) - 1;      // 함께 그릴 선수: 어림(expect)은 넉넉하므로 지난 화면에 실제로 그린 수로. 장면이 막 바뀐 두 화면은 앞 장면의 수라서 어림을 쓴다
        bool fit = 1960 - scene_last / 4 - rest * L3_FRONT >= HERO_FRONT && 6000 - scene_last - rest * L3_VERT >= HERO_VERT;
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
        GFX_TEX_FORMAT = L3_HEAD_FMT | (texhead[L3_HEAD_OF[st]][b->expr] >> 3); GFX_PAL_FORMAT = (PAL0 + (id * PALN + BPAL) * 2) >> 4;
        list((const uint32_t *)(hero_buf + hero_l[0])); list((const uint32_t *)(hero_buf + hero_l[3])); r3_live_wait();      // 피부는 머리 색표를 함께 쓴다
        GFX_PAL_FORMAT = (PAL0 + id * PALN * 2) >> 4;      // 몸·손의 그림 자리는 묶음 안에 들어 있다
        list((const uint32_t *)(hero_buf + hero_l[1])); list((const uint32_t *)(hero_buf + hero_l[2]));
        r3_live_us[1] += cpuGetTiming() - t1;
        return;
    }
    // 짧은 머리를 먼저 보내고 기다린 다음, 긴 몸은 보내 놓고 돌아간다. 몸 묶음 끝에 행렬을 되돌리는 명령까지 들어 있다
    GFX_TEX_FORMAT = L3_HEAD_FMT | (texhead[L3_HEAD_OF[st]][b->expr] >> 3); GFX_PAL_FORMAT = (PAL0 + (id * PALN + BPAL) * 2) >> 4;
    list(S(L3_SEC_HEAD + st));
    r3_live_wait();
    GFX_TEX_FORMAT = L3_BODY_FMT | (texbody[id >= 12] >> 3); GFX_PAL_FORMAT = (PAL0 + id * PALN * 2) >> 4;
    list(S(L3_SEC_BODY));
    r3_live_us[1] += cpuGetTiming() - t1;
}
#endif
