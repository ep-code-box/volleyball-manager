// 팀끼리 승률: 여덟 팀이 서로 붙어 N 경기씩. 두 쪽 다 상대 감독(AI)이 맡고, 한 경기마다 첫 서브 쪽을 바꾼다.
// 코스 맞힘 = 수비가 코스를 찍은 공격 가운데 맞힌 비율 (속공·2단 공격은 뺀다)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"
enum { NT = 8 };
static const char *NM[NT] = {"리부트", "한빛대", "해강전자", "2군", "스틸윙즈", "그린웨이브", "핑크스톰", "파스프링스"};
static void team_of(Team *t, int k) {
    static Team d; static const int O[NT] = {0, OPP_HANBIT, OPP_HAEGANG, OPP_PNK2, OPP_STEEL, 0, 0, OPP_PAS};
    if (k == 0) build_story_team(t); else if (k == 5) build_teams(&d, t); else if (k == 6) build_teams(t, &d); else build_story_opp(t, O[k]);
}
int main(int c, char **v) {
    int N = c > 1 ? atoi(v[1]) : 2000, only = c > 2 ? atoi(v[2]) : -1; static Match m; static Rally r; static Event ev[16]; static Team T[NT];
    static double w[NT][NT]; static long rd[NT], wr[NT], no[NT];
    for (int i = 0; i < NT; i++) team_of(&T[i], i);
    for (int i = 0; i < NT; i++) for (int j = i + 1; j < NT; j++) { if (only >= 0 && i != only && j != only) continue; for (int g = 0; g < N; g++) {
        int id[2] = {g & 1 ? j : i, g & 1 ? i : j};
        match_init_teams(&m, &T[id[0]], &T[id[1]], 7u + (unsigned)g * 6007u);
        m.human_mask = 0;      // 두 팀 다 상대 감독
        while (!m.finished) {
            match_sim_rally(&m, &r);
            for (int b = 0; b < r.nbeats; b++) { const Beat *x = &r.beats[b];
                if (x->kind == BK_ATTACK && x->akind != AK_QUICK && x->akind != AK_DUMP) { int d = id[1 - x->team]; if (x->duel & DUEL_DEF_READ) rd[d]++; else if (x->duel & DUEL_DEF_WRONG) wr[d]++; else no[d]++; } }
            PointInfo p = match_apply_point(&m, r.winner); if (!p.set_end) match_coach_decisions(&m, ev, 16);
        }
        w[id[m.winner]][id[1 - m.winner]] += 100.0 / N;
    } }
    printf("줄 팀이 칸 팀을 이긴 비율 (%%), 짝마다 %d경기\n%-10s", N, ""); for (int j = 0; j < NT; j++) printf(" |%s", NM[j]); puts("");
    for (int i = 0; i < NT; i++) { double s = 0; if (only >= 0 && i != only) continue; printf("%s", NM[i]);
        for (int j = 0; j < NT; j++) { if (i == j) printf(" |    -"); else { printf(" |%5.1f", w[i][j]); s += w[i][j]; } }
        printf(" | 평균 %.1f | 코스 맞힘 %.1f%% (찍음 %.1f%%)\n", s / (NT - 1), 100.0 * rd[i] / (rd[i] + wr[i]), 100.0 * (rd[i] + wr[i]) / (rd[i] + wr[i] + no[i])); }
    return 0;
}
