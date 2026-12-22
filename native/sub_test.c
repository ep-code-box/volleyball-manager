// 선수 교체 규칙: 세트당 6번, 짝끼리만 한 번 되돌림, 리베로 제외, 예약 교체는 역할 자리에서 들어가 끝나면 돌아온다
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../nds/source/engine.h"
int main(void) {
    static Match m; static Rally r; static Event ev[16];
    int nsub = 0, planned[SK_COUNT] = {0}, back = 0, req = 0, denied = 0, pinch = 0; long srvpts = 0;
    for (int g = 0; g < 400; g++) {
        match_init(&m, 500 + g); m.auto_human = g & 1; m.sub_manual = g & 2; m.human = 0;
        Team *tm = &m.teams[0];
        int cnt[2] = {0}, in[2][MAX_ROSTER] = {{0}}, set = m.set_no;
        for (int guard = 0; !m.finished; guard++) {
            assert(guard < 2000);
            if (!m.auto_human && guard % 7 == 0) {                       // 아무 짝이나 요청·예약해 본다
                int k = (guard / 7) % SK_COUNT, o = m.lineup[0][(guard / 3) % 6], b = (guard / 5 + g) % tm->n;
                if (match_sub_check(&m, 0, o, b) != SUB_OK) denied++;
                if (k == SK_NOW) { m.sub_req[0][0] = o + 1; m.sub_req[0][1] = b + 1; req++; }
                else if (!m.sub_plan[0][k].active) m.sub_plan[0][k] = (SubPlan){.out = o, .in = b, .on = true};
            }
            match_sim_rally(&m, &r);
            PointInfo pi = match_apply_point(&m, r.winner);
            if (m.finished) break;
            if (m.set_no != set) { set = m.set_no; memset(cnt, 0, sizeof(cnt)); memset(in, 0, sizeof(in)); }
            int before[2][6]; memcpy(before, m.lineup, sizeof(before));
            int n = match_coach_decisions(&m, ev, 16);
            for (int i = 0; i < n; i++) if (ev[i].type == EV_SUB) {
                int t = ev[i].team; nsub++; cnt[t]++;
                assert(ev[i].p_in != m.teams[t].libero && ev[i].p_out != m.teams[t].libero);
                in[t][ev[i].p_in]++; assert(in[t][ev[i].p_in] <= 1);        // 한 세트에 코트로 들어오는 것은 한 사람 한 번
                if (strstr(ev[i].text, "복귀")) back++;
                if (strstr(ev[i].text, "(서브)")) { planned[SK_SERVE]++; assert(m.serving == t && m.lineup[t][0] == ev[i].p_in); if (t == 1 || m.auto_human) pinch++; }
                if (strstr(ev[i].text, "(블로킹)")) { planned[SK_BLOCK]++; assert(m.lineup[t][2] == ev[i].p_in || m.lineup[t][3] == ev[i].p_in); }
                if (strstr(ev[i].text, "(수비)")) { planned[SK_DEF]++; assert(m.lineup[t][0] == ev[i].p_in || m.lineup[t][5] == ev[i].p_in); }
            }
            for (int t = 0; t < 2; t++) {
                assert(cnt[t] <= 6 && m.teams[t].subs_left == 6 - cnt[t]);
                for (int i = 0; i < 6; i++) for (int j = i + 1; j < 6; j++) assert(m.lineup[t][i] != m.lineup[t][j]);
                int c7[7]; match_court_of(&m, t, c7);
                for (int k = 1; k <= 6; k++) m.court[t][k] = c7[k];
                for (int st = ST_WAIT; st <= ST_DEFEND; st++) for (int a = 2; a <= 4; a++) for (int b = a + 1; b <= 4; b++) {   // 전위가 겹쳐 서지 않는다
                    if (st == ST_ATTACK) continue;                          // 세터는 토스 자리
                    V2 p = match_stand(&m, t, c7[a], st, 4.5f), q = match_stand(&m, t, c7[b], st, 4.5f);
                    float dy = p.y - q.y; assert(dy * dy > 1);
                }
            }
            (void)pi; (void)before; srvpts++;
        }
    }
    assert(planned[SK_SERVE] && planned[SK_BLOCK] && planned[SK_DEF] && back && pinch);
    printf("400경기 교체 %d번 (서브 %d · 블로킹 %d · 수비 %d · 복귀 %d, 상대 감독의 원포인트 서버 %d), 규칙에 막힌 요청 %d · 규칙 위반 0\n", nsub, planned[SK_SERVE], planned[SK_BLOCK], planned[SK_DEF], back, pinch, denied);
    return 0;
}
