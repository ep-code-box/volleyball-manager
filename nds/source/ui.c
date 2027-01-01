// 아래 화면: 감독의 벤치 태블릿
//  - 기본: 세트 스코어 + 문자중계
//  - 컷인 중: 선수 카드
//  - 결정 순간: 지시 카드 3장 (터치 / ◀▶ + A)
//  - 작전판 (X 또는 버튼): 서브 목표 구역·선수, 전술 설정
// 버튼: SELECT 배속, X 작전판, START 세트 스킵(경기 끝나면 새 경기), Y 컷신 켜기/끄기
#include <nds.h>
#include <stdio.h>
#include <string.h>
#include "ui.h"
#include "ui_skin.h"
#include "view.h"
#include "net.h"
#include "story.h"
#include "strutil.h"
#include "voice.h"

#define LOG_N 40
static char logs[LOG_N][150];
static int nlog;
static bool dec_on;
static Decision dec;
static int dec_sel;
static float dec_t;
static bool dirty;
// 랠리는 서브 전에 통째로 계산된다. 그래서 랠리가 바꾸는 값(기록·체력·간파한 버릇·읽힌 정도)은 M 에서 바로 읽으면 결과가 미리 새어 나온다.
// 이 화면은 점수가 난 순간에 옮겨 적은 값만 보여 준다 (ui_sync)
static struct {
    Player roster[2][MAX_ROSTER];
    struct { uint16_t known[MAX_ROSTER]; uint8_t evidence[MAX_ROSTER][H_COUNT], ctr_pi, ctr_h, hit, miss; } co[2];
    float seen[2][3], shot_seen[2][MAX_ROSTER][3];
} V;
void ui_sync(void) {
    for (int t = 0; t < 2; t++) {
        const Coach *c = &M.teams[t].coach;
        memcpy(V.roster[t], M.teams[t].roster, sizeof(V.roster[t]));
        memcpy(V.co[t].known, c->known, sizeof(c->known)); memcpy(V.co[t].evidence, c->evidence, sizeof(c->evidence));
        V.co[t].ctr_pi = c->ctr_pi; V.co[t].ctr_h = c->ctr_h; V.co[t].hit = c->ctr_hit; V.co[t].miss = c->ctr_miss;
    }
    _Static_assert(sizeof(V.seen) == sizeof(M.seen) && sizeof(V.shot_seen) == sizeof(M.shot_seen), "버릇 표의 크기가 다르다");
    memcpy(V.seen, M.seen, sizeof(V.seen)); memcpy(V.shot_seen, M.shot_seen, sizeof(V.shot_seen));
    dirty = true;
}
static bool shown_knows(int t, int pi, int h) { return V.co[t].known[pi] >> h & 1; }
static int card_team = -1, card_pi = -1;
static bool board_on;
static int board_sel;   // 작전판 십자키 커서 (regs 인덱스)
enum { TAB_SERVE, TAB_ATTACK, TAB_COURSE, TAB_DEFENSE, TAB_HABIT, TAB_SUB, TAB_COUNT };
static int board_tab;   // 작전판 탭
static int sub_out = -1, sub_in = -1, sub_kind = SK_NOW, sub_from;   // 교체 탭에서 고르는 중인 것 (sub_from: 0 바로, 1 15점, 2 20점)
static char toast[80];
static int toast_t;
static bool dirty = true;   // 바뀐 게 있을 때만 다시 그린다

bool ui_take_dirty(void) {
    bool d = dirty || toast_t > 0 || (dec_on && dec_t < 40);
    dirty = false;
    return d;
}

void ui_init(void) { nlog = 0; sub_out = sub_in = -1; sub_kind = SK_NOW; }
void ui_clear_log(void) { nlog = 0; }

void ui_log(const char *s) {
    dirty = true;
    if (nlog == LOG_N) { memmove(logs[0], logs[1], sizeof(logs[0]) * (LOG_N - 1)); nlog--; }
    str_put(logs[nlog++], sizeof(logs[0]), s);
}

void ui_show_decision(const Decision *d) { dec = *d; dec_on = true; dec_sel = 0; dec_t = 0; card_team = -1; dirty = true; }
void ui_hide_decision(void) { dec_on = false; dirty = true; }
void ui_show_card(int team, int pi) { card_team = team; card_pi = pi; dirty = true; }
void ui_hide_card(void) { card_team = -1; dirty = true; }

static bool leave_ask;
static void set_toast(const char *s) { leave_ask = false; str_put(toast, sizeof(toast), s); toast_t = 90; }
void ui_toast(const char *s) { set_toast(s); dirty = true; }

// ─────────────────────────────── 버튼 막대

typedef struct { int x, w; } Btn;
static const Btn BTN[4] = {{2, 56}, {61, 62}, {126, 66}, {195, 59}};
#define BTN_Y 168
#define BTN_H 23

static void btn_draw(Canvas *c, int i, const char *label, bool lit) {
    // 노랑은 "지금 눌러야 할 것"(계속)에만. 켜진 기능은 팀 색, 컷신은 작은 등으로 알린다
    static const uint8_t IC[4] = {IC_FAST, IC_BOARD, IC_SKIP, IC_FILM};
    int h = view_me;
    bool go = i == 2 && lit, on = lit && i < 2;
    uint8_t face = go ? C_GOLD : on ? (h == 0 ? C_T0 : C_T1) : C_BTN, fg = go ? C_BLACK : on ? cv_ink(M.teams[h].rgb) : (i == 3 && !lit ? C_DIM : C_WHITE);
    cv_button(c, BTN[i].x, BTN_Y, BTN[i].w, BTN_H, face);
    int tw = text_w(&FONT_COND, label) + 12, x = BTN[i].x + (BTN[i].w - tw) / 2;
    cv_icon(c, x, BTN_Y + 6, IC[i], go || on ? fg : i == 3 && lit ? C_GREEN : C_DIM);
    cv_text(c, &FONT_COND, x + 12, BTN_Y + 4, label, fg, 0);   // 버튼 막대는 좁은 글씨 (스토리 화면과 같게)
}

static void cycle_speed(void) {
    float s = view_speed();
    view_set_speed(s >= 4 ? 1 : s * 2);
}

static void do_skip(void) {
    if (view_over()) {
        board_on = false; dec_on = false; card_team = -1;
        if (story_in_story_match()) story_match_done();   // 스토리 경기: 이야기로 돌아간다
        else story_free_again();   // 일반 대전: 팀 고르기로
        return;
    }
    if (net_on()) {      // 온라인에서는 건너뛰기 대신 나가기: 잘못 눌러 끊기지 않게 두 번
        if (toast_t > 0 && leave_ask) { leave_ask = false; board_on = false; dec_on = false; card_team = -1; story_free_again(); return; }
        set_toast("한 번 더 누르면 경기에서 나간다"); leave_ask = true;
        return;
    }
    view_skip_set();
}

// ─────────────────────────────── 작전판

static const float RISK[3] = {0.25f, 0.5f, 0.8f}, TEMPO[3] = {0.3f, 0.55f, 0.8f}, ACE[3] = {0.25f, 0.5f, 0.8f};
static int nearest_idx(float v, const float *a, int n) {
    int b = 0;
    for (int i = 1; i < n; i++) if (absf(a[i] - v) < absf(a[b] - v)) b = i;
    return b;
}

#define BX0 4
#define BY0 32
#define BS 12   // 1m = 12px

static int zf_x(float zf) { return BX0 + (int)((9 - zf) * BS); }
static int d_y(float d) { return BY0 + (int)(d * BS); }

typedef struct { int x, y, w, h, kind, val; } Region;
static Region regs[40];
static int nregs;
static void reg(int x, int y, int w, int h, int kind, int val) {
    if (nregs < 40) regs[nregs++] = (Region){x, y, w, h, kind, val};
}
enum { RG_ZONE, RG_PLAYER, RG_RISK, RG_TEMPO, RG_ACE, RG_BLOCK, RG_MARK, RG_AUTO, RG_DEF, RG_RCV, RG_TAB, RG_ROUTE, RG_COVER, RG_SOUT, RG_SIN, RG_SKIND, RG_SFROM, RG_SOK, RG_SDEL, RG_SAUTO, RG_SGO, RG_COURSE, RG_TIPS, RG_VERSUS, RG_ROUGH, RG_AIM, RG_WATCH, RG_CTR };

// 선택 줄: 이름 + 같은 너비 버튼 n개 (w: 줄 전체 너비)
static void seg(Canvas *c, int x, int y, int w, const char *label, const char *const *opts, int n, int cur, int kind) {
    uint8_t tc = view_me == 0 ? C_T0 : C_T1, ink = cv_ink(M.teams[view_me].rgb);
    cv_text(c, &FONT_COND, x, y, label, C_DIM, 0);
    int bw = w / n;
    for (int i = 0; i < n; i++) {
        int bx = x + i * bw;
        cv_button(c, bx, y + 12, bw - 3, 16, i == cur ? tc : C_BTN);   // 정해 둔 값은 팀 색, 노랑은 커서에만
        cv_text_c(c, &FONT_COND, bx, bw - 3, y + 14, opts[i], i == cur ? ink : C_WHITE);
        reg(bx, y + 12, bw - 3, 16, kind, i);
    }
}

// 작은 코트 그림 (위에서 본 반쪽, 네트가 위): x0,y0 왼쪽 위, s = 1m 당 픽셀
static void mini_court(Canvas *c, int x0, int y0, int s) {
    cv_rect(c, x0, y0, 9 * s, 9 * s, C_COURT);
    cv_rect(c, x0, y0, 9 * s, 3 * s, C_COURT2);          // 전위 구역은 한 톤 밝게
    cv_frame(c, x0, y0, 9 * s, 9 * s, C_LINE);
    cv_rect(c, x0, y0 + 3 * s, 9 * s, 1, C_LINE);        // 3m 선
    cv_rect(c, x0 - 3, y0 - 1, 9 * s + 6, 3, C_HUD);     // 네트: 흰 띠 + 그물코
    cv_rect(c, x0 - 3, y0 - 2, 9 * s + 6, 2, C_WHITE);
    for (int x = x0 - 2; x < x0 + 9 * s + 3; x += 3) cv_rect(c, x, y0, 1, 2, C_DIM);
}

static void board_tabs(Canvas *c) {
    static const char *TB[TAB_COUNT] = {"서브", "공격", "코스", "수비", "버릇", "교체"};
    uint8_t tc = view_me == 0 ? C_T0 : C_T1, ink = cv_ink(M.teams[view_me].rgb);
    cv_rect(c, 0, 0, 256, 18, C_PANEL);
    cv_text(c, &FONT_REG, 6, 2, "작전판", C_WHITE, 0);
    for (int i = 0; i < TAB_COUNT; i++) {
        int x = 52 + i * 34;
        bool on = board_tab == i;
        cv_rect(c, x, 1, 32, 15, on ? tc : C_BTN);       // 고른 탭은 아래 팀 색 선과 이어진다
        cv_text_c(c, &FONT_COND, x, 32, 3, TB[i], on ? ink : C_DIM);
        reg(x, 1, 32, 16, RG_TAB, i);
    }
    cv_rect(c, 0, 16, 256, 2, tc);
}

// ── 서브 탭: 상대 리시브 대형(탭해서 목표) + 서버·세기·목표
static void board_serve(Canvas *c) {
    int h = view_me, o = 1 - h;
    Coach *co = &M.teams[h].coach;
    char buf[96];
    cv_text(c, &FONT_COND, BX0, 21, "상대 리시브 · 탭해서 목표", C_DIM, 112);
    mini_court(c, BX0, BY0 + 4, BS);
    static const struct { int zone; float z0, z1, d0, d1; const char *lb; } Z[4] = {
        {Z_1, 0, 3, 6, 9, "1"}, {Z_6, 3, 6, 6, 9, "6"}, {Z_5, 6, 9, 6, 9, "5"}, {Z_SHORT, 0, 9, 2, 4.5f, "짧게"},
    };
    for (int i = 0; i < 4; i++) {
        int x0 = zf_x(Z[i].z1), x1 = zf_x(Z[i].z0), y0 = d_y(Z[i].d0) + 4, y1 = d_y(Z[i].d1) + 4;
        bool sel = M.plan_zone[h] == Z[i].zone;
        if (sel) cv_rect(c, x0 + 1, y0 + 1, x1 - x0 - 2, y1 - y0 - 2, C_GOLD_D);
        cv_frame(c, x0, y0, x1 - x0, y1 - y0, sel ? C_GOLD : C_COURT2);
        cv_text(c, &FONT_COND, x0 + 2, y1 - 12, Z[i].lb, sel ? C_GOLD : C_WHITE, 0);
        reg(x0, y0, x1 - x0, y1 - y0, RG_ZONE, Z[i].zone);
    }
    V2 spots[MAX_ROSTER];
    bool has[MAX_ROSTER];
    match_formation_spots(&M, o, spots, has);
    for (int pi = 0; pi < MAX_ROSTER; pi++) {
        if (!has[pi]) continue;
        const Player *p = &M.teams[o].roster[pi];
        int x = zf_x(spots[pi].y), y = d_y(spots[pi].x) + 4;
        int rv = p->a[A_RECEIVE];
        uint8_t ring = rv >= 80 ? C_GREEN : (rv >= 60 ? C_GOLD : C_RED);
        bool rcv = spots[pi].x > 3.5f;   // 리시브 자리(깊은 곳)에 선 선수만 능력 색
        if (M.plan_pi[h] == pi) cv_circle(c, x, y, 9, C_GOLD);
        cv_circle(c, x, y, 7, rcv ? ring : C_GRAY);
        cv_circle(c, x, y, 5, p->pos == POS_L ? C_BLACK : (o == 0 ? C_T0 : C_T1));
        snprintf(buf, sizeof(buf), "%d", p->num);
        cv_text_c(c, &FONT_COND, x - 8, 16, y - 5, buf, C_WHITE);
        if ((p->habits >> H_JUMP_SHY & 1) && shown_knows(h, pi, H_JUMP_SHY)) cv_text(c, &FONT_REG, x + 6, y - 12, "!", C_RED, 0);
        reg(x - 8, y - 8, 16, 16, RG_PLAYER, pi);
    }
    // 오른쪽
    int x = 124, w = 128;
    int c7[7];
    match_court_of(&M, h, c7);
    int nsrv = M.serving == h ? c7[1] : M.lineup[h][1];
    cv_text(c, &FONT_COND, x, 22, M.serving == h ? "서버" : "다음 서버", C_DIM, 0);
    snprintf(buf, sizeof(buf), "%s · %s", M.teams[h].roster[nsrv].name, serve_name(M.teams[h].roster[nsrv].serve_style));
    cv_text(c, &FONT_COND, x, 34, buf, C_WHITE, w);
    static const char *R3[] = {"안전", "보통", "강하게"};
    seg(c, x, 54, w, "서브 세기", R3, 3, nearest_idx(co->serve_risk, RISK, 3), RG_RISK);
    const char *tgt = "감독 자동 판단";
    if (M.plan_pi[h] >= 0) { snprintf(buf, sizeof(buf), "%s 목적타", M.teams[o].roster[M.plan_pi[h]].name); tgt = buf; }
    else if (M.plan_zone[h] >= 0) {
        static const char *ZN[] = {"1번 구역", "5번 구역", "엔드라인 중앙", "짧은 서브", "리시버 사이"};
        tgt = ZN[M.plan_zone[h]];
    }
    cv_text(c, &FONT_COND, x, 92, "서브 목표", C_DIM, 0);
    cv_text(c, &FONT_COND, x, 104, tgt, C_WHITE, w);
    bool seam = M.plan_zone[h] == Z_SEAM;
    cv_button(c, x, 122, 61, 16, seam ? (h == 0 ? C_T0 : C_T1) : C_BTN);
    cv_text_c(c, &FONT_COND, x, 61, 124, "사람 사이로", seam ? cv_ink(M.teams[h].rgb) : C_WHITE);
    reg(x, 122, 61, 16, RG_ZONE, Z_SEAM);
    // 서브 교체로 바로 가기: 서브가 가장 많이 좋아지는 두 선수를 미리 골라 준다 (2026-12-22 사용자 "서브 교체 없녀")
    bool subon = M.sub_plan[h][SK_SERVE].on;
    cv_button(c, x + 64, 122, 61, 16, subon ? (h == 0 ? C_T0 : C_T1) : C_BTN);
    cv_text_c(c, &FONT_COND, x + 64, 61, 124, subon ? "교체 예약됨" : "서브 교체", subon ? cv_ink(M.teams[h].rgb) : C_WHITE);
    reg(x + 64, 122, 61, 16, RG_SGO, 0);
    cv_text(c, &FONT_COND, x, 146, "색: 초록 리시브 강함 · 빨강 약함", C_DIM, w);
}

// ── 공격 탭: 네 줄, 설명은 커서가 있는 줄 것만 맨 아래 한 줄로 (빽빽하지 않게)
static void board_attack(Canvas *c) {
    Coach *co = &M.teams[view_me].coach;
    static const char *T3[] = {"높게", "보통", "빠르게"}, *A3[] = {"고르게", "보통", "에이스"};
    static const char *RT[] = {"자동", "측면", "중앙", "후위"}, *CV[] = {"3-2", "2-3", "최소"};
    static const char *TD[] = {"높은 토스: 안정적, 블로킹이 붙기 쉬움", "보통 템포", "빠른 토스: 블로킹을 따돌림, 토스 범실 위험"};
    static const char *AD[] = {"고르게: 읽히기 어렵다", "보통", "에이스에게 몰아주기: 강하지만 마크에 약함"};
    static const char *RD[] = {"세터가 상황 따라 고른다", "날개 공격 위주 (몰수록 상대가 읽는다)", "속공·시간차 위주 (몰수록 상대가 읽는다)", "파이프·백어택 섞기 (몰수록 상대가 읽는다)"};
    static const char *CD[] = {"3-2: 막힌 공을 가장 잘 살림, 반격 수비 늦음", "2-3: 중간", "최소: 후위 공격·반격 수비 빠름, 막히면 실점"};
    int t = nearest_idx(co->tempo, TEMPO, 3), a = nearest_idx(co->ace_reliance, ACE, 3);
    int rt = co->route % ROUTE_COUNT, cv = co->cover % COVER_COUNT;
    seg(c, 10, 22, 236, "템포", T3, 3, t, RG_TEMPO);
    seg(c, 10, 54, 236, "공격 배분", A3, 3, a, RG_ACE);
    seg(c, 10, 86, 236, "공격 루트", RT, 4, rt, RG_ROUTE);
    seg(c, 10, 118, 236, "공격 커버", CV, 3, cv, RG_COVER);
    // 커서가 있는 줄의 설명 (터치로만 고를 때는 마지막에 바꾼 줄)
    int k = board_sel < nregs ? regs[board_sel].kind : RG_TEMPO;
    char seen[80];      // 상대 블로커가 보는 우리 토스 버릇: 몰린 쪽일수록 읽힌다
    const float *sv = V.seen[view_me];
    snprintf(seen, sizeof(seen), "상대가 보는 우리 버릇 · 왼쪽 %d 가운데 %d 오른쪽 %d", (int)(sv[0] * 100 + .5f), (int)(sv[1] * 100 + .5f), (int)(sv[2] * 100 + .5f));
    const char *d = k == RG_ACE ? AD[a] : (k == RG_ROUTE ? (rt == ROUTE_AUTO ? seen : RD[rt]) : (k == RG_COVER ? CD[cv] : TD[t]));
    if (k != RG_ROUTE) d = k == RG_TEMPO ? seen : d;
    if (toast_t <= 0) cv_text(c, &FONT_COND, 10, 151, d, C_WHITE, 236);   // 바꾼 직후엔 알림이 같은 자리에 뜬다
}

// ── 코스 탭: 때리는 사람에게 하는 지시. 0 은 모두 선수에게 맡긴다
static const char *const CRS_D[CRS_COUNT] = {"선수가 수비를 보고 고른다", "크로스 위주: 공격 쪽으로 몰린 수비에 강함 · 읽힌다", "직선 위주: 블로커 옆을 뚫는다 · 몰수록 읽힌다", "길게: 한 명이 앞으로 나온 수비에 강함 · 범실 늘어남"};
static const char *const TIP_D[TIP_COUNT] = {"선수에게 맡긴다", "금지: 끝까지 강타 · 수비가 뒤에서 기다린다", "자주: 뒤를 넓게 선 수비에 강함 · 읽히면 쉬운 공"};
static const char *const BVS_D[BVS_COUNT] = {"선수에게 맡긴다", "뚫기: 손을 피하지 않고 강하게", "손 노리기: 맞혀서 밖으로 · 빗맞으면 범실"};
static const char *const RGH_D[ROUGH_COUNT] = {"선수에게 맡긴다", "안전: 넘기고 수비로 버틴다", "강타: 득점을 노린다 · 범실 늘어남"};
static void board_course(Canvas *c) {
    int h = view_me, o = 1 - h;
    Coach *co = &M.teams[h].coach;
    static const char *A4[] = {"맡김", "크로스", "직선", "길게"}, *T3[] = {"맡김", "금지", "자주"}, *V3b[] = {"맡김", "뚫기", "손노리기"}, *R3b[] = {"맡김", "안전", "강타"};
    int crs = co->course % CRS_COUNT, tp = co->tips % TIP_COUNT, vs = co->versus % BVS_COUNT, rg = co->rough % ROUGH_COUNT;
    seg(c, 10, 22, 236, "강타 코스", A4, 4, crs, RG_COURSE);
    seg(c, 10, 54, 116, "연타·페인트", T3, 3, tp, RG_TIPS);
    seg(c, 130, 54, 116, "블로커 앞에서", V3b, 3, vs, RG_VERSUS);
    seg(c, 10, 86, 116, "토스가 나쁠 때", R3b, 3, rg, RG_ROUGH);
    cv_text(c, &FONT_COND, 130, 86, "공격 목적타", C_DIM, 0);
    char buf[96], aimd[96];
    const Player *ap = co->aim ? &M.teams[o].roster[co->aim - 1] : NULL;
    if (ap) snprintf(buf, sizeof(buf), "%d %s · 디그 %d", ap->num, ap->name, ap->a[A_DIG]); else snprintf(buf, sizeof(buf), "없음");
    cv_button(c, 130, 98, 113, 16, ap ? (h == 0 ? C_T0 : C_T1) : C_BTN);
    cv_text_c(c, &FONT_COND, 130, 113, 100, buf, ap ? cv_ink(M.teams[h].rgb) : C_WHITE);
    reg(130, 98, 113, 16, RG_AIM, 0);
    // 상대가 보는 우리 코스 버릇 (지금 코트에 선 공격수 평균)
    int c7[7], n = 0; float s[3] = {0};
    match_court_of(&M, h, c7);
    for (int pos = 1; pos <= 6; pos++) { int p = M.teams[h].roster[c7[pos]].pos; if (p == POS_S || p == POS_L) continue; for (int k = 0; k < 3; k++) s[k] += V.shot_seen[h][c7[pos]][k]; n++; }
    float sum = maxf(s[0] + s[1] + s[2], 0.01f);
    cv_text(c, &FONT_COND, 10, 121, "상대가 보는 우리 코스", C_DIM, 0);
    static const char *LB[3] = {"크로스", "직선", "앞"};
    for (int k = 0; k < 3; k++) {
        int x = 10 + k * 79, v = (int)(s[k] / sum * 100 + .5f);
        cv_text(c, &FONT_COND, x, 134, LB[k], C_WHITE, 0);
        cv_gauge(c, x + 32, 138, 24, 5, 24 * v / 100, v >= 60 ? C_RED : v >= 45 ? C_GOLD : C_GREEN, C_BTN);
        snprintf(buf, sizeof(buf), "%d", v); cv_text(c, &FONT_COND, x + 59, 134, buf, C_WHITE, 0);
    }
    snprintf(aimd, sizeof(aimd), ap ? "%s 옆으로 때린다 · 몰아 쓰면 옆에서 도와준다" : "누를 때마다 디그가 약한 상대부터 고른다", ap ? ap->name : "");
    int k = board_sel < nregs ? regs[board_sel].kind : RG_COURSE;
    const char *d = k == RG_TIPS ? TIP_D[tp] : k == RG_VERSUS ? BVS_D[vs] : k == RG_ROUGH ? RGH_D[rg] : k == RG_AIM ? aimd : CRS_D[crs];
    if (toast_t <= 0) cv_text(c, &FONT_COND, 10, 151, d, C_WHITE, 236);
}

// ── 수비 탭: 우리 수비 대형 그림 + 대형·리시브·블로킹·마크
// 대형의 장단점 (규격 E9·E10): 엔진의 값(engine.c "대형의 크기")과 같은 짝이다. 고치면 같이 고친다. 폭은 text-check 가 잰다
#define DEF_D_W 104
static const char *const DEF_D[DEF_COUNT][2] = {{"강타에 강함", "블록 뒤 페인트 약함"}, {"직선 강타에 강함", "크로스 강타 약함"}, {"페인트·연타에 강함", "깊은 강타 약함"}};
static const char *const DEF_MSG[DEF_COUNT] = {"페리미터: 강타에 강하고 페인트에 약함", "로테이션: 직선에 강하고 크로스에 약함", "미들업: 페인트에 강하고 깊은 강타에 약함"};
static const char *const RCV_MSG[RCV_COUNT] = {"리시브 3인: 속공이 늘고 에이스를 더 먹는다", "리시브 4인: 가운데", "리시브 5인: 에이스가 줄고 공격이 느리다"};
static const char *const SEAM_MSG = "사이로: 셋이 받는 상대에 강함 · 범실 늘어남";      // 규격 E12
static void board_defense(Canvas *c) {
    int h = view_me, o = 1 - h;
    Coach *co = &M.teams[h].coach;
    char buf[64];
    // 왼쪽: 우리 코트 수비 대형 (블로커 둘은 네트, 나머지는 고른 대형 자리)
    const int S = 11, X0 = 8, Y0 = 34;
    cv_text(c, &FONT_COND, X0, 21, "우리 수비 대형", C_DIM, 0);
    mini_court(c, X0, Y0, S);
    #define MX(yy) (X0 + (int)((9 - (yy)) * S))
    #define MY(xx) (Y0 + (int)((xx) * S))
    for (int k = 0; k < 2; k++) { int bx = MX(k ? 3.0f : 6.0f), by = MY(0.5f); cv_circle(c, bx, by, 5, C_GRAY); cv_text_c(c, &FONT_COND, bx - 8, 16, by - 5, "B", C_WHITE); }
    static const int SL[4] = {4, 1, 5, 6};   // 블로킹 안 뜬 전위(왼쪽 앞으로 가정) + 후위 셋
    static const char *LB[4] = {"전", "1", "5", "6"};
    for (int k = 0; k < 4; k++) {
        V2 v = match_def_spot(&M, h, SL[k]);
        int x = MX(v.y), y = MY(v.x);
        bool up = v.x < 4.0f && SL[k] != 4;   // 블록 뒤로 올라온 후위
        cv_circle(c, x, y, 6, up ? C_GOLD : (h == 0 ? C_T0 : C_T1));
        cv_text_c(c, &FONT_COND, x - 8, 16, y - 5, LB[k], up ? C_BLACK : C_WHITE);
    }
    #undef MX
    #undef MY
    int d = co->defense % DEF_COUNT;
    cv_text(c, &FONT_COND, X0, Y0 + 9 * S + 3, DEF_D[d][0], C_GREEN, DEF_D_W);
    cv_text(c, &FONT_COND, X0, Y0 + 9 * S + 15, DEF_D[d][1], C_RED, DEF_D_W);
    // 오른쪽
    int x = 118, w = 134;
    static const char *D3[] = {"페리미터", "로테이션", "미들업"}, *V3n[] = {"3인", "4인", "5인"}, *B2[] = {"리드", "커밋"};
    seg(c, x, 21, w, "수비 대형", D3, 3, d, RG_DEF);
    seg(c, x, 53, w, "서브 리시브 인원", V3n, 3, co->receive % RCV_COUNT, RG_RCV);
    seg(c, x, 85, w, "블로킹", B2, 2, co->block_commit ? 1 : 0, RG_BLOCK);
    cv_text(c, &FONT_COND, x, 117, "집중 마크 (블로킹)", C_DIM, 0);
    const char *mk = co->focus_manual && co->focus >= 0 ? M.teams[o].roster[co->focus].name : "자동 (분석)";
    snprintf(buf, sizeof(buf), "%s", mk);
    cv_button(c, x, 129, w - 3, 16, co->focus_manual ? (h == 0 ? C_T0 : C_T1) : C_BTN);
    cv_text_c(c, &FONT_COND, x, w - 3, 131, buf, co->focus_manual ? cv_ink(M.teams[h].rgb) : C_WHITE);
    reg(x, 129, w - 3, 16, RG_MARK, 0);
}

// ── 버릇 탭: 왼쪽 이름 = 지켜보기, 오른쪽 읽은 버릇 = 대비하기, 아래 = 읽힌 우리 버릇 (코치가 알아서 참게 한다)
static void board_habit(Canvas *c) {
    int h = view_me, o = 1 - h, c7[7];
    const Coach *co = &M.teams[h].coach;
    const uint8_t tc = h == 0 ? C_T0 : C_T1, ink = cv_ink(M.teams[h].rgb);
    char buf[96], d[110];
    cv_text(c, &FONT_COND, 6, 20, co->watch_manual ? "지켜볼 상대" : "코치가 보는 중", C_DIM, 0);
    cv_text(c, &FONT_COND, 88, 20, "읽은 버릇 · 누르면 대비", C_DIM, 0);
    match_court_of(&M, o, c7);
    const int need = match_habit_need(co);
    for (int i = 0; i < 6; i++) {
        const int pi = c7[i + 1], y = 33 + i * 16;
        const Player *p = &M.teams[o].roster[pi];
        const bool eye = co->watch == pi + 1 && co->watch_manual, auto_eye = co->watch == pi + 1 && !co->watch_manual;      // 코치가 고른 선수는 테두리만
        cv_button(c, 4, y, 78, 14, eye ? tc : C_BTN);
        if (auto_eye) cv_round_frame(c, 4, y, 78, 14, 2, tc);
        snprintf(buf, sizeof(buf), "%d %s", p->num, p->name);
        cv_text_c(c, &FONT_COND, 4, 78, y + 1, buf, eye ? ink : C_WHITE);
        reg(4, y, 78, 14, RG_WATCH, pi);
        int x = 88;
        for (int k = 0; k < H_COUNT; k++) {
            const int ev = V.co[h].evidence[pi][k];
            if (shown_knows(h, pi, k)) {
                const bool on = co->ctr_pi == pi + 1 && co->ctr_h == k;
                const int w = text_w(&FONT_COND, HABITS[k].name) + 8;
                if (x + w > 254) break;
                cv_button(c, x, y, w, 14, on ? tc : C_BTN);
                cv_text(c, &FONT_COND, x + 4, y + 1, HABITS[k].name, on ? ink : C_GOLD, 0);
                reg(x, y, w, 14, RG_CTR, pi * 16 + k);
                x += w + 3;
            } else if (ev) {      // 단서만 있다: 어떤 때의 버릇인지만 보인다
                snprintf(buf, sizeof(buf), "%s ?", HABITS[k].role);
                const int w = text_w(&FONT_COND, buf);
                if (x + w + 28 > 254) break;
                cv_text(c, &FONT_COND, x, y + 1, buf, C_DIM, 0);
                cv_gauge(c, x + w + 3, y + 5, 20, 5, 20 * mini(ev, need) / need, C_GOLD, C_BTN);
                x += w + 29;
            }
        }
        if (x == 88) cv_text(c, &FONT_COND, x, y + 1, "-", C_BTN_LINE, 0);
    }
    int m7[7], n = 0;
    match_court_of(&M, h, m7);
    for (int pos = 1; pos <= 6; pos++) n += V.co[o].known[m7[pos]] != 0;
    if (co->hold) snprintf(buf, sizeof(buf), "%s 참는 중", M.teams[h].roster[co->hold - 1].name);
    else if (n) snprintf(buf, sizeof(buf), "%d명 · 당하면 코치가 참게 한다", n);
    else snprintf(buf, sizeof(buf), "아직 없다");
    cv_text(c, &FONT_COND, 6, 133, "읽힌 우리 버릇", C_DIM, 0);
    cv_text(c, &FONT_COND, 88, 133, buf, co->hold ? C_GOLD : n ? C_WHITE : C_DIM, 164);
    const Region *r = &regs[board_sel < nregs ? board_sel : 0];
    if (r->kind == RG_CTR && co->ctr_pi == r->val / 16 + 1 && co->ctr_h == r->val % 16) {
        const bool same = V.co[h].ctr_pi == co->ctr_pi && V.co[h].ctr_h == co->ctr_h;      // 방금 새로 걸었으면 0 부터
        snprintf(d, sizeof(d), "대비 중: 맞음 %d · 빗나감 %d", same ? V.co[h].hit : 0, same ? V.co[h].miss : 0);
    }
    else if (r->kind == RG_CTR) snprintf(d, sizeof(d), "%s · 다르게 오면 뚫린다", HABITS[r->val % 16].counter);
    else snprintf(d, sizeof(d), "맡겨 두면 된다 · 대비는 지시 카드로도 나온다");
    if (toast_t <= 0) cv_text(c, &FONT_COND, 6, 151, d, C_WHITE, 246);
}

static bool sub_ready;
// ── 교체 탭: 왼쪽 코트 여섯에서 나갈 선수, 오른쪽 벤치에서 들어올 선수, 아래에서 언제 바꿀지
static const char *const SUB_WHY[SUB_WHY_COUNT] = {"", "이번 세트 교체를 다 썼다", "코트에 없는 선수", "이미 코트에 있다", "이번 세트에 더 못 바꾼다", "짝이 된 선수와만 다시 바꾼다"};
static const char *const SK_NAME[SK_COUNT] = {"지금 교체", "서브 교체", "블로킹 교체", "수비 교체"};
static const uint8_t SUB_FROM[3] = {0, 15, 20};
static void sub_row(Canvas *c, int x, int y, int w, int pi, bool on, bool dim, int kind) {
    const Player *p = &V.roster[view_me][pi];
    char buf[8];
    static const char *const PS[5] = {"세", "OH", "MB", "OP", "리"};
    cv_round(c, x, y, w, 13, 1, on ? C_GOLD : C_CARD);
    if (!on) cv_rect(c, x, y, 2, 13, dim ? C_BTN : (view_me == 0 ? C_T0 : C_T1));
    uint8_t fg = on ? C_BLACK : (dim ? C_BTN_LINE : C_WHITE), sg = on ? C_BLACK : (dim ? C_BTN_LINE : C_DIM);
    cv_text(c, &FONT_COND, x + 6, y + 1, PS[p->pos], sg, 0);
    cv_text(c, &FONT_COND, x + 24, y + 1, p->name, fg, 46);
    snprintf(buf, sizeof(buf), "%d", match_sub_skill(&M, view_me, pi, kind));
    cv_text_r(c, &FONT_REG, x + 88, y, buf, fg);
    cv_gauge(c, x + 92, y + 5, 29, 4, 29 * p->energy / 100, dim ? C_BTN_LINE : (p->energy > 60 ? C_GREEN : (p->energy > 35 ? C_ORN : C_RED)), C_BTN);
}
static void board_sub(Canvas *c) {
    int h = view_me;
    const Team *tm = &M.teams[h];
    char buf[96];
    static const char *const SKN[SK_COUNT] = {"종합", "서브", "블로킹", "수비"};
    bool on_now = false;
    for (int i = 0; i < 6; i++) on_now |= M.lineup[h][i] == sub_out;
    if (!on_now) sub_out = -1;                                   // 고르는 사이 코트에서 나갔다
    snprintf(buf, sizeof(buf), "코트 · 남은 교체 %d", tm->subs_left);
    cv_text(c, &FONT_COND, 6, 19, buf, C_DIM, 0);
    snprintf(buf, sizeof(buf), "벤치 · %s 능력", SKN[sub_kind]);
    cv_text(c, &FONT_COND, 133, 19, buf, C_DIM, 0);
    for (int i = 0; i < 6; i++) {                                // 서브 차례 순서 그대로
        int pi = M.lineup[h][i], y = 32 + i * 14;
        sub_row(c, 4, y, 122, pi, pi == sub_out, false, sub_kind);
        reg(4, y, 122, 13, RG_SOUT, pi);
    }
    for (int pi = 0, n = 0; pi < tm->n && n < 6; pi++) {
        bool bench = pi != tm->libero;
        for (int i = 0; i < 6; i++) bench &= M.lineup[h][i] != pi;
        if (!bench) continue;
        int y = 32 + n++ * 14;
        sub_row(c, 131, y, 122, pi, pi == sub_in, sub_out >= 0 && match_sub_check(&M, h, sub_out, pi) != SUB_OK, sub_kind);
        reg(131, y, 122, 13, RG_SIN, pi);
    }
    for (int k = 0; k < SK_COUNT; k++) {
        cv_button(c, 4 + k * 62, 117, 60, 15, k == sub_kind ? (h == 0 ? C_T0 : C_T1) : C_BTN);
        cv_text_c(c, &FONT_COND, 4 + k * 62, 60, 118, SK_NAME[k], k == sub_kind ? cv_ink(tm->rgb) : C_WHITE);
        reg(4 + k * 62, 117, 60, 15, RG_SKIND, k);
    }
    if (sub_kind != SK_NOW) {
        static const char *const FR[3] = {"바로", "15점부터", "20점부터"};
        for (int k = 0; k < 3; k++) {
            cv_button(c, 4 + k * 50, 134, 48, 15, k == sub_from ? (h == 0 ? C_T0 : C_T1) : C_BTN);
            cv_text_c(c, &FONT_COND, 4 + k * 50, 48, 135, FR[k], k == sub_from ? cv_ink(tm->rgb) : C_WHITE);
            reg(4 + k * 50, 134, 48, 15, RG_SFROM, k);
        }
    } else {
        cv_button(c, 4, 134, 148, 15, C_BTN);
        cv_text_c(c, &FONT_COND, 4, 148, 135, M.sub_manual[view_me] ? "지친 선수 자동 교체: 끔" : "지친 선수 자동 교체: 켬", C_WHITE);
        reg(4, 134, 148, 15, RG_SAUTO, 0);
    }
    const SubPlan *sp = &M.sub_plan[h][sub_kind];
    bool has = sub_kind != SK_NOW && sp->on, ready = sub_out >= 0 && sub_in >= 0 && match_sub_check(&M, h, sub_out, sub_in) == SUB_OK;
    cv_button(c, 154, 134, 60, 15, ready ? C_GOLD : C_BTN);
    cv_text_c(c, &FONT_COND, 154, 60, 135, sub_kind == SK_NOW ? "교체한다" : "예약한다", ready ? C_BLACK : C_BTN_LINE);
    reg(154, 134, 60, 15, RG_SOK, 0);
    if (has) {
        cv_button(c, 216, 134, 36, 15, C_BTN);
        cv_text_c(c, &FONT_COND, 216, 36, 135, "취소", C_RED);
        reg(216, 134, 36, 15, RG_SDEL, 0);
    }
    // 맨 아래 한 줄: 안 되는 까닭 > 이 종류의 예약 > 설명
    static const char *const HELP[SK_COUNT] = {"나갈 선수와 들어올 선수를 고른다", "서브 차례에 들어가 서브권을 잃으면 돌아온다", "전위로 올라오면 들어가 후위로 가면 돌아온다", "후위로 가면 들어가 전위로 오면 돌아온다"};
    uint8_t col = C_DIM;
    int w = sub_out >= 0 && sub_in >= 0 ? match_sub_check(&M, h, sub_out, sub_in) : SUB_OK;
    if (sub_kind == SK_NOW && M.sub_req[h][0]) {
        snprintf(buf, sizeof(buf), "이번 랠리 뒤: %s → %s", tm->roster[M.sub_req[h][0] - 1].name, tm->roster[M.sub_req[h][1] - 1].name); col = C_GOLD;
    } else if (w != SUB_OK) { snprintf(buf, sizeof(buf), "%s", SUB_WHY[w]); col = C_RED; }
    else if (has) {
        snprintf(buf, sizeof(buf), "예약 %s → %s · %s", tm->roster[sp->out].name, tm->roster[sp->in].name, sp->active ? "들어가 있다" : sp->done ? "이번 세트엔 썼다" : sp->from ? (sp->from == 15 ? "15점부터" : "20점부터") : "차례가 오면"); col = C_GOLD;
    } else snprintf(buf, sizeof(buf), "%s", HELP[sub_kind]);
    if (toast_t <= 0) cv_text(c, &FONT_COND, 6, 152, buf, col, 246);
    if (sub_ready) { sub_ready = false; for (int i = 0; i < nregs; i++) if (regs[i].kind == RG_SOK) board_sel = i; }
}

static void draw_board(Canvas *c) {
    nregs = 0;
    cv_rect(c, 0, 0, 256, 166, C_HUD);
    board_tabs(c);
    if (board_tab == TAB_SERVE) board_serve(c);
    else if (board_tab == TAB_ATTACK) board_attack(c);
    else if (board_tab == TAB_COURSE) board_course(c);
    else if (board_tab == TAB_DEFENSE) board_defense(c);
    else if (board_tab == TAB_HABIT) board_habit(c);
    else board_sub(c);
    // 십자키 커서
    if (board_sel >= nregs) board_sel = 0;
    if (nregs > 0) {
        Region *r = &regs[board_sel];
        cv_round_frame(c, r->x - 1, r->y - 1, r->w + 2, r->h + 2, 2, C_GOLD);
    }
}

// 십자키: 지금 칸에서 그 방향에 있는 가장 가까운 칸으로
static void board_move(int dx, int dy) {
    if (nregs == 0) return;
    Region *c = &regs[board_sel];
    float cx = c->x + c->w * 0.5f, cy = c->y + c->h * 0.5f;
    int best = -1;
    float bd = 1e9f;
    for (int i = 0; i < nregs; i++) {
        if (i == board_sel) continue;
        float ox = regs[i].x + regs[i].w * 0.5f - cx, oy = regs[i].y + regs[i].h * 0.5f - cy;
        float along = ox * dx + oy * dy, across = absf(ox * dy) + absf(oy * dx);
        if (along <= 2) continue;
        float d = along + across * 2.5f;
        if (d < bd) { bd = d; best = i; }
    }
    if (best >= 0) board_sel = best;
}

static void board_click(int kind, int val) {
    int h = view_me, o = 1 - h;
    Coach *co = &M.teams[h].coach;
    char buf[112];   // " ▶ 작전판 · " + 토스트(80) 가 들어가게
    switch (kind) {
    case RG_ZONE:
        if (M.plan_zone[h] == val) M.plan_zone[h] = -1;
        else { M.plan_zone[h] = val; M.plan_pi[h] = -1; }
        set_toast(M.plan_zone[h] < 0 ? "서브 목표: 자동" : M.plan_zone[h] == Z_SEAM ? SEAM_MSG : "서브 목표 구역 지정");
        break;
    case RG_PLAYER:
        if (M.plan_pi[h] == val) M.plan_pi[h] = -1;
        else { M.plan_pi[h] = val; M.plan_zone[h] = -1; }
        if (M.plan_pi[h] >= 0) { snprintf(buf, sizeof(buf), "목적타: %s", M.teams[o].roster[val].name); set_toast(buf); }
        else set_toast("서브 목표: 자동");
        break;
    case RG_TAB: board_tab = val; dirty = true; return;
    case RG_SGO: {
        const SubPlan *p = &M.sub_plan[h][SK_SERVE];
        board_tab = TAB_SUB; sub_kind = SK_SERVE; sub_from = 0; sub_out = sub_in = -1;
        // 서브가 가장 많이 좋아지는 짝을 골라 둔다
        for (int i = 0, best = -999; !p->on && i < 6; i++)
            for (int pi = 0; pi < M.teams[h].n; pi++) {
                int out = M.lineup[h][i];
                if (match_sub_check(&M, h, out, pi) != SUB_OK) continue;
                int v = match_sub_skill(&M, h, pi, SK_SERVE) - match_sub_skill(&M, h, out, SK_SERVE);
                if (v > best) { best = v; sub_in = pi; sub_out = out; }
            }
        sub_ready = true;      // 커서를 "예약한다"에
        dirty = true; return;
    }
    case RG_SOUT: sub_out = sub_out == val ? -1 : val; dirty = true; return;   // 고르는 동안은 알림·기록을 남기지 않는다
    case RG_SIN: sub_in = sub_in == val ? -1 : val; dirty = true; return;
    case RG_SKIND: sub_kind = val; dirty = true; return;
    case RG_SFROM: sub_from = val; dirty = true; return;
    case RG_SAUTO: M.sub_manual[view_me] = !M.sub_manual[view_me]; set_toast(M.sub_manual[view_me] ? "자동 교체 끔: 내가 직접 바꾼다" : "자동 교체 켬"); break;
    case RG_SDEL: {
        SubPlan *p = &M.sub_plan[h][sub_kind];
        if (p->active) { set_toast("들어가 있다 · 차례가 끝나면 돌아온다"); return; }
        p->on = false; set_toast("교체 예약 취소"); break;
    }
    case RG_SOK: {
        if (sub_out < 0 || sub_in < 0) { set_toast("나갈 선수와 들어올 선수를 고르세요"); return; }
        int w = match_sub_check(&M, h, sub_out, sub_in);
        if (w != SUB_OK) { set_toast(SUB_WHY[w]); return; }
        const char *a = M.teams[h].roster[sub_out].name, *b = M.teams[h].roster[sub_in].name;
        if (sub_kind == SK_NOW) {
            M.sub_req[h][0] = sub_out + 1; M.sub_req[h][1] = sub_in + 1;
            snprintf(buf, sizeof(buf), "이번 랠리 뒤 교체: %s → %s", a, b);
        } else {
            if (M.sub_plan[h][sub_kind].active) { set_toast("이미 들어가 있는 예약이 있다"); return; }
            M.sub_plan[h][sub_kind] = (SubPlan){.out = sub_out, .in = sub_in, .from = SUB_FROM[sub_from], .on = true};
            snprintf(buf, sizeof(buf), "%s 예약: %s → %s", SK_NAME[sub_kind], a, b);
        }
        set_toast(buf); sub_out = sub_in = -1;
        break;
    }
    case RG_ROUTE: co->route = val; { static const char *m2[] = {"공격 루트: 자동", "공격 루트: 측면", "공격 루트: 중앙", "공격 루트: 후위"}; set_toast(m2[val]); } break;
    case RG_COVER: co->cover = val; { static const char *m2[] = {"공격 커버: 3-2", "공격 커버: 2-3", "공격 커버: 최소"}; set_toast(m2[val]); } break;
    case RG_COURSE: co->course = val; { static const char *m2[] = {"강타 코스: 맡김", "강타 코스: 크로스", "강타 코스: 직선", "강타 코스: 길게"}; set_toast(m2[val]); } break;
    case RG_TIPS: co->tips = val; { static const char *m2[] = {"연타·페인트: 맡김", "연타·페인트 금지", "연타·페인트 자주"}; set_toast(m2[val]); } break;
    case RG_VERSUS: co->versus = val; { static const char *m2[] = {"블로커 앞에서: 맡김", "블로커 앞에서: 뚫기", "블로커 앞에서: 손 노리기"}; set_toast(m2[val]); } break;
    case RG_ROUGH: co->rough = val; { static const char *m2[] = {"나쁜 토스: 맡김", "나쁜 토스: 안전하게", "나쁜 토스: 강타"}; set_toast(m2[val]); } break;
    case RG_AIM: {      // 누를 때마다 디그가 약한 순서로 다음 선수. 끝까지 가면 없음
        int c7[7], list[7], n = 0, cur = -1;
        match_court_of(&M, o, c7);
        for (int pos = 1; pos <= 6; pos++) list[n++] = c7[pos];
        for (int i = 1; i < n; i++) for (int j = i; j > 0 && M.teams[o].roster[list[j]].a[A_DIG] < M.teams[o].roster[list[j - 1]].a[A_DIG]; j--) { int t = list[j]; list[j] = list[j - 1]; list[j - 1] = t; }
        for (int i = 0; i < n; i++) if (co->aim == list[i] + 1) cur = i;
        if (cur + 1 >= n) { co->aim = 0; set_toast("공격 목적타: 없음"); }
        else { co->aim = (uint8_t)(list[cur + 1] + 1); snprintf(buf, sizeof(buf), "공격 목적타: %s", M.teams[o].roster[list[cur + 1]].name); set_toast(buf); }
        break;
    }
    case RG_WATCH:
        if (co->watch_manual && co->watch == val + 1) { co->watch_manual = false; co->watch = 0; } else { co->watch_manual = true; co->watch = val + 1; }
        if (co->watch) { snprintf(buf, sizeof(buf), "지켜보기: %s", M.teams[o].roster[val].name); set_toast(buf); } else set_toast("지켜보기: 코치에게 맡김");
        break;
    case RG_CTR: {
        const int pi = val / 16, k = val % 16;
        if (co->ctr_pi == pi + 1 && co->ctr_h == k) { coach_counter(co, -1, 0); set_toast("버릇 대비: 없음"); break; }
        coach_counter(co, pi, k);
        snprintf(buf, sizeof(buf), "대비: %s '%s'", M.teams[o].roster[pi].name, HABITS[k].name); set_toast(buf);
        break;
    }
    case RG_RISK: co->serve_risk = RISK[val]; set_toast("서브 세기 변경"); break;
    case RG_TEMPO: co->tempo = TEMPO[val]; set_toast("템포 변경"); break;
    case RG_ACE: co->ace_reliance = ACE[val]; set_toast("공격 배분 변경"); break;
    case RG_BLOCK: co->block_commit = val == 1; set_toast(val ? "블로킹: 커밋" : "블로킹: 리드"); break;
    case RG_DEF: {
        co->defense = val; set_toast(DEF_MSG[val]); break;
    }
    case RG_RCV: {
        co->receive = val; set_toast(RCV_MSG[val]); break;
    }
    case RG_MARK: {
        int c7[7], list[6], n = 0;
        match_court_of(&M, o, c7);
        for (int pos = 1; pos <= 6; pos++) {
            int pr = M.teams[o].roster[c7[pos]].pos;
            if (pr != POS_L && pr != POS_S) list[n++] = c7[pos];
        }
        int cur = -1;
        for (int i = 0; i < n; i++) if (co->focus_manual && co->focus == list[i]) cur = i;
        if (cur + 1 >= n) { co->focus_manual = false; co->focus = -1; set_toast("집중 마크: 자동"); }
        else { co->focus_manual = true; co->focus = list[cur + 1]; snprintf(buf, sizeof(buf), "집중 마크: %s", M.teams[o].roster[co->focus].name); set_toast(buf); }
        break;
    }
    }
    snprintf(buf, sizeof(buf), " ▶ 작전판 · %s", toast);
    ui_log(buf);
#ifdef SPIKE_NET
    net_sheet(&M);
#endif
}

// ─────────────────────────────── 지시 카드

static int card_x(int i) { return 2 + i * 85; }

// 카드 글: 제목이 세 줄을 넘으면 좁은 글꼴로. 설명은 남는 줄만큼 (줄 수를 돌려준다. c 가 0 이면 재기만)
#define CARD_TW 72
static int card_title(Canvas *c, int x, int y, const Card *cd, int *h) {
    const bool big = cv_text_wrap(NULL, &FONT_REG, 0, 0, CARD_TW, 14, 9, cd->title, 0) <= 3;
    const int n = cv_text_wrap(c, big ? &FONT_REG : &FONT_COND, x, y, CARD_TW, big ? 14 : 12, c ? 3 : 9, cd->title, C_WHITE);
    *h = n * (big ? 14 : 12) + 3;
    return n;
}
#define CARD_ROOM(th) ((145 - 40 - 23 - (th)) / 12)
static void draw_decision(Canvas *c) {
    int h = view_me;
    char buf[40];
    if (dec.timeout) snprintf(buf, sizeof(buf), "작전타임 %d회 남음", M.teams[h].timeouts_left);
    else snprintf(buf, sizeof(buf), "◀▶ 고르고 A");
    cv_title(c, &FONT_REG, 16, dec.title, h == 0 ? C_T0 : C_T1, cv_ink(M.teams[h].rgb), 248 - text_w(&FONT_COND, buf));
    cv_text_r(c, &FONT_COND, 252, 2, buf, C_DIM);
    for (int i = 0; i < dec.ncards; i++) {
        Card *cd = &dec.cards[i];
        int x = card_x(i), y = 19 + (int)(maxf(0, 1 - (dec_t - i * 5) / 10.0f) * 30), w = 82, hh = 145;
        bool sel = i == dec_sel;
        uint8_t cat = !strcmp(cd->cat, "공격") ? C_CAT_ATK : !strcmp(cd->cat, "수비") ? C_CAT_DEF : !strcmp(cd->cat, "서브") ? C_CAT_SRV : C_CAT_MEN;
        cv_rect(c, x, y, w, hh, sel ? C_BTN : C_CARD);
        cv_sash(c, x, y, 39, 19, cat, cat);                           // 분류 색 사선 + 등번호 숫자
        cv_num(c, x + 5, y + 2, i + 1, C_WHITE, 1);
        cv_text(c, &FONT_COND, x + 19, y + 4, cd->cat, C_WHITE, 0);
        if (cd->dur == 0) snprintf(buf, sizeof(buf), "즉시");
        else if (cd->dur >= 99) snprintf(buf, sizeof(buf), cd->id == O_COUNTER ? "계속" : "세트끝");
        else snprintf(buf, sizeof(buf), "%d랠리", cd->dur);
        cv_text_r(c, &FONT_COND, x + w - 4, y + 6, buf, C_DIM);
        int ty = y + 23;
        int th; card_title(c, x + 5, ty, cd, &th); ty += th;
        int room = CARD_ROOM(th);   // 제목이 길면 설명 줄 수를 줄인다
        if (room > 0) cv_text_wrap(c, &FONT_COND, x + 5, ty, w - 10, 12, room, cd->desc, C_DIM);
        cv_rect(c, x, y + hh - 39, w, 39, C_HUD);                     // 아래 어두운 칸 = 대신 잃는 것
        cv_text_wrap(c, &FONT_COND, x + 5, y + hh - 37, w - 10, 12, 3, cd->risk, C_RED);
        if (sel) { cv_frame(c, x - 1, y - 1, w + 2, hh + 2, C_GOLD); cv_frame(c, x, y, w, hh, C_GOLD); }
    }
}

// ─────────────────────────────── 선수 카드

static void draw_player_card(Canvas *c) {
    const Team *tm = &M.teams[card_team];
    const Player *p = &V.roster[card_team][card_pi];
    uint8_t tc = card_team == 0 ? C_T0 : C_T1, ink = cv_ink(tm->rgb);
    cv_rect(c, 0, 40, 256, 126, C_CARD);
    char buf[96];
    // 등번호가 주인공: 유니폼 색 사선 띠 위에 2배 숫자
    int nw = cv_num_w(p->num, 2) + 10;
    cv_sash(c, 0, 40, nw, 32, tc, tc);
    cv_num(c, 6, 41, p->num, ink, 2);
    int nx = nw + 24;
    int x = nx + cv_text(c, &FONT_REG, nx, 43, p->name, C_WHITE, 0) + 7;
    if (p->tag[0] && x + text_w(&FONT_COND, p->tag) + 8 < 206) {
        int tw = text_w(&FONT_COND, p->tag) + 8;
        cv_rect(c, x, 44, tw, 13, C_BTN);
        cv_text(c, &FONT_COND, x + 4, 45, p->tag, C_WHITE, 0);
    }
    snprintf(buf, sizeof(buf), "%s · %dcm%s · %s", pos_name(p->pos), p->height, p->lefty ? " · 왼손" : "", serve_name(p->serve_style));
    cv_text(c, &FONT_COND, nx - 4, 58, buf, C_DIM, 218 - nx + 4);
    int ov = player_ovr(p);
    cv_num(c, 250 - cv_num_w(ov, 1), 55, ov, C_GOLD, 1);
    cv_text_r(c, &FONT_COND, 250, 42, "종합", C_DIM);
    static const int AT[9] = {A_SERVE_POWER, A_RECEIVE, A_SETTING, A_SPIKE, A_BLOCK, A_DIG, A_JUMP, A_STAMINA, A_COMPOSURE};
    static const char *AN[9] = {"서브", "리시브", "토스", "공격", "블로킹", "디그", "점프", "체력", "클러치"};
    for (int i = 0; i < 9; i++) {
        int x = 7 + (i % 3) * 83, y = 75 + (i / 3) * 13;
        int v = p->a[AT[i]];
        cv_text(c, &FONT_COND, x, y, AN[i], C_DIM, 0);
        cv_gauge(c, x + 32, y + 4, 29, 5, 29 * v / 100, v >= 80 ? C_GOLD : tc, C_BTN);
        snprintf(buf, sizeof(buf), "%d", v);
        cv_text(c, &FONT_COND, x + 65, y, buf, v >= 80 ? C_GOLD : C_WHITE, 0);
    }
    // 습관: 우리 선수는 모두(상대가 읽었으면 빨강), 상대 선수는 우리가 읽은 것만. 단서가 있으면 물음표
    x = 7;
    int y = 116;
    for (int hb = 0; hb < H_COUNT; hb++) {
        if (!(p->habits >> hb & 1)) continue;
        bool rd = shown_knows(1 - card_team, card_pi, hb), mine = card_team == view_me;
        if (!mine && !rd && !V.co[1 - card_team].evidence[card_pi][hb]) continue;
        if (!mine && !rd) snprintf(buf, sizeof(buf), "%s 버릇 ?", HABITS[hb].role);
        else snprintf(buf, sizeof(buf), "%s%s", !rd ? "버릇 " : mine ? "읽힘 " : "간파 ", HABITS[hb].name);
        int tw = text_w(&FONT_COND, buf) + 8;
        if (x + tw > 250) break;
        cv_rect(c, x, y, tw, 13, rd ? C_RED : C_BTN);
        cv_text(c, &FONT_COND, x + 4, y + 1, buf, rd ? C_BLACK : C_WHITE, 0);
        x += tw + 3;
    }
    // 체력 / 자신감
    cv_text(c, &FONT_COND, 7, 132, "체력", C_DIM, 0);
    cv_gauge(c, 32, 136, 74, 5, 74 * p->energy / 100, p->energy > 60 ? C_GREEN : (p->energy > 35 ? C_GOLD : C_RED), C_BTN);
    cv_text(c, &FONT_COND, 122, 132, "자신감", C_DIM, 0);
    cv_rect(c, 158, 136, 80, 5, C_BTN);
    int cw = (int)(40 * p->confidence);
    if (cw >= 0) cv_rect(c, 198, 136, cw, 5, C_GREEN); else cv_rect(c, 198 + cw, 136, -cw, 5, C_RED);
    cv_rect(c, 198, 134, 1, 9, C_WHITE);
    cv_rect(c, 0, 148, 256, 18, C_HUD);
    snprintf(buf, sizeof(buf), "오늘 %d득점 · 공격 %d/%d · 블로킹 %d · 서브 %d · 디그 %d", p->st_pts, p->st_kill, p->st_att, p->st_block, p->st_ace, p->st_dig);
    cv_text(c, &FONT_COND, 7, 151, buf, C_WHITE, 244);
}

// ─────────────────────────────── 기본 화면

static void draw_table(Canvas *c) {
    // 전광판: 두 팀 색이 사선으로 맞붙고 점수가 주인공. 아래 띠에 지난 세트 점수
    char buf[16];
    cv_rect(c, 0, 0, 256, 25, C_T1);
    cv_sash(c, 0, 0, 122, 25, C_HUD, 0);
    cv_sash(c, 0, 0, 118, 25, C_T0, 0);
    for (int t = 0; t < 2; t++) {
        const Team *tm = &M.teams[t];
        uint8_t ink = cv_ink(tm->rgb), td = t == 0 ? C_T0D : C_T1D;
        int nw = cv_num_w(M.score[t], 1), nx = t == 0 ? 114 - nw : 141, bx = t == 0 ? nx - 9 : nx + nw + 8;
        cv_num(c, nx, 5, M.score[t], ink, 1);
        if (t == 0) cv_text(c, &FONT_COND, 6, 3, tm->name, ink, 76);
        else cv_text_r(c, &FONT_COND, 250, 3, tm->name, ink);
        for (int i = 0; i < 3; i++) cv_rect(c, t == 0 ? 6 + i * 13 : 239 - i * 13, 18, 11, 3, i < M.sets[t] ? ink : td);   // 딴 세트
        if (M.serving == t && !M.finished) { cv_circle(c, bx, 12, 4, C_HUD); cv_circle(c, bx, 12, 3, C_BALL); }
    }
    int cur = M.finished ? -1 : M.set_no - 1;
    cv_rect(c, 0, 25, 256, 14, C_HUD);
    for (int i = 0; i < 5; i++) {
        int x = 2 + i * 51;
        if (i == cur) cv_rect(c, x, 26, 48, 13, C_BTN);
        snprintf(buf, sizeof(buf), i < M.nsets ? "%d" : "%d세트", i + 1);
        if (i < M.nsets) {
            int a = M.set_scores[i][0], b = M.set_scores[i][1];
            cv_rect(c, x, 27, 2, 11, a > b ? C_T0 : C_T1);            // 그 세트를 딴 팀
            cv_text(c, &FONT_COND, x + 5, 26, buf, C_DIM, 0);
            snprintf(buf, sizeof(buf), "%d:%d", a, b);
            cv_text_r(c, &FONT_COND, x + 46, 26, buf, C_WHITE);
        } else cv_text_c(c, &FONT_COND, x, 48, 26, buf, i == cur ? C_WHITE : C_BTN_LINE);
    }
}

static const char *log_split(const char *s, int *a, int *b, int *tm) {
    int k = 0, v[2] = {0, 0}, n = 0;
    *a = *b = *tm = -1;
    while ((s[k] >= '0' && s[k] <= '9') || (s[k] == ':' && k > 0 && n == 0)) { if (s[k] == ':') n = 1; else v[n] = v[n] * 10 + s[k] - '0'; k++; }
    if (n && k >= 3 && k < 8 && s[k] == ' ') {
        *a = v[0]; *b = v[1];
        s += k + 1;
        for (int t = 0; t < 2; t++) {
            int len = (int)strlen(M.teams[t].short_name);
            if (len && !strncmp(s, M.teams[t].short_name, len) && s[len] == ' ') { *tm = t; s += len + 1; break; }
        }
    } else while (*s == ' ') s++;
    return s;
}
// 맨 위 강조 줄: 넓으면 좁은 글꼴로, 그래도 넓으면 앞의 ▷ 를 빼고 왼쪽으로 당긴다
static const char *log_head(const char *s, int a, int b, int *tx, const Font **f) {
    *tx = a >= 0 ? cv_num_w(a, 1) + cv_num_w(b, 1) + 36 : 18;
    *f = text_w(&FONT_REG, s) <= 252 - *tx ? &FONT_REG : &FONT_COND;
    if (a < 0 && text_w(*f, s) > 252 - *tx) { const size_t k = strlen("▷ "); if (!strncmp(s, "▷ ", k)) s += k; *tx = 8; }
    return s;
}
static void draw_log(Canvas *c) {
    cv_court_bg(c, 5, 85, 246, 74, C_ROW);   // 빈 자리 바탕: 옅은 코트 선
    cv_text(c, &FONT_COND, 6, 42, "문자중계", C_DIM, 0);
    // 진행 중인 지시
    int x = 50;
    static const char *ON[] = {"맡겨라", "빠른배구", "목적타", "넣는서브", "강서브", "버릇대비", "집중마크", "수비집중", "멘탈", "속임수", "공격목적타", "길게", "연타금지", "손노리기"};
    for (int k = 0; k < O_COUNT; k++) {
        const Order *o = &M.orders[view_me][k];
        const bool ctr = k == O_COUNTER && M.teams[view_me].coach.ctr_pi;      // 버릇 대비는 작전판에 있다
        if (!o->active && !ctr) continue;
        char buf[24];
        if (ctr || o->left >= 90) snprintf(buf, sizeof(buf), "%s", ON[k]);
        else snprintf(buf, sizeof(buf), "%s %d", ON[k], o->left);
        int tw = text_w(&FONT_COND, buf) + 8;
        if (x + tw > 254) break;
        cv_rect(c, x, 41, tw, 13, C_T0M + view_me);
        cv_rect(c, x, 41, 2, 13, view_me == 0 ? C_T0 : C_T1);
        cv_text(c, &FONT_COND, x + 5, 42, buf, C_WHITE, 0);
        x += tw + 3;
    }
    // 가장 새 소식이 맨 위에 크게, 지난 소식은 아래로 흐른다
    for (int i = 0; i < 7 && i < nlog; i++) {
        int a, b, t;
        const char *raw = logs[nlog - 1 - i], *s = log_split(raw, &a, &b, &t);
        bool order = raw[0] == ' ' && (strstr(raw, " 적중!") || strstr(raw, "▶ 지시"));
        uint8_t tc = t == 0 ? C_T0 : t == 1 ? C_T1 : C_GRAY;
        if (i == 0) {
            cv_rect(c, 0, 56, 256, 21, t >= 0 ? C_T0M + t : C_BTN);
            int tx; const Font *f; s = log_head(s, a, b, &tx, &f);
            if (a >= 0) {
                uint8_t ink = t >= 0 ? cv_ink(M.teams[t].rgb) : C_WHITE;
                int na = cv_num_w(a, 1), nb = cv_num_w(b, 1);
                cv_sash(c, 0, 56, na + nb + 18, 21, tc, tc);
                cv_num(c, 6, 59, a, ink, 1);
                cv_rect(c, 6 + na + 3, 63, 2, 2, ink); cv_rect(c, 6 + na + 3, 69, 2, 2, ink);
                cv_num(c, 6 + na + 8, 59, b, ink, 1);
            } else cv_sash(c, 0, 56, 4, 21, order ? C_GOLD : C_T0 + 3 * view_me, 0);
            cv_text(c, f, tx, 60, s, order ? C_GOLD : C_WHITE, 252 - tx);
            continue;
        }
        int y = 81 + (i - 1) * 14, tx = 6;
        if (a >= 0) {
            char sc[24];
            snprintf(sc, sizeof(sc), "%d:%d", a, b);
            cv_text_r(c, &FONT_COND, 34, y, sc, C_WHITE);
            cv_rect(c, 39, y + 1, 3, 10, tc);
            tx = 47;
        }
        cv_text(c, &FONT_COND, tx, y, s, order ? C_GOLD : C_DIM, 250 - tx);
    }
}

void ui_update(uint32_t down, uint32_t held, int tx, int ty, bool touched) {
    dec_t += 1;
    if (toast_t > 0 && --toast_t == 0) dirty = true;
    if (down || touched) dirty = true;
    // 버튼
    if (down & KEY_SELECT) cycle_speed();
    if ((down & KEY_Y) && (held & KEY_L)) view_demo_cut();   // 시험용
    if ((down & KEY_X) && (held & KEY_L)) { vo_on = !vo_on; vo_reset(); set_toast(vo_on ? "해설 켜기" : "해설 끄기"); }
    if ((down & KEY_START) && !dec_on) do_skip();
    // 작전판: X·Y·R 아무거나 (기기마다 X/Y 위치가 다르다)
    if ((down & (KEY_X | KEY_Y | KEY_R)) && !dec_on && !(held & KEY_L)) { board_on = !board_on; dirty = true; }
    if ((down & KEY_B) && board_on) board_on = false;
    if (board_on && !dec_on) {
        if (down & KEY_LEFT) board_move(-1, 0);
        if (down & KEY_RIGHT) board_move(1, 0);
        if (down & KEY_UP) board_move(0, -1);
        if (down & KEY_DOWN) board_move(0, 1);
        if ((down & KEY_A) && board_sel < nregs) board_click(regs[board_sel].kind, regs[board_sel].val);
    }
    if (view_replay_active() && (down & KEY_A)) { if (!view_replay_skip() && !board_on) set_toast("하이라이트는 득점한 팀만 넘길 수 있다"); return; }
    if (dec_on) {
        if (down & KEY_LEFT) dec_sel = (dec_sel + dec.ncards - 1) % dec.ncards;
        if (down & KEY_RIGHT) dec_sel = (dec_sel + 1) % dec.ncards;
        if (down & KEY_A) { int k = dec_sel; dec_on = false; view_resolve(k); return; }
    }
    if (!touched) return;
    // 터치
    if (ty >= BTN_Y) {
        for (int i = 0; i < 4; i++)
            if (tx >= BTN[i].x && tx < BTN[i].x + BTN[i].w) {
                if (i == 0) cycle_speed();
                else if (i == 1 && !dec_on) board_on = !board_on;
                else if (i == 2 && !dec_on) do_skip();
                else if (i == 3) view_toggle_cut();
            }
        return;
    }
    if (dec_on) {
        for (int i = 0; i < dec.ncards; i++)
            if (tx >= card_x(i) && tx < card_x(i) + 82 && ty >= 19) {
                if (dec_sel == i || true) { dec_on = false; view_resolve(i); }
                return;
            }
        return;
    }
    if (board_on)
        for (int i = nregs - 1; i >= 0; i--) {
            Region *r = &regs[i];
            if (tx >= r->x && tx < r->x + r->w && ty >= r->y && ty < r->y + r->h) { board_sel = (int)(r - regs); board_click(r->kind, r->val); return; }   // 터치한 칸으로 커서도 옮긴다 (설명 줄이 따라오게)
        }
}

int ui_state(void) { return (dec_on ? 1 : 0) | (board_on ? 2 : 0) | (view_over() ? 4 : 0) | (toast_t > 0 && !dec_on ? (text_w(&FONT_COND, toast) + 10) << 8 : 0); }

// 아래 화면을 세 토막으로 그린다: 0 바탕과 위쪽, 1 카드·기록, 2 알림과 단추. 다음 토막 번호를 돌려준다 (0 = 다 그렸다).
// DS 는 한 번에 다 그리면 6~8ms 라 한 장을 놓친다: 남는 시간에 한 토막씩 그리고 다 됐을 때만 내보낸다 (game.c)
int ui_kind(void) { return dec_on ? 1 : board_on ? 2 : 0; }
int ui_draw_part(Canvas *c, int part) {
    static int was; const int now = dec_on ? 1 : board_on ? 2 : 4 + card_team * 32 + card_pi;
    if (part && now != was) part = 0;      // 그리는 사이 화면이 바뀌었다: 처음부터
    was = now;
    if (part == 0) {
        cv_clear(c, C_PANEL);
        if (dec_on) { draw_decision(c); return 2; }
        if (board_on) { draw_board(c); return 2; }
        draw_table(c);
        return 1;
    }
    if (part == 1) {
        if (card_team >= 0) draw_player_card(c); else draw_log(c);
        return 2;
    }
    if (toast_t > 0 && !dec_on) {
        int tw = text_w(&FONT_COND, toast) + 10;
        cv_round(c, 128 - tw / 2, 150, tw, 14, 2, C_GOLD);
        cv_text_c(c, &FONT_COND, 128 - tw / 2, tw, 151, toast, C_BLACK);
    }
    char sp[16];
    snprintf(sp, sizeof(sp), "배속 %dx", (int)view_speed());
    btn_draw(c, 0, sp, view_speed() > 1);
    btn_draw(c, 1, "작전판", board_on);
    btn_draw(c, 2, view_over() ? (story_in_story_match() ? "계속 ▶" : "다시 고르기") : net_on() ? "나가기" : "세트 스킵", view_over() && story_in_story_match());
    btn_draw(c, 3, view_cut_enabled() ? "컷신 ON" : "컷신 OFF", view_cut_enabled());
    return 0;
}
void ui_draw(Canvas *c) { for (int k = 0; (k = ui_draw_part(c, k)) != 0;) ; }
