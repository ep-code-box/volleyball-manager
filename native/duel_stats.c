// 검사: 속고 속이기가 결과를 얼마나 가르나 (make -C native duel)
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"
static Match m; static Rally r; static Event ev[16];
typedef struct { long n, k; } C;
static void add(C *c, bool k) { c->n++; c->k += k; }
static double pc(C c) { return c.n ? 100.0 * c.k / c.n : 0; }
int main(int argc, char **argv) {
    int games = argc > 1 ? atoi(argv[1]) : 300;
    C blk[3] = {{0}}, def[3] = {{0}}, fool = {0}, late = {0}, feint = {0}, both = {0}, worst = {0}, all = {0};
    for (int g = 0; g < games; g++) {
        match_init(&m, 1000u + g * 7919u);
        while (!m.finished) {
            match_sim_rally(&m, &r);
            int lastatk = -1;
            for (int i = 0; i < r.nbeats; i++) if (r.beats[i].kind == BK_ATTACK) lastatk = i;
            for (int i = 1; i < r.nbeats; i++) {
                Beat *a = &r.beats[i], *s = &r.beats[i - 1];
                if (a->kind != BK_ATTACK || s->kind != BK_SET) continue;
                bool k = i == lastatk && r.winner == a->team;
                int d = a->duel, b = d & DUEL_BLK_READ ? 0 : d & DUEL_BLK_BEAT ? 2 : 1, f = d & DUEL_DEF_READ ? 0 : d & DUEL_DEF_WRONG ? 2 : 1;
                add(&all, k); add(&blk[b], k); add(&def[f], k);
                if (s->fool >= 0) add(&fool, k);
                if (s->late >= 0) add(&late, k);
                if (d & DUEL_FEINT) add(&feint, k);
                if (b == 2 && f == 2) add(&both, k);
                if (b == 0 && f == 0) add(&worst, k);
            }
            match_apply_point(&m, r.winner); match_coach_decisions(&m, ev, 16);
        }
    }
    double n = all.n;
    printf("공격 %ld번, 득점률 %.1f%%\n", all.n, pc(all));
    printf("블로커:  읽음 %.0f%% → 득점률 %.1f%% | 보통 %.0f%% → %.1f%% | 따돌림 %.0f%% → %.1f%%  (미끼 %.0f%% → %.1f%%, 반대로 뜀 %.0f%% → %.1f%%)\n", 100 * blk[0].n / n, pc(blk[0]), 100 * blk[1].n / n, pc(blk[1]), 100 * blk[2].n / n, pc(blk[2]), 100 * fool.n / n, pc(fool), 100 * late.n / n, pc(late));
    printf("수비:    읽음 %.0f%% → %.1f%% | 안 찍음 %.0f%% → %.1f%% | 틀림 %.0f%% → %.1f%%  (바꿔 치기 %.0f%% → %.1f%%)\n", 100 * def[0].n / n, pc(def[0]), 100 * def[1].n / n, pc(def[1]), 100 * def[2].n / n, pc(def[2]), 100 * feint.n / n, pc(feint));
    printf("둘 다 속임 %.0f%% → %.1f%%, 둘 다 읽힘 %.0f%% → %.1f%%\n", 100 * both.n / n, pc(both), 100 * worst.n / n, pc(worst));
    // 같은 팀끼리: 토스를 한쪽으로만 몰면 읽혀야 하고, 속임수 지시는 득이 있어야 한다
    int win[4] = {0}; const char *nm[4] = {"고르게", "측면 몰기", "커밋 블로킹", "속임수 지시"};
    for (int v = 0; v < 4; v++) for (int g = 0; g < games * 2; g++) {
        static Team a, b, t; build_teams(&a, &t); a.coach.route = ROUTE_AUTO; a.coach.block_commit = false; b = a;
        if (v == 1) a.coach.route = ROUTE_WING; if (v == 2) a.coach.block_commit = true;
        match_init_teams(&m, &a, &b, 50u + g * 6007u); m.auto_human = true;
        while (!m.finished) {
            if (v == 3) m.orders[0][O_FAKE] = (Order){true, -1, -1, 5, 0, 0};
            match_sim_rally(&m, &r); match_apply_point(&m, r.winner); match_coach_decisions(&m, ev, 16);
        }
        win[v] += m.winner == 0;
    }
    for (int v = 0; v < 4; v++) printf("%s 승률 %.1f%%  ", nm[v], 100.0 * win[v] / (games * 2));
    puts("");
    assert(pc(blk[2]) > pc(blk[0]) + 20 && pc(def[2]) > pc(def[0]) + 15);
    return 0;
}
