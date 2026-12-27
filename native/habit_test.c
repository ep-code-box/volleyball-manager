// 검사: 버릇을 읽고 받아치는 것이 실제로 승부를 가르는지, 어느 하나가 압도하지 않는지 (make -C native habit-check)
// 똑같은 두 팀. 한쪽은 사람 감독 흉내(아래 방침), 다른 쪽은 AI 감독
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"
enum { V_NONE, V_CARD, V_TAB, V_N };
static const char *NM[V_N] = {"대비를 안 함", "지시 카드로만 (탭 안 엶)", "버릇 탭까지 씀"};
static Match m; static Rally r; static Event ev[16];
int main(int argc, char **argv) {
    const int G = argc > 1 ? atoi(argv[1]) : 6000; int bad = 0; double wr[V_N], found[V_N], first[V_N];
    const int only = argc > 2 ? atoi(argv[2]) : -1;
    for (int v = 0; v < V_N; v++) {
        if (only >= 0 && v != only) continue;
        long win = 0, fnd = 0, ffirst = 0, nf = 0, hit = 0, miss = 0, told = 0, cards = 0;
        for (int g = 0; g < G; g++) {
            static Team a, b, t; build_teams(&a, &t); if (g & 2) a = t; b = a;
            match_init_teams(&m, &a, &b, 300u + (g >> 1) * 6011u); const int me = g & 1, o = 1 - me; m.human_mask = 1u << me;
            Coach *c = &m.teams[me].coach; int seen = 0;
            while (!m.finished) {
                int c7[7]; match_court_of(&m, o, c7);
                if (v == V_TAB) {      // 자주 나오는 버릇부터, 같은 버릇이면 많이 때리는 선수부터
                    static const int RANK[H_COUNT] = {3, 7, 9, 4, 2, 1, 8, 0, 0, 0, 0}; int bp = -1, bk = 0, bv = -1;
                    for (int p = 1; p <= 6; p++) for (int k = 0; k < H_COUNT; k++) if (coach_knows(c, c7[p], k) && RANK[k] * 1000 + m.teams[o].roster[c7[p]].st_att > bv) { bv = RANK[k] * 1000 + m.teams[o].roster[c7[p]].st_att; bp = c7[p]; bk = k; }
                    if (bp >= 0) coach_counter(c, bp, bk);
                }
                int h0 = c->ctr_hit, m0 = c->ctr_miss;
                match_sim_rally(&m, &r); hit += c->ctr_hit - h0; miss += c->ctr_miss - m0;
                match_apply_point(&m, r.winner); int n = match_coach_decisions(&m, ev, 16);
                for (int i = 0; i < n; i++) if (ev[i].team == me) { if (ev[i].type == EV_SCOUT && !strncmp(ev[i].text, "분석", strlen("분석"))) { fnd++; if (!seen++) ffirst += m.rally_no, nf++; } if (ev[i].type == EV_ORDER) told++; }
                static Decision d; if (match_check_decision(&m, me, &d)) {      // 카드는 모두 고른다. 대비 카드를 고르느냐만 다르다
                    int k = (int)(m.rally_no % d.ncards), q = -1; for (int i = 0; i < d.ncards; i++) if (d.cards[i].id == O_COUNTER) q = i;
                    if (q >= 0) { cards++; if (v != V_NONE) k = q; else if (k == q) k = (k + 1) % d.ncards; }
                    match_apply_order(&m, me, &d.cards[k]);
                }
            }
            win += m.winner == me;
        }
        wr[v] = 100.0 * win / G; found[v] = (double)fnd / G; first[v] = nf ? (double)ffirst / nf : 999;
        printf("%-34s 승률 %4.1f%%  간파 %.1f개(첫 간파 %.0f번째 랠리)  대비 맞음 %.1f 빗나감 %.1f  적중 알림 %.1f번/경기  대비 카드 %.1f번\n", NM[v], wr[v], found[v], first[v], (double)hit / G, (double)miss / G, (double)told / G, (double)cards / G);
    }
    if (only >= 0) return 0;
    if (wr[V_CARD] < wr[V_NONE] + 1.5) puts("대비해도 나아지지 않는다"), bad = 1;
    if (wr[V_TAB] > wr[V_CARD] + 3) puts("탭을 안 열면 손해가 크다"), bad = 1;
    return bad;
}
