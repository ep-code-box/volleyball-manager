// 공용 정의: 벡터, 난수, 열거형, 데이터 구조
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct { float x, y, z; } V3;
typedef struct { float x, y; } V2;

static inline V3 v3(float x, float y, float z) { V3 v = {x, y, z}; return v; }
static inline V2 v2(float x, float y) { V2 v = {x, y}; return v; }
static inline V3 v3_lerp(V3 a, V3 b, float t) { return v3(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t); }
static inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float maxf(float a, float b) { return a > b ? a : b; }
static inline float minf(float a, float b) { return a < b ? a : b; }
static inline float absf(float a) { return a < 0 ? -a : a; }
static inline int mini(int a, int b) { return a < b ? a : b; }
static inline int maxi(int a, int b) { return a > b ? a : b; }

// ── 난수 (xorshift32)
void rng_seed(uint32_t s);
float randf(void);                      // [0,1)
float randf_range(float a, float b);
int randi_range(int a, int b);          // [a,b]
float randfn(float mean, float dev);    // 정규분포

// ── 포지션
enum { POS_S, POS_OH, POS_MB, POS_OP, POS_L };

// ── 능력치 (rating() 인덱스)
enum {
    A_SERVE_POWER, A_SERVE_CTRL, A_RECEIVE, A_SETTING, A_SPIKE, A_TECHNIQUE, A_BLOCK, A_READ,
    A_DIG, A_JUMP, A_SPEED, A_STAMINA, A_IQ, A_COMPOSURE, A_CONSISTENCY, A_FLOAT_MOVE, A_COUNT
};

// ── 특성 (비트)
enum {
    TR_CLUTCH = 1 << 0, TR_CHOKE = 1 << 1, TR_POWER_SERVE = 1 << 2, TR_AIM_SERVE = 1 << 3,
    TR_WALL = 1 << 4, TR_BLOCK_READ = 1 << 5, TR_SOFT_TOUCH = 1 << 6, TR_BLOCK_OUT = 1 << 7,
    TR_FAST_SET = 1 << 8, TR_DUMP = 1 << 9, TR_DIG_MASTER = 1 << 10, TR_RECV_MASTER = 1 << 11,
    TR_BACK_ATTACK = 1 << 12, TR_MOOD = 1 << 13, TR_IRON = 1 << 14,
};
#define TRAIT_COUNT 15
#define HAIR_STYLES 5   // 머리 모양 가짓수 (선수 hair_style 0~4, 3D 모델 그림·PC 모델이 이 순서로 다섯 벌)

// ── 행동 습관
enum {
    H_CLUTCH_CROSS, H_FIRST_LINE, H_DOUBLE_TIP, H_TIRED_ROLL, H_CLUTCH_ACE, H_GOOD_QUICK,
    H_HOT_HAND, H_QUICK_JUMPER, H_JUMP_SHY, H_SAFE_AFTER_ERR, H_SAME_TARGET, H_COUNT
};
typedef struct {
    const char *name, *role, *desc, *counter;
} HabitInfo;
extern const HabitInfo HABITS[H_COUNT];

// ── 서브
enum { SV_SPIKE, SV_JFLOAT, SV_FLOAT, SV_UNDER };
enum { Z_1, Z_5, Z_6, Z_SHORT, Z_SEAM, Z_COUNT, Z_AIM = 99 };

// ── 선수
typedef struct {
    const char *name;
    uint8_t num, pos, height, age;
    bool lefty, foreign;
    const char *tag;
    uint8_t a[A_COUNT];
    uint8_t serve_style, routine;
    float serve_spot;
    float zones[Z_COUNT];
    uint16_t traits;
    uint16_t habits;           // 비트: 1 << H_xxx
    float cross;
    float tend[4];             // 강타, 연타, 페인트, 블록아웃
    // 경기 중 상태
    float energy, confidence;
    float day;   // 그날 컨디션 (능력치 가감, 경기 시작 때 팀 기세 + 개인 편차로 정한다)
    int st_kill, st_ace, st_block, st_err, st_dig, st_pts, st_att, st_rcv, st_rcv_good;
    int8_t last_serve;         // 0 없음, 1 범실, 2 에이스, 3 들어감
    int8_t last_target;
    // 외모 (스프라이트)
    uint8_t hair_style;        // 0 단발 1 포니테일(짧은 묶음) 2 똥머리 3 긴 묶음 4 땋은 머리 (HAIR_STYLES 가지)
    uint8_t hair_rgb[3];
    uint8_t skin;              // 0~2
    // 스토리 모드
    uint16_t potential;        // 숨은 재능 (능력치 비트): 훈련 효과 두 배, 처음 오르면 "각성"
    uint16_t awakened;         // 이미 드러난 재능
    int8_t fatigue;            // 훈련 피로 (경기 시작 체력에서 뺀다)
} Player;

#define MAX_ROSTER 12
enum { DEF_PERIMETER, DEF_ROTATION, DEF_MIDUP, DEF_COUNT };
enum { RCV_3, RCV_4, RCV_5, RCV_COUNT };
enum { ROUTE_AUTO, ROUTE_WING, ROUTE_MIDDLE, ROUTE_BACK, ROUTE_COUNT };
// 공격 코스 지시 (2026-12-23 사용자 "공격 작전에도 목적타나 길게 보내기 페인트 금지 그런 옵션"). 0 은 모두 선수에게 맡김
enum { CRS_AUTO, CRS_CROSS, CRS_LINE, CRS_DEEP, CRS_COUNT };      // 크로스 / 직선 / 길게(엔드라인 앞)
enum { TIP_AUTO, TIP_BAN, TIP_MORE, TIP_COUNT };                    // 연타·페인트: 금지 / 자주
enum { BVS_AUTO, BVS_THROUGH, BVS_TOOL, BVS_COUNT };                // 블로커 앞에서: 뚫기 / 손에 맞혀 내보내기
enum { ROUGH_AUTO, ROUGH_SAFE, ROUGH_HARD, ROUGH_COUNT };           // 나쁜 토스: 안전하게 넘기기 / 그래도 강타
enum { COVER_32, COVER_23, COVER_MIN, COVER_COUNT };

typedef struct {
    const char *name;
    uint8_t tactics, motivation;
    float serve_risk;
    bool serve_weak;           // true: 약한 리시버 목적타 / false: 분산
    float tempo, ace_reliance;
    bool block_commit;         // false: 리드 / true: 커밋
    bool serve_ace;            // 상대 에이스에게 서브해 다음 공격을 늦춘다 (지금은 상대 감독만: 파스프링스)
    bool read_course;          // 블로커가 길을 좁히고 남은 길목에 수비가 선다: 끝까지 보기만 하는 때가 줄고 코스를 더 정확히 읽는다 (파스프링스)
    uint8_t defense;           // 수비 대형: DEF_PERIMETER(2-0-4) / DEF_ROTATION(2-1-3) / DEF_MIDUP(6번 업)
    uint8_t receive;           // 서브 리시브 인원: RCV_3(리베로+아웃사이드) / RCV_4 / RCV_5(세터 빼고 전원, W)
    uint8_t route;             // 공격 루트: ROUTE_AUTO / ROUTE_WING(측면) / ROUTE_MIDDLE(중앙 속공·시간차) / ROUTE_BACK(파이프·백어택)
    uint8_t cover;             // 공격 커버: COVER_32 / COVER_23 / COVER_MIN — 블로킹에 막힌 공을 받아 내는 대형
    uint8_t course, tips, versus, rough;   // CRS_* / TIP_* / BVS_* / ROUGH_*
    uint8_t aim;               // 공격 목적타: 노릴 상대 수비수의 명단 번호 + 1 (0 = 없음). 경기마다 새로 정한다
    int timeout_run;
    float sub_energy;
    // 경기 중 분석
    int focus;
    bool focus_manual;
    uint8_t opp_kills[MAX_ROSTER];
    uint8_t evidence[MAX_ROSTER][H_COUNT];
    uint16_t known[MAX_ROSTER];
    // 버릇 싸움 (2026-12-27 사용자 "습관 밝혀내고 활용하게 하는 방향이 좀 약하네"). 선수는 명단 번호 + 1, 0 = 없음. 경기마다 새로 정한다
    bool watch_manual;         // 감독이 직접 고른 지켜보기 (아니면 코치가 고른다)
    uint8_t watch;             // 지켜보는 상대 선수: 그 선수의 버릇은 훨씬 빨리 드러난다
    uint8_t ctr_pi, ctr_h;     // 대비하는 상대 버릇 하나: 맞으면 크게 막고 다르게 오면 뚫린다
    uint8_t ctr_hit, ctr_miss; // 그 대비가 맞은 횟수, 빗나간 횟수
    uint8_t hold;              // 버릇을 참는 우리 선수 (코치가 알아서 정한다): 버릇이 거의 안 나오지만 신경 쓰느라 조금 약해진다
} Coach;

typedef struct {
    const char *name, *short_name;
    uint8_t rgb[3], rgb2[3], lib_rgb[3], hair[3];
    Player roster[MAX_ROSTER];
    int n;
    int starters[6];
    int libero;
    bool away;                 // 원정복: 색이 겹쳐 필드 선수와 리베로가 옷 색을 맞바꿔 입는다
    bool lineup_fixed;         // 감독이 선발을 정했다: 세트 시작 때 더 나은 벤치 선수로 바꿔 세우지 않는다
    Coach coach;
    float staff[A_COUNT];      // 코치진 보너스
    const char *staff_desc;
    int timeouts_left, subs_left;
} Team;

float player_fatigue(const Player *p);
float player_rating(const Player *p, int attr, float pressure);
float player_noise(const Player *p);
float player_attack_reach(const Player *p);
float player_block_reach(const Player *p);
void player_spend(Player *p, float amount, float team_bonus);
void player_rest(Player *p, float amount);
void player_add_conf(Player *p, float v);
int player_ovr(const Player *p);
const char *serve_name(int style);
const char *pos_name(int pos);

void build_teams(Team *t0, Team *t1);
enum { OPP_HANBIT, OPP_PRO, OPP_HAEGANG, OPP_PNK2, OPP_HANBIT2, OPP_STEEL, OPP_GRN, OPP_PAS, OPP_COUNT };   // 끝에만 더한다 (저장에 번호가 들어간다)
enum { RCT_SEOYEON, RCT_JIA, RCT_HAESOL, RCT_HAYUN, RCT_COUNT };
void build_story_team(Team *t);              // 스토리 모드 우리 팀 (언더독)
void build_story_opp(Team *t, int opp);      // 스토리 모드 상대 팀
void build_recruit(Player *p, int id);       // 영입 선수 (RCT_*) 한 명
