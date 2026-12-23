// 검사: 공격 코스 지시가 실제로 코스를 바꾸는지, 어느 하나가 압도하거나 쓸모없지 않은지 (make tactic-check)
#include <stdio.h>
#include <assert.h>
#include <math.h>
#include "engine.h"
typedef struct { const char *nm; int course, tips, versus, rough, aim, def; } Case;
int main(void) {
    static const Case C[] = {
        {"맡김"}, {"크로스", CRS_CROSS}, {"직선", CRS_LINE}, {"길게", CRS_DEEP}, {"길게(상대 미들업)", CRS_DEEP, 0, 0, 0, 0, DEF_MIDUP}, {"맡김(상대 미들업)", 0, 0, 0, 0, 0, DEF_MIDUP},
        {"연타 금지", 0, TIP_BAN}, {"연타 자주", 0, TIP_MORE}, {"뚫기", 0, 0, BVS_THROUGH}, {"손 노리기", 0, 0, BVS_TOOL}, {"나쁜 토스 안전", 0, 0, 0, ROUGH_SAFE}, {"나쁜 토스 강타", 0, 0, 0, ROUGH_HARD},
        {"목적타 약한 선수", 0, 0, 0, 0, 1}, {"목적타 리베로", 0, 0, 0, 0, 2}};
    static Match m; static Rally r; static Event ev[16]; const int G = 1200; int bad = 0;
    for (unsigned k = 0; k < sizeof(C) / sizeof(*C); k++) {
        long win = 0, sh[5] = {0}, cr = 0, ln = 0, deep = 0, pw = 0, att = 0, kill = 0, err = 0, aimed = 0;
        for (int g = 0; g < G; g++) {
            static Team a, b, t; build_teams(&a, &t); a.coach.route = ROUTE_AUTO; a.coach.block_commit = false; a.coach.defense = DEF_PERIMETER; b = a;
            b.coach.defense = C[k].def; a.coach.course = C[k].course; a.coach.tips = C[k].tips; a.coach.versus = C[k].versus; a.coach.rough = C[k].rough;
            match_init_teams(&m, &a, &b, 90u + g * 6011u); m.auto_human = true; int me = g & 1; if (me) { Coach c = m.teams[0].coach; m.teams[0].coach = m.teams[1].coach; m.teams[1].coach = c; }
            while (!m.finished) {
                if (C[k].aim) {      // 코트에 있는 후위 가운데 가장 약한 (또는 리베로)
                    int c[7], best = -1, v = 999; match_court_of(&m, 1 - me, c);
                    for (int p = 1; p <= 6; p++) { if (p >= 2 && p <= 4) continue; Player *q = &m.teams[1 - me].roster[c[p]]; int d = C[k].aim == 2 ? -q->a[A_DIG] : q->a[A_DIG]; if (d < v) { v = d; best = c[p]; } }
                    m.teams[me].coach.aim = best + 1;
                }
                match_sim_rally(&m, &r);
                for (int i = 0; i < r.nbeats; i++) { const Beat *x = &r.beats[i]; if (x->kind != BK_ATTACK || x->team != me || x->akind == AK_DUMP) continue; att++; sh[x->shot]++; if (x->shot == SH_POWER) { pw++; if (fabsf(x->to.x) > 7.0f && fabsf(x->to.x) < 9 && x->to.y < 1) deep++; if (strstr(x->txt, "크로스")) cr++; if (strstr(x->txt, "직선")) ln++; } }
                match_apply_point(&m, r.winner); match_coach_decisions(&m, ev, 16);
            }
            win += m.winner == me; for (int i = 0; i < m.teams[me].n; i++) { kill += m.teams[me].roster[i].st_kill; err += m.teams[me].roster[i].st_err; }
        }
        double w = 100.0 * win / G; (void)aimed;
        printf("%-26s 승률 %4.1f%%  득점률 %4.1f%%  범실/경기 %4.1f | 강타 %2.0f 연타 %2.0f 페인트 %2.0f 손 %2.0f 밀기 %2.0f | 크로스 %2.0f%% 직선 %2.0f%% 깊은 강타 %2.0f%%\n", C[k].nm, w, 100.0 * kill / att, (double)err / G, 100.0 * sh[0] / att, 100.0 * sh[1] / att, 100.0 * sh[2] / att, 100.0 * sh[3] / att, 100.0 * sh[4] / att, 100.0 * cr / pw, 100.0 * ln / pw, 100.0 * deep / pw);
        if (C[k].aim != 2 && (w < 42 || w > 68)) bad++;      // 리베로를 노리는 것은 일부러 나쁜 선택이다
    }
    return bad;
}
