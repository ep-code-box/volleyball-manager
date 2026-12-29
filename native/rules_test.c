// 검사: docs/ENGINE_SPEC.md 의 랠리 규칙을 실제 경기에서 매 장 본다 (make -C native rules-check)
// 규칙을 일부러 바꿨으면 문서와 여기를 같이 고친다. 씨앗을 주면 그 경기만: spike_rules 17
#include <stdio.h>
#include <stdlib.h>
#include "host.h"
#include "../nds/source/view.c"
enum { R_DIVE, R_STAY, R_SIDE, R_SIX, R_APEX, R_SERVE, R_NETHAND, R_N };
static const char *NAME[R_N] = {"M1 가까운 공에 몸을 날림", "M2 받은 자세로 미끄러짐", "M3 상대 코트로 넘어감", "P1 코트 위가 여섯 명이 아님", "B2 공이 너무 높이 솟음", "P2 서버가 끝줄 안에서 침", "B3 네트 아래에서 넘어간 손으로 받음"};
static int n[R_N], seen[R_N];
static void rule(int r, bool ok, int f, int t, int i, float v) {
    seen[r]++;
    if (!ok && n[r]++ < 4) printf("  어김 %s: 장면 %d 팀%d 선수%d 값 %.2f\n", NAME[r], f, t, i, v);
}
int main(int argc, char **argv) {
    r3_gpu = r3_models = 1; host_init(1, argc > 1 ? atoi(argv[1]) : 17);
    static int an0[2][MAX_ROSTER]; static V3 p0[2][MAX_ROSTER]; int ph0 = -1, bi0 = -1; bool rp0 = false;
    for (int f = 0; f < 40000; f++) {
        unsigned d = f == 10 ? 128 : f == 20 ? 1 : f == 120 ? 8 : 0;
        if (phase == PH_DECIDE && f % 30 == 0) d = 1;
        if (f > 200 && phase == PH_END && f % 120 == 0) d = 8;
        host_frame(d, d, -1, -1, 0);
        bool play = f > 300 && phase == PH_PLAY && ph0 == PH_PLAY && !replay_on && !rp0;
        for (int t = 0; t < 2; t++) {
            int on = 0;
            for (int i = 0; i < MAX_ROSTER; i++) {
                PState *s = &ps[t][i]; on += s->on && !s->leaving;
                if (play && s->on && !s->leaving) {
                    float mx = s->pos.x - p0[t][i].x, mz = s->pos.z - p0[t][i].z, m = sqrtf(mx * mx + mz * mz), tx = s->to.x - s->pos.x, tz = s->to.z - s->pos.z;      // 동작은 이동을 끝낸 뒤 정한다
                    if (diving_anim(s->an) && !diving_anim(an0[t][i])) rule(R_DIVE, sqrtf(tx * tx + tz * tz) >= 1.19f, f, t, i, sqrtf(tx * tx + tz * tz));
                    if (receiving_anim(s->an) && !diving_anim(s->an) && s->an == an0[t][i] && s->at > 0.05f && s->at < up_at(s->an)) rule(R_STAY, m < 0.03f, f, t, i, m);
                    rule(R_SIDE, side(t) == 0 ? s->pos.x < 0 : s->pos.x > 0, f, t, i, s->pos.x);
                }
                an0[t][i] = s->an; p0[t][i] = s->pos;
            }
            if (play) rule(R_SIX, on == 6, f, t, -1, on);
        }
        if (play) {
            rule(R_APEX, ball.y < 11.5f, f, -1, -1, ball.y);
            if (bi != bi0 && bi + 1 < R.nbeats && R.beats[bi + 1].team >= 0 && (R.beats[bi + 1].kind == BK_DIG || R.beats[bi + 1].kind == BK_PASS) && R.beats[bi].to.y < 2.24f) {
                float x = R.beats[bi].to.x * (side(R.beats[bi + 1].team) == 0 ? -1 : 1); rule(R_NETHAND, x > 0, f, R.beats[bi + 1].team, R.beats[bi + 1].pi, x);
            }
        }
        if (f > 300 && phase == PH_PLAY && ph0 == PH_SETUP) rule(R_SERVE, absf(R.serve_pos.x) >= 9, f, R.serving, R.server, R.serve_pos.x);
        ph0 = phase; bi0 = bi; rp0 = replay_on;
    }
    int bad = 0;
    for (int r = 0; r < R_N; r++) { printf("%s %d/%d%s", NAME[r], n[r], seen[r], r + 1 < R_N ? " | " : "\n"); bad += n[r] || !seen[r]; }
    return bad;
}
