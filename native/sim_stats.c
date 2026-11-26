// 검사: 화면 없이 엔진만으로 경기를 많이 돌려 통계를 낸다 (시뮬레이션 정밀도 맞추기)
//   make -C native stats            (기본 300경기)
//   make -C native stats N=1000
// 실제 V리그 여자부와 비교할 숫자: 세트당 팀 공격 시도·성공률·범실, 블로킹, 서브 에이스·범실, 사이드아웃률, 랠리 길이
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"

static int has(const char *s, const char *w) { return strstr(s, w) != NULL; }

int main(int argc, char **argv) {
    int games = argc > 1 ? atoi(argv[1]) : 300;
    long sets = 0, five = 0, rallies = 0, sideout = 0, att = 0, kill = 0, att_err = 0, stuffed = 0, blocks = 0;
    long aces = 0, srv_err = 0, srv_in = 0, ex_sum = 0, pts = 0, margin_sum = 0, close_sets = 0, deuce = 0, upsets = 0, gaps = 0;
    long rally_len_hist[6] = {0};
    static Match m;
    static Rally r;
    Event ev[16];
    for (int g = 0; g < games; g++) {
        match_init(&m, 1000u + g * 7919u);
        float ov[2] = {0, 0};
        for (int t = 0; t < 2; t++) for (int i = 0; i < 6; i++) ov[t] += player_ovr(&m.teams[t].roster[m.lineup[t][i]]);
        while (!m.finished) {
            match_sim_rally(&m, &r);
            int s = r.serving, w = r.winner;
            rallies++;
            if (w != s) sideout++;
            int n_att = 0;
            for (int i = 0; i < r.nbeats; i++) if (r.beats[i].kind == BK_ATTACK) n_att++;
            att += n_att;
            ex_sum += n_att;
            rally_len_hist[n_att > 5 ? 5 : n_att]++;
            if (has(r.summary, "서브 에이스")) aces++;
            else if (has(r.summary, "서브 범실")) srv_err++;
            if (!has(r.summary, "서브 범실")) srv_in++;
            if (has(r.summary, "공격 범실")) att_err++;
            else if (has(r.summary, "블로킹 득점")) { stuffed++; blocks++; }
            else if (has(r.summary, "득점") && !has(r.summary, "에이스")) kill++;
            PointInfo pi = match_apply_point(&m, w);
            pts++;
            if (pi.set_end) {
                int a = m.set_scores[m.nsets - 1][0], b = m.set_scores[m.nsets - 1][1];
                int d = abs(a - b);
                sets++; margin_sum += d;
                if (d <= 3) close_sets++;
                if ((a > 25 || b > 25) || (m.set_no == 5 && (a > 15 || b > 15))) deuce++;
            }
            match_coach_decisions(&m, ev, 16);
        }
        if (m.nsets == 5) five++;
        if (abs((int)(ov[0] - ov[1])) > 12) { gaps++; if ((ov[0] > ov[1]) != (m.winner == 0)) upsets++; }
    }
    double ts = sets * 2.0;   // 팀·세트
    printf("경기 %d, 세트 %ld (5세트까지 간 경기 %.0f%%)\n", games, sets, 100.0 * five / games);
    printf("세트당 총 점수 %.1f, 세트 점수차 평균 %.1f, 3점 이내 세트 %.0f%%, 듀스 세트 %.0f%%\n",
           (double)pts / sets, (double)margin_sum / sets, 100.0 * close_sets / sets, 100.0 * deuce / sets);
    printf("사이드아웃률 %.1f%%  (서브권 가진 팀이 득점 %.1f%%)\n", 100.0 * sideout / rallies, 100.0 * (rallies - sideout) / rallies);
    printf("팀·세트당: 공격 시도 %.1f, 공격 득점 %.1f (성공률 %.1f%%), 공격 범실 %.1f, 블로킹 득점 %.2f\n",
           att / ts, kill / ts, 100.0 * kill / att, att_err / ts, blocks / ts);
    printf("팀·세트당: 서브 에이스 %.2f, 서브 범실 %.2f\n", aces / ts, srv_err / ts);
    printf("랠리당 공격 횟수 %.2f  (0번 %.0f%% 1번 %.0f%% 2번 %.0f%% 3번 %.0f%% 4번 %.0f%% 5번+ %.0f%%)\n", (double)ex_sum / rallies,
           100.0 * rally_len_hist[0] / rallies, 100.0 * rally_len_hist[1] / rallies, 100.0 * rally_len_hist[2] / rallies,
           100.0 * rally_len_hist[3] / rallies, 100.0 * rally_len_hist[4] / rallies, 100.0 * rally_len_hist[5] / rallies);
    printf("주전 6명 능력 합이 12 넘게 차이 난 경기 %ld번 중 약팀 승리 %ld번\n", gaps, upsets);
    return 0;
}
