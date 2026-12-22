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
#include "story.h"
#include "strutil.h"

#define LOG_N 40
static char logs[LOG_N][110];
static int nlog;
static bool dec_on;
static Decision dec;
static int dec_sel;
static float dec_t;
static int card_team = -1, card_pi = -1;
static bool board_on;
static int board_sel;   // 작전판 십자키 커서 (regs 인덱스)
static int board_tab;   // 작전판 탭: 0 서브, 1 공격, 2 수비
static char toast[80];
static int toast_t;
static bool dirty = true;   // 바뀐 게 있을 때만 다시 그린다

bool ui_take_dirty(void) {
    bool d = dirty || toast_t > 0 || (dec_on && dec_t < 40);
    dirty = false;
    return d;
}

void ui_init(void) { nlog = 0; }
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

static void set_toast(const char *s) { str_put(toast, sizeof(toast), s); toast_t = 90; }

// ─────────────────────────────── 버튼 막대

typedef struct { int x, w; } Btn;
static const Btn BTN[4] = {{2, 56}, {61, 62}, {126, 66}, {195, 59}};
#define BTN_Y 168
#define BTN_H 23

static void btn_draw(Canvas *c, int i, const char *label, bool lit) {
    cv_button(c, BTN[i].x, BTN_Y, BTN[i].w, BTN_H, lit ? C_GOLD : C_BTN);
    cv_text_c(c, &FONT_COND, BTN[i].x, BTN[i].w, BTN_Y + 5, label, lit ? C_BLACK : C_WHITE);   // 버튼 막대는 좁은 글씨 (스토리 화면과 같게)
}

static void cycle_speed(void) {
    float s = view_speed();
    view_set_speed(s >= 4 ? 1 : s * 2);
}

static void do_skip(void) {
    if (view_over()) {
        board_on = false; dec_on = false; card_team = -1;
        if (story_in_story_match()) story_match_done();   // 스토리 경기: 이야기로 돌아간다
        else view_init(randi_range(1, 1 << 30));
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
enum { RG_ZONE, RG_PLAYER, RG_RISK, RG_TEMPO, RG_ACE, RG_BLOCK, RG_MARK, RG_AUTO, RG_DEF, RG_RCV, RG_TAB, RG_ROUTE, RG_COVER };

// 선택 줄: 이름 + 같은 너비 버튼 n개 (w: 줄 전체 너비)
static void seg(Canvas *c, int x, int y, int w, const char *label, const char *const *opts, int n, int cur, int kind) {
    cv_text(c, &FONT_COND, x, y, label, C_DIM, 0);
    int bw = w / n;
    for (int i = 0; i < n; i++) {
        int bx = x + i * bw;
        cv_button(c, bx, y + 12, bw - 3, 16, i == cur ? C_GOLD : C_BTN);
        cv_text_c(c, &FONT_COND, bx, bw - 3, y + 14, opts[i], i == cur ? C_BLACK : C_WHITE);
        reg(bx, y + 12, bw - 3, 16, kind, i);
    }
}

// 작은 코트 그림 (위에서 본 반쪽, 네트가 위): x0,y0 왼쪽 위, s = 1m 당 픽셀
static void mini_court(Canvas *c, int x0, int y0, int s) {
    cv_rect(c, x0, y0, 9 * s, 9 * s, C_COURT);
    cv_rect(c, x0, y0 + 3 * s, 9 * s, 1, C_COURT2);
    cv_frame(c, x0, y0, 9 * s, 9 * s, C_LINE);
    cv_rect(c, x0 - 3, y0 - 1, 9 * s + 6, 2, C_WHITE);
}

static void board_tabs(Canvas *c) {
    static const char *TB[3] = {"서브", "공격", "수비"};
    cv_rect(c, 0, 0, 256, 18, C_ROW);
    cv_text(c, &FONT_REG, 6, 2, "작전판", C_WHITE, 0);
    for (int i = 0; i < 3; i++) {
        int x = 70 + i * 62;
        bool on = board_tab == i;
        cv_button(c, x, 1, 58, 16, on ? C_GOLD : C_BTN);
        cv_text_c(c, &FONT_COND, x, 58, 3, TB[i], on ? C_BLACK : C_WHITE);
        reg(x, 1, 58, 16, RG_TAB, i);
    }
}

// ── 서브 탭: 상대 리시브 대형(탭해서 목표) + 서버·세기·목표
static void board_serve(Canvas *c) {
    int h = M.human, o = 1 - h;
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
        if ((p->habits >> H_JUMP_SHY & 1) && coach_knows(co, pi, H_JUMP_SHY)) cv_text(c, &FONT_REG, x + 6, y - 12, "!", C_RED, 0);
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
    cv_text(c, &FONT_COND, x, 104, tgt, C_GOLD, w);
    bool seam = M.plan_zone[h] == Z_SEAM;
    cv_button(c, x, 122, w - 3, 16, seam ? C_GOLD : C_BTN);
    cv_text_c(c, &FONT_COND, x, w - 3, 124, "리시버 사이로", seam ? C_BLACK : C_WHITE);
    reg(x, 122, w - 3, 16, RG_ZONE, Z_SEAM);
    cv_text(c, &FONT_COND, x, 146, "색: 초록 리시브 강함 · 빨강 약함", C_DIM, w);
}

// ── 공격 탭: 네 줄, 설명은 커서가 있는 줄 것만 맨 아래 한 줄로 (빽빽하지 않게)
static void board_attack(Canvas *c) {
    Coach *co = &M.teams[M.human].coach;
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
    const char *d = k == RG_ACE ? AD[a] : (k == RG_ROUTE ? RD[rt] : (k == RG_COVER ? CD[cv] : TD[t]));
    if (toast_t <= 0) cv_text(c, &FONT_COND, 10, 151, d, C_GOLD, 236);   // 바꾼 직후엔 알림이 같은 자리에 뜬다
}

// ── 수비 탭: 우리 수비 대형 그림 + 대형·리시브·블로킹·마크
static void board_defense(Canvas *c) {
    int h = M.human, o = 1 - h;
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
    static const char *DD[3][2] = {{"강타에 강함", "블록 뒤 페인트 약함"}, {"공격 쪽 뒤가 페인트", "깊은 가운데 약함"}, {"페인트에 가장 강함", "깊은 곳 약함"}};
    int d = co->defense % DEF_COUNT;
    cv_text(c, &FONT_COND, X0, Y0 + 9 * S + 3, DD[d][0], C_GREEN, 104);
    cv_text(c, &FONT_COND, X0, Y0 + 9 * S + 15, DD[d][1], C_RED, 104);
    // 오른쪽
    int x = 118, w = 134;
    static const char *D3[] = {"페리미터", "로테이션", "미들업"}, *V3n[] = {"3인", "4인", "5인"}, *B2[] = {"리드", "커밋"};
    seg(c, x, 21, w, "수비 대형", D3, 3, d, RG_DEF);
    seg(c, x, 53, w, "서브 리시브 인원", V3n, 3, co->receive % RCV_COUNT, RG_RCV);
    seg(c, x, 85, w, "블로킹", B2, 2, co->block_commit ? 1 : 0, RG_BLOCK);
    cv_text(c, &FONT_COND, x, 117, "집중 마크 (블로킹)", C_DIM, 0);
    const char *mk = co->focus_manual && co->focus >= 0 ? M.teams[o].roster[co->focus].name : "자동 (분석)";
    snprintf(buf, sizeof(buf), "%s", mk);
    cv_button(c, x, 129, w - 3, 16, co->focus_manual ? C_GOLD : C_BTN);
    cv_text_c(c, &FONT_COND, x, w - 3, 131, buf, co->focus_manual ? C_BLACK : C_WHITE);
    reg(x, 129, w - 3, 16, RG_MARK, 0);
}

static void draw_board(Canvas *c) {
    nregs = 0;
    cv_rect(c, 0, 0, 256, 166, C_HUD);
    board_tabs(c);
    if (board_tab == 0) board_serve(c);
    else if (board_tab == 1) board_attack(c);
    else board_defense(c);
    // 십자키 커서
    if (board_sel >= nregs) board_sel = 0;
    if (nregs > 0) {
        Region *r = &regs[board_sel];
        cv_round_frame(c, r->x - 1, r->y - 1, r->w + 2, r->h + 2, 3, C_WHITE);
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
    int h = M.human, o = 1 - h;
    Coach *co = &M.teams[h].coach;
    char buf[112];   // " ▶ 작전판 · " + 토스트(80) 가 들어가게
    switch (kind) {
    case RG_ZONE:
        if (M.plan_zone[h] == val) M.plan_zone[h] = -1;
        else { M.plan_zone[h] = val; M.plan_pi[h] = -1; }
        set_toast(M.plan_zone[h] < 0 ? "서브 목표: 자동" : "서브 목표 구역 지정");
        break;
    case RG_PLAYER:
        if (M.plan_pi[h] == val) M.plan_pi[h] = -1;
        else { M.plan_pi[h] = val; M.plan_zone[h] = -1; }
        if (M.plan_pi[h] >= 0) { snprintf(buf, sizeof(buf), "목적타: %s", M.teams[o].roster[val].name); set_toast(buf); }
        else set_toast("서브 목표: 자동");
        break;
    case RG_TAB: board_tab = val; break;
    case RG_ROUTE: co->route = val; { static const char *m2[] = {"공격 루트: 자동", "공격 루트: 측면", "공격 루트: 중앙", "공격 루트: 후위"}; set_toast(m2[val]); } break;
    case RG_COVER: co->cover = val; { static const char *m2[] = {"공격 커버: 3-2", "공격 커버: 2-3", "공격 커버: 최소"}; set_toast(m2[val]); } break;
    case RG_RISK: co->serve_risk = RISK[val]; set_toast("서브 세기 변경"); break;
    case RG_TEMPO: co->tempo = TEMPO[val]; set_toast("템포 변경"); break;
    case RG_ACE: co->ace_reliance = ACE[val]; set_toast("공격 배분 변경"); break;
    case RG_BLOCK: co->block_commit = val == 1; set_toast(val ? "블로킹: 커밋" : "블로킹: 리드"); break;
    case RG_DEF: {
        static const char *msg[] = {"페리미터: 강타에 강하고 페인트에 약함", "로테이션: 페인트 대비, 가운데 깊은 곳 약함", "미들업: 페인트에 가장 강함"};
        co->defense = val; set_toast(msg[val]); break;
    }
    case RG_RCV: {
        static const char *msg[] = {"리시브 3인: 리베로·아웃사이드", "리시브 4인", "리시브 5인: 세터 빼고 전원"};
        co->receive = val; set_toast(msg[val]); break;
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
}

// ─────────────────────────────── 지시 카드

static int card_x(int i) { return 2 + i * 85; }

static void draw_decision(Canvas *c) {
    int h = M.human;
    cv_rect(c, 0, 0, 256, 17, C_ROW);
    cv_rect(c, 4, 3, 3, 11, h == 0 ? C_T0 : C_T1);
    cv_text(c, &FONT_REG, 11, 2, dec.title, C_WHITE, 160);
    char buf[40];
    if (dec.timeout) snprintf(buf, sizeof(buf), "작전타임 %d회 남음", M.teams[h].timeouts_left);
    else snprintf(buf, sizeof(buf), "◀▶ 고르고 A");
    cv_text_r(c, &FONT_COND, 252, 2, buf, C_DIM);
    for (int i = 0; i < dec.ncards; i++) {
        Card *cd = &dec.cards[i];
        int x = card_x(i), y = 19 + (int)(maxf(0, 1 - (dec_t - i * 5) / 10.0f) * 30), w = 82, hh = 145;
        uint8_t cat = !strcmp(cd->cat, "공격") ? C_CAT_ATK : !strcmp(cd->cat, "수비") ? C_CAT_DEF : !strcmp(cd->cat, "서브") ? C_CAT_SRV : C_CAT_MEN;
        cv_skin(c, &SKIN_PANEL, x, y, w, hh, i == dec_sel ? C_BTN : C_CARD);
        cv_round(c, x + 1, y + 1, w - 2, 14, 2, cat);
        snprintf(buf, sizeof(buf), "%d %s", i + 1, cd->cat);
        cv_text(c, &FONT_COND, x + 5, y + 2, buf, C_WHITE, 0);
        if (cd->dur == 0) snprintf(buf, sizeof(buf), "즉시");
        else if (cd->dur >= 99) snprintf(buf, sizeof(buf), "세트 끝");
        else snprintf(buf, sizeof(buf), "%d랠리", cd->dur);
        cv_text_r(c, &FONT_COND, x + w - 5, y + 2, buf, C_WHITE);
        int ty = y + 17;
        ty += 13 * cv_text_wrap(c, &FONT_REG, x + 5, ty, w - 10, 13, 3, cd->title, C_WHITE) + 3;
        int room = (y + hh - 41 - ty) / 12;   // 제목이 길면 설명 줄 수를 줄인다
        if (room > 0) cv_text_wrap(c, &FONT_COND, x + 5, ty, w - 10, 12, room, cd->desc, C_DIM);
        cv_rect(c, x + 5, y + hh - 41, w - 10, 1, C_BTN_LINE);
        cv_text_wrap(c, &FONT_COND, x + 5, y + hh - 38, w - 10, 12, 3, cd->risk, C_RED);   // 붉은 글씨 = 대신 잃는 것
        if (i == dec_sel) { cv_round_frame(c, x - 1, y - 1, w + 2, hh + 2, 3, C_GOLD); cv_round_frame(c, x, y, w, hh, 3, C_GOLD); }
    }
}

// ─────────────────────────────── 선수 카드

static void draw_player_card(Canvas *c) {
    const Team *tm = &M.teams[card_team];
    const Player *p = &tm->roster[card_pi];
    uint8_t tc = card_team == 0 ? C_T0 : C_T1;
    cv_skin(c, &SKIN_PANEL, 2, 40, 252, 124, C_CARD);
    cv_rect(c, 3, 43, 3, 118, tc);
    char buf[96];
    snprintf(buf, sizeof(buf), "#%d", p->num);
    cv_text(c, &FONT_REG, 9, 41, buf, card_team == 0 ? C_T0L : C_T1L, 0);
    cv_text(c, &FONT_REG, 36, 41, p->name, C_WHITE, 0);
    if (p->tag[0]) {
        int tw = text_w(&FONT_COND, p->tag) + 6;
        cv_rect(c, 250 - tw, 41, tw, 13, tc);
        cv_text(c, &FONT_COND, 253 - tw, 42, p->tag, C_WHITE, 0);
    }
    snprintf(buf, sizeof(buf), "%s · %dcm%s · %s · 종합 %d", pos_name(p->pos), p->height, p->lefty ? " · 왼손" : "", serve_name(p->serve_style), player_ovr(p));
    cv_text(c, &FONT_COND, 9, 55, buf, C_DIM, 242);
    static const int AT[9] = {A_SERVE_POWER, A_RECEIVE, A_SETTING, A_SPIKE, A_BLOCK, A_DIG, A_JUMP, A_STAMINA, A_COMPOSURE};
    static const char *AN[9] = {"서브", "리시브", "토스", "공격", "블로킹", "디그", "점프", "체력", "클러치"};
    for (int i = 0; i < 9; i++) {
        int x = 9 + (i % 3) * 82, y = 70 + (i / 3) * 13;
        int v = p->a[AT[i]];
        cv_text(c, &FONT_COND, x, y, AN[i], C_DIM, 0);
        cv_rect(c, x + 34, y + 4, 28, 5, C_BTN);
        cv_rect(c, x + 34, y + 4, 28 * v / 100, 5, v >= 85 ? C_GOLD : tc);
        snprintf(buf, sizeof(buf), "%d", v);
        cv_text(c, &FONT_COND, x + 64, y, buf, C_WHITE, 0);
    }
    // 습관 (상대가 간파했으면 빨강)
    int x = 9, y = 112;
    const Coach *opp = &M.teams[1 - card_team].coach;
    for (int hb = 0; hb < H_COUNT; hb++) {
        if (!(p->habits >> hb & 1)) continue;
        bool rd = coach_knows(opp, card_pi, hb);
        snprintf(buf, sizeof(buf), "%s%s", rd ? "간파됨 " : "습관 ", HABITS[hb].name);
        int tw = text_w(&FONT_COND, buf) + 6;
        if (x + tw > 250) break;
        cv_rect(c, x, y, tw, 13, rd ? C_RED : C_BTN);
        cv_text(c, &FONT_COND, x + 3, y + 1, buf, C_WHITE, 0);
        x += tw + 3;
    }
    // 체력 / 자신감
    cv_text(c, &FONT_COND, 9, 129, "체력", C_DIM, 0);
    cv_rect(c, 34, 133, 70, 5, C_BTN);
    cv_rect(c, 34, 133, (int)(70 * p->energy / 100), 5, p->energy > 60 ? C_GREEN : (p->energy > 35 ? C_GOLD : C_RED));
    cv_text(c, &FONT_COND, 120, 129, "자신감", C_DIM, 0);
    cv_rect(c, 156, 133, 80, 5, C_BTN);
    int cw = (int)(40 * p->confidence);
    if (cw >= 0) cv_rect(c, 196, 133, cw, 5, C_GREEN); else cv_rect(c, 196 + cw, 133, -cw, 5, C_RED);
    cv_rect(c, 196, 131, 1, 9, C_WHITE);
    snprintf(buf, sizeof(buf), "오늘 %d득점 · 공격 %d/%d · 블로킹 %d · 서브 %d · 디그 %d", p->st_pts, p->st_kill, p->st_att, p->st_block, p->st_ace, p->st_dig);
    cv_text(c, &FONT_COND, 9, 147, buf, C_WHITE, 242);
}

// ─────────────────────────────── 기본 화면

static void draw_table(Canvas *c) {
    // 세트 점수표: 판 하나에 두 팀 줄. 지금 세트만 밝은 칸, 이긴 세트 수는 팀 색 칸
    int cx = 86, cur = M.finished ? -1 : M.set_no - 1;
    cv_round(c, 2, 1, 252, 38, 3, C_ROW);
    if (cur >= 0 && cur < 5) cv_round(c, cx + cur * 24, 2, 22, 36, 2, C_BTN);
    char buf[16];
    for (int i = 0; i < 5; i++) { snprintf(buf, sizeof(buf), "%d", i + 1); cv_text_c(c, &FONT_COND, cx + i * 24, 22, 1, buf, i == cur ? C_GOLD : C_BTN_LINE); }
    cv_text_c(c, &FONT_COND, cx + 124, 38, 1, "세트", C_DIM);
    for (int t = 0; t < 2; t++) {
        int y = 13 + t * 13;
        uint8_t tc = t == 0 ? C_T0 : C_T1;
        cv_rect(c, 6, y + 1, 3, 10, tc);
        cv_text(c, &FONT_COND, 13, y, M.teams[t].name, C_WHITE, cx - 26);
        if (M.serving == t && !M.finished) cv_circle(c, cx - 7, y + 6, 2, C_BALL);
        for (int i = 0; i < 5; i++) {
            buf[0] = 0;
            uint8_t col = C_DIM;
            if (i < M.nsets) { snprintf(buf, sizeof(buf), "%d", M.set_scores[i][t]); col = M.set_scores[i][t] > M.set_scores[i][1 - t] ? C_WHITE : C_DIM; }
            else if (i == cur) { snprintf(buf, sizeof(buf), "%d", M.score[t]); col = C_WHITE; }
            if (buf[0]) cv_text_c(c, &FONT_REG, cx + i * 24, 22, y - 1, buf, col);
        }
        cv_round(c, cx + 130, y, 26, 12, 2, tc);
        snprintf(buf, sizeof(buf), "%d", M.sets[t]);
        cv_text_o(c, &FONT_REG, cx + 130 + (26 - text_w(&FONT_REG, buf)) / 2, y - 1, buf, C_WHITE, t == 0 ? C_T0D : C_T1D);
    }
}

static void draw_log(Canvas *c) {
    cv_text(c, &FONT_COND, 6, 42, "문자중계", C_DIM, 0);
    // 진행 중인 지시
    int x = 50;
    static const char *ON[] = {"맡겨라", "빠른배구", "목적타", "넣는서브", "강서브", "습관대비", "집중마크", "수비집중", "멘탈"};
    for (int k = 0; k < O_COUNT; k++) {
        const Order *o = &M.orders[M.human][k];
        if (!o->active) continue;
        char buf[24];
        if (o->left >= 90) snprintf(buf, sizeof(buf), "%s", ON[k]);
        else snprintf(buf, sizeof(buf), "%s %d", ON[k], o->left);
        int tw = text_w(&FONT_COND, buf) + 8;
        if (x + tw > 254) break;
        cv_round(c, x, 42, tw, 12, 2, C_GOLD);
        cv_text(c, &FONT_COND, x + 4, 42, buf, C_BLACK, 0);
        x += tw + 3;
    }
    // 점수가 든 줄은 [점수 | 팀 색 막대 | 내용] 으로 나눠 세로로 훑어 읽히게, 가장 새 줄은 밝은 판 위에
    int n = mini(nlog, 8);
    for (int i = 0; i < n; i++) {
        const char *s = logs[nlog - n + i];
        int y = 57 + i * 13;
        bool last = i == n - 1;
        if (last) cv_round(c, 2, y - 1, 252, 14, 2, C_ROW);
        uint8_t col = (s[0] == ' ' && (strstr(s, "지시 적중") || strstr(s, "▶ 지시"))) ? C_GOLD : (last ? C_WHITE : C_DIM);
        int k = 0;
        while ((s[k] >= '0' && s[k] <= '9') || (s[k] == ':' && k > 0)) k++;
        int tx = 6;
        if (k >= 3 && k < 8 && s[k] == ' ') {
            char sc[8];
            memcpy(sc, s, k); sc[k] = 0;
            s += k + 1;
            cv_text_r(c, &FONT_COND, 34, y, sc, last ? C_GOLD : C_DIM);
            for (int t = 0; t < 2; t++) {
                int len = (int)strlen(M.teams[t].short_name);
                if (len && !strncmp(s, M.teams[t].short_name, len) && s[len] == ' ') { cv_rect(c, 38, y + 1, 3, 10, t == 0 ? C_T0 : C_T1); s += len + 1; break; }
            }
            tx = 45;
        } else while (*s == ' ') s++;
        cv_text(c, &FONT_COND, tx, y, s, col, 250 - tx);
    }
}

void ui_update(uint32_t down, uint32_t held, int tx, int ty, bool touched) {
    dec_t += 1;
    if (toast_t > 0 && --toast_t == 0) dirty = true;
    if (down || touched) dirty = true;
    // 버튼
    if (down & KEY_SELECT) cycle_speed();
    if ((down & KEY_Y) && (held & KEY_L)) view_demo_cut();   // 시험용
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
    if (view_replay_active() && (down & KEY_A)) { view_replay_skip(); return; }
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

uint32_t ui_dbg[3];
void ui_draw(Canvas *c) {
    uint32_t t0 = cpuGetTiming();
    cv_clear(c, C_PANEL);
    ui_dbg[0] = (cpuGetTiming() - t0) / 34;
    if (dec_on) draw_decision(c);
    else if (board_on) draw_board(c);
    else {
        draw_table(c);
        if (card_team >= 0) draw_player_card(c);
        else draw_log(c);
    }
    ui_dbg[1] = (cpuGetTiming() - t0) / 34;
    if (toast_t > 0 && !dec_on) {
        int tw = text_w(&FONT_COND, toast) + 10;
        cv_round(c, 128 - tw / 2, 150, tw, 14, 2, C_GOLD);
        cv_text_c(c, &FONT_COND, 128 - tw / 2, tw, 151, toast, C_BLACK);
    }
    char sp[16];
    snprintf(sp, sizeof(sp), "배속 %dx", (int)view_speed());
    btn_draw(c, 0, sp, view_speed() > 1);
    btn_draw(c, 1, "작전판", board_on);
    btn_draw(c, 2, view_over() ? (story_in_story_match() ? "계속 ▶" : "새 경기") : "세트 스킵", view_over() && story_in_story_match());
    btn_draw(c, 3, view_cut_enabled() ? "컷신 ON" : "컷신 OFF", view_cut_enabled());
}
