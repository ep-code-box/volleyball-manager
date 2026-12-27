// 스토리를 처음부터 엔딩까지 버튼으로 돌린다: 막히는 곳이 없는지, 모든 줄이 어느 판에서든 나오는지, 저장·이어하기가 상태를 지키는지
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "host.h"
#include "../nds/source/story.c"
static uint8_t seen[STORY_NOPS];
static void k(uint32_t d) { host_frame(d, d, -1, -1, false); host_frame(0, 0, -1, -1, false); if (S.mode == MODE_SCENE && S.pc > 0) seen[S.pc - 1] = 1; }
static int rnd(int n) { static uint32_t s = 12345; s = s * 1103515245u + 12345; return (int)((s >> 16) % (uint32_t)n); }
static void check_load(void) {   // 저장된 것을 읽으면 지금과 같아야 한다 (주가 막 시작된 때)
    static uint8_t keep[sizeof(S)];
    memcpy(keep, &S, sizeof(S));
    typeof(S) *o = (void *)keep;
    static Team was; was = S.ours;
    assert(load_game());
    assert(S.ep == o->ep && S.week == o->week && S.opp_id == o->opp_id && S.wins == o->wins && S.losses == o->losses);
    assert(!memcmp(S.flags, o->flags, sizeof(S.flags)) && !memcmp(S.book, o->book, sizeof(S.book)) && !memcmp(S.recruit, o->recruit, sizeof(S.recruit)));
    assert(!memcmp(S.talk_seen, o->talk_seen, sizeof(S.talk_seen)));
    for (int i = 0; i < was.n; i++) {
        const Player *a = &was.roster[i], *b = &S.ours.roster[i];
        assert(!strcmp(a->name, b->name) && !memcmp(a->a, b->a, sizeof(a->a)) && a->fatigue == b->fatigue && a->awakened == b->awakened && a->pos == b->pos);
        assert(absf(a->confidence - b->confidence) < 0.011f);
    }
    continue_story();
    assert(S.mode == MODE_HUB && S.week == o->week && S.weeks == o->weeks && S.hub_target == o->hub_target);
}
int main(void) {
    remove("/tmp/spike_story_test.sav"); setenv("SPIKE_SAVE", "/tmp/spike_story_test.sav", 1);
    host_init(1, 7);
    int ends[8] = {0}, loads = 0, matches = 0, talks = 0, maxstep = 0;
    for (int run = 0; run < 160; run++) {
        assert(S.mode == MODE_TITLE);
        assert(S.title_sel == (save_info.ok ? TM_CONT : TM_NEW));
        int e0 = save_info.endings; (void)e0;
        if (run % 2) {      // 저장이 있으면 한 번 더 눌러야 처음부터 시작하고, 옮기면 취소된다
            save_info.ok = true; S.title_sel = TM_CONT;
            k(KEY_LEFT); k(KEY_A); assert(S.mode == MODE_TITLE && S.title_ask);
            k(KEY_DOWN); assert(S.title_sel == TM_FREE && !S.title_ask);
            k(KEY_UP); k(KEY_A); assert(S.mode == MODE_TITLE && S.title_ask);
        } else { save_info.ok = false; S.title_sel = TM_NEW; k(KEY_RIGHT); assert(S.title_sel == TM_NEW); }
        k(KEY_A);                 // 처음부터
        assert(S.mode == MODE_SCENE && S.ep == 1);
        int style = run % 4, step = 0, eplast = 1;                    // 0 다 이김, 1 다 지고 받아들임, 2·3 섞어서
        for (; S.mode != MODE_TITLE; step++) {
            assert(step < 20000);
            assert(S.ep >= eplast); eplast = S.ep;
            if (S.mode == MODE_SCENE) {
                if (S.choice_on) S.choice_sel = rnd(S.choice_n);
                k(KEY_A);
            } else if (S.mode == MODE_HUB) {
                if (!S.trained && !S.talked && !S.analyzed && !S.indiv_done && rnd(3) == 0) { check_load(); loads++; }
                int go = !S.trained ? 0 : (!S.talked && rnd(5)) ? 2 : (!S.analyzed && rnd(2)) ? 3 : 4;
                int ch[8], op[8];
                if (go == 2 && !talk_avail(ch, op, 5)) go = 4;
                talks += go == 2;
                S.hub_row_on = false; S.hub_sel = go; k(KEY_A);
            } else if (S.mode == MODE_TRAIN) { S.tr_menu = rnd(NTRAIN); S.tr_int = rnd(3); k(KEY_A); }
            else if (S.mode == MODE_TALKPICK) { int ch[8], op[8], n = talk_avail(ch, op, 5); S.choice_sel = rnd(n); k(KEY_A); }
            else if (S.mode == MODE_MATCH) {
                matches++; M.finished = true;
                M.winner = style == 0 ? 0 : style == 1 ? S.ep < 6 ? rnd(2) : 1 : rnd(3) == 0;
                if (S.ep == 8 && style == 3) M.winner = 1;
                story_match_done();
            } else k(KEY_A);
        }
        if (step > maxstep) maxstep = step;
        for (int i = 1; i <= 4; i++) ends[i] += save_info.endings >> i & 1;
        assert(!save_info.ok);                                         // 엔딩을 보면 이어하기는 사라진다
    }
    int miss = 0;
    for (int i = 0; i < STORY_NOPS; i++) if (STORY_OPS[i].op == SO_SAY && !seen[i]) { if (miss++ < 8) printf("못 본 줄 %d: %s\n", i, STORY_OPS[i].s); }
    printf("160판 완주 · 경기 %d · 면담 %d · 이어하기 %d번 · 본 엔딩 %d%d%d%d · 한 판 최대 %d걸음 · 못 본 대사 %d\n", matches, talks, loads, !!ends[1], !!ends[2], !!ends[3], !!ends[4], maxstep, miss);
    assert(ends[1] && ends[2] && ends[3] && ends[4] && save_info.champ);
    assert(miss == 0);
    return 0;
}
