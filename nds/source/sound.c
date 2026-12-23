// 효과음 예약과 NDS 재생 (소리는 tools/mksound.py 가 식으로 만든다)
#include "sound.h"
#include "common.h"

static struct { int8_t id; float vol, pan, t; } wait_[12];
void snd(int id, float vol, float pan) { if (id >= 0 && id < SND_COUNT && vol > 0.01f) plat_snd(id, clampf(vol, 0, 1), clampf(pan, -1, 1)); }
void snd_after(int id, float vol, float pan, float sec) {
    for (int i = 0; i < 12; i++) if (wait_[i].t <= 0) { wait_[i].id = (int8_t)id; wait_[i].vol = vol; wait_[i].pan = pan; wait_[i].t = maxf(sec, 0.001f); return; }
}
void snd_tick(float dt) { for (int i = 0; i < 12; i++) if (wait_[i].t > 0 && (wait_[i].t -= dt) <= 0) snd(wait_[i].id, wait_[i].vol, wait_[i].pan); }
static float crowd_now;
void snd_crowd(float level) {      // 갑자기 끊기지 않게 천천히 따라간다
    float d = clampf(level - crowd_now, -0.03f, 0.06f);
    if (d > -0.002f && d < 0.002f) return;
    crowd_now += d; plat_snd_crowd(crowd_now);
}

#ifndef SPIKE_HOST
#include <nds.h>
#include <stdio.h>
#include <stdlib.h>
static uint8_t *bank_;
static uint32_t rate;
static int crowd_id = -1;
typedef struct { uint32_t off, len, loop; } SndEnt;
int plat_snd_state(void) { return bank_ != NULL; }      // L 표시용
void plat_snd_init(void) {         // 한 번에 메모리로 (227KB). 파일이 없으면 효과음 없이 돌아간다
    soundEnable();                 // 효과음을 못 읽어도 음악과 중계는 나오게 먼저 켠다
    FILE *f = fopen("nitro:/snd/snd.bin", "rb");
    if (!f) return;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    bank_ = malloc((size_t)n);
    if (bank_ && fread(bank_, 1, (size_t)n, f) != (size_t)n) { free(bank_); bank_ = NULL; }
    fclose(f);
    if (!bank_) return;
    rate = ((uint32_t *)bank_)[1];
    DC_FlushRange(bank_, (uint32_t)n);
}
static const SndEnt *ent(int id) { return (const SndEnt *)(bank_ + 8) + id; }
void plat_snd(int id, float vol, float pan) {
    if (!bank_) return;
    const SndEnt *e = ent(id);
    soundPlaySample(bank_ + e->off, SoundFormat_ADPCM, e->len, (u16)rate, (u8)(vol * 127), (u8)(64 + pan * 50), false, 0);
}
void plat_snd_crowd(float level) {
    if (!bank_) return;
    const SndEnt *e = ent(SND_CROWD);
    if (crowd_id < 0) crowd_id = soundPlaySample(bank_ + e->off, SoundFormat_ADPCM, e->len, (u16)rate, 0, 64, true, 1);   // 첫 4바이트(머리)는 건너뛰고 되풀이
    if (crowd_id >= 0) soundSetVolume(crowd_id, (u8)(clampf(level, 0, 1) * 110));
}
#endif
