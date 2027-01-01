// DS 경기 선수 실시간 3D (2026-12-23 사용자 "Ds도 3d로 하는걸로"). 재료는 tools/mkds3d.py → nitro:/live3d.bin
// CPU 는 뼈 자세(정수 사원수)만 계산하고, 꼭짓점 변환·조명·뒷면 버리기는 3D 칩이 한다. 삼각형 묶음은 미리 만든 명령 목록을 DMA 로 보낸다
#if defined(M3D) && !defined(SPIKE_HOST)
#include <nds.h>
#include "task.h"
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
// 명령 묶음을 줄 세워 보낸다: 묶음 하나가 3D 칩에 다 들어가면 DMA 끝 인터럽트가 다음 것을 바로 건다. CPU 는 기다리지 않고 다음 선수의 자세를 셈한다
// (전에는 선수마다 머리 묶음이 끝나기를 기다려 한 장에 3ms 넘게 놀았다). DS 에는 다른 DMA 통로가 함께 돌면 GX FIFO 전송이 깨지는 버그가 있어
// (Nitro Engine NEDisplayList.c) 줄이 빌 때까지는 다른 DMA 를 걸지 않는다: 화면으로 보내는 곳(main.c)과 파일을 읽는 곳은 먼저 r3_live_wait()
#define GXQ 64
typedef struct { const uint32_t *l; uint32_t tex, pal; } GxJob;      // 묶음(첫 단어 = 길이), 보내기 전에 바꿀 그림 자리 (tex 0 = 그대로)
static DTCM_BSS GxJob gxq[GXQ];
static DTCM_BSS volatile uint32_t gx_in, gx_out;      // 세운 수, 다 보낸 수
volatile uint8_t r3_gx_busy;
static inline __attribute__((always_inline)) void gx_go(void) {
    const GxJob *j = &gxq[gx_out % GXQ];
    while ((DMA_CR(0) | DMA_CR(1) | DMA_CR(2) | DMA_CR(3)) & DMA_BUSY) ;
    if (j->tex) { GFX_TEX_FORMAT = j->tex; GFX_PAL_FORMAT = j->pal; }
    DMA_SRC(0) = (uint32_t)(j->l + 1); DMA_DEST(0) = (uint32_t)&GFX_FIFO; DMA_CR(0) = DMA_FIFO | DMA_IRQ_REQ | j->l[0];
}
static ITCM_CODE __attribute__((target("arm"))) void gx_irq(void) {
    if (!r3_gx_busy) return;
    gx_out++;
    if (gx_out != gx_in) gx_go(); else r3_gx_busy = 0;
}
bool r3_live_sent(void) { return (!r3_gx_busy || (gx_in - gx_out == 1 && !(DMA_CR(0) & DMA_BUSY))) && (GFX_STATUS & (1u << 26)); }
ITCM_CODE __attribute__((target("arm"), noinline)) void r3_live_list(const uint32_t *l, uint32_t tex, uint32_t pal) {
    static bool ready;
    if (!ready) { ready = true; irqSet(IRQ_DMA0, gx_irq); irqEnable(IRQ_DMA0); }
    while (gx_in - gx_out >= GXQ) ;
    GxJob *j = &gxq[gx_in % GXQ]; j->l = l; j->tex = tex; j->pal = pal;
    const int ime = enterCriticalSection();
    gx_in++;
    if (!r3_gx_busy) { r3_gx_busy = 1; gx_go(); }
    leaveCriticalSection(ime);
}
typedef struct { uint16_t first, n; uint32_t loop; } L3Clip;
typedef struct { int16_t t, p[3], q[L3_BONES][4]; } L3Key;      // 시각(되풀이 1/16384 바퀴, 아니면 1/4096초), 골반 자리(1/4096m), 뼈마다 선 자세에서 돈 만큼(1/16384)
typedef struct { int16_t q[L3_BONES][4], p[3]; int16_t clip; uint8_t len, expr; uint32_t seen, t0; } L3Body;      // len·t0: 앞 자세에서 이어지는 시간과 시작한 때 (1/60초, len 0 = 잇지 않는다)
static uint8_t *mem;            // 동작·뼈·그리기 목록
static uint32_t sec[32][2], nsec, mem0;
static const L3Clip *clips;
static const L3Key *keys;
static const int16_t (*boff)[3], (*brest)[3];
static L3Body *bodies, *from;
static uint32_t frame_no;
extern volatile uint32_t vblanks;      // main.c: 1/60초마다 하나
static uint32_t vb_now, vb_last;       // 이번·지난 화면을 그리기 시작한 때
static int kit_of[2];
#define BPAL 96                     // 몸 색표 칸 (장비 구역까지, 16의 배수). 그 뒤가 머리
#define PALN (BPAL + 48)             // 머리 32칸 + 밴드 밑 앞머리 16칸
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
// 명령 묶음을 더 짧은 명령으로 바꿔 적는다 (경기 시작 전에 한 번). 그림은 그대로다: 꼭짓점은 앞 꼭짓점에서 1/8m 안쪽이면 차이만(VTX_DIFF, 두 단어 → 한 단어),
// 한 축이 같으면 나머지 두 축만 보내고, 앞과 같은 그림 자리(TEXCOORD)는 빼낸다. 선수 한 명 3,300단어 → 2,600단어. 쓰인 뼈 번호를 bones 에 모은다
static void repack(uint32_t *l, uint32_t *tmp, uint32_t *bones) {
    uint32_t n = l[0], o = 0, at = 0, slot = 4, tex = 0; const uint32_t *w = l + 1; int last[3]; bool first = true, had_tex = false;
    #define PUT(c) do { if (slot == 4) { slot = 0; at = o; tmp[o++] = 0; } tmp[at] |= (uint32_t)(c) << (8 * slot++); } while (0)
    for (uint32_t i = 0; i < n;) {
        uint32_t g = w[i++];
        for (int k = 0; k < 4; k++, g >>= 8) {
            const uint32_t c = g & 255;
            if (!c) continue;
            if (c == 0x15) { if (slot == 3) { PUT(0x20); tmp[o++] = 0x7FFF; } PUT(c); continue; }      // 값이 없는 명령이 묶음 끝에 오지 않게
            const uint32_t a = w[i++];
            if (c == 0x22) { if (had_tex && a == tex) continue; tex = a; had_tex = true; }
            if (c == 0x14) *bones |= 1u << (a & 31);
            if (c != 0x23) { PUT(c); tmp[o++] = a; continue; }
            const uint32_t b = w[i++]; const int p[3] = {(int16_t)a, (int16_t)(a >> 16), (int16_t)b}; bool near_ = !first;
            for (int j = 0; j < 3; j++) near_ = near_ && p[j] - last[j] >= -512 && p[j] - last[j] < 512;
            if (near_) { PUT(0x28); tmp[o++] = ((uint32_t)(p[0] - last[0]) & 1023) | ((uint32_t)(p[1] - last[1]) & 1023) << 10 | ((uint32_t)(p[2] - last[2]) & 1023) << 20; }
            else if (!first && p[2] == last[2]) { PUT(0x25); tmp[o++] = a; }
            else if (!first && p[1] == last[1]) { PUT(0x26); tmp[o++] = (uint16_t)p[0] | (uint32_t)(uint16_t)p[2] << 16; }
            else if (!first && p[0] == last[0]) { PUT(0x27); tmp[o++] = (uint16_t)p[1] | (uint32_t)(uint16_t)p[2] << 16; }
            else { PUT(0x23); tmp[o++] = a; tmp[o++] = b; }
            for (int j = 0; j < 3; j++) last[j] = p[j];
            first = false;
        }
    }
    #undef PUT
    if (o <= n) { l[0] = o; memcpy(l + 1, tmp, o * 4); }
}
// 정수 16비트끼리의 곱 (ARM9 는 한 박자): a·b 의 아래(B)·위(T) 반쪽
#define MUL16(op, a, b) ({ int r_; __asm__("smul" op " %0, %1, %2" : "=r"(r_) : "r"(a), "r"(b)); r_; })
#define MLA16(op, a, b, c) ({ int r_; __asm__("smla" op " %0, %1, %2, %3" : "=r"(r_) : "r"(a), "r"(b), "r"(c)); r_; })
#define PK16(lo, hi) (((uint32_t)(lo) & 0xFFFF) | (uint32_t)(hi) << 16)
static uint32_t bone_w[L3_BONES][4];      // 뼈 자리를 낱말로 묶어 둔 것: boff (x|y, z), brest (x|y, z)
static uint32_t bones_used = 0xFFFFFFFFu;      // 보통 모델의 묶음이 쓰는 뼈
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
        if (ok) {
            uint32_t most = 0;
            for (int i = L3_SEC_BODY; i < L3_SEC_HEAD + L3_STYLES; i++) { const uint32_t n = *(const uint32_t *)S(i); if (n > most) most = n; }
            uint32_t *tmp = malloc((most + 16) * 4);
            if (tmp) { bones_used = 0; for (int i = L3_SEC_BODY; i < L3_SEC_HEAD + L3_STYLES; i++) repack((uint32_t *)S(i), tmp, &bones_used); free(tmp); }
            DC_FlushRange(mem, end - mem0);
        }
    }
    fclose(f);
    if (!ok) { free(mem); free(bodies); free(from); mem = NULL; return false; }
    clips = S(0); keys = S(1); boff = S(2); brest = boff + L3_BONES;
    for (int i = 0; i < NIDS; i++) bodies[i].clip = -1;
    for (int j = 0; j < L3_BONES; j++) { bone_w[j][0] = PK16(boff[j][0], boff[j][1]); bone_w[j][1] = (uint32_t)(int)boff[j][2]; bone_w[j][2] = PK16(brest[j][0], brest[j][1]); bone_w[j][3] = (uint32_t)(int)brest[j][2]; }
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
    r3_live_wait();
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
        for (uint32_t o = 0; o < size; o += 8192) { uint32_t k = size - o < 8192 ? size - o : 8192; fread(tmp, 1, k, f); DC_FlushRange(tmp, k); dmaCopyWords(3, tmp, dst + o, k); task_breath(); }
        at += size;
    }
    vramSetBankB(VRAM_B_TEXTURE_SLOT0); vramSetBankD(VRAM_D_TEXTURE_SLOT1);
    free(tmp); fclose(f); tex_in = true;
}
// 하이라이트 주인공 (tools/mkhero.py): 장면이 시작될 때 한 사람만 좋은 모델로 올린다. 몸·손 그림은 뱅크 D, 얼굴 그림과 색표는 경기용 것을 그대로 쓴다
static int hero_key = -1; static uint8_t *hero_tmp; static volatile int hero_at = -1;      // 지금 올린 주인공(같은 사람이면 다시 읽지 않는다), 화면이 비는 틈에 올릴 조각과 그 자리
static uint8_t *hero_buf; static uint32_t hero_l[4];      // 명령 묶음: 머리, 몸, 손, 목·귀 피부
// 34ms 가 걸린다: 득점 장면이 도는 동안 남는 시간에 조각조각 읽어 두고(task.h), 그림은 화면이 비는 틈에 한 조각(8KB)씩 올린다
void r3_live_vblank(void) {      // 수직 귀선 인터럽트에서도 부른다: 줄은 DMA 인터럽트가 이어야 줄어드니 여기서 r3_live_wait() 로 기다리면 멈춘다
    if (hero_at < 0) return;
    if (tex_in) { while (DMA_CR(0) & DMA_BUSY) ; vramSetBankD(VRAM_D_LCD); dmaCopyWords(1, hero_tmp, (uint8_t *)VRAM_D + hero_at, 8192); vramSetBankD(VRAM_D_TEXTURE_SLOT1); }
    hero_at = -1;
}
void r3_hero_load(int id, int style, int kit) {
    const int key = id | style << 8 | kit << 16;
    if (!tex_in) { hero_id = -1; return; }
    if (hero_id >= 0 && hero_key == key) return;
    hero_id = -1;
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
    for (int i = 0; ok && i < 4; i++) {
        fseek(f, (long)L[i], SEEK_SET);
        for (uint32_t o = 0, n = (len[i] + 1) * 4; o < n && ok; o += 4096) { const uint32_t k = n - o < 4096 ? n - o : 4096; ok = fread(hero_buf + hero_l[i] + o, 1, k, f) == k; task_breath(); }
    }
    DC_FlushRange(hero_buf, sum);
    const uint32_t src[2] = {t[HERO_KIT] + (uint32_t)(kit & 7) * HERO_KIT_BYTES, t[HERO_HTEX]}, n[2] = {HERO_KIT_BYTES, HERO_HTEX_BYTES};
    hero_tmp = tmp;
    for (int i = 0; ok && i < 2; i++) {
        fseek(f, (long)src[i], SEEK_SET);
        for (uint32_t o = 0; o < n[i] && ok; o += 8192) {
            ok = fread(tmp, 1, 8192, f) == 8192 && tex_in; DC_FlushRange(tmp, 8192);
            hero_at = i * 0x10000 + (int)o;
            task_pause();      // 나눠 하는 중이면 다음 수직 귀선에 본체가 올린다. 아니면 지금 올린다 (선발의 그림은 뱅크 B 에 있어 화면은 깨지지 않는다)
            if (hero_at >= 0) r3_live_vblank();
        }
    }
    free(tmp); fclose(f);
    if (ok && tex_in) { hero_id = id; hero_key = key; }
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
        for (int i = L3_BANGS; i < L3_HEAD_COLS; i++) h[i] = h[i < L3_BANGS + 8 ? 3 : 1];      // 앞머리는 밴드 안으로 넣어 이마가 드러난다: 남겨 두면 작은 화면에서 눈과 붙어 검은 띠로 보인다. 밴드 바로 밑 한 줄은 그림자
        for (int i = 0; i < (lk->band == BAND_TOWEL ? 7 : 4); i++) h[25 + i] = c5(c[0] * K[i] >> 7, c[1] * K[i] >> 7, c[2] * K[i] >> 7);
    }
}
void r3_live_pal(void) {
    r3_live_wait();
    DC_FlushRange(pal, sizeof(pal)); vramSetBankE(VRAM_E_LCD); dmaCopy(pal, (uint8_t *)VRAM_E + PAL0, sizeof(pal)); vramSetBankE(VRAM_E_TEX_PALETTE);
}
void r3_live_expr(int id, int e) { if (id < NIDS && bodies) bodies[id].expr = (uint8_t)e; }
// 화면마다 한 번: 빛과 만화풍 명암표. 그늘은 세 단으로 풀린다 (두 단은 경계가 딱 끊겨 관절 둘레가 거칠었다)
void r3_live_begin(void) {
    if (!tex_in) return;
    frame_no++;
    vb_last = vb_now; vb_now = vblanks;
    scene_last = r3_scene_vtx > 900 ? r3_scene_vtx : 900;      // 컷신에서 돌아온 첫 화면은 지난 값이 0 이다: 코트·네트 몫을 늘 남겨 둔다
    on_last = on_now;
    on_now = hero_now = r3_scene_vtx = 0;
    static const int T[4] = {RGB15(26, 24, 25), RGB15(28, 26, 27), RGB15(30, 29, 29), RGB15(31, 31, 31)};
    for (int i = 0; i < 32; i++) GFX_TOON_TABLE[i] = (uint16_t)T[i < 2 ? 0 : i < 5 ? 1 : i < 8 ? 2 : 3];
    glLight(0, RGB15(31, 31, 31), floattov10(L3_LX), floattov10(L3_LY), floattov10(L3_LZ));
    GFX_DIFFUSE_AMBIENT = 0x7FFF; GFX_SPECULAR_EMISSION = 0;
}
HOT __attribute__((noinline)) static void pose(L3Body *b, L3Body *old, int c, float t) {
    const L3Clip *cl = &clips[c]; const L3Key *k = keys + cl->first;
    int tt = f2q(t, cl->loop ? 14 : 12), lo = 0, hi = cl->n - 1;
    while (hi - lo > 1) { int m = (lo + hi) >> 1; if (k[m].t <= tt) lo = m; else hi = m; }
    const L3Key *a = k + lo, *z = k + hi;
    int d = z->t - a->t, u = d > 0 ? ((tt - a->t) << 12) / d : 0;
    u = u < 0 ? 0 : u > 4096 ? 4096 : u;
    if (b->clip != c) {      // 동작이 바뀌면 앞 자세에서 이어진다: 0.1초, 낮은 자세에서 일어설 때는 솟는 높이만큼 더 길게 (r3d.h 의 r3_blend_len, 규격 N9)
        b->len = 0;
        if (b->clip >= 0 && b->seen + 3 >= frame_no) {
            memcpy(old->q, b->q, sizeof(b->q)); memcpy(old->p, b->p, sizeof(b->p));
            b->len = (uint8_t)r3_blend_len(a->p[1] + (((z->p[1] - a->p[1]) * u) >> 12) - old->p[1]);
            b->t0 = vb_last;      // 지난 화면이 앞 자세였다
        }
        b->clip = (int16_t)c;
    }
    b->seen = frame_no;
    int mix = b->len ? r3_blend_mix((int)(vb_now - b->t0), b->len) : 0;      // 앞 자세가 남은 비율 (0~4096)
    if (!mix) b->len = 0;
    for (int i = 0; i < 3; i++) { int v = a->p[i] + (((z->p[i] - a->p[i]) * u) >> 12); b->p[i] = (int16_t)(v + (((old->p[i] - v) * mix) >> 12)); }
    if (!mix) {      // 거의 모든 장: 두 장면 사이를 잇기만 한다. 셋씩 넷을 16비트 곱으로 견주고 낱말 둘로 적는다 (아래와 같은 값)
        const uint32_t *A = (const uint32_t *)(const void *)a->q, *Z = (const uint32_t *)(const void *)z->q; uint32_t *o = (uint32_t *)(void *)b->q;
        if (!u) { memcpy(o, A, sizeof(b->q)); return; }
        for (int j = L3_BONES; j--;) {
            const uint32_t a0 = *A++, a1 = *A++, z0 = *Z++, z1 = *Z++;
            const int s = MLA16("bb", a0, z0, MLA16("tt", a0, z0, MLA16("bb", a1, z1, MUL16("tt", a1, z1)))) >> 31;      // 0 또는 -1 (부호 뒤집기)
            const int p0 = (int16_t)a0, p1 = (int32_t)a0 >> 16, p2 = (int16_t)a1, p3 = (int32_t)a1 >> 16;
            const int v0 = p0 + (((((int16_t)z0 ^ s) - s - p0) * u) >> 12), v1 = p1 + (((((int32_t)z0 >> 16 ^ s) - s - p1) * u) >> 12);
            const int v2 = p2 + (((((int16_t)z1 ^ s) - s - p2) * u) >> 12), v3 = p3 + (((((int32_t)z1 >> 16 ^ s) - s - p3) * u) >> 12);
            *o++ = PK16(v0, v1); *o++ = PK16(v2, v3);
        }
        return;
    }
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
static int zslot; void r3_live_depth(int *zi) { zslot = *zi; *zi += 1100; }
uint32_t r3_live_us[2];
static int expect = 12;
void r3_live_expect(int n) { expect = n; }
int r3_live_polys(void) { return hero_now * (HERO_FRONT - L3_FRONT) + on_now * L3_FRONT + r3_scene_vtx / 4; }
int r3_live_verts(void) { return hero_now * (HERO_VERT - L3_VERT) + on_now * L3_VERT + r3_scene_vtx; }
// 뼈 자세 → 위치 행렬 (행 벡터 순서 4x3). 앞 선수의 묶음이 3D 칩에서 그려지는 동안 CPU 는 여기까지 미리 계산한다
HOT __attribute__((noinline)) static void skeleton(const L3Body *b, int32_t T[L3_BONES][12]) {
    uint32_t B[L3_BONES][9], *m = B[0];      // 뼈마다 돌림 행렬의 세 줄 (x|y, z) 과 그 줄의 뼈 자리
    const uint32_t *q = (const uint32_t *)(const void *)b->q, *w = &bone_w[0][0]; int32_t *t = T[0];
    for (int j = 0; j < L3_BONES; j++, w += 4, t += 9) {
        const uint32_t xy_ = *q++, zw = *q++;
        const int xx = MUL16("bb", xy_, xy_) >> 15, yy = MUL16("tt", xy_, xy_) >> 15, zz = MUL16("bb", zw, zw) >> 15, xy = MUL16("bt", xy_, xy_) >> 15, xz = MUL16("bb", xy_, zw) >> 15, yz = MUL16("tb", xy_, zw) >> 15,
                  wx = MUL16("bt", xy_, zw) >> 15, wy = MUL16("tt", xy_, zw) >> 15, wz = MUL16("bt", zw, zw) >> 15;      // 두 배 값이 1/4096 단위
        const int par = L3_PAR[j]; const uint32_t *g = par < 0 ? NULL : B[par];
        // 한 줄씩: 부모 뼈의 줄로 이 뼈의 자리를 구하고, 이 뼈의 줄을 적는다
        #define ROW(i, a, b_, c) do { int p; \
            if (g) { const uint32_t g0 = *g++, g1 = *g++; const int e = (int)*g++; p = e + (MLA16("bb", g0, w[0], MLA16("tt", g0, w[0], MUL16("bb", g1, w[1]))) >> 12); } else p = b->p[i]; \
            const int a1 = a, b1 = b_, c1 = c; const uint32_t ab = PK16(a1, b1); t[3] = b1; t[6] = c1; *t++ = a1; *m++ = ab; *m++ = (uint32_t)c1; *m++ = (uint32_t)p; \
            t[8] = p - (MLA16("bb", ab, w[2], MLA16("tt", ab, w[2], MUL16("bb", c1, w[3]))) >> 12); } while (0)
        ROW(0, 4096 - yy - zz, xy - wz, xz + wy);
        ROW(1, xy + wz, 4096 - xx - zz, yz - wx);
        ROW(2, xz - wy, yz + wx, 4096 - xx - yy);
        #undef ROW
    }
}
// 이웃한 두 뼈를 반씩 섞는다: out = (a + b) >> 1, 열두 수
HOT __attribute__((noinline)) static void mix_pairs(int32_t T[][12], const uint8_t (*pr)[2], int n) {
    int32_t *o = T[L3_BONES];
    for (; n--; pr++) {
        const int32_t *a = T[(*pr)[0]], *b = T[(*pr)[1]];
        #define MIX4 "ldmia %[a]!, {r4-r7}\n\tldmia %[b]!, {r8-r10, r12}\n\tadd r4, r4, r8\n\tadd r5, r5, r9\n\tadd r6, r6, r10\n\tadd r7, r7, r12\n\tmov r4, r4, asr #1\n\tmov r5, r5, asr #1\n\tmov r6, r6, asr #1\n\tmov r7, r7, asr #1\n\tstmia %[o]!, {r4-r7}\n\t"
        __asm__ volatile(MIX4 MIX4 MIX4 : [o] "+r"(o), [a] "+r"(a), [b] "+r"(b) : : "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r12", "memory");
        #undef MIX4
    }
}
// 선수 한 명의 행렬·상태 명령을 적어 두는 자리. 다 쓰면 가장 오래된 묶음이 나가기를 기다려 다시 쓴다
#define GXM 12
static uint32_t gxm[GXM][1 + 34 + (L3_BONES + (HERO_PAIRS > L3_PAIRS ? HERO_PAIRS : L3_PAIRS)) * 15 + 4] __attribute__((aligned(32)));
static uint32_t gxm_end[GXM]; static int gxm_i;      // 그 자리의 묶음이 나갔다고 볼 수 있는 gx_out
// 뼈마다 [되살리기 30번, 4x3 곱하기, 저장] 을 묶음 명령으로 적는다. 묶음이 쓰지 않는 뼈는 건너뛴다
HOT __attribute__((noinline)) static uint32_t *load_bones(uint32_t *to_, const int32_t T[][12], int n, uint32_t used) {
    register uint32_t *to __asm__("r1") = to_;
    for (int j = 0; j < n; j++) {
        if (!(used >> j & 1)) continue;
        register uint32_t cmd __asm__("r2") = 0x131914, top __asm__("r3") = 30;
        register const int32_t *t __asm__("r0") = T[j];
        __asm__ volatile("stmia %[to]!, {r2, r3}\n\tldmia %[t]!, {r2-r7}\n\tstmia %[to]!, {r2-r7}\n\tldmia %[t]!, {r2-r7}\n\tstmia %[to]!, {r2-r7}\n\tstr %[j], [%[to]], #4"
            : [to] "+r"(to), [t] "+r"(t), "+r"(cmd), "+r"(top) : [j] "r"(j) : "r4", "r5", "r6", "r7", "memory");
    }
    return to;
}
HOTRAM void r3_live_draw(const V2 q[4], bool flip, const R3Actor *a) {
    uint32_t t0 = cpuGetTiming();
    int id = (int)a->id, c = (int)a->clip, st = (int)a->style % L3_STYLES;
    L3Body *b = &bodies[id];
    // 화면 밖이면 그리지 않는다 (칸은 4m 폭이라 몸이 닿을 수 있는 가운데만 본다)
    int qx[4], qy[4]; for (int i = 0; i < 4; i++) { qx[i] = f2q(q[i].x, 12); qy[i] = f2q(q[i].y, 12); }      // 1/4096 픽셀
    const int mx = (qx[0] + qx[1] + qx[2] + qx[3]) >> 2, hw = mulsh(qx[1] - qx[0], 23593, 16);
    if (mx + hw < 0 || mx - hw > 256 << 12 || qy[3] < 0 || qy[0] > 192 << 12) return;
    on_now++;
    int32_t T[L3_BONES + (HERO_PAIRS > L3_PAIRS ? HERO_PAIRS : L3_PAIRS)][12];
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
    // 관절 고리는 이웃한 두 뼈를 반씩 섞은 자리에 묶여 있다: 무릎·팔꿈치·엉덩이·어깨가 꺾이지 않고 휜다 (보통 모델도, 2026-12-31)
    mix_pairs(T, hero ? HERO_PAIR : L3_PAIR, hero ? HERO_PAIRS : L3_PAIRS);
    hero_now += hero;
    // 투영: 선수 칸 네 모서리(기울임·눌림 포함) 그대로의 아핀 변환. 깊이는 이 선수 몫의 얇은 층 안에서만 쓴다
    //   ex = (q1 - q0) / R3_CELL_W, gx = (q0 - q3) / R3_CELL_H, o = (q2 + q3) / 2 + g × R3_CELL_UNDER. 칩 값은 가로 ×4096/128, 세로 ×-4096/96
    _Static_assert(R3_CELL_W == 4.0f && R3_CELL_H == 3.0f && R3_CELL_UNDER == 0.5f, "아래 정수 셈의 곱수를 함께 고친다");
    int ex = qx[1] - qx[0], ey = qy[1] - qy[0]; const int gx = qx[0] - qx[3], gy = qy[0] - qy[3];
    const int ox = ((qx[2] + qx[3]) >> 1) + mulsh(gx, 10923, 16), oy = ((qy[2] + qy[3]) >> 1) + mulsh(gy, 10923, 16);
    if (flip) { ex = -ex; ey = -ey; }
    int pr[6] = {ex >> 9, mulsh(ey, -43691, 24), mulsh(gx, 43691, 24), mulsh(gy, -58254, 24), (ox >> 7) - 4096, mulsh(oy, -174763, 24) + 4096};
    // 바탕: 카메라 × 돌아선 각도
    static int CAM[3][3] = L3_CAMI; static float cam_p;      // 하이라이트 카메라가 높거나 낮으면 내려다보는 각도를 바꾼다
    if (cam_p != a->pitch) {
        static const int BASE[3][3] = L3_CAMI;
        cam_p = a->pitch;
        float p = 0.13963f + cam_p, sp = sinf(p) * 4096, cp = cosf(p) * 4096; const float cy = 0.96593f, sy = 0.25882f;
        const float M[3][3] = {{sy * 4096, 0, cy * 4096}, {cy * sp, cp, -sy * sp}, {-cy * cp, sp, sy * cp}};
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) CAM[i][j] = cam_p == 0 ? BASE[i][j] : (int)M[i][j];
    }
    int ang = mulsh(f2q(a->turn, 16), 341782638, 32), cs = cosLerp((int16_t)ang), sn = sinLerp((int16_t)ang), R[3][3];
    for (int i = 0; i < 3; i++) { R[0][i] = (CAM[i][0] * cs - CAM[i][2] * sn) >> 12; R[1][i] = CAM[i][1]; R[2][i] = (CAM[i][0] * sn + CAM[i][2] * cs) >> 12; }
    uint32_t t1 = cpuGetTiming(); r3_live_us[0] += t1 - t0;
    // 여기부터 3D 명령: 바로 쓰지 않고 묶음으로 적어 줄 세운다 (행렬·상태 → 머리 → 몸)
    const int mi_ = gxm_i; gxm_i = (gxm_i + 1) % GXM;
    while ((int32_t)(gx_out - gxm_end[mi_]) < 0) ;
    uint32_t *const m = gxm[mi_], *w = m + 1;
    *w++ = 0x10161110;      // 투영 행렬 고르기, 넣어 두기, 4x4 읽기, 자리 행렬 고르기
    *w++ = GL_PROJECTION;
    *w++ = (uint32_t)pr[0]; *w++ = (uint32_t)pr[1]; *w++ = 0; *w++ = 0;
    *w++ = (uint32_t)pr[2]; *w++ = (uint32_t)pr[3]; *w++ = 0; *w++ = 0;
    *w++ = 0; *w++ = 0; *w++ = (uint32_t)(-(1100 * 1037 >> 12) * 10 / 26); *w++ = 0;
    *w++ = (uint32_t)pr[4]; *w++ = (uint32_t)pr[5]; *w++ = (uint32_t)(-4200 - (((zslot + 550) * 1037) >> 12)); *w++ = 4096;
    *w++ = GL_MODELVIEW;
    *w++ = 0x291317;        // 4x3 읽기, 30번에 저장, 면 성질
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) *w++ = (uint32_t)R[i][j];
    *w++ = 0; *w++ = 0; *w++ = 0;
    *w++ = 30;
    *w++ = POLY_ALPHA(31) | (flip ? POLY_CULL_FRONT : POLY_CULL_BACK) | POLY_ID(8 + id % 32) | POLY_TOON_HIGHLIGHT | POLY_FORMAT_LIGHT0;
    w = load_bones(w, T, L3_BONES + (hero ? HERO_PAIRS : L3_PAIRS), hero ? 0xFFFFFFFFu : bones_used);
    m[0] = (uint32_t)(w - m - 1);
    DC_FlushRange(m, (uint32_t)(w - m) * 4);
    r3_live_list(m, 0, 0);
    gxm_end[mi_] = gx_in;
    const uint32_t ht = L3_HEAD_FMT | (texhead[L3_HEAD_OF[st]][b->expr] >> 3), hp = (PAL0 + (uint32_t)(id * PALN + BPAL) * 2) >> 4, bp = (PAL0 + (uint32_t)id * PALN * 2) >> 4;
    if (hero) {
        r3_live_list((const uint32_t *)(hero_buf + hero_l[0]), ht, hp); r3_live_list((const uint32_t *)(hero_buf + hero_l[3]), 0, 0);      // 피부는 머리 색표를 함께 쓴다
        r3_live_list((const uint32_t *)(hero_buf + hero_l[1]), ht, bp); r3_live_list((const uint32_t *)(hero_buf + hero_l[2]), 0, 0);      // 몸·손의 그림 자리는 묶음 안에 들어 있다
        r3_live_us[1] += cpuGetTiming() - t1;
        return;
    }
    // 몸 묶음 끝에 행렬을 되돌리는 명령까지 들어 있다
    r3_live_list(S(L3_SEC_HEAD + st), ht, hp);
    r3_live_list(S(L3_SEC_BODY), L3_BODY_FMT | (texbody[id >= 12] >> 3), bp);
    r3_live_us[1] += cpuGetTiming() - t1;
}
#endif
