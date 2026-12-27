// 검사: 랠리의 결과(기록·버릇)가 점수가 나기 전에 아래 화면에 새지 않는지 (make -C native leak-check)
#include <assert.h>
#include <stdio.h>
#include "../nds/source/ui.c"
#include "host.h"
static uint32_t hash(bool live) {
    uint32_t h = 2166136261u;
    #define MIX(v) (h = (h ^ (uint32_t)(v)) * 16777619u)
    for (int t = 0; t < 2; t++) for (int i = 0; i < M.teams[t].n; i++) {
        const Player *p = live ? &M.teams[t].roster[i] : &V.roster[t][i]; const Coach *c = &M.teams[t].coach;
        MIX(p->st_pts); MIX(p->st_att); MIX(p->st_dig); MIX(live ? c->known[i] : V.co[t].known[i]);
        for (int k = 0; k < H_COUNT; k++) MIX(live ? c->evidence[i][k] : V.co[t].evidence[i][k]);
    }
    return h;
}
int main(void) {
    host_init(1, 77); r3_gpu = 1;
    #define STEP(k) host_frame_el(k, k, -1, -1, false, 4)
    #define PRESS(k) (STEP(k), STEP(0), STEP(0))
    for (int i = 0; i < 5; i++) STEP(0);
    PRESS(KEY_DOWN); PRESS(KEY_A); PRESS(KEY_START); for (int i = 0; i < 30; i++) STEP(0);
    uint32_t was = hash(false); int pts = 0, hidden = 0, leak = 0, frames = 0, last = M.nsets * 1000 + M.score[0] + M.score[1];
    for (; frames < 400000 && !M.finished; frames++) {
        STEP(view_deciding() && frames % 9 == 0 ? KEY_A : 0);
        int now = M.nsets * 1000 + M.score[0] + M.score[1]; uint32_t h = hash(false);
        if (h != was && now == last) leak++;
        if (now != last) { pts++; if (h != hash(true)) { puts("점수가 났는데 기록이 옛것이다"); return 1; } }
        if (h != hash(true)) hidden++;
        was = h; last = now;
    }
    printf("%d점, 화면 %d장: 아직 안 끝난 랠리의 결과를 감춘 화면 %d장, 미리 샌 것 %d번\n", pts, frames, hidden, leak);
    return !(M.finished && hidden > 1000 && !leak);
}
