// 매치 엔진 (Godot 프로토타입 match_engine.gd 의 C 포팅)
#pragma once
#include "common.h"

enum { BK_SERVE, BK_PASS, BK_DIG, BK_SET, BK_ATTACK, BK_BLOCK, BK_TOUCH, BK_FREE, BK_DEFLECT, BK_LAND };
enum { HL_NONE, HL_SPIKE, HL_ACE, HL_BLOCK, HL_DIG };
enum { AK_LEFT, AK_RIGHT, AK_QUICK, AK_PIPE, AK_BACK, AK_DUMP };
enum { SH_POWER, SH_ROLL, SH_TIP, SH_TOOL, SH_PUSH };

// 동작 종류: 어떤 공격·토스·리시브·디그인지는 엔진이 정해 비트에 적고, 화면은 그대로 보여 준다 (서브는 Rally.serve_style)
enum { MV_NONE, MV_SPIKE, MV_ROLL, MV_TIP, MV_BACKATK, MV_QUICK, MV_PUSH, MV_DUMP,
       MV_SET_BACK, MV_SET_HIGH, MV_SET_FAST, MV_JSET_BACK, MV_JSET_HIGH, MV_JSET_FAST,
       MV_RCV_LOW, MV_RCV_MID, MV_RCV_HIGH, MV_OVERHAND, MV_DIVE, MV_RUNBACK, MV_COUNT };
typedef struct { int8_t team, pi; V3 to; uint8_t mv, face; } Move;
// 속고 속이기: 블로커는 토스가 갈 곳을, 후위 수비는 코스를 미리 찍는다. 세터와 공격수는 그 반대를 노린다
enum { LEAN_NONE, LEAN_CROSS, LEAN_LINE, LEAN_FRONT };                 // 크로스 / 직선 / 앞(페인트·연타)
#define TXT_LEN 112      // 중계 문구 한 줄 (바이트). 이름이 긴 선수 둘이 나와도 다 들어가야 한다: make -C native text-check
enum { DUEL_BLK_READ = 1, DUEL_BLK_BEAT = 2, DUEL_DEF_READ = 4, DUEL_DEF_WRONG = 8, DUEL_FEINT = 16 };

typedef struct {
    uint8_t kind;
    int8_t team, pi;
    V3 to;
    bool has_from;
    V3 from;
    float dur, peak, wobble;
    char txt[TXT_LEN];
    uint8_t hl;
    float hlp;
    Move moves[3];
    uint8_t nmoves;
    int8_t blk_team;
    int8_t blk[3];
    uint8_t nblk;
    int8_t shot, akind;     // 공격 비트: 기술(SH_*) / 세트·공격 비트: 공격 종류(AK_*) — 화면 동작용
    int8_t decoy, fool;     // 토스 비트: 미끼로 속공처럼 뜨는 우리 미들 / 거기에 속아 같이 뜬 상대 블로커 (없으면 -1)
    int8_t late, guess;     // 토스 비트: 엉뚱한 곳을 찍고 움직인 블로커 / 찍은 곳 (0 왼쪽 1 가운데 2 오른쪽, 때리는 팀 기준. -1 없음)
    int8_t lean;            // 토스 비트: 수비가 찍고 기운 코스 (LEAN_*)
    uint8_t duel;           // 공격 비트: 속고 속인 결과 (DUEL_* 비트)
    uint8_t mv, face;       // 동작 종류(MV_*) / 몸을 날리는 방향: 0 네트 쪽, 1 네트 쪽 위, 3 뒤쪽 위, 4 뒤, 5 뒤쪽 아래, 7 네트 쪽 아래
} Beat;

#define MAX_BEATS 100

typedef struct {
    int lineup[2][7];          // [팀][자리 1~6] → 로스터 인덱스
    int server, serving, serve_style, routine;
    V3 serve_pos, serve_contact;
    int winner, exchanges;
    char summary[TXT_LEN];
    Beat beats[MAX_BEATS];
    int nbeats;
} Rally;

enum { EV_TIMEOUT, EV_SUB, EV_SCOUT, EV_ORDER };
typedef struct { uint8_t type; int8_t team; int8_t p_out, p_in; char text[TXT_LEN]; } Event;

enum { O_FEED, O_TEMPO, O_SERVE_TARGET, O_SERVE_SAFE, O_SERVE_HARD, O_COUNTER, O_FOCUS, O_DIG_UP, O_MOOD, O_FAKE, O_AIM, O_DEEP, O_NOTIP, O_TOOL, O_COUNT };
typedef struct {
    uint8_t id;
    int8_t pi, habit;
    int dur;
    const char *cat;
    char title[80];
    char desc[144];
    char risk[104];
} Card;
typedef struct { bool active; int8_t pi, habit; int left, hits, hit_rally; } Order;
typedef struct { bool timeout; char title[64]; Card cards[3]; int ncards; } Decision;
typedef struct { bool set_end, match_end; int set_winner; bool side_switch; } PointInfo;   // side_switch: 5세트 8점 코트 교대

// 선수 교체. 규칙: 세트당 6번, 나간 선수는 자기 대신 들어온 선수와만 다시 바뀌고 한 세트에 한 번뿐, 리베로는 따로
enum { SK_NOW, SK_SERVE, SK_BLOCK, SK_DEF, SK_COUNT };   // 지금 / 서브 때 / 전위 블로킹 때 / 후위 수비 때
enum { SUB_OK, SUB_NONE_LEFT, SUB_NOT_ON, SUB_NOT_BENCH, SUB_DONE, SUB_PAIR, SUB_WHY_COUNT };
typedef struct { int8_t out, in; uint8_t from; bool on, active, done; } SubPlan;   // 예약 교체. from: 어느 팀이든 이 점수부터, active: 들어가 있다, done: 이번 세트에 썼다

typedef struct {
    Team teams[2];
    bool switched5;            // 5세트 8점 코트 교대를 했나
    int lineup[2][6];
    int serving, first_server;
    int score[2], sets[2];
    int set_scores[5][2];
    int nsets;
    int set_no;
    bool finished;
    int winner;
    int run[2];
    int last_kill[2];
    // 랠리 계산 중
    Rally *cur;
    int court[2][7];
    int hl_beat;
    float hl_best;
    int avoid;
    // 이벤트
    Event events[16];
    int nevents;
    // 감독 지시 (플레이어 개입)
    uint8_t human_mask;              // 사람 감독이 맡은 팀 (비트 0·1). 0 이면 두 팀 다 AI, 3 이면 사람끼리
    Order orders[2][O_COUNT];
    int rally_no;
    uint32_t offered[2];
    int plan_zone[2], plan_pi[2];   // 작전판 서브 목표 (-1 = 자동)
    int last_sub[2];                // 마지막 교체한 랠리 번호
    int8_t sub_pair[2][MAX_ROSTER];  // 이번 세트에 짝이 된 선수 + 1 (0 없음)
    uint8_t sub_used[2][MAX_ROSTER]; // 1 한 번 바뀜, 2 되돌아와 더는 못 바꿈
    int8_t sub_req[2][2];            // 감독이 지금 바꾸라고 한 것 {나갈, 들어올} + 1 (0 없음): 다음 랠리 전에
    SubPlan sub_plan[2][SK_COUNT];
    float seen[2][3];                // 이 팀의 요즘 토스 버릇 (0 왼쪽 1 가운데 2 오른쪽, 합 1): 상대 블로커가 이걸 보고 찍는다
    float shot_seen[2][MAX_ROSTER][3];   // 선수마다 요즘 때린 코스 (크로스·직선·앞): 상대 수비가 이걸 보고 기운다
    float aim_seen[2];               // 공격 목적타를 요즘 얼마나 몰아 썼나 (0~1): 상대가 알아채고 그쪽을 도와준다
    bool sub_manual[2];              // 사람이 맡은 팀의 자동 교체(체력·부진)를 끈다
} Match;

extern const V2 BASE[7];

void match_init(Match *m, uint32_t seed);
void match_init_teams(Match *m, const Team *a, const Team *b, uint32_t seed);
void match_sim_rally(Match *m, Rally *r);
PointInfo match_apply_point(Match *m, int w);
int match_coach_decisions(Match *m, Event *out, int max);
bool match_check_decision(Match *m, int t, Decision *d);   // t: 지시를 고를 사람 감독의 팀
static inline bool match_is_human(const Match *m, int t) { return m->human_mask >> t & 1; }
int match_sub_check(const Match *m, int t, int out, int in);   // SUB_OK 또는 안 되는 까닭
int match_sub_skill(const Match *m, int t, int pi, int kind);   // 그 역할의 능력 (교체 화면·감독 판단 공통)
void match_apply_order(Match *m, int t, const Card *c);
int match_point_team(const Match *m);
const char *match_point_state(const Match *m);
void match_court_of(const Match *m, int team, int out[7]);
void match_mvp(const Match *m, int *team, int *pi);
V3 match_world(int team, float d, float zf, float y);
void match_formation_spots(const Match *m, int team, V2 out[MAX_ROSTER], bool has[MAX_ROSTER]);
bool coach_knows(const Coach *c, int pi, int habit);
int match_habit_need(const Coach *c);                          // 버릇 하나를 간파하는 데 필요한 단서 수
void coach_counter(Coach *c, int pi, int habit);             // 상대 버릇 하나에 대비한다 (pi -1: 그만)
bool habit_holdable(int h);                                  // 참으라고 시킬 수 있는 버릇인가
V2 match_receive_spot(const Match *m, int team, int pi);
enum { ST_WAIT, ST_ATTACK, ST_DEFEND };
V2 match_stand(const Match *m, int team, int pi, int state, float ay);   // 지금 서 있는 자리 (엔진·화면 공통)
V2 match_lean(const Match *m, int team, int pi, V2 at, int lean, float ay);   // 코스를 찍고 기운 자리 (엔진·화면 공통)
// 방금 공을 받은 선수에게 올리는 토스 (규격 E8): 받은 자세에서 일어서는 시간(초)과 뛰는 빠르기. 엔진(toss_need)·화면·검사가 같은 값을 쓴다
#define RISE_PASS_LOW 0.40f     // 리시브: 낮게 받았다
#define RISE_PASS     0.22f     // 리시브: 그 밖
#define RISE_DIG_DIVE 0.70f     // 디그: 몸을 날렸다·뒤로 달려가 받았다
#define RISE_DIG_LOW  0.50f     // 디그: 낮게 받았다 (블로킹 맞고 떨어진 공 포함)
#define RISE_DIG      0.24f     // 디그: 그 밖
#define TOSS_RUN_SPEED 8.2f     // 일어선 뒤 뛰는 빠르기 (m/s)
#define TOSS_RUN_START 0.41f    // 발을 떼어 속력이 붙는 데 드는 시간
#define TOSS_RUN_SHARE 0.9f     // 토스가 떠 있는 시간 가운데 뛰는 데 쓰는 몫 (나머지는 동료를 비켜 도는 여유)
#define TOSS_HIGH 1.30f         // 받은 선수가 올 때까지 가장 높이 띄운 토스 (초). 이보다 더 필요하면 화면이 공격 지점을 선수 쪽으로 당긴다
V2 match_defend(const Match *m, int team, int pi, float ay, float move_t, int lean);   // 상대 공격이 맞는 순간 서 있는 자리: 토스가 떠 있던 시간만큼만 옮기고 찍은 코스로 기운다 (엔진·화면·검사 공통)
V2 match_def_spot(const Match *m, int team, int slot);
int match_def_slot(const Match *m, int team, int pi);    // 수비 때 서는 자리 번호 (후위는 역할로: 세터·아포짓 1, 리베로·미들 5, 아웃사이드 6)   // 수비 대형에서 후위 자리(1 오른쪽·5 왼쪽·6 가운데)·전위(2~4, 블로킹 안 뜬 선수)가 서는 곳 (코트 좌표)   // 서브 리시브 대형에서 서는 자리 (코트 좌표)
extern int match_swap;   // 코트 방향: 0 = 팀0 왼쪽, 1 = 팀0 오른쪽 (세트마다 바뀌고 5세트는 8점에서)
