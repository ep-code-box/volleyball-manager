// 대형에 따른 차이를 숫자로 잰다 (검사가 아니라 재는 도구). 같은 팀을 양쪽에 놓고 대형만 바꾼다: 능력치 차이가 섞이지 않는다.
//  1. 수비 대형 셋 × 공격 종류(강타 / 페인트·연타): 득점·받아냄 비율. 공격 지시는 맡김 / 길게 / 앞으로 떨군다 / 연타 금지 / 상대 감독이 알아서
//  1-c. 한쪽만 지시를 쓰면 승률이 얼마나 달라지나   2. 수비 대형끼리 맞대결   3. 서브 받는 인원 셋   4. 받는 인원끼리 맞대결   5. 가장 큰 차이 다섯
//  6. 한쪽만 "사이로" 서브를 쓰면 (두 팀이 같은 인원으로 받는다)   7. 여덟 팀을 하나씩 양쪽에 놓은 대형 맞대결 (팀의 원래 지시 그대로)
//  8. 상대와 똑같은 팀으로 내 수비 대형만 바꿔 여덟 상대와   9. 리부트가 대형 아홉 가지로 이야기 상대 일곱과 (감독이 고름 / 사람이 아무것도 안 고름)
// engine.h 의 공개 함수와 Rally/Beat, Team/Coach/Player 의 칸만 쓴다 (engine.c 안쪽 static 에 기대지 않는다).
//  빌드: cc -O2 -std=gnu11 -DSPIKE_HOST -DM3D -Ishim -I../nds/source -I. -w -o t_fx form_effect.c ../nds/source/engine.c ../nds/source/data.c -lm
//  실행: SPIKE_SAVE=- ./t_fx [경기 수=2000] [기준 팀: 0 핑크스톰(기본) 1 그린웨이브] [잴 절: 예 "13" = 1절과 3절만, 기본 "1234". 6~9 는 적어야 돈다. "c" = 1절에서 1-c 만, "m" = 1절을 맡김·감독이 고름 두 지시만 (값을 맞출 때: 나머지 칸은 0 으로 나온다)]
//  6절은 짝마다 N/2 경기, 7·8절은 N/2 경기, 9절은 N/4 경기 (칸이 많다)
//  경기 수 N 은 맞대결(2·4절)의 한 짝 경기 수. 1-c 는 N/2, 공을 하나씩 세는 1·3절은 표본이 훨씬 많아 N/4 경기만 돈다 (N=2000 이면 모두 36000경기, CPU 35초쯤).
//  ± 는 흔들림(표본 오차): 경기를 NB 묶음으로 나눠 묶음마다 값을 내고 그 표준오차를 쓴다. 차이가 ± 의 두 배보다 작으면 믿지 않는다.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdarg.h>
#include "engine.h"

enum { NB = 20 };
typedef struct { double n[NB], d[NB]; } St;      // 묶음마다 분자·분모
static int g_b;                                   // 지금 경기가 드는 묶음
static void add(St *s, double n, double d) { s->n[g_b] += n; s->d[g_b] += d; }
static double val(const St *s) { double n = 0, d = 0; for (int i = 0; i < NB; i++) { n += s->n[i]; d += s->d[i]; } return d > 0 ? 100.0 * n / d : 0; }
static double se(const St *s) {
    double sum = 0, sq = 0; int k = 0;
    for (int i = 0; i < NB; i++) if (s->d[i] > 0) { double v = 100.0 * s->n[i] / s->d[i]; sum += v; sq += v * v; k++; }
    if (k < 2) return 0;
    double var = (sq - sum * sum / k) / (k - 1);
    return var > 0 ? sqrt(var / k) : 0;
}
static St both(const St s[2]) { St o; for (int i = 0; i < NB; i++) { o.n[i] = s[0].n[i] + s[1].n[i]; o.d[i] = s[0].d[i] + s[1].d[i]; } return o; }

enum { I_AUTO, I_DEEP, I_TIPS, I_BAN, I_CROSS, I_AI, I_COUNT, I_KEEP = I_COUNT, I_HUMAN };      // 공격 지시: 앞의 다섯은 경기 내내 그대로 둔다(상대 감독의 작전타임 지시를 되돌린다), I_AI 는 상대 감독(ai_plan)이 알아서
// I_KEEP: 팀의 원래 지시에서 시작해 상대 감독이 알아서 (7~9절) / I_HUMAN: 팀의 원래 지시 그대로, 사람이 맡았지만 아무것도 안 고른다 (9절)
static const char *INM[I_COUNT] = {"맡김", "길게 때린다", "앞으로 떨군다", "연타 금지", "크로스로 때린다", "감독이 고름"}, *IKEY[I_COUNT] = {"auto", "deep", "tips", "ban", "cross", "ai"};
static const char *DNM[DEF_COUNT] = {"뒤를 넓게", "공격 쪽으로", "한 명 앞으로"}, *DPAD[DEF_COUNT] = {"뒤를 넓게   ", "공격 쪽으로 ", "한 명 앞으로"}, *DKEY[DEF_COUNT] = {"peri", "rot", "midup"};
enum { C_POWER, C_SOFT, C_ETC, C_ALL, C_LINE, C_CROSS, C_TIP, C_ROLL, C_COUNT };            // 강타 / 페인트·연타 / 그 밖(손 노리기·밀어 넣기·2단 공격) / 전체 / 뒤의 넷은 다시 나눈 것: 직선 강타·크로스 강타(속공 빼고)·페인트·연타
enum { R_KILL, R_DIG, R_BLOCK, R_ERR, R_COUNT };            // 득점 / 수비가 받음(디그 + 블로킹 터치 뒤 받음) / 막힘(블로킹 득점 + 커버) / 범실
static const char *CKEY[C_COUNT] = {"power", "soft", "etc", "all", "line", "cross", "tip", "roll"}, *RKEY[R_COUNT] = {"kill", "dig", "block", "err"};
enum { FK_QUICK, FK_FAST, FK_OPEN, FK_BACK, FK_DUMP, FK_NONE, FK_COUNT };   // 첫 공격: 속공 / 빠른 공격(빠른 오픈·빠른 라이트·시간차) / 오픈·라이트 / 후위 / 2단 / 못 함(찬스볼로 넘김)
static const char *FKEY[FK_COUNT] = {"quick", "fast", "open", "back", "dump", "none"};

typedef struct { int def[2], rcv[2], inst[2]; int seam[2]; const Team *tm[2]; } Cfg;        // [0] 시험하는 쪽(A), [1] 맞은편(B). def·rcv 가 음수면 팀의 원래 값. seam: 경기 내내 "사이로" 서브. tm: 없으면 기준 팀
typedef struct {
    St win, pts;                          // A 가 이긴 경기 / 경기, A 가 딴 랠리 / 랠리
    St atk[2][C_COUNT][R_COUNT];          // [공격한 쪽][종류][결과] / 그 종류 공격
    St mix[2][C_COUNT];                   // 그 종류 공격 / 전체 공격
    St natk[2];                           // 공격 수 / 랠리 (값 ÷ 100 = 랠리당 공격)
    St on_deep[2], on_tips[2], on_cross[2], on_seam[2];   // "길게"·"앞으로 떨군다"·"크로스로"·"사이로 서브"가 켜져 있던 랠리 / 랠리
    St roll_far[2], roll_near[2];         // 연타 가운데 득점과 받음으로 끝난 것만 (떨어진 자리를 아는 것): 네트에서 5m 넘게 떨어진 연타의 득점 / 그런 연타, 5m 안
    St roll_is_near[2];                   // 5m 안에 떨어진 연타 / 득점과 받음으로 끝난 연타
    St seam_srv[2];                       // 사이로 온 서브 에이스 문구 / 서브 (받는 쪽 기준)
    // 서브 받기: [받는 쪽]
    St s_err[2], ace[2];                  // 서브 범실 / 서브, 에이스 / 서브
    St good[2], shaky[2], off[2];         // 세터에게 정확히(엔진의 가장 좋은 단계) / 받아낸 서브, 흔들림(가장 나쁜 단계) / 받아낸 서브, 리시브가 네트에서 떨어진 거리 합 / 받아낸 서브 (값 ÷ 100 = m)
    St fk[2][FK_COUNT];                   // 첫 공격 종류 / 받아낸 서브
    St f_kill[2];                         // 첫 공격 득점 / 첫 공격
    St so[2], so_in[2];                   // 받는 팀이 그 랠리를 이김 / 서브 (사이드아웃), / 받아낸 서브
    St rpos[2][5];                        // 받은 선수의 자리 / 받아낸 서브
    St rgood[2][5];                       // 그 자리 선수가 정확히 올린 것 / 그 자리 선수가 받아낸 서브
} Res;

static Team g_base; static Match m; static Rally r; static Event ev[16];
static int good_prev[2][MAX_ROSTER];      // 선수마다 지금까지의 정확한 리시브 수 (경기마다 0 부터)

static int outcome(const Rally *q, int b) {
    const Beat *x = &q->beats[b], *n = b + 1 < q->nbeats ? &q->beats[b + 1] : NULL;
    if (n && n->kind == BK_BLOCK) return R_BLOCK;
    if (n && (n->kind == BK_TOUCH || (n->kind == BK_DIG && n->team != x->team))) return R_DIG;
    return q->winner == x->team ? R_KILL : R_ERR;
}
static int first_kind(const Rally *q, int b) {
    const Beat *x = &q->beats[b];
    if (x->akind == AK_DUMP) return FK_DUMP;
    if (x->akind == AK_QUICK) return FK_QUICK;
    if (x->akind == AK_PIPE || x->akind == AK_BACK) return FK_BACK;
    const char *t = b > 0 && q->beats[b - 1].kind == BK_SET ? q->beats[b - 1].txt : "";      // 토스 문구 끝에 세트플레이 이름이 온다
    return strstr(t, "빠른 ") || strstr(t, "시간차") ? FK_FAST : FK_OPEN;
}
static float g_roll_min = 99, g_roll_max = 0, g_roll_sum; static long g_roll_n;      // I_TIPS 로 보낸 연타가 떨어진 깊이 (run 마다 다시 센다)
static void set_inst(Coach *c, int inst) {
    if (inst >= I_KEEP) return;
    c->course = inst == I_DEEP ? CRS_DEEP : inst == I_CROSS ? CRS_CROSS : CRS_AUTO;
    c->tips = inst == I_TIPS ? TIP_MORE : inst == I_BAN ? TIP_BAN : TIP_AUTO;
}
static void tally(Res *o, int sw) {
    const int s = r.serving, rv = 1 - s, rr = rv ^ sw;
    add(&o->pts, r.winner == sw, 1);
    int na[2] = {0, 0}, first = -1;
    for (int b = 0; b < r.nbeats; b++) {
        const Beat *x = &r.beats[b]; if (x->kind != BK_ATTACK) continue;
        const int role = x->team ^ sw, oc = outcome(&r, b);
        const int cls = x->akind == AK_DUMP ? C_ETC : x->shot == SH_POWER ? C_POWER : (x->shot == SH_TIP || x->shot == SH_ROLL) ? C_SOFT : C_ETC;
        if (first < 0) first = b;
        na[role]++;
        const int sub = x->akind == AK_DUMP ? -1 : x->shot == SH_TIP ? C_TIP : x->shot == SH_ROLL ? C_ROLL : x->shot != SH_POWER ? -1 : strstr(x->txt, "크로스") ? C_CROSS : strstr(x->txt, "직선") ? C_LINE : -1;      // 강타의 코스는 문구로 가린다
        for (int k = 0; k < R_COUNT; k++) { add(&o->atk[role][cls][k], k == oc, 1); add(&o->atk[role][C_ALL][k], k == oc, 1); if (sub >= 0) add(&o->atk[role][sub][k], k == oc, 1); }
        if (sub == C_ROLL && (oc == R_KILL || (oc == R_DIG && b + 1 < r.nbeats && r.beats[b + 1].kind == BK_DIG))) {      // 블로킹에 맞은 공은 떨어진 자리가 남지 않는다
            const float depth = fabsf(x->to.x); const bool far = depth > 5.0f;
            add(far ? &o->roll_far[role] : &o->roll_near[role], oc == R_KILL, 1); add(&o->roll_is_near[role], !far, 1);
            if (depth < g_roll_min) g_roll_min = depth; if (depth > g_roll_max) g_roll_max = depth; g_roll_sum += depth; g_roll_n++;
        }
        for (int c = 0; c < C_ALL; c++) add(&o->mix[role][c], c == cls, 1);
    }
    for (int k = 0; k < 2; k++) add(&o->natk[k], na[k], 1);
    // 서브 받기
    const bool pass = r.nbeats > 1 && r.beats[1].kind == BK_PASS && r.beats[1].team == rv;
    add(&o->s_err[rr], !pass && r.winner == rv, 1); add(&o->ace[rr], !pass && r.winner == s, 1); add(&o->so[rr], r.winner == rv, 1);
    add(&o->seam_srv[rr], strstr(r.summary, "리시버 사이") != NULL, 1);
    if (!pass) return;
    const int rpi = r.beats[1].pi, gs = m.teams[rv].roster[rpi].st_rcv_good;      // 엔진이 "세터에게 정확히"로 센 리시브인가
    const bool good = gs > good_prev[rv][rpi]; good_prev[rv][rpi] = gs;
    add(&o->good[rr], good, 1); add(&o->shaky[rr], strstr(r.beats[1].txt, "흔들립니다") != NULL, 1); add(&o->off[rr], fabsf(r.beats[1].to.x), 1); add(&o->so_in[rr], r.winner == rv, 1);
    const int pos = m.teams[rv].roster[rpi].pos; for (int k = 0; k < 5; k++) add(&o->rpos[rr][k], k == pos, 1);
    add(&o->rgood[rr][pos], good, 1);
    const int fk = first >= 0 && r.beats[first].team == rv ? first_kind(&r, first) : FK_NONE;
    for (int k = 0; k < FK_COUNT; k++) add(&o->fk[rr][k], k == fk, 1);
    if (fk != FK_NONE) add(&o->f_kill[rr], outcome(&r, first) == R_KILL, 1);
}
static void run(const Cfg *c, int games, Res *o) {
    memset(o, 0, sizeof(*o)); g_roll_min = 99; g_roll_max = 0; g_roll_sum = 0; g_roll_n = 0;
    for (int g = 0; g < games; g++) {
        static Team t[2]; g_b = (int)((long)g * NB / games); const int sw = g & 1;      // 한 경기마다 자리를 바꾼다. 씨앗은 설정이 달라도 같다: 그날 컨디션이 같은 경기끼리 견준다
        for (int k = 0; k < 2; k++) { t[k] = c->tm[k] ? *c->tm[k] : g_base; if (c->def[k] >= 0) t[k].coach.defense = c->def[k]; if (c->rcv[k] >= 0) t[k].coach.receive = c->rcv[k]; set_inst(&t[k].coach, c->inst[k]); }
        match_init_teams(&m, &t[sw], &t[1 - sw], 1009u + (unsigned)g * 7919u); m.human_mask = (c->inst[sw] == I_HUMAN ? 1 : 0) | (c->inst[1 - sw] == I_HUMAN ? 2 : 0);
        for (int k = 0; k < 2; k++) if (c->seam[k ^ sw]) m.plan_zone[k] = Z_SEAM;
        Coach keep[2] = {m.teams[0].coach, m.teams[1].coach};
        memset(good_prev, 0, sizeof(good_prev));
        while (!m.finished) {
            for (int k = 0; k < 2; k++) { add(&o->on_deep[k ^ sw], m.teams[k].coach.course == CRS_DEEP, 1); add(&o->on_tips[k ^ sw], m.teams[k].coach.tips == TIP_MORE, 1); add(&o->on_cross[k ^ sw], m.teams[k].coach.course == CRS_CROSS, 1); add(&o->on_seam[k ^ sw], m.plan_zone[k] == Z_SEAM, 1); }
            match_sim_rally(&m, &r);
            tally(o, sw);
            PointInfo p = match_apply_point(&m, r.winner);
            if (!p.set_end) match_coach_decisions(&m, ev, 16);
            for (int k = 0; k < 2; k++) if (c->inst[k ^ sw] < I_AI) { Coach *q = &m.teams[k].coach; q->course = keep[k].course; q->tips = keep[k].tips; q->versus = keep[k].versus; q->aim = keep[k].aim; m.plan_zone[k] = c->seam[k ^ sw] ? Z_SEAM : -1; }
        }
        add(&o->win, m.winner == sw, 1);
    }
}

// ── 가장 큰 차이 다섯
typedef struct { char what[200]; double diff, se; } Top;
static Top g_top[128]; static int g_ntop;
static void top_add(double diff, double s, const char *fmt, ...) {
    if (g_ntop >= 128) return; Top *t = &g_top[g_ntop++]; t->diff = fabs(diff); t->se = s;
    va_list ap; va_start(ap, fmt); vsnprintf(t->what, sizeof(t->what), fmt, ap); va_end(ap);
}
// 셋 가운데 가장 높은 것과 낮은 것의 차이
static double span3(const double v[3], const double s[3], int *hi, int *lo, double *sd) {
    *hi = *lo = 0; for (int i = 1; i < 3; i++) { if (v[i] > v[*hi]) *hi = i; if (v[i] < v[*lo]) *lo = i; }
    *sd = sqrt(s[*hi] * s[*hi] + s[*lo] * s[*lo]); return v[*hi] - v[*lo];
}
static char g_kv[1 << 19]; static size_t g_kvn;      // key=value 줄은 모아 두었다가 끝에 낸다
static void kvs(const St *s, const char *fmt, ...) {
    char key[96]; va_list ap; va_start(ap, fmt); vsnprintf(key, sizeof(key), fmt, ap); va_end(ap);
    if (g_kvn + 220 < sizeof(g_kv)) g_kvn += (size_t)snprintf(g_kv + g_kvn, sizeof(g_kv) - g_kvn, "%s=%.2f\n%s.se=%.2f\n", key, val(s), key, se(s));
}
static void kvd(double v, const char *fmt, ...) {
    char key[96]; va_list ap; va_start(ap, fmt); vsnprintf(key, sizeof(key), fmt, ap); va_end(ap);
    if (g_kvn + 120 < sizeof(g_kv)) g_kvn += (size_t)snprintf(g_kv + g_kvn, sizeof(g_kv) - g_kvn, "%s=%.2f\n", key, v);
}

int main(int argc, char **argv) {
    const int N = argc > 1 && atoi(argv[1]) > 0 ? atoi(argv[1]) : 2000, which = argc > 2 ? atoi(argv[2]) : 0, H = N / 2 > NB ? N / 2 : NB, Q = N / 4 > NB ? N / 4 : NB;
    const char *only = argc > 3 ? argv[3] : "1234";
    const bool sec1 = strchr(only, '1') || strchr(only, 'm'), sec1c = strchr(only, '1') || strchr(only, 'c');
    static Team a, b; build_teams(&a, &b); g_base = which ? b : a; g_base.coach.course = CRS_AUTO; g_base.coach.tips = TIP_AUTO;
    const int RCV0 = g_base.coach.receive % RCV_COUNT, DEF0 = g_base.coach.defense % DEF_COUNT;
    printf("대형에 따른 차이 — 기준 팀 %s 을 양쪽에 놓고 대형만 바꿈. 맞대결 %d경기, 지시 맞대결 %d경기, 공을 세는 표 %d경기. ± 는 흔들림(묶음 %d개의 표준오차)\n", g_base.name, N, H, Q, NB);
    printf("기준 팀의 원래 값: 수비 %s, 서브 받기 %d명 (재지 않는 쪽은 이 값 그대로)\n", DNM[DEF0], 3 + RCV0);
    static Res R1[DEF_COUNT][I_COUNT], RC[DEF_COUNT][I_COUNT], R2[2][DEF_COUNT][DEF_COUNT], R3[RCV_COUNT], R4[2][RCV_COUNT][RCV_COUNT];
    kvd(N, "games"); kvd(H, "games_inst"); kvd(Q, "games_count");

    if (sec1) {
        // ── 1. 수비 대형 × 공격 종류
        static float rmin[DEF_COUNT], rmax[DEF_COUNT], ravg[DEF_COUNT];
        for (int d = 0; d < DEF_COUNT; d++) for (int i = 0; i < I_COUNT; i++) { if (strchr(only, 'm') && i != I_AUTO && i != I_AI) continue; Cfg c = {{d, d}, {RCV0, RCV0}, {i, i}}; run(&c, Q, &R1[d][i]); if (i == I_TIPS) { rmin[d] = g_roll_min; rmax[d] = g_roll_max; ravg[d] = g_roll_n ? g_roll_sum / g_roll_n : 0; } }
        printf("\n== 1. 수비 대형 × 공격 종류 (두 팀이 같은 대형·같은 지시, 두 팀의 공격을 합침, 칸마다 %d경기. 그 종류 공격 가운데 %%) ==\n", Q);
        printf("   득점 = 바로 점수 / 받음 = 수비가 받아 공이 넘어감(블로킹 터치 뒤 받은 것 포함) / 막힘 = 블로킹에 걸림(커버 포함) / 범실\n");
        for (int i = 0; i < I_COUNT; i++) {
            printf("\n[공격 지시: %s]%s\n", INM[i], i == I_AI ? " (작전타임에 상대 감독이 우리 수비를 보고 바꾼다)" : i == I_DEEP ? " (강타·연타의 80%를 엔드라인 앞으로)" : "");
            printf("수비 대형    | 강타: 비중  득점        받음  막힘  범실 | 페인트·연타: 비중  득점        받음  범실 | 전체: 득점        받음  | 랠리당 공격\n");
            double pv[3], ps[3], sv[3], ss[3], av[3], as[3];
            for (int d = 0; d < DEF_COUNT; d++) {
                const Res *o = &R1[d][i]; St x[C_COUNT][R_COUNT], mx[C_COUNT], na = both(o->natk);
                for (int c = 0; c < C_COUNT; c++) { for (int k = 0; k < R_COUNT; k++) { St tmp[2] = {o->atk[0][c][k], o->atk[1][c][k]}; x[c][k] = both(tmp); kvs(&x[c][k], "def.%s.%s.%s.%s", IKEY[i], DKEY[d], CKEY[c], RKEY[k]); }
                    if (c < C_ALL) { St tmp[2] = {o->mix[0][c], o->mix[1][c]}; mx[c] = both(tmp); kvs(&mx[c], "def.%s.%s.%s.share", IKEY[i], DKEY[d], CKEY[c]); } }
                pv[d] = val(&x[C_POWER][R_KILL]); ps[d] = se(&x[C_POWER][R_KILL]); sv[d] = val(&x[C_SOFT][R_KILL]); ss[d] = se(&x[C_SOFT][R_KILL]); av[d] = val(&x[C_ALL][R_KILL]); as[d] = se(&x[C_ALL][R_KILL]);
                printf("%s |      %5.1f  %5.1f ±%.1f  %5.1f %5.1f %5.1f |             %5.1f  %5.1f ±%.1f  %5.1f %5.1f |       %5.1f ±%.1f  %5.1f |  %.2f\n", DPAD[d],
                    val(&mx[C_POWER]), pv[d], ps[d], val(&x[C_POWER][R_DIG]), val(&x[C_POWER][R_BLOCK]), val(&x[C_POWER][R_ERR]),
                    val(&mx[C_SOFT]), sv[d], ss[d], val(&x[C_SOFT][R_DIG]), val(&x[C_SOFT][R_ERR]), av[d], as[d], val(&x[C_ALL][R_DIG]), val(&na) * 2 / 100);
                if (i == I_AI) { St dp = both(o->on_deep), tp = both(o->on_tips), cp = both(o->on_cross), sp = both(o->on_seam); printf("             └ 상대 감독이 \"길게 때린다\"를 켜 둔 랠리 %.1f%%, \"앞으로 떨군다\" %.1f%%, \"크로스로 때린다\" %.1f%%, \"사이로 서브한다\" %.1f%%\n", val(&dp), val(&tp), val(&cp), val(&sp));
                    kvs(&dp, "def.ai.%s.on_deep", DKEY[d]); kvs(&tp, "def.ai.%s.on_tips", DKEY[d]); kvs(&cp, "def.ai.%s.on_cross", DKEY[d]); kvs(&sp, "def.ai.%s.on_seam", DKEY[d]); }
                if (i == I_TIPS) { printf("             └ \"앞으로 떨군다\"로 보낸 연타가 떨어진 깊이 (득점·받음으로 끝난 것): %.2f ~ %.2fm, 평균 %.2fm\n", rmin[d], rmax[d], ravg[d]); kvd(rmin[d], "def.tips.%s.roll_depth_min", DKEY[d]); kvd(rmax[d], "def.tips.%s.roll_depth_max", DKEY[d]); }
            }
            int hi, lo; double sd, df;
            df = span3(pv, ps, &hi, &lo, &sd); printf("대형 사이 차: 강타 득점 %.1f%%p ±%.1f (%s ↔ %s)", df, sd, DNM[hi], DNM[lo]);
            if (i == I_AUTO || i == I_DEEP) top_add(df, sd, "수비 대형에 따른 강타 득점 비율 (지시 %s): %s %.1f%% ↔ %s %.1f%%", INM[i], DNM[hi], pv[hi], DNM[lo], pv[lo]);
            df = span3(sv, ss, &hi, &lo, &sd); printf(", 페인트·연타 득점 %.1f%%p ±%.1f (%s ↔ %s)", df, sd, DNM[hi], DNM[lo]);
            if (i == I_AUTO) top_add(df, sd, "수비 대형에 따른 페인트·연타 득점 비율 (지시 %s): %s %.1f%% ↔ %s %.1f%%", INM[i], DNM[hi], sv[hi], DNM[lo], sv[lo]);
            df = span3(av, as, &hi, &lo, &sd); printf(", 전체 공격 득점 %.1f%%p ±%.1f (%s ↔ %s)\n", df, sd, DNM[hi], DNM[lo]);
            if (i == I_AUTO || i == I_AI) top_add(df, sd, "수비 대형에 따른 전체 공격 득점 비율 (지시 %s): %s %.1f%% ↔ %s %.1f%%", INM[i], DNM[hi], av[hi], DNM[lo], av[lo]);
        }
        printf("\n[1-b. 전체 공격 득점 비율 %% : 수비 대형 × 공격 지시 (괄호는 맡김과의 차)]\n수비 대형    ");
        for (int i = 0; i < I_COUNT; i++) printf(" | %s", INM[i]); puts("");
        for (int d = 0; d < DEF_COUNT; d++) { printf("%s", DPAD[d]); double base = 0;
            for (int i = 0; i < I_COUNT; i++) { St tmp[2] = {R1[d][i].atk[0][C_ALL][R_KILL], R1[d][i].atk[1][C_ALL][R_KILL]}; St x = both(tmp); double v = val(&x); if (!i) { base = v; printf(" | %5.1f", v); } else printf(" | %5.1f (%+.1f)", v, v - base); }
            puts(""); }

        // ── 1-d. 공격 종류를 다시 나눈 득점 비율
        static const int SUBS[4] = {C_LINE, C_CROSS, C_TIP, C_ROLL}; static const char *SNM[4] = {"직선 강타", "크로스 강타", "페인트", "연타"};
        for (int i = 0; i < I_COUNT; i++) {
            printf("\n[1-d. 다시 나눈 득점 비율 %% (지시 %s. 속공은 직선·크로스에서 뺌. 괄호는 전체 공격 가운데 비중)]\n", INM[i]);
            printf("수비 대형     | 직선 강타          | 크로스 강타        | 페인트             | 연타               | 깊은 연타(5m 넘게)¹ | 얕은 연타(5m 안)¹  | 연타 가운데 얕은 것\n");
            double sv2[4][3], ss2[4][3], fv[3], fs[3];
            for (int d = 0; d < DEF_COUNT; d++) { printf("%s ", DPAD[d]); const Res *o = &R1[d][i];
                for (int k = 0; k < 4; k++) { St tmp[2] = {o->atk[0][SUBS[k]][R_KILL], o->atk[1][SUBS[k]][R_KILL]}; St x = both(tmp), al = {{0}}; sv2[k][d] = val(&x); ss2[k][d] = se(&x);
                    for (int b = 0; b < NB; b++) { al.n[b] = x.d[b]; al.d[b] = o->atk[0][C_ALL][R_KILL].d[b] + o->atk[1][C_ALL][R_KILL].d[b]; }
                    printf(" | %5.1f ±%.1f (%4.1f)", sv2[k][d], ss2[k][d], val(&al)); kvs(&al, "def.%s.%s.%s.share", IKEY[i], DKEY[d], CKEY[SUBS[k]]); }
                St far = both(o->roll_far), near = both(o->roll_near), isn = both(o->roll_is_near); fv[d] = val(&far); fs[d] = se(&far);
                printf(" | %5.1f ±%.1f        | %5.1f ±%.1f        | %5.1f\n", fv[d], fs[d], val(&near), se(&near), val(&isn));
                kvs(&far, "def.%s.%s.roll_far.kill", IKEY[i], DKEY[d]); kvs(&near, "def.%s.%s.roll_near.kill", IKEY[i], DKEY[d]); kvs(&isn, "def.%s.%s.roll_near.share", IKEY[i], DKEY[d]); }
            printf("차: 공격 쪽으로 크로스 - 직선 %.1f%%p ±%.1f, 페인트 뒤를 넓게 - 한 명 앞으로 %.1f%%p, 깊은 연타 뒤를 넓게 - 한 명 앞으로 %+.1f%%p ±%.1f\n",
                sv2[1][DEF_ROTATION] - sv2[0][DEF_ROTATION], sqrt(ss2[1][DEF_ROTATION] * ss2[1][DEF_ROTATION] + ss2[0][DEF_ROTATION] * ss2[0][DEF_ROTATION]), sv2[2][DEF_PERIMETER] - sv2[2][DEF_MIDUP], fv[DEF_PERIMETER] - fv[DEF_MIDUP], sqrt(fs[DEF_PERIMETER] * fs[DEF_PERIMETER] + fs[DEF_MIDUP] * fs[DEF_MIDUP]));
            kvd(sv2[1][DEF_ROTATION] - sv2[0][DEF_ROTATION], "def.%s.rot.cross_minus_line", IKEY[i]); kvd(fv[DEF_PERIMETER] - fv[DEF_MIDUP], "def.%s.roll_far.peri_minus_midup", IKEY[i]);
        }
        printf("¹ 깊은·얕은 연타는 득점과 받음으로 끝난 연타만 센다 (범실·블로킹에 걸린 공은 떨어진 자리가 남지 않는다): 득점 ÷ (득점 + 받음)\n");
    }
    if (sec1c) {
        // ── 1-c. 한쪽만 지시를 쓴다
        printf("\n[1-c. 한쪽만 지시를 쓰면: 지시를 쓴 팀이 맡김 팀을 이긴 비율 %% / 딴 랠리 %% (두 팀 같은 수비 대형, 짝마다 %d경기)]\n수비 대형    ", H);
        for (int i = I_DEEP; i <= I_CROSS; i++) printf(" | %-28s", INM[i]); puts("");
        for (int d = 0; d < DEF_COUNT; d++) { printf("%s", DPAD[d]);
            for (int i = I_DEEP; i <= I_CROSS; i++) { Cfg c = {{d, d}, {RCV0, RCV0}, {i, I_AUTO}}; Res *o = &RC[d][i]; run(&c, H, o);
                printf(" | %5.1f ±%.1f / %5.2f ±%.2f   ", val(&o->win), se(&o->win), val(&o->pts), se(&o->pts));
                kvs(&o->win, "inst.%s.%s.win", DKEY[d], IKEY[i]); kvs(&o->pts, "inst.%s.%s.pts", DKEY[d], IKEY[i]);
                top_add(val(&o->win) - 50, se(&o->win), "상대가 '%s'일 때 '%s' 지시를 쓴 팀의 승률 %.1f%% (딴 랠리 %.2f%%)", DNM[d], INM[i], val(&o->win), val(&o->pts)); }
            puts(""); }
    }

    if (strchr(only, '2')) {
        // ── 2. 수비 대형끼리 맞대결
        static const int MODE[2] = {I_AI, I_AUTO};
        for (int k = 0; k < 2; k++) for (int i = 0; i < DEF_COUNT; i++) for (int j = i + 1; j < DEF_COUNT; j++) { Cfg c = {{i, j}, {RCV0, RCV0}, {MODE[k], MODE[k]}}; run(&c, N, &R2[k][i][j]); }
        printf("\n== 2. 수비 대형끼리 맞대결 (같은 팀, 짝마다 %d경기) : 줄 대형이 칸 대형을 이긴 비율 %% / 딴 랠리 %% ==\n", N);
        for (int k = 0; k < 2; k++) {
            printf("\n[공격 지시: %s]\n             ", k ? "두 팀 다 맡김 (대형만의 세기)" : "두 팀 다 상대 감독이 고름 (실제 경기)");
            for (int j = 0; j < DEF_COUNT; j++) printf(" | %-22s", DNM[j]); puts(" | 평균 승률");
            for (int i = 0; i < DEF_COUNT; i++) { printf("%s", DPAD[i]); double sum = 0;
                for (int j = 0; j < DEF_COUNT; j++) {
                    if (i == j) { printf(" | %-20s", "    -"); continue; }
                    const Res *o = i < j ? &R2[k][i][j] : &R2[k][j][i]; double w = val(&o->win), p = val(&o->pts); if (i > j) { w = 100 - w; p = 100 - p; }
                    sum += w; printf(" | %5.1f ±%.1f / %5.2f ±%.2f", w, se(&o->win), p, se(&o->pts));
                    if (i < j) { kvs(&o->win, "duel.def.%s.%s_%s.win", k ? "auto" : "ai", DKEY[i], DKEY[j]); kvs(&o->pts, "duel.def.%s.%s_%s.pts", k ? "auto" : "ai", DKEY[i], DKEY[j]);
                        top_add(w - 50, se(&o->win), "수비 대형 맞대결 (%s): %s 이 %s 을 이긴 비율 %.1f%% (딴 랠리 %.2f%%)", k ? "맡김" : "감독이 고름", DNM[i], DNM[j], w, p); }
                }
                printf(" | %5.1f\n", sum / (DEF_COUNT - 1)); }
        }
    }

    if (strchr(only, '3')) {
        // ── 3. 서브 받는 인원
        for (int q = 0; q < RCV_COUNT; q++) { Cfg c = {{DEF0, DEF0}, {q, q}, {I_AI, I_AI}}; run(&c, Q, &R3[q]); }
        printf("\n== 3. 서브 받는 인원 (두 팀이 같은 인원, 두 팀을 합침, 인원마다 %d경기) ==\n", Q);
        printf("받는 인원 | 서브 범실  에이스(서브 가운데)  | 받아낸 서브 가운데: 정확히      흔들림      네트에서 거리 | 사이드아웃(서브 가운데)  받아낸 뒤 그 랠리 승\n");
        double ace[3], aces[3], gd[3], gds[3], sh[3], shs[3], so[3], sos[3], fq[3], fqs[3], ff[3], ffs[3], fo[3], fos[3], fkl[3], fkls[3];
        for (int q = 0; q < RCV_COUNT; q++) { const Res *o = &R3[q];
            St e = both(o->s_err), ac = both(o->ace), g = both(o->good), s = both(o->shaky), of = both(o->off), sd = both(o->so), si = both(o->so_in);
            ace[q] = val(&ac); aces[q] = se(&ac); gd[q] = val(&g); gds[q] = se(&g); sh[q] = val(&s); shs[q] = se(&s); so[q] = val(&sd); sos[q] = se(&sd);
            printf("%d명       |   %5.1f     %5.2f ±%.2f          |                     %5.1f ±%.1f  %5.1f ±%.1f   %.2fm        | %5.1f ±%.1f               %5.1f ±%.1f\n", 3 + q, val(&e), ace[q], aces[q], gd[q], gds[q], sh[q], shs[q], val(&of) / 100, so[q], sos[q], val(&si), se(&si));
            kvs(&e, "rcv.%d.serve_err", 3 + q); kvs(&ac, "rcv.%d.ace", 3 + q); kvs(&g, "rcv.%d.good", 3 + q); kvs(&s, "rcv.%d.shaky", 3 + q); kvd(val(&of) / 100, "rcv.%d.net_dist_m", 3 + q); kvs(&sd, "rcv.%d.sideout", 3 + q); kvs(&si, "rcv.%d.sideout_passed", 3 + q); }
        printf("\n받는 인원 | 첫 공격(받아낸 서브 가운데): 속공        빠른 공격    오픈·라이트  후위   2단   못 함 | 첫 공격 득점  | 받은 선수(괄호는 그 자리의 정확한 리시브): 리베로  아웃사이드  아포짓  미들\n");
        for (int q = 0; q < RCV_COUNT; q++) { const Res *o = &R3[q]; St k[FK_COUNT], fkill = both(o->f_kill), rp[5], rg[5];
            for (int i = 0; i < FK_COUNT; i++) { St tmp[2] = {o->fk[0][i], o->fk[1][i]}; k[i] = both(tmp); kvs(&k[i], "rcv.%d.first.%s", 3 + q, FKEY[i]); }
            for (int i = 0; i < 5; i++) { St tmp[2] = {o->rpos[0][i], o->rpos[1][i]}, tg[2] = {o->rgood[0][i], o->rgood[1][i]}; rp[i] = both(tmp); rg[i] = both(tg); }
            fq[q] = val(&k[FK_QUICK]); fqs[q] = se(&k[FK_QUICK]); ff[q] = val(&k[FK_FAST]); ffs[q] = se(&k[FK_FAST]); fo[q] = val(&k[FK_OPEN]); fos[q] = se(&k[FK_OPEN]); fkl[q] = val(&fkill); fkls[q] = se(&fkill);
            printf("%d명       |                              %5.1f ±%.1f  %5.1f ±%.1f  %5.1f ±%.1f  %5.1f %5.1f %5.1f | %5.1f ±%.1f   |   %4.1f (%4.1f)  %4.1f (%4.1f)  %4.1f (%4.1f)  %4.1f (%4.1f)\n", 3 + q, fq[q], fqs[q], ff[q], ffs[q], fo[q], fos[q],
                val(&k[FK_BACK]), val(&k[FK_DUMP]), val(&k[FK_NONE]), fkl[q], fkls[q], val(&rp[POS_L]), val(&rg[POS_L]), val(&rp[POS_OH]), val(&rg[POS_OH]), val(&rp[POS_OP]), val(&rg[POS_OP]), val(&rp[POS_MB]), val(&rg[POS_MB]));
            kvs(&fkill, "rcv.%d.first.kill", 3 + q); kvs(&rp[POS_L], "rcv.%d.by.libero", 3 + q); kvs(&rp[POS_OH], "rcv.%d.by.oh", 3 + q); kvs(&rp[POS_OP], "rcv.%d.by.op", 3 + q); kvs(&rp[POS_MB], "rcv.%d.by.mb", 3 + q);
            kvs(&rg[POS_L], "rcv.%d.good_by.libero", 3 + q); kvs(&rg[POS_OH], "rcv.%d.good_by.oh", 3 + q); kvs(&rg[POS_OP], "rcv.%d.good_by.op", 3 + q); kvs(&rg[POS_MB], "rcv.%d.good_by.mb", 3 + q); }
        int hi, lo; double sd, df;
        df = span3(ace, aces, &hi, &lo, &sd); printf("인원 사이 차: 에이스 %.2f%%p ±%.2f", df, sd); top_add(df, sd, "서브 받는 인원에 따른 에이스 비율: %d명 %.2f%% ↔ %d명 %.2f%%", 3 + hi, ace[hi], 3 + lo, ace[lo]);
        df = span3(sh, shs, &hi, &lo, &sd); printf(", 흔들린 리시브 %.1f%%p ±%.1f", df, sd);
        df = span3(gd, gds, &hi, &lo, &sd); printf(", 정확한 리시브 %.1f%%p ±%.1f", df, sd); top_add(df, sd, "서브 받는 인원에 따른 정확한 리시브 비율: %d명 %.1f%% ↔ %d명 %.1f%%", 3 + hi, gd[hi], 3 + lo, gd[lo]);
        df = span3(fq, fqs, &hi, &lo, &sd); printf(", 첫 공격 속공 %.1f%%p ±%.1f", df, sd); top_add(df, sd, "서브 받는 인원에 따른 첫 공격의 속공 비율: %d명 %.1f%% ↔ %d명 %.1f%%", 3 + hi, fq[hi], 3 + lo, fq[lo]);
        df = span3(ff, ffs, &hi, &lo, &sd); printf(", 빠른 공격 %.1f%%p ±%.1f", df, sd); top_add(df, sd, "서브 받는 인원에 따른 첫 공격의 빠른 공격 비율: %d명 %.1f%% ↔ %d명 %.1f%%", 3 + hi, ff[hi], 3 + lo, ff[lo]);
        df = span3(fkl, fkls, &hi, &lo, &sd); printf(", 첫 공격 득점 %.1f%%p ±%.1f", df, sd); top_add(df, sd, "서브 받는 인원에 따른 첫 공격 득점 비율: %d명 %.1f%% ↔ %d명 %.1f%%", 3 + hi, fkl[hi], 3 + lo, fkl[lo]);
        df = span3(so, sos, &hi, &lo, &sd); printf(", 사이드아웃 %.1f%%p ±%.1f\n", df, sd); top_add(df, sd, "서브 받는 인원에 따른 사이드아웃 비율: %d명 %.1f%% ↔ %d명 %.1f%%", 3 + hi, so[hi], 3 + lo, so[lo]);
    }

    if (strchr(only, '4')) {
        // ── 4. 받는 인원끼리 맞대결
        static const int MODE[2] = {I_AI, I_AUTO};
        for (int k = 0; k < 2; k++) for (int i = 0; i < RCV_COUNT; i++) for (int j = i + 1; j < RCV_COUNT; j++) { Cfg c = {{DEF0, DEF0}, {i, j}, {MODE[k], MODE[k]}}; run(&c, N, &R4[k][i][j]); }
        printf("\n== 4. 서브 받는 인원끼리 맞대결 (같은 팀, 짝마다 %d경기) : 줄 인원이 칸 인원을 이긴 비율 %% / 딴 랠리 %% ==\n", N);
        for (int k = 0; k < 2; k++) {
            printf("\n[공격 지시: %s]\n          ", k ? "두 팀 다 맡김" : "두 팀 다 상대 감독이 고름 (실제 경기)");
            for (int j = 0; j < RCV_COUNT; j++) printf(" | %d명 %-18s", 3 + j, ""); puts(" | 평균 승률");
            for (int i = 0; i < RCV_COUNT; i++) { printf("%d명       ", 3 + i); double sum = 0;
                for (int j = 0; j < RCV_COUNT; j++) {
                    if (i == j) { printf(" | %-22s", "    -"); continue; }
                    const Res *o = i < j ? &R4[k][i][j] : &R4[k][j][i]; double w = val(&o->win), p = val(&o->pts); if (i > j) { w = 100 - w; p = 100 - p; }
                    sum += w; printf(" | %5.1f ±%.1f / %5.2f ±%.2f", w, se(&o->win), p, se(&o->pts));
                    if (i < j) { kvs(&o->win, k ? "duel.rcv.auto.%d_%d.win" : "duel.rcv.%d_%d.win", 3 + i, 3 + j); kvs(&o->pts, k ? "duel.rcv.auto.%d_%d.pts" : "duel.rcv.%d_%d.pts", 3 + i, 3 + j);
                        top_add(w - 50, se(&o->win), "서브 받는 인원 맞대결 (%s): %d명이 %d명을 이긴 비율 %.1f%% (딴 랠리 %.2f%%)", k ? "맡김" : "감독이 고름", 3 + i, 3 + j, w, p); }
                }
                printf(" | %5.1f\n", sum / (RCV_COUNT - 1)); }
        }
    }

    if (strchr(only, '6')) {
        // ── 6. 한쪽만 "사이로" 서브
        printf("\n== 6. 한쪽만 \"사이로\" 서브를 쓰면 (같은 팀, 두 팀이 같은 인원으로 받고 공격 지시는 둘 다 맡김, 짝마다 %d경기) ==\n", H);
        printf("받는 인원 | 쓴 팀의 승률    딴 랠리        | 쓴 팀의 서브: 범실   에이스  | 안 쓴 팀의 서브: 범실   에이스\n");
        for (int q = 0; q < RCV_COUNT; q++) { static Res o; Cfg c = {{DEF0, DEF0}, {q, q}, {I_AUTO, I_AUTO}, {1, 0}}; run(&c, H, &o);
            printf("%d명       | %5.1f ±%.1f   %5.2f ±%.2f   |              %5.2f  %5.2f   |                 %5.2f  %5.2f\n", 3 + q, val(&o.win), se(&o.win), val(&o.pts), se(&o.pts), val(&o.s_err[1]), val(&o.ace[1]), val(&o.s_err[0]), val(&o.ace[0]));
            kvs(&o.win, "seam.%d.win", 3 + q); kvs(&o.pts, "seam.%d.pts", 3 + q); kvs(&o.s_err[1], "seam.%d.serve_err", 3 + q); kvs(&o.ace[1], "seam.%d.ace", 3 + q); kvs(&o.s_err[0], "seam.%d.other_serve_err", 3 + q); kvs(&o.ace[0], "seam.%d.other_ace", 3 + q); }
    }

    enum { NT = 8 };
    static const char *TNM[NT] = {"리부트", "한빛대", "해강전자", "2군", "스틸윙즈", "그린웨이브", "핑크스톰", "파스프링스"}, *TKEY[NT] = {"reboot", "hanbit", "haegang", "pnk2", "steel", "grn", "pnk", "pas"};
    static Team TT[NT];
    {   static Team d; static const int O[NT] = {0, OPP_HANBIT, OPP_HAEGANG, OPP_PNK2, OPP_STEEL, 0, 0, OPP_PAS};
        for (int k = 0; k < NT; k++) { if (k == 0) build_story_team(&TT[k]); else if (k == 5) build_teams(&d, &TT[k]); else if (k == 6) build_teams(&TT[k], &d); else build_story_opp(&TT[k], O[k]); } }

    if (strchr(only, '7')) {
        // ── 7. 여덟 팀을 하나씩 양쪽에 놓은 대형 맞대결
        printf("\n== 7. 여덟 팀을 하나씩 양쪽에 놓은 맞대결 (팀의 원래 지시 그대로, 두 쪽 다 상대 감독, 짝마다 %d경기) : 줄 대형이 이긴 비율 %% ==\n", H);
        for (int kind = 0; kind < 2; kind++) {
            int outside = 0, out35 = 0; double lo = 100, hi = 0, avg[3] = {0};
            printf("\n[%s]\n기준 팀      | %s | 대형별 평균: %s\n", kind ? "서브 받는 인원" : "수비 대형", kind ? "3명 대 4명   3명 대 5명   4명 대 5명" : "넓게 대 공격쪽  넓게 대 한명앞  공격쪽 대 한명앞", kind ? "3명    4명    5명" : "뒤를 넓게  공격 쪽으로  한 명 앞으로");
            for (int x = 0; x < NT; x++) { double w[3][3] = {{0}}; printf("%-12s |", TNM[x]);
                for (int i = 0; i < 3; i++) for (int j = i + 1; j < 3; j++) { static Res o; Cfg c = {{kind ? -1 : i, kind ? -1 : j}, {kind ? i : -1, kind ? j : -1}, {I_KEEP, I_KEEP}, {0, 0}, {&TT[x], &TT[x]}}; run(&c, H, &o);
                    const double v = val(&o.win); w[i][j] = v; w[j][i] = 100 - v; printf("  %5.1f ±%.1f ", v, se(&o.win));
                    if (v < 45 || v > 55) outside++; if (v < 35 || v > 65) out35++; if (v < lo) lo = v; if (100 - v < lo) lo = 100 - v; if (v > hi) hi = v; if (100 - v > hi) hi = 100 - v;
                    if (kind) kvs(&o.win, "mirror.%s.rcv.%d_%d.win", TKEY[x], 3 + i, 3 + j); else kvs(&o.win, "mirror.%s.def.%s_%s.win", TKEY[x], DKEY[i], DKEY[j]); }
                printf(" |"); for (int i = 0; i < 3; i++) { const double a = (w[i][(i + 1) % 3] + w[i][(i + 2) % 3]) / 2; avg[i] += a / NT; printf("  %5.1f", a); kvd(a, kind ? "mirror.%s.rcv.avg.%d" : "mirror.%s.def.avg.%d", TKEY[x], i); }
                puts(""); }
            printf("여덟 팀 평균 |%*s |  %5.1f  %5.1f  %5.1f\n45~55%% 밖인 짝 %d/24, 35~65%% 밖인 짝 %d/24, 가장 낮은 승률 %.1f%% · 가장 높은 승률 %.1f%%\n", kind ? 39 : 45, "", avg[0], avg[1], avg[2], outside, out35, lo, hi);
            kvd(outside, kind ? "mirror.rcv.outside_45_55" : "mirror.def.outside_45_55"); kvd(out35, kind ? "mirror.rcv.outside_35_65" : "mirror.def.outside_35_65"); kvd(lo, kind ? "mirror.rcv.min" : "mirror.def.min"); kvd(hi, kind ? "mirror.rcv.max" : "mirror.def.max");
            for (int i = 0; i < 3; i++) kvd(avg[i], kind ? "mirror.rcv.avg8.%d" : "mirror.def.avg8.%d", i);
        }
    }

    if (strchr(only, '8')) {
        // ── 8. 상대와 똑같은 팀으로 내 수비 대형만 바꾼다
        printf("\n== 8. 상대와 똑같은 팀을 내 팀으로 놓고 내 수비 대형만 바꾼다 (상대는 원래 대형, 팀의 원래 지시 그대로, 두 쪽 다 상대 감독, 칸마다 %d경기) : 내가 이긴 비율 %% ==\n", H);
        printf("상대 (원래 대형)            | 뒤를 넓게    공격 쪽으로  한 명 앞으로 | 가장 좋은 대형\n");
        double avg[3] = {0}; int best_n[3] = {0};
        for (int x = 0; x < NT; x++) { double v[3]; int b = 0; printf("%-10s (%s) |", TNM[x], DPAD[TT[x].coach.defense % DEF_COUNT]);
            for (int d = 0; d < DEF_COUNT; d++) { static Res o; Cfg c = {{d, -1}, {-1, -1}, {I_KEEP, I_KEEP}, {0, 0}, {&TT[x], &TT[x]}}; run(&c, H, &o); v[d] = val(&o.win); avg[d] += v[d] / NT; if (v[d] > v[b]) b = d;
                printf("  %5.1f ±%.1f ", v[d], se(&o.win)); kvs(&o.win, "mydef.%s.%s.win", TKEY[x], DKEY[d]); }
            best_n[b]++; printf(" | %s\n", DNM[b]); kvd(b, "mydef.%s.best", TKEY[x]); }
        printf("여덟 상대 평균              |  %5.1f        %5.1f        %5.1f       | 가장 좋은 대형인 상대 수: 뒤를 넓게 %d, 공격 쪽으로 %d, 한 명 앞으로 %d\n", avg[0], avg[1], avg[2], best_n[0], best_n[1], best_n[2]);
        for (int d = 0; d < DEF_COUNT; d++) { kvd(avg[d], "mydef.avg8.%s", DKEY[d]); kvd(best_n[d], "mydef.best_count.%s", DKEY[d]); }
    }

    if (strchr(only, '9')) {
        // ── 9. 리부트가 대형을 바꿔 이야기 상대 일곱과
        static const int OPP[7] = {OPP_HANBIT, OPP_HAEGANG, OPP_PNK2, OPP_STEEL, OPP_GRN, OPP_PRO, OPP_PAS};
        static const char *ONM[7] = {"한빛대", "해강전자", "2군", "스틸윙즈", "그린웨이브(이야기)", "핑크스톰(이야기)", "파스프링스"}, *OKEY[7] = {"hanbit", "haegang", "pnk2", "steel", "grn_story", "pnk_story", "pas"};
        static Team us, op[7]; build_story_team(&us); for (int i = 0; i < 7; i++) build_story_opp(&op[i], OPP[i]);
        const int U_DEF = us.coach.defense % DEF_COUNT, U_RCV = us.coach.receive % RCV_COUNT;
        printf("\n== 9. 리부트(처음 선수단, 원래 %s·%d명)가 대형을 바꿔 이야기 상대 일곱과 (칸마다 %d경기) : 리부트가 이긴 비율 %% ==\n", DNM[U_DEF], 3 + U_RCV, Q);
        for (int mode = 0; mode < 2; mode++) {
            printf("\n[%s]\n상대                 | 뒤를 넓게    공격 쪽으로  한 명 앞으로 | 3명          4명          5명         | 원래 → 가장 좋은 수비 대형\n", mode ? "리부트를 사람이 맡고 지시·카드·작전타임을 하나도 안 고름" : "리부트도 감독이 지시를 고름");
            double a0 = 0, ab = 0, gmax = 0;
            for (int i = 0; i < 7; i++) { double v[3], q[3]; printf("%-20s |", ONM[i]);
                for (int d = 0; d < 3; d++) { static Res o; Cfg c = {{d, -1}, {U_RCV, -1}, {mode ? I_HUMAN : I_KEEP, I_KEEP}, {0, 0}, {&us, &op[i]}}; run(&c, Q, &o); v[d] = val(&o.win); printf("  %5.1f ±%.1f ", v[d], se(&o.win)); kvs(&o.win, "story.%s.%s.def.%s.win", mode ? "human" : "ai", OKEY[i], DKEY[d]); }
                printf(" |");
                for (int k = 0; k < 3; k++) { if (k == U_RCV) { q[k] = v[U_DEF]; printf("  (%5.1f)     ", q[k]); continue; } static Res o; Cfg c = {{U_DEF, -1}, {k, -1}, {mode ? I_HUMAN : I_KEEP, I_KEEP}, {0, 0}, {&us, &op[i]}}; run(&c, Q, &o); q[k] = val(&o.win); printf("  %5.1f ±%.1f ", q[k], se(&o.win)); kvs(&o.win, "story.%s.%s.rcv.%d.win", mode ? "human" : "ai", OKEY[i], 3 + k); }
                double b = v[0]; for (int d = 1; d < 3; d++) if (v[d] > b) b = v[d];
                a0 += v[U_DEF] / 7; ab += b / 7; if (b - v[U_DEF] > gmax) gmax = b - v[U_DEF];
                printf(" | %5.1f → %5.1f (%+.1f)\n", v[U_DEF], b, b - v[U_DEF]); kvd(b - v[U_DEF], "story.%s.%s.best_gain", mode ? "human" : "ai", OKEY[i]); }
            printf("일곱 상대 평균: 원래 대형 %.1f%% → 가장 좋은 수비 대형 %.1f%% (%+.1f), 가장 크게 오른 상대 %+.1f%%p\n", a0, ab, ab - a0, gmax);
            kvd(a0, "story.%s.avg7.orig", mode ? "human" : "ai"); kvd(ab, "story.%s.avg7.best", mode ? "human" : "ai"); kvd(gmax, "story.%s.max_gain", mode ? "human" : "ai");
        }
    }

    // ── 5. 가장 큰 차이 다섯
    printf("\n== 5. 대형을 바꾸면 무엇이 몇 %%p 달라지나: 가장 큰 차이 다섯 (승률은 50%%에서 벗어난 폭) ==\n");
    for (int i = 0; i < g_ntop; i++) for (int j = i + 1; j < g_ntop; j++) if (g_top[j].diff > g_top[i].diff) { Top t = g_top[i]; g_top[i] = g_top[j]; g_top[j] = t; }
    int weak = 0, rank = 0;
    for (int i = 0; i < g_ntop; i++) {      // 흔들림의 두 배가 안 되는 차이는 순위에 넣지 않는다
        const bool noise = g_top[i].diff < 2 * g_top[i].se; weak += noise;
        if (!noise && rank < 5) { rank++; printf("%d. %.1f%%p ±%.1f — %s\n", rank, g_top[i].diff, g_top[i].se, g_top[i].what); kvd(g_top[i].diff, "top.%d.diff", rank); kvd(g_top[i].se, "top.%d.se", rank); }
    }
    printf("잰 차이 %d가지 가운데 흔들림의 두 배보다 작아 믿을 수 없는 것 %d가지:\n", g_ntop, weak);
    for (int i = 0; i < g_ntop; i++) if (g_top[i].diff < 2 * g_top[i].se) printf("  · %.1f%%p ±%.1f — %s\n", g_top[i].diff, g_top[i].se, g_top[i].what);
    kvd(g_ntop, "diffs"); kvd(weak, "diffs_in_noise");
    printf("\n== key=value ==\nbase=%s\n", g_base.short_name);
    fputs(g_kv, stdout);
    return 0;
}
