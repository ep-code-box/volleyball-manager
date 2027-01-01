// 스토리 모드
//  타이틀 → 대사 장면(story/ep1.txt 를 mkstory.py 로 바꾼 명령을 차례로 실행)
//  → 주간 허브(훈련 · 면담 · 상대 분석 · 다음 주) → 경기 → 결과에 따라 갈라지는 장면
// 위 화면: 대사 무대 또는 관리 상황판 / 아래 화면: 대사 창·선택지·메뉴
#include <nds.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "version.h"
#include "story.h"
#include "logo_data.h"
#include "story_data.h"
#include "sprite_data.h"
#include "portrait_data.h"
#include "music.h"
#include "sound.h"
#include "bg_data.h"
#include "view.h"
#include "net.h"
#include "ui.h"
#include "r3d.h"

enum { TM_NEW, TM_CONT, TM_FREE, TM_NET };      // 타이틀 메뉴 칸
enum { MODE_TITLE, MODE_SCENE, MODE_HUB, MODE_TRAIN, MODE_TRESULT, MODE_TALKPICK, MODE_ANALYSIS, MODE_MATCH, MODE_FREE, MODE_PROFILE, MODE_INDIV_WHO, MODE_INDIV_WHAT, MODE_EVENT,
       MODE_LINEUP, MODE_BRACKET, MODE_RESULT, MODE_TEAMS, MODE_NET };
enum { RE_PTS, RE_KILL, RE_ATT, RE_BLOCK, RE_ACE, RE_DIG, RE_RCV, RE_GOOD, RE_ERR, RE_COUNT };   // 경기 결과 화면의 기록 칸

#define NTRAIN 7
static const char *const TR_NAME[NTRAIN] = {"리시브·수비", "서브", "공격", "블로킹", "세트 플레이", "체력·점프", "휴식"};
static const int8_t TR_ATTR[NTRAIN][2] = {{A_RECEIVE, A_DIG}, {A_SERVE_POWER, A_SERVE_CTRL}, {A_SPIKE, A_TECHNIQUE},
                                           {A_BLOCK, A_READ}, {A_SETTING, A_IQ}, {A_STAMINA, A_JUMP}, {-1, -1}};
static const char *const INT_NAME[3] = {"가볍게", "보통", "강하게"};
static const char *const ATTR_NAME[A_COUNT] = {"서브파워", "서브정확", "리시브", "토스", "스파이크", "테크닉", "블로킹", "리딩",
                                               "디그", "점프", "스피드", "체력", "판단", "클러치", "안정성", "무회전"};

static struct {
    int mode;
    Team ours, opp;
    int opp_id;
    int pc;
    uint32_t flags[4];       // 대본 플래그 128개
    int ep;                  // 지금 화 (1~8)
    const char *ep_title;
    int save_op;             // 마지막 저장 자리 (EPISODE·HUB 명령 번호)
    int8_t recruit[MAX_ROSTER];   // 명단 자리에 들어온 영입 선수 + 1 (0 = 처음 선수)
    int wins, losses;
    // 대사
    int spk;                 // 말하는 인물 (255 = 내레이션)
    const char *text;
    int text_len;            // 글자 수 (UTF-8 코드포인트)
    float shown;             // 타자기 효과로 보인 글자 수
    bool choice_on;
    int choice_first, choice_n, choice_sel;
    const char *choice_prompt;
    bool title_on;
    const char *title;
    int slot_chr[STAGE_MAX], slot_frame[STAGE_MAX], slot_emo[STAGE_MAX];
    char fx[96];
    int fx_t;
    // 지난 대사 (아래 화면)
    int tag_i, tag_end;      // 대사 안 표정 전환 진행
    struct { const char *who; char text[100]; } hist[12];   // who: 그때의 이름 (상대 팀이 바뀌어도 그대로), 0 = 내레이션
    int nhist;
    // 허브
    int week, weeks, hub_target, win_target, lose_target;
    bool trained, talked, analyzed, in_talk;
    int hub_sel;
    int prof_i;              // 프로필로 보는 선수
    int awake_pi;            // 이번 훈련에서 재능이 깨어난 선수 (-1 없음)
    char awake_txt[40];
    bool hub_row_on;         // 위·아래로 줄을 고르는 중인가
    bool indiv_done;         // 이번 주 개별 지도를 했나
    int ind_pi, ind_sel;     // 개별 지도: 고른 선수 / 고른 능력치 칸
    int ev_kind, ev_pi, ev_pi2, ev_sel;   // 훈련 뒤 이벤트 (0 없음)
    char ev_res[96];
    int row_sel;             // 허브에서 고른 선수 줄 (위·아래, Y 로 프로필)
    uint8_t talk_seen[STORY_NCHARS];
    uint16_t book[OPP_COUNT][MAX_ROSTER];   // 상대 노트: 팀마다 알아낸 버릇 (다시 만나면 남아 있다)
    // 훈련
    int tr_menu, tr_int;
    char tr_lines[10][64];
    int ntr;
    // 상대 분석
    char an_new[96];
    // 선발 짜기 (확정하면 ours.starters·libero 로 옮긴다)
    int lu[7], lu_seat, lu_cur, lu_btn;      // 고치는 중인 배치 / 고른 자리 / 고른 후보 / 아래 버튼
    uint8_t lu_ord[MAX_ROSTER];              // 후보를 보여 주는 차례
    bool lu_pick, lu_bar, lu_changed, lu_warned;
    int prof_back;                           // 능력치 화면을 닫으면 돌아갈 화면 (0 = 허브)
    // 대진표
    uint8_t cup[3];                          // 오픈컵에서 이긴 경기의 세트 점수 (0x80 | 우리 << 4 | 상대, 0 = 아직)
    bool br_after;                           // 경기 뒤에 띄운 대진표인가
    // 경기 결과
    bool res_win;
    int res_page, res_star;
    uint8_t rec[MAX_ROSTER][RE_COUNT], grow[MAX_ROSTER][A_COUNT];
    uint16_t rec_team[2][RE_COUNT];
    // 일반 대전: 팀 고르기
    int fr_pick[2], fr_step; bool fr_pal, fr_net; int net_sel; bool net_pad; int net_num, net_len, net_key;   // net_pad: 방 코드를 누르는 중, fr_net: 온라인 (내 팀만 고른다)
                     // 고른 팀 [우리, 상대] / 0 우리 팀, 1 상대 팀, 2 시작
    // 타이틀
    int title_sel;
    bool title_ask;      // 저장이 있는데 처음부터를 눌렀다: 한 번 더 눌러야 시작한다
    char toast[64];
    int toast_t;
} S;
static bool dirty = true;
#define KNOWN (S.book[S.opp_id])
static bool flag_on(int i) { return S.flags[i >> 5] >> (i & 31) & 1; }
static void flag_set(int i) { S.flags[i >> 5] |= 1u << (i & 31); }
static void load_opp(int id) { build_story_opp(&S.opp, id); S.opp_id = id; }
static struct { bool ok; int ep; uint8_t endings; bool champ; } save_info;   // 타이틀에서 보여 줄 저장 요약
static void save_game(int op);
static bool load_game(void);
static void save_ending(int n);
static void save_peek(void);
static void profile_stage(void);
static void open_profile(int i);
static void indiv_focus(int i);
static void do_indiv(void);
static void roll_event(void);
static void event_stage(void);
static void apply_event(int k);
static void hub_stage(void);
static void scene_at(int pc);
static void save_lineup(void);
static int lineup_pi(int seat);
static const char *lineup_error(const int *lu);
static void lineup_replaced(int pi);
static void lineup_open(void);
static void lineup_input(uint32_t down, int tx, int ty, bool touched);
static int cup_round(void);
static void bracket_open(bool after);
static void result_take(void);
static void result_open(bool win);
static void result_next(void);

void story_redraw(void) { dirty = true; }
bool story_take_dirty(void) {
    bool d = dirty || S.toast_t > 0 || S.fx_t > 0;
    dirty = false;
    return d;
}
bool story_match_mode(void) { return S.mode == MODE_MATCH || S.mode == MODE_FREE; }
int story_music(void) { return S.mode == MODE_TITLE || S.mode == MODE_TEAMS || S.mode == MODE_NET ? MU_TITLE : MU_STORY; }
bool story_talking(void) { return S.mode == MODE_SCENE && !S.choice_on; }
bool story_in_story_match(void) { return S.mode == MODE_MATCH; }

static void toast(const char *s) { snprintf(S.toast, sizeof(S.toast), "%s", s); S.toast_t = 100; dirty = true; }

// ─────────────────────────────── 글자 (UTF-8)
static int u8_len(const char *s) {
    int n = 0;
    for (; *s; s++) if ((*s & 0xc0) != 0x80) n++;
    return n;
}
static int u8_bytes(const char *s, int chars) {   // 앞에서 chars 글자의 바이트 수
    const char *p = s;
    while (*p && chars > 0) {
        p++;
        while ((*p & 0xc0) == 0x80) p++;
        chars--;
    }
    return (int)(p - s);
}

// ─────────────────────────────── 인물·무대
static Player *chr_player(int ci) {
    if (ci < 0 || ci >= STORY_NCHARS) return 0;
    const SChar *c = &STORY_CHARS[ci];
    if (c->kind == 0) return &S.ours.roster[c->idx];
    if (c->kind == 1) return &S.opp.roster[c->idx];
    return 0;
}
static const char *chr_name(int ci) {
    if (ci < 0 || ci >= STORY_NCHARS) return "";
    Player *p = chr_player(ci);
    return p ? p->name : STORY_CHARS[ci].name;
}
static uint8_t chr_color(int ci) {
    if (ci < 0 || ci >= STORY_NCHARS) return C_GRAY;
    int k = STORY_CHARS[ci].kind;
    return k == -1 ? C_GOLD_D : (k == -2 ? C_GRAY : (k == 0 ? C_T0D : C_T1D));
}

static const float SLOT_X[STAGE_MAX] = {66, 190, 128, 128};
#define ACTOR_SCALE 2.3f

static void stage_refresh(void) {
    int pside[2] = {-1, -1};   // 얼굴 컷: 왼쪽·오른쪽에 설 인물
    for (int i = 0; i < STAGE_MAX; i++) {
        int ci = S.slot_chr[i];
        if (ci < 0) { view_stage_hide(i); continue; }
        const SChar *c = &STORY_CHARS[ci];
        bool lit = S.spk == 255 || S.spk == ci || S.title_on;
        if (c->portrait >= 0) {   // 초상이 있으면 얼굴 컷: L = 왼쪽, R = 오른쪽, C·X 는 빈 쪽 (둘 다 차면 말하는 동안만 비켜 준다)
            if (i == 0) pside[0] = ci;
            else if (i == 1) pside[1] = ci;
            view_stage_hide(i);
            continue;
        }
        int team = c->kind == -1 ? STAGE_COACH : (c->kind == -2 ? STAGE_STAFF : c->kind);
        view_stage_actor(i, team, c->idx, S.slot_frame[i], -1, SLOT_X[i], ACTOR_SCALE, i == 1, lit);
    }
    for (int i = 2; i < STAGE_MAX; i++) {
        int ci = S.slot_chr[i];
        if (ci < 0 || STORY_CHARS[ci].portrait < 0) continue;
        if (pside[0] < 0) pside[0] = ci;
        else if (pside[1] < 0) pside[1] = ci;
        else if (ci == S.spk) pside[pside[1] != S.spk ? 1 : 0] = ci;
    }
    for (int k = 0; k < 2; k++) {
        int ci = pside[k];
        int img = -1;
        if (ci >= 0) {   // 이 자리의 표정 이미지
            int emo = PE_NEUTRAL;
            for (int i = 0; i < STAGE_MAX; i++) if (S.slot_chr[i] == ci) emo = S.slot_emo[i];
            img = PORTRAIT_OF[STORY_CHARS[ci].portrait][emo];
        }
        view_stage_portrait(k, img, ci >= 0 && (S.spk == 255 || S.spk == ci || S.title_on));
    }
}

static void stage_clear(void) {
    for (int i = 0; i < STAGE_MAX; i++) S.slot_chr[i] = -1;
    view_stage_hide(-1);
}

static void stage_enter(int bg) {
    view_stage(&S.ours, &S.opp);
    pal_init(BG_PALETTE, S.ours.rgb, S.opp.rgb);
    pal_init(BG_PALETTE_SUB, S.ours.rgb, S.opp.rgb);
    view_stage_bg(bg);
}

// ─────────────────────────────── 효과
static void fx_add(const char *s) {
    int n = strlen(S.fx);
    snprintf(S.fx + n, sizeof(S.fx) - n, "%s%s", n ? "  " : "", s);
    S.fx_t = 200;
}

static void apply_effects(int start, int n) {
    char b[48];
    for (int k = 0; k < n; k++) {
        const SEff *e = &STORY_EFFS[start + k];
        if (e->kind == 3) { flag_set(e->attr); continue; }
        if (e->kind == 4) {   // 영입: 떠난 선수의 자리에 들어온다
            build_recruit(&S.ours.roster[e->attr], e->who);
            S.recruit[e->attr] = (int8_t)(e->who + 1);
            lineup_replaced(e->attr);
            snprintf(b, sizeof(b), "%s 합류!", S.ours.roster[e->attr].name);
            fx_add(b);
            continue;
        }
        for (int i = 0; i < S.ours.n; i++) {
            Player *p;
            if (e->who == 255) p = &S.ours.roster[i];
            else { if (i) break; p = chr_player(e->who); if (!p) break; }
            if (e->kind == 0) p->confidence = clampf(p->confidence + e->val / 100.0f, -1, 1);
            if (e->kind == 1) p->a[e->attr] = (uint8_t)clampf(p->a[e->attr] + e->val, 20, 99);
            if (e->kind == 2) p->fatigue = (int8_t)clampf(p->fatigue + e->val, 0, 80);
        }
        const char *who = e->who == 255 ? "모두" : chr_name(e->who);
        if (e->kind == 0) snprintf(b, sizeof(b), "%s 자신감 %s", who, e->val > 0 ? "▲" : "▼");
        else if (e->kind == 1) snprintf(b, sizeof(b), "%s %s %+d", who, ATTR_NAME[e->attr], e->val);
        else snprintf(b, sizeof(b), "%s 피로 %+d", who, e->val);
        fx_add(b);
    }
}

// ─────────────────────────────── 명령 실행
static void enter_hub(void);
static void start_match(int opp);
static void go_title(void);

static void hist_push(int spk, const char *text) {
    if (!text || !text[0]) return;
    if (S.nhist == 12) { memmove(&S.hist[0], &S.hist[1], sizeof(S.hist[0]) * 11); S.nhist--; }
    S.hist[S.nhist].who = spk == 255 ? 0 : chr_name(spk);
    snprintf(S.hist[S.nhist].text, sizeof(S.hist[0].text), "%.*s", u8_bytes(text, 30), text);
    S.nhist++;
}

// 인물의 표정을 바꾼다 (무대에 서 있는 모든 자리)
static void apply_expr(int ci, int frame, int emo) {
    for (int i = 0; i < STAGE_MAX; i++) if (S.slot_chr[i] == ci) { S.slot_frame[i] = frame; S.slot_emo[i] = emo; }
    stage_refresh();
}

// 대사 안 {표정} 중 글자가 이미 나온 것을 적용 (all = 남은 것 전부: 건너뛰기·다음 명령으로 넘어갈 때)
static void tags_update(bool all) {
    while (S.tag_i < S.tag_end && (all || S.shown >= STORY_TAGS[S.tag_i].pos)) {
        apply_expr(S.spk, STORY_TAGS[S.tag_i].f, STORY_TAGS[S.tag_i].g);
        S.tag_i++;
    }
}

static void start_say(const SOp *o) {
    S.tag_i = o->c; S.tag_end = o->c + o->d;
    if (S.text) hist_push(S.spk, S.text);
    S.spk = o->a;
    S.text = o->s;
    S.text_len = u8_len(o->s);
    S.shown = 0;
    if (o->b && o->a != 255)   // 대사 앞 [표정]: 무대에 서 있으면 (다음 지정까지 유지)
        for (int i = 0; i < STAGE_MAX; i++) if (S.slot_chr[i] == o->a) { S.slot_frame[i] = o->f; S.slot_emo[i] = o->g; }
    stage_refresh();
    tags_update(false);   // 맨 앞 {표정}
}

static void run(void) {
    dirty = true;
    tags_update(true);   // 넘어가는 대사의 남은 표정 전환을 마저 적용
    while (S.pc < STORY_NOPS) {
        const SOp *o = &STORY_OPS[S.pc];
        switch (o->op) {
        case SO_SAY: start_say(o); S.pc++; return;
        case SO_BG: view_stage_bg(o->a); S.pc++; break;
        case SO_TITLE: S.title = o->s; S.title_on = true; S.text = 0; S.pc++; stage_refresh(); return;
        case SO_SHOW:
            if (o->a < STAGE_MAX) { S.slot_chr[o->a] = o->b; S.slot_frame[o->a] = o->f; S.slot_emo[o->a] = o->g; }
            S.pc++;
            break;
        case SO_HIDE:
            if (o->a == 255) stage_clear();
            else if (o->a < STAGE_MAX) { S.slot_chr[o->a] = -1; view_stage_hide(o->a); }
            S.pc++;
            break;
        case SO_CHOICE:
            S.choice_on = true; S.choice_first = S.pc + 1; S.choice_n = o->a; S.choice_sel = 0;
            S.choice_prompt = o->s;
            S.spk = 255;
            stage_refresh();
            return;
        case SO_OPT: S.pc++; break;
        case SO_EMO: apply_expr(o->a, o->f, o->g); S.pc++; break;   // 말하지 않는 인물의 반응 컷
        case SO_JUMP: S.pc = o->c; break;
        case SO_IF: S.pc = flag_on(o->a) ? o->c : S.pc + 1; break;
        case SO_EPISODE: S.ep = o->a; S.ep_title = o->s; save_game(S.pc); S.pc++; break;
        case SO_OPP: load_opp(o->a); S.pc++; break;
        case SO_ENDING: save_ending(o->a); go_title(); return;
        case SO_DO: apply_effects(o->d, o->a); S.pc++; break;
        case SO_HUB:
            S.weeks = o->a; S.week = 1; S.hub_target = o->c; S.save_op = S.pc; S.pc++;
            S.trained = S.talked = S.analyzed = S.indiv_done = false;
            enter_hub();
            return;
        case SO_MATCH: S.win_target = o->c; S.lose_target = o->d; start_match(o->a); return;
        case SO_RETURN: S.in_talk = false; S.talked = true; enter_hub(); return;
        case SO_END: go_title(); return;
        default: S.pc++;
        }
    }
    go_title();
}

static void scene_at(int pc) {
    S.mode = MODE_SCENE;
    S.pc = pc;
    S.text = 0;
    S.choice_on = false;
    S.title_on = false;
    stage_clear();
    run();
}

static void pick_choice(int k) {
    if (k < 0 || k >= S.choice_n) return;
    const SOp *opt = &STORY_OPS[S.choice_first + k];
    S.fx[0] = 0;
    apply_effects(opt->d, opt->a);
    S.choice_on = false;
    S.pc = opt->c;
    run();
}

// 대사 넘기기: 아직 타자 중이면 끝까지 보이고, 다 보였으면 다음 명령
static void advance(void) {
    dirty = true;
    if (S.title_on) { S.title_on = false; run(); return; }
    if (S.text && S.shown < S.text_len) { S.shown = S.text_len; return; }
    run();
}

// ─────────────────────────────── 허브
// 관리 화면은 기존 얼굴만 쓰고 전신 스프라이트는 세우지 않는다.
static void management_stage(void) {
    view_stage_bg(BG_GYM);
    view_stage_hide(-1);
    view_stage_portrait_rect(0,PORTRAIT_OF[PTC_COACH][PE_NEUTRAL],true,6,25,104,126);
}

static void hub_stage(void) {
    management_stage();
    dirty = true;
}

static void enter_hub(void) {
    if (S.week > S.weeks) { scene_at(S.hub_target); return; }
    if (!S.talked && !S.trained && !S.analyzed && !S.indiv_done) save_game(S.save_op);   // 한 주가 시작될 때마다
    S.mode = MODE_HUB;
    S.hub_row_on = true;
    S.text = 0;
    S.choice_on = false;
    stage_enter(BG_GYM);
    hub_stage();
    dirty = true;
}

static void train_stage(void) {
    management_stage();
}

static void do_training(void) {
    static const float CH[3] = {0.35f, 0.6f, 0.85f};
    static const int FAT[3] = {5, 10, 17};
    S.ntr = 0;
    S.awake_pi = -1;
    int m = S.tr_menu, in = S.tr_int;
    if (m == 6) {   // 휴식
        for (int i = 0; i < S.ours.n; i++) {
            Player *p = &S.ours.roster[i];
            p->fatigue = (int8_t)maxi(0, p->fatigue - 25);
            p->confidence = clampf(p->confidence + 0.04f, -1, 1);
        }
        snprintf(S.tr_lines[S.ntr++], 64, "모두 푹 쉬었다. 피로 -25, 자신감 조금 ▲");
    } else {
        for (int i = 0; i < S.ours.n && S.ntr < 9; i++) {
            Player *p = &S.ours.roster[i];
            char line[64];
            int n = snprintf(line, sizeof(line), "%s", p->name);
            bool any = false;
            for (int k = 0; k < 2; k++) {
                int at = TR_ATTR[m][k];
                float ch = CH[in] * (p->fatigue > 40 ? 0.5f : 1.0f);
                if (randf() >= ch) continue;
                int g = 1 + (in == 2 && randf() < 0.35f);
                bool talent = p->potential & (1u << at);
                if (talent) g *= 2;
                p->a[at] = (uint8_t)mini(95, p->a[at] + g);
                n += snprintf(line + n, sizeof(line) - n, " %s+%d", ATTR_NAME[at], g);
                any = true;
                if (talent && !(p->awakened & (1u << at))) {
                    p->awakened |= 1u << at;
                    snprintf(S.tr_lines[S.ntr++], 64, "★ %s의 %s 재능이 깨어났다!", p->name, ATTR_NAME[at]);
                    if (S.awake_pi < 0) { S.awake_pi = i; snprintf(S.awake_txt, sizeof(S.awake_txt), "%s 재능 각성!", ATTR_NAME[at]); }
                }
            }
            int fat = FAT[in] - (p->a[A_STAMINA] - 65) / 8;
            p->fatigue = (int8_t)clampf(p->fatigue + maxi(1, fat), 0, 80);
            if (any && S.ntr < 9) snprintf(S.tr_lines[S.ntr++], 64, "%s", line);
        }
        if (S.ntr == 0) snprintf(S.tr_lines[S.ntr++], 64, "눈에 띄는 성과는 없었다…");
    }
    S.trained = true;
    roll_event();
    S.mode = MODE_TRESULT;
    if (S.awake_pi >= 0) {   // 재능이 깨어나면 그 선수 얼굴을 크게 보여 준다
        int pc = portrait_for_name(S.ours.roster[S.awake_pi].name);
        view_stage_hide(-1);
        if (pc >= 0) view_stage_portrait(0, PORTRAIT_OF[pc][PE_SURPRISE], true);
        else view_stage_actor(0, 0, S.awake_pi, FR_CHEER0, FR_CHEER1, 66, 2.8f, false, true);
    }
    dirty = true;
}

static void next_week(void) {
    if (!S.trained) { toast("이번 주 훈련을 먼저 정하세요"); return; }
    for (int i = 0; i < S.ours.n; i++) S.ours.roster[i].fatigue = (int8_t)maxi(0, S.ours.roster[i].fatigue - 12);
    S.week++;
    S.trained = S.talked = S.analyzed = S.indiv_done = false;
    S.hub_sel = 0;
    enter_hub();
}

static int talk_avail(int *chr_out, int *op_out, int max) {
    int n = 0;
    for (int k = 0; k < STORY_NTALKS && n < max; k++) {
        const STalk *t = &STORY_TALKS[k];
        if (t->n == S.talk_seen[t->chr] + 1 && S.ep >= t->ep && (t->flag == 255 || flag_on(t->flag))) { chr_out[n] = t->chr; op_out[n] = t->op; n++; }
    }
    return n;
}

static void do_analysis(void) {
    int cand_pi[64], cand_h[64], nc = 0;
    for (int i = 0; i < S.opp.n; i++)
        for (int h = 0; h < H_COUNT; h++)
            if ((S.opp.roster[i].habits & (1u << h)) && !(KNOWN[i] & (1u << h)) && nc < 64) { cand_pi[nc] = i; cand_h[nc] = h; nc++; }
    S.an_new[0] = 0;
    int reveal = flag_on(SFLAG_BRAIN) ? 2 : 1;   // 분석가: 한 주에 두 개
    for (int r = 0; r < reveal && nc > 0; r++) {
        int k = randi_range(0, nc - 1);
        KNOWN[cand_pi[k]] |= 1u << cand_h[k];
        int n = strlen(S.an_new);
        snprintf(S.an_new + n, sizeof(S.an_new) - n, "%s%s · %s", n ? " / " : "", S.opp.roster[cand_pi[k]].name, HABITS[cand_h[k]].name);
        cand_pi[k] = cand_pi[nc - 1]; cand_h[k] = cand_h[nc - 1]; nc--;
    }
    if (!S.an_new[0]) snprintf(S.an_new, sizeof(S.an_new), "더 찾을 버릇이 없다. 다 읽었다.");
    S.analyzed = true;
    S.mode = MODE_ANALYSIS;
    dirty = true;
}

// ─────────────────────────────── 경기
// 팀의 홈 경기장 (opp -1: 우리 리부트)
static int home_venue(int opp) {
    static const uint8_t V[OPP_COUNT] = {[OPP_HANBIT] = VENUE_HBU, [OPP_PRO] = VENUE_PNK, [OPP_HAEGANG] = VENUE_HGE, [OPP_PNK2] = VENUE_PN2,
                                         [OPP_HANBIT2] = VENUE_HBU, [OPP_STEEL] = VENUE_STW, [OPP_GRN] = VENUE_GRN, [OPP_PAS] = VENUE_PAS};
    return opp < 0 ? VENUE_RBT : V[opp];
}
static void start_match(int opp) {
    if (opp != S.opp_id) load_opp(opp);
    static Team a;
    a = S.ours;
    for (int i = 0; i < a.n; i++) a.roster[i].energy = 100 - a.roster[i].fatigue;
    for (int i = 0; i < MAX_ROSTER; i++) a.coach.known[i] = KNOWN[i];
    // 대본대로: 5화까지는 상대 팀 체육관으로 원정, 오픈컵은 중립 경기장, 결승은 결승 경기장
    view_set_venue(opp == OPP_PRO ? VENUE_FINAL : opp == OPP_STEEL || opp == OPP_GRN ? VENUE_ARENA : home_venue(opp));
    view_init_teams(&a, &S.opp, randi_range(1, 1 << 30));
    pal_init(BG_PALETTE, a.rgb, S.opp.rgb);
    pal_init(BG_PALETTE_SUB, a.rgb, S.opp.rgb);
    S.mode = MODE_MATCH;
    char b[96];
    int k = 0;
    for (int i = 0; i < MAX_ROSTER; i++) for (int h = 0; h < H_COUNT; h++) if (KNOWN[i] & (1u << h)) k++;
    snprintf(b, sizeof(b), "분석해 둔 상대 버릇 %d개 — 작전판·선수 카드에서 빨간 글씨", k);
    ui_log(b);
}

void story_match_done(void) {
    bool win = M.winner == 0;
    if (win) S.wins++; else S.losses++;
    result_take();
    memset(S.grow, 0, sizeof(S.grow));
    if (win && cup_round() >= 0) S.cup[cup_round()] = (uint8_t)(0x80 | M.sets[0] << 4 | M.sets[1]);
    for (int i = 0; i < MAX_ROSTER; i++) KNOWN[i] |= M.teams[0].coach.known[i];   // 경기에서 간파한 버릇도 노트에 남는다
    // 경기에서 배운다: 많이 뛴(지친) 선수일수록 자란다. 진 경기에서도 배운다
    for (int i = 0; i < S.ours.n; i++) {
        const Player *q = &M.teams[0].roster[i];
        int tired = (int)((100 - S.ours.roster[i].fatigue - q->energy) / 12);
        for (int k = 0; k < mini(4, tired); k++) {
            int at = randi_range(0, 14);
            if (S.ours.roster[i].a[at] >= 95) continue;
            S.ours.roster[i].a[at]++;
            S.grow[i][at]++;
        }
    }
    {   // 작전판에서 정한 전술은 다음 경기에도 이어진다
        const Coach *c = &M.teams[0].coach;
        Coach *o = &S.ours.coach;
        o->serve_risk = c->serve_risk; o->tempo = c->tempo; o->ace_reliance = c->ace_reliance; o->block_commit = c->block_commit;
        o->defense = c->defense; o->receive = c->receive; o->route = c->route; o->cover = c->cover;
    }
    stage_enter(BG_COURT);
    result_open(win);   // 결과 → (오픈컵이면 대진표) → 이야기
}

// ─────────────────────────────── 타이틀
static void title_stage(void) {
    stage_enter(BG_TITLE);   // 키 비주얼 한 장 (선수 스프라이트는 세우지 않는다)
    view_stage_hide(-1);
}

static void go_title(void) {
    build_story_team(&S.ours);
    load_opp(OPP_HANBIT);
    save_peek();
    S.title_sel = save_info.ok ? TM_CONT : TM_NEW; S.title_ask = false;
    S.mode = MODE_TITLE;
    S.title_on = false;
    S.text = 0;
    title_stage();
    dirty = true;
}

void story_init(void) {
    memset(&S, 0, sizeof(S));
    for (int i = 0; i < STAGE_MAX; i++) S.slot_chr[i] = -1;
    go_title();
}

static void start_story(void) {
    memset(&S, 0, sizeof(S));
    build_story_team(&S.ours);
    load_opp(OPP_HANBIT);
    for (int i = 0; i < STAGE_MAX; i++) S.slot_chr[i] = -1;
    stage_enter(BG_BLACK);
    scene_at(STORY_START);
}

// ─────────────────────────────── 일반 대전: 팀 고르기
#define FREE_N 8
static const struct { int8_t opp; const char *note; } FREE_T[FREE_N] = {   // opp -1: 리부트
    {-1, 0}, {OPP_PRO, "리그 최강"}, {OPP_GRN, "젊은 프로팀"}, {OPP_STEEL, "높은 블로킹"}, {OPP_HAEGANG, "노련한 실업팀"}, {OPP_PNK2, "내일의 프로"}, {OPP_HANBIT, "빠른 대학팀"}, {OPP_PAS, "끈적한 수비"}};
static Team free_reboot;      // 우승한 저장이 있으면 그때의 명단
static uint8_t free_ovr[FREE_N];
static const char *free_name[FREE_N];
static int8_t free_last[2] = {1, 2};   // 지난번에 고른 팀 (처음에는 핑크스톰 대 그린웨이브)

static int team_ovr(const Team *t) {
    int sum = player_ovr(&t->roster[t->libero]);
    for (int i = 0; i < 6; i++) sum += player_ovr(&t->roster[t->starters[i]]);
    return (sum + 3) / 7;
}
static void free_team(Team *t, int k) {
    static Team other;
    int o = FREE_T[k].opp;
    if (o < 0) *t = free_reboot;
    else if (o == OPP_PRO) build_teams(t, &other);   // 프로팀은 이야기 속보다 센 제 실력으로
    else if (o == OPP_GRN) build_teams(&other, t);
    else build_story_opp(t, o);
}
// 두 팀 유니폼 색이 비슷하면 상대가 원정복을 입는다: 입은 옷까지 비슷하면 필드 선수와 리베로 색을 맞바꾸고, 점수판 색만 비슷하면 점수판만 희게
static bool rgb_near(const uint8_t *p, const uint8_t *q) {
    int d = 0;
    for (int i = 0; i < 3; i++) d += (p[i] - q[i]) * (p[i] - q[i]);
    return d < 90 * 90;
}
static void free_away_kit(const Team *a, Team *b) {
    if (!rgb_near(a->rgb, b->rgb)) return;
    int k = r3_kit(b->short_name);
    b->away = rgb_near(r3_kit_rgb(r3_kit(a->short_name), false), r3_kit_rgb(k, false));
    if (b->away) { memcpy(b->rgb, r3_kit_rgb(k, true), 3); memcpy(b->lib_rgb, r3_kit_rgb(k, false), 3); return; }
    for (int i = 0; i < 3; i++) { b->rgb2[i] = b->lib_rgb[i] = b->rgb[i]; b->rgb[i] = 0xe6; }
}
static int team_star(const Team *t) {   // 화면에 세울 얼굴: 초상이 있는 선발 가운데 으뜸 (리베로 빼고)
    int best = -1;
    for (int i = 0; i < 6; i++) {
        int pi = t->starters[i];
        if (portrait_for_name(t->roster[pi].name) >= 0 && (best < 0 || player_ovr(&t->roster[pi]) > player_ovr(&t->roster[best]))) best = pi;
    }
    return best;
}
#define FR_PX(k) ((k) ? 170 : 6)
static void free_stage(void) {
    free_team(&S.ours, S.fr_pick[0]);
    free_team(&S.opp, S.fr_pick[1]);
    free_away_kit(&S.ours, &S.opp);
    view_stage(&S.ours, &S.opp);
    view_stage_bg(BG_GYM);
    S.fr_pal = true;   // 팀 색은 그림을 다 그린 뒤에 바꾼다 (먼저 바꾸면 그리는 동안 앞 그림이 새 색으로 번쩍인다)
    view_stage_hide(-1);
    for (int k = 0; k < 2; k++) {
        const Team *t = k ? &S.opp : &S.ours;
        int st = team_star(t), pc = st >= 0 ? portrait_for_name(t->roster[st].name) : -1;
        if (pc >= 0 && !(k && S.fr_net)) view_stage_portrait_rect(k, PORTRAIT_OF[pc][PE_NEUTRAL], S.fr_step == 2 || S.fr_step == k, FR_PX(k), 27, 80, 97);
    }
    dirty = true;
}
static void free_open(bool net) {
    S.fr_net = net;
    if (net || !(save_info.champ && load_game())) build_story_team(&S.ours);      // 온라인은 두 기기에 똑같이 있는 기본 팀으로만
    free_reboot = S.ours;
    for (int i = 0; i < free_reboot.n; i++) { free_reboot.roster[i].energy = 100; free_reboot.roster[i].fatigue = 0; }
    static Team t;
    for (int k = 0; k < FREE_N; k++) { free_team(&t, k); free_ovr[k] = (uint8_t)team_ovr(&t); free_name[k] = t.name; }
    S.fr_pick[0] = free_last[0]; S.fr_pick[1] = free_last[1];
#ifdef SPIKE_HOST
    if (getenv("SPIKE_TEAMS") && !net) sscanf(getenv("SPIKE_TEAMS"), "%d,%d", &S.fr_pick[0], &S.fr_pick[1]);      // 시험: 처음부터 이 두 팀으로 (FREE_T 의 번호)
#endif
    S.fr_step = 0;
    S.title_on = false;
    S.mode = MODE_TEAMS;
    free_stage();
}
void story_free_again(void) {
#ifdef SPIKE_NET
    net_close();
#endif
    free_open(S.fr_net);
}
static void free_start(void) {
    free_last[0] = (int8_t)S.fr_pick[0]; free_last[1] = (int8_t)S.fr_pick[1];
    view_set_venue(home_venue(FREE_T[S.fr_pick[0]].opp));   // 우리 팀 홈 경기
    view_init_teams(&S.ours, &S.opp, randi_range(1, 1 << 30));
    pal_init(BG_PALETTE, S.ours.rgb, S.opp.rgb);
    pal_init(BG_PALETTE_SUB, S.ours.rgb, S.opp.rgb);
    S.mode = MODE_FREE;
}

#ifdef SPIKE_NET
// ─────────────────────────────── 온라인 대전: 방 만들기·들어가기
static void net_open(void) { S.mode = MODE_NET; S.net_sel = 0; S.net_pad = false; free_last[0] = (int8_t)S.fr_pick[0]; net_open_search(); dirty = true; }
static void net_start(void) {      // 두 기기가 같은 팀·같은 순서로 연다: 방 주인이 왼쪽 (홈)
    net_teams(&S.fr_pick[0], &S.fr_pick[1]);
    free_team(&S.ours, S.fr_pick[0]); free_team(&S.opp, S.fr_pick[1]);
    free_away_kit(&S.ours, &S.opp);
    net_begin();
    view_set_venue(home_venue(FREE_T[S.fr_pick[0]].opp));
    view_init_teams(&S.ours, &S.opp, randi_range(1, 1 << 30));
    pal_init(BG_PALETTE, S.ours.rgb, S.opp.rgb);
    pal_init(BG_PALETTE_SUB, S.ours.rgb, S.opp.rgb);
    S.mode = MODE_FREE;
}
#endif

// ─────────────────────────────── 저장 (화가 시작될 때와 훈련 캠프의 매주)
// 능력치·관계·플래그만 담고, 이름·외모처럼 게임이 아는 것은 담지 않는다. 플래그·면담은 이름 해시로 적어 대본을 고쳐도 이어진다
typedef struct { uint8_t a[A_COUNT]; int8_t conf, fatigue; uint16_t potential, awakened, habits; } SavePlayer;
typedef struct {
    uint32_t magic, sum;
    uint8_t ep, kind, ord, week;             // kind 0 화 시작, 1 훈련 캠프. ord: 그 화에서 몇 번째 캠프인가
    uint8_t opp, wins, losses, endings;      // endings: 본 엔딩 비트
    uint8_t playing, champ, tac[4];          // playing 0 = 엔딩까지 봤다
    float tf[3];
    int8_t recruit[MAX_ROSTER];
    SavePlayer p[MAX_ROSTER];
    uint16_t book[7][MAX_ROSTER];   // 저장 크기를 바꾸지 않으려고 7팀분만 (OPP_PAS 노트는 저장 안 됨)
    uint16_t flag[64], talk[24]; uint8_t talk_n[24];
    // 4판(2026-12-22)에 더한 것. 새 칸은 늘 끝에 더하고 옛 크기를 save_read 에 남긴다
    int8_t lineup[7]; uint8_t lineup_fixed;  // 선발 여섯·리베로의 명단 번호 + 1 (0 = 정한 적 없음)
    uint8_t cup[3], atk;                     // atk: 공격 코스 지시 넷 (두 비트씩). 예전 저장은 0 = 모두 맡김
} SaveData;
#define SAVE_MAGIC 0x53504B34u   // "SPK4"
#define SAVE_MAGIC3 0x53504B33u  // "SPK3": 선발·대진표 칸이 없던 저장
#define SAVE_SIZE3 offsetof(SaveData, lineup)
_Static_assert(SAVE_SIZE3 == 704 && sizeof(SaveData) == SAVE_SIZE3 + 12, "저장 자료의 크기가 바뀌었다");
static uint16_t hash16(const char *s) { uint32_t h = 2166136261u; for (; *s; s++) h = (h ^ (uint8_t)*s) * 16777619u; h ^= h >> 16; return (uint16_t)(h ? h : 1); }
static uint32_t save_sum(const SaveData *d, size_t n) {
    const uint8_t *b = (const uint8_t *)d;
    uint32_t h = 2166136261u;
    for (size_t i = 8; i < n; i++) h = (h ^ b[i]) * 16777619u;
    return h;
}
static bool save_read(SaveData *d) {
    if (plat_load(d, sizeof(*d)) && d->magic == SAVE_MAGIC) return d->sum == save_sum(d, sizeof(*d));
    // 옛 저장(3판): 짧은 크기로 다시 읽고 새 칸은 비운다 → 기본 선발로 이어진다
    if (!plat_load(d, SAVE_SIZE3) || d->magic != SAVE_MAGIC3 || d->sum != save_sum(d, SAVE_SIZE3)) return false;
    memset((uint8_t *)d + SAVE_SIZE3, 0, sizeof(*d) - SAVE_SIZE3);
    return true;
}
static void save_write(SaveData *d) { d->magic = SAVE_MAGIC; d->sum = save_sum(d, sizeof(*d)); if (!plat_save(d, sizeof(*d))) { char b[64]; snprintf(b, sizeof(b), "저장 실패: 저장할 곳이 없다 (%s)", save_why); fx_add(b); } }
static void save_peek(void) {
    static SaveData d;
    memset(&save_info, 0, sizeof(save_info));
    if (!save_read(&d)) return;
    save_info.ok = d.playing; save_info.ep = d.ep; save_info.endings = d.endings; save_info.champ = d.champ;
}
static void lineup_store(SaveData *d) {
    for (int i = 0; i < 7; i++) d->lineup[i] = (int8_t)(lineup_pi(i) + 1);
    d->lineup_fixed = S.ours.lineup_fixed;
}
// 선발은 정한 자리에서 바로 남긴다. 이번 주에 한 훈련까지 저장하면 이어하기로 한 주를 두 번 쓰게 되므로 그 칸만 고친다
static void save_lineup(void) {
    static SaveData d;
    if (!save_read(&d) || !d.playing || d.ep != S.ep) return;
    lineup_store(&d);
    save_write(&d);
}
static void save_game(int op) {
    static SaveData d;
    bool had = save_read(&d);
    uint8_t endings = had ? d.endings : 0, champ = had ? d.champ : 0;
    memset(&d, 0, sizeof(d));
    d.endings = endings; d.champ = champ; d.playing = 1;
    d.ep = S.ep; d.kind = STORY_OPS[op].op == SO_HUB; d.week = S.week; d.opp = S.opp_id; d.wins = S.wins; d.losses = S.losses;
    for (int i = op; i >= 0 && STORY_OPS[i].op != SO_EPISODE; i--) d.ord += STORY_OPS[i].op == SO_HUB;
    const Coach *c = &S.ours.coach;
    d.tac[0] = c->defense; d.tac[1] = c->receive; d.tac[2] = c->route; d.tac[3] = c->cover | c->block_commit << 4;
    d.atk = c->course | c->tips << 2 | c->versus << 4 | c->rough << 6;
    d.tf[0] = c->serve_risk; d.tf[1] = c->tempo; d.tf[2] = c->ace_reliance;
    memcpy(d.recruit, S.recruit, sizeof(d.recruit));
    for (int i = 0; i < MAX_ROSTER; i++) {
        const Player *p = &S.ours.roster[i];
        SavePlayer *q = &d.p[i];
        memcpy(q->a, p->a, sizeof(q->a));
        q->conf = (int8_t)(p->confidence * 100); q->fatigue = p->fatigue; q->potential = p->potential; q->awakened = p->awakened; q->habits = p->habits;
    }
    memcpy(d.book, S.book, sizeof(d.book));
    lineup_store(&d);
    memcpy(d.cup, S.cup, sizeof(d.cup));
    int n = 0;
    for (int i = 0; i < STORY_NFLAGS && n < 64; i++) if (flag_on(i)) d.flag[n++] = hash16(STORY_FLAGS[i]);
    n = 0;
    for (int i = 0; i < STORY_NCHARS && n < 24; i++) if (S.talk_seen[i]) { d.talk[n] = hash16(STORY_CHARS[i].name); d.talk_n[n++] = S.talk_seen[i]; }
    save_write(&d);
}
static bool load_game(void) {
    static SaveData d;
    if (!save_read(&d)) return false;
    memset(&S, 0, sizeof(S));
    for (int i = 0; i < STAGE_MAX; i++) S.slot_chr[i] = -1;
    build_story_team(&S.ours);
    for (int i = 0; i < MAX_ROSTER; i++) {
        S.recruit[i] = d.recruit[i];
        if (d.recruit[i] > 0 && d.recruit[i] <= RCT_COUNT) build_recruit(&S.ours.roster[i], d.recruit[i] - 1);
        Player *p = &S.ours.roster[i];
        const SavePlayer *q = &d.p[i];
        memcpy(p->a, q->a, sizeof(q->a));
        p->confidence = q->conf / 100.0f; p->fatigue = q->fatigue; p->potential = q->potential; p->awakened = q->awakened; p->habits = q->habits;
    }
    if (d.lineup[0]) {   // 선발: 번호가 겹치거나 자리에 맞지 않으면 기본 선발로 둔다
        int lu[7], seen = 0;
        bool ok = true;
        for (int i = 0; i < 7; i++) {
            lu[i] = d.lineup[i] - 1;
            if (lu[i] < 0 || lu[i] >= S.ours.n || (seen >> lu[i] & 1)) { ok = false; break; }
            seen |= 1 << lu[i];
        }
        if (ok && !lineup_error(lu)) {
            for (int i = 0; i < 6; i++) S.ours.starters[i] = lu[i];
            S.ours.libero = lu[6];
            S.ours.lineup_fixed = d.lineup_fixed;
        }
    }
    memcpy(S.cup, d.cup, sizeof(S.cup));
    Coach *c = &S.ours.coach;
    c->defense = d.tac[0]; c->receive = d.tac[1]; c->route = d.tac[2]; c->cover = d.tac[3] & 15; c->block_commit = d.tac[3] >> 4;
    c->course = d.atk & 3; c->tips = d.atk >> 2 & 3; c->versus = d.atk >> 4 & 3; c->rough = d.atk >> 6 & 3;
    c->serve_risk = d.tf[0]; c->tempo = d.tf[1]; c->ace_reliance = d.tf[2];
    memcpy(S.book, d.book, sizeof(d.book));
    for (int i = 0; i < STORY_NFLAGS; i++) { uint16_t h = hash16(STORY_FLAGS[i]); for (int k = 0; k < 64; k++) if (d.flag[k] == h) flag_set(i); }
    for (int i = 0; i < STORY_NCHARS; i++) { uint16_t h = hash16(STORY_CHARS[i].name); for (int k = 0; k < 24; k++) if (d.talk[k] == h) S.talk_seen[i] = d.talk_n[k]; }
    S.ep = d.ep; S.wins = d.wins; S.losses = d.losses; S.week = d.week;
    load_opp(d.opp < OPP_COUNT ? d.opp : OPP_HANBIT);
    int op = -1, ord = 0;
    for (int i = 0; i < STORY_NOPS; i++) {      // 저장한 화의 시작, 또는 그 화의 몇 번째 캠프
        if (STORY_OPS[i].op == SO_EPISODE) { if (op >= 0) break; if (STORY_OPS[i].a == d.ep) { op = i; S.ep_title = STORY_OPS[i].s; } }
        else if (op >= 0 && d.kind && STORY_OPS[i].op == SO_HUB && ++ord == d.ord) { op = i; break; }
    }
    if (op < 0) return false;
    S.save_op = op;
    return true;
}
static void continue_story(void) {
    if (!load_game()) { start_story(); return; }
    int op = S.save_op, week = S.week;
    stage_enter(BG_BLACK);
    if (STORY_OPS[op].op == SO_HUB) {
        S.weeks = STORY_OPS[op].a; S.week = week; S.hub_target = STORY_OPS[op].c; S.pc = op + 1;
        enter_hub();
    } else scene_at(op);
}
static void save_ending(int n) {
    static SaveData d;
    save_game(S.save_op);
    if (!save_read(&d)) return;
    d.endings |= 1u << n; d.playing = 0;
    if (flag_on(SFLAG_CHAMP)) d.champ = 1;
    save_write(&d);
}

// 타이틀 메뉴는 자리가 고정된 두 줄이다 (2026-12-27 사용자 "처음부터 이어하기 한줄. 대전하기 온라인 한줄.").
#define TITLE_N 4
#define TITLE_H 50
#define TURN_X 186      // 세로·가로 단추 (PC·안드로이드 판만)
static int title_x(int i) { return i & 1 ? 129 : 8; }
static int title_y(int i) { return 48 + i / 2 * 56; }
static int title_w(int i) { return i & 1 ? 119 : 121; }
#define NEW_Y 158        // 새 버전 안내 띠: 조작 도움말 자리에 뜬다
#define NEW_H 30
#ifdef SPIKE_NET
#define TITLE_NEW net_new_version()
#else
#define TITLE_NEW NULL
#endif
static bool title_can(int i) { return i < TITLE_N && (i != TM_CONT || save_info.ok); }

// ─────────────────────────────── 입력
static bool hit(int tx, int ty, int x, int y, int w, int h) { return tx >= x && tx < x + w && ty >= y && ty < y + h; }

// 아래 화면 버튼 막대 (허브·훈련 공용)
#define BAR_Y 166
#define BAR_H 24
static int bar_x(int i, int n) { return 2 + i * (252 / n); }
static int bar_w(int n) { return 252 / n - 3; }

#define LU_CY(i) (18 + (i) / 2 * 22)   // 선발 후보 칸 (두 줄로 여섯 칸씩)
#define HUB_N (cup_round() >= 0 ? 7 : 6)   // 허브 버튼: 0~4 아래 줄, 5 선발 짜기, 6 대진표 (오픈컵 때만)
static int hub_ux(int k) { return k == 6 || HUB_N == 6 ? 194 : 132; }
#define HUB_UY 143
#define HUB_UW 60
#define HUB_UH 21

#define OPT_Y(i) (20 + (i) * 30)
#define TALK_Y(i) (18 + (i) * 27)

#define FR_Y(i) (20 + (i) * 18)   // 8팀: 마지막 줄이 하단 버튼(BAR_Y 166)에 안 가리게
static void free_set(int k) {   // 지금 고르는 쪽의 팀을 바꾼다. 같은 팀끼리는 붙지 않는다: 우리가 상대 팀을 고르면 서로 맞바꾼다
    int side = S.fr_step ? 1 : 0;
    if (S.fr_pick[side] == k) return;
    if (S.fr_pick[1 - side] == k) { if (side) return; S.fr_pick[1] = S.fr_pick[0]; }
    S.fr_pick[side] = k;
    free_stage();
}
static void free_goto(int step) { S.fr_step = step; free_stage(); }
#ifdef SPIKE_NET
static void net_open(void);
#endif
static void free_input(uint32_t down, int tx, int ty, bool touched) {
#ifdef SPIKE_NET
    if (S.fr_net) {      // 온라인: 내 팀만 고른다
        int k = S.fr_pick[0] + ((down & KEY_DOWN) ? 1 : (down & KEY_UP) ? FREE_N - 1 : 0);
        bool ok = down & (KEY_A | KEY_START), bk = down & KEY_B;
        if (touched) {
            for (int i = 0; i < FREE_N; i++) if (hit(tx, ty, 4, FR_Y(i), 248, 17)) k = i;
            if (hit(tx, ty, bar_x(0, 3), BAR_Y, bar_w(3), BAR_H)) bk = true;
            else if (hit(tx, ty, bar_x(2, 3), BAR_Y, bar_w(3), BAR_H)) ok = true;
            else if (hit(tx, ty, bar_x(1, 3), BAR_Y, bar_w(3), BAR_H)) down |= KEY_Y;
        }
        if (down & KEY_Y) k = S.fr_pick[0] + randi_range(1, FREE_N - 1);
        k %= FREE_N;
        if (k != S.fr_pick[0]) free_set(k);
        if (bk) go_title(); else if (ok) net_open();
        return;
    }
#endif
    int side = S.fr_step ? 1 : 0, d = (down & KEY_DOWN) ? 1 : (down & KEY_UP) ? -1 : 0;
    if (d && S.fr_step < 2) {
        int k = S.fr_pick[side];
        do k = (k + d + FREE_N) % FREE_N; while (side && k == S.fr_pick[0]);
        free_set(k);
    }
    bool back = down & KEY_B, rnd = down & KEY_Y, go = down & KEY_START, next = down & KEY_A;
    if (touched) {
        for (int i = 0; i < FREE_N; i++) if (hit(tx, ty, 4, FR_Y(i), 248, 17)) {
            if (S.fr_step == 2) S.fr_step = 1;
            if (S.fr_step == 1 && i == S.fr_pick[0]) { toast("같은 팀끼리는 붙을 수 없다"); return; }
            free_set(i);
            free_goto(S.fr_step + 1);
            return;
        }
        if (hit(tx, ty, bar_x(0, 3), BAR_Y, bar_w(3), BAR_H)) back = true;
        else if (hit(tx, ty, bar_x(1, 3), BAR_Y, bar_w(3), BAR_H)) rnd = true;
        else if (hit(tx, ty, bar_x(2, 3), BAR_Y, bar_w(3), BAR_H)) { if (S.fr_step == 2) go = true; else next = true; }
    }
    if (rnd) {
        int k;
        do k = randi_range(0, FREE_N - 1); while (k == S.fr_pick[0] || k == S.fr_pick[1]);
        if (S.fr_step == 2) S.fr_step = 1;
        free_set(k);
    } else if (go || (next && S.fr_step == 2)) free_start();
    else if (next) free_goto(S.fr_step + 1);
    else if (back) { if (S.fr_step) free_goto(S.fr_step - 1); else go_title(); }
}

#ifdef SPIKE_NET
#define NET_Y(i) (22 + (i) * 28)      // 방 만들기 · 코드로 들어가기 · 같은 와이파이의 방들
#define PAD_X(k) (8 + (k) % 3 * 81)
#define PAD_Y(k) (58 + (k) / 3 * 26)
#define PAD_W 78
#define PAD_H 24
static void pad_input(uint32_t down, int tx, int ty, bool touched) {      // 숫자판: 1~9 · 지우기 · 0 · 들어가기
    bool go = down & KEY_A; int k = S.net_key;
    if (down & KEY_UP) k = (k + 9) % 12;
    if (down & KEY_DOWN) k = (k + 3) % 12;
    if (down & KEY_LEFT) k = k / 3 * 3 + (k + 2) % 3;
    if (down & KEY_RIGHT) k = k / 3 * 3 + (k + 1) % 3;
    if (touched) for (int i = 0; i < 12; i++) if (hit(tx, ty, PAD_X(i), PAD_Y(i), PAD_W, PAD_H)) { k = i; go = true; }
    S.net_key = k;
    if ((down & KEY_B) || (touched && hit(tx, ty, bar_x(0, 1), BAR_Y, bar_w(1), BAR_H))) { S.net_pad = false; return; }
    if (!go) return;
    if (k == 9) { if (S.net_len) { S.net_num /= 10; S.net_len--; } }
    else if (k == 11) { if (S.net_len == 6) net_join_code(S.net_num, S.fr_pick[0]); else toast("코드는 여섯 자리다"); }
    else if (S.net_len < 6) { S.net_num = S.net_num * 10 + (k == 10 ? 0 : k + 1); if (++S.net_len == 6) S.net_key = 11; }
}
static void net_input(uint32_t down, int tx, int ty, bool touched) {
    int n; const NetRoom *r = net_rooms(&n);
    const char *e = net_error();
    if (e) { toast(e); net_open_search(); S.net_sel = 0; return; }
    dirty = true;                                                  // 방 목록이 바뀐다
    const int st = net_state();
    if (st == NS_READY) { if (net_host_side() || net_rally_here()) net_start(); return; }
    bool back = down & KEY_B, go = down & KEY_A;
    if (touched && hit(tx, ty, bar_x(0, 1), BAR_Y, bar_w(1), BAR_H)) back = true;
    if (st != NS_SEARCH) { if (back) { net_close(); net_open_search(); } return; }
    if (S.net_pad) { pad_input(down, tx, ty, touched); return; }
    n += 1;                                                        // 코드로 들어가기 한 줄
    if (S.net_sel > n) S.net_sel = n;
    if (down & KEY_UP) S.net_sel = (S.net_sel + n) % (n + 1);
    if (down & KEY_DOWN) S.net_sel = (S.net_sel + 1) % (n + 1);
    if (touched) for (int i = 0; i <= n; i++) if (hit(tx, ty, 4, NET_Y(i), 248, 25)) { S.net_sel = i; go = true; }
    if (back) { net_close(); S.mode = MODE_TEAMS; free_stage(); return; }
    if (!go) return;
    if (S.net_sel == 0) net_open_host(S.fr_pick[0]);
    else if (S.net_sel == 1) { S.net_pad = true; S.net_num = S.net_len = 0; S.net_key = 0; }
    else if (!r[S.net_sel - 2].same) toast("게임 버전이 서로 다르다");
    else if (r[S.net_sel - 2].team == S.fr_pick[0]) toast("같은 팀이다 · 뒤로 가서 다른 팀을 고르세요");
    else net_join(S.net_sel - 2, S.fr_pick[0]);
}
#endif

void story_update(uint32_t down, uint32_t held, int tx, int ty, bool touched, float dt) {
    if (S.toast_t > 0 && --S.toast_t == 0) dirty = true;
    if (S.fx_t > 0 && --S.fx_t == 0) { S.fx[0] = 0; dirty = true; }
    if (down || touched) dirty = true;
    if (S.mode == MODE_SCENE && S.text && S.shown < S.text_len) {
        float sp = (held & KEY_B) ? 160.0f : 38.0f;
        int was = (int)S.shown;
        S.shown = minf(S.text_len, S.shown + dt * sp);
        if ((int)S.shown / 3 != was / 3) snd(SND_TEXT, 0.8f, 0);      // 대사 타자음
        tags_update(false);
    }
    switch (S.mode) {
    case MODE_FREE:
        if ((held & KEY_L) && (down & KEY_START)) {
#ifdef SPIKE_NET
            net_close();
#endif
            go_title();
        }   // 일반 대전에서 타이틀로
        return;
    case MODE_MATCH:
        return;
    case MODE_TITLE:
    {
        int pick = -1, was = S.title_sel, to = was;
        static bool news; if (news != (TITLE_NEW != NULL)) { news = !news; dirty = true; }
        if (down & (KEY_UP | KEY_DOWN)) to = was ^ 2;
        if (down & (KEY_LEFT | KEY_RIGHT)) to = was ^ 1;
        if (!title_can(to)) to = down & (KEY_UP | KEY_DOWN) ? to & 2 : was;      // 없는 칸이면 그 줄의 첫 칸
        S.title_sel = to;
        if (down & KEY_A) pick = S.title_sel;
        if (touched) for (int i = 0; i < TITLE_N; i++) if (title_can(i) && hit(tx, ty, title_x(i), title_y(i), title_w(i), TITLE_H)) pick = S.title_sel = i;
        if (S.title_sel != was) S.title_ask = false;
#ifdef SPIKE_HOST
        if ((down & KEY_SELECT) || (touched && hit(tx, ty, TURN_X, 0, 256 - TURN_X, 26))) { plat_turn(); return; }
        if (TITLE_NEW && ((down & KEY_X) || (touched && hit(tx, ty, 8, NEW_Y, 240, NEW_H)))) { plat_net_cmd(NM_PAGE, 0); return; }
#endif
        if (pick < 0) return;
        if (pick == TM_NEW && save_info.ok && !S.title_ask) { S.title_ask = true; return; }
        if (pick == TM_CONT) continue_story();
        else if (pick == TM_NEW) start_story();
        else free_open(pick == TM_NET);
        return;
    }
    case MODE_SCENE:
        if (S.choice_on) {
            if (down & KEY_UP) S.choice_sel = (S.choice_sel + S.choice_n - 1) % S.choice_n;
            if (down & KEY_DOWN) S.choice_sel = (S.choice_sel + 1) % S.choice_n;
            if (down & KEY_A) { pick_choice(S.choice_sel); return; }
            if (touched)
                for (int i = 0; i < S.choice_n; i++)
                    if (hit(tx, ty, 6, OPT_Y(i), 244, 27)) { pick_choice(i); return; }
            return;
        }
        if (down & KEY_START) {   // 건너뛰기: 다음 선택지·허브·경기까지
            for (int k = 0; k < 400 && S.mode == MODE_SCENE && !S.choice_on; k++) {
                if (S.title_on) { if (k) break; S.title_on = false; }   // 제목 카드에서는 멈춘다
                else if (S.text) S.shown = S.text_len;
                run();
            }
            return;
        }
        if ((down & KEY_A) || touched) advance();
        return;
    case MODE_HUB: {
        int pick = -1;
        if (down & KEY_LEFT) { if (!S.hub_row_on) S.hub_sel = (S.hub_sel + HUB_N - 1) % HUB_N; S.hub_row_on = false; }
        if (down & KEY_RIGHT) { if (!S.hub_row_on) S.hub_sel = (S.hub_sel + 1) % HUB_N; S.hub_row_on = false; }
        if (down & (KEY_UP | KEY_DOWN)) {
            S.hub_row_on = true;
            S.row_sel = (S.row_sel + 7 + ((down & KEY_DOWN) ? 1 : -1)) % 7;
            hub_stage();
        }
        if (down & KEY_B) S.hub_row_on = !S.hub_row_on;
        if ((down & (KEY_Y | KEY_X)) || ((down & KEY_A) && S.hub_row_on)) { open_profile(lineup_pi(S.row_sel)); return; }
        if (down & KEY_A) pick = S.hub_sel;
        if (touched && ty >= 29 && ty < 29 + 7 * 16) { S.row_sel=(ty-29)/16; S.hub_row_on=true; open_profile(lineup_pi(S.row_sel)); return; }
        if (touched) for (int i = 5; i < HUB_N; i++) if (hit(tx, ty, hub_ux(i), HUB_UY, HUB_UW, HUB_UH)) { S.hub_row_on = false; pick = S.hub_sel = i; }
        if (touched && ty >= BAR_Y)
            for (int i = 0; i < 5; i++) if (hit(tx, ty, bar_x(i, 5), BAR_Y, bar_w(5), BAR_H)) { S.hub_row_on=false; pick = S.hub_sel = i; }
        if (pick == 0) {
            if (S.trained) toast("이번 주 훈련은 끝났다");
            else { S.mode = MODE_TRAIN; S.tr_menu = 0; S.tr_int = 1; train_stage(); }
        } else if (pick == 1) {
            if (S.indiv_done) toast("개별 지도는 한 주에 한 번");
            else { S.mode = MODE_INDIV_WHO; indiv_focus(lineup_pi(S.row_sel)); }
        } else if (pick == 2) {
            int c[8], o[8];
            if (S.talked) toast("면담은 한 주에 한 번");
            else if (!talk_avail(c, o, 8)) toast("지금 할 면담이 없다");
            else { S.mode = MODE_TALKPICK; S.choice_sel = 0; }
        } else if (pick == 3) {
            if (S.analyzed) { S.an_new[0] = 0; S.mode = MODE_ANALYSIS; }
            else do_analysis();
        } else if (pick == 4) next_week();
        else if (pick == 5) lineup_open();
        else if (pick == 6) bracket_open(false);
        return;
    }
    case MODE_PROFILE: {
        int n = S.ours.n, d = 0;   // 벤치와 영입 선수까지 모두 넘겨 본다
        if (down & (KEY_LEFT | KEY_L)) d = -1;
        if (down & (KEY_RIGHT | KEY_R)) d = 1;
        bool close = down & (KEY_B | KEY_A);
        if (touched) {
            if (hit(tx, ty, bar_x(0, 3), BAR_Y, bar_w(3), BAR_H)) d = -1;
            else if (hit(tx, ty, bar_x(1, 3), BAR_Y, bar_w(3), BAR_H)) d = 1;
            else if (hit(tx, ty, bar_x(2, 3), BAR_Y, bar_w(3), BAR_H)) close = true;
        }
        if (d) { S.prof_i = (S.prof_i + n + d) % n; profile_stage(); }
        else if (close && S.prof_back) { S.mode = S.prof_back; S.prof_back = 0; view_stage_hide(-1); }
        else if (close) { for (int i = 0; i < 7; i++) if (lineup_pi(i) == S.prof_i) S.row_sel = i; S.hub_row_on=true; S.mode = MODE_HUB; hub_stage(); }
        return;
    }
    case MODE_INDIV_WHO: {
        int old = S.ind_pi, at = 0;
        for (int i = 0; i < 7; i++) if (lineup_pi(i) == S.ind_pi) at = i;
        if (down & KEY_UP) indiv_focus(lineup_pi((at + 6) % 7));
        if (down & KEY_DOWN) indiv_focus(lineup_pi((at + 1) % 7));
        bool go = down & KEY_A, back = down & KEY_B;
        if (touched) {
            if (ty >= 19 && ty < 19 + 7 * 18) { indiv_focus(lineup_pi((ty - 19) / 18)); if (old == S.ind_pi) go = true; }
            if (hit(tx, ty, bar_x(0, 2), BAR_Y, bar_w(2), BAR_H)) back = true;
            if (hit(tx, ty, bar_x(1, 2), BAR_Y, bar_w(2), BAR_H)) go = true;
        }
        if (back) { S.mode = MODE_HUB; hub_stage(); }
        else if (go) { S.mode = MODE_INDIV_WHAT; S.ind_sel = 0; }
        return;
    }
    case MODE_INDIV_WHAT: {
        if (down & KEY_UP) S.ind_sel = (S.ind_sel + 3) % 4;
        if (down & KEY_DOWN) S.ind_sel = (S.ind_sel + 1) % 4;
        bool go = down & KEY_A, back = down & KEY_B;
        if (touched) {
            for (int k = 0; k < 4; k++) if (hit(tx, ty, 4, 22 + k * 30, 248, 27)) { if (S.ind_sel == k) go = true; S.ind_sel = k; }
            if (hit(tx, ty, bar_x(0, 2), BAR_Y, bar_w(2), BAR_H)) back = true;
            if (hit(tx, ty, bar_x(1, 2), BAR_Y, bar_w(2), BAR_H)) go = true;
        }
        if (back) S.mode = MODE_INDIV_WHO;
        else if (go) do_indiv();
        return;
    }
    case MODE_TRAIN: {
        int old = S.tr_menu;
        if (down & KEY_UP) S.tr_menu = (S.tr_menu + NTRAIN - 1) % NTRAIN;
        if (down & KEY_DOWN) S.tr_menu = (S.tr_menu + 1) % NTRAIN;
        if (down & KEY_LEFT) S.tr_int = maxi(0, S.tr_int - 1);
        if (down & KEY_RIGHT) S.tr_int = mini(2, S.tr_int + 1);
        bool go = down & KEY_A, back = down & KEY_B;
        if (touched) {
            for (int i = 0; i < NTRAIN; i++) if (hit(tx, ty, 4, 18 + i * 18, 248, 17)) S.tr_menu = i;
            for (int i = 0; i < 3; i++) if (hit(tx, ty, 72 + i * 60, 147, 56, 16)) S.tr_int = i;
            if (hit(tx, ty, bar_x(0, 2), BAR_Y, bar_w(2), BAR_H)) back = true;
            if (hit(tx, ty, bar_x(1, 2), BAR_Y, bar_w(2), BAR_H)) go = true;
        }
        if (old != S.tr_menu) train_stage();
        if (back) { S.mode = MODE_HUB; hub_stage(); }
        else if (go) do_training();
        return;
    }
    case MODE_TRESULT:
        if ((down & (KEY_A | KEY_B)) || touched) {
            if (S.ev_kind) { S.mode = MODE_EVENT; event_stage(); }
            else { S.mode = MODE_HUB; hub_stage(); }
        }
        return;
    case MODE_EVENT:
        if (S.ev_res[0]) {
            if ((down & (KEY_A | KEY_B)) || (touched && hit(tx, ty, bar_x(0, 1), BAR_Y, bar_w(1), BAR_H))) { S.ev_kind = 0; S.mode = MODE_HUB; hub_stage(); }
            return;
        }
        if (down & (KEY_UP | KEY_DOWN)) S.ev_sel ^= 1;
        if (down & KEY_A) apply_event(S.ev_sel);
        if (touched) for (int k = 0; k < 2; k++) if (hit(tx, ty, 6, 96 + k * 32, 244, 28)) { S.ev_sel = k; apply_event(k); }
        return;
    case MODE_ANALYSIS:
        if ((down & (KEY_A | KEY_B)) || touched) { S.mode = MODE_HUB; hub_stage(); }
        return;
    case MODE_TEAMS: free_input(down, tx, ty, touched); return;
#ifdef SPIKE_NET
    case MODE_NET: net_input(down, tx, ty, touched); return;
#endif
    case MODE_LINEUP: lineup_input(down, tx, ty, touched); return;
    case MODE_BRACKET:
        if ((down & (KEY_A | KEY_B)) || (touched && hit(tx, ty, bar_x(0, 1), BAR_Y, bar_w(1), BAR_H))) {
            if (S.br_after) result_next();
            else { S.mode = MODE_HUB; hub_stage(); }
        }
        return;
    case MODE_RESULT:
        if ((down & KEY_B) && S.res_page) { S.res_page = 0; return; }   // 앞 장 다시 보기
        if ((down & KEY_A) || (touched && hit(tx, ty, bar_x(0, 1), BAR_Y, bar_w(1), BAR_H))) result_next();
        return;
    case MODE_TALKPICK: {
        int c[8], o[8], n = talk_avail(c, o, 8);
        int pick = -1;
        if (down & KEY_UP) S.choice_sel = (S.choice_sel + n - 1) % n;
        if (down & KEY_DOWN) S.choice_sel = (S.choice_sel + 1) % n;
        if (down & KEY_A) pick = S.choice_sel;
        if (down & KEY_B) { S.mode = MODE_HUB; return; }
        if (touched) {
            for (int i = 0; i < n; i++) if (hit(tx, ty, 6, TALK_Y(i), 244, 24)) pick = i;
            if (hit(tx, ty, bar_x(0, 1), BAR_Y, bar_w(1), BAR_H)) { S.mode = MODE_HUB; return; }
        }
        if (pick >= 0 && pick < n) {
            S.talk_seen[c[pick]]++;
            S.in_talk = true;
            scene_at(o[pick]);
        }
        return;
    }
    }
}

// ─────────────────────────────── 그리기
// 하단 화면 그림 배경 + 반투명 패널: 배경 인덱스에 56 을 더한 어두운 팔레트로 "유리" 를 흉내 낸다 (팔레트 64~231)
static void ui_bg_blit(Canvas *c) {
    for (int k = 0; k < 3; k++)
        for (int i = 0; i < UIBG_N; i++) BG_PALETTE_SUB[64 + k * UIBG_N + i] = UIBG_PAL[k][i];
    for (int i = 0; i < BGI_W * BGI_H; i++) c->px[i] = (uint8_t)(UIBG_PIX[i] + 64);
}
static void glass(Canvas *c, int x, int y, int w, int h, int level) {   // level 1 옅게, 2 진하게
    for (int yy = maxi(y, 0); yy < mini(y + h, BGI_H); yy++)
        for (int xx = maxi(x, 0); xx < mini(x + w, BGI_W); xx++)
            c->px[yy * c->w + xx] = (uint8_t)(UIBG_PIX[yy * BGI_W + xx] + 64 + UIBG_N * level);
}

// 한 묶음(선택지 목록 등)의 버튼이 같은 글꼴을 쓰게: 그리기 전에 row_font(라벨들) 로 정하고, 끝나면 NULL
static const Font *btn_font;
static const Font *row_font(const char *const *labels, int n, int w) {
    for (int i = 0; i < n; i++) if (text_w(&FONT_REG, labels[i]) > w - 12) return &FONT_COND;
    return &FONT_REG;
}

static void button(Canvas *c, int x, int y, int w, int h, const char *label, bool lit, bool done) {
    cv_button(c, x, y, w, h, lit ? C_GOLD : C_BTN);
    if (lit && w >= 150) for (int k = 0; k < 2; k++) cv_para(c, x + 4 + k * 7, y, k ? 2 : 4, h - 2, 1, C_ORN);   // 고른 큰 버튼: 유니폼 사선
    // 글꼴 규칙: 넓은 선택지 버튼(150px 이상)은 보통 글씨, 아래 막대 버튼은 모두 좁은 글씨 — 한 줄 안에서 글씨가 섞이지 않게
    const Font *f = w >= 150 && text_w(&FONT_REG, label) <= w - 12 ? &FONT_REG : &FONT_COND;
    if (btn_font) f = btn_font;
    cv_text_c(c, f, x, w, y + (h - 14) / 2, label, lit ? C_BLACK : (done ? C_DIM : C_WHITE));
}

static void bar(Canvas *c, int x, int y, int w, float v, uint8_t col) {   // v: 0~1
    cv_gauge(c, x, y, w, 4, (int)(w * clampf(v, 0, 1)), col, C_BTN);
}

static void header(Canvas *c, const char *s) {
    glass(c, 0, 0, 256, 15, 2);
    cv_title(c, &FONT_COND, 15, s, C_T0, cv_ink(S.ours.rgb), 252);
}

// 위 화면 대사 창 (HUD 레이어): 얼굴 컷 아래, 이름표 + 3줄
static uint8_t spk_color(int ci) {   // 이름표: 선수는 어두운 색 대신 팀 색 그대로
    uint8_t k = chr_color(ci);
    return k == C_T0D ? C_T0 : k == C_T1D ? C_T1 : k;
}
static void draw_dialog_top(Canvas *c) {
    const int Y = 137;
    if (S.fx[0]) {
        cv_sash(c, 0, Y - 28, text_w(&FONT_COND, S.fx) + 14, 13, C_HUD, 0);
        cv_text(c, &FONT_COND, 8, Y - 27, S.fx, C_GREEN, 240);
    }
    const char *txt = S.choice_on ? S.choice_prompt : S.text;
    bool say = !S.choice_on && S.spk != 255 && S.text;
    uint8_t cc = say ? spk_color(S.spk) : C_BTN;
    // 화면 폭을 다 쓰는 대사 띠: 위에 흰 코트 선, 이름은 사선 띠에
    cv_rect(c, 0, Y, 256, 192 - Y, C_HUD);
    cv_rect(c, 0, Y, 256, 1, C_LINE);
    if (say) {
        const char *nm = chr_name(S.spk);
        int w = text_w(&FONT_REG, nm) + 13;
        cv_sash(c, 0, Y - 15, w + 2, 17, C_LINE, 0);
        cv_sash(c, 0, Y - 14, w, 16, cc, 0);
        cv_text(c, &FONT_REG, 8, Y - 12, nm, cc == C_T0 ? cv_ink(S.ours.rgb) : cc == C_T1 ? cv_ink(S.opp.rgb) : C_WHITE, 0);
    }
    if (!txt || !txt[0]) return;
    static char buf[256];
    int bytes = S.choice_on ? (int)strlen(txt) : u8_bytes(txt, (int)S.shown);
    if (bytes > 255) bytes = 255;
    memcpy(buf, txt, bytes);
    buf[bytes] = 0;
    cv_text_wrap(c, &FONT_REG, 10, Y + 5, 236, 16, 3, buf, S.spk == 255 || S.choice_on ? C_ORN_L : C_WHITE);
    if (!S.choice_on && S.shown >= S.text_len)
        for (int k = 0; k < 4; k++) cv_rect(c, 241 + k, 182 + k, 8 - 2 * k, 1, C_GOLD);
}

// 아래 화면: 지난 대사 (선택지가 있으면 그 밑에)
static uint8_t who_color(const char *who) {   // 지난 대사의 이름 → 우리 팀·상대 팀·그 밖
    for (int i = 0; i < S.ours.n; i++) if (S.ours.roster[i].name == who) return C_T0;
    for (int i = 0; i < S.opp.n; i++) if (S.opp.roster[i].name == who) return C_T1;
    return C_GRAY;
}
static void draw_history(Canvas *c, int y0, int y1) {
    // 아래에서 위로: 이름은 왼쪽 칸(색 막대), 말은 오른쪽 칸에서 두 줄까지. 마지막 말만 밝게
    int y = y1;
    for (int k = S.nhist - 1; k >= 0; k--) {
        bool nar = !S.hist[k].who, last = k == S.nhist - 1;
        int tx = nar ? 10 : 48, w = 250 - tx;
        char t[108];
        int nc = u8_len(S.hist[k].text);
        snprintf(t, sizeof(t), "%s%s", S.hist[k].text, nc >= 30 ? "…" : "");   // 기록은 30자까지만 남는다: 잘린 말은 한 줄에 맞춘다
        while (nc >= 25 && u8_len(S.hist[k].text) >= 30 && text_w(&FONT_COND, t) > w) snprintf(t, sizeof(t), "%.*s…", u8_bytes(S.hist[k].text, --nc), S.hist[k].text);
        int n = text_w(&FONT_COND, t) <= w + 6 ? 1 : cv_text_wrap(0, &FONT_COND, 0, 0, w, 13, 3, t, 0);
        if (y - n * 13 - 3 < y0) break;
        y -= n * 13 + 3;
        if (last) glass(c, 0, y - 2, 256, n * 13 + 3, 2);
        if (!nar) {
            cv_rect(c, 4, y, 2, 11, who_color(S.hist[k].who));
            cv_text(c, &FONT_COND, 10, y, S.hist[k].who, last ? C_WHITE : C_DIM, 37);
        }
        cv_text_wrap(c, &FONT_COND, tx, y, w + 6, 13, n, t, last ? (nar ? C_ORN_L : C_WHITE) : C_DIM);
    }
}

static void draw_scene(Canvas *c) {
    char hd[64];
    snprintf(hd, sizeof(hd), "%d화 · %s", S.ep, S.ep_title ? S.ep_title : "");
    header(c, S.in_talk ? "면담" : hd);
    if (S.title_on) {
        cv_text_c(c, &FONT_REG, 0, 256, 80, "A / 터치: 계속", C_DIM);
        cv_text_c(c, &FONT_COND, 0, 256, 100, "START: 다음 선택지까지 건너뛰기", C_DIM);
        return;
    }
    if (S.choice_on) {
        const char *lb[8];
        for (int i = 0; i < S.choice_n && i < 8; i++) lb[i] = STORY_OPS[S.choice_first + i].s;
        btn_font = row_font(lb, S.choice_n < 8 ? S.choice_n : 8, 244);
        for (int i = 0; i < S.choice_n; i++) {
            const SOp *o = &STORY_OPS[S.choice_first + i];
            button(c, 6, OPT_Y(i), 244, 27, o->s, i == S.choice_sel, false);
        }
        btn_font = NULL;
        draw_history(c, 112, 166);
    } else {
        draw_history(c, 18, 164);
        cv_text_c(c, &FONT_COND, 0, 256, 174, "A·터치 다음  ·  B 빨리  ·  START 건너뛰기", C_DIM);
    }
}

// ─────────────────────────────── 선수 프로필 (얼굴 + 능력치)
static void profile_stage(void) {
    const Player *p = &S.ours.roster[S.prof_i];
    view_stage_bg(BG_GYM);
    view_stage_hide(-1);
    int pc = portrait_for_name(p->name);
    if (pc >= 0) view_stage_portrait(0, PORTRAIT_OF[pc][PE_NEUTRAL], true);
    else view_stage_actor(0, 0, S.prof_i, FR_IDLE0, FR_IDLE1, 66, 2.8f, false, true);
    dirty = true;
}
static void open_profile(int i) {
    S.prof_i = i;
    S.mode = MODE_PROFILE;
    profile_stage();
}
static void draw_profile_top(Canvas *c) {
    const Player *p = &S.ours.roster[S.prof_i];
    char b[96];
    uint8_t ink = cv_ink(S.ours.rgb);
    cv_rect(c, 121, 4, 135, 132, C_HUD);
    // 등번호와 종합이 주인공
    int nw = cv_num_w(p->num, 2) + 10;
    cv_sash(c, 121, 4, nw, 32, C_T0, C_T0);
    cv_num(c, 126, 5, p->num, ink, 2);
    cv_text_r(c, &FONT_REG, 251, 6, p->name, C_WHITE);
    static const char *const POS_L[5] = {"세터", "아웃사이드 히터", "미들 블로커", "아포짓", "리베로"};
    cv_text_r(c, &FONT_COND, 251, 21, POS_L[p->pos], C_DIM);
    snprintf(b, sizeof(b), "%dcm · %d세%s", p->height, p->age, p->lefty ? " · 왼손" : "");
    cv_text(c, &FONT_COND, 127, 41, b, C_DIM, 122);
    if (p->tag[0]) {
        int tw = text_w(&FONT_COND, p->tag) + 8;
        cv_rect(c, 127, 56, tw, 13, C_BTN);
        cv_text(c, &FONT_COND, 131, 57, p->tag, C_WHITE, 0);
    }
    int ov = player_ovr(p);
    cv_text(c, &FONT_COND, 127, 91, "종합", C_DIM, 0);
    cv_num(c, 251 - cv_num_w(ov, 2), 72, ov, C_WHITE, 2);
    cv_text(c, &FONT_COND, 127, 107, "자신감", C_DIM, 0);
    bar(c, 162, 112, 89, (p->confidence + 1) / 2, p->confidence < -0.15f ? C_RED : C_GREEN);
    cv_text(c, &FONT_COND, 127, 120, "피로", C_DIM, 0);
    bar(c, 162, 125, 89, p->fatigue / 60.0f, p->fatigue > 40 ? C_RED : C_ORN);
    // 아래 띠: 서브·습관·각성한 재능
    cv_rect(c, 0, 140, 256, 52, C_HUD);
    cv_rect(c, 0, 140, 256, 1, C_LINE);
    cv_text(c, &FONT_COND, 9, 145, "서브", C_DIM, 0);
    cv_text(c, &FONT_COND, 36, 145, serve_name(p->serve_style), C_WHITE, 200);
    cv_text(c, &FONT_COND, 9, 160, "습관", C_DIM, 0);
    int x = 36, nh = 0;
    for (int hb = 0; hb < H_COUNT; hb++) {
        if (!(p->habits >> hb & 1)) continue;
        int tw = text_w(&FONT_COND, HABITS[hb].name) + 8;
        if (x + tw > 252) break;
        cv_rect(c, x, 159, tw, 13, C_BTN);
        cv_text(c, &FONT_COND, x + 4, 160, HABITS[hb].name, C_WHITE, 0);
        x += tw + 3;
        nh++;
    }
    if (!nh) cv_text(c, &FONT_COND, 36, 160, "알려진 습관 없음", C_DIM, 0);
    int n = 0, len = 0;
    char aw[96] = "";
    for (int i = 0; i < A_COUNT; i++)
        if ((p->awakened >> i) & 1 && n < 4) { len += snprintf(aw + len, sizeof(aw) - len, "%s%s", n ? ", " : "", ATTR_NAME[i]); n++; }
    cv_text(c, &FONT_COND, 9, 175, "재능", C_DIM, 0);
    cv_text(c, &FONT_COND, 36, 175, n ? aw : "아직 드러나지 않은 재능이 있을지도…", n ? C_GOLD : C_DIM, 214);
}
static void draw_profile(Canvas *c) {
    const Player *p = &S.ours.roster[S.prof_i];
    char b[96];
    snprintf(b, sizeof(b), "%s · 능력치 (%d/%d)", p->name, S.prof_i + 1, S.ours.n);
    header(c, b);
    glass(c, 0, 18, 127, 122, 2);
    glass(c, 129, 18, 127, 122, 2);
    for (int i = 0; i < A_COUNT; i++) {
        int x = 6 + (i / 8) * 128, y = 20 + (i % 8) * 15;
        int v = p->a[i];
        bool awake = (p->awakened >> i) & 1, pot = (p->potential >> i) & 1;
        // 강점(75 이상)만 팀 색으로 튀게, 나머지는 가라앉힌다
        bool top = v >= 75;
        cv_text(c, &FONT_COND, x, y, ATTR_NAME[i], awake ? C_GOLD : top ? C_WHITE : C_DIM, 0);
        cv_gauge(c, x + 40, y + 4, 54, 5, 54 * v / 100, v >= 85 ? C_GOLD : top ? C_T0 : v >= 60 ? C_DIM : C_GRAY, C_BTN);
        snprintf(b, sizeof(b), "%d", v);
        cv_text(c, &FONT_REG, x + 98, y - 1, b, v >= 85 ? C_GOLD : top ? C_WHITE : C_DIM, 0);
        if (pot && !awake) cv_text(c, &FONT_COND, x + 114, y, "?", C_GOLD, 0);
    }
    int x = 6;
    for (int hb = 0; hb < H_COUNT; hb++) {
        if (!(p->habits >> hb & 1)) continue;
        snprintf(b, sizeof(b), "습관 %s", HABITS[hb].name);
        int tw = text_w(&FONT_COND, b) + 8;
        if (x + tw > 250) break;
        cv_rect(c, x, 145, tw, 13, C_BTN);
        cv_text(c, &FONT_COND, x + 4, 146, b, C_WHITE, 0);
        x += tw + 3;
    }
    if (!p->habits) cv_text(c, &FONT_COND, 6, 146, "알려진 습관 없음", C_DIM, 0);
    button(c, bar_x(0, 3), BAR_Y, bar_w(3), BAR_H, "이전", false, false);
    button(c, bar_x(1, 3), BAR_Y, bar_w(3), BAR_H, "다음", false, false);
    button(c, bar_x(2, 3), BAR_Y, bar_w(3), BAR_H, "닫기", true, false);
}

// ─────────────────────────────── 개별 지도 (한 주에 한 명, 능력치 하나를 집중해서 가르친다)
static const uint8_t KEY_ATTR[5][4] = {
    {A_SETTING, A_READ, A_SERVE_CTRL, A_IQ},          // 세터
    {A_SPIKE, A_RECEIVE, A_JUMP, A_TECHNIQUE},        // 아웃사이드
    {A_BLOCK, A_READ, A_SPIKE, A_JUMP},               // 미들
    {A_SPIKE, A_SERVE_POWER, A_JUMP, A_TECHNIQUE},    // 아포짓
    {A_RECEIVE, A_DIG, A_SPEED, A_STAMINA},           // 리베로
};
static void indiv_focus(int i) {
    S.ind_pi = i;
    S.prof_i = i;
    profile_stage();
}
static void do_indiv(void) {
    Player *p = &S.ours.roster[S.ind_pi];
    int at = KEY_ATTR[p->pos][S.ind_sel];
    S.ntr = 0;
    S.awake_pi = -1;
    int g = 2 + (randf() < 0.5f);
    bool talent = p->potential & (1u << at);
    if (talent) g *= 2;
    bool spark = randf() < 0.22f;
    if (spark) g++;
    p->a[at] = (uint8_t)mini(95, p->a[at] + g);
    p->fatigue = (int8_t)clampf(p->fatigue + 9, 0, 80);
    p->confidence = clampf(p->confidence + 0.08f, -1, 1);
    snprintf(S.tr_lines[S.ntr++], 64, "%s 선수 개별 지도 — %s", p->name, ATTR_NAME[at]);
    snprintf(S.tr_lines[S.ntr++], 64, "%s +%d ▲   자신감 ▲   피로 +9", ATTR_NAME[at], g);
    if (spark) snprintf(S.tr_lines[S.ntr++], 64, "코치의 한마디가 제대로 통했다!");
    if (talent && !(p->awakened & (1u << at))) {
        p->awakened |= 1u << at;
        snprintf(S.tr_lines[S.ntr++], 64, "★ %s의 %s 재능이 깨어났다!", p->name, ATTR_NAME[at]);
        S.awake_pi = S.ind_pi;
        snprintf(S.awake_txt, sizeof(S.awake_txt), "%s 재능 각성!", ATTR_NAME[at]);
    }
    S.indiv_done = true;
    S.mode = MODE_TRESULT;
    view_stage_hide(-1);
    int pc = portrait_for_name(p->name);
    if (pc >= 0) view_stage_portrait(0, PORTRAIT_OF[pc][S.awake_pi >= 0 ? PE_SURPRISE : PE_SMILE], true);
    else view_stage_actor(0, 0, S.ind_pi, FR_CHEER0, FR_CHEER1, 66, 2.8f, false, true);
    dirty = true;
}
// 선수 한 줄 (허브·개별 지도 공통): 이름 · 포지션 · 종합 · 자신감 · 피로 · 보기
static void player_row(Canvas *c, int i, int y, bool sel) {
    const Player *p = &S.ours.roster[i];
    static const char *const PS[5] = {"세터", "OH", "MB", "OP", "리베로"};
    char b[16];
    glass(c, 0, y - 2, 256, 17, 2);
    if (sel) cv_sash(c, 0, y - 2, 84, 17, C_GOLD, C_GOLD);   // 고른 줄: 이름 쪽만 노란 사선 띠 (게이지 색은 그대로 읽힌다)
    else cv_rect(c, 0, y - 2, 3, 17, C_T0);
    cv_text(c, &FONT_REG, 8, y, p->name, sel ? C_BLACK : C_WHITE, 52);
    cv_text(c, &FONT_COND, 62, y + 1, PS[p->pos], sel ? C_BLACK : C_DIM, 32);
    snprintf(b, sizeof(b), "%d", player_ovr(p));
    cv_text(c, &FONT_REG, 100, y, b, C_WHITE, 0);
    bar(c, 130, y + 5, 54, (p->confidence + 1) / 2, p->confidence < -0.15f ? C_RED : C_GREEN);
    bar(c, 192, y + 5, 19, p->fatigue / 80.0f, p->fatigue > 40 ? C_RED : C_ORN);
    cv_rect(c, 218, y - 1, 32, 15, C_BTN);
    cv_text_c(c, &FONT_COND, 218, 32, y, "보기", sel ? C_GOLD : C_DIM);
}

static void draw_indiv_who(Canvas *c) {
    header(c, "개별 지도 — 누구를 가르칠까?  (한 주에 한 명)");
    for (int i = 0; i < 7; i++) {
        int y = 31 + i * 18 - 12;
        player_row(c, lineup_pi(i), y, lineup_pi(i) == S.ind_pi);
    }
    button(c, bar_x(0, 2), BAR_Y, bar_w(2), BAR_H, "뒤로 (B)", false, false);
    button(c, bar_x(1, 2), BAR_Y, bar_w(2), BAR_H, "이 선수 (A)", true, false);
}
static void draw_indiv_what(Canvas *c) {
    const Player *p = &S.ours.roster[S.ind_pi];
    char b[96];
    snprintf(b, sizeof(b), "%s — 무엇을 가르칠까?", p->name);
    header(c, b);
    for (int k = 0; k < 4; k++) {
        int at = KEY_ATTR[p->pos][k], y = 22 + k * 30;
        bool sel = k == S.ind_sel;
        if (sel) cv_rect(c, 4, y, 248, 27, C_GOLD); else glass(c, 4, y, 248, 27, 2);
        uint8_t col = sel ? C_BLACK : C_WHITE;
        cv_text(c, &FONT_REG, 12, y + 7, ATTR_NAME[at], col, 70);
        cv_gauge(c, 84, y + 11, 99, 5, p->a[at], sel ? C_BLACK : C_T0, sel ? C_ORN : C_BTN);
        cv_num(c, 192, y + 6, p->a[at], col, 1);
        if ((p->potential >> at) & 1 && !((p->awakened >> at) & 1)) cv_text(c, &FONT_COND, 222, y + 8, "재능?", sel ? C_BLACK : C_GOLD, 0);
    }
    cv_text_c(c, &FONT_COND, 0, 256, 146, "+2~3 상승, 재능이 있으면 두 배 · 자신감 ▲ 피로 +9", C_DIM);
    button(c, bar_x(0, 2), BAR_Y, bar_w(2), BAR_H, "뒤로 (B)", false, false);
    button(c, bar_x(1, 2), BAR_Y, bar_w(2), BAR_H, "지도 시작 (A)", true, false);
}

// ─────────────────────────────── 훈련 뒤 이벤트 (선택지 둘, 결과는 바로 반영)
enum { EV_NONE, EV_SCRIMMAGE, EV_INJURY, EV_LATE, EV_COMBO, EV_COUNT };
static const char *const EV_TITLE[EV_COUNT] = {"", "연습 시합 제안", "부상 주의", "남아서 개인 훈련", "콤비 호흡"};
static const char *const EV_OPT[EV_COUNT][2] = {{"", ""}, {"받아들인다", "정중히 거절한다"}, {"쉬게 한다", "밀어붙인다"},
                                                {"칭찬해 준다", "일찍 들여보낸다"}, {"함께 연습시킨다", "다음에 하자"}};
static void roll_event(void) {
    S.ev_kind = EV_NONE;
    if (randf() > 0.45f) return;
    int tired = -1;
    for (int k = 0; k < 7; k++) { int i = lineup_pi(k); if (S.ours.roster[i].fatigue > 40 && (tired < 0 || S.ours.roster[i].fatigue > S.ours.roster[tired].fatigue)) tired = i; }
    float r = randf();
    if (tired >= 0 && r < 0.4f) { S.ev_kind = EV_INJURY; S.ev_pi = tired; }
    else if (r < 0.6f) { S.ev_kind = EV_SCRIMMAGE; S.ev_pi = 0; }
    else if (r < 0.8f) { S.ev_kind = EV_LATE; S.ev_pi = lineup_pi(rand() % 7); }
    else {
        S.ev_kind = EV_COMBO; S.ev_pi = lineup_pi(0);   // 선발 세터 + 공격수
        S.ev_pi2 = lineup_pi(1 + rand() % 3);
    }
    S.ev_sel = 0;
    S.ev_res[0] = 0;
}
static void event_stage(void) {
    const Player *p = &S.ours.roster[S.ev_pi];
    view_stage_bg(BG_GYM);
    view_stage_hide(-1);
    int pc = portrait_for_name(p->name);
    int emo = S.ev_kind == EV_INJURY ? PE_SAD : (S.ev_kind == EV_LATE ? PE_FIERCE : PE_NEUTRAL);
    if (pc >= 0) view_stage_portrait(0, PORTRAIT_OF[pc][emo], true);
    if (S.ev_kind == EV_COMBO) {
        int pc2 = portrait_for_name(S.ours.roster[S.ev_pi2].name);
        if (pc2 >= 0) view_stage_portrait(1, PORTRAIT_OF[pc2][PE_SMILE], true);
    }
    dirty = true;
}
// 받침에 따라 조사를 고른다 (예: jo("노은비", "과", "와") → "와")
static const char *jo(const char *name, const char *with, const char *without) {
    const unsigned char *p = (const unsigned char *)name, *last = 0;
    while (*p) { if ((*p & 0xC0) != 0x80) last = p; p++; }
    if (!last || (*last & 0xF0) != 0xE0) return without;
    int cp = ((last[0] & 0x0F) << 12) | ((last[1] & 0x3F) << 6) | (last[2] & 0x3F);
    if (cp < 0xAC00 || cp > 0xD7A3) return without;
    return (cp - 0xAC00) % 28 ? with : without;
}
static void event_text(char *b, int n) {
    const char *a = S.ours.roster[S.ev_pi].name, *c2 = S.ours.roster[S.ev_pi2].name;
    switch (S.ev_kind) {
    case EV_SCRIMMAGE: snprintf(b, n, "근처 실업팀에서 주말 연습 시합을 하자고 연락이 왔다. 실전 감각은 오르겠지만 다들 지칠 것이다."); break;
    case EV_INJURY: snprintf(b, n, "%s의 움직임이 무겁다. 이대로 몰아붙이면 다칠지도 모른다.", a); break;
    case EV_LATE: snprintf(b, n, "훈련이 끝났는데 %s%s 혼자 남아 공을 치고 있다.", a, jo(a, "이", "가")); break;
    case EV_COMBO: snprintf(b, n, "%s%s %s%s 속공 타이밍을 맞춰 보고 싶다고 한다.", a, jo(a, "과", "와"), c2, jo(c2, "이", "가")); break;
    default: b[0] = 0;
    }
}
static void apply_event(int k) {
    Player *p = &S.ours.roster[S.ev_pi], *q = &S.ours.roster[S.ev_pi2];
    switch (S.ev_kind) {
    case EV_SCRIMMAGE:
        if (k == 0) { for (int i = 0; i < 7; i++) { Player *x = &S.ours.roster[lineup_pi(i)]; x->a[A_IQ] = (uint8_t)mini(95, x->a[A_IQ] + 1); x->fatigue = (int8_t)mini(80, x->fatigue + 6); }
                      snprintf(S.ev_res, sizeof(S.ev_res), "실전 감각 ▲ 전원 판단 +1, 피로 +6"); }
        else { for (int i = 0; i < 7; i++) { Player *x = &S.ours.roster[lineup_pi(i)]; x->fatigue = (int8_t)maxi(0, x->fatigue - 5); }
               snprintf(S.ev_res, sizeof(S.ev_res), "주말엔 쉬었다. 전원 피로 -5"); }
        break;
    case EV_INJURY:
        if (k == 0) { p->fatigue = (int8_t)maxi(0, p->fatigue - 20); p->confidence = clampf(p->confidence - 0.05f, -1, 1);
                      snprintf(S.ev_res, sizeof(S.ev_res), "%s 피로 -20, 자신감 조금 ▼", p->name); }
        else if (randf() < 0.35f) { p->fatigue = (int8_t)mini(80, p->fatigue + 25); p->confidence = clampf(p->confidence - 0.2f, -1, 1);
                                    snprintf(S.ev_res, sizeof(S.ev_res), "발목을 삐끗했다! %s 피로 +25, 자신감 ▼", p->name); }
        else { p->a[A_STAMINA] = (uint8_t)mini(95, p->a[A_STAMINA] + 2);
               snprintf(S.ev_res, sizeof(S.ev_res), "버텨 냈다. %s 체력 +2", p->name); }
        break;
    case EV_LATE:
        if (k == 0) { p->confidence = clampf(p->confidence + 0.15f, -1, 1); p->a[A_CONSISTENCY] = (uint8_t)mini(95, p->a[A_CONSISTENCY] + 1);
                      snprintf(S.ev_res, sizeof(S.ev_res), "%s 자신감 ▲ 안정성 +1", p->name); }
        else { p->fatigue = (int8_t)maxi(0, p->fatigue - 10); snprintf(S.ev_res, sizeof(S.ev_res), "%s 피로 -10", p->name); }
        break;
    case EV_COMBO:
        if (k == 0) { p->a[A_SETTING] = (uint8_t)mini(95, p->a[A_SETTING] + 1); q->a[A_SPIKE] = (uint8_t)mini(95, q->a[A_SPIKE] + 1);
                      p->fatigue = (int8_t)mini(80, p->fatigue + 4); q->fatigue = (int8_t)mini(80, q->fatigue + 4);
                      snprintf(S.ev_res, sizeof(S.ev_res), "호흡이 맞기 시작했다! %s 토스 +1, %s 공격 +1", p->name, q->name); }
        else snprintf(S.ev_res, sizeof(S.ev_res), "다음 기회로 미뤘다.");
        break;
    }
}
static void draw_event(Canvas *c) {
    char b[160];
    header(c, EV_TITLE[S.ev_kind]);
    glass(c, 0, 18, 256, 68, 2);
    event_text(b, sizeof(b));
    cv_text_wrap(c, &FONT_REG, 10, 22, 236, 15, 4, b, C_WHITE);
    if (S.ev_res[0]) {
        cv_rect(c, 0, 92, 256, 32, C_HUD);
        cv_sash(c, 0, 92, 4, 32, C_T0, 0);
        cv_text_wrap(c, &FONT_COND, 26, 96, 222, 12, 2, S.ev_res, C_WHITE);
        button(c, bar_x(0, 1), BAR_Y, bar_w(1), BAR_H, "확인 (A)", true, false);
        return;
    }
    btn_font = row_font(EV_OPT[S.ev_kind], 2, 244);
    for (int k = 0; k < 2; k++) button(c, 6, 96 + k * 32, 244, 28, EV_OPT[S.ev_kind][k], k == S.ev_sel, false);
    btn_font = NULL;
}

static void draw_hub(Canvas *c) {
    char b[96];
    snprintf(b, sizeof(b), "%d화  %d/%d주  ·  %s 경기까지 %d주", S.ep, S.week, S.weeks, S.opp.name, S.weeks - S.week + 1);
    header(c, b);
    cv_text(c, &FONT_COND, 8, 17, "선수", C_DIM, 0);
    cv_text(c, &FONT_COND, 96, 17, "능력", C_DIM, 0);
    cv_text(c, &FONT_COND, 130, 17, "자신감", C_DIM, 0);
    cv_text(c, &FONT_COND, 192, 17, "피로", C_DIM, 0);
    for (int i = 0; i < 7; i++) player_row(c, lineup_pi(i), 31 + i * 16, i == S.row_sel && S.hub_row_on);
    cv_text(c,&FONT_COND,8,147,S.hub_row_on?"A 능력치 · 좌우 메뉴":"A 실행 · 상하 선수",C_DIM,120);
    for (int i = 5; i < HUB_N; i++) {
        bool on = !S.hub_row_on && i == S.hub_sel;
        cv_button(c, hub_ux(i), HUB_UY, HUB_UW, HUB_UH, on ? C_GOLD : C_BTN);
        cv_text_c(c, &FONT_COND, hub_ux(i), HUB_UW, HUB_UY + 4, i == 5 ? "선발 짜기" : "대진표", on ? C_BLACK : C_WHITE);
    }
    // 행동 다섯: 남은 일은 팀 색 밑줄, 끝낸 일은 초록 밑줄
    const char *L[5] = {S.trained ? "훈련 완료" : "팀 훈련", S.indiv_done ? "지도 완료" : "개별 지도", S.talked ? "면담 완료" : "면담",
                        S.analyzed ? "분석 완료" : "상대 분석", S.week >= S.weeks ? "경기로" : "다음 주"};
    bool done[5] = {S.trained, S.indiv_done, S.talked, S.analyzed, false};
    for (int i = 0; i < 5; i++) {
        int x = bar_x(i, 5), w = bar_w(5);
        bool on = !S.hub_row_on && i == S.hub_sel;
        cv_button(c, x, BAR_Y, w, BAR_H, on ? C_GOLD : C_BTN);
        if (!on) cv_rect(c, x + 3, BAR_Y + 20, w - 6, 2, done[i] ? C_GREEN : C_T0);
        cv_text_c(c, &FONT_COND, x, w, BAR_Y + 4, L[i], on ? C_BLACK : done[i] ? C_DIM : C_WHITE);
    }
}

// ─────────────────────────────── 선발 짜기
// 자리 0~5 는 첫 로테이션의 1~6번 자리(세터·아웃사이드·미들·아포짓·아웃사이드·미들), 6 은 리베로
static const uint8_t SEAT_POS[7] = {POS_S, POS_OH, POS_MB, POS_OP, POS_OH, POS_MB, POS_L};
static const char *const POS_S5[5] = {"세터", "OH", "MB", "OP", "리베로"};
static const char *const POS_F5[5] = {"세터", "아웃사이드", "미들", "아포짓", "리베로"};
#define ROS(i) (&S.ours.roster[i])

static int lineup_pi(int seat) { return seat < 6 ? S.ours.starters[seat] : S.ours.libero; }   // 허브의 일곱 줄도 이 순서
static int lineup_seat(const int *lu, int pi) {
    for (int i = 0; i < 7; i++) if (lu[i] == pi) return i;
    return -1;
}
static void lineup_get(int *lu) { for (int i = 0; i < 7; i++) lu[i] = lineup_pi(i); }
static void lineup_put(const int *lu) { for (int i = 0; i < 6; i++) S.ours.starters[i] = lu[i]; S.ours.libero = lu[6]; }

// 경기가 되지 않는 배치면 그 까닭 (되면 NULL)
static const char *lineup_error(const int *lu) {
    if (ROS(lu[0])->pos != POS_S) return "세터가 없으면 토스할 사람이 없다";
    if (ROS(lu[6])->pos != POS_L) return "리베로 자리에는 리베로만 선다";
    for (int i = 0; i < 6; i++) if (ROS(lu[i])->pos == POS_L) return "리베로는 여섯 자리에 설 수 없다";
    for (int i = 0; i < 6; i++)   // 리베로가 한 번에 한 명만 대신하므로 미들 둘이 같이 후위에 서면 안 된다
        for (int j = i + 1; j < 6; j++)
            if (ROS(lu[i])->pos == POS_MB && ROS(lu[j])->pos == POS_MB && j - i != 3) return "미들 둘은 서로 마주 보는 자리여야 한다";
    return NULL;
}
static int lineup_misfit(const int *lu) {   // 제 포지션이 아닌 선수 수
    int n = 0;
    for (int i = 0; i < 7; i++) n += ROS(lu[i])->pos != SEAT_POS[i];
    return n;
}
static void lineup_try(const int *lu, int seat, int pi, int *out) {   // 이미 선 선수를 고르면 두 자리를 맞바꾼다
    int at = lineup_seat(lu, pi);
    memcpy(out, lu, sizeof(int) * 7);
    if (at >= 0) out[at] = lu[seat];
    out[seat] = pi;
}
static float lineup_value(const Player *p) { return player_ovr(p) * (1 - p->fatigue * 0.0025f) * (1 + p->confidence * 0.1f); }
static int lineup_best(const int *lu, int n, int pos) {   // lu 의 앞 n 명을 뺀 그 포지션의 가장 나은 선수
    int best = -1;
    for (int i = 0; i < S.ours.n; i++) {
        bool used = ROS(i)->pos != pos;
        for (int k = 0; k < n; k++) used |= lu[k] == i;
        if (!used && (best < 0 || lineup_value(ROS(i)) > lineup_value(ROS(best)))) best = i;
    }
    return best;
}
static void lineup_auto(int *lu) {
    int out[7];
    for (int i = 0; i < 7; i++) {
        out[i] = lineup_best(out, i, SEAT_POS[i]);
        if (out[i] < 0) return;   // 그 포지션이 아무도 없으면 그대로 둔다
    }
    for (int i = 1; i <= 2; i++)   // 같은 두 사람이면 서던 자리를 지킨다
        if (out[i] == lu[i + 3] || out[i + 3] == lu[i]) { int t = out[i]; out[i] = out[i + 3]; out[i + 3] = t; }
    memcpy(lu, out, sizeof(out));
}
// 영입으로 그 명단 자리의 선수가 바뀌었다: 선발이었고 포지션이 달라졌으면 제 포지션의 벤치 선수로 채운다
static void lineup_replaced(int pi) {
    int lu[7];
    lineup_get(lu);
    int seat = lineup_seat(lu, pi);
    if (seat < 0 || ROS(pi)->pos == SEAT_POS[seat]) return;
    int b = lineup_best(lu, 7, SEAT_POS[seat]);
    if (b >= 0) lu[seat] = b;
    if (lineup_error(lu)) lineup_auto(lu);
    lineup_put(lu);
}

static void lineup_open(void) {
    lineup_get(S.lu);
    S.lu_seat = 0;
    S.lu_pick = S.lu_bar = S.lu_warned = S.lu_changed = false;
    S.lu_btn = 2;
    S.mode = MODE_LINEUP;
    view_stage_hide(-1);
    dirty = true;
}
static void lineup_pick_open(void) {   // 고를 선수 차례: 그 자리 포지션부터, 능력 높은 순
    int want = SEAT_POS[S.lu_seat], n = S.ours.n;
    for (int i = 0; i < n; i++) S.lu_ord[i] = i;
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0; j--) {
            const Player *a = ROS(S.lu_ord[j - 1]), *b = ROS(S.lu_ord[j]);
            int va = player_ovr(a) + (a->pos == want ? 200 : 0), vb = player_ovr(b) + (b->pos == want ? 200 : 0);
            if (va >= vb) break;
            uint8_t t = S.lu_ord[j - 1]; S.lu_ord[j - 1] = S.lu_ord[j]; S.lu_ord[j] = t;
        }
    S.lu_cur = 0;
    for (int i = 0; i < n; i++) if (S.lu_ord[i] == S.lu[S.lu_seat]) S.lu_cur = i;
    S.lu_pick = true;
}
static void lineup_confirm(void) {
    const char *e = lineup_error(S.lu);
    if (e) { toast(e); return; }
    if (lineup_misfit(S.lu) && !S.lu_warned) { S.lu_warned = true; toast("본래 자리가 아니다. 한 번 더 누르면 확정"); return; }
    lineup_put(S.lu);
    S.ours.lineup_fixed = true;
    save_lineup();
    S.mode = MODE_HUB;
    hub_stage();
    toast("선발을 정했다. 다음 경기에 이대로 나간다");
}
static void lineup_input(uint32_t down, int tx, int ty, bool touched) {
    if (S.lu_pick) {
        int n = S.ours.n, c = S.lu_cur;
        bool go = down & KEY_A, back = down & KEY_B;
        if (down & KEY_UP) c = c >= 2 ? c - 2 : c;
        if (down & KEY_DOWN) c = c + 2 < n ? c + 2 : c;
        if (down & (KEY_LEFT | KEY_RIGHT)) c = (c ^ 1) < n ? c ^ 1 : c;
        if (touched) {
            for (int i = 0; i < n; i++) if (hit(tx, ty, (i & 1) * 128, LU_CY(i), 128, 22)) { if (c == i) go = true; c = i; }
            if (hit(tx, ty, bar_x(0, 2), BAR_Y, bar_w(2), BAR_H)) back = true;
            if (hit(tx, ty, bar_x(1, 2), BAR_Y, bar_w(2), BAR_H)) go = true;
        }
        S.lu_cur = c;
        if (down & (KEY_X | KEY_Y)) { open_profile(S.lu_ord[c]); S.prof_back = MODE_LINEUP; return; }
        if (back) { S.lu_pick = false; return; }
        if (!go) return;
        int t[7];
        lineup_try(S.lu, S.lu_seat, S.lu_ord[c], t);
        const char *e = lineup_error(t);
        if (e) { toast(e); return; }
        if (memcmp(t, S.lu, sizeof(t))) { memcpy(S.lu, t, sizeof(t)); S.lu_changed = true; S.lu_warned = false; }
        S.lu_pick = false;
        return;
    }
    int act = -1;
    bool open = false;
    if (down & (KEY_LEFT | KEY_RIGHT)) {
        if (S.lu_bar) S.lu_btn = (S.lu_btn + ((down & KEY_RIGHT) ? 1 : 2)) % 3;
        S.lu_bar = true;
    }
    if (down & (KEY_UP | KEY_DOWN)) {
        if (!S.lu_bar) S.lu_seat = (S.lu_seat + 7 + ((down & KEY_DOWN) ? 1 : -1)) % 7;
        S.lu_bar = false;
    }
    if (down & KEY_A) { if (S.lu_bar) act = S.lu_btn; else open = true; }
    if (down & KEY_B) act = 0;
    if (touched) {
        if (ty >= 29 && ty < 29 + 7 * 16) { S.lu_seat = (ty - 29) / 16; S.lu_bar = false; open = true; }
        for (int i = 0; i < 3; i++) if (hit(tx, ty, bar_x(i, 3), BAR_Y, bar_w(3), BAR_H)) act = i;
    }
    if (down & (KEY_X | KEY_Y)) { open_profile(S.lu[S.lu_seat]); S.prof_back = MODE_LINEUP; return; }
    if (open) { lineup_pick_open(); return; }
    if (act == 0) {
        S.mode = MODE_HUB;
        hub_stage();
        if (S.lu_changed) toast("확정하지 않아 원래 선발 그대로다");
    } else if (act == 1) {
        int was[7];
        memcpy(was, S.lu, sizeof(was));
        lineup_auto(S.lu);
        S.lu_warned = false;
        if (memcmp(was, S.lu, sizeof(was))) { S.lu_changed = true; toast("능력·피로·자신감으로 골랐다"); }
        else toast("지금 선발이 추천과 같다");
    } else if (act == 2) lineup_confirm();
}

static void draw_lineup(Canvas *c) {
    char b[96];
    if (S.lu_pick) {
        int cur = S.lu[S.lu_seat], pi = S.lu_ord[S.lu_cur], t[7];
        snprintf(b, sizeof(b), "%s 자리 — 지금 %s", POS_F5[SEAT_POS[S.lu_seat]], ROS(cur)->name);
        header(c, b);
        for (int i = 0; i < S.ours.n; i++) {
            const Player *p = ROS(S.lu_ord[i]);
            int x = (i & 1) * 128 + 1, y = LU_CY(i), at = lineup_seat(S.lu, S.lu_ord[i]);
            bool on = i == S.lu_cur;
            lineup_try(S.lu, S.lu_seat, S.lu_ord[i], t);
            bool no = lineup_error(t) != NULL;
            if (on) cv_rect(c, x, y, 126, 20, C_GOLD); else glass(c, x, y, 126, 20, 2);
            if (at >= 0) cv_rect(c, x, y, 3, 20, on ? C_BLACK : C_T0);   // 왼쪽 막대: 지금 선발
            uint8_t k = on ? C_BLACK : no ? C_GRAY : C_WHITE;
            cv_text(c, &FONT_REG, x + 7, y + 4, p->name, k, 38);
            cv_text(c, &FONT_COND, x + 47, y + 5, POS_S5[p->pos], on ? C_BLACK : no ? C_GRAY : p->pos == SEAT_POS[S.lu_seat] ? C_T0L : C_DIM, 0);
            snprintf(b, sizeof(b), "%d", player_ovr(p));
            cv_text(c, &FONT_REG, x + 75, y + 4, b, k, 0);
            cv_gauge(c, x + 95, y + 8, 24, 4, 24 * p->fatigue / 80, p->fatigue > 40 ? C_RED : on ? C_BLACK : C_ORN, on ? C_ORN : C_BTN);
        }
        lineup_try(S.lu, S.lu_seat, pi, t);
        const char *e = lineup_error(t);
        const Player *p = ROS(pi);
        int at = lineup_seat(S.lu, pi);
        if (e) snprintf(b, sizeof(b), "못 선다: %s", e);
        else if (pi == cur) snprintf(b, sizeof(b), "지금 이 자리에 서 있다");
        else if (at >= 0) snprintf(b, sizeof(b), "%s 자리와 서로 바꾼다", POS_F5[SEAT_POS[at]]);
        else if (p->pos != SEAT_POS[S.lu_seat]) snprintf(b, sizeof(b), "주의: 본래 %s. 공격 자리가 겹친다", POS_F5[p->pos]);
        else snprintf(b, sizeof(b), "공격 %d · 리시브 %d · 블로킹 %d · 피로 %d", p->a[A_SPIKE], p->a[A_RECEIVE], p->a[A_BLOCK], p->fatigue);
        cv_text_c(c, &FONT_COND, 0, 256, 152, b, e ? C_RED : C_WHITE);
        button(c, bar_x(0, 2), BAR_Y, bar_w(2), BAR_H, "뒤로 (B)", false, false);
        button(c, bar_x(1, 2), BAR_Y, bar_w(2), BAR_H, "세운다 (A)", !e, e != NULL);
        return;
    }
    header(c, "선발 짜기 — 어느 자리를 바꿀까?");
    cv_text(c, &FONT_COND, 8, 17, "자리", C_DIM, 0);
    cv_text(c, &FONT_COND, 64, 17, "선수", C_DIM, 0);
    cv_text(c, &FONT_COND, 136, 17, "능력", C_DIM, 0);
    cv_text(c, &FONT_COND, 166, 17, "피로", C_DIM, 0);
    for (int i = 0; i < 7; i++) {
        const Player *p = ROS(S.lu[i]);
        int y = 31 + i * 16;
        bool on = i == S.lu_seat && !S.lu_bar, bad = p->pos != SEAT_POS[i];
        glass(c, 0, y - 2, 256, 15, 2);
        if (on) cv_sash(c, 0, y - 2, 118, 15, C_GOLD, C_GOLD); else cv_rect(c, 0, y - 2, 3, 15, C_T0);
        cv_text(c, &FONT_COND, 8, y, POS_F5[SEAT_POS[i]], on ? C_BLACK : C_DIM, 0);
        cv_text(c, &FONT_REG, 64, y - 1, p->name, on ? C_BLACK : C_WHITE, 52);
        snprintf(b, sizeof(b), "%d", player_ovr(p));
        cv_text(c, &FONT_REG, 138, y - 1, b, C_WHITE, 0);
        bar(c, 166, y + 3, 34, p->fatigue / 80.0f, p->fatigue > 40 ? C_RED : C_ORN);
        if (bad) snprintf(b, sizeof(b), "본래 %s", POS_S5[p->pos]);
        else snprintf(b, sizeof(b), S.recruit[S.lu[i]] ? "영입" : i < 6 ? "%d번" : "후위", i + 1);
        cv_text_r(c, &FONT_COND, 250, y, b, bad ? C_RED : C_DIM);
    }
    cv_text(c, &FONT_COND, 8, 147, "A 바꾸기 · Y 능력치 · 좌우 아래 버튼", C_DIM, 244);
    static const char *const L[3] = {"뒤로 (B)", "자동 추천", "확정"};
    for (int i = 0; i < 3; i++) button(c, bar_x(i, 3), BAR_Y, bar_w(3), BAR_H, L[i], S.lu_bar ? i == S.lu_btn : i == 2 && S.lu_changed, false);
}

static int lineup_metric(const Team *t, const int *lu, int kind) {   // 0 공격(날개 셋) 1 리시브(아웃사이드 둘·리베로) 2 블로킹(미들 둘)
    static const int8_t W[3][3] = {{1, 3, 4}, {1, 4, 6}, {2, 5, -1}};
    static const uint8_t AT[3] = {A_SPIKE, A_RECEIVE, A_BLOCK};
    int sum = 0, n = 0;
    for (int k = 0; k < 3; k++) if (W[kind][k] >= 0) { sum += t->roster[lu[W[kind][k]]].a[AT[kind]]; n++; }
    return sum / n;
}
static void draw_lineup_top(Canvas *c) {
    static const uint8_t CX[6] = {131, 131, 81, 31, 31, 81}, CY[6] = {103, 48, 48, 48, 103, 103};   // 1~6번 자리 (네트가 위)
    char b[96];
    int lu[7], was[7], op[7];
    memcpy(lu, S.lu, sizeof(lu));
    if (S.lu_pick) {   // 고르는 중이면 그 선수를 세운 모습으로
        int t[7];
        lineup_try(S.lu, S.lu_seat, S.lu_ord[S.lu_cur], t);
        if (!lineup_error(t)) memcpy(lu, t, sizeof(lu));
    }
    lineup_get(was);
    for (int i = 0; i < 6; i++) op[i] = S.opp.starters[i];
    op[6] = S.opp.libero;
    cv_clear(c, C_HUD);
    snprintf(b, sizeof(b), "선발 짜기 — %s 경기", S.opp.name);
    cv_title(c, &FONT_REG, 18, b, C_T0, cv_ink(S.ours.rgb), 250);
    cv_rect(c, 6, 28, 150, 110, C_COURT);
    cv_rect(c, 6, 28, 150, 50, C_COURT2);
    cv_frame(c, 6, 28, 150, 110, C_LINE);
    cv_rect(c, 6, 78, 150, 1, C_LINE);
    cv_rect(c, 2, 25, 158, 3, C_WHITE);
    for (int i = 0; i < 7; i++) {
        const Player *p = ROS(lu[i]);
        int x = i < 6 ? CX[i] : 178, y = i < 6 ? CY[i] : 125;
        bool sel = i == S.lu_seat && (S.lu_pick || !S.lu_bar);
        cv_circle(c, x, y, 11, sel ? C_GOLD : p->pos != SEAT_POS[i] ? C_RED : C_HUD);
        cv_circle(c, x, y, 9, i < 6 ? C_T0 : C_BTN);
        snprintf(b, sizeof(b), "%d", p->num);
        cv_text_c(c, &FONT_REG, x - 10, 21, y - 6, b, i < 6 ? cv_ink(S.ours.rgb) : C_WHITE);
        if (i < 6) {
            int w = text_w(&FONT_COND, p->name) + 6;
            cv_rect(c, x - w / 2, y + 13, w, 13, C_HUD);
            cv_text_c(c, &FONT_COND, x - w / 2, w, y + 14, p->name, C_WHITE);
        } else {
            cv_text(c, &FONT_COND, 194, y - 12, "리베로", C_DIM, 0);
            cv_text(c, &FONT_REG, 194, y, p->name, C_WHITE, 58);
        }
    }
    static const char *const ML[3] = {"공격", "리시브", "블로킹"};
    for (int i = 0; i < 3; i++) {
        int y = 25 + i * 28, us = lineup_metric(&S.ours, lu, i), d = us - lineup_metric(&S.ours, was, i), o = lineup_metric(&S.opp, op, i);
        cv_text(c, &FONT_COND, 166, y, ML[i], C_DIM, 0);
        cv_num(c, 200, y - 1, us, C_WHITE, 1);
        if (d) { snprintf(b, sizeof(b), "%s%d", d > 0 ? "▲" : "▼", d > 0 ? d : -d); cv_text_r(c, &FONT_COND, 252, y + 1, b, d > 0 ? C_GREEN : C_RED); }
        snprintf(b, sizeof(b), "상대 %d", o);
        cv_text_r(c, &FONT_COND, 252, y + 14, b, us >= o ? C_DIM : C_T1L);
    }
    // 아래 띠: 이 선발에서 걱정되는 것 (세 줄까지)
    cv_rect(c, 0, 143, 256, 49, C_PANEL);
    cv_rect(c, 0, 143, 256, 1, C_LINE);
    int n = 0, mb = 0;
    for (int i = 0; i < 7; i++) mb += ROS(lu[i])->pos == POS_MB;
    if (mb < 2) { snprintf(b, sizeof(b), "미들 %d명 · 리베로가 덜 들어오고 속공이 준다", mb); cv_text(c, &FONT_COND, 8, 147 + 15 * n++, b, C_RED, 244); }
    for (int i = 0; i < 7 && n < 3; i++) {
        const Player *p = ROS(lu[i]);
        if (p->pos == SEAT_POS[i]) continue;
        snprintf(b, sizeof(b), "%s · 본래 %s인데 %s 자리", p->name, POS_F5[p->pos], POS_F5[SEAT_POS[i]]);
        cv_text(c, &FONT_COND, 8, 147 + 15 * n++, b, C_RED, 244);
    }
    for (int i = 0; i < 7 && n < 3; i++) {
        const Player *p = ROS(lu[i]);
        if (p->fatigue <= 40) continue;
        snprintf(b, sizeof(b), "%s · 피로 %d, 경기 후반에 처진다", p->name, p->fatigue);
        cv_text(c, &FONT_COND, 8, 147 + 15 * n++, b, C_RED, 244);
    }
    if (!n) { cv_icon(c, 8, 149, IC_CHECK, C_GREEN); cv_text(c, &FONT_COND, 21, 147, "포지션이 다 맞고 크게 지친 선수도 없다", C_WHITE, 230); n = 1; }
    if (n < 3) cv_text(c, &FONT_COND, 8, 147 + 15 * n, S.ours.lineup_fixed ? "내가 정한 선발 · 세트가 바뀌어도 이대로 시작한다" : "아직 안 정함 · 벤치가 훨씬 나으면 코치가 바꿔 세운다", C_DIM, 246);
}

// ─────────────────────────────── 대진표 (전국 오픈컵, 6~8화)
// 이야기에 이름이 나온 팀만 적는다 (5화 끝에서 단장이 알려 준 대진). 이름이 안 나온 자리는 비워 둔다
static const struct { uint8_t opp; const char *round, *name, *flag, *note; } CUP[3] = {
    {OPP_STEEL, "8강", "창원 스틸윙즈", "팔강승", "프로의 높은 벽"},
    {OPP_GRN, "4강", "수원 그린웨이브", "사강승", "하늘이 있던 팀"},
    {OPP_PRO, "결승", "인천 핑크스톰", "우승", "은비가 있던 팀"},
};
static int cup_round(void) {   // 지금 상대가 오픈컵 몇 번째 경기인가 (-1 = 오픈컵이 아니다)
    for (int k = 0; k < 3; k++) if (S.opp_id == CUP[k].opp) return k;
    return -1;
}
static bool cup_won(int k) {
    if (S.cup[k]) return true;
    for (int i = 0; i < STORY_NFLAGS; i++) if (!strcmp(STORY_FLAGS[i], CUP[k].flag)) return flag_on(i);
    return false;
}
static int cup_wins(void) { int n = 0; while (n < 3 && cup_won(n)) n++; return n; }
static void bracket_open(bool after) {
    S.br_after = after;
    S.mode = MODE_BRACKET;
    view_stage_hide(-1);
    dirty = true;
}
static void cup_box(Canvas *c, int x, int y, int w, const char *name, int st) {   // st 0 빈 자리 1 남은 팀 2 떨어진 팀 3 우리 4 다음 상대
    static const uint8_t F[5] = {C_PANEL, C_BTN, C_PANEL, C_T0, C_T1};
    cv_round(c, x, y, w, 15, 2, F[st]);
    if (st == 0) { cv_rect(c, x + w / 2 - 4, y + 7, 8, 1, C_BTN_LINE); return; }
    cv_text_c(c, &FONT_COND, x, w, y + 2, name, st == 3 ? cv_ink(S.ours.rgb) : st == 4 ? cv_ink(S.opp.rgb) : st == 2 ? C_GRAY : C_WHITE);
}
static void draw_bracket_top(Canvas *c) {
    char b[80];
    int w = cup_wins(), r = cup_round();
    cv_clear(c, C_HUD);
    if (w > 2) snprintf(b, sizeof(b), "전국 오픈컵 — 우승");
    else snprintf(b, sizeof(b), "전국 오픈컵 — %s", CUP[w].round);
    cv_title(c, &FONT_REG, 18, b, C_T0, cv_ink(S.ours.rgb), 250);
    // 이음선: 우리가 지나온 길은 팀 색
    #define CY0(i) (24 + (i) * 16)
    for (int i = 0; i < 4; i++) {
        int y = CY0(i * 2) + 7, m = y + 8;
        uint8_t k = i == 0 && w > 0 ? C_T0 : C_BTN_LINE;
        cv_rect(c, 86, y, 6, 1, i ? C_BTN_LINE : k); cv_rect(c, 86, y + 16, 6, 1, C_BTN_LINE);
        cv_rect(c, 92, y, 1, 9, k); cv_rect(c, 92, m + 1, 1, 8, C_BTN_LINE); cv_rect(c, 93, m, 7, 1, k);
    }
    for (int i = 0; i < 2; i++) {
        int y = CY0(i * 4) + 15, m = y + 16;
        uint8_t k = i == 0 && w > 1 ? C_T0 : C_BTN_LINE;
        cv_rect(c, 168, y, 5, 1, k); cv_rect(c, 168, y + 32, 5, 1, C_BTN_LINE);
        cv_rect(c, 173, y, 1, 17, k); cv_rect(c, 173, m + 1, 1, 16, C_BTN_LINE); cv_rect(c, 174, m, 6, 1, k);
    }
    // 8강 여덟 자리
    static const int8_t T8[8] = {3, 0, 1, -1, 2, -1, -1, -1};   // 3 우리, 0~2 CUP 의 팀
    for (int i = 0; i < 8; i++) {
        int t = T8[i];
        int st = t < 0 ? 0 : t == 3 ? 3 : t < w ? 2 : t == w && r == t ? 4 : 1;
        cup_box(c, 4, CY0(i), 82, t < 0 ? "" : t == 3 ? S.ours.name : CUP[t].name, st);
    }
    // 4강 네 자리: 우리가 8강을 넘은 뒤에 채워진다
    cup_box(c, 100, CY0(0) + 8, 68, S.ours.name, w > 0 ? 3 : 0);
    cup_box(c, 100, CY0(2) + 8, 68, CUP[1].name, w < 1 ? 0 : w > 1 ? 2 : r == 1 ? 4 : 1);
    cup_box(c, 100, CY0(4) + 8, 68, CUP[2].name, w < 1 ? 0 : w > 2 ? 2 : r == 2 ? 4 : 1);
    cup_box(c, 100, CY0(6) + 8, 68, "", 0);
    // 결승
    cup_box(c, 180, CY0(1) + 8, 74, S.ours.name, w > 1 ? 3 : 0);
    cup_box(c, 180, CY0(5) + 8, 74, CUP[2].name, w < 2 ? 0 : w > 2 ? 2 : r == 2 ? 4 : 1);
    cv_rect(c, 216, CY0(1) + 23, 1, 17, w > 2 ? C_T0 : C_BTN_LINE); cv_rect(c, 216, CY0(5) - 8, 1, 16, C_BTN_LINE);
    cup_box(c, 192, CY0(3) + 8, 50, "우승", w > 2 ? 3 : 1);
    // 아래 띠: 어디까지 왔나
    cv_rect(c, 0, 156, 256, 36, C_PANEL);
    cv_rect(c, 0, 156, 256, 1, C_LINE);
    for (int k = 0; k < 3; k++) cv_para(c, 8 + k * 16, 162, 12, 7, 1, k < w ? C_T0L : C_BTN);
    if (w > 2) snprintf(b, sizeof(b), "세 경기를 모두 이겼다");
    else snprintf(b, sizeof(b), "%d승 · 우승까지 %d경기", w, 3 - w);
    cv_text_r(c, &FONT_COND, 250, 160, b, C_DIM);
    if (w > 2) snprintf(b, sizeof(b), "%s, 전국 정상", S.ours.name);
    else snprintf(b, sizeof(b), "다음 상대  %s", CUP[w].name);
    cv_text(c, &FONT_REG, 8, 175, b, C_WHITE, 244);
}
static void draw_bracket(Canvas *c) {
    char b[80];
    int w = cup_wins();
    header(c, "대진표 — 지면 끝나는 단판 승부");
    for (int k = 0; k < 3; k++) {
        int y = 20 + k * 42;
        bool now = k == w;
        glass(c, 0, y, 256, 39, 2);
        cv_sash(c, 0, y, 34, 39, k < w ? C_T0D : now ? C_T0 : C_BTN, 0);
        cv_text(c, &FONT_REG, 6, y + 13, CUP[k].round, now ? cv_ink(S.ours.rgb) : k < w ? C_WHITE : C_DIM, 0);
        cv_text(c, &FONT_REG, 62, y + 5, CUP[k].name, k > w ? C_DIM : C_WHITE, 120);
        cv_text(c, &FONT_COND, 62, y + 22, CUP[k].note, C_DIM, 0);
        if (k < w) {
            if (S.cup[k] >> 4 & 7) snprintf(b, sizeof(b), "%d:%d 승", S.cup[k] >> 4 & 7, S.cup[k] & 15);
            else snprintf(b, sizeof(b), "승");
            cv_text_r(c, &FONT_REG, 250, y + 5, b, C_GREEN);
        } else if (now) {
            int left = S.weeks - S.week + 1, kn = 0;
            if (S.br_after) snprintf(b, sizeof(b), "다음 경기");
            else snprintf(b, sizeof(b), "%d주 뒤", left);
            cv_text_r(c, &FONT_REG, 250, y + 5, b, C_WHITE);
            for (int i = 0; i < MAX_ROSTER; i++) for (int h = 0; h < H_COUNT; h++) kn += S.book[CUP[k].opp][i] >> h & 1;
            if (kn) snprintf(b, sizeof(b), "읽은 버릇 %d개", kn); else snprintf(b, sizeof(b), "아직 분석 전");
            cv_text_r(c, &FONT_COND, 250, y + 22, b, C_DIM);
        } else cv_text_r(c, &FONT_COND, 250, y + 7, "이기면 만난다", C_DIM);
    }
    cv_text_c(c, &FONT_COND, 0, 256, 149, w > 2 ? "리부트 배구단이 끝까지 남았다" : "지면 그 경기로 돌아가거나, 받아들인다", C_DIM);
    button(c, bar_x(0, 1), BAR_Y, bar_w(1), BAR_H, S.br_after ? "이야기로 (A)" : "돌아가기 (B)", true, false);
}

// ─────────────────────────────── 경기 결과
static int grow_n(void) {
    int n = 0;
    for (int i = 0; i < S.ours.n; i++) for (int k = 0; k < A_COUNT; k++) if (S.grow[i][k]) { n++; break; }
    return n;
}
// 경기가 끝난 자리에서 기록을 옮겨 둔다 (무대로 돌아가면 경기 팀 자료가 덮인다)
static void result_take(void) {
    memset(S.rec, 0, sizeof(S.rec));
    memset(S.rec_team, 0, sizeof(S.rec_team));
    float best = -1;
    S.res_star = 0;
    for (int t = 0; t < 2; t++)
        for (int i = 0; i < M.teams[t].n; i++) {
            const Player *p = &M.teams[t].roster[i];
            const int v[RE_COUNT] = {p->st_pts, p->st_kill, p->st_att, p->st_block, p->st_ace, p->st_dig, p->st_rcv, p->st_rcv_good, p->st_err};
            for (int k = 0; k < RE_COUNT; k++) {
                S.rec_team[t][k] += v[k];
                if (t == 0) S.rec[i][k] = (uint8_t)mini(255, v[k]);
            }
            // 오늘의 선수: 득점이 으뜸이지만 걷어 올린 공도 센다 (리베로도 뽑힐 수 있게)
            float s = p->st_pts + p->st_dig * 0.4f + p->st_rcv_good * 0.3f - p->st_err * 0.5f;
            if (t == 0 && s > best) { best = s; S.res_star = i; }
        }
}
static void result_open(bool win) {
    S.res_win = win;
    S.res_page = 0;
    S.mode = MODE_RESULT;
    view_stage_bg(BG_GYM);
    view_stage_hide(-1);
    int pc = portrait_for_name(ROS(S.res_star)->name);
    if (pc >= 0) view_stage_portrait_rect(0, PORTRAIT_OF[pc][win ? PE_SMILE : PE_FIERCE], true, 6, 25, 104, 126);
    dirty = true;
}
static void result_next(void) {
    if (S.mode == MODE_RESULT && S.res_page == 0) { S.res_page = 1; return; }
    if (S.mode == MODE_RESULT && S.res_win && cup_round() >= 0) { bracket_open(true); return; }
    view_stage_bg(BG_COURT);
    scene_at(S.res_win ? S.win_target : S.lose_target);
}
static void draw_result_top(Canvas *c) {
    char b[80];
    const Player *p = ROS(S.res_star);
    const uint8_t *r = S.rec[S.res_star];
    cv_clear(c, C_HUD);
    snprintf(b, sizeof(b), "%d화 경기 결과 — %s", S.ep, S.opp.name);
    cv_title(c, &FONT_REG, 18, b, C_T0, cv_ink(S.ours.rgb), 250);
    if (portrait_for_name(p->name) >= 0) cv_rect(c, 6, 25, 104, 126, C_CLEAR);
    else {   // 얼굴 그림이 없는 선수는 등번호로
        cv_rect(c, 6, 25, 104, 126, C_T0D);
        cv_num(c, 58 - cv_num_w(p->num, 4) / 2, 52, p->num, C_WHITE, 4);
    }
    cv_text_big(c, &FONT_REG, 118, 24, S.res_win ? "승리" : "패배", S.res_win ? C_WHITE : C_DIM, 0, 2);
    int w1 = cv_num_w(M.sets[1], 2);
    cv_num(c, 250 - w1, 23, M.sets[1], S.res_win ? C_GRAY : C_T1L, 2);
    cv_rect(c, 238 - w1, 32, 4, 4, C_DIM); cv_rect(c, 238 - w1, 42, 4, 4, C_DIM);
    cv_num(c, 230 - w1 - cv_num_w(M.sets[0], 2), 23, M.sets[0], S.res_win ? C_T0 : C_GRAY, 2);
    cv_rect(c, 118, 58, 132, 1, C_BTN_LINE);
    cv_text(c, &FONT_COND, 118, 63, "오늘의 선수", C_DIM, 0);
    cv_text(c, &FONT_REG, 118, 77, p->name, C_WHITE, 0);
    cv_text(c, &FONT_COND, 122 + text_w(&FONT_REG, p->name), 78, POS_S5[p->pos], C_DIM, 0);
    cv_num(c, 238 - cv_num_w(r[RE_PTS], 1), 74, r[RE_PTS], C_WHITE, 1);
    cv_text(c, &FONT_COND, 241, 78, "점", C_DIM, 0);
    const char *L[4] = {"공격", "블로킹 · 서브", "디그", "리시브"};
    for (int i = 0; i < 4; i++) {
        int y = 94 + i * 14;
        cv_text(c, &FONT_COND, 118, y, L[i], C_DIM, 0);
        if (i == 0) snprintf(b, sizeof(b), "%d / %d", r[RE_KILL], r[RE_ATT]);
        else if (i == 1) snprintf(b, sizeof(b), "%d · %d", r[RE_BLOCK], r[RE_ACE]);
        else if (i == 2) snprintf(b, sizeof(b), "%d", r[RE_DIG]);
        else snprintf(b, sizeof(b), "%d / %d", r[RE_GOOD], r[RE_RCV]);
        cv_text_r(c, &FONT_COND, 250, y, b, C_WHITE);
    }
    // 세트 점수
    cv_rect(c, 0, 154, 256, 38, C_PANEL);
    cv_rect(c, 0, 154, 256, 1, C_LINE);
    for (int i = 0; i < M.nsets && i < 5; i++) {
        int x = 3 + i * 51, a = M.set_scores[i][0], d = M.set_scores[i][1];
        cv_rect(c, x, 158, 47, 30, C_BTN);
        cv_rect(c, x, 158, 47, 2, a > d ? C_T0 : C_T1);
        snprintf(b, sizeof(b), "%d세트", i + 1);
        cv_text_c(c, &FONT_COND, x, 47, 161, b, C_DIM);
        snprintf(b, sizeof(b), "%d:%d", a, d);
        cv_text_c(c, &FONT_REG, x, 47, 174, b, a > d ? C_WHITE : C_DIM);
    }
}
static void draw_result(Canvas *c) {
    char b[128];
    if (S.res_page == 0) {
        header(c, "주요 기록 — 우리 팀 : 상대 팀");
        static const char *const L[5] = {"공격 득점", "블로킹", "서브 득점", "디그", "범실"};
        static const uint8_t K[5] = {RE_KILL, RE_BLOCK, RE_ACE, RE_DIG, RE_ERR};
        for (int i = 0; i < 5; i++) {
            int y = 19 + i * 17, a = S.rec_team[0][K[i]], d = S.rec_team[1][K[i]];
            bool up = i == 4 ? a <= d : a >= d;   // 범실은 적은 쪽이 낫다
            glass(c, 0, y, 256, 16, 2);
            snprintf(b, sizeof(b), "%d", a);
            cv_text_r(c, &FONT_REG, 28, y + 2, b, up ? C_WHITE : C_DIM);
            snprintf(b, sizeof(b), "%d", d);
            cv_text(c, &FONT_REG, 228, y + 2, b, up && a != d ? C_DIM : C_WHITE, 0);
            int m = maxi(1, maxi(a, d)), wa = 58 * a / m, wd = 58 * d / m;
            cv_rect(c, 34, y + 6, 58, 5, C_BTN); cv_rect(c, 92 - wa, y + 6, wa, 5, C_T0);
            cv_rect(c, 164, y + 6, 58, 5, C_BTN); cv_rect(c, 164, y + 6, wd, 5, C_T1);
            cv_text_c(c, &FONT_COND, 92, 72, y + 2, L[i], C_DIM);
        }
        int used = 0;
        for (int k = 0; k < 3; k++) {   // 점수를 많이 낸 우리 선수 셋
            int bi = -1;
            for (int i = 0; i < S.ours.n; i++) if (!(used >> i & 1) && S.rec[i][RE_PTS] && (bi < 0 || S.rec[i][RE_PTS] > S.rec[bi][RE_PTS])) bi = i;
            if (bi < 0) break;
            used |= 1 << bi;
            int y = 108 + k * 18;
            const uint8_t *r = S.rec[bi];
            glass(c, 0, y, 256, 17, 2);
            cv_rect(c, 0, y, 3, 17, C_T0);
            cv_text(c, &FONT_REG, 8, y + 2, ROS(bi)->name, C_WHITE, 52);
            snprintf(b, sizeof(b), "%d점", r[RE_PTS]);
            cv_text_r(c, &FONT_REG, 92, y + 2, b, C_WHITE);
            snprintf(b, sizeof(b), "공격 %d · 블로킹 %d · 서브 %d", r[RE_KILL], r[RE_BLOCK], r[RE_ACE]);
            cv_text_r(c, &FONT_COND, 250, y + 3, b, C_DIM);
        }
    } else {
        header(c, "경기에서 배운 것 — 많이 뛴 선수가 자란다");
        int n = grow_n(), h = n <= 8 ? 18 : 12, y = 19;
        if (!n) cv_text_c(c, &FONT_REG, 0, 256, 76, "이번에는 오른 능력이 없다", C_DIM);
        for (int i = 0; i < S.ours.n; i++) {
            int len = 0, sum = 0;
            b[0] = 0;
            for (int k = 0; k < A_COUNT; k++)
                if (S.grow[i][k]) { len += snprintf(b + len, sizeof(b) - len, "%s%s +%d", len ? "  " : "", ATTR_NAME[k], S.grow[i][k]); sum++; }
            if (!sum) continue;
            glass(c, 0, y, 256, h - 1, 2);
            cv_rect(c, 0, y, 3, h - 1, C_T0);
            int ty = y + (h - 13) / 2;
            cv_text(c, &FONT_COND, 8, ty, ROS(i)->name, C_WHITE, 0);
            cv_text_r(c, &FONT_COND, 250, ty, b, C_GREEN);
            y += h;
        }
    }
    button(c, bar_x(0, 1), BAR_Y, bar_w(1), BAR_H, S.res_page == 0 ? "다음 (A)" : S.res_win && cup_round() >= 0 ? "대진표로 (A)" : "이야기로 (A)", true, false);
}

static void draw_train(Canvas *c) {
    header(c, "이번 주 훈련  (▲▼ 메뉴 · ◀▶ 강도 · A 시작)");
    static const uint8_t TC[7] = {C_CAT_DEF, C_CAT_SRV, C_CAT_ATK, C_CAT_DEF, C_CAT_MEN, C_GREEN, C_GRAY};   // 갈래 색: 작전 카드와 같다
    for (int i = 0; i < NTRAIN; i++) {
        int y = 18 + i * 18;
        bool sel = i == S.tr_menu;
        if (sel) cv_rect(c, 4, y, 248, 17, C_GOLD); else glass(c, 4, y, 248, 17, 2);
        cv_sash(c, 4, y, 3, 17, i < 7 ? TC[i] : C_GRAY, 0);
        cv_text(c, &FONT_REG, 20, y + 2, TR_NAME[i], sel ? C_BLACK : C_WHITE, 0);
        char b[64];
        if (TR_ATTR[i][0] >= 0) snprintf(b, sizeof(b), "%s · %s", ATTR_NAME[TR_ATTR[i][0]], ATTR_NAME[TR_ATTR[i][1]]);
        else snprintf(b, sizeof(b), "피로 -25 · 자신감 ▲");
        cv_text_r(c, &FONT_COND, 246, y + 3, b, sel ? C_BLACK : C_DIM);
    }
    cv_text(c, &FONT_COND, 40, 149, "강도", C_DIM, 0);
    for (int i = 0; i < 3; i++) {
        bool sel = i == S.tr_int;
        cv_button(c, 72 + i * 60, 147, 56, 16, sel ? C_T0 : C_BTN);
        cv_text_c(c, &FONT_COND, 72 + i * 60, 56, 149, INT_NAME[i], sel ? cv_ink(S.ours.rgb) : C_WHITE);
    }
    button(c, bar_x(0, 2), BAR_Y, bar_w(2), BAR_H, "뒤로 (B)", false, false);
    button(c, bar_x(1, 2), BAR_Y, bar_w(2), BAR_H, "훈련 시작 (A)", true, false);
}

static void draw_tresult(Canvas *c) {
    header(c, "이번 주 성과");
    for (int i = 0; i < S.ntr; i++) {
        bool star = S.tr_lines[i][0] == (char)0xe2;
        glass(c, 4, 19 + i * 16, 248, 15, star ? 2 : (i & 1 ? 2 : 1));
        if (star) cv_rect(c, 4, 19 + i * 16, 3, 15, C_GOLD);
        cv_text(c, &FONT_REG, 10, 20 + i * 16, S.tr_lines[i], star ? C_GOLD : C_WHITE, 238);
    }
    int sum = 0;
    for (int i = 0; i < S.ours.n; i++) sum += player_ovr(&S.ours.roster[i]);
    char t[64];
    snprintf(t, sizeof(t), "팀 평균 종합 %d   ·   %d주차", S.ours.n ? sum / S.ours.n : 0, S.week);
    glass(c, 4, 148, 248, 14, 2);
    cv_text_c(c, &FONT_COND, 4, 248, 150, t, C_WHITE);
    cv_text_c(c, &FONT_COND, 0, 256, 176, "A / 터치: 돌아가기", C_DIM);
}

static void draw_analysis(Canvas *c) {
    char b[96];
    snprintf(b, sizeof(b), "상대 분석 · %s", S.opp.name);
    header(c, b);
    int y = 18;
    if (S.an_new[0]) {
        glass(c, 4, y, 248, 44, 2);
        cv_text(c, &FONT_COND, 8, y + 2, "영상에서 새로 찾은 버릇", C_GOLD, 0);
        cv_text_wrap(c, &FONT_REG, 8, y + 15, 240, 14, 2, S.an_new, C_WHITE);
        y += 48;
    }
    cv_text(c, &FONT_COND, 6, y, "지금까지 읽은 버릇 → 경기에서 대응 카드가 나온다", C_DIM, 0);
    y += 14;
    for (int i = 0; i < S.opp.n && y < 160; i++)
        for (int h = 0; h < H_COUNT && y < 160; h++)
            if (KNOWN[i] & (1u << h)) {
                snprintf(b, sizeof(b), "%s · %s", S.opp.roster[i].name, HABITS[h].name);
                glass(c, 0, y - 1, 256, 27, 2);
                cv_rect(c, 0, y - 1, 3, 27, C_T1);
                cv_text(c, &FONT_REG, 8, y, b, C_WHITE, 0);
                cv_text(c, &FONT_COND, 8, y + 13, HABITS[h].desc, C_DIM, 244);
                y += 28;
            }
    cv_text_c(c, &FONT_COND, 0, 256, 176, "A / 터치: 돌아가기", C_DIM);
}

static void draw_talkpick(Canvas *c) {
    header(c, "누구와 이야기할까?  (한 주에 한 명)");
    int ch[8], op[8], n = talk_avail(ch, op, 8);
    static char bb[8][64];
    const char *lb[8];
    for (int i = 0; i < n; i++) {
        const Player *p = chr_player(ch[i]);
        snprintf(bb[i], sizeof(bb[i]), "%s  (%s)", chr_name(ch[i]), p && p->tag[0] ? p->tag : "");
        lb[i] = bb[i];
    }
    btn_font = row_font(lb, n, 244);
    for (int i = 0; i < n; i++) {
        const char *b = bb[i];
        button(c, 6, TALK_Y(i), 244, 24, b, i == S.choice_sel, false);
        char r[24];
        snprintf(r, sizeof(r), S.talk_seen[ch[i]] ? "면담 %d회" : "처음", S.talk_seen[ch[i]]);
        cv_text_r(c, &FONT_COND, 244, TALK_Y(i) + 8, r, i == S.choice_sel ? C_BLACK : C_DIM);
    }
    btn_font = NULL;
    button(c, bar_x(0, 1), BAR_Y, bar_w(1), BAR_H, "돌아가기 (B)", false, false);
}

#ifdef SPIKE_NET
#define NET_WAITING (S.mode == MODE_NET && net_state() == NS_WAIT)
#else
#define NET_WAITING false
#endif
static const char *free_note(int k) { return FREE_T[k].note ? FREE_T[k].note : save_info.champ ? "우승한 그 팀" : "막 모인 언더독"; }
static void draw_teams_top(Canvas *c) {
    static const char *const ML[3] = {"공격", "리시브", "블로킹"};
    const Team *t[2] = {&S.ours, &S.opp};
    char b[64];
    int lu[2][7];
    cv_clear(c, C_HUD);
    cv_title(c, &FONT_REG, 18, S.fr_net ? "온라인 대전 — 내 팀" : "일반 대전 — 팀 고르기", C_T0, cv_ink(S.ours.rgb), 250);
    for (int k = 0; k < 2; k++) {
        if (S.fr_net && k) {      // 상대는 아직 모른다
            cv_text_c(c, &FONT_REG, 128, 120, 74, "상대 감독", C_DIM);
            cv_text_c(c, &FONT_COND, 128, 120, 94, NET_WAITING ? "기다리는 중" : "방에서 만난다", C_DIM);
            return;
        }
        int x = FR_PX(k), st = team_star(t[k]);
        for (int i = 0; i < 6; i++) lu[k][i] = t[k]->starters[i];
        lu[k][6] = t[k]->libero;
        if (st >= 0) cv_rect(c, x, 27, 80, 97, C_CLEAR);
        cv_rect(c, x - 3, 130, 86, 16, k ? C_T1 : C_T0);
        const Font *nf = text_w(&FONT_REG, t[k]->name) > 82 ? &FONT_COND : &FONT_REG;
        cv_text_c(c, nf, x - 3, 86, nf == &FONT_REG ? 131 : 132, t[k]->name, cv_ink(t[k]->rgb));
        if (st >= 0) { snprintf(b, sizeof(b), "%d %s", t[k]->roster[st].num, t[k]->roster[st].name); cv_text_c(c, &FONT_COND, x - 3, 86, 150, b, C_WHITE); }
        cv_text_c(c, &FONT_COND, x - 3, 86, 164, k && S.opp.away ? "원정 유니폼" : free_note(S.fr_pick[k]), C_DIM);
        snprintf(b, sizeof(b), "%s 감독", t[k]->coach.name);
        cv_text_c(c, &FONT_COND, x - 3, 86, 177, k ? b : "내가 맡는 팀", k ? C_DIM : C_GOLD);
    }
    cv_text_big(c, &FONT_REG, 128 - text_w(&FONT_REG, "VS"), 26, "VS", C_GOLD, 0, 2);
    for (int i = 0; i < 4; i++) {
        int a = i ? lineup_metric(t[0], lu[0], i - 1) : free_ovr[S.fr_pick[0]], o = i ? lineup_metric(t[1], lu[1], i - 1) : free_ovr[S.fr_pick[1]], y = 62 + i * 23;
        cv_text_c(c, &FONT_COND, 98, 60, y + 2, i ? ML[i - 1] : "종합", C_DIM);
        cv_num(c, 92, y, a, a >= o ? C_WHITE : C_GRAY, 1);
        cv_num(c, 164 - cv_num_w(o, 1), y, o, o >= a ? C_WHITE : C_GRAY, 1);
    }
}
static void draw_teams(Canvas *c) {
    static const char *const H[3] = {"내가 맡을 팀을 고른다", "상대 팀을 고른다", "이대로 붙을까?"};
    header(c, H[S.fr_step]);
    for (int i = 0; i < FREE_N; i++) {
        int y = FR_Y(i), side = i == S.fr_pick[0] ? 0 : i == S.fr_pick[1] && !S.fr_net ? 1 : -1;
        bool on = S.fr_step < 2 && i == S.fr_pick[S.fr_step];
        glass(c, 4, y, 248, 17, 2);
        if (on) cv_rect(c, 4, y, 248, 17, C_GOLD);
        if (side >= 0) cv_sash(c, 4, y, 40, 17, side ? C_T1 : C_T0, 0);
        if (side >= 0) cv_text(c, &FONT_COND, 9, y + 3, side ? "상대" : "우리", cv_ink(side ? S.opp.rgb : S.ours.rgb), 0);
        cv_text(c, text_w(&FONT_REG, free_name[i]) > 112 ? &FONT_COND : &FONT_REG, 48, y + 2, free_name[i], on ? C_BLACK : C_WHITE, 112);   // 긴 팀명은 설명과 안 겹치게 좁은 글꼴로
        cv_text(c, &FONT_COND, 164, y + 3, free_note(i), on ? C_BLACK : C_DIM, 58);   // 종합 숫자(오른쪽)와 안 겹치게
        cv_num(c, 246 - cv_num_w(free_ovr[i], 1), y + 2, free_ovr[i], on ? C_BLACK : C_WHITE, 1);
    }
    button(c, bar_x(0, 3), BAR_Y, bar_w(3), BAR_H, "뒤로 (B)", false, false);
    button(c, bar_x(1, 3), BAR_Y, bar_w(3), BAR_H, "무작위 (Y)", false, false);
    button(c, bar_x(2, 3), BAR_Y, bar_w(3), BAR_H, S.fr_step == 2 ? "경기 시작" : "다음 (A)", S.fr_step == 2, false);
    if (S.fr_pal) { S.fr_pal = false; pal_init(BG_PALETTE, S.ours.rgb, S.opp.rgb); pal_init(BG_PALETTE_SUB, S.ours.rgb, S.opp.rgb); }
}

#ifdef SPIKE_NET
static void draw_net(Canvas *c) {
    int n; const NetRoom *r = net_rooms(&n);
    char b[80];
    snprintf(b, sizeof(b), "온라인 대전 · %s", free_name[S.fr_pick[0]]);
    header(c, b);
    const int st = net_state();
    if ((st == NS_SEARCH || st == NS_OFF) && S.net_pad) {
        for (int k = 0; k < 6; k++) cv_rect(c, 48 + k * 26 + (k > 2) * 8, 51, 22, 2, k < S.net_len ? C_GOLD : C_BTN_LINE);
        for (int k = S.net_len - 1, v = S.net_num; k >= 0; k--, v /= 10) cv_num(c, 49 + k * 26 + (k > 2) * 8, 18, v % 10, C_WHITE, 2);
        for (int k = 0; k < 12; k++) {
            if (k == 9 || k == 11) snprintf(b, sizeof(b), k == 9 ? "지우기" : "들어가기");
            else snprintf(b, sizeof(b), "%d", k == 10 ? 0 : k + 1);
            const bool on = S.net_key == k, dim = k == 11 && S.net_len < 6;
            cv_button(c, PAD_X(k), PAD_Y(k), PAD_W, PAD_H, on ? C_GOLD : C_BTN);
            cv_text_c(c, &FONT_REG, PAD_X(k), PAD_W, PAD_Y(k) + 5, b, on ? C_BLACK : dim ? C_BTN_LINE : C_WHITE);
        }
    } else if (st == NS_SEARCH || st == NS_OFF) {
        for (int i = 0; i <= n + 1; i++) {
            int y = NET_Y(i); bool on = S.net_sel == i;
            glass(c, 4, y, 248, 25, 2);
            if (on) cv_rect(c, 4, y, 248, 25, C_GOLD);
            if (i == 0) snprintf(b, sizeof(b), "방 만들기");
            else if (i == 1) snprintf(b, sizeof(b), "코드로 들어가기");
            else snprintf(b, sizeof(b), "%s 감독의 방", free_name[r[i - 2].team]);
            cv_text(c, &FONT_REG, 14, y + 6, b, on ? C_BLACK : C_WHITE, 160);
            cv_text_r(c, &FONT_COND, 244, y + 7, i == 0 ? "친구에게 코드를 보낸다" : i == 1 ? "친구가 보낸 여섯 자리" : !r[i - 2].same ? "버전이 다르다" : r[i - 2].team == S.fr_pick[0] ? "같은 팀" : "들어가기", on ? C_BLACK : C_DIM);
        }
        if (!n) cv_text_c(c, &FONT_COND, 0, 256, 92, NET_LAN ? "같은 와이파이에 있는 방은 여기에 바로 나온다" : "PC·휴대폰 판과도 방 코드로 만난다", C_DIM);
    } else {
        const int code = net_room_code();
        if (st == NS_WAIT) {
            cv_text_c(c, &FONT_REG, 0, 256, 28, code > 0 ? "친구에게 이 코드를 보내세요" : code ? "지금은 방 코드를 쓸 수 없다" : "방 코드를 받는 중", C_WHITE);
            for (int k = 5, v = code; code > 0 && k >= 0; k--, v /= 10) cv_num(c, 49 + k * 26 + (k > 2) * 8, 54, v % 10, C_GOLD, 2);
            if (code > 0) cv_text_c(c, &FONT_COND, 0, 256, 98, "친구는 온라인 → 코드로 들어가기", C_DIM);
            if (NET_LAN) cv_text_c(c, &FONT_COND, 0, 256, 114, code < 0 ? "같은 와이파이의 친구는 목록에서 들어올 수 있다" : "같은 와이파이면 코드 없이 목록에 나온다", C_DIM);
            cv_text_c(c, &FONT_REG, 0, 256, 138, "상대 감독을 기다리는 중", C_WHITE);
        } else {
            cv_text_c(c, &FONT_REG, 0, 256, 72, net_calling() ? "방을 찾았다 · 친구를 부르는 중" : "연결하는 중", C_WHITE);
            if (net_calling()) cv_text_c(c, &FONT_COND, 0, 256, 94, "친구가 게임 화면으로 돌아오면 시작한다", C_DIM);
        }
    }
    btn_font = NULL;
    button(c, bar_x(0, 1), BAR_Y, bar_w(1), BAR_H, st == NS_SEARCH ? "뒤로 (B)" : "그만두기 (B)", false, false);
}
#endif

static void draw_title_sub(Canvas *c) {
    header(c, "SPIKE MANAGER  ·  여자배구 감독 시뮬레이션");
#ifdef SPIKE_HOST
    cv_para(c, TURN_X, 1, 66, 13, 1, C_BTN);
    cv_text_c(c, &FONT_COND, TURN_X, 66, 1, view_land ? "세로 화면" : "가로 화면", C_WHITE);
#endif
    char cont[24] = "저장이 없다";
    if (save_info.ok) snprintf(cont, sizeof(cont), "%d화부터", save_info.ep);
    const char *T[4] = {"처음부터", "이어하기", "대전하기", "온라인"};
    const char *D[4] = {"1화 다시, 코트로", cont, "팀을 골라 한 경기", "친구와 1 대 1"};
    for (int r = 0; r < 2; r++) {      // 한 줄이 한 칸이고, 가운데 대각선 줄로만 나눈다
        const int y = title_y(r * 2), two = r * 2 + 1 < TITLE_N, sel = S.title_sel / 2 == r ? S.title_sel & 1 : -1;
        cv_button(c, 8, y, 240, TITLE_H, sel >= 0 && !two ? C_GOLD : C_BTN);
        for (int k = 0; two && k < TITLE_H - 2; k++) {
            const int in = k == 0 || k == TITLE_H - 3 ? 2 : k == 1 || k == TITLE_H - 4 ? 1 : 0, m = 137 - k / 3;      // 둥근 모서리, 대각선이 지나는 자리
            if (sel == 0) cv_rect(c, 8 + in, y + k, m - 8 - in, 1, C_GOLD);
            if (sel == 1) cv_rect(c, m, y + k, 248 - in - m, 1, C_GOLD);
            cv_rect(c, m - 1, y + k, 2, 1, C_ORN);
        }
        for (int i = r * 2; i <= r * 2 + two; i++) {
            const int x = i & 1 ? 145 : 20; const bool on = S.title_sel == i, can = title_can(i);
            cv_text_big(c, &FONT_REG, x, y + 5, T[i], on ? C_BLACK : can ? C_WHITE : C_BTN_LINE, 0, 2);
            cv_text(c, &FONT_COND, x + 1 - (i & 1) * 4, y + 32, D[i], on ? C_BLACK : can ? C_DIM : C_BTN_LINE, 0);
        }
    }
#ifdef SAVETEST
    extern char save_test[3][48];
    for (int i = 0; i < 2; i++) cv_text(c, &FONT_COND, 6, 18 + i * 12, save_test[i], C_GOLD, 0);
#else
    cv_text_c(c, &FONT_COND, 0, 256, 27, S.title_ask ? "하던 이야기가 지워진다 · 한 번 더 누르면 처음부터" : "방향키 고르기 · A 시작 · 터치", S.title_ask ? C_GOLD : C_DIM);
#endif
    const char *nv = TITLE_NEW;
    if (nv) {
        char b[48]; snprintf(b, sizeof(b), "새 버전이 나왔다 · %s", nv);
        cv_button(c, 8, NEW_Y, 240, NEW_H, C_BTN); cv_rect(c, 13, NEW_Y + 7, 3, NEW_H - 15, C_GOLD);
        cv_text(c, &FONT_REG, 20, NEW_Y + 8, b, C_GOLD, 0);
#ifdef SPIKE_HOST
        cv_text_r(c, &FONT_COND, 242, NEW_Y + 9, "받으러 가기 (X)", C_WHITE);
#else
        cv_text_r(c, &FONT_COND, 242, NEW_Y + 9, "지금 v" GAME_VERSION, C_DIM);
#endif
        return;
    }
    cv_text(c, &FONT_COND, 16, 172, "경기 중 L+X: 해설 끄기 · L+START: 타이틀", C_DIM, 0);
    cv_text_r(c, &FONT_COND, 252, 172, GAME_VERSION_TEXT, C_DIM);
}

void story_draw_sub(Canvas *c) {
    ui_bg_blit(c);
    switch (S.mode) {
    case MODE_TITLE: draw_title_sub(c); break;
    case MODE_SCENE: draw_scene(c); break;
    case MODE_HUB: draw_hub(c); break;
    case MODE_PROFILE: draw_profile(c); break;
    case MODE_INDIV_WHO: draw_indiv_who(c); break;
    case MODE_INDIV_WHAT: draw_indiv_what(c); break;
    case MODE_EVENT: draw_event(c); break;
    case MODE_TRAIN: draw_train(c); break;
    case MODE_TEAMS: draw_teams(c); break;
#ifdef SPIKE_NET
    case MODE_NET: draw_net(c); break;
#endif
    case MODE_LINEUP: draw_lineup(c); break;
    case MODE_BRACKET: draw_bracket(c); break;
    case MODE_RESULT: draw_result(c); break;
    case MODE_TRESULT: draw_tresult(c); break;
    case MODE_ANALYSIS: draw_analysis(c); break;
    case MODE_TALKPICK: draw_talkpick(c); break;
    }
    if (S.toast_t > 0) {
        int tw = text_w(&FONT_COND, S.toast) + 12;
        cv_rect(c, 128 - tw / 2, 146, tw, 15, C_LINE);
        cv_text_c(c, &FONT_COND, 0, 256, 147, S.toast, C_BLACK);
    }
}

// 같은 역할의 선수끼리 비교한다. 공격은 양쪽 공격수, 수비는 리시브 담당,
// 블로킹은 미들 평균이다. 역할이 없는 팀만 전체 평균으로 대신한다.
static int team_metric(const Team *team, int kind) {
    int sum=0,n=0;
    int attr=kind==0?A_SPIKE:kind==1?A_RECEIVE:A_BLOCK;
    for (int i=0;i<team->n;i++) {
        int pos=team->roster[i].pos;
        bool use=kind==0?(pos==POS_OH || pos==POS_OP):kind==1?(pos==POS_OH || pos==POS_L):pos==POS_MB;
        if (use) { sum+=team->roster[i].a[attr];n++; }
    }
    if (!n) for (int i=0;i<team->n;i++) { sum+=team->roster[i].a[attr];n++; }
    return n?sum/n:0;
}

static void draw_management_top(Canvas *c) {
    char b[96];
    cv_clear(c,C_HUD);
    // 기본 관리 화면은 감독 상반신을 배경 층에 고정한다.
    cv_rect(c,6,25,104,126,C_CLEAR);
    snprintf(b,sizeof(b),"%d화 훈련 — 경기까지 %d주",S.ep,maxi(0,S.weeks-S.week+1));
    cv_title(c,&FONT_REG,18,b,C_T0,cv_ink(S.ours.rgb),180);
    // 주차 진행: 지난 주·이번 주는 채운 칸
    for(int i=0;i<S.weeks && i<8;i++) cv_para(c,246-(S.weeks-i)*16,6,12,7,1,i<S.week?C_T0L:C_BTN);
    cv_sash(c,6,136,54,15,C_HUD,0);
    cv_text(c,&FONT_COND,10,138,"감독",C_WHITE,96);
    if (S.mode==MODE_TRAIN) {
        const char *nm=TR_NAME[S.tr_menu];
        if (text_w(&FONT_REG,nm)*2<=132) cv_text_big(c,&FONT_REG,118,24,nm,C_WHITE,0,2);
        else cv_text(c,&FONT_REG,118,32,nm,C_WHITE,132);
        cv_text(c,&FONT_COND,118,55,"팀 전체 · 성장 대상",C_DIM,132);
        if (S.tr_menu==6) {
            cv_text(c,&FONT_REG,118,70,"피로 -25",C_GREEN,132);
            cv_text(c,&FONT_COND,118,88,"자신감 조금 상승",C_WHITE,132);
            cv_text(c,&FONT_COND,118,123,"성장 대신 회복",C_DIM,132);
        } else {
            for(int k=0;k<2;k++) {
                int at=TR_ATTR[S.tr_menu][k],sum=0;
                for(int i=0;i<S.ours.n;i++) sum+=S.ours.roster[i].a[at];
                sum/=maxi(1,S.ours.n);
                cv_text(c,&FONT_COND,118,71+k*17,ATTR_NAME[at],C_WHITE,40);
                bar(c,160,75+k*17,64,sum/100.0f,C_T0);
                snprintf(b,sizeof(b),"%d",sum);
                cv_text_r(c,&FONT_REG,250,70+k*17,b,C_WHITE);
            }
            cv_text(c,&FONT_COND,118,108,"강도",C_DIM,0);
            for(int i=0;i<3;i++) cv_para(c,146+i*14,110,11,8,1,i<=S.tr_int?C_T0:C_BTN);
            cv_text_r(c,&FONT_COND,250,108,INT_NAME[S.tr_int],C_WHITE);
            cv_text(c,&FONT_COND,118,128,"확률 성장 · 피로 누적",C_DIM,132);
        }
    } else {
        cv_text(c,&FONT_COND,118,24,"다음 상대",C_DIM,132);
        cv_text_r(c,&FONT_REG,250,24,S.opp.name,C_WHITE);
        // 우리(왼쪽) 대 상대(오른쪽): 큰 숫자와 맞붙는 막대, 앞선 쪽이 밝다
        const char *label[3]={"공격 평균","리시브 평균","블로킹 평균"};
        for(int i=0;i<3;i++) {
            int y=46+i*35,us=team_metric(&S.ours,i),op=team_metric(&S.opp,i);
            cv_num(c,118,y,us,us>=op?C_WHITE:C_GRAY,1);
            cv_num(c,250-cv_num_w(op,1),y,op,op>=us?C_WHITE:C_GRAY,1);
            cv_text_c(c,&FONT_COND,118,132,y+2,label[i],C_DIM);
            int w=130*us/maxi(1,us+op);
            cv_rect(c,118,y+18,w,5,C_T0); cv_rect(c,120+w,y+18,130-w,5,C_T1);
        }
    }
    int fatigue=0,high=0;float confidence=0;
    for(int i=0;i<S.ours.n;i++) {
        fatigue+=S.ours.roster[i].fatigue;confidence+=S.ours.roster[i].confidence;
        if(S.ours.roster[i].fatigue>S.ours.roster[high].fatigue)high=i;
    }
    int n=maxi(1,S.ours.n);
    cv_rect(c,0,152,256,40,C_PANEL);
    snprintf(b,sizeof(b),"평균 피로 %d · 자신감 %s",fatigue/n,confidence/n<-.15f?"낮음":confidence/n>.15f?"높음":"보통");
    cv_text(c,&FONT_COND,8,156,b,C_WHITE,240);
    if(S.ours.roster[high].fatigue>40) {
        snprintf(b,sizeof(b),"피로 주의 %s %d",S.ours.roster[high].name,S.ours.roster[high].fatigue);
        cv_text_r(c,&FONT_COND,250,156,b,C_RED);
    } else cv_text_r(c,&FONT_COND,250,156,"피로 높은 선수 없음",C_DIM);
    // 이번 주 할 일: 끝내면 초록 체크
    static const uint8_t IC[4]={IC_BALL,IC_WHISTLE,IC_TALK,IC_FIND};
    const char *todo[4]={"팀 훈련","개별 지도","면담","상대 분석"};
    bool ok[4]={S.trained,S.indiv_done,S.talked,S.analyzed};
    for(int i=0;i<4;i++) {
        int x=8+i*62;
        cv_icon(c,x,176,ok[i]?IC_CHECK:IC[i],ok[i]?C_GREEN:C_T0L);
        cv_text(c,&FONT_COND,x+13,174,todo[i],ok[i]?C_DIM:C_WHITE,48);
    }
}

void story_draw_top(Canvas *hud) {
    if (S.mode==MODE_HUB || S.mode==MODE_TRAIN || S.mode==MODE_ANALYSIS || S.mode==MODE_TALKPICK) { draw_management_top(hud); return; }
    if (S.mode == MODE_TEAMS || S.mode == MODE_NET) { draw_teams_top(hud); return; }
    if (S.mode == MODE_LINEUP) { draw_lineup_top(hud); return; }
    if (S.mode == MODE_BRACKET) { draw_bracket_top(hud); return; }
    if (S.mode == MODE_RESULT) { draw_result_top(hud); return; }
    if (S.mode == MODE_TITLE) {
        // 키 비주얼 위 하늘에 도트 로고 (tools/mklogo.py: 부제 리본 포함)
        for (int i = 0; i < LOGO_N; i++) BG_PALETTE[LOGO_PAL0 + i] = LOGO_PAL[i];
        int lx = (256 - LOGO_W) / 2, ly = 3;
        cv_mark(hud, ly, ly + LOGO_H);
        for (int y = 0; y < LOGO_H; y++)
            for (int x = 0; x < LOGO_W; x++) {
                uint8_t v = LOGO_PIX[y * LOGO_W + x];
                if (v) hud->px[(ly + y) * hud->w + lx + x] = (uint8_t)(LOGO_PAL0 + v - 1);
            }
        return;
    }
    if (S.mode == MODE_SCENE && !S.title_on) { draw_dialog_top(hud); return; }
    if (S.mode == MODE_SCENE && S.title_on && S.title) {
        char t1[64];
        const char *sep = strchr(S.title, 1);
        int n = sep ? (int)(sep - S.title) : (int)strlen(S.title);
        if (n > 63) n = 63;
        memcpy(t1, S.title, n);
        t1[n] = 0;
        cv_rect(hud, 0, 62, 256, 64, C_HUD);
        cv_rect(hud, 0, 62, 256, 1, C_LINE);
        cv_rect(hud, 0, 125, 256, 1, C_LINE);
        cv_sash(hud, 0, 63, 6, 62, C_T0, C_T0D);
        cv_para(hud, 219, 63, 80, 62, 1, C_T0);
        int w = text_w(&FONT_REG, t1) * 2;
        cv_text_big(hud, &FONT_REG, 128 - w / 2, 70, t1, C_WHITE, 0, 2);
        if (sep) cv_text_c(hud, &FONT_REG, 0, 256, 103, sep + 1, C_GOLD);
        return;
    }
    if (S.mode == MODE_PROFILE || S.mode == MODE_INDIV_WHO || S.mode == MODE_INDIV_WHAT) { draw_profile_top(hud); return; }
    if (S.mode == MODE_TRESULT && S.awake_pi >= 0) {
        cv_rect(hud, 122, 40, 134, 58, C_HUD);
        cv_rect(hud, 122, 40, 134, 2, C_GOLD);
        cv_text_c(hud, &FONT_REG, 122, 130, 48, "★ 재능 각성", C_GOLD);
        cv_text_c(hud, &FONT_REG, 122, 130, 66, S.ours.roster[S.awake_pi].name, C_WHITE);
        cv_text_c(hud, &FONT_COND, 122, 130, 82, S.awake_txt, C_GREEN);
    }
    if (S.mode == MODE_HUB || S.mode == MODE_TRAIN || S.mode == MODE_TRESULT || S.mode == MODE_ANALYSIS || S.mode == MODE_TALKPICK) {
        char b[48];
        snprintf(b, sizeof(b), "훈련 캠프 %d주차", S.week);
        cv_sash(hud, 0, 4, text_w(&FONT_REG, b) + 10, 16, C_T0, C_T0);
        cv_text(hud, &FONT_REG, 6, 6, b, cv_ink(S.ours.rgb), 0);
        if (S.mode == MODE_TRAIN) {
            cv_rect(hud, 0, 22, text_w(&FONT_REG, TR_NAME[S.tr_menu]) + 12, 16, C_T0D);
            cv_text(hud, &FONT_REG, 6, 24, TR_NAME[S.tr_menu], C_WHITE, 0);
        }
    }
}
