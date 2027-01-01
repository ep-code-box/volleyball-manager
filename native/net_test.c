// 온라인 자료 검사: 표에서 빠진 칸이 없는지, 묶었다 풀면 같은지(이어서 계산해도 같은 랠리), 깨진 자료에 멈추지 않는지
#include <assert.h>
#include <stdlib.h>
static int why_on = 1;
#define NET_WHY(f, v) do { if (why_on) printf("범위 밖: 자리 %d 종류 %d 범위 %d~%d 값 %g\n", (f)->off, (f)->type, (f)->lo, (f)->hi, (double)(v)); } while (0)
#include "../nds/source/net.c"
Match M; int view_me;
void plat_net_cmd(int a, int b) { (void)a; (void)b; }
void plat_net_send(const uint8_t *p, int n) { (void)p; (void)n; }
int plat_net_recv(uint8_t *p, int n) { (void)p; (void)n; return 0; }

// 표가 덮지 않은 바이트 가운데 정렬 때문에 빈 곳이 아닌 것이 있으면 새로 생긴 칸이다
typedef struct { int off, size; } Skip;
static int cover(const char *name, int size, const Fld *f, int nf, const Skip *sk, int ns) {
    static uint8_t c[1 << 17]; memset(c, 0, (size_t)size);
    for (int i = 0; i < nf; i++) for (int k = 0; k < f[i].n * T_SIZE[f[i].type]; k++) { assert(!c[f[i].off + k]); c[f[i].off + k] = 1; }
    for (int i = 0; i < ns; i++) memset(c + sk[i].off, 1, (size_t)sk[i].size);
    int bad = 0;
    for (int i = 0; i < size;) {
        if (c[i]) { i++; continue; }
        int j = i; while (j < size && !c[j]) j++;
        int al = j - i;                                      // 빈 곳은 다음 정렬 자리에서 끝나고 그보다 짧아야 한다
        if (!((al < 4 && j % 4 == 0) || (al < 8 && j % 8 == 0) || (al == 1 && j % 2 == 0))) { printf("%s: %d~%d 바이트가 표에 없다\n", name, i, j - 1); bad++; }
        i = j;
    }
    return bad;
}
#define SK(S, f) {offsetof(S, f), sizeof(((S *)0)->f)}
#define COVER(S, T, ...) do { static const Skip k[] = {__VA_ARGS__}; bad += cover(#S, sizeof(S), TAB(T), k, sizeof(k) / sizeof(k[0])); } while (0)
static uint32_t rs = 77; static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }

// 온라인 규격 지문. 이 둘이 이미 나간 판과 같아야 서로 붙는다 (게임 버전 번호와는 상관없다)
#define EXPECT_TAG  0x48eda787u      // 규격 번호와 표
#define EXPECT_DATA 0x62dd4e80u      // 양쪽이 각자 갖고 있는 팀·선수 자료와 번호 약속
static uint32_t data_print(void) {
    static uint8_t m[MSG_MAX]; static Team t[OPP_COUNT + 1]; static Match a; uint32_t h = 2166136261u;
#define H(v) h = (h ^ (uint32_t)(v)) * 16777619u
#define HS(s) for (const char *q = (s); *q; q++) H((uint8_t)*q)
    build_story_team(&t[0]); for (int i = 0; i < OPP_COUNT; i++) build_story_opp(&t[i + 1], i);
    for (int i = 0; i <= OPP_COUNT; i++) {
        match_init_teams(&a, &t[i], &t[(i + 1) % (OPP_COUNT + 1)], 7);
        Buf w = {m, 0, MSG_MAX, false}; put_match(&w, &a); for (int k = 0; k < w.n; k++) H(m[k]);
        HS(t[i].short_name); for (int k = 0; k < MAX_ROSTER; k++) HS(t[i].roster[k].name);
    }
    const int n[] = {NET_MAGIC, MS_SKIP, O_COUNT, H_COUNT, SK_COUNT, BK_LAND, MV_DUMP, EV_ORDER, ROUTE_COUNT, CRS_COUNT, OPP_COUNT, MAX_ROSTER, TXT_LEN};
    for (unsigned i = 0; i < sizeof(n) / sizeof(n[0]); i++) H(n[i]);
    return h;
}

static void version_test(void) {      // 새 버전 안내: 더 새 것일 때만, 바깥에서 온 이상한 글자는 버린다
    static const char *const BAD[] = {"", "v", "0.6", "v0.6.", "v0.6.7x", "v0.6.1000", "v-1.0.0", "unknown\n", "<html>", "v0..7"};
    for (int i = 0; i < (int)(sizeof(BAD) / sizeof(*BAD)); i++) assert(!net_version_code(BAD[i]));
    assert(net_version_code("v0.6.7\n") == 6007 && net_version_code("1.0.0") == 1000000 && net_version_code("v0.10.0\r\n") > net_version_code("v0.9.999"));
    const int me = net_version_code(GAME_VERSION); assert(me);
    assert(!net_new_version()); net_latest(me); assert(!net_new_version()); net_latest(me - 1); assert(!net_new_version()); net_latest(-5); assert(!net_new_version());
    net_latest(12003004); assert(!strcmp(net_new_version(), "v12.3.4")); net_latest(0); assert(!net_new_version());
}
int main(void) {
    version_test();
    int bad = 0;
    printf("온라인 규격 %s, 표 %08x, 자료 %08x\n", NET_VERSION, net_tag(), data_print());
    if (net_tag() != EXPECT_TAG || data_print() != EXPECT_DATA) { printf("이미 나간 판과 못 붙는다 (기대 %08x, %08x). 일부러 바꾼 것이면 net.c 의 NET_VERSION 을 올리고 여기 두 숫자를 새 값으로 적는다. 아니면 실수다\n", EXPECT_TAG, EXPECT_DATA); return 1; }
    COVER(Player, PLAYER_F, SK(Player, name), SK(Player, tag));
    COVER(Coach, COACH_F, SK(Coach, name));
    COVER(Team, TEAM_F, SK(Team, name), SK(Team, short_name), SK(Team, roster), SK(Team, coach), SK(Team, staff_desc));
    COVER(Order, ORDER_F, {0, 0}); COVER(SubPlan, PLAN_F, {0, 0}); COVER(Move, MOVE_F, {0, 0});
    COVER(Match, MATCH_F, SK(Match, teams), SK(Match, cur), SK(Match, events), SK(Match, nevents), SK(Match, orders), SK(Match, sub_plan));
    COVER(Beat, BEAT_F, SK(Beat, moves)); COVER(Rally, RALLY_F, SK(Rally, beats));
    COVER(Event, EVENT_F, {0, 0}); COVER(Card, CARD_F, SK(Card, cat)); COVER(Decision, DEC_F, SK(Decision, cards)); COVER(Sheet, SHEET_F, SK(Sheet, plan));
    assert(!bad);

    static Match a, b; static Rally ra, rb, rc; static Event ev[16]; static Decision d, d2;
    static uint8_t m1[MSG_MAX], m2[MSG_MAX], mx[MSG_MAX];
    int rallies = 0, decs = 0, most = 0, refused = 0, tries = 0; long bytes = 0;
    for (int g = 0; rallies < 10000; g++) {
        match_init(&a, 100u + g); a.human_mask = 3; b = a;
        while (!a.finished) {
            // 손님 쪽 b 는 주인 a 의 상태를 받아 같은 씨앗으로 계산하면 똑같은 랠리가 나와야 한다 (빠진 칸이 있으면 갈라진다)
            Buf w = {m1, 0, MSG_MAX, false}; put_match(&w, &a); assert(!w.bad);
            Buf r = {m1, 0, w.n, false}; get_match(&r, &b); assert(!r.bad && r.n == w.n);
            uint32_t seed = rnd() | 1;
            rng_seed(seed); match_sim_rally(&a, &ra); rng_seed(seed); match_sim_rally(&b, &rb); rallies++;
            Buf wa = {m1, 0, MSG_MAX, false}, wb = {m2, 0, MSG_MAX, false};
            put_match(&wa, &a); put_rally(&wa, &ra); put_match(&wb, &b); put_rally(&wb, &rb);
            for (int i = 0; i < wa.n && wa.n == wb.n; i++) if (m1[i] != m2[i]) { printf("%d번째 랠리의 %d바이트부터 다르다 (길이 %d)\n", rallies, i, wa.n); break; }
            assert(!wa.bad && wa.n == wb.n && !memcmp(m1, m2, (size_t)wa.n));
            bytes += wa.n; if (wa.n > most) most = wa.n;
            Buf rr = {m1, 0, wa.n, false}; get_match(&rr, &b); get_rally(&rr, &b, &rc); assert(!rr.bad && rr.n == wa.n);
            Buf wc = {m2, 0, MSG_MAX, false}; put_match(&wc, &b); put_rally(&wc, &rc); assert(wc.n == wa.n && !memcmp(m1, m2, (size_t)wa.n));
            why_on = 0;
            for (int k = 0; k < 20; k++) {      // 깨진 자료: 몇 바이트를 바꾸거나 잘라서 넣는다. 거절하거나, 받았다면 범위 안의 값이어야 한다
                static Match z; static Rally zr; z = b; memcpy(mx, m1, (size_t)wa.n);
                int cut = k % 5 == 0 ? (int)(rnd() % (unsigned)wa.n) : wa.n;
                for (int q = 0; q < 1 + k % 4; q++) mx[rnd() % (unsigned)wa.n] = (uint8_t)rnd();
                Buf x = {mx, 0, cut, false}; get_match(&x, &z); if (!x.bad) get_rally(&x, &z, &zr);
                tries++; refused += x.bad;
                if (!x.bad) for (int i = 0; i < zr.nbeats; i++) assert(zr.beats[i].pi < MAX_ROSTER && zr.beats[i].nmoves <= 3);
            }
            why_on = 1;
            PointInfo p = match_apply_point(&a, ra.winner);
            if (p.set_end) continue;
            int n = match_coach_decisions(&a, ev, 16);
            for (int i = 0; i < n; i++) { static Event e2; Buf we = {m2, 0, MSG_MAX, false}; put_t(&we, &ev[i], TAB(EVENT_F)); Buf re = {m2, 0, we.n, false}; get_t(&re, &e2, TAB(EVENT_F)); assert(!re.bad && !strcmp(e2.text, ev[i].text)); }
            for (int t = 0; t < 2; t++) if (match_check_decision(&a, t, &d)) {
                Buf wd = {m2, 0, MSG_MAX, false}; put_decision(&wd, &d); Buf rd = {m2, 0, wd.n, false}; get_decision(&rd, &d2);
                assert(!rd.bad && d2.ncards == d.ncards && !strcmp(d2.cards[0].title, d.cards[0].title) && !strcmp(d2.cards[0].cat, d.cards[0].cat));
                int k = (int)(rnd() % (unsigned)d.ncards); match_apply_order(&a, t, &d.cards[k]); decs++;
            }
            Sheet s, s2; sheet_from(&a, 1, &s); Buf ws = {m2, 0, MSG_MAX, false}; put_sheet(&ws, &s); Buf rs2 = {m2, 0, ws.n, false}; get_sheet(&rs2, &a, 1, &s2); assert(!rs2.bad);
        }
    }
    printf("랠리 %d개 묶고 풀어 같음, 지시 %d번. 한 번에 평균 %ld바이트 최대 %d. 깨진 자료 %d개 중 %d개 거절, 멈춤 없음\n", rallies, decs, bytes / rallies, most, tries, refused);
    return 0;
}
