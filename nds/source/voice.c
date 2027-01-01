// 해설 중계: 엔진이 정한 비트와 속고 속인 결과(DUEL_*)를 말로 옮긴다
#define VOICE_IMPL
#include "voice.h"
#include "common.h"
#include "sound.h"
#include <string.h>
#ifdef SPIKE_HOST
#include <stdio.h>
#include <stdlib.h>
#endif

bool vo_on = true;
static struct { uint16_t clip; float gap; } q[8];   // gap: 앞마디가 끝난 뒤 쉬는 시간
static int qn;
static float heat;                                 // 랠리가 이어질수록 목소리가 계단처럼 올라간다 (실제 중계: 250 → 345Hz)
static float vo_clock;                             // 경기 화면이 흐른 시간 (검사용)
static float left;                                 // 지금 마디가 끝날 때까지 (음수: 끝난 지)
static uint8_t last_pick[VO_GROUPS];
static float rnd(void) { static uint32_t s = 77; s = s * 1664525u + 1013904223u; return (float)(s >> 8 & 0xFFFF) / 65536.0f; }   // 경기 계산의 난수를 건드리지 않는다

bool vo_talking(void) { return qn > 0 || left > 0; }
void vo_reset(void) { heat = 0; qn = 0; left = 0;}
static void push(int clip, float gap) { if (vo_on && qn < 8) { q[qn].clip = (uint16_t)clip; q[qn].gap = gap; qn++; } }
static int pick(int g) {      // 같은 말을 연달아 하지 않는다
    int n = VO_GROUP[g].n, k = (int)(rnd() * n);
    if (n > 1 && k + 1 == last_pick[g]) k = (k + 1) % n;
    last_pick[g] = (uint8_t)(k + 1);
    return VO_GROUP[g].first + k;
}
static void say(int g, float gap) { push(pick(g), gap); }
void vo_say(int g) { say(g, 0.05f); }
static int name_of(const char *s) { if (!s) return -1; for (int i = 0; i < VO_NAMES; i++) if (strcmp(VO_NAME[i], s) == 0) return i; return -1; }
enum { N_CALM, N_POINT };                          // 이름은 두 가지: 평범한 호명 / 환호하는 호명 (득점 순간)
static void name(const char *s, int how, float gap) { int k = name_of(s); if (k >= 0) push(VO_NAMES * how + k, gap); }
static bool late(float tol) { return qn > 0 || left > tol; }      // 앞말이 이만큼 넘게 남았으면 이번 말은 건너뛴다

void vo_tick(float dt) {
    vo_clock += dt;
    if (left > -9) left -= dt;
    if (!qn) return;
    bool ready = plat_voice_ready(q[0].clip);
    if (left > -q[0].gap || !ready) return;
    float rate = 1 + heat;
    plat_voice(q[0].clip, rate);
    left = VO_MS[q[0].clip] * 0.001f / rate;
    memmove(q, q + 1, sizeof(q[0]) * 7); qn--;
}

void vo_begin(const Match *m) {
    vo_reset();
    name(m->teams[0].name, N_CALM, 0.6f); say(VO_C_VS, 0.0f); name(m->teams[1].name, N_CALM, 0.0f); say(VO_C_START, 0.1f);
}
void vo_serve(const Match *m, const Rally *r) {
    if (vo_talking()) return;
    int s = m->serving, o = m->score[1 - s], a = m->score[s], goal = m->set_no >= 5 ? 15 : 25, hi = a > o ? a : o, lo = a > o ? o : a;
    if (hi >= goal - 1 && hi > lo) {
        int t = a > o ? s : 1 - s;
        say(m->sets[t] == 2 ? VO_C_MATCHPT : VO_C_SETPT, 0);
        if (hi - lo == 1 && rnd() < 0.6f) say(VO_A_CLOSE, 0.15f);
        return;
    }
    if (rnd() < 0.85f) { name(m->teams[s].roster[r->server].name, N_CALM, 0); say(r->serve_style == SV_SPIKE ? VO_C_SERVE_HARD : VO_C_SERVE, 0); }
}
void vo_beat(const Match *m, const Rally *r, int i, float speed) {
    const Beat *b = &r->beats[i];
#ifdef SPIKE_HOST
    if (getenv("SPIKE_VOLOG")) fprintf(stderr, "BEAT %.2f %d %d %s | %s | duel %d dur %.2f\n", vo_clock, i, b->kind, b->pi >= 0 && b->team >= 0 ? m->teams[b->team].roster[b->pi].name : "-", b->txt, b->duel, b->dur);
#endif
    if (speed > 1) return;
    int digs = 0;
    for (int k = 0; k <= i; k++) digs += r->beats[k].kind == BK_DIG;
    const Beat *nb = i + 1 < r->nbeats ? b + 1 : NULL;
    heat = clampf(digs * 0.03f, 0, 0.13f);
    switch (b->kind) {      // 공이 닿을 때마다 따라붙는다: 받고 → 이름 → 때리고 → 살리고
    case BK_PASS: if (!late(0.35f)) say(strstr(b->txt, "흔들") ? VO_C_SHAKE : VO_C_RECV, 0); break;
    case BK_DIG:
        if (late(0.45f)) break;
        say(digs >= 4 && digs % 3 == 1 ? VO_C_RALLY : digs >= 2 ? VO_C_DIG2 : VO_C_DIG, 0);
        break;
    case BK_FREE: if (!late(0.4f)) say(VO_C_CHANCE, 0); break;
    case BK_SET: if (nb && nb->kind == BK_ATTACK && nb->pi >= 0 && nb->akind != AK_DUMP && !late(0.45f)) name(m->teams[nb->team].roster[nb->pi].name, N_CALM, 0); break;
    case BK_ATTACK:
        if (!nb || nb->kind == BK_BLOCK || late(0.25f)) break;       // 끝나는 공은 결과를 바로 외친다
        say(b->shot != SH_POWER ? VO_C_TIP : digs >= 2 ? VO_C_HIT2 : VO_C_HIT, 0);
        break;
    case BK_TOUCH: if (!late(0.2f)) say(VO_C_TOUCH, 0); break;
    case BK_BLOCK: if (nb && !late(0.4f)) say(VO_C_COVER, 0); break;
    }
}
// 점수가 난 순간: 캐스터가 이름과 결과를, 해설위원이 왜 그렇게 됐는지를 말한다
void vo_point(const Match *m, const Rally *r, PointInfo info) {
    const Beat *at = NULL, *bl = NULL;
    int digs = 0; bool shook = false;
    for (int i = 0; i < r->nbeats; i++) {
        const Beat *b = &r->beats[i];
        if (b->kind == BK_ATTACK) { at = b; bl = NULL; }
        if (b->kind == BK_BLOCK) bl = b;
        digs += b->kind == BK_DIG;
        if (b->kind == BK_PASS) shook = strstr(b->txt, "흔들") != NULL;
    }
    const char *s = r->summary;
#ifdef SPIKE_HOST
    if (getenv("SPIKE_VOLOG")) fprintf(stderr, "POINT %.2f %s\n", vo_clock, s);
#endif
    heat = 0;
    qn = 0;                                        // 못다 한 말은 버리고 결과부터
    float g = 0;
    if (left > 0.5f) left = 0.5f;                  // 길게 남은 말은 밀어내고 터뜨린다
    int why = -1;
    bool srv_err = strstr(s, "서브 범실") != NULL, ace = strstr(s, "서브 에이스") != NULL;
    if (srv_err) { say(VO_C_SRV_ERR, g); why = VO_A_SRV_ERR; }
    else if (ace || !at) { say(VO_C_ACE, g); name(m->teams[r->serving].roster[r->server].name, N_POINT, 0); why = VO_A_ACE; }
    else if (r->winner != at->team && bl && bl->pi >= 0) {
        say(VO_C_BLOCK, g); name(m->teams[bl->team].roster[bl->pi].name, N_POINT, 0);
        why = at->duel & DUEL_BLK_READ ? VO_A_BLK_READ : VO_A_BLOCK;
    } else if (r->winner != at->team) { say(VO_C_ATK_ERR, g); why = VO_A_ATK_ERR; }
    else {
        say(at->shot == SH_TOOL ? VO_C_KILL_TOOL : at->akind == AK_QUICK ? VO_C_KILL_QUICK : at->shot != SH_POWER ? VO_C_KILL_SOFT : at->duel & (DUEL_BLK_BEAT | DUEL_DEF_WRONG) && rnd() < 0.6f ? VO_C_KILL_BIG : VO_C_KILL, g);
        if (at->pi >= 0) name(m->teams[at->team].roster[at->pi].name, N_POINT, 0);
        if (digs >= 3) say(VO_C_KILL_LONG, 0.1f);
        const Beat *st = at > r->beats && at[-1].kind == BK_SET ? at - 1 : NULL;
        if (st && st->fool >= 0) why = VO_A_FOOL;
        else if (at->duel & DUEL_BLK_BEAT) why = VO_A_BEAT;
        else if (at->duel & DUEL_FEINT) why = VO_A_FEINT;
        else if (at->duel & DUEL_DEF_WRONG) why = VO_A_WRONG;
        else if (at->shot == SH_POWER) why = VO_A_KILL;
    }
    if (info.match_end) { say(VO_C_WIN, 0.5f); say(VO_A_WIN, 0.3f); return; }
    if (info.set_end) { say(VO_C_SET_END, 0.5f); return; }
    int lose = 1 - r->winner;
    if (m->run[r->winner] >= 4 && (m->run[r->winner] & 1) == 0) { say(VO_C_RUN, 0.15f); why = VO_A_RUN; }
    else if (digs >= 4) why = VO_A_LONG;
    else if (why < 0 && shook) why = VO_A_PASS;
    else if (why == VO_A_BLK_READ && (m->seen[lose][0] > 0.6f || m->seen[lose][2] > 0.6f)) why = VO_A_HABIT;
    // 득점을 외친 뒤에는 잠깐 함성만 들려주고, 해설위원이 까닭을 풀어 준다
    if (why < 0 && at && r->winner == at->team) why = VO_A_KILL;
    if (why >= 0) say(why, 0.8f);                  // 매 득점마다 말한다 (사용자 "여자목소리는 없노")
}

#ifndef SPIKE_HOST
#include <nds.h>
#include "r3d.h"
#include <stdio.h>
#include <stdlib.h>
#include <malloc.h>
// 롬에서 한 마디씩 읽는다: 칸 두 개를 번갈아 (하나가 나는 동안 다음 마디를 읽는다)
#define CHUNK 4096
static FILE *vf;
static uint32_t (*dir)[2], vrate;
static uint8_t *vbuf[2];
static int cur, held = -1;
static uint32_t got;
void plat_voice_init(void) {
    vf = fopen("nitro:/snd/voice.bin", "rb");
    if (!vf) return;
    uint32_t h[2];
    if (fread(h, 4, 2, vf) != 2 || h[0] != VO_CLIPS) { fclose(vf); vf = NULL; return; }
    vrate = h[1];
    dir = malloc(VO_CLIPS * 8);
    for (int i = 0; i < 2; i++) vbuf[i] = memalign(32, VO_MAX_BYTES + 32);
    if (!dir || !vbuf[0] || !vbuf[1] || fread(dir, 8, VO_CLIPS, vf) != VO_CLIPS) { fclose(vf); vf = NULL; }
}
int plat_voice_state(void) { return vf != NULL; }
bool plat_voice_ready(int clip) {
    if (!vf) return true;
    uint32_t n = dir[clip][1];
    if (held != clip) { held = clip; got = 0; fseek(vf, (long)dir[clip][0], SEEK_SET); }
    if (got < n) {
        uint32_t k = n - got < CHUNK ? n - got : CHUNK;
        r3_live_wait(); if (fread(vbuf[cur] + got, 1, k, vf) != k) { fclose(vf); vf = NULL; return true; }
        got += k;
        if (got >= n) DC_FlushRange(vbuf[cur], n);
    }
    return got >= n;
}
void plat_voice(int clip, float rate) {
    if (!vf) return;
    static int id = -1;
    if (id >= 0) soundKill(id);        // 밀려난 말은 끊는다 (칸을 다시 쓰기 전에)
    id = soundPlaySample(vbuf[cur], SoundFormat_ADPCM, dir[clip][1], (u16)(vrate * rate), 127, 64, false, 0);
    cur ^= 1; held = -1;
}
#endif
