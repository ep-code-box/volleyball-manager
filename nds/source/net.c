// 온라인 대전: 구조체 ↔ 바이트(표 하나로), 메시지와 순서. 전송은 plat_net_* 로 바깥에 맡긴다
#include "net.h"
#ifdef SPIKE_NET
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "version.h"
#include "view.h"

// ─────────────────────────────── 표: 구조체의 어느 칸을, 어떤 범위로
// 받은 값은 믿지 않는다. 범위를 벗어나면 그 메시지를 버리고 연결을 끊는다
enum { T_bool, T_int8_t, T_uint8_t, T_uint16_t, T_int, T_uint32_t, T_float, T_char };
static const uint8_t T_SIZE[] = {1, 1, 1, 2, 4, 4, 4, 1};
#ifndef NET_WHY
#define NET_WHY(f, v)      // 검사에서만: 어느 칸이 범위를 벗어났나
#endif
typedef struct { uint16_t off, n; uint8_t type; int32_t lo, hi; } Fld;
#define F(S, f, T, lo, hi) {offsetof(S, f), sizeof(((S *)0)->f) / sizeof(T), T_##T, lo, hi}
#define PIX (MAX_ROSTER - 1)
#define BIG 1000000
static const Fld PLAYER_F[] = {
    F(Player, num, uint8_t, 0, 255), F(Player, pos, uint8_t, 0, POS_L), F(Player, height, uint8_t, 0, 255), F(Player, age, uint8_t, 0, 255),
    F(Player, lefty, bool, 0, 1), F(Player, foreign, bool, 0, 1), F(Player, a, uint8_t, 0, 255),
    F(Player, serve_style, uint8_t, 0, SV_UNDER), F(Player, routine, uint8_t, 0, 255), F(Player, serve_spot, float, -100, 100),
    F(Player, zones, float, -1000, 1000), F(Player, traits, uint16_t, 0, 65535), F(Player, habits, uint16_t, 0, 65535),
    F(Player, cross, float, -10, 10), F(Player, tend, float, -1000, 1000),
    F(Player, energy, float, -1000, 1000), F(Player, confidence, float, -1000, 1000), F(Player, day, float, -1000, 1000),
    F(Player, st_kill, int, 0, BIG), F(Player, st_ace, int, 0, BIG), F(Player, st_block, int, 0, BIG), F(Player, st_err, int, 0, BIG),
    F(Player, st_dig, int, 0, BIG), F(Player, st_pts, int, 0, BIG), F(Player, st_att, int, 0, BIG), F(Player, st_rcv, int, 0, BIG), F(Player, st_rcv_good, int, 0, BIG),
    F(Player, last_serve, int8_t, 0, 3), F(Player, last_target, int8_t, -1, PIX),
    F(Player, hair_style, uint8_t, 0, HAIR_STYLES - 1), F(Player, hair_rgb, uint8_t, 0, 255), F(Player, skin, uint8_t, 0, 2),
    F(Player, potential, uint16_t, 0, 65535), F(Player, awakened, uint16_t, 0, 65535), F(Player, fatigue, int8_t, -128, 127)};
static const Fld COACH_F[] = {
    F(Coach, tactics, uint8_t, 0, 255), F(Coach, motivation, uint8_t, 0, 255), F(Coach, serve_risk, float, 0, 1), F(Coach, serve_weak, bool, 0, 1),
    F(Coach, tempo, float, 0, 1), F(Coach, ace_reliance, float, 0, 1), F(Coach, block_commit, bool, 0, 1), F(Coach, serve_ace, bool, 0, 1), F(Coach, read_course, bool, 0, 1),
    F(Coach, defense, uint8_t, 0, DEF_COUNT - 1), F(Coach, receive, uint8_t, 0, RCV_COUNT - 1), F(Coach, route, uint8_t, 0, ROUTE_COUNT - 1),
    F(Coach, cover, uint8_t, 0, COVER_COUNT - 1), F(Coach, course, uint8_t, 0, CRS_COUNT - 1), F(Coach, tips, uint8_t, 0, TIP_COUNT - 1),
    F(Coach, versus, uint8_t, 0, BVS_COUNT - 1), F(Coach, rough, uint8_t, 0, ROUGH_COUNT - 1), F(Coach, aim, uint8_t, 0, MAX_ROSTER),
    F(Coach, timeout_run, int, 0, 100), F(Coach, sub_energy, float, -1000, 1000), F(Coach, focus, int, -1, PIX), F(Coach, focus_manual, bool, 0, 1),
    F(Coach, opp_kills, uint8_t, 0, 255), F(Coach, evidence, uint8_t, 0, 255), F(Coach, known, uint16_t, 0, 65535),
    F(Coach, watch_manual, bool, 0, 1), F(Coach, watch, uint8_t, 0, MAX_ROSTER), F(Coach, ctr_pi, uint8_t, 0, MAX_ROSTER), F(Coach, ctr_h, uint8_t, 0, H_COUNT - 1),
    F(Coach, ctr_hit, uint8_t, 0, 255), F(Coach, ctr_miss, uint8_t, 0, 255), F(Coach, hold, uint8_t, 0, MAX_ROSTER)};
static const Fld TEAM_F[] = {
    F(Team, rgb, uint8_t, 0, 255), F(Team, rgb2, uint8_t, 0, 255), F(Team, lib_rgb, uint8_t, 0, 255), F(Team, hair, uint8_t, 0, 255),
    F(Team, n, int, 7, MAX_ROSTER), F(Team, starters, int, 0, PIX), F(Team, libero, int, 0, PIX), F(Team, away, bool, 0, 1),
    F(Team, lineup_fixed, bool, 0, 1), F(Team, staff, float, -1000, 1000), F(Team, timeouts_left, int, 0, 9), F(Team, subs_left, int, 0, 9)};
static const Fld ORDER_F[] = {
    F(Order, active, bool, 0, 1), F(Order, pi, int8_t, -1, PIX), F(Order, habit, int8_t, -1, H_COUNT - 1),
    F(Order, left, int, -1, 1000), F(Order, hits, int, 0, BIG), F(Order, hit_rally, int, -1, BIG)};
static const Fld PLAN_F[] = {
    F(SubPlan, out, int8_t, 0, PIX), F(SubPlan, in, int8_t, 0, PIX), F(SubPlan, from, uint8_t, 0, 99),
    F(SubPlan, on, bool, 0, 1), F(SubPlan, active, bool, 0, 1), F(SubPlan, done, bool, 0, 1)};
static const Fld MATCH_F[] = {
    F(Match, switched5, bool, 0, 1), F(Match, lineup, int, 0, PIX), F(Match, serving, int, 0, 1), F(Match, first_server, int, 0, 1),
    F(Match, score, int, 0, 999), F(Match, sets, int, 0, 3), F(Match, set_scores, int, 0, 999), F(Match, nsets, int, 0, 5), F(Match, set_no, int, 1, 5),
    F(Match, finished, bool, 0, 1), F(Match, winner, int, -1, 1), F(Match, run, int, 0, 999), F(Match, last_kill, int, -1, PIX),
    F(Match, court, int, 0, PIX), F(Match, hl_beat, int, -1, MAX_BEATS), F(Match, hl_best, float, -BIG, BIG), F(Match, avoid, int, -1, PIX),
    F(Match, human_mask, uint8_t, 0, 3), F(Match, rally_no, int, 0, BIG), F(Match, offered, uint32_t, 0, 0),
    F(Match, plan_zone, int, -1, Z_COUNT - 1), F(Match, plan_pi, int, -1, PIX), F(Match, last_sub, int, -BIG, BIG),
    F(Match, sub_pair, int8_t, 0, MAX_ROSTER), F(Match, sub_used, uint8_t, 0, 2), F(Match, sub_req, int8_t, 0, MAX_ROSTER),
    F(Match, seen, float, -BIG, BIG), F(Match, shot_seen, float, -BIG, BIG), F(Match, aim_seen, float, -BIG, BIG), F(Match, sub_manual, bool, 0, 1)};
static const Fld MOVE_F[] = {
    F(Move, team, int8_t, -1, 1), F(Move, pi, int8_t, -1, PIX), F(Move, to, float, -1000, 1000), F(Move, mv, uint8_t, 0, MV_COUNT - 1), F(Move, face, uint8_t, 0, 7)};
static const Fld BEAT_F[] = {
    F(Beat, kind, uint8_t, 0, BK_LAND), F(Beat, team, int8_t, -1, 1), F(Beat, pi, int8_t, -1, PIX), F(Beat, to, float, -1000, 1000),
    F(Beat, has_from, bool, 0, 1), F(Beat, from, float, -1000, 1000), F(Beat, dur, float, 0, 60), F(Beat, peak, float, -1000, 1000), F(Beat, wobble, float, -1000, 1000),
    F(Beat, txt, char, 0, 0), F(Beat, hl, uint8_t, 0, HL_DIG), F(Beat, hlp, float, -1000, 1000), F(Beat, nmoves, uint8_t, 0, 3),
    F(Beat, blk_team, int8_t, -1, 1), F(Beat, blk, int8_t, -1, PIX), F(Beat, nblk, uint8_t, 0, 3), F(Beat, shot, int8_t, -1, SH_PUSH), F(Beat, akind, int8_t, -1, AK_DUMP),
    F(Beat, decoy, int8_t, -1, PIX), F(Beat, fool, int8_t, -1, PIX), F(Beat, late, int8_t, -1, PIX), F(Beat, guess, int8_t, -1, 2),
    F(Beat, lean, int8_t, 0, LEAN_FRONT), F(Beat, duel, uint8_t, 0, 255), F(Beat, mv, uint8_t, 0, MV_COUNT - 1), F(Beat, face, uint8_t, 0, 7)};
static const Fld RALLY_F[] = {
    F(Rally, lineup, int, 0, PIX), F(Rally, server, int, 0, PIX), F(Rally, serving, int, 0, 1), F(Rally, serve_style, int, 0, SV_UNDER), F(Rally, routine, int, 0, 255),
    F(Rally, serve_pos, float, -1000, 1000), F(Rally, serve_contact, float, -1000, 1000), F(Rally, winner, int, 0, 1), F(Rally, exchanges, int, 0, BIG),
    F(Rally, summary, char, 0, 0), F(Rally, nbeats, int, 1, MAX_BEATS)};
static const Fld EVENT_F[] = {
    F(Event, type, uint8_t, 0, EV_ORDER), F(Event, team, int8_t, 0, 1), F(Event, p_out, int8_t, -1, PIX), F(Event, p_in, int8_t, -1, PIX), F(Event, text, char, 0, 0)};
static const Fld CARD_F[] = {
    F(Card, id, uint8_t, 0, O_COUNT - 1), F(Card, pi, int8_t, -1, PIX), F(Card, habit, int8_t, -1, H_COUNT - 1), F(Card, dur, int, 0, 1000),
    F(Card, title, char, 0, 0), F(Card, desc, char, 0, 0), F(Card, risk, char, 0, 0)};
static const Fld DEC_F[] = {F(Decision, timeout, bool, 0, 1), F(Decision, title, char, 0, 0), F(Decision, ncards, int, 1, 3)};
// 손님이 보내는 작전판 한 장: 바뀐 칸만이 아니라 늘 통째로 (빠뜨리거나 순서가 꼬일 일이 없다)
typedef struct {
    int plan_zone, plan_pi, focus; bool focus_manual, block_commit, sub_manual;
    float serve_risk, tempo, ace_reliance;
    uint8_t defense, receive, route, cover, course, tips, versus, rough, aim, watch, ctr_pi, ctr_h;
    int8_t req[2]; bool req_new;                                  // 지금 교체: 새로 부탁했을 때만
    SubPlan plan[SK_COUNT];
} Sheet;
static const Fld SHEET_F[] = {
    F(Sheet, plan_zone, int, -1, Z_COUNT - 1), F(Sheet, plan_pi, int, -1, PIX), F(Sheet, focus, int, -1, PIX), F(Sheet, focus_manual, bool, 0, 1),
    F(Sheet, block_commit, bool, 0, 1), F(Sheet, sub_manual, bool, 0, 1), F(Sheet, serve_risk, float, 0, 1), F(Sheet, tempo, float, 0, 1), F(Sheet, ace_reliance, float, 0, 1),
    F(Sheet, defense, uint8_t, 0, DEF_COUNT - 1), F(Sheet, receive, uint8_t, 0, RCV_COUNT - 1), F(Sheet, route, uint8_t, 0, ROUTE_COUNT - 1),
    F(Sheet, cover, uint8_t, 0, COVER_COUNT - 1), F(Sheet, course, uint8_t, 0, CRS_COUNT - 1), F(Sheet, tips, uint8_t, 0, TIP_COUNT - 1),
    F(Sheet, versus, uint8_t, 0, BVS_COUNT - 1), F(Sheet, rough, uint8_t, 0, ROUGH_COUNT - 1), F(Sheet, aim, uint8_t, 0, MAX_ROSTER),
    F(Sheet, watch, uint8_t, 0, MAX_ROSTER), F(Sheet, ctr_pi, uint8_t, 0, MAX_ROSTER), F(Sheet, ctr_h, uint8_t, 0, H_COUNT - 1),
    F(Sheet, req, int8_t, 0, MAX_ROSTER), F(Sheet, req_new, bool, 0, 1)};
#define TAB(t) t, (int)(sizeof(t) / sizeof(t[0]))

// ─────────────────────────────── 쓰기·읽기 (작은 쪽부터, 기기마다 같게)
#ifdef SPIKE_HOST
#define MSG_MAX 65536
#else
#define MSG_MAX 16384      // 재 본 가장 큰 메시지는 9.6KB (net-check). DS 는 메모리가 작다
#endif
typedef struct { uint8_t *b; int n, cap; bool bad; } Buf;
static void put(Buf *b, uint32_t v, int size) {
    if (b->n + size > b->cap) { b->bad = true; return; }
    for (int i = 0; i < size; i++) b->b[b->n++] = (uint8_t)(v >> (8 * i));
}
static uint32_t get(Buf *b, int size) {
    uint32_t v = 0;
    if (b->bad || b->n + size > b->cap) { b->bad = true; return 0; }
    for (int i = 0; i < size; i++) v |= (uint32_t)b->b[b->n++] << (8 * i);
    return v;
}
static int geti(Buf *b, int size, int lo, int hi) {
    int v = (int)get(b, size);
    if (v < lo || v > hi) { b->bad = true; return lo; }
    return v;
}
static bool utf8_ok(const uint8_t *s, int n) {
    for (int i = 0; i < n;) {
        int k = s[i] < 0x80 ? 1 : (s[i] >> 5) == 6 ? 2 : (s[i] >> 4) == 14 ? 3 : (s[i] >> 3) == 30 ? 4 : 0;
        if (!k || i + k > n || (k == 1 && s[i] < 32)) return false;
        for (int j = 1; j < k; j++) if ((s[i + j] & 0xc0) != 0x80) return false;
        i += k;
    }
    return true;
}
static int whole(const char *s, int cap) {      // 긴 문구는 버퍼 끝에서 한글 한 글자 중간이 잘려 있을 수 있다: 온전한 글자까지만
    int n = (int)strnlen(s, (size_t)cap), k = n;
    while (k > 0 && ((uint8_t)s[k - 1] & 0xc0) == 0x80) k--;
    if (k > 0 && !utf8_ok((const uint8_t *)s + k - 1, n - k + 1)) n = k - 1;
    return n;
}
static void put_t(Buf *b, const void *s, const Fld *f, int nf) {
    for (; nf--; f++) {
        const uint8_t *p = (const uint8_t *)s + f->off;
        if (f->type == T_char) { int len = whole((const char *)p, f->n - 1); put(b, (uint32_t)len, 1); for (int i = 0; i < len; i++) put(b, p[i], 1); continue; }
        for (int i = 0; i < f->n; i++, p += T_SIZE[f->type]) {
            uint32_t v = 0;
            if (T_SIZE[f->type] == 1) v = *p;
            else if (T_SIZE[f->type] == 2) { uint16_t h; memcpy(&h, p, 2); v = h; }
            else memcpy(&v, p, 4);
            put(b, v, T_SIZE[f->type]);
        }
    }
}
static void get_t(Buf *b, void *s, const Fld *f, int nf) {
    for (; nf-- && !b->bad; f++) {
        uint8_t *p = (uint8_t *)s + f->off;
        if (f->type == T_char) {
            int len = (int)get(b, 1);
            if (b->bad || len >= f->n || b->n + len > b->cap || !utf8_ok(b->b + b->n, len)) { b->bad = true; return; }
            memset(p, 0, f->n); memcpy(p, b->b + b->n, (size_t)len); b->n += len;
            continue;
        }
        for (int i = 0; i < f->n; i++, p += T_SIZE[f->type]) {
            uint32_t v = get(b, T_SIZE[f->type]);
            if (b->bad) return;
            if (f->type == T_float) {
                float x; memcpy(&x, &v, 4);
                if (!isfinite(x) || x < f->lo || x > f->hi) { NET_WHY(f, x); b->bad = true; return; }
            } else if (f->type != T_uint32_t) {
                int x = f->type == T_int8_t ? (int8_t)v : (int)v;
                if (x < f->lo || x > f->hi) { NET_WHY(f, x); b->bad = true; return; }
            }
            if (T_SIZE[f->type] == 1) *p = (uint8_t)v;
            else if (T_SIZE[f->type] == 2) { uint16_t h = (uint16_t)v; memcpy(p, &h, 2); }
            else memcpy(p, &v, 4);
        }
    }
}

static void put_match(Buf *b, const Match *m) {
    put(b, (uint32_t)match_swap, 1);
    put_t(b, m, TAB(MATCH_F));
    for (int t = 0; t < 2; t++) {
        put_t(b, &m->teams[t], TAB(TEAM_F));
        put_t(b, &m->teams[t].coach, TAB(COACH_F));
        for (int i = 0; i < m->teams[t].n; i++) put_t(b, &m->teams[t].roster[i], TAB(PLAYER_F));
        for (int k = 0; k < O_COUNT; k++) put_t(b, &m->orders[t][k], TAB(ORDER_F));
        for (int k = 0; k < SK_COUNT; k++) put_t(b, &m->sub_plan[t][k], TAB(PLAN_F));
    }
}
static bool distinct(const int *a, int n, int limit) {
    uint32_t seen = 0;
    for (int i = 0; i < n; i++) { if (a[i] < 0 || a[i] >= limit || (seen >> a[i] & 1)) return false; seen |= 1u << a[i]; }
    return true;
}
// 이름 같은 글자는 두 기기에 이미 있으니 보내지 않는다: 지금 m 위에 덮어쓴다. 하나라도 이상하면 m 을 건드리지 않는다
static void get_match(Buf *b, Match *m) {
    static Match x;
    x = *m;
    int sw = geti(b, 1, 0, 1);
    get_t(b, &x, TAB(MATCH_F));
    for (int t = 0; t < 2 && !b->bad; t++) {
        Team *tm = &x.teams[t];
        const int n = tm->n;
        get_t(b, tm, TAB(TEAM_F));
        if (tm->n != n || tm->libero >= n || !distinct(tm->starters, 6, n)) b->bad = true;       // 명단 크기는 바뀌지 않는다
        get_t(b, &tm->coach, TAB(COACH_F));
        if (tm->coach.watch > x.teams[1 - t].n || tm->coach.ctr_pi > x.teams[1 - t].n || tm->coach.hold > n || tm->coach.aim > x.teams[1 - t].n || tm->coach.focus >= x.teams[1 - t].n) b->bad = true;
        for (int i = 0; i < n && !b->bad; i++) get_t(b, &tm->roster[i], TAB(PLAYER_F));
        for (int k = 0; k < O_COUNT; k++) get_t(b, &x.orders[t][k], TAB(ORDER_F));
        for (int k = 0; k < SK_COUNT; k++) {
            get_t(b, &x.sub_plan[t][k], TAB(PLAN_F));
            if (x.sub_plan[t][k].out >= n || x.sub_plan[t][k].in >= n) b->bad = true;
        }
        if (!distinct(x.lineup[t], 6, n) || x.plan_pi[t] >= x.teams[1 - t].n || x.sub_req[t][0] > n || x.sub_req[t][1] > n) b->bad = true;
    }
    if (b->bad) return;
    x.cur = NULL; x.nevents = 0;
    *m = x; match_swap = sw;
}
static void put_rally(Buf *b, const Rally *r) {
    put_t(b, r, TAB(RALLY_F));
    for (int i = 0; i < r->nbeats; i++) {
        put_t(b, &r->beats[i], TAB(BEAT_F));
        for (int k = 0; k < r->beats[i].nmoves; k++) put_t(b, &r->beats[i].moves[k], TAB(MOVE_F));
    }
}
static void get_rally(Buf *b, const Match *m, Rally *r) {
    static Rally x;
    memset(&x, 0, sizeof(x));
    get_t(b, &x, TAB(RALLY_F));
    for (int t = 0; t < 2 && !b->bad; t++) if (!distinct(x.lineup[t] + 1, 6, m->teams[t].n)) b->bad = true;
    for (int i = 0; i < x.nbeats && !b->bad; i++) {
        Beat *q = &x.beats[i];
        get_t(b, q, TAB(BEAT_F));
        if (q->team >= 0 && q->pi >= m->teams[q->team].n) b->bad = true;
        for (int k = 0; k < q->nmoves && !b->bad; k++) get_t(b, &q->moves[k], TAB(MOVE_F));
    }
    if (b->bad) return;
    *r = x;
}
static const char *const CAT[] = {"공격", "수비", "서브", "멘탈"};
static void put_decision(Buf *b, const Decision *d) {
    put_t(b, d, TAB(DEC_F));
    for (int i = 0; i < d->ncards; i++) {
        int c = 0;
        while (c < 3 && strcmp(CAT[c], d->cards[i].cat)) c++;
        put(b, (uint32_t)c, 1); put_t(b, &d->cards[i], TAB(CARD_F));
    }
}
static void get_decision(Buf *b, Decision *d) {
    memset(d, 0, sizeof(*d));
    get_t(b, d, TAB(DEC_F));
    for (int i = 0; i < d->ncards && !b->bad; i++) { d->cards[i].cat = CAT[geti(b, 1, 0, 3)]; get_t(b, &d->cards[i], TAB(CARD_F)); }
}

// ─────────────────────────────── 작전판
static int8_t req_sent[2];
static void sheet_from(const Match *m, int t, Sheet *s) {
    const Coach *c = &m->teams[t].coach;
    memset(s, 0, sizeof(*s));
    s->plan_zone = m->plan_zone[t]; s->plan_pi = m->plan_pi[t]; s->focus_manual = c->focus_manual; s->focus = c->focus_manual ? c->focus : -1;
    s->block_commit = c->block_commit; s->sub_manual = m->sub_manual[t];
    s->serve_risk = c->serve_risk; s->tempo = c->tempo; s->ace_reliance = c->ace_reliance;
    s->defense = c->defense; s->receive = c->receive; s->route = c->route; s->cover = c->cover;
    s->course = c->course; s->tips = c->tips; s->versus = c->versus; s->rough = c->rough; s->aim = c->aim;
    s->watch = c->watch_manual ? c->watch : 0; s->ctr_pi = c->ctr_pi; s->ctr_h = c->ctr_h;
    memcpy(s->plan, m->sub_plan[t], sizeof(s->plan));
}
static void sheet_to(Match *m, int t, const Sheet *s) {
    Coach *c = &m->teams[t].coach;
    m->plan_zone[t] = s->plan_zone; m->plan_pi[t] = s->plan_pi;
    if (s->focus_manual) c->focus = s->focus; else if (c->focus_manual) c->focus = -1;
    c->focus_manual = s->focus_manual; c->block_commit = s->block_commit; m->sub_manual[t] = s->sub_manual;
    c->serve_risk = s->serve_risk; c->tempo = s->tempo; c->ace_reliance = s->ace_reliance;
    c->defense = s->defense; c->receive = s->receive; c->route = s->route; c->cover = s->cover;
    c->course = s->course; c->tips = s->tips; c->versus = s->versus; c->rough = s->rough; c->aim = s->aim;
    if (s->watch) c->watch = s->watch;                   // 0 이면 코치가 고른다
    c->watch_manual = s->watch != 0;
    if (!s->ctr_pi || coach_knows(c, s->ctr_pi - 1, s->ctr_h)) coach_counter(c, s->ctr_pi - 1, s->ctr_h);      // 간파한 버릇에만 대비할 수 있다
    for (int k = SK_SERVE; k < SK_COUNT; k++) {      // 들어가 있는 예약은 엔진이 돌려보낼 때까지 그대로 둔다
        SubPlan *p = &m->sub_plan[t][k]; const SubPlan *q = &s->plan[k];
        if (p->active || (p->on == q->on && p->out == q->out && p->in == q->in && p->from == q->from)) continue;
        *p = (SubPlan){.out = q->out, .in = q->in, .from = q->from, .on = q->on};
    }
    if (s->req_new) { m->sub_req[t][0] = s->req[0]; m->sub_req[t][1] = s->req[1]; }
}
static void put_sheet(Buf *b, const Sheet *s) { put_t(b, s, TAB(SHEET_F)); for (int k = 0; k < SK_COUNT; k++) put_t(b, &s->plan[k], TAB(PLAN_F)); }
static void get_sheet(Buf *b, const Match *m, int t, Sheet *s) {
    memset(s, 0, sizeof(*s));
    get_t(b, s, TAB(SHEET_F));
    for (int k = 0; k < SK_COUNT; k++) { get_t(b, &s->plan[k], TAB(PLAN_F)); if (s->plan[k].out >= m->teams[t].n || s->plan[k].in >= m->teams[t].n) b->bad = true; }
    const int o = m->teams[1 - t].n;
    if (s->plan_pi >= o || s->focus >= o || s->aim > o || s->watch > o || s->ctr_pi > o || (s->focus_manual && s->focus < 0) || s->req[0] > m->teams[t].n || s->req[1] > m->teams[t].n) b->bad = true;
}

// ─────────────────────────────── 메시지와 순서
static int skip_no = -1;      // 득점한 상대가 하이라이트를 넘긴 랠리
enum { MS_HELLO = 1, MS_START, MS_RALLY, MS_POINT, MS_READY, MS_CARD, MS_SHEET, MS_BYE, MS_SKIP };
#define NET_MAGIC 0x324B5053u      // "SPK2"
static int state, my_team, host_team, guest_team, nroom;
static bool is_host;
static NetRoom room[NET_ROOMS];
static const char *err;
static int room_code; static bool calling;
static uint8_t in_rally[MSG_MAX], in_point[MSG_MAX], tx[MSG_MAX];
static int n_rally, n_point;
static int guest_ready;                      // 손님이 다 본 랠리 번호 (-1: 아직)
static Decision guest_dec; static bool guest_dec_on;

// 온라인 규격 번호: 게임 버전과 따로 간다 (2026-12-27 사용자 "네트웍 호환성이랑 ui는 별도니깐").
// 화면·소리·그림만 바뀐 새 버전은 그대로 두어 옛 버전과도 붙는다. 주고받는 약속이나 팀·선수 자료가 바뀌었을 때만 올린다
// (net-check 가 알려 준다). v0.6.0~v0.6.6 은 모두 "v0.6.0" 이었고, 팀별 대형과 파스프링스 전용 수비로 "v0.6.7" 이 됐다: 그 앞 판과는 못 붙는다
#define NET_VERSION "v0.6.7"
uint32_t net_tag(void) {      // 규격 번호와 표를 함께 섞는다: 엔진에 칸이 늘면 저절로 달라진다
    static const struct { const Fld *f; int n; } ALL[] = {{TAB(PLAYER_F)}, {TAB(COACH_F)}, {TAB(TEAM_F)}, {TAB(ORDER_F)}, {TAB(PLAN_F)}, {TAB(MATCH_F)}, {TAB(MOVE_F)}, {TAB(BEAT_F)}, {TAB(RALLY_F)},
                                                          {TAB(EVENT_F)}, {TAB(CARD_F)}, {TAB(DEC_F)}, {TAB(SHEET_F)}};
    uint32_t h = 2166136261u;
#define MIX(v) h = (h ^ (uint32_t)(v)) * 16777619u
    for (const char *s = NET_VERSION; *s; s++) MIX((uint8_t)*s);
    for (unsigned i = 0; i < sizeof(ALL) / sizeof(ALL[0]); i++) for (int k = 0; k < ALL[i].n; k++) { MIX(ALL[i].f[k].type); MIX(ALL[i].f[k].n); MIX(ALL[i].f[k].lo); MIX(ALL[i].f[k].hi); }
#undef MIX
    return h & 0x7fffffffu;
}
static Buf out(int type) { Buf b = {tx, 0, MSG_MAX, false}; put(&b, (uint32_t)type, 1); return b; }
static void send(Buf *b) { if (!b->bad) plat_net_send(b->b, b->n); }
static void send_n(int type, int no) { Buf b = out(type); put(&b, (uint32_t)no, 4); send(&b); }

static void reset(int st) { state = st; n_rally = n_point = 0; guest_ready = skip_no = -1; guest_dec_on = false; memset(req_sent, 0, sizeof(req_sent)); }
static void fail(const char *why) { err = why; reset(NS_OFF); plat_net_cmd(NM_OFF, 0); }
void net_open_host(int team) { err = NULL; is_host = true; my_team = host_team = team; room_code = 0; reset(NS_WAIT); plat_net_cmd(NM_HOST, team); }
void net_open_search(void) { err = NULL; is_host = false; nroom = 0; reset(NS_SEARCH); plat_net_cmd(NM_SEARCH, 0); }
void net_join(int k, int team) { if (k < 0 || k >= nroom) return; is_host = false; my_team = guest_team = team; calling = false; reset(NS_JOIN); plat_net_cmd(NM_JOIN, k); }
void net_join_code(int code, int team) { is_host = false; my_team = guest_team = team; calling = false; reset(NS_JOIN); plat_net_cmd(NM_CODE, code | team << 20); }
int net_room_code(void) { return room_code; }
bool net_calling(void) { return state == NS_JOIN && calling; }
void net_code(int c) {
    if (state == NS_WAIT) room_code = c;
    else if (state == NS_JOIN) {
        if (c >= 0) calling = true;
        else fail(c == NC_SAME ? "상대와 같은 팀이다 · 다른 팀을 고르세요" : c == NC_VER ? "게임 버전이 서로 다르다" : c == NC_DOWN ? "중계 서버에 닿지 않는다" : "그런 코드의 방이 없다");
    }
}
void net_close(void) {
    if (state == NS_OFF) return;
    if (state >= NS_HELLO) { Buf b = out(MS_BYE); send(&b); }
    reset(NS_OFF); plat_net_cmd(NM_OFF, 0);
}
void net_found(const NetRoom *r, int n) { nroom = n < 0 ? 0 : n > NET_ROOMS ? NET_ROOMS : n; memcpy(room, r, sizeof(NetRoom) * (size_t)nroom); }
const NetRoom *net_rooms(int *n) { *n = nroom; return room; }
int net_state(void) { return state; }
// ─────────────────────────────── 새 버전 안내
static int latest;
int net_version_code(const char *s) {      // 번호마다 세 자리까지. 바깥에서 온 글자라 꼴이 다르면 버린다
    int v[3];
    if (*s == 'v') s++;
    for (int i = 0; i < 3; i++) {
        int n = 0, x = 0;
        while (*s >= '0' && *s <= '9' && n < 4) { x = x * 10 + (*s++ - '0'); n++; }
        if (!n || n > 3 || (i < 2 && *s++ != '.')) return 0;
        v[i] = x;
    }
    return *s && *s != '\n' && *s != '\r' ? 0 : v[0] * 1000000 + v[1] * 1000 + v[2];
}
void net_latest(int code) { latest = code > 0 && code <= 999999999 ? code : 0; }
const char *net_new_version(void) {
    static char b[16];
    if (latest <= net_version_code(GAME_VERSION)) return NULL;
    snprintf(b, sizeof(b), "v%d.%d.%d", latest / 1000000 % 1000, latest / 1000 % 1000, latest % 1000);
    return b;
}
const char *net_error(void) { const char *e = err; err = NULL; return e; }
void net_teams(int *h, int *g) { *h = host_team; *g = guest_team; }
void net_begin(void) { state = NS_PLAY; }
bool net_host_side(void) { return is_host; }
bool net_on(void) { return state == NS_PLAY; }
bool net_host(void) { return state == NS_PLAY && is_host; }
bool net_guest(void) { return state == NS_PLAY && !is_host; }
void net_link(bool up) {
    if (up && (state == NS_WAIT || state == NS_JOIN)) {
        reset(NS_HELLO);
        Buf b = out(MS_HELLO); put(&b, NET_MAGIC, 4); put(&b, net_tag(), 4); put(&b, (uint32_t)my_team, 1); send(&b);
    } else if (!up && state != NS_OFF && state != NS_SEARCH) fail(state == NS_JOIN ? "방에 들어가지 못했다" : "상대와 연결이 끊겼다");
}

static void handle(uint8_t *p, int len) {
    Buf b = {p, 0, len, false};
    int type = (int)get(&b, 1);
    if (type == MS_BYE) { fail("상대가 나갔다"); return; }
    if (type == MS_HELLO && state == NS_HELLO) {
        if (get(&b, 4) != NET_MAGIC || get(&b, 4) != net_tag()) { fail("게임 버전이 서로 다르다"); return; }
        int t = geti(&b, 1, 0, 7);
        if (b.bad) { fail("알 수 없는 상대다"); return; }
        if (t == my_team) { fail("상대와 같은 팀이다"); return; }
        if (is_host) { guest_team = t; Buf o = out(MS_START); put(&o, (uint32_t)host_team, 1); put(&o, (uint32_t)guest_team, 1); send(&o); state = NS_READY; }
        else host_team = t;
        return;
    }
    if (type == MS_START && !is_host && state == NS_HELLO) {
        if (geti(&b, 1, 0, 7) != host_team || geti(&b, 1, 0, 7) != my_team || b.bad) fail("알 수 없는 상대다");
        else state = NS_READY;
        return;
    }
    if (type == MS_RALLY && !is_host && state >= NS_READY) { memcpy(in_rally, p, (size_t)len); n_rally = len; return; }
    if (type == MS_POINT && !is_host && state >= NS_READY) { memcpy(in_point, p, (size_t)len); n_point = len; return; }
    if (type == MS_SKIP && state == NS_PLAY) { int no = geti(&b, 4, 0, BIG); if (b.bad) fail("상대가 보낸 자료가 이상하다"); else skip_no = no; return; }
    if (is_host && state == NS_PLAY) {
        if (type == MS_READY) { int no = geti(&b, 4, 0, BIG); if (!b.bad) guest_ready = no; }
        else if (type == MS_CARD) {
            int k = geti(&b, 4, 0, 2);
            if (!b.bad && guest_dec_on && k < guest_dec.ncards) match_apply_order(&M, 1, &guest_dec.cards[k]);
            guest_dec_on = false;
        } else if (type == MS_SHEET) { Sheet s; get_sheet(&b, &M, 1, &s); if (!b.bad) sheet_to(&M, 1, &s); }
        else b.bad = true;
        if (b.bad) fail("상대가 보낸 자료가 이상하다");
        return;
    }
    if (state >= NS_HELLO && !(is_host && state == NS_READY)) fail("상대가 보낸 자료가 이상하다");
}
void net_tick(void) {
    static uint8_t rx[MSG_MAX];
    int n;
    // 경기를 열기 전에 온 손님 메시지는 없다 (손님은 랠리를 받은 뒤에야 말한다)
    while (state != NS_OFF && (n = plat_net_recv(rx, sizeof(rx))) > 0) handle(rx, n);
}

void net_send_rally(const Match *m, const Rally *r) {
    guest_ready = -1;
    Buf b = out(MS_RALLY); put_match(&b, m); put_rally(&b, r); send(&b);
}
bool net_rally_here(void) { return n_rally > 0; }
bool net_take_rally(Match *m, Rally *r) {
    static Match x; static Rally q;
    Buf b = {in_rally, 1, n_rally, false};
    if (!n_rally) return false;
    n_rally = 0;
    Sheet s; sheet_from(m, 1, &s);
    x = *m;
    get_match(&b, &x); if (!b.bad) get_rally(&b, &x, &q);
    if (b.bad || b.n != b.cap) { fail("상대가 보낸 자료가 이상하다"); return false; }
    *m = x; *r = q;
    if (r->nbeats && state == NS_PLAY && m->rally_no > 1) sheet_to(m, 1, &s);      // 보내는 사이 고친 내 작전판은 내 것이 맞다
    return true;
}
void net_send_point(const Match *m, const Event *ev, int n, int host_busy, const Decision *d) {
    guest_dec_on = d != NULL;
    if (d) guest_dec = *d;
    Buf b = out(MS_POINT); put(&b, (uint32_t)m->rally_no, 4); put_match(&b, m);
    put(&b, (uint32_t)host_busy, 1); put(&b, (uint32_t)n, 1);
    for (int i = 0; i < n; i++) put_t(&b, &ev[i], TAB(EVENT_F));
    put(&b, d != NULL, 1); if (d) put_decision(&b, d);
    send(&b);
}
bool net_take_point(Match *m, Event *ev, int *n, int *host_busy, bool *has_dec, Decision *dec) {
    static Match x;
    if (!n_point) return false;
    Buf b = {in_point, 1, n_point, false};
    n_point = 0;
    Sheet s; sheet_from(m, 1, &s);
    x = *m;
    if (geti(&b, 4, 0, BIG) != m->rally_no) b.bad = true;
    get_match(&b, &x);
    *host_busy = geti(&b, 1, 0, 2); *n = geti(&b, 1, 0, 16);
    for (int i = 0; i < *n && !b.bad; i++) { memset(&ev[i], 0, sizeof(Event)); get_t(&b, &ev[i], TAB(EVENT_F)); }
    *has_dec = geti(&b, 1, 0, 1); if (*has_dec) get_decision(&b, dec);
    if (b.bad || b.n != b.cap) { fail("상대가 보낸 자료가 이상하다"); return false; }
    *m = x; sheet_to(m, 1, &s);
    return true;
}
void net_skip(const Match *m) { if (net_on()) send_n(MS_SKIP, m->rally_no); }
bool net_skipped(const Match *m) { return net_on() && skip_no == m->rally_no; }
void net_ready(const Match *m) { if (net_guest()) send_n(MS_READY, m->rally_no); }
bool net_go(const Match *m) { return !net_on() || (is_host ? guest_ready == m->rally_no && !guest_dec_on : net_rally_here()); }
void net_card(const Match *m, int k) { (void)m; if (net_guest()) send_n(MS_CARD, k); }
void net_sheet(Match *m) {
    if (!net_guest()) return;
    Sheet s; sheet_from(m, 1, &s);
    s.req_new = m->sub_req[1][0] && memcmp(req_sent, m->sub_req[1], 2);
    if (s.req_new) { memcpy(s.req, m->sub_req[1], 2); }
    memcpy(req_sent, m->sub_req[1], 2);
    Buf b = out(MS_SHEET); put_sheet(&b, &s); send(&b);
}
#endif
