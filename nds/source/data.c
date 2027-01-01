// 난수, 선수 능력치 계산, 팀 데이터
// 선수는 실존 여자부 선수의 플레이 스타일 모티브만 빌린 가상 선수 (이름·외모 창작)
#include <math.h>
#include <string.h>
#include "common.h"

// ─────────────────────────────── 난수
static uint32_t rng_state = 0x12345678;

// 시드를 섞어서 넣는다: xorshift는 비슷한 시드(1000, 1001…)에서 첫 값들이 서로 닮고 작게 치우친다
void rng_seed(uint32_t s) {
    s += 0x9E3779B9u;
    s = (s ^ (s >> 16)) * 0x85EBCA6Bu;
    s = (s ^ (s >> 13)) * 0xC2B2AE35u;
    s ^= s >> 16;
    rng_state = s ? s : 0x9E3779B9u;
}

static uint32_t xs(void) {
    uint32_t x = rng_state;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    rng_state = x;
    return x;
}

float randf(void) { return (xs() >> 8) * (1.0f / 16777216.0f); }
float randf_range(float a, float b) { return a + (b - a) * randf(); }
int randi_range(int a, int b) { return a + (int)(xs() % (uint32_t)(b - a + 1)); }
float randfn(float mean, float dev) {
    float u1 = maxf(randf(), 1e-6f), u2 = randf();
    return mean + dev * sqrtf(-2.0f * logf(u1)) * cosf(6.2831853f * u2);
}

// ─────────────────────────────── 습관
const HabitInfo HABITS[H_COUNT] = {
    {"위기엔 크로스", "공격", "접전에서 강타를 크로스로", "수비가 크로스 코스를 미리 잡는다"},
    {"첫 공격은 직선", "공격", "랠리 첫 공격은 라인 강타", "라인 수비를 세워 둔다"},
    {"2인 블록엔 페인트", "공격", "블로커가 둘 붙으면 페인트", "전위 수비가 앞으로 나온다"},
    {"지치면 연타", "공격", "체력이 떨어지면 연타", "후위가 연타를 기다린다"},
    {"위기엔 에이스에게", "토스", "접전에서 최고 공격수에게", "에이스에게 블로커를 붙인다"},
    {"좋은 리시브엔 속공", "토스", "리시브가 정확하면 속공", "미들이 속공을 먼저 막는다"},
    {"잘 되는 쪽에 또", "토스", "방금 득점한 공격수에게 또", "그 공격수에게 블로커를 붙인다"},
    {"속공부터 뜬다", "블로킹", "속공에 먼저 반응한다", "속공 대신 날개로 흔든다"},
    {"강서브에 위축", "리시브", "스파이크 서브에 흔들린다", "스파이크 서브로 공략한다"},
    {"범실 뒤엔 넣는 서브", "서브", "범실 다음엔 약하게", "리시브가 편하게 받는다"},
    {"에이스 뒤 같은 곳", "서브", "에이스 다음엔 같은 선수", "그 리시버를 미리 대비"},
};

// ─────────────────────────────── 선수 계산
static const uint16_t TRAIT_OF_ATTR_BONUS[][3] = {
    // {특성, 능력치, 보너스}
    {TR_POWER_SERVE, A_SERVE_POWER, 8}, {TR_AIM_SERVE, A_SERVE_CTRL, 8}, {TR_WALL, A_BLOCK, 8},
    {TR_BLOCK_READ, A_READ, 10}, {TR_SOFT_TOUCH, A_TECHNIQUE, 10}, {TR_BLOCK_OUT, A_TECHNIQUE, 5},
    {TR_FAST_SET, A_SETTING, 4}, {TR_DIG_MASTER, A_DIG, 8}, {TR_RECV_MASTER, A_RECEIVE, 8},
};

float player_fatigue(const Player *p) { return 1.0f - (100.0f - p->energy) * 0.0025f; }

static bool is_physical(int a) {
    return a == A_SPIKE || a == A_JUMP || a == A_BLOCK || a == A_SERVE_POWER || a == A_DIG || a == A_SPEED;
}

float player_rating(const Player *p, int attr, float pressure) {
    float v = p->a[attr];
    float f = player_fatigue(p);
    v *= is_physical(attr) ? f : lerpf(1.0f, f, 0.4f);
    v += p->confidence * 5.0f + p->day;
    if (pressure > 0) {
        float c = (p->a[A_COMPOSURE] - 60.0f) * 0.12f * pressure;
        if (p->traits & TR_CLUTCH) c += 4.0f * pressure;
        if (p->traits & TR_CHOKE) c -= 5.0f * pressure;
        v += c;
    }
    for (unsigned i = 0; i < sizeof(TRAIT_OF_ATTR_BONUS) / sizeof(TRAIT_OF_ATTR_BONUS[0]); i++)
        if ((p->traits & TRAIT_OF_ATTR_BONUS[i][0]) && TRAIT_OF_ATTR_BONUS[i][1] == attr)
            v += TRAIT_OF_ATTR_BONUS[i][2];
    return v;
}

float player_noise(const Player *p) { return (100.0f - p->a[A_CONSISTENCY]) * 0.12f; }
float player_attack_reach(const Player *p) { return p->height + 55.0f + (30.0f + p->a[A_JUMP] * 0.35f) * player_fatigue(p); }
float player_block_reach(const Player *p) { return p->height + 50.0f + (25.0f + p->a[A_JUMP] * 0.3f) * player_fatigue(p); }

void player_spend(Player *p, float amount, float team_bonus) {
    float k = 1.3f - p->a[A_STAMINA] * 0.006f - team_bonus * 0.01f;
    if (p->traits & TR_IRON) k *= 0.75f;
    p->energy = maxf(0.0f, p->energy - amount * k);
}
void player_rest(Player *p, float amount) { p->energy = minf(100.0f, p->energy + amount); }
void player_add_conf(Player *p, float v) { p->confidence = clampf(p->confidence + v, -1.0f, 1.0f); }

int player_ovr(const Player *p) {
    static const uint8_t W[5][A_COUNT] = {
        // SP SC RC ST SK TC BL RD DG JP SPD STA IQ CMP CON FLT
        {0, 1, 0, 4, 0, 0, 1, 0, 1, 0, 0, 0, 2, 0, 0, 0},   // S
        {1, 0, 2, 0, 3, 1, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0},   // OH
        {0, 0, 0, 0, 2, 0, 3, 2, 0, 1, 0, 0, 0, 0, 0, 0},   // MB
        {1, 0, 0, 0, 4, 1, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0},   // OP
        {0, 0, 3, 0, 0, 0, 0, 0, 3, 0, 1, 0, 1, 0, 0, 0},   // L
    };
    float s = 0, tw = 0;
    for (int i = 0; i < A_COUNT; i++) { s += p->a[i] * W[p->pos][i]; tw += W[p->pos][i]; }
    return (int)(s / tw + 0.5f);
}

const char *serve_name(int style) {
    return style == SV_SPIKE ? "스파이크 서브" : (style == SV_JFLOAT ? "점프 플로터" : style == SV_UNDER ? "언더 서브" : "플로터 서브");
}
const char *pos_name(int pos) {
    static const char *N[] = {"세터", "아웃사이드 히터", "미들 블로커", "아포짓", "리베로"};
    return N[pos];
}

// ─────────────────────────────── 팀 데이터
// 능력치 순서: 서브파워 서브정확 리시브 토스 스파이크 테크닉 블로킹 리딩 디그 점프 스피드 체력 판단 클러치 안정성
static Player *mk(Team *t, const char *name, int num, int pos, int h, const uint8_t a[15], uint16_t traits) {
    Player *p = &t->roster[t->n++];
    memset(p, 0, sizeof(*p));
    p->name = name; p->num = num; p->pos = pos; p->height = h; p->age = 25; p->tag = "";
    memcpy(p->a, a, 15);
    p->traits = traits;
    p->a[A_FLOAT_MOVE] = (uint8_t)maxi(30, a[A_SERVE_CTRL] - 6);
    p->serve_style = (a[A_SERVE_POWER] >= 80 || (traits & TR_POWER_SERVE)) ? SV_SPIKE : (a[A_SERVE_POWER] >= 68 ? SV_JFLOAT : SV_FLOAT);
    p->routine = 2;
    p->cross = 0.6f;
    float z[Z_COUNT] = {0.3f, 0.35f, 0.25f, 0.0f, 0.1f};
    memcpy(p->zones, z, sizeof(z));
    float td[4] = {0.76f, 0.1f, 0.08f, 0.06f};
    if (traits & TR_SOFT_TOUCH) { td[0] = 0.54f; td[1] = 0.2f; td[2] = 0.2f; }
    if (traits & TR_BLOCK_OUT) td[3] = 0.16f;
    if (pos == POS_MB) { td[0] = 0.85f; td[1] = 0.05f; td[2] = 0.08f; td[3] = 0.02f; }
    memcpy(p->tend, td, sizeof(td));
    p->energy = 100;
    // 외모 기본값: 이름으로 정해지는 헤어스타일·머리색·피부톤
    uint32_t hs = 2166136261u;
    for (const char *c = name; *c; c++) hs = (hs ^ (uint8_t)*c) * 16777619u;
    p->hair_style = hs % HAIR_STYLES;
    static const uint8_t HAIR[5][3] = {{0x1c, 0x14, 0x12}, {0x2e, 0x1e, 0x16}, {0x4a, 0x30, 0x20}, {0x6b, 0x44, 0x2a}, {0x24, 0x18, 0x24}};
    int hc = (hs >> 8) % 5;
    memcpy(p->hair_rgb, HAIR[hc], 3);
    p->skin = (hs >> 16) % 2;
    return p;
}

static void look(Player *p, int style, uint32_t hair, int skin) {
    p->hair_style = style;
    p->hair_rgb[0] = hair >> 16; p->hair_rgb[1] = (hair >> 8) & 255; p->hair_rgb[2] = hair & 255;
    p->skin = skin;
}

static void serve(Player *p, int style, int flt, float spot, int routine, float z1, float z5, float z6, float zs, float zseam) {
    if (style >= 0) p->serve_style = style;
    if (flt > 0) p->a[A_FLOAT_MOVE] = flt;
    p->serve_spot = spot;
    p->routine = routine;
    p->zones[Z_1] = z1; p->zones[Z_5] = z5; p->zones[Z_6] = z6; p->zones[Z_SHORT] = zs; p->zones[Z_SEAM] = zseam;
}

static void finish_team(Team *t) {
    for (int i = 0; i < t->n; i++) {
        Player *p = &t->roster[i];
        if (p->serve_spot <= 0) p->serve_spot = p->serve_style == SV_SPIKE ? 9.6f : (p->serve_style == SV_JFLOAT ? 10.4f : 10.8f);
    }
    t->timeouts_left = 2;
    t->subs_left = 6;
    t->coach.focus = -1;
}

#define A(...) ((const uint8_t[15]){__VA_ARGS__})
#define H(x) (1 << (x))
#define RGB(r, g, b) {r, g, b}

void build_teams(Team *a, Team *b) {
    memset(a, 0, sizeof(*a));
    memset(b, 0, sizeof(*b));
    Player *p;

    // ── 인천 핑크스톰
    a->name = "인천 핑크스톰"; a->short_name = "PNK";
    a->rgb[0] = 0xe6; a->rgb[1] = 0x4a; a->rgb[2] = 0x83;
    a->rgb2[0] = 0xff; a->rgb2[1] = 0xff; a->rgb2[2] = 0xff;
    a->lib_rgb[0] = 0x2d; a->lib_rgb[1] = 0x30; a->lib_rgb[2] = 0x47;
    a->hair[0] = 0x2a; a->hair[1] = 0x1d; a->hair[2] = 0x1a;
    p = mk(a, "이다온", 3, POS_S, 176, A(62, 78, 55, 88, 48, 70, 58, 62, 66, 62, 70, 78, 88, 80, 82), TR_DUMP);
    p->tag = "야전사령관"; serve(p, SV_JFLOAT, 74, 0, 2, .5f, 0, 0, .2f, .3f); p->habits = H(H_CLUTCH_ACE);
    p = mk(a, "김서진", 10, POS_OH, 192, A(84, 76, 84, 60, 95, 88, 72, 78, 80, 86, 74, 80, 90, 94, 88), TR_CLUTCH | TR_POWER_SERVE);
    look(p, 1, 0x1c1412, 0);
    p->tag = "월드클래스 에이스"; p->age = 34; serve(p, -1, 0, 0, 3, .4f, .4f, .2f, 0, 0); p->habits = H(H_CLUTCH_CROSS); p->cross = 0.7f;
    p = mk(a, "한채윤", 13, POS_MB, 187, A(60, 70, 40, 45, 76, 60, 84, 82, 48, 78, 62, 76, 72, 70, 76), TR_BLOCK_READ);
    serve(p, SV_FLOAT, 72, 12.6f, 1, 0, .5f, .5f, 0, 0); p->habits = H(H_QUICK_JUMPER);
    p = mk(a, "엘레나 보리소바", 11, POS_OP, 191, A(86, 62, 45, 42, 91, 74, 70, 66, 52, 84, 66, 72, 74, 76, 68), TR_POWER_SERVE | TR_BACK_ATTACK);
    look(p, 3, 0xc9a06a, 0);
    p->tag = "외국인 거포"; p->lefty = true; p->foreign = true; serve(p, -1, 0, 0, 4, .3f, .3f, .4f, 0, 0);
    p->habits = H(H_FIRST_LINE) | H(H_SAME_TARGET); p->cross = 0.45f;
    p = mk(a, "정하율", 7, POS_OH, 179, A(68, 74, 78, 52, 75, 72, 60, 62, 72, 74, 76, 82, 70, 58, 72), TR_RECV_MASTER);
    serve(p, SV_JFLOAT, 70, 0, 2, .3f, 0, 0, .35f, .35f); p->habits = H(H_TIRED_ROLL);
    p = mk(a, "윤소담", 1, POS_MB, 185, A(64, 68, 42, 44, 72, 58, 81, 74, 50, 76, 60, 74, 66, 66, 72), 0);
    serve(p, SV_FLOAT, 66, 0, 0, .5f, 0, .5f, 0, 0); p->habits = H(H_SAFE_AFTER_ERR);
    p = mk(a, "신아름", 5, POS_L, 166, A(40, 60, 87, 62, 30, 40, 30, 40, 89, 50, 84, 84, 82, 78, 86), TR_DIG_MASTER);
    p->tag = "수비 전문";
    p = mk(a, "백지우", 17, POS_S, 173, A(55, 70, 50, 76, 40, 60, 50, 55, 60, 58, 66, 70, 72, 62, 70), 0);
    serve(p, SV_FLOAT, 0, 0, 1, .3f, .35f, .25f, 0, .1f);
    p = mk(a, "박하린", 14, POS_OH, 182, A(64, 66, 66, 50, 76, 66, 62, 60, 64, 78, 72, 70, 62, 58, 64), 0);
    p->tag = "신인"; p->age = 21; serve(p, SV_JFLOAT, 0, 0, 3, .3f, .35f, .25f, 0, .1f); p->habits = H(H_JUMP_SHY);
    p = mk(a, "조아라", 19, POS_MB, 186, A(58, 66, 40, 42, 70, 55, 78, 70, 46, 74, 58, 72, 60, 60, 66), 0);
    serve(p, SV_FLOAT, 0, 11.8f, 2, .3f, .35f, .25f, 0, .1f);
    p = mk(a, "송유나", 9, POS_OP, 180, A(66, 70, 48, 44, 74, 66, 64, 60, 56, 74, 68, 72, 64, 60, 68), 0);
    serve(p, SV_JFLOAT, 0, 0, 2, .3f, .35f, .25f, 0, .1f); p->habits = H(H_SAFE_AFTER_ERR);
    mk(a, "문서하", 20, POS_L, 164, A(38, 58, 80, 58, 28, 38, 28, 38, 82, 48, 80, 80, 72, 66, 76), 0);
    int st0[6] = {0, 1, 2, 3, 4, 5};
    memcpy(a->starters, st0, sizeof(st0));
    a->libero = 6;
    a->coach = (Coach){.name = "권태호", .tactics = 78, .motivation = 80, .serve_risk = 0.65f, .serve_weak = true,
        .tempo = 0.4f, .ace_reliance = 0.75f, .block_commit = false, .defense = DEF_ROTATION, .receive = RCV_3, .route = ROUTE_WING, .cover = COVER_32, .versus = BVS_THROUGH, .rough = ROUGH_HARD, .timeout_run = 3, .sub_energy = 20};      // 에이스를 믿고 끝까지 때린다
    a->staff[A_SETTING] = 2; a->staff[A_DIG] = 2; a->staff[A_RECEIVE] = 2;
    a->staff_desc = "세터 코치 · 수비 코치";
    finish_team(a);

    // ── 수원 그린웨이브
    b->name = "수원 그린웨이브"; b->short_name = "GRN";
    b->rgb[0] = 0x1f; b->rgb[1] = 0x9e; b->rgb[2] = 0x6e;
    b->rgb2[0] = 0xff; b->rgb2[1] = 0xf6; b->rgb2[2] = 0xd6;
    b->lib_rgb[0] = 0xf2; b->lib_rgb[1] = 0xb1; b->lib_rgb[2] = 0x34;
    b->hair[0] = 0x3b; b->hair[1] = 0x24; b->hair[2] = 0x14;
    p = mk(b, "오유진", 8, POS_S, 174, A(64, 74, 52, 87, 46, 66, 55, 60, 64, 60, 72, 76, 84, 72, 80), TR_FAST_SET);
    serve(p, SV_FLOAT, 82, 12.4f, 1, 0, .3f, 0, .2f, .5f); p->habits = H(H_GOOD_QUICK) | H(H_HOT_HAND);
    p = mk(b, "모니카 로하스", 9, POS_OH, 189, A(82, 66, 72, 50, 92, 80, 74, 70, 68, 88, 74, 74, 76, 80, 70), TR_POWER_SERVE | TR_BLOCK_OUT);
    look(p, 2, 0x2a1810, 2);
    p->tag = "외국인 해결사"; p->foreign = true; serve(p, -1, 0, 0, 3, .2f, .5f, .3f, 0, 0);
    p->habits = H(H_DOUBLE_TIP); p->cross = 0.65f;
    p = mk(b, "양효주", 12, POS_MB, 190, A(72, 70, 45, 48, 82, 66, 92, 86, 52, 80, 62, 72, 82, 84, 84), TR_WALL | TR_CLUTCH);
    look(p, 0, 0x3a2418, 0);
    p->tag = "철벽 미들"; p->age = 35; serve(p, SV_JFLOAT, 76, 0, 2, .6f, 0, 0, 0, .4f);
    p = mk(b, "서예린", 4, POS_OP, 183, A(74, 72, 50, 46, 84, 74, 70, 64, 55, 80, 70, 76, 70, 64, 72), TR_BACK_ATTACK);
    serve(p, SV_JFLOAT, 68, 0, 0, 0, .4f, .3f, .3f, 0); p->habits = H(H_SAFE_AFTER_ERR) | H(H_FIRST_LINE); p->cross = 0.5f;
    p = mk(b, "고은비", 15, POS_OH, 180, A(70, 76, 80, 55, 78, 78, 64, 66, 76, 72, 78, 80, 78, 70, 80), TR_SOFT_TOUCH | TR_MOOD);
    serve(p, SV_JFLOAT, 72, 0, 4, .3f, .3f, 0, 0, .4f); p->habits = H(H_JUMP_SHY);
    p = mk(b, "최다빈", 16, POS_MB, 184, A(60, 66, 40, 42, 70, 56, 78, 72, 46, 74, 60, 74, 62, 60, 70), 0);
    serve(p, SV_FLOAT, 0, 0, 1, .3f, .35f, .25f, 0, .1f); p->habits = H(H_QUICK_JUMPER);
    mk(b, "임가온", 2, POS_L, 164, A(42, 60, 84, 60, 30, 40, 30, 40, 86, 50, 82, 82, 78, 72, 82), TR_RECV_MASTER);
    p = mk(b, "남궁린", 18, POS_S, 172, A(56, 72, 48, 78, 40, 58, 50, 54, 60, 56, 66, 72, 70, 60, 70), 0);
    serve(p, SV_FLOAT, 0, 0, 2, .3f, .35f, .25f, 0, .1f);
    p = mk(b, "하예슬", 6, POS_OH, 178, A(66, 70, 72, 50, 74, 70, 60, 58, 68, 72, 74, 78, 66, 56, 66), TR_IRON);
    serve(p, SV_JFLOAT, 0, 0, 1, .3f, .35f, .25f, 0, .1f); p->habits = H(H_FIRST_LINE);
    p = mk(b, "류지안", 21, POS_MB, 183, A(58, 64, 40, 42, 68, 54, 76, 74, 46, 72, 58, 74, 64, 62, 68), 0);
    p->tag = "신인"; p->age = 20; serve(p, SV_FLOAT, 0, 0, 3, .3f, .35f, .25f, 0, .1f);
    p = mk(b, "장민서", 11, POS_OP, 179, A(70, 66, 48, 44, 76, 64, 62, 58, 54, 76, 68, 70, 60, 54, 62), TR_CHOKE);
    serve(p, SV_SPIKE, 0, 0, 2, .3f, .35f, .25f, 0, .1f); p->habits = H(H_TIRED_ROLL);
    mk(b, "나윤", 22, POS_L, 162, A(40, 58, 78, 56, 28, 38, 28, 38, 80, 48, 80, 78, 70, 64, 74), 0);
    memcpy(b->starters, st0, sizeof(st0));
    b->libero = 6;
    b->coach = (Coach){.name = "마르코 벨리니", .tactics = 88, .motivation = 68, .serve_risk = 0.4f, .serve_weak = false,
        .tempo = 0.75f, .ace_reliance = 0.4f, .block_commit = true, .defense = DEF_MIDUP, .receive = RCV_3, .route = ROUTE_MIDDLE, .cover = COVER_23, .tips = TIP_MORE, .rough = ROUGH_SAFE, .timeout_run = 4, .sub_energy = 24};      // 빈 곳을 찾아 떨군다
    b->staff[A_BLOCK] = 2; b->staff[A_STAMINA] = 10;
    b->staff_desc = "수석 코치 · 트레이너";
    finish_team(b);
}

// ─────────────────────────────── 스토리 모드 팀
// 능력치 순서: 서브파워 서브정확 리시브 토스 스파이크 테크닉 블로킹 리딩 디그 점프 스피드 체력 판단 클러치 안정성
#define POT(x) (1 << (x))

// 대형의 장단점(규격 E9·E10)이 생기면서, 뒤를 넓게·셋이 받는 약한 팀은 가만히 있어도 일곱 상대 평균 승률이 4~5%p 내려갔다
// (블록 뒤로 떨구는 팀에게 뚫리고, 에이스를 더 먹는다). 이야기 난이도를 그대로 두려고 리부트 선수단의 모든 능력치를 이만큼 올린다
#ifndef STORY_US_UP
#define STORY_US_UP 1
#endif
void build_story_team(Team *a) {
    memset(a, 0, sizeof(*a));
    Player *p;
    a->name = "리부트 배구단"; a->short_name = "RBT";
    a->rgb[0] = 0xf0; a->rgb[1] = 0x8a; a->rgb[2] = 0x24;
    a->rgb2[0] = 0x20; a->rgb2[1] = 0x24; a->rgb2[2] = 0x3a;
    a->lib_rgb[0] = 0x2f; a->lib_rgb[1] = 0x6f; a->lib_rgb[2] = 0xc8;
    a->hair[0] = 0x2a; a->hair[1] = 0x1d; a->hair[2] = 0x1a;
    // 0 주장 세터: 프로에서 방출된 31세
    p = mk(a, "노은비", 2, POS_S, 175, A(56, 72, 52, 80, 42, 64, 52, 60, 62, 56, 62, 66, 80, 70, 72), TR_DUMP);
    p->tag = "방출된 주장"; p->age = 31; look(p, 1, 0x2a1d1a, 0); serve(p, SV_FLOAT, 70, 0, 2, .4f, .2f, 0, .2f, .2f);
    p->potential = POT(A_SETTING) | POT(A_IQ); p->habits = H(H_SAFE_AFTER_ERR);
    // 1 아웃사이드: 대학 졸업 후 지명 못 받음, 서브 재능
    p = mk(a, "차민서", 11, POS_OH, 181, A(66, 58, 58, 46, 70, 60, 52, 54, 56, 74, 70, 70, 56, 52, 56), 0);
    p->tag = "미지명 신인"; p->age = 22; look(p, 3, 0x4a3020, 1); serve(p, SV_JFLOAT, 0, 0, 3, .3f, .35f, .25f, 0, .1f);
    p->potential = POT(A_SERVE_POWER) | POT(A_SPIKE); p->habits = H(H_JUMP_SHY);
    // 2 미들: 농구 선수 출신, 블로킹 재능, 기술 부족
    p = mk(a, "오다연", 15, POS_MB, 188, A(52, 56, 36, 38, 62, 44, 70, 58, 40, 80, 64, 72, 50, 58, 54), 0);
    p->tag = "농구 출신"; p->age = 24; look(p, 0, 0x1c1412, 0); serve(p, SV_FLOAT, 0, 0, 1, .3f, .35f, .25f, 0, .1f);
    p->potential = POT(A_BLOCK) | POT(A_JUMP); p->habits = H(H_QUICK_JUMPER);
    // 3 아포짓: 전 청소년 대표, 운동 그만두고 카페 알바
    p = mk(a, "박세아", 7, POS_OP, 180, A(70, 60, 44, 40, 76, 70, 58, 56, 46, 74, 62, 54, 62, 72, 58), TR_BACK_ATTACK);
    p->tag = "돌아온 천재"; p->age = 27; look(p, 2, 0x6b442a, 0); serve(p, SV_JFLOAT, 0, 0, 2, .3f, .4f, .3f, 0, 0);
    p->potential = POT(A_SPIKE) | POT(A_STAMINA); p->habits = H(H_TIRED_ROLL) | H(H_SAME_TARGET);
    // 4 아웃사이드: 실업팀 출신 성실파
    p = mk(a, "윤채원", 9, POS_OH, 177, A(58, 66, 68, 50, 64, 62, 54, 58, 64, 66, 66, 74, 62, 56, 70), 0);
    p->tag = "실업팀 성실파"; p->age = 25; serve(p, SV_FLOAT, 0, 0, 2, .3f, .35f, .25f, 0, .1f);
    p->potential = POT(A_RECEIVE); p->habits = H(H_FIRST_LINE);
    // 5 미들
    p = mk(a, "강보람", 12, POS_MB, 184, A(54, 60, 38, 40, 64, 50, 66, 62, 42, 70, 60, 70, 56, 54, 60), 0);
    p->age = 23; serve(p, SV_FLOAT, 0, 0, 1, .3f, .35f, .25f, 0, .1f);
    // 6 리베로: 방출, 리시브 장인인데 자신감 바닥
    p = mk(a, "서하늘", 1, POS_L, 163, A(36, 56, 78, 56, 28, 36, 28, 38, 80, 46, 78, 74, 70, 44, 66), TR_RECV_MASTER);
    p->tag = "자신감 바닥"; p->age = 29; look(p, 0, 0x24181f, 0);
    p->potential = POT(A_COMPOSURE) | POT(A_DIG); p->confidence = -0.4f;
    // 7~11 교체 선수
    p = mk(a, "임소율", 17, POS_S, 170, A(50, 62, 46, 66, 36, 54, 44, 50, 54, 52, 60, 64, 60, 50, 58), 0);
    p->tag = "대학 휴학생"; p->age = 20; serve(p, SV_FLOAT, 0, 0, 1, .3f, .35f, .25f, 0, .1f); p->potential = POT(A_SETTING);
    p = mk(a, "정유리", 14, POS_OH, 176, A(60, 58, 56, 44, 64, 56, 50, 50, 54, 68, 68, 66, 52, 50, 54), 0);
    p->age = 21; serve(p, SV_JFLOAT, 0, 0, 2, .3f, .35f, .25f, 0, .1f);
    p = mk(a, "한예진", 10, POS_OP, 178, A(62, 56, 40, 40, 66, 56, 54, 50, 42, 68, 60, 64, 52, 50, 54), 0);
    p->age = 26; serve(p, SV_FLOAT, 0, 0, 2, .3f, .35f, .25f, 0, .1f);
    p = mk(a, "최다솜", 19, POS_MB, 182, A(50, 56, 36, 38, 60, 46, 62, 56, 40, 68, 58, 68, 50, 50, 54), 0);
    p->age = 22; serve(p, SV_FLOAT, 0, 0, 1, .3f, .35f, .25f, 0, .1f);
    mk(a, "김나래", 20, POS_L, 162, A(34, 54, 66, 52, 26, 34, 26, 36, 68, 44, 72, 70, 58, 50, 58), 0)->age = 24;
    int st0[6] = {0, 1, 2, 3, 4, 5};
    memcpy(a->starters, st0, sizeof(st0));
    a->libero = 6;
    a->coach = (Coach){.name = "감독", .tactics = 70, .motivation = 74, .serve_risk = 0.5f, .serve_weak = true,
        .tempo = 0.45f, .ace_reliance = 0.5f, .block_commit = false, .defense = DEF_PERIMETER, .receive = RCV_3, .timeout_run = 3, .sub_energy = 22};
    a->staff_desc = "코치 없음";
    for (int i = 0; i < a->n; i++) for (int k = 0; k < 15; k++) a->roster[i].a[k] = (uint8_t)mini(95, a->roster[i].a[k] + STORY_US_UP);
    finish_team(a);
    a->roster[6].confidence = -0.4f;
}

// 영입 선수: 이야기에서 떠난 선수의 자리로 들어온다. 한 가지는 뚜렷하게 잘한다
void build_recruit(Player *out, int id) {
    static Team t;   // mk 를 쓰려고 빌리는 빈 팀
    memset(&t, 0, sizeof(t));
    Player *p;
    if (id == RCT_SEOYEON) {        // 3년 쉰 수비형 아웃사이드: 후위 수비 교체 감
        p = mk(&t, "차서연", 5, POS_OH, 179, A(58, 70, 76, 54, 64, 72, 54, 64, 76, 60, 64, 58, 76, 72, 78), TR_SOFT_TOUCH);
        p->tag = "3년 만의 복귀"; p->age = 27; look(p, 2, 0x8a5a38, 0); serve(p, SV_FLOAT, 0, 0, 2, .3f, .35f, .25f, 0, .1f);
        p->potential = POT(A_RECEIVE) | POT(A_STAMINA); p->habits = H(H_SAFE_AFTER_ERR);
    } else if (id == RCT_JIA) {     // 말수 적은 미들: 블로킹 교체 감
        p = mk(&t, "문지아", 18, POS_MB, 186, A(50, 56, 38, 40, 64, 50, 74, 66, 42, 76, 62, 68, 58, 56, 58), 0);
        p->tag = "조용한 벽"; p->age = 22; look(p, 3, 0x1c1412, 0); serve(p, SV_FLOAT, 0, 0, 1, .3f, .35f, .25f, 0, .1f);
        p->potential = POT(A_BLOCK) | POT(A_READ); p->habits = H(H_QUICK_JUMPER);
    } else if (id == RCT_HAESOL) {  // 서브 하나만큼은 대학 최고: 원포인트 서버 감
        p = mk(&t, "강해솔", 21, POS_OP, 177, A(82, 74, 42, 42, 66, 56, 54, 50, 44, 72, 64, 62, 52, 74, 54), TR_POWER_SERVE);
        p->tag = "서브 하나"; p->age = 22; look(p, 0, 0x241a18, 1); serve(p, SV_SPIKE, 0, 0, 3, .4f, .4f, .2f, 0, 0);
        p->potential = POT(A_SERVE_POWER) | POT(A_SPIKE); p->habits = H(H_TIRED_ROLL);
    } else {                        // 백하윤: 1화의 상대 에이스
        p = mk(&t, "백하윤", 10, POS_OH, 182, A(74, 64, 65, 48, 80, 70, 60, 60, 61, 80, 76, 73, 64, 60, 62), TR_POWER_SERVE);
        p->tag = "대학 최대어"; p->age = 21; look(p, 1, 0x2e1e16, 0); serve(p, SV_SPIKE, 0, 0, 3, .3f, .4f, .3f, 0, 0);
        p->potential = POT(A_SPIKE) | POT(A_COMPOSURE); p->habits = H(H_CLUTCH_CROSS); p->cross = 0.7f;
    }
    finish_team(&t);
    *out = *p;
}

// 이야기 난이도 (work/story_20261222/bal.c 로 잰다): 준비하면 반반 안팎, 대충 하면 그 절반쯤
// v0.6.7 에서 바꾼 것은 넷이다 (대형의 장단점이 생긴 뒤 이야기 승률을 예전 그대로 두려고): STORY_US_UP 0 → 1, STORY_GRN_DOWN 5 → 6, HGE_SERVE_DOWN 0 → 14, STW_BLOCK_COACH 2 → 1
#ifndef LV_HAEGANG
#define LV_HAEGANG 62
#define LV_PNK2 63
#define LV_STEEL 65
#define STORY_GRN_DOWN 6   // 7화
#define STORY_PRO_DOWN 6
#endif
// 해강전자의 서브 (2·4화): 서브 파워를 이만큼, 서브 정확을 이 절반만큼 낮춘다. 셋이 받는 리부트가 에이스를 더 먹게 되면서 (규격 E10)
// 지시를 안 고르는 사람에게 이 팀만 유난히 세졌는데, 팀 수준을 내리면 다른 팀과의 균형이 깨져서 서브만 내렸다
#ifndef HGE_SERVE_DOWN
#define HGE_SERVE_DOWN 14
#endif
// 스틸윙즈 블로킹 코치가 블로킹에 더하는 값 (6화)
#ifndef STW_BLOCK_COACH
#define STW_BLOCK_COACH 1
#endif
// 이야기 상대를 간단히 만든다: 역할별 기본 능력 + 팀 수준 + 선수마다 조금씩 다름 (이름으로 정해져 늘 같다)
typedef struct { const char *name; uint8_t num, pos, height; int8_t up; uint16_t traits, habits; const char *tag; } QP;
static void quick_team(Team *t, const QP *q, int level) {
    static const int8_t R[5][15] = {   // 서브파워 서브정확 리시브 토스 스파이크 테크닉 블로킹 리딩 디그 점프 스피드 체력 판단 클러치 안정성
        [POS_S]  = {-8, 4, -14, 16, -20, -2, -10, -4, 0, -6, 4, 4, 10, 2, 4},
        [POS_OH] = {0, -1, 2, -18, 8, 2, -6, -6, 0, 6, 4, 4, 0, 0, 0},
        [POS_MB] = {-10, -4, -28, -26, 2, -10, 10, 6, -24, 8, -4, 4, -2, -2, 0},
        [POS_OP] = {4, -2, -22, -24, 10, 0, 0, -4, -14, 8, 0, 2, -2, 0, -2},
        [POS_L]  = {-30, -8, 14, -10, -40, -30, -40, -28, 16, -20, 12, 10, 8, 4, 8}};
    for (int i = 0; i < MAX_ROSTER; i++) {
        uint8_t a[15];
        uint32_t h = 2166136261u;
        for (const char *c = q[i].name; *c; c++) h = (h ^ (uint8_t)*c) * 16777619u;
        for (int k = 0; k < 15; k++) { a[k] = (uint8_t)mini(95, maxi(26, level + q[i].up + R[q[i].pos][k] + (int)(h % 7) - 3)); h = h * 16777619u ^ (h >> 13); }
        Player *p = mk(t, q[i].name, q[i].num, q[i].pos, q[i].height, a, q[i].traits);
        p->habits = q[i].habits;
        if (q[i].tag) p->tag = q[i].tag;
        p->age = 21 + h % 11;
    }
    for (int i = 0; i < 6; i++) t->starters[i] = i;
    t->libero = 6;
}
static void team_look(Team *t, const char *name, const char *sn, uint32_t c, uint32_t lib) {
    memset(t, 0, sizeof(*t));
    t->name = name; t->short_name = sn;
    t->rgb[0] = c >> 16; t->rgb[1] = c >> 8 & 255; t->rgb[2] = c & 255;
    t->rgb2[0] = t->rgb2[1] = t->rgb2[2] = 255;
    t->lib_rgb[0] = lib >> 16; t->lib_rgb[1] = lib >> 8 & 255; t->lib_rgb[2] = lib & 255;
    t->hair[0] = 0x2a; t->hair[1] = 0x1d; t->hair[2] = 0x1a;
}

void build_story_opp(Team *b, int opp) {
    static Team dummy;
    if (opp == OPP_PRO || opp == OPP_GRN) {   // 오픈컵의 프로팀: 긴 시즌을 치른 뒤라 자유 경기 때보다 조금 무겁다
        if (opp == OPP_PRO) build_teams(b, &dummy); else build_teams(&dummy, b);
        int down = opp == OPP_PRO ? STORY_PRO_DOWN : STORY_GRN_DOWN;
        for (int i = 0; i < b->n; i++) for (int k = 0; k < 15; k++) b->roster[i].a[k] = (uint8_t)maxi(26, b->roster[i].a[k] - down);
        return;
    }
    if (opp == OPP_HAEGANG) {       // 실업팀: 화려하지 않지만 실수가 없다. 채원의 옛 팀
        static const QP q[12] = {
            {"권도경", 7, POS_S, 174, 3, TR_DUMP, H(H_HOT_HAND), "해강의 주장"}, {"서지원", 10, POS_OH, 180, 3, 0, H(H_FIRST_LINE) | H(H_TIRED_ROLL), "19년 차"},
            {"임보라", 14, POS_MB, 185, 1, 0, H(H_QUICK_JUMPER), 0}, {"고아영", 9, POS_OP, 182, 3, TR_BACK_ATTACK, H(H_SAME_TARGET), 0},
            {"배수진", 5, POS_OH, 177, 1, TR_SOFT_TOUCH, H(H_JUMP_SHY), 0}, {"우나경", 16, POS_MB, 184, 0, 0, 0, 0},
            {"민채린", 1, POS_L, 164, 2, TR_RECV_MASTER, 0, 0}, {"진소이", 3, POS_S, 171, -5, 0, 0, 0},
            {"구은하", 11, POS_OH, 176, -4, 0, 0, 0}, {"표예나", 13, POS_OP, 179, -4, 0, 0, 0}, {"천유진", 18, POS_MB, 182, -4, 0, 0, 0}, {"설민아", 20, POS_L, 162, -5, 0, 0, 0}};
        team_look(b, "해강전자", "HGE", 0x3a5aa8, 0xe8c84a);
        quick_team(b, q, LV_HAEGANG);
        for (int i = 0; i < b->n; i++) if (b->roster[i].pos == POS_OP || b->roster[i].pos == POS_MB) b->roster[i].a[A_RECEIVE] += 18;      // 다섯이 나눠 받는 팀: 아포짓과 미들도 받는 연습을 했다
        for (int i = 0; i < b->n; i++) { uint8_t *a = b->roster[i].a; a[A_SERVE_POWER] = (uint8_t)maxi(10, a[A_SERVE_POWER] - HGE_SERVE_DOWN); a[A_SERVE_CTRL] = (uint8_t)maxi(10, a[A_SERVE_CTRL] - HGE_SERVE_DOWN / 2); }      // 서브는 넣기만 한다
        b->coach = (Coach){.name = "문태식", .tactics = 72, .motivation = 72, .serve_risk = 0.35f, .serve_weak = true, .tempo = 0.4f, .ace_reliance = 0.35f,
            .defense = DEF_PERIMETER, .receive = RCV_5, .route = ROUTE_AUTO, .cover = COVER_32, .rough = ROUGH_SAFE, .timeout_run = 3, .sub_energy = 22};      // 무리하지 않는다. 다섯이 나눠 받는다
        b->staff_desc = "실업팀 코치진"; finish_team(b); return;
    }
    if (opp == OPP_PNK2) {          // 핑크스톰 2군: 내일의 프로들. 벤치 선수에 신인을 더했다
        static const QP q[12] = {
            {"백지우", 17, POS_S, 173, 3, 0, H(H_GOOD_QUICK), "다온의 후보"}, {"박하린", 14, POS_OH, 182, 5, 0, H(H_JUMP_SHY), "신인"},
            {"조아라", 19, POS_MB, 186, 4, 0, H(H_QUICK_JUMPER), 0}, {"송유나", 9, POS_OP, 180, 3, 0, H(H_SAFE_AFTER_ERR), 0},
            {"여진솔", 22, POS_OH, 178, 0, 0, H(H_FIRST_LINE), 0}, {"안세빈", 24, POS_MB, 183, 0, 0, 0, 0},
            {"문서하", 20, POS_L, 164, 4, 0, 0, 0}, {"길도연", 25, POS_S, 170, -5, 0, 0, 0},
            {"피예원", 26, POS_OH, 177, -4, 0, 0, 0}, {"석가을", 27, POS_OP, 179, -4, 0, 0, 0}, {"마은채", 28, POS_MB, 182, -4, 0, 0, 0}, {"방소미", 29, POS_L, 161, -5, 0, 0, 0}};
        team_look(b, "핑크스톰 2군", "PN2", 0x8a2350, 0xf3a9c6);
        quick_team(b, q, LV_PNK2);
        b->coach = (Coach){.name = "오세라", .tactics = 70, .motivation = 76, .serve_risk = 0.6f, .serve_weak = true, .tempo = 0.6f, .ace_reliance = 0.5f,
            .defense = DEF_ROTATION, .receive = RCV_4, .route = ROUTE_WING, .cover = COVER_23, .tips = TIP_BAN, .rough = ROUGH_HARD, .timeout_run = 3, .sub_energy = 22};      // 신인은 일단 때린다. 받는 것은 넷이 나눈다
        b->staff_desc = "육성 코치"; finish_team(b); return;
    }
    if (opp == OPP_STEEL) {         // 프로 하위 팀: 높이와 커밋 블로킹. 미끼에 약하다
        static const QP q[12] = {
            {"나현주", 3, POS_S, 178, 1, 0, H(H_GOOD_QUICK), 0}, {"차은별", 12, POS_OH, 184, 2, 0, H(H_DOUBLE_TIP), 0},
            {"국보람", 15, POS_MB, 191, 6, TR_WALL, H(H_QUICK_JUMPER), "창원의 벽"}, {"이레나 노박", 8, POS_OP, 192, 5, TR_POWER_SERVE, H(H_FIRST_LINE) | H(H_TIRED_ROLL), "외국인 공격수"},
            {"단서윤", 6, POS_OH, 181, 0, 0, H(H_SAFE_AFTER_ERR), 0}, {"제갈민", 17, POS_MB, 188, 4, TR_WALL, H(H_QUICK_JUMPER), 0},
            {"소예지", 1, POS_L, 166, 1, 0, 0, 0}, {"맹주희", 4, POS_S, 173, -5, 0, 0, 0},
            {"탁지현", 10, POS_OH, 179, -4, 0, 0, 0}, {"복은서", 11, POS_OP, 183, -4, 0, 0, 0}, {"변가영", 19, POS_MB, 186, -3, 0, 0, 0}, {"편수아", 2, POS_L, 163, -5, 0, 0, 0}};
        team_look(b, "창원 스틸윙즈", "STW", 0x7a8596, 0xd8743a);
        quick_team(b, q, LV_STEEL);
        for (int i = 0; i < b->n; i++) if (b->roster[i].pos == POS_OP) b->roster[i].a[A_RECEIVE] += 8;      // 넷째로 받는다
        b->coach = (Coach){.name = "강철민", .tactics = 74, .motivation = 74, .serve_risk = 0.6f, .serve_weak = false, .tempo = 0.45f, .ace_reliance = 0.7f, .block_commit = true,
            .defense = DEF_MIDUP, .receive = RCV_4, .route = ROUTE_MIDDLE, .cover = COVER_32, .versus = BVS_THROUGH, .timeout_run = 3, .sub_energy = 20};      // 높이로 뚫는다. 높은 벽 뒤에 한 명을 붙인다
        b->staff[A_BLOCK] = STW_BLOCK_COACH; b->staff_desc = "블로킹 코치"; finish_team(b); return;
    }
    if (opp == OPP_PAS) {          // 온천 마을의 파스 회사 팀 (2026-12-26 사용자 "패러디에 가깝게"). 이름은 모두 온천·파스 말장난. 한번 붙으면 안 떨어지는 수비
        static const QP q[12] = {
            {"유노 하나에", 1, POS_S, 168, 6, TR_FAST_SET, H(H_GOOD_QUICK) | H(H_HOT_HAND), "온천집 큰딸"}, {"아츠이 유카", 3, POS_OH, 183, 5, TR_RECV_MASTER, H(H_FIRST_LINE), "뜨거운 물 담당"},
            {"타카이 카베", 2, POS_MB, 185, 6, TR_WALL | TR_BLOCK_READ, H(H_SAFE_AFTER_ERR), "이름부터 높은 벽"}, {"멘톨리나 쿨로바", 17, POS_OP, 190, 6, TR_POWER_SERVE | TR_BACK_ATTACK, H(H_FIRST_LINE) | H(H_SAME_TARGET), "화한 강서브"},
            {"시미루 미나", 10, POS_OH, 178, 4, TR_SOFT_TOUCH, H(H_CLUTCH_CROSS), "스며드는 연타"}, {"유게 노보리", 11, POS_MB, 180, 4, TR_BLOCK_READ, H(H_SAME_TARGET), "김처럼 뜬다"},
            {"하리츠키 타마코", 6, POS_L, 167, 7, TR_DIG_MASTER | TR_RECV_MASTER, 0, "안 떨어지는 파스"}, {"하리카에 스루", 5, POS_S, 175, -2, 0, H(H_GOOD_QUICK), "갈아 붙이기"},
            {"네츠 사마코", 12, POS_OH, 176, -1, 0, H(H_JUMP_SHY) | H(H_SAFE_AFTER_ERR), 0}, {"유부네 나나", 15, POS_MB, 182, 0, TR_WALL, H(H_SAFE_AFTER_ERR), 0},
            {"캡사이나 페퍼로바", 9, POS_OP, 186, 1, TR_POWER_SERVE, H(H_TIRED_ROLL), "매운 서브"}, {"코시 이타미", 20, POS_L, 163, -2, 0, 0, "허리가 아프다"}};
        team_look(b, "유케무리 파스프링스", "PAS", 0x1f45c4, 0xa4cf3a);      // 파랑에 분홍 물결, 리베로는 연두
        quick_team(b, q, 68);
        {   // 단발·올림머리·짧은 포니테일이 많은 팀 (특정 선수를 옮기지 않는다)
            static const struct { uint8_t h; uint32_t c; uint8_t s; } L[12] = {{1, 0x2a1d1a, 0}, {0, 0x4a3020, 0}, {0, 0x1c1412, 0}, {3, 0xc9a06a, 0}, {1, 0x6b442a, 0}, {0, 0x2e1e16, 1},
                {2, 0x2a1810, 0}, {4, 0x1c1412, 0}, {2, 0x4a3020, 0}, {1, 0x2e1e16, 1}, {1, 0x8a3a22, 1}, {0, 0x1c1412, 0}};
            for (int i = 0; i < 12; i++) look(&b->roster[i], L[i].h, L[i].c, L[i].s);
        }
        {   // 서브 버릇: 공 튀기는 수와 노리는 곳이 저마다 다르다 (리베로는 서브하지 않는다). 특정 선수를 옮기지 않고 섞었다
            static const struct { int8_t i, st, n; float z1, z5, z6, zs, seam; } V[10] = {
                {0, SV_FLOAT, 1, .2f, .2f, .1f, .3f, .2f}, {1, SV_JFLOAT, 3, .3f, .3f, 0, .1f, .3f}, {2, SV_FLOAT, 0, .2f, .4f, .4f, 0, 0}, {3, SV_SPIKE, 1, .4f, .4f, .2f, 0, 0},
                {4, SV_JFLOAT, 4, .1f, .2f, .1f, .4f, .2f}, {5, SV_FLOAT, 2, .3f, .3f, .4f, 0, 0}, {7, SV_JFLOAT, 0, .3f, .3f, 0, 0, .4f}, {8, SV_FLOAT, 4, .2f, .2f, .6f, 0, 0},
                {9, SV_FLOAT, 1, .4f, .2f, .4f, 0, 0}, {10, SV_SPIKE, 3, .5f, .3f, .2f, 0, 0}};
            for (int i = 0; i < 10; i++) serve(&b->roster[V[i].i], V[i].st, 0, 0, V[i].n, V[i].z1, V[i].z5, V[i].z6, V[i].zs, V[i].seam);
        }
        b->roster[3].foreign = true; b->roster[10].foreign = true;
        b->coach = (Coach){.name = "유아가리 규코", .tactics = 90, .motivation = 84, .serve_risk = 0.5f, .serve_weak = false,
            .tempo = 0.65f, .ace_reliance = 0.45f, .block_commit = false, .serve_ace = true, .read_course = true, .defense = DEF_PERIMETER, .receive = RCV_3, .route = ROUTE_MIDDLE, .cover = COVER_32, .rough = ROUGH_SAFE, .timeout_run = 3, .sub_energy = 22};      // 끝까지 보고 뜨고, 남은 길목에 먼저 선다. 서브로 상대 에이스를 묶는다
        b->staff[A_DIG] = 2; b->staff_desc = "수비 코치 · 파스 담당"; finish_team(b); return;      // 코치 보정은 디그에만: 뒤를 넓게 서면서 블로킹 보정까지 있으면 강타만 하는 팀을 너무 쉽게 막는다
    }
    memset(b, 0, sizeof(*b));
    Player *p;
    // 한빛대학교: 빠르고 젊지만 습관이 뚜렷하다 (분석하면 읽힌다)
    b->name = "한빛대학교"; b->short_name = "HBU";
    b->rgb[0] = 0x2f; b->rgb[1] = 0x6f; b->rgb[2] = 0xc8;
    b->rgb2[0] = 0xff; b->rgb2[1] = 0xff; b->rgb2[2] = 0xff;
    b->lib_rgb[0] = 0xf2; b->lib_rgb[1] = 0xd2; b->lib_rgb[2] = 0x3c;
    b->hair[0] = 0x2a; b->hair[1] = 0x1d; b->hair[2] = 0x1a;
    p = mk(b, "윤가람", 6, POS_S, 172, A(56, 66, 50, 74, 40, 60, 48, 56, 58, 58, 72, 72, 66, 56, 62), TR_FAST_SET);
    p->tag = "4학년 주장"; p->age = 22; serve(p, SV_FLOAT, 70, 0, 1, .3f, .3f, 0, .2f, .2f); p->habits = H(H_GOOD_QUICK);
    p = mk(b, "백하윤", 10, POS_OH, 182, A(70, 60, 62, 46, 76, 66, 56, 56, 58, 78, 74, 70, 58, 50, 58), TR_POWER_SERVE);
    p->tag = "대학 최대어"; p->age = 21; look(p, 1, 0x2e1e16, 0); serve(p, SV_SPIKE, 0, 0, 3, .3f, .4f, .3f, 0, 0);
    p->habits = H(H_CLUTCH_CROSS) | H(H_HOT_HAND); p->cross = 0.7f;
    p = mk(b, "도은솔", 13, POS_MB, 184, A(54, 60, 38, 40, 66, 52, 64, 60, 42, 72, 62, 70, 54, 52, 58), 0);
    p->age = 20; serve(p, SV_FLOAT, 0, 0, 1, .3f, .35f, .25f, 0, .1f); p->habits = H(H_QUICK_JUMPER);
    p = mk(b, "김라희", 4, POS_OP, 179, A(66, 58, 42, 40, 72, 60, 56, 52, 44, 72, 66, 66, 54, 54, 56), 0);
    p->age = 21; serve(p, SV_JFLOAT, 0, 0, 2, .3f, .35f, .25f, 0, .1f); p->habits = H(H_SAME_TARGET) | H(H_FIRST_LINE);
    p = mk(b, "유채아", 8, POS_OH, 176, A(58, 64, 66, 48, 66, 64, 52, 56, 62, 68, 72, 70, 58, 50, 60), 0);
    p->age = 20; serve(p, SV_FLOAT, 0, 0, 2, .3f, .35f, .25f, 0, .1f); p->habits = H(H_TIRED_ROLL);
    p = mk(b, "송지민", 16, POS_MB, 183, A(52, 58, 36, 38, 62, 50, 62, 56, 40, 70, 60, 68, 50, 50, 56), 0);
    p->age = 19; serve(p, SV_FLOAT, 0, 0, 1, .3f, .35f, .25f, 0, .1f);
    mk(b, "이수아", 1, POS_L, 161, A(36, 56, 70, 54, 26, 36, 26, 38, 72, 46, 78, 72, 60, 50, 60), 0)->age = 21;
    p = mk(b, "조하린", 3, POS_S, 168, A(50, 60, 46, 64, 36, 52, 44, 50, 52, 52, 64, 66, 56, 48, 56), 0);
    serve(p, SV_FLOAT, 0, 0, 1, .3f, .35f, .25f, 0, .1f);
    p = mk(b, "남윤서", 11, POS_OH, 175, A(58, 56, 56, 44, 62, 56, 50, 50, 54, 66, 66, 64, 50, 46, 52), 0);
    serve(p, SV_FLOAT, 0, 0, 2, .3f, .35f, .25f, 0, .1f);
    p = mk(b, "강해솔", 7, POS_OP, 177, A(60, 54, 40, 40, 64, 54, 52, 48, 42, 66, 62, 62, 48, 48, 52), 0);
    serve(p, SV_FLOAT, 0, 0, 2, .3f, .35f, .25f, 0, .1f);
    p = mk(b, "문지아", 15, POS_MB, 181, A(50, 54, 36, 38, 58, 46, 60, 54, 40, 66, 58, 64, 48, 48, 52), 0);
    serve(p, SV_FLOAT, 0, 0, 1, .3f, .35f, .25f, 0, .1f);
    mk(b, "최하람", 2, POS_L, 160, A(34, 52, 62, 50, 26, 34, 26, 36, 64, 44, 74, 68, 54, 48, 54), 0);
    int st0[6] = {0, 1, 2, 3, 4, 5};
    memcpy(b->starters, st0, sizeof(st0));
    b->libero = 6;
    b->coach = (Coach){.name = "정만수", .tactics = 66, .motivation = 70, .serve_risk = 0.6f, .serve_weak = true,
        .tempo = 0.7f, .ace_reliance = 0.65f, .block_commit = false, .defense = DEF_PERIMETER, .receive = RCV_4, .route = ROUTE_BACK, .cover = COVER_MIN, .course = CRS_CROSS, .timeout_run = 4, .sub_energy = 24};      // 자신 있는 코스로
    b->staff_desc = "대학 코치진";
    if (opp == OPP_HANBIT2) {       // 재대결: 하윤이 떠난 자리를 모두가 조금씩 메웠다. 한 시즌만큼 자랐다
        Player *q = &b->roster[1];
        q->name = "소민경"; q->tag = "하윤의 빈자리"; q->num = 9; q->age = 20; q->habits = H(H_FIRST_LINE); look(q, 0, 0x3a2618, 0);
        b->roster[9].name = "변해인"; b->roster[10].name = "성지우";
        for (int i = 0; i < b->n; i++) for (int k = 0; k < 15; k++) b->roster[i].a[k] = (uint8_t)mini(92, b->roster[i].a[k] + (i < 7 ? 7 : 4));
        b->coach.tactics = 72; b->coach.route = ROUTE_AUTO; b->coach.course = CRS_AUTO; b->coach.rough = ROUGH_SAFE; b->coach.ace_reliance = 0.3f;
    }
    finish_team(b);
}
