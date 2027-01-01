// 팀별 대형과 파스프링스의 수비 (docs/ENGINE_SPEC.md E4~E6)
//  ① 일곱 상대의 (수비 대형, 서브 받는 인원)이 모두 다르다  ② 받는 인원이 정한 대로 나온다
//  ③ 파스프링스는 먼저 찍고 뜨지 않고, 코스를 다른 어느 팀보다 자주 찍고 잘 맞히고, 서브로 상대 에이스를 더 자주 노리고, 그 서브를 받은 에이스는 첫 공격을 덜 한다  ④ 사람이 맡은 팀은 저절로 에이스 서브를 하지 않는다
// 대형의 장단점 (E8~E12): 파일 아래쪽 form_rules()
//  ⑤ E8 방금 받은 선수에게 간 토스는 그 선수가 올 시간만큼 떠 있다  ⑥ E9 대형마다 잘 막는 공과 뚫리는 공이 다르다  ⑦ E10 적게 받으면 빠른 공격이 늘고 에이스를 더 먹는다
//  ⑧ E11 어느 대형도 그냥 세지 않다  ⑨ E12 사이로 서브에는 값이 있고, 상대 감독은 셋이 받는 상대에게만 쓰며, 그 칸이 세트·경기를 넘기지 않는다
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "engine.h"
static int form_rules(void);
static const int OPP[7] = {OPP_HANBIT, OPP_HAEGANG, OPP_PNK2, OPP_STEEL, OPP_GRN, OPP_PRO, OPP_PAS};
static const char *NM[7] = {"한빛대", "해강전자", "2군", "스틸윙즈", "그린웨이브", "핑크스톰", "파스프링스"}, *DF[] = {"뒤를 넓게", "공격 쪽으로", "한 명 앞으로"};
static Match m; static Rally r; static Event ev[16];
// 리부트와 g 경기: 상대가 코스를 찍어 맞힌 비율, 상대 서브를 우리 에이스가 받은 비율. human = 서브하는 쪽을 사람이 맡았다고 친다
static double g_guess, g_first;      // 코스를 찍은 비율 / 서브를 받은 우리 에이스가 그 랠리의 첫 공격을 한 비율
static void play(const Team *us, const Team *op, int games, bool human, double *hit, double *ace) {
    long rd = 0, wr = 0, sv = 0, on = 0, at = 0, got = 0, first = 0;
    for (int g = 0; g < games; g++) {
        match_init_teams(&m, us, op, 4200u + (unsigned)g * 977u); m.human_mask = human ? 2 : 0;
        while (!m.finished) {
            match_sim_rally(&m, &r);
            for (int b = 0; b < r.nbeats; b++) { const Beat *x = &r.beats[b]; if (x->kind != BK_ATTACK || x->team != 0 || x->akind == AK_QUICK || x->akind == AK_DUMP) continue; at++; rd += !!(x->duel & DUEL_DEF_READ); wr += !!(x->duel & DUEL_DEF_WRONG); }
            if (r.serving == 1 && r.nbeats > 1 && r.beats[1].kind == BK_PASS && r.beats[1].team == 0) {
                const Player *p = &m.teams[0].roster[r.beats[1].pi]; int best = 0;
                for (int k = 1; k <= 6; k++) { const Player *q = &m.teams[0].roster[r.lineup[0][k]]; if (q->pos == POS_OH && q->a[A_SPIKE] > best) best = q->a[A_SPIKE]; }
                sv++; bool mine = p->pos == POS_OH && p->a[A_SPIKE] == best; on += mine;
                if (mine) for (int b = 2; b < r.nbeats; b++) if (r.beats[b].kind == BK_ATTACK) { if (r.beats[b].team == 0) { got++; first += r.beats[b].pi == r.beats[1].pi; } break; }
            }
            PointInfo p = match_apply_point(&m, r.winner); if (!p.set_end && !human) match_coach_decisions(&m, ev, 16);
        }
    }
    *hit = 100.0 * rd / (rd + wr); *ace = 100.0 * on / sv; g_guess = 100.0 * (rd + wr) / at; g_first = 100.0 * first / (got ? got : 1);
}
int main(void) {
    static Team us, t[7]; int bad = 0; double hit[7], ace[7], gs[7], fa[7], top = 0, topa = 0, topg = 0, h2, a2; build_story_team(&us);
    for (int i = 0; i < 7; i++) {
        build_story_opp(&t[i], OPP[i]); const Coach *c = &t[i].coach;
        for (int j = 0; j < i; j++) if (t[j].coach.defense == c->defense && t[j].coach.receive == c->receive) { printf("실패: %s 와 %s 의 대형이 같다\n", NM[i], NM[j]); bad++; }
        match_init_teams(&m, &us, &t[i], 5); match_court_of(&m, 1, m.court[1]);
        int n = 0; for (int k = 1; k <= 6; k++) { V2 s = match_receive_spot(&m, 1, m.court[1][k]); n += s.x > 4.0f && s.x < 7.5f; }
        if (n != 3 + c->receive) { printf("실패: %s 서브 받는 자리에 %d명 (정한 것은 %d명)\n", NM[i], n, 3 + c->receive); bad++; }
        // 규격 N8 (엔진 쪽): 상대 공격 순간 후위 수비는 블록 바로 뒤(네트 2.6m)보다 앞에 서지 않는다. 어느 대형이든, 어느 코스를 찍고 기울든, 토스가 길든 짧든.
        // 그보다 앞은 블로커가 뜨고 내려오는 자리라 화면이 세울 수 없다 (엔진이 본 자리와 화면이 선 자리가 1.9m 어긋났다)
        {   const int keep = m.teams[1].coach.defense; float front = 99;
            for (int d = 0; d < DEF_COUNT; d++) for (int lean = LEAN_NONE; lean <= LEAN_FRONT; lean++) for (int a = 0; a <= 11; a++) for (int mt = 0; mt < 4; mt++) for (int k = 1; k <= 6; k += k == 1 ? 4 : 1) {
                m.teams[1].coach.defense = d;
                V2 at = match_defend(&m, 1, m.court[1][k], 1.2f + a * 0.6f, 0.3f + mt * 0.35f, lean);
                if (at.x < front) front = at.x;
            }
            m.teams[1].coach.defense = keep;
            if (front < 2.6f - 0.001f) { printf("실패: %s 후위 수비가 블로커 줄 안에 선다 (네트에서 %.2fm, 블록 바로 뒤는 2.6m)\n", NM[i], front); bad++; }
        }
        play(&us, &t[i], 200, false, &hit[i], &ace[i]); gs[i] = g_guess; fa[i] = g_first;
        printf("%s: %s·%d명, 코스 찍음 %.1f%% 맞힘 %.1f%%, 우리 에이스가 받은 서브 %.1f%%, 받은 에이스가 첫 공격 %.1f%%\n", NM[i], DF[c->defense], 3 + c->receive, gs[i], hit[i], ace[i], fa[i]);
        if (i < 6 && hit[i] > top) top = hit[i]; if (i < 6 && ace[i] > topa) topa = ace[i]; if (i < 6 && gs[i] > topg) topg = gs[i];
    }
    const Team *p = &t[6];
    if (p->coach.block_commit) { puts("실패: 파스프링스가 먼저 찍고 뜬다"); bad++; }
    for (int i = 0; i < p->n; i++) if (p->roster[i].pos == POS_MB && (p->roster[i].habits >> H_QUICK_JUMPER & 1)) { printf("실패: 파스프링스 %s 에게 '속공부터 뜬다' 버릇이 있다\n", p->roster[i].name); bad++; }
    if (hit[6] < top + 3) { printf("실패: 파스프링스의 코스 맞힘이 다른 팀보다 3%%p 넘게 높지 않다 (%.1f, 다른 팀 최고 %.1f)\n", hit[6], top); bad++; }
    if (ace[6] < topa + 5) { printf("실패: 파스프링스가 에이스에게 서브하는 비율이 다른 팀보다 5%%p 넘게 높지 않다 (%.1f, 다른 팀 최고 %.1f)\n", ace[6], topa); bad++; }
    if (gs[6] < topg + 3) { printf("실패: 파스프링스가 코스를 찍는 비율이 다른 팀보다 3%%p 넘게 높지 않다 (%.1f, 다른 팀 최고 %.1f)\n", gs[6], topg); bad++; }
    {   // 같은 팀에서 에이스 서브만 끈 것과 견준다 (다른 팀과 견주면 서브 세기가 달라 섞인다)
        static Team q; q = *p; q.coach.serve_ace = false; double h3, a3, on; play(&us, p, 800, false, &h3, &a3); on = g_first; play(&us, &q, 800, false, &h3, &a3);
        printf("받은 에이스가 첫 공격을 한 비율 (800경기): 에이스 서브를 켜면 %.1f%%, 끄면 %.1f%%\n", on, g_first);
        if (on > g_first - 1.5) {      // 차이는 2.4~3.1%p, 800경기의 흔들림은 ±0.4%p 안쪽
            printf("실패: 노린 서브를 받은 에이스가 첫 공격을 덜 하지 않는다 (%.1f, 끄면 %.1f)\n", on, g_first); bad++; }
    }
    play(&us, p, 200, true, &h2, &a2); printf("사람이 맡은 파스프링스: 우리 에이스가 받은 서브 %.1f%%\n", a2);
    if (a2 > ace[6] - 5) { puts("실패: 사람이 맡은 팀도 저절로 에이스에게 서브한다"); bad++; }
    bad += form_rules();
    return bad > 0;
}

// ── 대형의 장단점 (docs/ENGINE_SPEC.md E8~E12) ─────────────────────────────────────────────
// 같은 팀 둘을 붙여 한쪽 값만 바꾼다. 경기마다 자리를 바꾸고, 씨앗은 설정이 달라도 같다 (그날 컨디션이 같은 경기끼리 견준다).
// 문턱은 목표 값(docs/PLAN_v0.6.7.md 의 대형 효과 표)과 고치기 전 값의 사이에 둔다: 대형 값을 옛것으로 되돌리면 실패한다
enum { K_TIP, K_SOFT, K_POWER, K_CROSS, K_LINE, K_ALL, K_N };      // 페인트 / 페인트·연타 / 강타 / 크로스 강타 / 직선 강타 / 모든 공격
enum { ORD_AUTO, ORD_DEEP, ORD_KEEP, ORD_AI };                      // 공격 지시: 맡김 / 길게 (둘은 경기 내내 그대로) / 팀의 원래 지시에서 시작해 상대 감독이 고름 / 맡김에서 시작해 상대 감독이 고름
typedef struct { const Team *tm; int def, rcv, ord; bool seam; } Side;      // def·rcv 는 -1 이면 팀의 것 그대로
typedef struct {
    double win, pts;                       // 0번 쪽이 이긴 경기 % / 딴 랠리 %
    double kill[K_N];                      // 두 팀을 합친 공격 득점 % (종류마다)
    double ace, quick, fast;               // 두 팀을 합쳐: 서브 에이스 % / 서브를 받고 한 첫 공격이 속공 % / 빠른 오픈·빠른 라이트·시간차 %
    double serr[2], seam_on[2];            // 쪽마다: 서브 범실 % / "사이로"가 켜져 있던 랠리 %
} Out;
static long e8_n, e8_short, e8_cap, pz_bad;      // E8: 받은 선수가 때린 공격 / 그 가운데 토스가 모자란 것 / 가장 높은 토스로도 모자란 것 — E12: 세트가 끝났는데 남아 있던 상대 감독의 "사이로"
static bool killed(const Rally *q, int b) {
    const Beat *x = &q->beats[b], *n = b + 1 < q->nbeats ? &q->beats[b + 1] : NULL;
    if (n && (n->kind == BK_BLOCK || n->kind == BK_TOUCH || (n->kind == BK_DIG && n->team != x->team))) return false;
    return q->winner == x->team;
}
// E8: 방금 공을 받은 선수가 곧 때렸으면, 토스는 그 선수가 받은 자리에서 일어나 때리는 자리까지 올 시간만큼 떠 있어야 한다 (TOSS_HIGH 한도까지).
// 엔진은 토스가 흔들리기 전의 공격 자리로 셈하므로 흔들린 거리(1.84m 까지 = 0.25초)만큼 봐준다
static void e8_look(const Rally *q, int b) {
    if (b < 3) return;
    const Beat *x = &q->beats[b], *sb = x - 1, *fb = x - 2, *in = x - 3; float rise;
    if (x->akind == AK_DUMP || sb->kind != BK_SET || sb->team != x->team || (fb->kind != BK_PASS && fb->kind != BK_DIG) || fb->team != x->team || fb->pi != x->pi) return;
    if (fb->kind == BK_PASS) rise = in->to.y < 0.5f ? RISE_PASS_LOW : RISE_PASS;
    else rise = fb->mv == MV_DIVE || fb->mv == MV_RUNBACK ? RISE_DIG_DIVE : fb->mv == MV_RCV_LOW ? RISE_DIG_LOW : RISE_DIG;
    const float dx = sb->to.x - in->to.x, dz = sb->to.z - in->to.z, want = (sqrtf(dx * dx + dz * dz) / TOSS_RUN_SPEED + TOSS_RUN_START + rise - fb->dur) / TOSS_RUN_SHARE;
    e8_n++; if (sb->dur + 0.25f < (want < TOSS_HIGH ? want : TOSS_HIGH)) e8_short++; if (want > TOSS_HIGH + 0.25f) e8_cap++;
}
static void duel(Side a, Side b, int games, Out *o) {
    static Team t[2]; const Side sd[2] = {a, b};
    long win = 0, pts = 0, ral = 0, an[K_N] = {0}, ak[K_N] = {0}, srv[2] = {0}, err[2] = {0}, aces = 0, pass = 0, fq = 0, ff = 0, son[2] = {0};
    for (int g = 0; g < games; g++) {
        const int sw = g & 1;
        for (int k = 0; k < 2; k++) {
            t[k] = *sd[k].tm; Coach *c = &t[k].coach; if (sd[k].def >= 0) c->defense = sd[k].def; if (sd[k].rcv >= 0) c->receive = sd[k].rcv;
            if (sd[k].ord != ORD_KEEP) { c->course = sd[k].ord == ORD_DEEP ? CRS_DEEP : CRS_AUTO; c->tips = TIP_AUTO; }
        }
        match_init_teams(&m, &t[sw], &t[1 - sw], 1009u + (unsigned)g * 7919u);
        for (int k = 0; k < 2; k++) if (sd[k ^ sw].seam) m.plan_zone[k] = Z_SEAM;
        const Coach keep[2] = {m.teams[0].coach, m.teams[1].coach};
        while (!m.finished) {
            for (int k = 0; k < 2; k++) son[k ^ sw] += m.plan_zone[k] == Z_SEAM;
            match_sim_rally(&m, &r); ral++; pts += r.winner == sw;
            const int s = r.serving, rv = 1 - s; int first = -1;
            for (int i = 0; i < r.nbeats; i++) {
                const Beat *x = &r.beats[i]; if (x->kind != BK_ATTACK) continue;
                if (first < 0) first = i;
                e8_look(&r, i);
                if (x->akind == AK_DUMP) continue;
                const bool kl = killed(&r, i), pw = x->shot == SH_POWER;
                const int cls[5] = {x->shot == SH_TIP ? K_TIP : -1, x->shot == SH_TIP || x->shot == SH_ROLL ? K_SOFT : -1, pw ? K_POWER : -1,
                                    pw && strstr(x->txt, "크로스") ? K_CROSS : pw && strstr(x->txt, "직선") ? K_LINE : -1, K_ALL};      // 강타의 코스는 중계 문구로 가린다
                for (int c = 0; c < 5; c++) if (cls[c] >= 0) { an[cls[c]]++; ak[cls[c]] += kl; }
            }
            const bool got = r.nbeats > 1 && r.beats[1].kind == BK_PASS && r.beats[1].team == rv;
            srv[s ^ sw]++; err[s ^ sw] += !got && r.winner == rv; aces += !got && r.winner == s;
            if (got) {
                pass++;
                if (first >= 0 && r.beats[first].team == rv) {
                    const char *tx = first > 0 && r.beats[first - 1].kind == BK_SET ? r.beats[first - 1].txt : "";      // 토스 문구 끝에 세트플레이 이름이 온다
                    const int ak_ = r.beats[first].akind;
                    if (ak_ == AK_QUICK) fq++; else if (ak_ != AK_DUMP && ak_ != AK_PIPE && ak_ != AK_BACK && (strstr(tx, "빠른 ") || strstr(tx, "시간차"))) ff++;
                }
            }
            PointInfo p = match_apply_point(&m, r.winner);
            if (p.set_end) { for (int k = 0; k < 2; k++) if (!p.match_end && sd[k ^ sw].ord >= ORD_KEEP && m.plan_zone[k] >= 0) pz_bad++; }      // E12: 상대 감독이 켠 서브 구역은 다음 세트로 넘어가지 않는다 (경기가 끝났으면 새 경기가 지운다: 아래 stale)
            else match_coach_decisions(&m, ev, 16);
            for (int k = 0; k < 2; k++) if (sd[k ^ sw].ord < ORD_KEEP) {      // 지시를 못 박은 쪽: 상대 감독이 작전타임에 바꾼 것을 되돌린다
                Coach *c = &m.teams[k].coach; c->course = keep[k].course; c->tips = keep[k].tips; c->versus = keep[k].versus; c->aim = keep[k].aim; m.plan_zone[k] = sd[k ^ sw].seam ? Z_SEAM : -1;
            }
        }
        win += m.winner == sw;
    }
    o->win = 100.0 * win / games; o->pts = 100.0 * pts / ral; o->ace = 100.0 * aces / (srv[0] + srv[1]); o->quick = 100.0 * fq / pass; o->fast = 100.0 * ff / pass;
    for (int c = 0; c < K_N; c++) o->kill[c] = an[c] ? 100.0 * ak[c] / an[c] : 0;
    for (int k = 0; k < 2; k++) { o->serr[k] = 100.0 * err[k] / srv[k]; o->seam_on[k] = 100.0 * son[k] / ral; }
}
static int rbad;
static void need(bool ok, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
#include <stdarg.h>
static void need(bool ok, const char *fmt, ...) { if (ok) return; va_list ap; va_start(ap, fmt); fputs("실패: ", stdout); vprintf(fmt, ap); putchar('\n'); va_end(ap); rbad++; }
static int form_rules(void) {
    static Team pnk, grn, tt[8]; static Out o; static const char *RN[3] = {"3명", "4명", "5명"}, *TN[8] = {"리부트", "한빛대", "해강전자", "2군", "스틸윙즈", "그린웨이브", "핑크스톰", "파스프링스"};
    build_teams(&pnk, &grn); pnk.coach.course = CRS_AUTO; pnk.coach.tips = TIP_AUTO;
    {   static Team d; static const int O[8] = {0, OPP_HANBIT, OPP_HAEGANG, OPP_PNK2, OPP_STEEL, 0, 0, OPP_PAS};
        for (int k = 0; k < 8; k++) { if (k == 0) build_story_team(&tt[k]); else if (k == 5) build_teams(&d, &tt[k]); else if (k == 6) build_teams(&tt[k], &d); else build_story_opp(&tt[k], O[k]); } }

    // ── E9: 대형마다 잘 막는 공과 뚫리는 공이 다르다 (두 팀이 같은 대형, 지시는 맡김 / 길게)
    double k[3][K_N], dp[3];
    for (int d = 0; d < 3; d++) {
        duel((Side){&pnk, d, -1, ORD_AUTO, false}, (Side){&pnk, d, -1, ORD_AUTO, false}, 400, &o); memcpy(k[d], o.kill, sizeof(k[d]));
        duel((Side){&pnk, d, -1, ORD_DEEP, false}, (Side){&pnk, d, -1, ORD_DEEP, false}, 400, &o); dp[d] = o.kill[K_POWER];
        printf("E9 %s: 강타 %.1f (크로스 %.1f · 직선 %.1f), 페인트 %.1f, 페인트·연타 %.1f, 모든 공격 %.1f, '길게'일 때 강타 %.1f\n", DF[d], k[d][K_POWER], k[d][K_CROSS], k[d][K_LINE], k[d][K_TIP], k[d][K_SOFT], k[d][K_ALL], dp[d]);
    }
    need(k[0][K_TIP] >= k[1][K_TIP] + 15 && k[0][K_TIP] >= k[2][K_TIP] + 15, "E9 뒤를 넓게는 블록 뒤 페인트에 뚫려야 한다: 페인트 득점이 다른 두 대형보다 15%%p 넘게 높지 않다 (%.1f / %.1f / %.1f)", k[0][K_TIP], k[1][K_TIP], k[2][K_TIP]);
    need(k[0][K_POWER] <= k[1][K_POWER] - 6 && k[0][K_POWER] <= k[2][K_POWER] - 6, "E9 뒤를 넓게는 강타에 강해야 한다: 강타 득점이 다른 두 대형보다 6%%p 넘게 낮지 않다 (%.1f / %.1f / %.1f)", k[0][K_POWER], k[1][K_POWER], k[2][K_POWER]);
    need(k[1][K_CROSS] - k[1][K_LINE] >= 10, "E9 공격 쪽으로는 직선을 막고 크로스에 뚫려야 한다: 크로스 − 직선 강타 득점이 10%%p 가 안 된다 (%.1f − %.1f)", k[1][K_CROSS], k[1][K_LINE]);
    need(fabs(k[0][K_CROSS] - k[0][K_LINE]) < 5 && fabs(k[2][K_CROSS] - k[2][K_LINE]) < 5, "E9 직선·크로스가 갈리는 것은 공격 쪽으로뿐이어야 한다 (뒤를 넓게 %.1f·%.1f, 한 명 앞으로 %.1f·%.1f)", k[0][K_CROSS], k[0][K_LINE], k[2][K_CROSS], k[2][K_LINE]);
    need(k[2][K_SOFT] <= k[1][K_SOFT] - 4 && k[2][K_SOFT] <= k[0][K_SOFT] - 20, "E9 한 명 앞으로는 페인트·연타에 가장 강해야 한다 (%.1f / %.1f / %.1f)", k[0][K_SOFT], k[1][K_SOFT], k[2][K_SOFT]);
    need(dp[2] >= dp[1] + 1.5 && dp[2] >= dp[0] + 8, "E9 한 명 앞으로는 길게 때린 강타에 뚫려야 한다: '길게'일 때 강타 득점이 가장 높지 않다 (%.1f / %.1f / %.1f)", dp[0], dp[1], dp[2]);
    {   double hi = fmax(k[0][K_ALL], fmax(k[1][K_ALL], k[2][K_ALL])), lo = fmin(k[0][K_ALL], fmin(k[1][K_ALL], k[2][K_ALL]));
        need(hi - lo <= 2.5, "E11 지시가 없을 때 세 대형의 전체 공격 득점이 2.5%%p 넘게 벌어진다 (%.1f / %.1f / %.1f)", k[0][K_ALL], k[1][K_ALL], k[2][K_ALL]); }

    // ── E10: 적게 받으면 속공·빠른 공격이 늘고 에이스를 더 먹는다 (두 팀이 같은 인원)
    double ace[3], qk[3], fs[3];
    for (int n = 0; n < 3; n++) { duel((Side){&pnk, -1, n, ORD_AUTO, false}, (Side){&pnk, -1, n, ORD_AUTO, false}, 600, &o); ace[n] = o.ace; qk[n] = o.quick; fs[n] = o.fast; printf("E10 %s: 에이스 %.2f%%, 첫 공격 속공 %.1f%% · 빠른 공격 %.1f%%\n", RN[n], ace[n], qk[n], fs[n]); }
    need(ace[0] >= ace[1] + 0.6 && ace[1] >= ace[2] + 0.6, "E10 받는 사람이 적을수록 에이스를 더 먹어야 한다 (%.2f / %.2f / %.2f, 한 단계에 0.6%%p 이상)", ace[0], ace[1], ace[2]);
    need(qk[0] >= qk[1] + 1.5 && qk[1] >= qk[2] + 2, "E10 받는 사람이 적을수록 첫 공격 속공이 많아야 한다 (%.1f / %.1f / %.1f)", qk[0], qk[1], qk[2]);
    need(fs[0] >= fs[1] + 2 && fs[1] >= fs[2] + 3, "E10 받는 사람이 적을수록 첫 공격의 빠른 공격이 많아야 한다 (%.1f / %.1f / %.1f)", fs[0], fs[1], fs[2]);

    // ── E12: 사이로 서브는 받는 사람 사이가 넓을 때만 이득이고 서브 범실이 는다 (한쪽만 쓴다, 두 팀이 같은 인원)
    double sp[3];
    for (int n = 0; n < 3; n++) {
        duel((Side){&pnk, -1, n, ORD_AUTO, true}, (Side){&pnk, -1, n, ORD_AUTO, false}, 2000, &o); sp[n] = o.pts;
        printf("E12 %s 상대로 한쪽만 사이로 서브: 승률 %.1f%% (딴 랠리 %.2f%%), 서브 범실 %.2f%% (안 쓴 쪽 %.2f%%)\n", RN[n], o.win, o.pts, o.serr[0], o.serr[1]);
        need(o.serr[0] >= o.serr[1] + 0.3, "E12 사이를 노리면 서브 범실이 늘어야 한다 (%s: %.2f, 안 쓴 쪽 %.2f)", RN[n], o.serr[0], o.serr[1]);
    }
    need(sp[0] >= 50.10, "E12 셋이 받는 상대에게는 사이로 서브가 이득이어야 한다 (딴 랠리 %.2f%%)", sp[0]);
    need(sp[2] <= 50.10, "E12 다섯이 받는 상대에게는 사이로 서브가 이득이 아니어야 한다 (딴 랠리 %.2f%%)", sp[2]);
    need(sp[0] >= sp[1] + 0.12 && sp[1] >= sp[2] + 0.08 && sp[0] >= sp[2] + 0.30, "E12 사이로 서브의 이득은 받는 사람이 적을수록 커야 한다 (딴 랠리 %.2f / %.2f / %.2f)", sp[0], sp[1], sp[2]);
    // 상대 감독은 셋이 받는 상대에게만 쓰고, 세트가 끝나면 지운다
    for (int n = 0; n < 3; n++) {
        pz_bad = 0; duel((Side){&pnk, -1, n, ORD_AI, false}, (Side){&pnk, -1, n, ORD_AI, false}, 60, &o);
        printf("E12 상대 감독끼리 (%s): 사이로 서브가 켜져 있던 랠리 %.1f%%, 세트를 넘긴 것 %ld번\n", RN[n], (o.seam_on[0] + o.seam_on[1]) / 2, pz_bad);
        if (n == 0) need(o.seam_on[0] + o.seam_on[1] > 0, "E12 상대 감독이 셋이 받는 상대에게 사이로 서브를 한 번도 안 쓴다");
        else need(o.seam_on[0] + o.seam_on[1] == 0, "E12 상대 감독이 %s이 받는 상대에게도 사이로 서브를 쓴다", RN[n]);
        need(pz_bad == 0, "E12 상대 감독이 켠 서브 구역이 세트가 끝난 뒤에도 남아 있다 (%ld번)", pz_bad);
    }
    {   // 사람이 맡은 쪽의 칸은 건드리지 않는다: 사람이 고른 것은 세트를 넘어 그대로이고, 안 골랐으면 끝까지 자동(-1)이다. 새 경기는 둘 다 자동에서 시작한다
        long touched = 0, lost = 0, stale = 0;
        for (int g = 0; g < 40; g++) {
            const int pick = g & 1 ? Z_SHORT : -1;
            m.plan_zone[0] = m.plan_zone[1] = Z_SEAM;      // 지난 경기가 남긴 칸
            match_init_teams(&m, &pnk, &pnk, 31u + (unsigned)g * 131u); stale += m.plan_zone[0] != -1 || m.plan_zone[1] != -1; m.human_mask = 1; m.plan_zone[0] = pick;
            while (!m.finished) {
                match_sim_rally(&m, &r); PointInfo p = match_apply_point(&m, r.winner); if (!p.set_end) match_coach_decisions(&m, ev, 16);
                if (m.plan_zone[0] != pick) { if (pick < 0) touched++; else lost++; m.plan_zone[0] = pick; }
            }
        }
        need(!touched, "E12 상대 감독의 서브 지시가 사람 쪽 칸에 적혔다 (%ld번)", touched);
        need(!lost, "E12 사람이 작전판에서 고른 서브 구역이 지워졌다 (%ld번)", lost);
        need(!stale, "E12 새 경기가 지난 경기의 서브 구역을 물려받았다 (%ld번)", stale);
    }

    // ── E11: 어느 대형도 그냥 세지 않다. 기준은 45~55% (여덟 팀은 35~65%)이고, 여기서는 경기 수가 적어 흔들림만큼 넓혀 본다
    for (int mode = 0; mode < 2; mode++) for (int kind = 0; kind < 2; kind++) for (int i = 0; i < 3; i++) for (int j = i + 1; j < 3; j++) {
        const int od = mode ? ORD_AI : ORD_AUTO;
        duel((Side){&pnk, kind ? -1 : i, kind ? i : -1, od, false}, (Side){&pnk, kind ? -1 : j, kind ? j : -1, od, false}, 600, &o);
        printf("E11 %s %s 대 %s (%s): %.1f%%\n", kind ? "받는 인원" : "수비 대형", kind ? RN[i] : DF[i], kind ? RN[j] : DF[j], mode ? "감독이 고름" : "맡김", o.win);
        need(o.win >= 42.5 && o.win <= 57.5, "E11 같은 팀 맞대결에서 한 대형이 그냥 세다: %s %s 대 %s (%s) %.1f%% (600경기, 42.5~57.5%% 밖)", kind ? "받는 인원" : "수비 대형", kind ? RN[i] : DF[i], kind ? RN[j] : DF[j], mode ? "감독이 고름" : "맡김", o.win);
    }
    for (int x = 0; x < 8; x++) {
        printf("E11 %s (팀의 원래 지시, 두 쪽 다 상대 감독):", TN[x]);
        for (int i = 0; i < 3; i++) for (int j = i + 1; j < 3; j++) {
            duel((Side){&tt[x], i, -1, ORD_KEEP, false}, (Side){&tt[x], j, -1, ORD_KEEP, false}, 250, &o); printf(" %s:%s %.1f%%", DF[i], DF[j], o.win);
            need(o.win >= 30 && o.win <= 70, "E11 %s 을 양쪽에 놓으면 %s 가 %s 를 %.1f%% 이긴다 (250경기, 30~70%% 밖)", TN[x], DF[i], DF[j], o.win);
        }
        putchar('\n');
    }

    // ── E8: 위의 모든 경기에서 본다
    printf("E8 방금 받은 선수가 때린 공격 %ld번: 토스가 모자란 것 %ld번, 가장 높은 토스(%.2f초)로도 모자란 것 %ld번\n", e8_n, e8_short, (double)TOSS_HIGH, e8_cap);
    need(e8_n > 1000, "E8 받은 선수가 때린 공격이 거의 없다 (%ld번): 검사가 아무것도 보지 못했다", e8_n);
    need(e8_short == 0, "E8 방금 받은 선수에게 닿지 못할 토스를 줬다 (%ld번)", e8_short);
    return rbad;
}
