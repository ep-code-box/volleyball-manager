// 검사: 버릇을 읽고 받아치는 것이 실제로 승부를 가르는지, 어느 하나가 압도하지 않는지 (make -C native habit-check)
// 똑같은 두 팀. 한쪽은 사람 감독 흉내(아래 방침), 다른 쪽은 AI 감독
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"
enum { V_NONE, V_WATCH, V_READ, V_BLIND, V_HOLD, V_FULL, V_N };
static const char *NM[V_N] = {"아무것도 안 함", "지켜보기만", "지켜보고 대비", "아무 버릇이나 대비", "읽히면 늘 참기", "대비 + 당할 때만 참기"};
static Match m; static Rally r; static Event ev[16];
int main(int argc, char **argv) {
    const int G = argc > 1 ? atoi(argv[1]) : 6000; int bad = 0; double wr[V_N], found[V_N], first[V_N];
    const int only = argc > 2 ? atoi(argv[2]) : -1;
    for (int v = 0; v < V_N; v++) {
        if (only >= 0 && v != only) continue;
        long win = 0, fnd = 0, ffirst = 0, nf = 0, hit = 0, miss = 0, told = 0;
        for (int g = 0; g < G; g++) {
            static Team a, b, t; build_teams(&a, &t); if (g & 2) a = t; b = a;
            match_init_teams(&m, &a, &b, 300u + (g >> 1) * 6011u); const int me = g & 1, o = 1 - me; m.human_mask = 1u << me;
            Coach *c = &m.teams[me].coach; const Coach *oc = &m.teams[o].coach; int seen = 0;
            while (!m.finished) {
                int c7[7]; match_court_of(&m, o, c7);
                if (v != V_NONE && v != V_HOLD) {      // 아직 다 못 읽은 선수 가운데 가장 많이 때린 선수를 본다
                    int best = -1; for (int p = 1; p <= 6; p++) if (!c->known[c7[p]] && (best < 0 || m.teams[o].roster[c7[p]].st_att > m.teams[o].roster[best].st_att)) best = c7[p];
                    c->watch = best + 1;
                }
                if (v == V_READ || v == V_BLIND || v == V_FULL) {
                    bool on = false; for (int p = 1; p <= 6; p++) on |= c->ctr_pi == c7[p] + 1;
                    if (v == V_BLIND) { if (!on) for (int p = 1; p <= 6; p++) for (int k = 0; k < H_COUNT; k++) if (coach_knows(c, c7[p], k)) coach_counter(c, c7[p], k); }
                    else {      // 자주 나오는 버릇부터, 같은 버릇이면 많이 때리는 선수부터
                        static const int RANK[H_COUNT] = {3, 7, 9, 4, 2, 1, 8, 0, 0, 0, 0}; int bp = -1, bk = 0, bv = -1;
                        for (int p = 1; p <= 6; p++) for (int k = 0; k < H_COUNT; k++) if (coach_knows(c, c7[p], k) && RANK[k] * 1000 + m.teams[o].roster[c7[p]].st_att > bv) { bv = RANK[k] * 1000 + m.teams[o].roster[c7[p]].st_att; bp = c7[p]; bk = k; }
                        if (bp >= 0) coach_counter(c, bp, bk);
                    }
                }
                if (v == V_HOLD) for (int i = 0; i < 6; i++) for (int k = 0; k <= H_HOT_HAND; k++) if (coach_knows(oc, m.lineup[me][i], k)) c->hold = m.lineup[me][i] + 1;
                if (v == V_FULL) c->hold = oc->ctr_pi && oc->ctr_hit > oc->ctr_miss ? oc->ctr_pi : 0;
                int h0 = c->ctr_hit, m0 = c->ctr_miss;
                match_sim_rally(&m, &r); hit += c->ctr_hit - h0; miss += c->ctr_miss - m0;
                match_apply_point(&m, r.winner); int n = match_coach_decisions(&m, ev, 16);
                for (int i = 0; i < n; i++) if (ev[i].team == me) { if (ev[i].type == EV_SCOUT && !strncmp(ev[i].text, "분석", strlen("분석"))) { fnd++; if (!seen++) ffirst += m.rally_no, nf++; } if (ev[i].type == EV_ORDER) told++; }
            }
            win += m.winner == me;
        }
        wr[v] = 100.0 * win / G; found[v] = (double)fnd / G; first[v] = nf ? (double)ffirst / nf : 999;
        printf("%-34s 승률 %4.1f%%  간파 %.1f개(첫 간파 %.0f번째 랠리)  대비 맞음 %.1f 빗나감 %.1f  적중 알림 %.1f번/경기\n", NM[v], wr[v], found[v], first[v], (double)hit / G, (double)miss / G, (double)told / G);
    }
    if (only >= 0) return 0;
    if (wr[V_READ] < wr[V_NONE] + 2) puts("대비해도 나아지지 않는다"), bad = 1;
    if (wr[V_FULL] > 68) puts("버릇 싸움만으로 이긴다"), bad = 1;
    if (first[V_WATCH] > first[V_NONE] * 0.8) puts("지켜봐도 빨리 드러나지 않는다"), bad = 1;
    return bad;
}
