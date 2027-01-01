// 엔진 지문: 같은 시드로 돌린 경기 결과를 숫자 하나로 줄인다.
// 구조만 고쳤다면(정리·멀티 등) 숫자가 같아야 한다. 일부러 엔진을 고도화했을 때만 EXPECT 를 새 숫자로 바꾼다
#include <stdio.h>
#include <string.h>
#include "../nds/source/engine.h"
#ifndef EXPECT
#define EXPECT 0x45d0a863u
#endif
static uint32_t h = 2166136261u;
static void mix(int v) { for (int i = 0; i < 4; i++) { h ^= (uint32_t)v >> (i * 8) & 255; h *= 16777619u; } }
static void mixs(const char *s) { while (*s) { h ^= (uint8_t)*s++; h *= 16777619u; } }
int main(void) {
    static Match m; static Team mine, pas; build_story_team(&mine); build_story_opp(&pas, OPP_PAS); static Rally r; static Event ev[16]; static Decision d;
    int rallies = 0, cards = 0;
    for (int g = 0; g < 360; g++) {      // 끝의 예순 경기는 파스프링스: 그 팀만 쓰는 코드(에이스 서브·길목 수비)도 지킨다
        if (g < 300) match_init(&m, 9000 + g); else match_init_teams(&m, &mine, &pas, 9000 + g);
        while (!m.finished) {
            match_sim_rally(&m, &r); rallies++;
            mix(r.winner); mix(r.nbeats); mix(r.server); mix(r.exchanges); mixs(r.summary);
            for (int i = 0; i < r.nbeats; i++) { const Beat *b = &r.beats[i]; mix(b->kind); mix(b->team); mix(b->pi); mix((int)(b->to.x * 100)); mix((int)(b->to.z * 100)); mix(b->mv); mix(b->duel); }
            PointInfo p = match_apply_point(&m, r.winner);
            if (p.set_end) continue;
            int n = match_coach_decisions(&m, ev, 16);
            for (int i = 0; i < n; i++) { mix(ev[i].type); mix(ev[i].team); mixs(ev[i].text); }
            if (match_check_decision(&m, 0, &d)) { mixs(d.title); int k = g % d.ncards; mixs(d.cards[k].title); match_apply_order(&m, 0, &d.cards[k]); cards++; }
        }
        mix(m.winner); mix(m.nsets); mix(m.rally_no);
    }
    printf("360경기 %d랠리 지시 %d번, 지문 %08x\n", rallies, cards, h);
    if (EXPECT && h != EXPECT) { printf("지문이 다르다: 기대 %08x. 일부러 엔진을 바꾼 것이 아니면 실수다\n", EXPECT); return 1; }
    return 0;
}
