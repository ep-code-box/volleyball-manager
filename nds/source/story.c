// 스토리 모드
//  타이틀 → 대사 장면(story/ep1.txt 를 mkstory.py 로 바꾼 명령을 차례로 실행)
//  → 주간 허브(훈련 · 면담 · 상대 분석 · 다음 주) → 경기 → 결과에 따라 갈라지는 장면
// 위 화면: 대사 무대 또는 관리 상황판 / 아래 화면: 대사 창·선택지·메뉴
#include <nds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "story.h"
#include "logo_data.h"
#include "story_data.h"
#include "sprite_data.h"
#include "portrait_data.h"
#include "bg_data.h"
#include "view.h"
#include "ui.h"

enum { MODE_TITLE, MODE_SCENE, MODE_HUB, MODE_TRAIN, MODE_TRESULT, MODE_TALKPICK, MODE_ANALYSIS, MODE_MATCH, MODE_FREE, MODE_PROFILE, MODE_INDIV_WHO, MODE_INDIV_WHAT, MODE_EVENT };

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
    uint32_t flags;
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
    struct { uint8_t spk; char text[100]; } hist[12];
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
    uint16_t known[MAX_ROSTER];
    // 훈련
    int tr_menu, tr_int;
    char tr_lines[10][64];
    int ntr;
    // 상대 분석
    char an_new[96];
    // 타이틀
    int title_sel;
    char toast[64];
    int toast_t;
} S;
static bool dirty = true;
static void profile_stage(void);
static void open_profile(int i);
static void indiv_focus(int i);
static void do_indiv(void);
static void roll_event(void);
static void event_stage(void);
static void apply_event(int k);

bool story_take_dirty(void) {
    bool d = dirty || S.toast_t > 0 || S.fx_t > 0;
    dirty = false;
    return d;
}
bool story_match_mode(void) { return S.mode == MODE_MATCH || S.mode == MODE_FREE; }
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
        if (e->kind == 3) { S.flags |= 1u << e->attr; continue; }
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
    S.hist[S.nhist].spk = (uint8_t)spk;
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
        case SO_IF: S.pc = (S.flags & (1u << o->a)) ? o->c : S.pc + 1; break;
        case SO_DO: apply_effects(o->d, o->a); S.pc++; break;
        case SO_HUB:
            S.weeks = o->a; S.week = 1; S.hub_target = o->c; S.pc++;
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
static void management_stage(int pi) {
    view_stage_bg(BG_GYM);
    view_stage_hide(-1);
    int pc=portrait_for_name(S.ours.roster[pi].name);
    if (pc >= 0) view_stage_portrait_rect(0,PORTRAIT_OF[pc][PE_NEUTRAL],true,8,30,72,88);
}

static void hub_stage(void) {
    management_stage(S.row_sel);
    dirty = true;
}

static void enter_hub(void) {
    if (S.week > S.weeks) { scene_at(S.hub_target); return; }
    S.mode = MODE_HUB;
    S.hub_row_on = true;
    S.text = 0;
    S.choice_on = false;
    stage_enter(BG_GYM);
    hub_stage();
    dirty = true;
}

static void train_stage(void) {
    management_stage(S.row_sel);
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
    S.trained = S.talked = S.analyzed = false;
    S.hub_sel = 0;
    enter_hub();
}

static int talk_avail(int *chr_out, int *op_out, int max) {
    int n = 0;
    for (int k = 0; k < STORY_NTALKS && n < max; k++) {
        const STalk *t = &STORY_TALKS[k];
        if (t->n == S.talk_seen[t->chr] + 1) { chr_out[n] = t->chr; op_out[n] = t->op; n++; }
    }
    return n;
}

static void do_analysis(void) {
    int cand_pi[64], cand_h[64], nc = 0;
    for (int i = 0; i < S.opp.n; i++)
        for (int h = 0; h < H_COUNT; h++)
            if ((S.opp.roster[i].habits & (1u << h)) && !(S.known[i] & (1u << h)) && nc < 64) { cand_pi[nc] = i; cand_h[nc] = h; nc++; }
    S.an_new[0] = 0;
    int reveal = (S.flags & (1u << SFLAG_2)) ? 2 : 1;   // 분석가: 한 주에 두 개
    for (int r = 0; r < reveal && nc > 0; r++) {
        int k = randi_range(0, nc - 1);
        S.known[cand_pi[k]] |= 1u << cand_h[k];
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
static void start_match(int opp) {
    if (opp != S.opp_id) { build_story_opp(&S.opp, opp); S.opp_id = opp; memset(S.known, 0, sizeof(S.known)); }
    static Team a;
    a = S.ours;
    for (int i = 0; i < a.n; i++) a.roster[i].energy = 100 - a.roster[i].fatigue;
    for (int i = 0; i < MAX_ROSTER; i++) a.coach.known[i] = S.known[i];
    view_init_teams(&a, &S.opp, randi_range(1, 1 << 30));
    pal_init(BG_PALETTE, a.rgb, S.opp.rgb);
    pal_init(BG_PALETTE_SUB, a.rgb, S.opp.rgb);
    S.mode = MODE_MATCH;
    char b[96];
    int k = 0;
    for (int i = 0; i < MAX_ROSTER; i++) for (int h = 0; h < H_COUNT; h++) if (S.known[i] & (1u << h)) k++;
    snprintf(b, sizeof(b), "분석해 둔 상대 버릇 %d개 — 작전판·선수 카드에서 빨간 글씨", k);
    ui_log(b);
}

void story_match_done(void) {
    bool win = M.winner == 0;
    S.mode = MODE_SCENE;
    stage_enter(BG_COURT);
    scene_at(win ? S.win_target : S.lose_target);
}

// ─────────────────────────────── 타이틀
static void title_stage(void) {
    stage_enter(BG_TITLE);   // 키 비주얼 한 장 (선수 스프라이트는 세우지 않는다)
    view_stage_hide(-1);
}

static void go_title(void) {
    build_story_team(&S.ours);
    build_story_opp(&S.opp, OPP_HANBIT);
    S.opp_id = OPP_HANBIT;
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
    int keep = S.title_sel;
    memset(&S, 0, sizeof(S));
    S.title_sel = keep;
    build_story_team(&S.ours);
    build_story_opp(&S.opp, OPP_HANBIT);
    S.opp_id = OPP_HANBIT;
    for (int i = 0; i < STAGE_MAX; i++) S.slot_chr[i] = -1;
    stage_enter(BG_BLACK);
    scene_at(STORY_START);
}

static void start_free(void) {
    view_init(randi_range(1, 1 << 30));
    pal_init(BG_PALETTE, M.teams[0].rgb, M.teams[1].rgb);
    pal_init(BG_PALETTE_SUB, M.teams[0].rgb, M.teams[1].rgb);
    S.mode = MODE_FREE;
}

// ─────────────────────────────── 입력
static bool hit(int tx, int ty, int x, int y, int w, int h) { return tx >= x && tx < x + w && ty >= y && ty < y + h; }

// 아래 화면 버튼 막대 (허브·훈련 공용)
#define BAR_Y 166
#define BAR_H 24
static int bar_x(int i, int n) { return 2 + i * (252 / n); }
static int bar_w(int n) { return 252 / n - 3; }

#define OPT_Y(i) (20 + (i) * 30)
#define TALK_Y(i) (18 + (i) * 27)

void story_update(uint32_t down, uint32_t held, int tx, int ty, bool touched, float dt) {
    if (S.toast_t > 0 && --S.toast_t == 0) dirty = true;
    if (S.fx_t > 0 && --S.fx_t == 0) { S.fx[0] = 0; dirty = true; }
    if (down || touched) dirty = true;
    if (S.mode == MODE_SCENE && S.text && S.shown < S.text_len) {
        float sp = (held & KEY_B) ? 160.0f : 38.0f;
        S.shown = minf(S.text_len, S.shown + dt * sp);
        tags_update(false);
    }
    switch (S.mode) {
    case MODE_FREE:
        if ((held & KEY_L) && (down & KEY_START)) go_title();   // 자유 경기에서 타이틀로
        return;
    case MODE_MATCH:
        return;
    case MODE_TITLE:
        if (down & (KEY_UP | KEY_DOWN)) S.title_sel ^= 1;
        if (down & KEY_A) { if (S.title_sel == 0) start_story(); else start_free(); return; }
        if (touched) {
            if (hit(tx, ty, 16, 70, 224, 40)) { S.title_sel = 0; start_story(); }
            else if (hit(tx, ty, 16, 118, 224, 40)) { S.title_sel = 1; start_free(); }
        }
        return;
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
        if (down & KEY_LEFT) { if (!S.hub_row_on) S.hub_sel = (S.hub_sel + 4) % 5; S.hub_row_on = false; }
        if (down & KEY_RIGHT) { if (!S.hub_row_on) S.hub_sel = (S.hub_sel + 1) % 5; S.hub_row_on = false; }
        if (down & (KEY_UP | KEY_DOWN)) {
            S.hub_row_on = true;
            S.row_sel = (S.row_sel + 7 + ((down & KEY_DOWN) ? 1 : -1)) % 7;
            hub_stage();
        }
        if (down & KEY_B) S.hub_row_on = !S.hub_row_on;
        if ((down & (KEY_Y | KEY_X)) || ((down & KEY_A) && S.hub_row_on)) { open_profile(S.row_sel); return; }
        if (down & KEY_A) pick = S.hub_sel;
        if (touched && ty >= 29 && ty < 29 + 7 * 18) { S.row_sel=(ty-29)/18; S.hub_row_on=true; open_profile(S.row_sel); return; }
        if (touched && ty >= BAR_Y)
            for (int i = 0; i < 5; i++) if (hit(tx, ty, bar_x(i, 5), BAR_Y, bar_w(5), BAR_H)) { S.hub_row_on=false; pick = S.hub_sel = i; }
        if (pick == 0) {
            if (S.trained) toast("이번 주 훈련은 끝났다");
            else { S.mode = MODE_TRAIN; S.tr_menu = 0; S.tr_int = 1; train_stage(); }
        } else if (pick == 1) {
            if (S.indiv_done) toast("개별 지도는 한 주에 한 번");
            else { S.mode = MODE_INDIV_WHO; indiv_focus(S.row_sel); }
        } else if (pick == 2) {
            int c[8], o[8];
            if (S.talked) toast("면담은 한 주에 한 번");
            else if (!talk_avail(c, o, 8)) toast("지금 할 면담이 없다");
            else { S.mode = MODE_TALKPICK; S.choice_sel = 0; }
        } else if (pick == 3) {
            if (S.analyzed) { S.an_new[0] = 0; S.mode = MODE_ANALYSIS; }
            else do_analysis();
        } else if (pick == 4) next_week();
        return;
    }
    case MODE_PROFILE: {
        int n = 7, d = 0;
        if (down & (KEY_LEFT | KEY_L)) d = -1;
        if (down & (KEY_RIGHT | KEY_R)) d = 1;
        bool close = down & (KEY_B | KEY_A);
        if (touched) {
            if (hit(tx, ty, bar_x(0, 3), BAR_Y, bar_w(3), BAR_H)) d = -1;
            else if (hit(tx, ty, bar_x(1, 3), BAR_Y, bar_w(3), BAR_H)) d = 1;
            else if (hit(tx, ty, bar_x(2, 3), BAR_Y, bar_w(3), BAR_H)) close = true;
        }
        if (d) { S.prof_i = (S.prof_i + n + d) % n; profile_stage(); }
        else if (close) { S.row_sel=S.prof_i; S.hub_row_on=true; S.mode = MODE_HUB; hub_stage(); }
        return;
    }
    case MODE_INDIV_WHO: {
        int old = S.ind_pi;
        if (down & KEY_UP) indiv_focus((S.ind_pi + 6) % 7);
        if (down & KEY_DOWN) indiv_focus((S.ind_pi + 1) % 7);
        bool go = down & KEY_A, back = down & KEY_B;
        if (touched) {
            if (ty >= 19 && ty < 19 + 7 * 18) { indiv_focus((ty - 19) / 18); if (old == S.ind_pi) go = true; }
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
    if (!lit) glass(c, x + 2, y + 2, w - 4, h - 4, 2);
    cv_button(c, x, y, w, h, lit ? C_GOLD : 0);
    // 글꼴 규칙: 넓은 선택지 버튼(150px 이상)은 보통 글씨, 아래 막대 버튼은 모두 좁은 글씨 — 한 줄 안에서 글씨가 섞이지 않게
    const Font *f = w >= 150 && text_w(&FONT_REG, label) <= w - 12 ? &FONT_REG : &FONT_COND;
    if (btn_font) f = btn_font;
    cv_text_c(c, f, x, w, y + (h - 12) / 2, label, lit ? C_BLACK : (done ? C_DIM : C_WHITE));
}

static void bar(Canvas *c, int x, int y, int w, float v, uint8_t col) {   // v: 0~1
    cv_rect(c, x, y, w, 4, C_ROW);
    cv_rect(c, x, y, (int)(w * clampf(v, 0, 1)), 4, col);
}

static void header(Canvas *c, const char *s) {
    glass(c, 0, 0, 256, 15, 2);
    cv_rect(c, 0, 15, 256, 1, C_GOLD_D);
    cv_text(c, &FONT_COND, 4, 2, s, C_GOLD, 248);
}

// 위 화면 대사 창 (HUD 레이어): 얼굴 컷 아래, 이름표 + 3줄
static void draw_dialog_top(Canvas *c) {
    const int Y = 136;
    if (S.fx[0]) {
        cv_rect(c, 4, Y - 16, 248, 13, C_HUD);
        cv_text(c, &FONT_COND, 8, Y - 15, S.fx, C_GREEN, 240);
    }
    cv_rect(c, 3, Y, 250, 54, C_PANEL);
    cv_frame(c, 3, Y, 250, 54, C_BTN_LINE);
    cv_rect(c, 3, Y, 250, 2, C_GOLD_D);
    const char *txt = S.choice_on ? S.choice_prompt : S.text;
    if (!S.choice_on && S.spk != 255 && S.text) {
        const char *nm = chr_name(S.spk);
        int w = text_w(&FONT_REG, nm) + 14;
        cv_rect(c, 8, Y - 8, w, 15, chr_color(S.spk));
        cv_frame(c, 8, Y - 8, w, 15, C_BLACK);
        cv_text(c, &FONT_REG, 15, Y - 7, nm, C_WHITE, 0);
    }
    if (!txt || !txt[0]) return;
    static char buf[256];
    int bytes = S.choice_on ? (int)strlen(txt) : u8_bytes(txt, (int)S.shown);
    if (bytes > 255) bytes = 255;
    memcpy(buf, txt, bytes);
    buf[bytes] = 0;
    cv_text_wrap(c, &FONT_REG, 10, Y + 5, 236, 16, 3, buf, S.spk == 255 || S.choice_on ? C_GOLD : C_WHITE);
    if (!S.choice_on && S.shown >= S.text_len) cv_text(c, &FONT_REG, 238, Y + 36, "▼", C_GOLD, 0);
}

// 아래 화면: 지난 대사 (선택지가 있으면 그 밑에)
static void draw_history(Canvas *c, int y0, int y1) {
    int lines = (y1 - y0) / 14;
    int n = S.nhist < lines ? S.nhist : lines;
    for (int i = 0; i < n; i++) {
        int k = S.nhist - n + i;
        int y = y0 + (lines - n + i) * 14;
        char b[140];
        if (S.hist[k].spk == 255) snprintf(b, sizeof(b), "· %s", S.hist[k].text);
        else snprintf(b, sizeof(b), "%s  %s", chr_name(S.hist[k].spk), S.hist[k].text);
        cv_text(c, &FONT_COND, 6, y, b, i == n - 1 ? C_WHITE : C_DIM, 244);
    }
}

static void draw_scene(Canvas *c) {
    header(c, S.in_talk ? "면담" : "스토리");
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
    cv_rect(c, 122, 6, 130, 130, C_HUD);
    cv_frame(c, 122, 6, 130, 130, C_BTN_LINE);
    cv_rect(c, 122, 6, 130, 2, C_GOLD_D);
    snprintf(b, sizeof(b), "#%d", p->num);
    cv_text(c, &FONT_COND, 128, 12, b, C_GOLD, 0);
    cv_text(c, &FONT_REG, 128, 25, p->name, C_WHITE, 120);
    static const char *const POS_L[5] = {"세터", "아웃사이드 히터", "미들 블로커", "아포짓", "리베로"};
    cv_text(c, &FONT_COND, 128, 43, POS_L[p->pos], C_DIM, 120);
    snprintf(b, sizeof(b), "%dcm · %d세%s", p->height, p->age, p->lefty ? " · 왼손" : "");
    cv_text(c, &FONT_COND, 128, 56, b, C_DIM, 120);
    if (p->tag[0]) {
        int tw = text_w(&FONT_COND, p->tag) + 8;
        cv_rect(c, 128, 71, tw, 13, C_T0D);
        cv_text(c, &FONT_COND, 132, 72, p->tag, C_WHITE, 0);
    }
    cv_text(c, &FONT_COND, 128, 90, "종합", C_DIM, 0);
    snprintf(b, sizeof(b), "%d", player_ovr(p));
    cv_text_big(c, &FONT_REG, 160, 84, b, C_GOLD, C_BLACK, 2);
    cv_text(c, &FONT_COND, 128, 108, "자신감", C_DIM, 0);
    bar(c, 160, 113, 86, (p->confidence + 1) / 2, p->confidence < -0.15f ? C_RED : C_GREEN);
    cv_text(c, &FONT_COND, 128, 120, "피로", C_DIM, 0);
    bar(c, 160, 125, 86, p->fatigue / 60.0f, p->fatigue > 40 ? C_RED : C_GOLD_D);
    // 아래 띠: 서브·습관·각성한 재능
    cv_rect(c, 4, 142, 248, 46, C_HUD);
    cv_frame(c, 4, 142, 248, 46, C_BTN_LINE);
    cv_rect(c, 4, 142, 248, 2, C_GOLD_D);
    snprintf(b, sizeof(b), "서브 %s  ·  종합 %d", serve_name(p->serve_style), player_ovr(p));
    cv_text(c, &FONT_COND, 9, 147, b, C_WHITE, 238);
    int x = 9, nh = 0;
    for (int hb = 0; hb < H_COUNT; hb++) {
        if (!(p->habits >> hb & 1)) continue;
        int tw = text_w(&FONT_COND, HABITS[hb].name) + 6;
        if (x + tw > 248) break;
        cv_rect(c, x, 160, tw, 12, C_BTN);
        cv_text(c, &FONT_COND, x + 3, 161, HABITS[hb].name, C_WHITE, 0);
        x += tw + 3;
        nh++;
    }
    if (!nh) cv_text(c, &FONT_COND, 9, 161, "알려진 습관 없음", C_DIM, 0);
    int n = 0, len = 0;
    char aw[96] = "";
    for (int i = 0; i < A_COUNT; i++)
        if ((p->awakened >> i) & 1 && n < 4) { len += snprintf(aw + len, sizeof(aw) - len, "%s%s", n ? ", " : "", ATTR_NAME[i]); n++; }
    snprintf(b, sizeof(b), n ? "각성한 재능: %s" : "아직 드러나지 않은 재능이 있을지도…", aw);
    cv_text(c, &FONT_COND, 9, 175, b, n ? C_GOLD : C_DIM, 238);
}
static void draw_profile(Canvas *c) {
    const Player *p = &S.ours.roster[S.prof_i];
    char b[96];
    snprintf(b, sizeof(b), "%s · 능력치 (%d/%d)", p->name, S.prof_i + 1, 7);
    header(c, b);
    glass(c, 3, 18, 125, 122, 1);
    glass(c, 129, 18, 124, 122, 1);
    for (int i = 0; i < A_COUNT; i++) {
        int x = 6 + (i / 8) * 126, y = 20 + (i % 8) * 15;
        int v = p->a[i];
        bool awake = (p->awakened >> i) & 1, pot = (p->potential >> i) & 1;
        cv_text(c, &FONT_COND, x, y, ATTR_NAME[i], awake ? C_GOLD : C_DIM, 0);
        cv_rect(c, x + 42, y + 4, 52, 5, C_BTN);
        cv_rect(c, x + 42, y + 4, 52 * v / 100, 5, v >= 85 ? C_GOLD : (v >= 60 ? C_GREEN : C_T0));
        snprintf(b, sizeof(b), "%d", v);
        cv_text(c, &FONT_COND, x + 98, y, b, C_WHITE, 0);
        if (pot && !awake) cv_text(c, &FONT_COND, x + 112, y, "?", C_GOLD_D, 0);
    }
    int x = 6;
    for (int hb = 0; hb < H_COUNT; hb++) {
        if (!(p->habits >> hb & 1)) continue;
        snprintf(b, sizeof(b), "습관 %s", HABITS[hb].name);
        int tw = text_w(&FONT_COND, b) + 6;
        if (x + tw > 250) break;
        cv_rect(c, x, 143, tw, 13, C_BTN);
        cv_text(c, &FONT_COND, x + 3, 144, b, C_WHITE, 0);
        x += tw + 3;
    }
    cv_text(c, &FONT_COND, 6, 128 + 28, p->habits ? "" : "알려진 습관 없음", C_DIM, 0);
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
static void draw_indiv_who(Canvas *c) {
    header(c, "개별 지도 — 누구를 가르칠까?  (한 주에 한 명)");
    for (int i = 0; i < 7; i++) {
        const Player *p = &S.ours.roster[i];
        int y = 31 + i * 18 - 12;
        char b[64];
        if (i == S.ind_pi) cv_rect(c, 2, y - 2, 252, 17, C_GOLD); else glass(c, 2, y - 2, 252, 17, i & 1 ? 2 : 1);
        uint8_t col = i == S.ind_pi ? C_BLACK : C_WHITE;
        cv_text(c, &FONT_REG, 6, y, p->name, col, 56);
        static const char *const PS[5] = {"세터", "OH", "MB", "OP", "리베로"};
        cv_text(c, &FONT_COND, 62, y + 1, PS[p->pos], i == S.ind_pi ? C_BLACK : C_DIM, 32);
        snprintf(b, sizeof(b), "%d", player_ovr(p));
        cv_text(c, &FONT_REG, 98, y, b, i == S.ind_pi ? C_BLACK : C_GOLD, 0);
        bar(c, 130, y + 5, 58, (p->confidence + 1) / 2, p->confidence < -0.15f ? C_RED : C_GREEN);
        bar(c, 192, y + 5, 22, p->fatigue / 80.0f, p->fatigue > 40 ? C_RED : C_GOLD_D);
        cv_frame(c,218,y-1,32,15,C_BTN_LINE);
        cv_text(c,&FONT_COND,221,y+1,"보기",C_GOLD,0);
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
        if (sel) cv_rect(c, 4, y, 248, 27, C_GOLD); else glass(c, 4, y, 248, 27, k & 1 ? 2 : 1);
        uint8_t col = sel ? C_BLACK : C_WHITE;
        cv_text(c, &FONT_REG, 10, y + 7, ATTR_NAME[at], col, 70);
        cv_rect(c, 84, y + 11, 100, 5, sel ? C_GOLD_D : C_BTN);
        cv_rect(c, 84, y + 11, p->a[at], 5, sel ? C_BLACK : (p->a[at] >= 85 ? C_GOLD : C_GREEN));
        snprintf(b, sizeof(b), "%d", p->a[at]);
        cv_text(c, &FONT_REG, 190, y + 7, b, col, 0);
        if ((p->potential >> at) & 1 && !((p->awakened >> at) & 1)) cv_text(c, &FONT_COND, 214, y + 8, "재능?", sel ? C_BLACK : C_GOLD_D, 0);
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
    for (int i = 0; i < 7; i++) if (S.ours.roster[i].fatigue > 40 && (tired < 0 || S.ours.roster[i].fatigue > S.ours.roster[tired].fatigue)) tired = i;
    float r = randf();
    if (tired >= 0 && r < 0.4f) { S.ev_kind = EV_INJURY; S.ev_pi = tired; }
    else if (r < 0.6f) { S.ev_kind = EV_SCRIMMAGE; S.ev_pi = 0; }
    else if (r < 0.8f) { S.ev_kind = EV_LATE; S.ev_pi = rand() % 7; }
    else {
        S.ev_kind = EV_COMBO; S.ev_pi = 0;   // 세터(노은비) + 공격수
        S.ev_pi2 = 1 + rand() % 3;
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
        if (k == 0) { for (int i = 0; i < 7; i++) { Player *x = &S.ours.roster[i]; x->a[A_IQ] = (uint8_t)mini(95, x->a[A_IQ] + 1); x->fatigue = (int8_t)mini(80, x->fatigue + 6); }
                      snprintf(S.ev_res, sizeof(S.ev_res), "실전 감각 ▲ 전원 판단 +1, 피로 +6"); }
        else { for (int i = 0; i < 7; i++) S.ours.roster[i].fatigue = (int8_t)maxi(0, S.ours.roster[i].fatigue - 5);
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
    glass(c, 4, 20, 248, 64, 2);
    event_text(b, sizeof(b));
    cv_text_wrap(c, &FONT_REG, 10, 25, 236, 15, 4, b, C_WHITE);
    if (S.ev_res[0]) {
        glass(c, 4, 92, 248, 30, 1);
        cv_rect(c, 4, 92, 3, 30, C_GOLD);
        cv_text_wrap(c, &FONT_COND, 12, 96, 236, 12, 2, S.ev_res, C_GOLD);
        button(c, bar_x(0, 1), BAR_Y, bar_w(1), BAR_H, "확인 (A)", true, false);
        return;
    }
    btn_font = row_font(EV_OPT[S.ev_kind], 2, 244);
    for (int k = 0; k < 2; k++) button(c, 6, 96 + k * 32, 244, 28, EV_OPT[S.ev_kind][k], k == S.ev_sel, false);
    btn_font = NULL;
}

static void draw_hub(Canvas *c) {
    char b[96];
    snprintf(b, sizeof(b), "훈련 캠프 %d/%d주  ·  첫 경기 %s까지 %d주", S.week, S.weeks, S.opp.name, S.weeks - S.week + 1);
    header(c, b);
    cv_text(c, &FONT_COND, 6, 18, "선수", C_DIM, 0);
    cv_text(c, &FONT_COND, 96, 18, "능력", C_DIM, 0);
    cv_text(c, &FONT_COND, 130, 18, "자신감", C_DIM, 0);
    cv_text(c, &FONT_COND, 190, 18, "피로", C_DIM, 0);
    cv_text(c, &FONT_COND, 222, 18, "상세", C_GOLD_D, 0);
    for (int i = 0; i < 7; i++) {
        const Player *p = &S.ours.roster[i];
        int y = 31 + i * 18;
        if (i & 1) glass(c, 2, y - 2, 252, 17, 1);
        else glass(c, 2, y - 2, 252, 17, 2);
        if (i == S.row_sel && S.hub_row_on) cv_frame(c, 2, y - 2, 252, 17, C_GOLD);
        cv_text(c, &FONT_REG, 6, y, p->name, C_WHITE, 56);
        static const char *const POS_S[5] = {"세터", "OH", "MB", "OP", "리베로"};
        cv_text(c, &FONT_COND, 62, y + 1, POS_S[p->pos], C_DIM, 32);
        snprintf(b, sizeof(b), "%d", player_ovr(p));
        cv_text(c, &FONT_REG, 98, y, b, C_GOLD, 0);
        bar(c, 130, y + 5, 58, (p->confidence + 1) / 2, p->confidence < -0.15f ? C_RED : C_GREEN);
        bar(c, 192, y + 5, 22, p->fatigue / 80.0f, p->fatigue > 40 ? C_RED : C_GOLD_D);
        cv_frame(c,218,y-1,32,15,C_BTN_LINE);
        cv_text(c,&FONT_COND,221,y+1,"보기",C_GOLD,0);
    }
    cv_text(c,&FONT_COND,6,156,S.hub_row_on?"A 능력치 보기 · 좌우 메뉴":"A 메뉴 실행 · 상하 선수",C_GOLD,244);
    const char *L[5] = {S.trained ? "훈련 완료" : "팀 훈련", S.indiv_done ? "지도 완료" : "개별 지도", S.talked ? "면담 완료" : "면담",
                        S.analyzed ? "분석 완료" : "상대 분석", S.week >= S.weeks ? "경기로" : "다음 주"};
    bool done[5] = {S.trained, S.indiv_done, S.talked, S.analyzed, false};
    for (int i = 0; i < 5; i++) button(c, bar_x(i, 5), BAR_Y, bar_w(5), BAR_H, L[i], !S.hub_row_on && i == S.hub_sel, done[i]);
}

static void draw_train(Canvas *c) {
    header(c, "이번 주 훈련  (▲▼ 메뉴 · ◀▶ 강도 · A 시작)");
    for (int i = 0; i < NTRAIN; i++) {
        int y = 18 + i * 18;
        bool sel = i == S.tr_menu;
        if (sel) cv_rect(c, 4, y, 248, 17, C_GOLD); else glass(c, 4, y, 248, 17, i & 1 ? 2 : 1);
        cv_text(c, &FONT_REG, 10, y + 2, TR_NAME[i], sel ? C_BLACK : C_WHITE, 0);
        char b[64];
        if (TR_ATTR[i][0] >= 0) snprintf(b, sizeof(b), "%s · %s", ATTR_NAME[TR_ATTR[i][0]], ATTR_NAME[TR_ATTR[i][1]]);
        else snprintf(b, sizeof(b), "피로 -25 · 자신감 ▲");
        cv_text(c, &FONT_COND, 110, y + 3, b, sel ? C_BLACK : C_DIM, 0);
    }
    cv_text(c, &FONT_COND, 8, 149, "강도", C_DIM, 0);
    for (int i = 0; i < 3; i++) {
        bool sel = i == S.tr_int;
        cv_rect(c, 72 + i * 60, 147, 56, 16, sel ? C_T0 : C_BTN);
        cv_text_c(c, &FONT_COND, 72 + i * 60, 56, 149, INT_NAME[i], C_WHITE);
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
            if (S.known[i] & (1u << h)) {
                snprintf(b, sizeof(b), "%s · %s", S.opp.roster[i].name, HABITS[h].name);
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

static void draw_title_sub(Canvas *c) {
    header(c, "SPIKE MANAGER  ·  여자배구 감독 시뮬레이션");
    button(c, 16, 70, 224, 40, "스토리 모드 — 1화 다시, 코트로", S.title_sel == 0, false);
    button(c, 16, 118, 224, 40, "자유 경기 — 핑크스톰 vs 그린웨이브", S.title_sel == 1, false);
    cv_text_c(c, &FONT_COND, 0, 256, 26, "▲▼ 고르기 · A 시작 · 터치", C_DIM);
    cv_text_c(c, &FONT_COND, 0, 256, 172, "자유 경기 중 L+START: 타이틀로", C_DIM);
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
    case MODE_TRESULT: draw_tresult(c); break;
    case MODE_ANALYSIS: draw_analysis(c); break;
    case MODE_TALKPICK: draw_talkpick(c); break;
    }
    if (S.toast_t > 0) {
        int tw = text_w(&FONT_COND, S.toast) + 12;
        cv_rect(c, 128 - tw / 2, 146, tw, 15, C_RED);
        cv_text_c(c, &FONT_COND, 0, 256, 148, S.toast, C_WHITE);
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
    const Player *p=&S.ours.roster[S.row_sel];
    cv_clear(c,C_HUD);
    // 작은 초상은 아래 배경 층에 있다. 이 부분만 투명하게 비워 둔다.
    if (portrait_for_name(p->name)>=0) cv_rect(c,8,30,72,88,C_CLEAR);
    cv_rect(c,0,0,256,23,C_BTN);
    cv_rect(c,0,22,256,1,C_GOLD_D);
    snprintf(b,sizeof(b),"훈련 캠프 %d/%d주",S.week,S.weeks);
    cv_text(c,&FONT_COND,6,6,b,C_GOLD,140);
    snprintf(b,sizeof(b),"경기까지 %d주",maxi(0,S.weeks-S.week+1));
    cv_text(c,&FONT_COND,163,6,b,C_DIM,90);
    cv_text(c,&FONT_REG,8,124,p->name,C_WHITE,76);
    snprintf(b,sizeof(b),"#%d · %s",p->num,p->pos==POS_S?"세터":p->pos==POS_L?"리베로":p->pos==POS_MB?"미들":"공격수");
    cv_text(c,&FONT_COND,8,138,b,C_DIM,76);
    if (S.mode==MODE_TRAIN) {
        cv_text(c,&FONT_REG,89,32,TR_NAME[S.tr_menu],C_GOLD,161);
        cv_text(c,&FONT_COND,89,55,"팀 전체 · 성장 대상",C_DIM,160);
        if (S.tr_menu==6) {
            cv_text(c,&FONT_REG,89,75,"피로 -25",C_GREEN,160);
            cv_text(c,&FONT_COND,89,96,"자신감 조금 상승",C_WHITE,160);
            cv_text(c,&FONT_COND,89,123,"성장 대신 회복",C_GOLD,160);
        } else {
            snprintf(b,sizeof(b),"%s · %s",ATTR_NAME[TR_ATTR[S.tr_menu][0]],ATTR_NAME[TR_ATTR[S.tr_menu][1]]);
            cv_text(c,&FONT_COND,89,75,b,C_WHITE,160);
            snprintf(b,sizeof(b),"강도 %s",INT_NAME[S.tr_int]);
            cv_text(c,&FONT_REG,89,98,b,C_GOLD,160);
            cv_text(c,&FONT_COND,89,121,"성과는 확률 · 피로 누적",C_DIM,160);
        }
    } else {
        snprintf(b,sizeof(b),"다음 상대 · %s",S.opp.name);
        cv_text(c,&FONT_COND,89,31,b,C_WHITE,162);
        cv_text(c,&FONT_COND,89,51,"역할 평균",C_DIM,65);
        cv_text(c,&FONT_COND,161,51,"우리",C_GOLD,0);
        cv_text(c,&FONT_COND,216,51,"상대",C_DIM,0);
        const char *label[3]={"공격","리시브","블로킹"};
        for(int i=0;i<3;i++) {
            int y=72+i*24;
            cv_text(c,&FONT_COND,89,y,label[i],C_WHITE,65);
            snprintf(b,sizeof(b),"%d",team_metric(&S.ours,i));
            cv_text(c,&FONT_REG,163,y,b,C_GOLD,0);
            snprintf(b,sizeof(b),"%d",team_metric(&S.opp,i));
            cv_text(c,&FONT_REG,219,y,b,C_WHITE,0);
        }
    }
    int fatigue=0,high=0;float confidence=0;
    for(int i=0;i<S.ours.n;i++) {
        fatigue+=S.ours.roster[i].fatigue;confidence+=S.ours.roster[i].confidence;
        if(S.ours.roster[i].fatigue>S.ours.roster[high].fatigue)high=i;
    }
    int n=maxi(1,S.ours.n);
    cv_rect(c,6,151,244,1,C_BTN_LINE);
    snprintf(b,sizeof(b),"평균 피로 %d · 자신감 %s",fatigue/n,confidence/n<-.15f?"낮음":confidence/n>.15f?"높음":"보통");
    cv_text(c,&FONT_COND,8,154,b,C_WHITE,240);
    if(S.ours.roster[high].fatigue>40) {
        snprintf(b,sizeof(b),"피로 주의 %s %d",S.ours.roster[high].name,S.ours.roster[high].fatigue);
        cv_text(c,&FONT_COND,8,166,b,C_RED,240);
    } else cv_text(c,&FONT_COND,8,166,"피로 높은 선수 없음",C_DIM,240);
    snprintf(b,sizeof(b),"훈련 %s · 면담 %s · 분석 %s",S.trained?"완료":"미완",S.talked?"완료":"미완",S.analyzed?"완료":"미완");
    cv_text(c,&FONT_COND,8,178,b,C_GOLD,240);
}

void story_draw_top(Canvas *hud) {
    if (S.mode==MODE_HUB || S.mode==MODE_TRAIN || S.mode==MODE_ANALYSIS || S.mode==MODE_TALKPICK) { draw_management_top(hud); return; }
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
        cv_rect(hud, 0, 62, 256, 2, C_GOLD);
        cv_rect(hud, 0, 124, 256, 2, C_GOLD);
        int w = text_w(&FONT_REG, t1) * 2;
        cv_text_big(hud, &FONT_REG, 128 - w / 2, 70, t1, C_GOLD, C_BLACK, 2);
        if (sep) cv_text_c(hud, &FONT_REG, 0, 256, 104, sep + 1, C_WHITE);
        return;
    }
    if (S.mode == MODE_PROFILE || S.mode == MODE_INDIV_WHO || S.mode == MODE_INDIV_WHAT) { draw_profile_top(hud); return; }
    if (S.mode == MODE_TRESULT && S.awake_pi >= 0) {
        cv_rect(hud, 122, 40, 130, 56, C_HUD);
        cv_frame(hud, 122, 40, 130, 56, C_GOLD);
        cv_text_c(hud, &FONT_REG, 122, 130, 48, "★ 재능 각성", C_GOLD);
        cv_text_c(hud, &FONT_REG, 122, 130, 66, S.ours.roster[S.awake_pi].name, C_WHITE);
        cv_text_c(hud, &FONT_COND, 122, 130, 82, S.awake_txt, C_GREEN);
    }
    if (S.mode == MODE_HUB || S.mode == MODE_TRAIN || S.mode == MODE_TRESULT || S.mode == MODE_ANALYSIS || S.mode == MODE_TALKPICK) {
        char b[48];
        snprintf(b, sizeof(b), "훈련 캠프 %d주차", S.week);
        cv_rect(hud, 0, 4, text_w(&FONT_REG, b) + 12, 16, C_HUD);
        cv_text(hud, &FONT_REG, 6, 6, b, C_GOLD, 0);
        if (S.mode == MODE_TRAIN) {
            cv_rect(hud, 0, 22, text_w(&FONT_REG, TR_NAME[S.tr_menu]) + 12, 16, C_T0D);
            cv_text(hud, &FONT_REG, 6, 24, TR_NAME[S.tr_menu], C_WHITE, 0);
        }
    }
}
