// 호스트(맥)에서 엔진 검증: cc -O2 -Isource tools/host_test.c source/engine.c source/data.c -lm
#include <stdio.h>
#include "engine.h"

int main(void) {
    static Match m;
    static Rally r;
    static Event ev[16];
    int N = 300, wins0 = 0, sets = 0, rallies = 0, five = 0, to = 0, subs = 0, scouts = 0;
    long kill = 0, blk = 0, ace = 0, err = 0, ex = 0, att = 0, dig = 0;
    for (int g = 0; g < N; g++) {
        match_init(&m, 1000 + g);
        m.human_mask = 0;
        while (!m.finished) {
            match_sim_rally(&m, &r);
            rallies++; ex += r.exchanges;
            PointInfo pi = match_apply_point(&m, r.winner);
            if (pi.set_end) continue;
            int n = match_coach_decisions(&m, ev, 16);
            for (int i = 0; i < n; i++) { if (ev[i].type == EV_TIMEOUT) to++; else if (ev[i].type == EV_SUB) subs++; else if (ev[i].type == EV_SCOUT) scouts++; }
        }
        wins0 += m.winner == 0; sets += m.nsets; five += m.nsets == 5;
        for (int t = 0; t < 2; t++) for (int i = 0; i < m.teams[t].n; i++) {
            Player *p = &m.teams[t].roster[i];
            kill += p->st_kill; blk += p->st_block; ace += p->st_ace; err += p->st_err; att += p->st_att; dig += p->st_dig;
        }
    }
    float ps = sets * 2.0f;
    printf("경기 %d  PNK 승 %d  풀세트 %d  평균 세트 %.2f\n", N, wins0, five, (float)sets / N);
    printf("세트당 랠리 %.1f  랠리당 공수교대 %.2f\n", (float)rallies / sets, (float)ex / rallies);
    printf("팀·세트당 공격득점 %.1f 블로킹 %.1f 에이스 %.1f 범실 %.1f\n", kill / ps, blk / ps, ace / ps, err / ps);
    printf("공격 성공률 %.1f%%  랠리당 공격 %.2f  팀·세트당 디그 %.1f\n", 100.0f * kill / att, (float)att / rallies, dig / ps);
    printf("경기당 작전타임 %.1f 교체 %.1f 간파 %.1f\n", (float)to / N, (float)subs / N, (float)scouts / N);
    // 마지막 랠리 비트 덤프
    printf("마지막 랠리: %s (비트 %d)\n", r.summary, r.nbeats);
    for (int i = 0; i < r.nbeats; i++) printf("  k%d t%d p%d -> (%.1f,%.1f,%.1f) %s\n", r.beats[i].kind, r.beats[i].team, r.beats[i].pi, r.beats[i].to.x, r.beats[i].to.y, r.beats[i].to.z, r.beats[i].txt);
    return 0;
}
