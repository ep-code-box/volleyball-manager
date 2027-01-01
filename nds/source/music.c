#include "music.h"
#include "common.h"

static int now = -1, want = -1;
static float level, goal, sent = -1;
void mus_play(int slot, float vol) { want = slot; goal = vol; }
void mus_tick(float dt) {
    if (now != want) {      // 앞 곡을 0.5초쯤에 걸쳐 줄인 뒤 바꾼다
        level -= dt * 2.0f;
        if (now < 0 || level <= 0) { now = want; level = now >= 0 ? goal : 0; plat_music(now); sent = -1; }
    } else level += clampf(goal - level, -dt * 1.2f, dt * 0.8f);
    if (level < 0) level = 0;
    if (sent < 0 || level - sent > 0.01f || sent - level > 0.01f || (level == 0 && sent > 0)) { plat_music_vol(level); sent = level; }
    plat_music_tick();
}

#ifndef SPIKE_HOST
#include <nds.h>
#include "r3d.h"
#include <stdio.h>
#include <stdlib.h>
#include <malloc.h>
// 16kHz ADPCM 을 조금씩 읽어 풀고, 되풀이하는 소리 칸(둥근 버퍼)에 앞서 채워 넣는다.
// 소리 칸이 나아가는 자리는 화면 갱신 수로 센다: 둘 다 같은 시계(33.513982MHz)라 어긋나지 않는다
#define RATE_DIV 1047                    // 16756991 / 16000
#define RING 8192                        // 0.51초
#define AHEAD 5200                       // 이만큼 앞서 채운다
typedef struct { uint32_t off, len, total; int32_t loop; int16_t pred, step; uint32_t pad; } Ent;
static FILE *mf;
static Ent ent[MU_COUNT];
static int16_t *ring;
static uint8_t inbuf[1024];
static int ch = -1, cur = -1, in_n, in_i;
static uint32_t pos, wr;                 // pos: 곡에서 풀 차례인 표본, wr: 지금까지 써 넣은 표본
static uint32_t t0;
static int pred, step_i;
static bool over;
extern volatile uint32_t vblanks;
static const int16_t STEP[89] = {7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
void plat_music_init(void) {
    mf = fopen("nitro:/snd/music.bin", "rb");
    if (!mf) return;
    uint32_t h[2];
    ring = memalign(32, RING * 2);
    if (!ring || fread(h, 4, 2, mf) != 2 || h[0] != MU_COUNT || fread(ent, sizeof(Ent), MU_COUNT, mf) != MU_COUNT) { fclose(mf); mf = NULL; }
}
int plat_music_state(void) { return !mf ? 0 : ch < 0 ? 1 : 2; }      // 0 파일 못 읽음, 1 멈춤, 2 나오는 중
static void seek_to(uint32_t p) { fseek(mf, (long)(ent[cur].off + p / 2), SEEK_SET); in_n = in_i = 0; pos = p; }
// ADPCM n 바이트(표본 둘씩)를 푼다: 늘 도는 일이라 빠른 메모리(ITCM)에 둔다. 보통 메모리의 Thumb 코드로는 한 장에 1.3ms 였다
ITCM_CODE __attribute__((target("arm"), noinline)) static void decode(const uint8_t *s, int n) {
    int p = pred, i = step_i; uint32_t w = wr; int16_t *const r = ring;
    while (n--) {
        uint32_t b = *s++;
        for (int k = 2; k--; b >>= 4) {
            const int st = STEP[i]; int d = st >> 3;
            if (b & 4) d += st;
            if (b & 2) d += st >> 1;
            if (b & 1) d += st >> 2;
            p = b & 8 ? p - d : p + d;
            if (p > 32767) p = 32767; else if (p < -32767) p = -32767;
            i += b & 4 ? ((int)(b & 3) + 1) * 2 : -1;      // -1 -1 -1 -1 2 4 6 8
            if (i < 0) i = 0; else if (i > 88) i = 88;
            r[w++ & (RING - 1)] = (int16_t)p;
        }
    }
    pred = p; step_i = i; wr = w;
}
static void fill(int n) {
    const Ent *e = &ent[cur];
    while (n > 0) {
        if (over) { ring[wr++ & (RING - 1)] = 0; n--; continue; }
        if (pos >= e->total) {
            if (e->loop < 0) { over = true; continue; }
            seek_to((uint32_t)e->loop); pred = e->pred; step_i = e->step;
        }
        if (in_i >= in_n) { r3_live_wait(); in_n = (int)fread(inbuf, 1, sizeof(inbuf), mf); in_i = 0; if (in_n <= 0) { over = true; continue; } }
        int k = (n + 1) >> 1; const int left = (int)((e->total - pos + 1) >> 1);      // 바이트마다 표본 둘
        if (k > left) k = left;
        if (k > in_n - in_i) k = in_n - in_i;
        decode(inbuf + in_i, k); in_i += k;
        pos += 2u * (uint32_t)k; n -= 2 * k;
    }
}
void plat_music(int slot) {
    if (!mf) return;
    if (ch >= 0) { soundKill(ch); ch = -1; }
    cur = slot;
    if (slot < 0) return;
    pred = step_i = 0; over = false; wr = 0;
    seek_to(0); fill(AHEAD);
    DC_FlushRange(ring, RING * 2);
    ch = soundPlaySample(ring, SoundFormat_16Bit, RING * 2, 16756991 / RATE_DIV, 0, 64, true, 0);
    t0 = vblanks;
}
void plat_music_vol(float v) { if (ch >= 0) soundSetVolume(ch, (u8)(clampf(v, 0, 1) * 127)); }
void plat_music_tick(void) {
    if (ch < 0) return;
    uint32_t played = (uint32_t)((uint64_t)(vblanks - t0) * 560190u / (RATE_DIV * 2));
    int need = (int)(played + AHEAD - wr);
    if (need <= 0) return;
    if (need > RING) { wr = played + 512; need = AHEAD - 512; }      // 오래 멈췄다 돌아왔다 (컷신 읽기 따위): 지나간 자리는 건너뛴다
    if (need > 1200) need = 1200;        // 한 화면에 몰아서 풀지 않는다
    uint32_t a = wr & (RING - 1), w0 = wr;
    fill(need);
    uint32_t n = wr - w0;
    if (a + n <= RING) DC_FlushRange(ring + a, n * 2);
    else { DC_FlushRange(ring + a, (RING - a) * 2); DC_FlushRange(ring, (a + n - RING) * 2); }
}
#endif
