// 위 화면 TV 중계: 엔진이 만든 비트를 재생한다. 사이드 하이 앵글 카메라가 공을 따라 좌우로 팬.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "r3d.h"
#include "sprite_data.h"
#include "spr_store.h"
#include "strutil.h"
#include "ui.h"
#include "view.h"
#include "portrait.h"
#include "bg_data.h"
#include "cut_data.h"
#include <nds.h>
#include <stdlib.h>

#define W 256.0f
#define H 192.0f
#define CAM_Z (-10.7f)
#define CAM_H 11.9f
// 높이 과장: 선수를 실제의 약 1.43배(BODY_SCALE×텍셀 기준)로 그리므로 높이(네트·공·점프)도 화면에서 1.35배로 키운다.
// 2026-12-06 사용자 "점프를 좀 더 시원하게, 블록 위치 고려해서 네트 높이": 높이가 실제 그대로면 블로킹 때 엉덩이까지
// 네트 위로 올라가고 스파이크 타점에 거의 서서 손이 닿았다. 엔진(2.24m 네트·타점)은 실제 값 그대로, 화면 투영만 세로로 늘린다
#define H_K 1.35f
#define FOCAL 240.0f
#define CX 128.0f
#define CY 113.0f
#define MAX_RUN 8.5f      // 최고 속력 m/s (스프린트·다이빙 직전)
#define ACCEL 20.0f       // 가속·감속 m/s²
#define WALK_MAX 3.0f     // 이 속력 아래는 걷기 프레임
#define JUMP_DUR 0.62f
#define JUMP_H 0.85f
// v0.3 코드 연출 (docs/PLAN_v0.3.0.md 축 A): 그림 없이 사각형 네 꼭짓점만 바꿔 몸을 기울이고 누르고 늘인다.
// 과하면 만화 같아지므로 세기는 이 상수들로만 조절한다
#define LEAN_K 0.0065f    // 가속도(m/s²) → 기울기(키 대비 머리 쪽 밀림 비율)
#define LEAN_MAX 0.13f    // 최대 기울기 (키의 13% ≈ 7.5°)
#define SQ_PRE 0.07f      // 도약 직전 눌림
#define SQ_UP 0.06f       // 떠오를 때 늘어남
#define SQ_LAND 0.10f     // 착지 눌림 (점프 높이 0.85m 기준)
// 점프 높이 곡선: 실제 체공과 같은 포물선 (예전 사인 곡선). 접촉 시각 계산·그리기·리플레이가 모두 이 함수를 쓴다
static inline float jump_curve(float u) { return u <= 0 || u >= 1 ? 0 : 4.0f * u * (1.0f - u); }
#define CUT_DUR 2.1f
#define T_IMP 1.2f
#define ARENA_OFF 60.0f   // 경기 관중석 배경을 캔버스에서 내려 그리는 양 (view_cam 과 mkbg.py ARENA_SHIFT 가 함께 맞춘다)

enum { PH_SETUP, PH_PLAY, PH_CUT, PH_AFTER, PH_SETBREAK, PH_TIMEOUT, PH_DECIDE, PH_END, PH_SUB };

typedef struct {
    bool on, run;
    V3 pos, home, to;
    float spd, hold, jt, jd, jh;   // jh: 이번 점프 높이 (m)
    float cs;          // 지금 속력 (m/s): 가속·감속으로 변한다
    // 동작
    int an;            // 진행 중인 동작 (AN_*), 0이면 이동·대기
    float at;          // 동작 시각 (공 접촉 = 0, 그 전은 음수)
    float dist;        // 걸은 거리 (달리기 프레임)
    V3 last;
    float vx, vz;
    bool leaving;      // 교체돼 나가는 중 (교체 장면 동안만 그린다)
    float hair_a, hair_w;   // 포니테일 흔들림 (스프링)
    uint8_t facing;    // 공을 다룰 때 보는 방향 0~7: 0 E(네트 쪽) 1 NE 2 N(등) 3 NW 4 W 5 SW 6 S(카메라) 7 SE (docs/POSE_CATALOG.md 1절)
    bool gait_moving;  // 느린 걸음의 시작·정지 경계에서 서기 자세가 끼어들지 않게 유지
    uint8_t gait_kind; // 0 걷기, 1 조깅, 2 달리기. 속도 경계에서 그림이 반복 교체되지 않게 유지
    bool gait_away;    // 이동의 좌우 방향도 작은 속도 흔들림만으로 뒤집지 않는다
    float wpx;         // 그리는 폭 (정수 픽셀, 0.6픽셀 넘게 바뀔 때만 갱신 — draw_player)
    float lean, lean_w, pvx;   // 가감속 기울기 (스프링): 기울기·그 속도·지난 프레임 vx
    float land_t;      // 착지 뒤 지난 시간 (착지 눌림), 9 = 없음
    float land_k;      // 이번 착지 눌림 세기 (점프 높이 비례)
    bool toucher;      // 이 동작으로 실제로 공을 만진다 (못 받는 공에 날리는 다이빙은 false)
    float need_max;    // 계측: 이번 접촉까지 맞추느라 낸 가장 빠른 속력
    V3 ap;             // 득점 뒤(PH_AFTER) 서 있을 자리: 처음엔 공이 떨어진 순간의 자리, 이긴 팀은 모이는 자리
    uint8_t react;     // 득점 뒤 반응: 0 아직, 1 환호·실망함, 2 모여서 하이파이브함
} PState;

// 선수마다 다른 쿠세: 이름에서 정해지는 버릇 + 능력치(스피드)에서 정해지는 달리기 속력
typedef struct { float run, bob_hz, bob_amp, pause, sway, jump, lean, bounce, cheer2, cheer_jump, sad; } Quirk;
static Quirk quirk_of(const Player *p) {
    uint32_t h = 2166136261u;
    for (const char *c = p->name; *c; c++) h = (h ^ (uint8_t)*c) * 16777619u;
    Quirk q;
    q.run = 7.3f + p->a[A_SPEED] * 0.016f;                       // 스피드 40 → 7.9, 85 → 8.7 m/s
    q.bob_hz = 2.0f + (h & 15) * 0.08f;                          // 서 있을 때 위아래 흔들림 빠르기
    q.bob_amp = 0.6f + ((h >> 4) & 15) * 0.05f;
    q.pause = ((h >> 8) & 3) * 0.12f;                            // 서브 전에 공을 쥐고 잠깐 멈추는 시간
    q.sway = ((h >> 10) & 7) * 0.12f - 0.4f;                     // 몸 흔들림 위상 차
    // v0.3 선수별 동작 변주 (PLAN 축 D-1): 공에 맞추지 않는 점프(블로킹·환호)는 점프력대로,
    // 가감속 기울기는 사람마다 0.8~1.2배 (공에 맞추는 점프는 공 높이가 정하므로 그대로)
    q.jump = clampf(0.85f + p->a[A_JUMP] * 0.0027f, 0.92f, 1.12f);   // 점프 40 → 0.96, 70 → 1.04, 95 → 1.11
    q.lean = 0.8f + ((h >> 13) & 7) * (0.4f / 7);
    // 서브 전 공 튕기기 박자 (횟수는 엔진의 서브 루틴 데이터): 한 번에 0.36~0.48초
    q.bounce = 0.36f + ((h >> 16) & 7) * (0.12f / 7);
    // 득점 뒤 반응 성향: 환호 두 종류 중 어느 쪽을 자주 하나, 환호하며 뛰는가, 실점에 실망을 드러내는가(침착성 낮을수록)
    q.cheer2 = 0.2f + ((h >> 19) & 3) * 0.2f;                                  // 0.2~0.8
    q.cheer_jump = 0.25f + ((h >> 21) & 3) * 0.2f;                             // 0.25~0.85
    q.sad = clampf(0.75f + (60 - p->a[A_COMPOSURE]) * 0.008f, 0.35f, 0.95f);   // 침착성 60 → 0.75
    return q;
}

// ─────────────────────────────── 동작 표 (공 접촉 시각 기준 키프레임)
typedef struct { float t; uint8_t f; } KF;
typedef struct { const KF *k; uint8_t n; float end; } AnimDef;
enum {
    AN_NONE, AN_PASS, AN_PASSSIDE, AN_OVERPASS, AN_DIG, AN_DIVE, AN_SET, AN_BACKSET, AN_JUMPSET, AN_UNDERSET,
    AN_SPIKE, AN_QUICK, AN_TIP, AN_ROLL, AN_PUSH, AN_DUMP_TIP, AN_DUMP_PUSH, AN_BLOCK, AN_SOFTBLOCK,
    AN_SERVE_SPIKE, AN_SERVE_JF, AN_SERVE_FLOAT, AN_CHEER, AN_CHEER2, AN_SAD, AN_HUDDLE,
    AN_DIGKNEE, AN_DIGLOW, AN_DIGSIDE, AN_DIGHIGH, AN_DIVEROLL, AN_PANCAKE, AN_HIFIVE, AN_PASSLOW, AN_PASSCHEST, AN_COUNT
};
#define K(...) (const KF[]){__VA_ARGS__}
#define AD(arr, end) {arr, sizeof(arr) / sizeof(KF), end}
static const KF k_pass[] = {{-0.3f, FR_DIG0}, {-0.2f, FR_DIG_MID1}, {-0.07f, FR_DIG_MID2}, {0, FR_DIG1}, {0.12f, FR_DIG_FOLLOW}, {0.3f, FR_DIG_RECOVER}};
static const KF k_passside[] = {{-0.4f, FR_DIG0}, {-0.3f, FR_PASSSIDE}, {0.05f, FR_PASS1}};
static const KF k_overpass[] = {{-0.3f, FR_OVERPASS}};
static const KF k_dig[] = {{-0.3f, FR_DIG0}, {-0.2f, FR_DIG_MID1}, {-0.07f, FR_DIG_MID2}, {-0.02f, FR_DIG1}, {0.12f, FR_DIG_FOLLOW}, {0.3f, FR_DIG_RECOVER}};
static const KF k_dive[] = {{-0.35f, FR_DIVE0}, {-0.22f, FR_DIVE_PUSH}, {-0.175f, FR_DIVE_PUSH_DIVE_FLIGHT}, {-0.13f, FR_DIVE_FLIGHT}, {-0.04f, FR_DIVE1}, {0.22f, FR_DIVE_LAND}, {0.48f, FR_DIVE2}, {0.72f, FR_READY0}};
static const KF k_set[] = {{-0.3f, FR_SET0}, {-0.2f, FR_SET_RAISE}, {-0.08f, FR_SET_CATCH}, {-0.02f, FR_SET1}, {0.1f, FR_SET_FOLLOW}, {0.19f, FR_SET_FOLLOW_SET_RECOVER}, {0.28f, FR_SET_RECOVER}};
static const KF k_backset[] = {{-0.3f, FR_SET0}, {-0.16f, FR_SET0_BACKSET}, {-0.02f, FR_BACKSET}};
static const KF k_jumpset[] = {{-0.3f, FR_SET0}, {-0.2f, FR_SET_RAISE}, {-0.08f, FR_SET_CATCH}, {-0.02f, FR_SET1}, {0.1f, FR_SET_FOLLOW}, {0.28f, FR_LAND}};
static const KF k_underset[] = {{-0.25f, FR_PASS0}, {0.0f, FR_UNDERSET}};
static const KF k_spike[] = {{-0.85f, FR_APPR0}, {-0.55f, FR_APPR1}, {-0.45f, FR_APPR1_JUMPUP}, {-0.34f, FR_JUMPUP}, {-0.27f, FR_JUMPUP_BACKSWING}, {-0.2f, FR_BACKSWING}, {-0.12f, FR_SPIKE_ELBOW}, {-0.06f, FR_SPIKE_ACCEL}, {-0.03f, FR_HIT}, {0.1f, FR_FOLLOW}, {0.28f, FR_SPIKE_LAND}};
static const KF k_quick[] = {{-0.45f, FR_APPR1}, {-0.385f, FR_APPR1_JUMPUP}, {-0.32f, FR_JUMPUP}, {-0.24f, FR_JUMPUP_BACKSWING}, {-0.16f, FR_BACKSWING}, {-0.10f, FR_SPIKE_ELBOW}, {-0.06f, FR_SPIKE_ACCEL}, {-0.03f, FR_HIT}, {0.1f, FR_FOLLOW}, {0.28f, FR_SPIKE_LAND}};
static const KF k_tip[] = {{-0.85f, FR_APPR0}, {-0.55f, FR_APPR1}, {-0.45f, FR_APPR1_JUMPUP}, {-0.34f, FR_JUMPUP}, {-0.27f, FR_JUMPUP_BACKSWING}, {-0.2f, FR_BACKSWING},
                           {-0.05f, FR_TIP}, {0.2f, FR_LAND}};
static const KF k_roll[] = {{-0.85f, FR_APPR0}, {-0.55f, FR_APPR1}, {-0.45f, FR_APPR1_JUMPUP}, {-0.34f, FR_JUMPUP}, {-0.27f, FR_JUMPUP_BACKSWING}, {-0.2f, FR_BACKSWING},
                            {-0.05f, FR_ROLLSHOT}, {0.2f, FR_LAND}};
static const KF k_push[] = {{-0.85f, FR_APPR0}, {-0.55f, FR_APPR1}, {-0.45f, FR_APPR1_JUMPUP}, {-0.34f, FR_JUMPUP}, {-0.15f, FR_BLOCK0},
                            {-0.04f, FR_PUSH}, {0.2f, FR_LAND}};
static const KF k_dump_tip[] = {{-0.3f, FR_JUMPSET0}, {-0.05f, FR_TIP}, {0.22f, FR_LAND}};
static const KF k_dump_push[] = {{-0.3f, FR_JUMPSET0}, {-0.05f, FR_PUSH}, {0.22f, FR_LAND}};
static const KF k_block[] = {{-0.45f, FR_BLOCKREADY}, {-0.35f, FR_BLOCK_CROUCH}, {-0.22f, FR_BLOCK0}, {-0.05f, FR_BLOCK1}, {0.13f, FR_BLOCK_FALL}, {0.3f, FR_BLOCK_LAND}};
static const KF k_softblock[] = {{-0.45f, FR_BLOCKREADY}, {-0.35f, FR_BLOCK_CROUCH}, {-0.22f, FR_BLOCK0}, {-0.05f, FR_SOFTBLOCK}, {0.13f, FR_BLOCK_FALL}, {0.3f, FR_BLOCK_LAND}};
static const KF k_serve_spike[] = {{-0.8f, FR_STOSS}, {-0.55f, FR_APPR0}, {-0.42f, FR_APPR1}, {-0.32f, FR_SJUMPBACK},
                                   {-0.04f, FR_SJUMPHIT}, {0.12f, FR_FOLLOW}, {0.3f, FR_LAND}};
static const KF k_serve_jf[] = {{-0.62f, FR_FTOSS}, {-0.48f, FR_APPR0}, {-0.39f, FR_APPR1}, {-0.33f, FR_APPR1_JUMPUP}, {-0.25f, FR_SJUMPBACK},   // 걸음·도약을 거쳐 (웅크림만 0.1초 끼면 눕는 것처럼 보였다)
                                {-0.03f, FR_FHIT}, {0.2f, FR_LAND}};
static const KF k_serve_float[] = {{-0.5f, FR_FTOSS}, {-0.05f, FR_FHIT}};
static const KF k_cheer[] = {{0.0f, FR_CHEER0}, {0.4f, FR_CHEER1}, {0.8f, FR_CHEER2}};
static const KF k_cheer2[] = {{0.0f, FR_CHEER2}, {0.45f, FR_CHEER1}, {0.9f, FR_CHEER0}};
static const KF k_sad[] = {{0.0f, FR_SAD0}, {0.6f, FR_SAD1}};
static const KF k_huddle[] = {{0.0f, FR_HUDDLE}};
static const KF k_digknee[] = {{-0.35f, FR_DIG0}, {-0.22f, FR_DIG_MID1}, {-0.12f, FR_DIGKNEE}};
static const KF k_diglow[] = {{-0.35f, FR_DIG0}, {-0.2f, FR_DIG_MID1}, {-0.06f, FR_DIGLOW}};
static const KF k_digside[] = {{-0.4f, FR_DIG0}, {-0.3f, FR_SIDE0}, {-0.12f, FR_DIGSIDE0}, {0.05f, FR_DIGSIDE1}};
static const KF k_dighigh[] = {{-0.4f, FR_DIG0}, {-0.3f, FR_DIGHIGH0}, {0.0f, FR_DIGHIGH1}};
static const KF k_diveroll[] = {{-0.35f, FR_DIVE0}, {-0.22f, FR_DIVE_PUSH}, {-0.175f, FR_DIVE_PUSH_DIVE_FLIGHT}, {-0.13f, FR_DIVE_FLIGHT}, {-0.04f, FR_DIVE1}, {0.22f, FR_DIVE_LAND}, {0.38f, FR_ROLL0}, {0.56f, FR_ROLL1}, {0.76f, FR_READY0}};
static const KF k_pancake[] = {{-0.3f, FR_DIVE0}, {-0.20f, FR_DIVE_PUSH}, {-0.05f, FR_PANCAKE}, {0.22f, FR_DIVE_LAND}, {0.45f, FR_DIVE2}, {0.7f, FR_READY0}};
static const KF k_hifive[] = {{0.0f, FR_CHEER1}, {0.35f, FR_IDLE0}};
static const KF k_passlow[] = {{-0.35f, FR_DIG0}, {-0.2f, FR_DIG_MID1}, {-0.1f, FR_DIG_MID2}, {-0.05f, FR_RCVLOW}};      // 무릎 아래 리시브 (그림이 없으면 낮은 디그로 대신)
static const KF k_passchest[] = {{-0.35f, FR_DIG0}, {-0.2f, FR_DIG_MID1}, {-0.1f, FR_DIG_MID2}, {0.0f, FR_RCVCHEST}};   // 가슴 높이 리시브
static const AnimDef ADEF[AN_COUNT] = {
    {0, 0, 0}, AD(k_pass, 0.35f), AD(k_passside, 0.35f), AD(k_overpass, 0.25f), AD(k_dig, 0.75f), AD(k_dive, 1.1f),
    AD(k_set, 0.3f), AD(k_backset, 0.3f), AD(k_jumpset, 0.5f), AD(k_underset, 0.3f),
    AD(k_spike, 0.5f), AD(k_quick, 0.5f), AD(k_tip, 0.45f), AD(k_roll, 0.45f), AD(k_push, 0.45f),
    AD(k_dump_tip, 0.45f), AD(k_dump_push, 0.45f), AD(k_block, 0.55f), AD(k_softblock, 0.55f),
    AD(k_serve_spike, 0.55f), AD(k_serve_jf, 0.45f), AD(k_serve_float, 0.35f),
    AD(k_cheer, 1.25f), AD(k_cheer2, 1.25f), AD(k_sad, 1.3f), AD(k_huddle, 99.0f),
    AD(k_digknee, 0.75f), AD(k_diglow, 0.75f), AD(k_digside, 0.7f), AD(k_dighigh, 0.55f),
    AD(k_diveroll, 1.05f), AD(k_pancake, 1.0f), AD(k_hifive, 0.6f), AD(k_passlow, 0.4f), AD(k_passchest, 0.35f),
};

Match M;
static Rally R;
static PState ps[2][MAX_ROSTER];
int dbg_catch, dbg_net_n, dbg_net_low; float dbg_catch_max, dbg_net_min;   // 계측: 접촉 맞추기가 최고 속력을 넘긴 횟수, 가장 빨랐던 속력 (native/contact_test.c)
static int phase;
static float phase_t, toss_t = -1, tm_, speed = 1, cos_t, sin_t, cam_x;
static bool cut_on = true;
static int bi;
static float bt;
static V3 ball, ball_from, bounce_from, bounce_to;
static V3 ball_vraw;   // 바로 앞 프레임의 실제 공 속도 (득점 뒤 튐 계산용)
static float ball_ang, ball_spin, ball_axis=0.5f;   // 공 표면 회전 각도·속도·화면상 회전축
// 공 찌그러짐: 맞는 순간(또는 바닥에 닿는 순간) 진행 방향으로 납작 → 스프링처럼 출렁이며 복원
static float ball_sq_t = 9, ball_sq_amp, ball_sq_c = 1, ball_sq_s;   // 지난 시간·세기·방향(cos, sin) — 시작할 때 한 번만 계산
static void ball_squash(float amp, float dir) { ball_sq_t = 0; ball_sq_amp = amp; ball_sq_c = cosf(dir); ball_sq_s = sinf(dir); }
#define SQ_LEN 0.14f   // 찌그러짐이 풀리는 시간 (초). 출렁임 파형은 표로 (NDS 는 프레임마다 expf·cosf 를 부르면 느리다)
static float sq_wave[8];
static V2 trail[6];     // 화면 좌표 자취 (속도 방향 계산용)
static V3 trail_w[6];   // 월드 좌표 자취 — 잔상은 이걸 지금 카메라로 투영해서 그린다 (카메라가 움직여도 공 뒤에 붙는다)
static int ntrail;
static char caption[128];   // 자막을 만드는 버퍼(120)보다 커야 한글이 중간에서 안 잘린다
static int caption_team = -1;
static bool caption_gold;
static float caption_t = 99, cheer;
static int since_hl = 99;
static PointInfo pending;
static bool pending_has;
static char banner[4][72];
static int nbanner;
static char point_tag[16];
static int point_tag_team = -1, timeout_team = -1;
static Decision decision;
typedef struct { int team, out, in; } SubShow;
static SubShow subs[4];
static int nsubs;
static bool decision_has;
// 컷인
static int cut_kind, cut_team, cut_pi;
static bool cut_video;          // 스파이크 컷인: 영상(애니 컷신)으로
static int cut_video_frame = -1;
static bool crowd_force;         // 관중 배경을 다시 그려야 한다 (영상이 덮었다)
static bool bounce_frame;
static int16_t slot_frame[SLOT_TOTAL];   // VRAM 칸마다 지금 올라가 있는 프레임
static void slots_reset(void);
static float cut_t;
static float lines_[34][4];

// ─────────────────────────────── 투영

// ── 카메라: 원근 투영(팬) 뒤에 초점 기준 2D 줌. 관중 배경(BG3)도 같은 줌으로 맞춘다.
#define ZOOM_K 1.35f   // 카메라 줌 배율 (2026-11-26 사용자 "줌 키워": 휴대기 사진 빌드처럼 1.35. 1.15 는 코트가 넓어 보였고, 1.0 은 관중 배경 끝이 보인다)
static float zoom = 1.0f, shake_amt;
static V3 ball_prev, ball_v;   // 카메라가 공 진행 방향을 미리 본다
static float hitstop, impact_t;   // 타격 순간 정지(히트스톱)·임팩트 효과 남은 시간
static V3 impact_at;
static V3 focus = {0, 0, 4.5f};
static V2 pf;                 // 줌 전 화면에서 초점 위치 (프레임마다 갱신)
static V2 shake_off;
static float camera_guard_x, camera_guard_y, camera_frame_dt=1.0f/60.0f;
static bool stage_on;   // 무대 모드 (스토리 장면)
static bool replay_on;
#define SCR_CX 128.0f
#define SCR_CY 112.0f

static V3 proj_base(V3 p) {
    float dz = p.z - CAM_Z, dy = p.y * H_K - CAM_H;
    float depth = maxf(dz * cos_t - dy * sin_t, 0.5f);
    float vert = dz * sin_t + dy * cos_t;
    float k = FOCAL / depth;
    return v3(CX + (p.x - cam_x) * k, CY - vert * k, k);
}

static V3 proj(V3 p) {
    V3 b = proj_base(p);
    return v3(SCR_CX + (b.x - pf.x) * zoom + shake_off.x, SCR_CY + (b.y - pf.y) * zoom + shake_off.y, b.z * zoom);
}

// 빠른 좌우 이동과 낮은 공을 놓치지 않도록 실제 화면 여백을 확인한다.
static void camera_keep_ball(void) {
    float desired=0, desired_x=0, sx=0, sy=0, floor_y=0;
    // 공을 들고 걷거나 드리블할 때는 몸통을 따라가는 중계 초점을 쓴다.
    // 걷기 손 프레임의 교체와 바닥 드리블을 빠른 공으로 해석해 화면을 흔들지 않는다.
    const PState *server=&ps[R.serving][R.server];
    bool airborne_serve=phase==PH_SETUP && toss_t>=0 &&
        (server->an==AN_SERVE_SPIKE || server->an==AN_SERVE_JF || server->an==AN_SERVE_FLOAT);
    bool setup_body=phase==PH_SETUP && !airborne_serve;
    bool track=phase==PH_PLAY || phase==PH_SETUP;
    if(track) {
        V3 subject=setup_body?v3(server->pos.x,1.15f,server->pos.z):ball;
        V3 b=proj_base(subject);
        sx=SCR_CX+(b.x-pf.x)*zoom;
        sy=SCR_CY+(b.y-pf.y)*zoom;
        desired=sy-clampf(sy,44.0f,140.0f);
        if(setup_body) {
            // 드리블의 최저점을 고정 기준으로 사용해 공이 튈 때마다 카메라가 오르내리지 않게 한다.
            V3 low=proj_base(v3(server->pos.x,0.11f,server->pos.z));
            floor_y=SCR_CY+(low.y-pf.y)*zoom;
            desired=maxf(desired,floor_y-146.0f);
        }
        // 배속에서도 화면에 보일 진행량을 미리 본다. 리플레이는 보간한 현재 공을 따른다.
        float ahead=replay_on || phase!=PH_PLAY ? 0:minf(0.07f*speed,0.20f);
        V3 next=proj_base(v3(subject.x+clampf(ball_v.x*ahead,-2,2),subject.y,
                             subject.z+clampf(ball_v.z*ahead,-2,2)));
        float lead=clampf((next.x-b.x)*zoom,-40,40);
        float anticipated=sx+lead;
        desired_x=anticipated-clampf(anticipated,56.0f,200.0f);
    }
    camera_guard_x=lerpf(camera_guard_x,desired_x,1-expf(-camera_frame_dt*16.0f));
    camera_guard_y=lerpf(camera_guard_y,desired,1-expf(-camera_frame_dt*10.0f));
    // 안쪽 여백에서 먼저 반응하고, 빠른 공도 바깥쪽 한계 아래로 놓치지 않는다.
    if(track) {
        camera_guard_x=clampf(camera_guard_x,sx-(setup_body?208.0f:232.0f),sx-(setup_body?48.0f:24.0f));
        camera_guard_y=clampf(camera_guard_y,sy-156.0f,sy-(setup_body?56.0f:44.0f));
        if(setup_body)camera_guard_y=maxf(camera_guard_y,floor_y-156.0f);
        if(airborne_serve) {   // 서브 토스: 공만 따라 올라가면 웅크린 서버가 화면 아래에 잘려 누운 것처럼 보였다 → 발도 화면 안에
            V3 f=proj_base(v3(server->pos.x,0,server->pos.z));
            camera_guard_y=maxf(camera_guard_y,SCR_CY+(f.y-pf.y)*zoom-184.0f);
        }
    }
    pf.x+=camera_guard_x/maxf(zoom,0.1f);
    pf.y+=camera_guard_y/maxf(zoom,0.1f);
}

// 실제 화면 동작 기록. 경기 계산은 재실행하지 않고 위치·자세·공만 재생한다.
#define REPLAY_N 96
typedef struct { V3 pos; float jump; int16_t frame; uint8_t on, flip; } ReplayPlayer;
typedef struct { ReplayPlayer players[2][MAX_ROSTER]; V3 ball; float time, zoom, cam, ball_angle, ball_axis; } ReplayFrame;
static ReplayFrame *replay_frames;
static int replay_write, replay_count, replay_first, replay_length, replay_index, replay_points;
static float replay_clock, replay_time, replay_live_zoom, replay_live_cam;
static V3 replay_live_focus;
static int replay_team, replay_player;
static void replay_record(float dt);
static void replay_start(void);
bool view_replay_active(void) { return replay_on; }
void view_replay_skip(void) {
    if (!replay_on) return;
    replay_on = false; focus = replay_live_focus; zoom = replay_live_zoom; cam_x = replay_live_cam;
    replay_count = 0; ntrail = 0;
}

// 하이라이트 컷신 영상 (mkcut 스토리보드): 스파이크·블로킹·디그
typedef struct { const uint16_t *pal; const uint8_t *lz; const uint32_t *off; const int16_t (*key)[4]; int n; } CutVid;
static const CutVid CUTV_SPIKE = {CUT_SPIKE_PAL, CUT_SPIKE_LZ, CUT_SPIKE_OFF, CUT_SPIKE_KEY, CUT_SPIKE_N};
static const CutVid CUTV_BLOCK = {CUT_BLOCK_PAL, CUT_BLOCK_LZ, CUT_BLOCK_OFF, CUT_BLOCK_KEY, CUT_BLOCK_N};
static const CutVid CUTV_DIG = {CUT_DIG_PAL, CUT_DIG_LZ, CUT_DIG_OFF, CUT_DIG_KEY, CUT_DIG_N};
static const CutVid *cutv;

void view_cam(float *z, float *px, float *py) {
    if (stage_on) { *z = 1; *px = 0; *py = 0; return; }
    if (phase == PH_CUT && cut_video) {   // 컷신 카메라: 키의 줌·중심을 BG3 아핀으로
        int k = (int)(cut_t * CUT_FPS);
        if (k >= cutv->n) k = cutv->n - 1;
        float zz = cutv->key[k][1] / 256.0f, cx = cutv->key[k][2] / 8.0f, cy = cutv->key[k][3] / 8.0f + (192 - CUT_H) / 2;
        *z = zz; *px = cx - 128.0f / zz; *py = cy - 96.0f / zz;
        return;
    }
    *z = zoom;
    *px = pf.x - (SCR_CX + shake_off.x) / zoom;
    *py = pf.y - (SCR_CY + shake_off.y) / zoom + ARENA_OFF;   // 경기 배경은 60픽셀 내려 그린다 (관중석이 캔버스 위로 잘리지 않게)
}
static V2 p2(V3 p) { V3 v = proj(p); return v2(v.x, v.y); }
static float depth_of(V3 p) { return (p.z - CAM_Z) * cos_t - (p.y * H_K - CAM_H) * sin_t; }

static V3 arc(V3 a, V3 c, float peak, float t) {
    V3 p = v3_lerp(a, c, t);
    float h = maxf(0, peak - (a.y + c.y) * 0.5f);
    p.y = lerpf(a.y, c.y, t) + 4.0f * h * t * (1 - t);
    return p;
}

static void caption_set(const char *s, int team) {
    str_put(caption, sizeof(caption), s);
    caption_team = team;
    caption_t = 0;
    caption_gold = false;
}

// ─────────────────────────────── 랠리 준비

static int side(int t) { return t ^ match_swap; }   // 이 팀이 지금 서 있는 코트 쪽 (0 왼쪽)

static void formation(int t, int s, V3 out[MAX_ROSTER]) {
    for (int pos = 1; pos <= 6; pos++) {
        int pi = R.lineup[t][pos];
        V2 v = BASE[pos];
        if (t != s) v = match_receive_spot(&M, t, pi);                  // 받는 팀: 감독이 정한 인원의 리시브 대형
        else if (pos >= 2 && pos <= 4) v = v2(1.1f, v.y);               // 서브 팀: 전위는 블로킹 자리
        else if (pos == 5 || pos == 6) v = match_def_spot(&M, t, pos); // 서브 팀 후위: 수비 대형 자리 (1번은 서버)
        out[pi] = match_world(t, v.x, v.y, 0);
    }
}

static void set_rally_homes(void) {
    for (int t = 0; t < 2; t++)
        for (int pos = 1; pos <= 6; pos++)
            ps[t][R.lineup[t][pos]].home = match_world(t, BASE[pos].x, BASE[pos].y, 0);
}

static void prepare_rally(bool teleport) {
    if (!replay_on) replay_count = 0;
    match_sim_rally(&M, &R);
    bi = 0; bt = 0;
    int s = R.serving;
    for (int t = 0; t < 2; t++) {
        V3 homes[MAX_ROSTER];
        formation(t, s, homes);
        bool was[MAX_ROSTER], stays[MAX_ROSTER] = {0};
        for (int pos = 1; pos <= 6; pos++) stays[R.lineup[t][pos]] = true;
        for (int i = 0; i < MAX_ROSTER; i++) {
            was[i] = ps[t][i].on && !ps[t][i].leaving;
            bool out = false;
            for (int k = 0; k < nsubs; k++) if (subs[k].team == t && subs[k].out == i) out = true;
            if (out && was[i] && !teleport) {   // 교체 구역으로 걸어 나간다
                ps[t][i].leaving = true;
                ps[t][i].home = v3(side(t) == 0 ? -1.6f : 1.6f, 0, -2.0f);
                ps[t][i].run = false;
            } else if (was[i] && !stays[i] && !teleport) {   // 리베로와 바뀌는 선수: 사라지지 않고 사이드라인으로 걸어 나간다
                ps[t][i].leaving = true;
                ps[t][i].home = v3(ps[t][i].pos.x, 0, -1.7f);
                ps[t][i].run = false;
                ps[t][i].an = AN_NONE;
            } else if (!stays[i]) { ps[t][i].on = false; ps[t][i].leaving = false; }
        }
        for (int pos = 1; pos <= 6; pos++) {
            int pi = R.lineup[t][pos];
            PState *st = &ps[t][pi];
            if (!was[pi] || teleport) {
                st->pos = homes[pi];
                bool sub_in = false;
                for (int k = 0; k < nsubs; k++) if (subs[k].team == t && subs[k].in == pi) sub_in = true;
                if (sub_in && !teleport) st->pos = v3(side(t) == 0 ? -2.2f : 2.2f, 0, -2.6f);   // 교체 구역에서 입장
                else if (!teleport) st->pos = v3(homes[pi].x, 0, -1.5f);                  // 리베로: 사이드에서
                st->an = AN_NONE; st->leaving = false; st->vx = st->vz = 0;
            }
            st->on = true;
            st->home = homes[pi];
            st->run = false;
            st->jt = -1; st->jd = -1; st->jh = JUMP_H;
            st->lean = st->lean_w = 0; st->pvx = st->vx; st->land_t = 9;
        }
    }
    PState *srv = &ps[s][R.server];
    srv->home = R.serve_pos;
    if (teleport) { srv->pos = R.serve_pos; ball = v3(R.serve_pos.x, 1.1f, R.serve_pos.z); }
    snprintf(point_tag, sizeof(point_tag), "%s", match_point_state(&M));
    point_tag_team = match_point_team(&M);
}

static int rt_n, rt_over, rt_far;   // 계측: run_to 호출 수 / 최고 속력 초과 / 6m 이상 이동
static float rt_max, rt_sum;
static void run_to(int t, int pi, V3 target, float dur) {
    PState *st = &ps[t][pi];
    float d = sqrtf((st->pos.x - target.x) * (st->pos.x - target.x) + (st->pos.z - target.z) * (st->pos.z - target.z));
    {   float need = d / maxf(dur * 0.72f, 0.12f); rt_n++; rt_sum += need; if (need > rt_max) rt_max = need; if (need > MAX_RUN) rt_over++; if (d > 6) rt_far++; }
    st->to = target;
    st->run = true;
    st->spd = clampf(d / maxf(dur * 0.72f, 0.12f), 2.2f, quirk_of(&M.teams[t].roster[pi]).run);   // 가속에 걸리는 시간만큼 서둘러 출발
    st->hold = 0.7f;
}

static void anim(int t, int pi, int an, float contact_in) {
    if (t < 0 || pi < 0 || !ps[t][pi].on) return;
    ps[t][pi].an = an;
    ps[t][pi].at = -contact_in;
    ps[t][pi].facing = 0;   // 기본은 네트 쪽 (공을 받는 동작은 부른 쪽이 다시 정한다)
    ps[t][pi].toucher = false;
    ps[t][pi].need_max = 0;
}

// 다음 비트에서 공을 만질 선수의 동작 고르기
// 텍셀당 m (선수 키에 맞춰 스프라이트를 늘린다)
// 그림 키 = 실제 키 (예전엔 1.72/180 배라 4.5% 작게 그려져 코트가 커 보였다)
// 중계 화면 과장: 선수를 실제보다 25% 크게 그린다 (기존 표시보다 약 12% 확대, 손·공 높이 계산도 같은 값이라 공이 손에 맞는다.
// 엔진의 타점·블로킹 계산은 실제 키 그대로)
#define BODY_SCALE 1.25f
#define BODY_M(p) ((p)->height / 100.0f * BODY_SCALE)
// 텍셀 → 화면 크기 기준 (2026-11-26 "경기장이 커진 것 같아"): 머리 모양 4세트는 첫 칸(서 있는 그림)이 96~102텍셀로
// 예전 세트(88)보다 커서, 그 키로 나눠 그리니 선수가 예전의 87% 로 작아지고 코트가 넓어 보였다.
// 세트와 상관없이 예전 텍셀 크기(88)로 고정한다 — 손·점프·그리기가 모두 이 값을 쓴다
#define SPR_REF_H 88.0f
static float tex_m(const Player *p, const SprFrame *fr) { return BODY_M(p) / SPR_REF_H * fr->scale_q12 / 4096.0f; }

// 공을 만지는 순간 보이는 프레임 (접촉 시각 0 이전의 마지막 키)
static int contact_frame(int an) {
    const AnimDef *a = &ADEF[an];
    if (!a->n) return FR_READY0;
    int f = a->k[0].f;
    for (int i = 0; i < a->n; i++) if (a->k[i].t <= 0.001f) f = a->k[i].f;
    return f;
}

// 헤어 모양별 프레임 세트 (tools/mksprite.py SPRITE_SETS): 선수 hair_style 로 고른다. 손·발 위치도 그 선수 세트 것을 쓴다
static inline int hair_frame(const Player *d, int fi) {
#if SPR_SETS > 1
    return fi + (d->hair_style % SPR_SETS) * FR_COUNT;
#else
    (void)d; return fi;
#endif
}

// 접촉 순간 실제로 그려질 프레임 (보는 방향 그림 포함) — 서는 자리·점프 높이·공 높이를 모두 이 그림의 손 위치로 잰다
// (2026-11-26: 정면 그림 손 위치로 계산하고 비스듬한 방향 그림을 그려서 토스·리시브 때 공이 손에서 18~52cm 어긋났다)
static int dir_frame(int f, int facing, bool *flip);
static const SprFrame *contact_fr(int team, const Player *p, int an, int facing, float *dirx) {
    bool flip = side(team) == 1;
    int f = dir_frame(contact_frame(an), facing, &flip);
    *dirx = flip ? -1.0f : 1.0f;
    return &SPR_FRAMES[hair_frame(p, f)];
}

// 자세가 시작되기 전에 자리에 도착해 있어야 미끄러지지 않는다 (다이빙·스파이크 도움닫기는 움직이며 한다)
static float arrive_lead(int an) {
    switch (an) {
    case AN_DIVE: case AN_DIVEROLL: case AN_PANCAKE: return 0.0f;
    case AN_SPIKE: case AN_QUICK: case AN_TIP: case AN_ROLL: case AN_PUSH: return 0.36f;   // 점프 전까지 달린다
    }
    const AnimDef *a = &ADEF[an];
    return a->n ? clampf(-a->k[0].t + 0.05f, 0.0f, 0.4f) : 0.0f;
}

// 선수는 화면에 선 직사각형이고 공은 3차원 투영된다. 두 좌표계를 맞춘 실제 손 위치.
static V3 hand_world(const Player *p, V3 foot, float jump, const SprFrame *fr, float dir) {
    float m=tex_m(p,fr), dz=foot.z-CAM_Z, jr=jump*H_K;   // 계산은 화면 높이(H_K 배)로, 돌려줄 때 실제 높이로
    float h=(fr->ground-fr->ny)*m;
    float y=(h*(dz*cos_t+CAM_H*sin_t)+jr*dz)/(dz+h*sin_t);
    float df=dz*cos_t-(jr-CAM_H)*sin_t, db=dz*cos_t-(y-CAM_H)*sin_t;
    return v3(cam_x+(foot.x-cam_x+dir*(fr->nx-fr->fx)*m)*db/df,y/H_K,foot.z);
}

// 접촉 순간 손이 공 높이에 오도록 점프 높이를 정한다
static float jump_for(int team, int an, const Player *p, int facing, float ball_y, float ball_z) {
    float dx;
    const SprFrame *fr = contact_fr(team, p, an, facing, &dx);
    float dz=ball_z-CAM_Z, db=dz*cos_t-(ball_y*H_K-CAM_H)*sin_t;
    return clampf(ball_y-(fr->ground-fr->ny)*tex_m(p,fr)*db/dz/H_K,0.2f,1.15f);
}

// 공 위치에 손이 오도록 서는 자리: 손이 몸(발)보다 앞(dirx 쪽)에 있는 만큼 뒤에 선다
static V3 stand_for_f(int team, int pi, V3 ball_at, int an, int facing) {
    const Player *p = &M.teams[team].roster[pi];
    float dirx;
    const SprFrame *fr = contact_fr(team, p, an, facing, &dirx);
    return v3(ball_at.x - dirx * (fr->nx - fr->fx) * tex_m(p, fr), 0, ball_at.z);
}
static V3 stand_for(int team, int pi, V3 ball_at, int an) { return stand_for_f(team, pi, ball_at, an, 0); }

// 선수 → 목표 방향을 8방향으로 (네트 쪽 = E, 코트 안쪽(카메라 반대) = N)
static uint8_t facing_to(int team, V3 from, V3 to) {
    float rx = (to.x - from.x) * (side(team) == 0 ? 1.0f : -1.0f), rz = to.z - from.z;
    if (rx * rx + rz * rz < 0.04f) return 0;
    float a = atan2f(rz, rx);   // -pi~pi, 0 = 네트 쪽
    int o = (int)floorf(a / 0.785398f + 0.5f);
    return (uint8_t)((o + 8) & 7);
}

static bool diving_anim(int an) { return an==AN_DIVE || an==AN_DIVEROLL || an==AN_PANCAKE; }
static bool receiving_anim(int an);
static uint8_t dive_facing(int team,V3 from,V3 to) {
    // 현재 원화는 옆모습이다. 입사점 대신 이동 목적지의 좌우를 따라 반전한다.
    return (to.x-from.x)*(side(team)==0?1.0f:-1.0f)<0 ? 4:0;
}

static int action_for(const Beat *cur, const Beat *nb, const PState *st) {
    float dx = cur->to.x - st->pos.x, dz = cur->to.z - st->pos.z, d = sqrtf(dx * dx + dz * dz);
    const Player *p = &M.teams[nb->team].roster[nb->pi];
    switch (nb->kind) {
    case BK_PASS:   // 공 높이 4단계 (POSE_CATALOG): < 0.6 무릎 아래, 0.6~1.1 허리, 1.1~1.6 가슴, > 1.6 오버핸드
        if (cur->to.y > 1.6f) return AN_OVERPASS;
        if (d > 2.0f) return AN_PASSSIDE;
        if (cur->to.y < 0.6f) return AN_PASSLOW;
        return cur->to.y > 1.1f ? AN_PASSCHEST : AN_PASS;
    case BK_DIG:   // 공 높이·거리에 따라
        if (cur->to.y > 1.2f) return AN_DIGHIGH;
        if (d > 3.0f) { float r = randf(); return r < 0.3f ? AN_PANCAKE : (r < 0.65f ? AN_DIVEROLL : AN_DIVE); }
        if (d > 1.5f) return randf() < 0.55f ? AN_DIGSIDE : AN_DIGKNEE;
        return randf() < 0.4f ? AN_DIGLOW : AN_DIG;
    case BK_FREE: return AN_OVERPASS;
    case BK_SET:
        if (p->pos != POS_S) return cur->to.y < 1.2f ? AN_UNDERSET : AN_OVERPASS;
        if (nb->akind == AK_RIGHT || nb->akind == AK_BACK) return AN_BACKSET;
        // 점프 토스: 리시브·디그가 좋으면(낮은 궤적) 자주, 속공·파이프면 더 자주
        if (randf() < (cur->peak < 5.0f ? 0.6f : 0.15f) + ((nb->akind == AK_QUICK || nb->akind == AK_PIPE) ? 0.25f : 0.0f)) return AN_JUMPSET;
        return AN_SET;
    case BK_ATTACK:
        if (nb->akind == AK_DUMP) return nb->shot == SH_PUSH ? AN_DUMP_PUSH : AN_DUMP_TIP;
        if (nb->shot == SH_TIP) return AN_TIP;
        if (nb->shot == SH_ROLL) return AN_ROLL;
        if (nb->shot == SH_PUSH) return AN_PUSH;
        return nb->akind == AK_QUICK ? AN_QUICK : AN_SPIKE;
    }
    return AN_NONE;
}

static void make_banner_set(void) {
    int n = M.nsets;
    nbanner = 3;
    snprintf(banner[0], 72, "%d세트 종료", n);
    snprintf(banner[1], 72, "%s  %d : %d  %s", M.teams[0].short_name, M.set_scores[n - 1][0], M.set_scores[n - 1][1], M.teams[1].short_name);
    snprintf(banner[2], 72, "세트 스코어 %d : %d", M.sets[0], M.sets[1]);
}

static void make_banner_end(void) {
    int mt, mp;
    match_mvp(&M, &mt, &mp);
    nbanner = 4;
    snprintf(banner[0], 72, "경기 종료");
    snprintf(banner[1], 72, "%s 승리", M.teams[M.winner].name);
    snprintf(banner[2], 72, "세트 스코어 %d : %d", M.sets[0], M.sets[1]);
    snprintf(banner[3], 72, "MVP %s %d득점", M.teams[mt].roster[mp].name, M.teams[mt].roster[mp].st_pts);
}

static void log_point(const Rally *r, PointInfo info) {
    int a, b;
    if (info.set_end) { a = M.set_scores[M.nsets - 1][0]; b = M.set_scores[M.nsets - 1][1]; }
    else { a = M.score[0]; b = M.score[1]; }
    char buf[120];
    int len = strlen(r->summary);
    bool err = len >= 6 && strcmp(r->summary + len - 6, "범실") == 0;
    if (err) snprintf(buf, sizeof(buf), "%d:%d %s 득점 (상대 %s)", a, b, M.teams[r->winner].short_name, r->summary);
    else snprintf(buf, sizeof(buf), "%d:%d %s %s", a, b, M.teams[r->winner].short_name, r->summary);
    ui_log(buf);
    if (info.set_end) { snprintf(buf, sizeof(buf), "▶ %d세트 종료", M.nsets); ui_log(buf); }
}

static void handle_events(void) {
    Event ev[16];
    int n = match_coach_decisions(&M, ev, 16);
    for (int i = 0; i < n; i++) {
        char buf[120];
        snprintf(buf, sizeof(buf), " ▷ %s %s", M.teams[ev[i].team].short_name, ev[i].text);
        ui_log(buf);
        if (ev[i].type == EV_TIMEOUT) timeout_team = ev[i].team;
        if (ev[i].type == EV_SUB && nsubs < 4) subs[nsubs++] = (SubShow){ev[i].team, ev[i].p_out, ev[i].p_in};
        else if (ev[i].type == EV_ORDER) { caption_set(ev[i].text, ev[i].team); caption_gold = true; cheer = 1; }
        else { snprintf(buf, sizeof(buf), "%s %s", M.teams[ev[i].team].short_name, ev[i].text); caption_set(buf, ev[i].team); }
    }
}

// ─────────────────────────────── 진행

// 선수마다 독립된 팔레트: 원화 명암을 유지하며 피부·머리·상의만 선수색으로 바꾼다
static uint16_t pals[32 * SPR_PAL_COLORS];
static uint16_t c15(int r, int g, int b) { return (uint16_t)((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)); }
static uint16_t c15k(const uint8_t c[3], float k) {
    int r = (int)(c[0] * k), g = (int)(c[1] * k), b = (int)(c[2] * k);
    return c15(r > 255 ? 255 : r, g > 255 ? 255 : g, b > 255 ? 255 : b);
}

#if SPR_PAL_COLORS == 32
static void original_palette(uint16_t *q, const uint8_t *jersey, const uint8_t *hair, int skin) {
    static const int skin_rgb[3][3] = {{251, 228, 217}, {224, 176, 138}, {150, 100, 70}};
    for (int k = 0; k < 32; k++) {
        int rgb[3];
        for (int c = 0; c < 3; c++) {
            int v = SPR_RGB[k][c];
            if (SPR_GROUP[k] == 6) v = jersey[c] * SPR_RGB[k][0] / 208;
            else if (SPR_GROUP[k] == 4) {
                static const int ref[3] = {77, 63, 88};
                v = hair[c] * SPR_RGB[k][c] / ref[c];
            } else if (SPR_GROUP[k] == 2 && skin > 0) v = v * skin_rgb[skin][c] / skin_rgb[0][c];
            rgb[c] = v > 255 ? 255 : v;
        }
        q[k] = c15(rgb[0], rgb[1], rgb[2]);
    }
}
#endif

static void build_palettes(void) {
    static const uint8_t SK[3][2][3] = {{{241, 199, 165}, {205, 155, 122}}, {{224, 176, 138}, {186, 136, 102}}, {{150, 100, 70}, {112, 72, 50}}};
    for (int t = 0; t < 2; t++)
        for (int i = 0; i < M.teams[t].n; i++) {
            const Player *p = &M.teams[t].roster[i];
            const uint8_t *jc = p->pos == POS_L ? M.teams[t].lib_rgb : M.teams[t].rgb;
            uint16_t *q = &pals[(t * 12 + i) * SPR_PAL_COLORS];
            q[0] = 0;
            q[1] = c15(26, 20, 30);
            q[2] = c15(SK[p->skin][0][0], SK[p->skin][0][1], SK[p->skin][0][2]);
            q[3] = c15(SK[p->skin][1][0], SK[p->skin][1][1], SK[p->skin][1][2]);
            q[4] = c15k(p->hair_rgb, 1.0f);
            q[5] = c15k(p->hair_rgb, 0.6f);
            q[6] = c15k(jc, 1.0f);
            q[7] = c15k(jc, 0.7f);
            q[8] = c15k(M.teams[t].rgb2, 1.0f);
            q[9] = t == 0 ? c15(32, 30, 48) : c15(26, 40, 36);
            q[10] = t == 0 ? c15(20, 18, 32) : c15(16, 26, 24);
            q[11] = q[9];   // 무릎 보호대 = 반바지 검정 (원본 그림도 검정. 회색이면 반바지에 붙어 9번이 된 프레임과 번갈아 깜빡였다)
            q[12] = c15(240, 240, 244);
            q[13] = c15(168, 168, 180);
            q[14] = c15(20, 14, 30);
            q[15] = c15(255, 255, 255);
#if SPR_PAL_COLORS == 32
            original_palette(q, jc, p->hair_rgb, p->skin);
#endif
        }
    // 24: 감독(남색 트레이닝복), 25: 스태프(회색 정장)
    static const uint8_t COACH_J[3] = {40, 52, 96}, STAFF_J[3] = {96, 96, 104}, WHITE[3] = {235, 235, 240}, HAIR_K[3] = {28, 20, 18};
    for (int k = 0; k < 2; k++) {
        uint16_t *q = &pals[(24 + k) * SPR_PAL_COLORS];
        const uint8_t *jc = k == 0 ? COACH_J : STAFF_J;
        q[0] = 0; q[1] = c15(26, 20, 30);
        q[2] = c15(SK[0][0][0], SK[0][0][1], SK[0][0][2]); q[3] = c15(SK[0][1][0], SK[0][1][1], SK[0][1][2]);
        q[4] = c15k(HAIR_K, 1.0f); q[5] = c15k(HAIR_K, 0.6f);
        q[6] = c15k(jc, 1.0f); q[7] = c15k(jc, 0.7f); q[8] = c15k(WHITE, 1.0f);
        q[9] = c15k(jc, 0.85f); q[10] = c15k(jc, 0.6f);          // 긴 바지
        q[11] = c15k(jc, 0.85f);
        q[12] = c15(240, 240, 244); q[13] = c15(168, 168, 180); q[14] = c15(20, 14, 30); q[15] = c15(255, 255, 255);
#if SPR_PAL_COLORS == 32
        original_palette(q, jc, HAIR_K, 0);
#endif
    }
    r3_pal_upload(pals, 32);
}

static void view_begin(void);
void view_init(uint32_t seed) {
    match_init(&M, seed);
    view_begin();
}

void view_init_teams(const Team *a, const Team *b, uint32_t seed) {
    match_init_teams(&M, a, b, seed);
    view_begin();
}

static void crowd_cache(void);
static void view_begin(void) {
    crowd_cache();
    float th = 38.0f * 3.14159265f / 180.0f;
    cos_t = cosf(th); sin_t = sinf(th);
    stage_on = false;
    zoom = 1.0f; camera_guard_x=camera_guard_y=0;
    if (!replay_frames) replay_frames = calloc(REPLAY_N, sizeof(*replay_frames));
    replay_on = false; replay_count = replay_write = replay_points = 0; replay_clock = 0;
    focus = v3(0, 0.6f, 4.5f); cam_x = 0; ball_v = v3(0,0,0);
    ball_ang=ball_spin=0;ball_axis=0.5f;
    memset(ps, 0, sizeof(ps));
    static bool tex_loaded;
    if (!tex_loaded) { r3_tex_init(SPR_HAIR); tex_loaded = true; }
    memset(slot_frame, 0xff, sizeof(slot_frame));
    slots_reset();
    build_palettes();
    since_hl = 99;
    nbanner = 0;
    pending_has = false;
    decision_has = false;
    timeout_team = -1;
    caption[0] = 0;
    prepare_rally(true);
    phase = PH_SETUP; phase_t = 0; toss_t = -1;
    ui_clear_log();
    char buf[120];
    snprintf(buf, sizeof(buf), "경기 시작 %s vs %s", M.teams[0].name, M.teams[1].name);
    ui_log(buf);
    snprintf(buf, sizeof(buf), "당신은 %s 감독입니다", M.teams[0].name);
    ui_log(buf);
}

static void start_cut(int kind, int team, int pi);

// 시험용: 컷인 바로 보기 (R+Y). 종류를 돌아가며
void view_demo_cut(void) {
    static int k;
    if (phase != PH_PLAY) return;
    int kinds[4] = {HL_SPIKE, HL_BLOCK, HL_DIG, HL_ACE};
    start_cut(kinds[k++ % 4], 0, 1);
}

void view_set_speed(float s) { speed = s; }
float view_speed(void) { return speed; }
void view_toggle_cut(void) { cut_on = !cut_on; }
bool view_cut_enabled(void) { return cut_on; }
bool view_deciding(void) { return phase == PH_DECIDE; }
bool view_over(void) { return phase == PH_END; }

static bool hl_ok(const Beat *b) {
    float prio = b->hlp;
    bool clutch = point_tag[0] != 0;
    if (clutch) prio += 2;
    if (prio < 4.2f) return false;
    return since_hl >= 4 || clutch;
}


// 하이라이트 컷은 접촉 순간이 아니라 공이 날아가는 걸 조금 보여 준 뒤에 (2026-12-07 사용자: 공을 좀 더 보여 주고 넘어가야지)
#define CUT_DELAY 0.45f
static float cut_wait;
static int cut_w_kind, cut_w_team, cut_w_pi, cut_ret = PH_PLAY;
static void start_cut(int kind, int team, int pi) {
    cut_wait = 0;
    cut_ret = phase == PH_AFTER ? PH_AFTER : PH_PLAY;   // 기다리는 사이 득점이 나면 컷 뒤 득점 장면으로
    cut_kind = kind; cut_team = team; cut_pi = pi; cut_t = 0;
    cutv = kind == HL_SPIKE || kind == HL_ACE ? &CUTV_SPIKE : (kind == HL_BLOCK ? &CUTV_BLOCK : (kind == HL_DIG ? &CUTV_DIG : NULL));
    cut_video = cutv != NULL;
    cut_video_frame = -1;
    if (cut_video) for (int i = 0; i < CUT_NCOL; i++) BG_PALETTE[64 + i] = cutv->pal[i];
    for (int i = 0; i < 34; i++) {
        lines_[i][0] = randf() * 380; lines_[i][1] = randf() * 200;
        lines_[i][2] = randf_range(24, 80); lines_[i][3] = randf_range(420, 900);
    }
    phase = PH_CUT;
    ui_show_card(team, pi);
}

#define SEP_R 1.15f    // 같은 팀 선수 사이 최소 거리 (z는 SEP_ZK 배로 줄여 잰다)
#define SEP_ZK 0.5f
// 팀 상황에 따른 전문 포지션 (코트 좌표: x 네트에서 깊이, y 옆 위치 — 7.5 왼쪽, 1.5 오른쪽)
// 서브 직후 각자 자기 자리로 바꿔 들어가고, 공격 때는 도움닫기·커버, 수비 때는 블로킹·수비 대형으로 움직인다
static V2 role_spot(int t, int pi, bool offense) {
    int pos = 6;
    for (int p = 1; p <= 6; p++) if (R.lineup[t][p] == pi) pos = p;
    bool front = pos >= 2 && pos <= 4;
    int role = M.teams[t].roster[pi].pos;
    if (front) {
        float lane = role == POS_OH ? 7.6f : (role == POS_MB ? 4.5f : 1.4f);
        if (!offense) return v2(0.95f, lane);                              // 블로킹 자리 (팔이 네트를 뚫어 보이지 않게)
        if (role == POS_S) return v2(1.0f, 3.2f);                          // 토스 자리
        if (role == POS_MB) return v2(2.6f, 4.0f);                         // 속공 도움닫기
        return v2(4.0f, role == POS_OH ? 8.2f : 0.8f);                     // 날개 도움닫기 시작
    }
    // 수비: 후위는 전문 자리로 바꿔 선다 (세터·아포짓 오른쪽 뒤, 리베로 왼쪽 뒤, 아웃사이드·미들 가운데 뒤) → 감독이 고른 수비 대형의 그 자리
    if (!offense) return match_def_spot(&M, t, match_def_slot(&M, t, pi));   // 엔진이 공 받을 사람을 고르는 기준과 같은 자리
    if (role == POS_S) return v2(1.0f, 3.2f);                              // 후위 세터도 공격 때는 네트로 파고든다
    if (role == POS_L) return v2(3.3f, 6.2f);                              // 리베로: 공격 커버
    if (role == POS_OH) return v2(5.6f, 4.5f);                             // 파이프 준비
    return v2(5.6f, 1.6f);                                                 // 아포짓: 백어택 준비
}

static void start_beat(int i) {
    Beat *b = &R.beats[i];
    bt = 0;
    if (b->has_from) ball = b->from;
    ball_from = ball;
    // 공 무늬 회전: 플로터는 무회전, 강타·스파이크 서브는 빠른 톱스핀, 토스는 거의 안 돈다
    ball_spin = b->kind == BK_SERVE ? (b->wobble > 0 ? 0.0f : 30.0f)
              : b->kind == BK_ATTACK ? (b->shot == SH_POWER ? 26.0f : 9.0f)
              : b->kind == BK_SET ? 3.0f : 7.0f;
    V3 spin_from=proj_base(ball_from),spin_to=proj_base(b->to);
    ball_axis=atan2f(spin_to.y-spin_from.y,spin_to.x-spin_from.x)+1.5707963f;
    // 맞는 순간 찌그러짐: 강타·강서브는 크게, 토스는 살짝 (무회전 플로터 서브는 중간)
    ball_squash(b->kind == BK_ATTACK ? (b->shot == SH_POWER ? 0.42f : 0.28f)
              : b->kind == BK_SERVE ? (b->wobble > 0 ? 0.22f : 0.4f)
              : b->kind == BK_SET ? 0.1f : 0.24f, ball_axis - 1.5707963f);
    if (i + 1 < R.nbeats) {
        Beat *nb = &R.beats[i + 1];
        if (nb->pi >= 0 && nb->kind != BK_BLOCK && nb->kind != BK_TOUCH && ps[nb->team][nb->pi].on) {
            int an = action_for(b, nb, &ps[nb->team][nb->pi]);
            PState *np = &ps[nb->team][nb->pi];
            // 보는 방향: 받는 공은 공이 오는 쪽, 토스는 공격수 쪽 (백토스는 그림 자체가 뒤로 보낸다 → 네트 쪽 그대로)
            // 방향을 트는 건 받는 동작(리시브·디그·프리볼)과 토스뿐: 공격·블로킹·서브는 언제나 네트를 본다
            // (토스가 뒤에서 오면 공격수가 뒤돌아 스파이크를 때렸다)
            uint8_t fc = 0;
            if (nb->kind == BK_SET) fc = an == AN_BACKSET ? 0 : facing_to(nb->team, b->to, nb->to);
            else if (nb->kind == BK_PASS || nb->kind == BK_DIG || nb->kind == BK_FREE)
                fc=diving_anim(an)?dive_facing(nb->team,np->pos,b->to):facing_to(nb->team, b->to, ball_from);
            if ((fc == 3 || fc == 4 || fc == 5) && (an == AN_SET || an == AN_JUMPSET)) fc = fc == 5 ? 6 : 2;   // 뒤를 보는 토스 그림이 생기기 전엔 옆으로
            // 최고 속력으로도 접촉 시각까지 못 닿는 자리면 공이 가는 자리(타점·디그 지점)를 선수 쪽으로 당긴다
            // (세터는 공격수가 닿는 곳으로 올린다. 2026-11-26: 접촉 3%에서 마지막 순간 10~17m/s 로 미끄러졌다)
            if (nb->kind == BK_ATTACK || nb->kind == BK_DIG || nb->kind == BK_PASS || nb->kind == BK_SET) {
                V3 sf = stand_for_f(nb->team, nb->pi, b->to, an, fc);
                float qr = quirk_of(&M.teams[nb->team].roster[nb->pi]).run;
                float ex = sf.x - np->pos.x, ez = sf.z - np->pos.z, ed = sqrtf(ex * ex + ez * ez);
                float reach = maxf(0.3f, qr * b->dur - qr * qr / (2.0f * ACCEL));   // 서 있다 출발해 가속하는 시간을 뺀 거리
                if (ed > reach) { float k = (ed - reach) / ed; b->to.x -= ex * k; b->to.z -= ez * k; }
            }
            run_to(nb->team, nb->pi, stand_for_f(nb->team, nb->pi, b->to, an, fc), maxf(b->dur - arrive_lead(an), 0.15f));
            const Player *npl = &M.teams[nb->team].roster[nb->pi];
            float jump = 0;
            if (nb->kind == BK_ATTACK && b->to.y > 2.0f) { np->jd = maxf(0, b->dur - 0.34f); jump = np->jh = jump_for(nb->team, an, npl, fc, b->to.y, b->to.z); }
            if (an == AN_JUMPSET || an == AN_DUMP_TIP || an == AN_DUMP_PUSH) { np->jd = maxf(0, b->dur - 0.3f); jump = np->jh = jump_for(nb->team, an, npl, fc, b->to.y, b->to.z); }
            // 화면의 공은 실제 손 높이로 들어온다 (점프 높이 한계·자세마다 다른 손 높이 보정)
            float cdx;
            const SprFrame *cf = contact_fr(nb->team, npl, an, fc, &cdx);
            if (jump > 0) jump *= jump_curve(0.34f / JUMP_DUR);
            b->to = hand_world(npl, np->to, jump, cf, cdx);
            anim(nb->team, nb->pi, an, b->dur);
            np->facing = fc;
            np->toucher = true;
        }
        // 두 번 앞을 읽는다: 다다음에 공을 만질 선수는 지금부터 그 자리로 움직이기 시작한다 (순간이동처럼 달리지 않게)
        if (i + 2 < R.nbeats) {
            Beat *n2 = &R.beats[i + 2];
            if (n2->pi >= 0 && n2->kind != BK_BLOCK && n2->kind != BK_TOUCH && ps[n2->team][n2->pi].on && !ps[n2->team][n2->pi].leaving &&
                ps[n2->team][n2->pi].an == AN_NONE && !(n2->team == nb->team && n2->pi == nb->pi) && !(n2->team == b->team && n2->pi == b->pi)) {
                int an2 = n2->kind == BK_ATTACK ? AN_SPIKE : (n2->kind == BK_SET ? AN_SET : AN_DIG);
                run_to(n2->team, n2->pi, stand_for(n2->team, n2->pi, nb->to, an2), b->dur + nb->dur);
            }
        }
        if (nb->kind == BK_ATTACK && nb->blk_team >= 0) {
            for (int k = 0; k < nb->nblk; k++) {
                int bt_ = nb->blk_team, bp_ = nb->blk[k];
                if (!ps[bt_][bp_].on) continue;
                float bx = side(bt_) == 0 ? -0.85f : 0.85f;   // 블로킹 점프 자리: 손만 네트 위로 (0.6m 는 커진 그림이 네트에 달라붙어 보였다, 2026-12-06)
                float bz = clampf(b->to.z + (k - (nb->nblk - 1) * 0.5f) * 0.8f, 0.3f, 8.7f);
                run_to(bt_, bp_, v3(bx, 0, bz), b->dur * 0.9f);
                ps[bt_][bp_].jd = maxf(0, b->dur - 0.22f);
                ps[bt_][bp_].jh = JUMP_H * quirk_of(&M.teams[bt_].roster[bp_]).jump;
                anim(bt_, bp_, randf() < 0.2f ? AN_SOFTBLOCK : AN_BLOCK, b->dur + 0.09f);
            }
        }
    }
    for (int k = 0; k < b->nmoves; k++)
        if (ps[b->moves[k].team][b->moves[k].pi].on) {
            float r = randf();
            int dv = r < 0.25f ? AN_PANCAKE : (r < 0.55f ? AN_DIVEROLL : AN_DIVE);
            int mt=b->moves[k].team,mp=b->moves[k].pi;
            uint8_t fc=dive_facing(mt,ps[mt][mp].pos,b->moves[k].to);
            run_to(mt,mp,stand_for_f(mt,mp,b->moves[k].to,dv,fc),b->dur*1.3f);
            anim(b->moves[k].team, b->moves[k].pi, dv, b->dur);   // 못 받는 공에 몸을 날린다
            ps[mt][mp].facing=fc;
        }
    // 나머지 선수: 다음에 공을 가진 팀은 공격 대형, 상대는 수비 대형으로 (서 있지 않고 계속 자리를 잡는다)
    if (i + 1 < R.nbeats && b->kind != BK_ATTACK) {
        Beat *nb = &R.beats[i + 1];
        int own = (nb->kind == BK_BLOCK || nb->pi < 0) ? -1 : nb->team;
        for (int t = 0; t < 2; t++)
            for (int pos = 1; pos <= 6; pos++) {
                int pi = R.lineup[t][pos];
                PState *st = &ps[t][pi];
                if (!st->on || st->leaving || st->an != AN_NONE || st->jt >= 0) continue;
                if (b->kind == BK_SERVE && t != b->team) continue;   // 서브가 날아가는 동안 받는 팀은 리시브 대형 그대로
                if (t == nb->team && pi == nb->pi) continue;
                // 두 박자 뒤에 칠 선수는 미리 준비하게 둔다 — 단 공격·토스할 선수만. 수비 팀의 디그 담당은 먼저 전술 자리에 선 뒤
                // 공격 순간에 공으로 뛴다 (예전엔 디그 담당도 빠져서 전술 자리에 안 서고 엉뚱한 곳에서 뛰어갔다)
                if (i + 2 < R.nbeats && t == R.beats[i + 2].team && pi == R.beats[i + 2].pi &&
                    (R.beats[i + 2].kind == BK_ATTACK || R.beats[i + 2].kind == BK_SET)) continue;
                V2 r = role_spot(t, pi, t == own);
                V3 to = match_world(t, r.x, r.y, 0);
                // 같은 팀 다른 선수의 목표·현재 위치와 1m 안이면 옆으로 비켜 선다 (겹쳐 서지 않게)
                for (int k = 0; k < MAX_ROSTER; k++) {
                    if (k == pi || !ps[t][k].on || ps[t][k].leaving) continue;
                    V3 o = ps[t][k].run ? ps[t][k].to : ps[t][k].home;
                    float ox = to.x - o.x, oz = to.z - o.z, od = sqrtf(ox * ox + oz * oz * SEP_ZK * SEP_ZK);
                    if (od < SEP_R + 0.2f) {   // 화면에서 겹칠 자리면 가로(x)로 비켜 잡는다 (네트 쪽이면 뒤로)
                        float need = SEP_R + 0.2f - od;
                        float dir = absf(ox) > 0.05f ? (ox > 0 ? 1.0f : -1.0f) : (side(t) == 0 ? -1.0f : 1.0f);
                        float nx = to.x + dir * need;
                        if (side(t) == 0 ? nx > -0.5f : nx < 0.5f) dir = -dir;
                        to.x += dir * need;
                    }
                }
                float dx = to.x - st->pos.x, dz = to.z - st->pos.z;
                if (dx * dx + dz * dz < 0.09f) continue;
                st->home = to;   // 도착 뒤에도 그 자리에 머문다 (로테이션 자리로 돌아가지 않게)
                run_to(t, pi, to, maxf(b->dur * 1.4f, 0.6f));
                st->hold = 0.2f;
            }
    }
    if (b->txt[0]) caption_set(b->txt, b->team);
    if (b->kind == BK_ATTACK && b->shot == SH_POWER && b->akind != AK_DUMP) {
        shake_amt = 2.5f;
    }
    if (b->kind == BK_BLOCK) shake_amt = 2.0f;   // 집중선·히트스톱 같은 만화 효과는 컷신에서만
    if (b->hl && cut_on && hl_ok(b)) { since_hl = 0; cut_wait = CUT_DELAY; cut_w_kind = b->hl; cut_w_team = b->team; cut_w_pi = b->pi; }
}

static void to_decide(void) {
    phase = PH_DECIDE; phase_t = 0;
    int h = M.human;
    if (decision.timeout) {
        int i = 0;
        for (int pi = 0; pi < MAX_ROSTER; pi++) {
            if (!ps[h][pi].on) continue;
            float ang = i++ * 6.2831853f / 7.0f;
            ps[h][pi].home = v3((h == 0 ? -6.0f : 6.0f) + cosf(ang) * 0.9f, 0, -2.6f + sinf(ang) * 0.6f);
            ps[h][pi].run = false;
        }
        nbanner = 3;
        snprintf(banner[0], 72, "작전 타임");
        snprintf(banner[1], 72, "%s · %s 감독", M.teams[h].name, M.teams[h].coach.name);
        snprintf(banner[2], 72, "아래 화면에서 지시를 고르세요");
    } else {
        nbanner = 3;
        snprintf(banner[0], 72, "%s", decision.title);
        snprintf(banner[1], 72, "벤치 사인을 보낼 때");
        snprintf(banner[2], 72, "아래 화면에서 지시를 고르세요");
    }
    ui_show_decision(&decision);
}

void view_resolve(int k) {
    if (phase != PH_DECIDE || k < 0 || k >= decision.ncards) return;
    Card *c = &decision.cards[k];
    match_apply_order(&M, M.human, c);
    char buf[100];
    snprintf(buf, sizeof(buf), " ▶ 지시 · %s", c->title);
    ui_log(buf);
    snprintf(buf, sizeof(buf), "지시 · %s", c->title);
    caption_set(buf, M.human);
    caption_gold = true;
    nbanner = 0;
    decision_has = false;
    ui_hide_decision();
    prepare_rally(false);
    phase = PH_SETUP; phase_t = 0; toss_t = -1;
}

static void to_timeout(void) {
    phase = PH_TIMEOUT; phase_t = 0;
    int t = timeout_team, i = 0;
    for (int pi = 0; pi < MAX_ROSTER; pi++) {
        if (!ps[t][pi].on) continue;
        float ang = i++ * 6.2831853f / 7.0f;
        ps[t][pi].home = v3((side(t) == 0 ? -6.0f : 6.0f) + cosf(ang) * 0.9f, 0, -2.6f + sinf(ang) * 0.6f);
        ps[t][pi].run = false;
        ps[t][pi].an = AN_NONE;
    }
    nbanner = 2;
    snprintf(banner[0], 72, "작전 타임");
    snprintf(banner[1], 72, "%s · %s 감독", M.teams[t].name, M.teams[t].coach.name);
}

static void end_timeout(void) {
    nbanner = 0;
    V3 homes[MAX_ROSTER];
    for (int t = 0; t < 2; t++) {
        formation(t, R.serving, homes);
        for (int pos = 1; pos <= 6; pos++) ps[t][R.lineup[t][pos]].home = homes[R.lineup[t][pos]];
    }
    ps[R.serving][R.server].home = R.serve_pos;
    timeout_team = -1;
    phase = PH_SETUP; phase_t = 0; toss_t = -1;
}

// 득점 뒤 반응: 이긴 팀 환호(절반은 뛰어오름), 진 팀 실망. 공을 다루던 동작·점프가 끝난 선수부터
static int after_w;
static void after_react(void) {
    for (int t = 0; t < 2; t++)
        for (int pi = 0; pi < MAX_ROSTER; pi++) {
            PState *st = &ps[t][pi];
            if (!st->on || st->leaving || st->react || st->an != AN_NONE || st->jt >= 0 || st->jd > -0.5f) continue;
            st->react = 1;
            Quirk qk = quirk_of(&M.teams[t].roster[pi]);   // 반응은 선수 성향대로 (PLAN 축 D-2)
            if (t == after_w) { anim(t, pi, randf() < qk.cheer2 ? AN_CHEER2 : AN_CHEER, randf() * 0.15f); if (randf() < qk.cheer_jump) { st->jd = 0.05f; st->jh = 0.45f * qk.jump; } }
            else if (randf() < qk.sad) anim(t, pi, AN_SAD, randf() * 0.2f);
        }
}
// 이긴 팀이 가운데로 모인다: 각자 지금 있는 방향 쪽 둘레 자리로 (서로 가로지르지 않게)
static void after_gather(void) {
    int t = after_w, n = 0; float cx = 0, cz = 0;
    for (int pi = 0; pi < MAX_ROSTER; pi++) if (ps[t][pi].on && !ps[t][pi].leaving) { cx += ps[t][pi].ap.x; cz += ps[t][pi].ap.z; n++; }
    if (!n) return;
    cx /= n; cz /= n;
    float sx = side(t) == 0 ? -1.0f : 1.0f;
    cx = sx * clampf(cx * sx, 2.4f, 6.5f); cz = clampf(cz, 2.0f, 7.0f);   // 네트·코트 끝에서 떨어진 곳
    for (int pi = 0; pi < MAX_ROSTER; pi++) {
        PState *st = &ps[t][pi];
        if (!st->on || st->leaving) continue;
        float dx = st->ap.x - cx, dz = (st->ap.z - cz) * 0.8f, l = sqrtf(dx * dx + dz * dz);
        if (l < 0.01f) { dx = (pi & 1) ? 1 : -1; dz = 0; l = 1; }
        st->ap = v3(cx + dx / l * 0.7f, 0, cz + dz / l * 0.9f);
    }
}

static void finish_rally(void) {
    Beat *last = &R.beats[R.nbeats - 1];
    V3 dir = v3(last->to.x - ball_from.x, 0, last->to.z - ball_from.z);
    float l = sqrtf(dir.x * dir.x + dir.z * dir.z);
    if (l < 0.01f) { dir = v3(1, 0, 0); l = 1; }
    bounce_from = v3(ball.x, 0, ball.z);
    bounce_to = v3(ball.x + dir.x / l * 2.2f, 0, ball.z + dir.z / l * 2.2f);
    int w = R.winner;
    if (cut_on && cut_wait <= 0 && replay_frames && replay_count >= 24 && (replay_points++ % 4 == 0)) {   // 컷이 걸려 있으면 리플레이는 건너뜀
        replay_team = -1; replay_player = -1;
        for (int i=R.nbeats-1;i>=0;i--) {
            Beat *b=&R.beats[i];
            if(b->team>=0 && b->team<2 && b->pi>=0 && b->pi<MAX_ROSTER && (b->kind==BK_ATTACK || b->kind==BK_BLOCK || b->kind==BK_DIG)) {
                replay_team=b->team; replay_player=b->pi; break;
            }
        }
        replay_start();
    }
    Rally done = R;   // 다음 랠리를 미리 계산해도 로그는 이 랠리로
    pending = match_apply_point(&M, w);
    pending_has = true;
    after_w = w;
    for (int t = 0; t < 2; t++)   // 공이 닿는 순간 모두 그 자리에 멈춘다 (다음 대형으로 곧장 걸어가지 않게)
        for (int pi = 0; pi < MAX_ROSTER; pi++) { ps[t][pi].ap = v3(ps[t][pi].pos.x, 0, ps[t][pi].pos.z); ps[t][pi].react = 0; ps[t][pi].run = false; }
    cheer = 1;
    char buf[120];
    snprintf(buf, sizeof(buf), "%s 득점 · %s", M.teams[w].short_name, done.summary);
    caption_set(buf, w);
    log_point(&done, pending);
    timeout_team = -1;
    decision_has = false;
    if (pending.side_switch && !pending.set_end) handle_events();   // 5세트 코트 교대: 안내 뒤 반대편에서 시작
    else if (!pending.set_end) {
        handle_events();
        decision_has = match_check_decision(&M, &decision);
        if (!decision_has) prepare_rally(false);   // 결정이 걸려 있으면 지시를 받은 뒤 계산
    }
    phase = PH_AFTER; phase_t = 0;
    after_react();   // prepare_rally 가 점프를 지우므로 그 뒤에
    if (ball.y < 0.4f) ball_squash(0.28f, 1.5707963f);   // 바닥에 꽂히는 순간 납작
    since_hl++;
}

static void after_rest(void);

// 교체 장면: 나가는 선수와 들어오는 선수가 교체 구역에서 손을 마주친다
static void to_sub(void) {
    phase = PH_SUB; phase_t = 0;
    char buf[96];
    SubShow *sb = &subs[0];
    snprintf(buf, sizeof(buf), "%s 선수 교체 · %s → %s", M.teams[sb->team].short_name,
             M.teams[sb->team].roster[sb->out].name, M.teams[sb->team].roster[sb->in].name);
    caption_set(buf, sb->team);
    for (int k = 0; k < nsubs; k++) {
        anim(subs[k].team, subs[k].out, AN_HIFIVE, 0.9f);
        anim(subs[k].team, subs[k].in, AN_HIFIVE, 0.9f);
    }
}

static void end_sub(void) {
    for (int t = 0; t < 2; t++)
        for (int i = 0; i < MAX_ROSTER; i++)
            if (ps[t][i].leaving) { ps[t][i].on = false; ps[t][i].leaving = false; }
    nsubs = 0;
    after_rest();
}

static void after_done(void) {
    if (nsubs > 0 && !(pending_has && (pending.set_end || pending.match_end))) { to_sub(); return; }
    nsubs = 0;
    after_rest();
}

static void after_rest(void) {
    if (pending_has && pending.match_end) { phase = PH_END; make_banner_end(); }
    else if (pending_has && pending.set_end) { phase = PH_SETBREAK; phase_t = 0; make_banner_set(); }
    else if (pending_has && pending.side_switch) {
        phase = PH_SETBREAK; phase_t = 0;
        nbanner = 2;
        snprintf(banner[0], 72, "코트 체인지");
        snprintf(banner[1], 72, "5세트 %d : %d", M.score[0], M.score[1]);
    }
    else if (decision_has) to_decide();
    else if (timeout_team >= 0) to_timeout();
    else { phase = PH_SETUP; phase_t = 0; toss_t = -1; }
    pending_has = false;
}

void view_skip_set(void) {
    view_replay_skip();
    if (phase == PH_END) return;
    if (phase == PH_AFTER && pending_has && pending.set_end) { after_done(); return; }
    timeout_team = -1;
    cut_wait = 0;
    if (phase == PH_DECIDE) { decision_has = false; nbanner = 0; ui_hide_decision(); }
    if (phase == PH_CUT) ui_hide_card();
    if (phase == PH_SETUP || phase == PH_PLAY || phase == PH_CUT) {
        PointInfo info = match_apply_point(&M, R.winner);
        log_point(&R, info);
    }
    int cur = M.set_no;
    static Rally tmp;
    while (!M.finished && M.set_no == cur) {
        match_sim_rally(&M, &tmp);
        PointInfo info = match_apply_point(&M, tmp.winner);
        log_point(&tmp, info);
        if (!info.set_end) {
            Event ev[16];
            int n = match_coach_decisions(&M, ev, 16);
            for (int i = 0; i < n; i++) {
                char buf[120];
                snprintf(buf, sizeof(buf), " ▷ %s %s", M.teams[ev[i].team].short_name, ev[i].text);
                ui_log(buf);
            }
        }
    }
    pending_has = false;
    if (M.finished) { phase = PH_END; make_banner_end(); }
    else { phase = PH_SETBREAK; phase_t = 0; make_banner_set(); }
}

static void update_players(float dt) {
    for (int t = 0; t < 2; t++)
        for (int pi = 0; pi < MAX_ROSTER; pi++) {
            PState *st = &ps[t][pi];
            if (!st->on) continue;
            if (st->jd > -0.5f) { st->jd -= dt; if (st->jd <= 0) { st->jt = 0; st->jd = -1; } }
            if (st->jt >= 0) { st->jt += dt; if (st->jt >= JUMP_DUR) { st->jt = -1; st->land_t = 0; st->land_k = clampf(st->jh / JUMP_H, 0.4f, 1.3f); } }
            else if (st->land_t < 9) st->land_t += dt;
            if (st->an) {
                st->at += dt;
                if (st->at > ADEF[st->an].end) st->an = AN_NONE;
            }
            V3 target = phase == PH_AFTER ? st->ap : st->run ? st->to : st->home;
            float dx = target.x - st->pos.x, dz = target.z - st->pos.z, dist = sqrtf(dx * dx + dz * dz);
            // 공을 만진 뒤(접촉 0.12초 후) 다음 자리가 멀면 동작 자세를 풀고 걷기·달리기로 (리시브 자세로 미끄러지지 않게)
            // 다이빙·구르기·환호 같은 몸 전체 동작과 점프 중은 끝까지
            if (st->an && st->at > (receiving_anim(st->an)?0.10f:0.12f) && dist > (receiving_anim(st->an)?0.15f:0.45f) && st->jt < 0) {
                int a = st->an;
                bool whole = a == AN_DIVE || a == AN_DIVEROLL || a == AN_PANCAKE || a == AN_CHEER || a == AN_CHEER2 ||
                             a == AN_SAD || a == AN_HUDDLE || a == AN_HIFIVE;
                if (!whole) st->an = AN_NONE;
            }
            // 환호·실망·하이파이브·허들 중에는 그 자리에서 (미끄러지지 않게)
            bool stay = st->an && st->at >= 0 && (st->an == AN_CHEER || st->an == AN_CHEER2 || st->an == AN_SAD ||
                                                   st->an == AN_HIFIVE || st->an == AN_HUDDLE);
            float spd = st->run ? st->spd : clampf(dist / 1.9f, 1.0f, 2.6f);   // 제자리로 돌아갈 땐 걸어서 (남은 거리에 맞춰)
            bool carry_server=phase==PH_SETUP && t==R.serving && pi==R.server && toss_t<0;
            if(carry_server)spd=clampf(dist/1.4f,1.65f,2.4f);
            if (stay) spd = 0;
            // 동작 자세(리시브·토스 등)로 있는 동안엔 미끄러지지 않게 속도를 낮춘다 (다이빙·구르기는 제외)
            if (st->an && st->at >= 0 && !diving_anim(st->an) && !stay) spd = minf(spd, 1.1f);
            float want = minf(spd, sqrtf(2.0f * ACCEL * dist) + 0.4f);          // 도착 지점에서 멈출 수 있게 미리 감속
            // 접촉 0.4초 전부터는 남은 거리를 남은 시간에 맞춰 반드시 도착한다 (2026-11-26: 빠른 토스에 도움닫기가 늦어
            // 공을 달리면서 치거나 깊이로 1.9m 빗나갔다). 못 받는 공에 몸을 날리는 다이빙은 빼고
            if (st->run && st->an && st->at < 0 && (st->toucher || (st->an != AN_DIVE && st->an != AN_DIVEROLL && st->an != AN_PANCAKE))) {
                float left = -st->at;
                if (left < 0.4f) {
                    float need = dist / maxf(left, dt);
                    if (need > want) { want = need; st->cs = maxf(st->cs, need); if (need > st->need_max) st->need_max = need; }
                }
            }
            st->cs += clampf(want - st->cs, -ACCEL * 1.6f * dt, ACCEL * dt);
            float step = st->cs * dt;
            V3 before = st->pos;
            if (stay) { step = 0; st->cs = 0; }
            if (dist <= step || (dist < 0.03f)) {
                st->pos = v3(target.x, 0, target.z);
                st->cs = 0;
                if (st->leaving && phase != PH_SUB && phase != PH_AFTER) { st->on = false; st->leaving = false; }
                // 공을 기다리는 동안(접촉 전 동작)은 자리를 지킨다: 일찍 도착해 0.7초 뒤 run 이 풀리면 목표가 원래 자리(home)로
                // 바뀌어 공이 오기 전에 걸어 나갔다 (2026-11-26: 토스·리시브 때 공이 손에서 18~52cm 어긋난 원인)
                if (st->run && !(st->an && st->at < 0)) { st->hold -= dt; if (st->hold <= 0) st->run = false; }
            } else { st->pos.x += dx / dist * step; st->pos.z += dz / dist * step; }
            // 같은 팀 선수끼리 화면에서 겹치면 밀어낸다. 카메라가 옆에서 보므로 앞뒤(z)로 1.8m 떨어져도 그림은 겹친다:
            // z를 줄인 거리로 재고, 밀 때는 화면 가로(x)로 주로 비켜 선다. 동작 중인 선수는 그대로, 비키는 쪽은 한가한 선수
            if (st->an == AN_NONE && st->jt < 0 && !stay && !carry_server && !(phase == PH_AFTER && t == after_w))
                for (int o = 0; o < MAX_ROSTER; o++) {
                    PState *ot = &ps[t][o];
                    if (o == pi || !ot->on || ot->leaving) continue;
                    float ox = st->pos.x - ot->pos.x, oz = st->pos.z - ot->pos.z;
                    if (ox > SEP_R || ox < -SEP_R) continue;   // 대부분 여기서 걸러진다 (FPU가 없어 제곱근이 비싸다)
                    float od2 = ox * ox + oz * oz * SEP_ZK * SEP_ZK;
                    if (od2 >= SEP_R * SEP_R) continue;
                    float od = sqrtf(od2);
                    if (od < 0.001f) { ox = (pi < o) ? -0.1f : 0.1f; od = 0.1f; }
                    bool busy = ot->an != AN_NONE || ot->jt >= 0 ||
                        (phase==PH_SETUP && t==R.serving && o==R.server && toss_t<0);
                    float push = (SEP_R - od) * (busy ? 1.0f : 0.5f) * minf(dt * 8.0f, 1.0f);
                    float nx = ox / od, nz = oz * SEP_ZK * SEP_ZK / od;
                    float nl = sqrtf(nx * nx + nz * nz);
                    float px = st->pos.x + nx / nl * push;
                    if ((side(t) == 0 ? px > -0.4f : px < 0.4f)) nx = -nx * 0.3f;   // 네트를 넘지 않게: 뒤로
                    st->pos.x += nx / nl * push; st->pos.z = clampf(st->pos.z + nz / nl * push, -0.5f, 9.5f);
                }
            // 서 있는 선수는 네트에서 0.8m 안으로 들어오지 않는다 (큰 그림의 팔이 네트를 뚫어 보였다). 동작·점프 중은 그대로
            if (st->an == AN_NONE && st->jt < 0) {
                float lim = 0.8f;
                if (side(t) == 0 && st->pos.x > -lim) st->pos.x = -lim;
                if (side(t) == 1 && st->pos.x < lim) st->pos.x = lim;
            }
            float mx = st->pos.x - before.x, mz = st->pos.z - before.z;
            if (dt > 0) { st->vx = lerpf(st->vx, mx / dt, 0.3f); st->vz = lerpf(st->vz, mz / dt, 0.3f); }
            st->dist += sqrtf(mx * mx + mz * mz);
            // 가감속 기울기: 화면 가로(x) 가속도 쪽으로 머리가 기운다 (출발 = 앞으로, 급정지 = 뒤로).
            // 공 접촉 앞뒤 0.05~0.2초와 공중에서는 풀어 손 위치(접촉 계산은 기울지 않은 그림 기준)를 지킨다
            if (dt > 0) {
                float ax = (st->vx - st->pvx) / dt;
                float tgt = clampf(ax * LEAN_K * quirk_of(&M.teams[t].roster[pi]).lean, -LEAN_MAX, LEAN_MAX);
                if (st->an) tgt *= clampf((absf(st->at) - 0.05f) / 0.15f, 0, 1);
                if (st->jt >= 0 || diving_anim(st->an)) tgt = 0;
                st->lean_w += ((tgt - st->lean) * 120.0f - st->lean_w * 14.0f) * dt;
                st->lean = clampf(st->lean + st->lean_w * dt, -LEAN_MAX, LEAN_MAX);
            }
            st->pvx = st->vx;
            // 포니테일: 달리면 뒤로 날리고, 점프 올라갈 땐 처지고 내려올 땐 떠오른다, 서 있으면 살랑
            float facing = side(t) == 0 ? 1.0f : -1.0f;
            float run_v = st->vx * facing;
            float h_tgt = -clampf(run_v * 0.11f, -0.7f, 0.7f) + sinf(tm_ * 2.3f + pi) * 0.06f;
            if (st->jt >= 0) h_tgt += cosf(st->jt / JUMP_DUR * 3.14159f) > 0 ? 0.35f : -0.55f;
            st->hair_w += ((h_tgt - st->hair_a) * 55.0f - st->hair_w * 5.5f) * dt;
            st->hair_a = clampf(st->hair_a + st->hair_w * dt, -1.1f, 1.1f);
        }
}

static int pick_frame(int t, int pi, PState *st, bool *flip);
static void update_setup(float dt) {
    int s = R.serving;
    PState *srv = &ps[s][R.server];
    V3 sp = R.serve_pos;
    // 드리블 공은 스프라이트의 실제 손 위치에서 바닥까지 오르내린다
    const Player *svp = &M.teams[s].roster[R.server];
    const SprFrame *bf = &SPR_FRAMES[hair_frame(svp, FR_BOUNCE)];
    V3 bounce_hand=hand_world(svp,sp,0,bf,side(s)==0?1.0f:-1.0f);
    float fwd=bounce_hand.x-sp.x, hand_y=bounce_hand.y;
    if (toss_t < 0) {   // 서브 위치로 걸어가는 동안: 전용 보행의 허리 앞 받침점에 공을 둔다
        // 공을 든 채 걸을 때는 일반 걷기와 구분한 전용 프레임의 공 중심을 쓴다.
        bool fl;
        int carry_frame=pick_frame(s, R.server, srv, &fl);
        const SprFrame *idf = &SPR_FRAMES[hair_frame(svp, carry_frame)];
        float dir = fl ? -1.0f : 1.0f;
        ball=hand_world(svp,srv->pos,0,idf,dir);
        float dist = sqrtf((srv->pos.x - sp.x) * (srv->pos.x - sp.x) + (srv->pos.z - sp.z) * (srv->pos.z - sp.z));
        // 멀리 있어도 시간이 지났다고 서브 위치로 순간이동시키지 않는다.
        if (phase_t > 0.5f && dist < 0.035f) { toss_t = 0; srv->pos = sp; }
        return;
    }
    // 서브 루틴(공 튕기기) → 토스 → 런업·점프
    int style = R.serve_style;
    V3 c = R.serve_contact;
    Quirk sq = quirk_of(&M.teams[s].roster[R.server]);
    float bt = R.routine * sq.bounce;                                // 공 튕기는 시간 (횟수 × 선수 박자)
    float rt = bt + sq.pause;                                        // + 공을 쥐고 숨 고르는 시간 (선수마다 다름)
    float tdur = style == SV_SPIKE ? 0.8f : (style == SV_JFLOAT ? 0.62f : 0.5f);
    float prev = toss_t;
    toss_t += dt;
    if (toss_t < rt) {
        float u = toss_t < bt ? fmodf(toss_t, sq.bounce) / sq.bounce : 0.0f;
        ball = v3(sp.x + fwd, hand_y - (hand_y - 0.11f) * sinf(u * 3.14159f), sp.z);
        srv->an = AN_NONE;
        bounce_frame = toss_t < bt;
        if(bounce_frame) {ball_ang+=5.0f*dt;ball_axis=0.35f;}
        return;
    }
    if (prev < rt + 0.0001f && (toss_t >= rt || rt == 0) && srv->an != AN_SERVE_SPIKE && srv->an != AN_SERVE_JF && srv->an != AN_SERVE_FLOAT)
        anim(s, R.server, style == SV_SPIKE ? AN_SERVE_SPIKE : (style == SV_JFLOAT ? AN_SERVE_JF : AN_SERVE_FLOAT), rt + tdur - toss_t);
    float tpeak = style == SV_SPIKE ? 5.2f : (style == SV_JFLOAT ? 3.9f : 3.0f);
    ball = arc(v3(sp.x + fwd, hand_y, sp.z), c, tpeak, clampf((toss_t - rt) / tdur, 0, 1));
    ball_ang+=(style==SV_SPIKE?5.0f:0.8f)*dt;
    int san = style == SV_SPIKE ? AN_SERVE_SPIKE : (style == SV_JFLOAT ? AN_SERVE_JF : AN_SERVE_FLOAT);
    if (prev < rt && toss_t >= rt) {
        run_to(s, R.server, stand_for(s, R.server, c, san), tdur * 0.8f);   // 타점이 손에 오게
        const Player *sv = &M.teams[s].roster[R.server];
        float j = style == SV_FLOAT ? 0 : jump_for(s, san, sv, 0, c.y, c.z) * jump_curve(0.32f / JUMP_DUR);
        const SprFrame *sf = &SPR_FRAMES[hair_frame(sv, contact_frame(san))];
        R.serve_contact = hand_world(sv, srv->to, j, sf, side(s)==0?1.0f:-1.0f);
        c = R.serve_contact;
        if (R.nbeats > 0 && R.beats[0].has_from) R.beats[0].from = c;
    }
    float jump_at = rt + tdur - 0.32f;
    if (style != SV_FLOAT && prev < jump_at && toss_t >= jump_at) { srv->jt = 0; srv->jh = jump_for(s, san, &M.teams[s].roster[R.server], 0, c.y, c.z); }
    if (toss_t >= rt + tdur) {
        toss_t = -1;
        phase = PH_PLAY; phase_t = 0;
        set_rally_homes();
        start_beat(0);
    }
}

// ── 공 접촉 정렬 측정 (L 누르면 표시): 접촉 순간 손(스프라이트 메타)과 공의 거리
static int dbg_n, dbg_badf, dbg_moving;
int dbg_backhit;   // 검사: 네트를 등지고 공격한 횟수 (native/contact_test.c)
static float dbg_dx, dbg_dy, dbg_dz, dbg_max;
static char dbg_txt[80];
static int pick_frame(int t, int pi, PState *st, bool *flip);
static int dir_frame(int f, int facing, bool *flip);
static void measure_contact(const Beat *b, const Beat *nb) {
    if (nb->pi < 0 || nb->kind == BK_BLOCK || nb->kind == BK_TOUCH) return;
    PState *st = &ps[nb->team][nb->pi];
    if (!st->on) return;
    const Player *pl = &M.teams[nb->team].roster[nb->pi];
    bool flip;
    int fi = pick_frame(nb->team, nb->pi, st, &flip);
    const SprFrame *fr = &SPR_FRAMES[hair_frame(pl, fi)];
    float dir = flip ? -1.0f : 1.0f;
    float jy = st->jt >= 0 ? jump_curve(st->jt / JUMP_DUR) * st->jh : 0;
    V3 hand=hand_world(pl, st->pos, jy, fr, dir);
    float hx=hand.x, hy=hand.y;
    float dx = absf(hx - b->to.x), dy = absf(hy - b->to.y), dz = absf(st->pos.z - b->to.z);
    if (st->need_max > MAX_RUN) dbg_catch++;
    if (st->need_max > dbg_catch_max) dbg_catch_max = st->need_max;
    if (st->need_max > MAX_RUN && getenv("SPIKE_CATCH_LOG")) fprintf(stderr, "빠름 종류%d 동작%d %.1fm/s 비트%.2f초\n", nb->kind, st->an, st->need_max, b->dur);
    dbg_n++; dbg_dx += dx; dbg_dy += dy; dbg_dz += dz; dbg_max = maxf(dbg_max, maxf(dx, maxf(dy, dz)));
#ifdef SPIKE_HOST
    if (getenv("SPIKE_CONTACT_LOG") && maxf(dx, maxf(dy, dz)) > 0.12f)
        fprintf(stderr, "어긋남 종류%d 동작%d 프레임%d  가로%.2f 높이%.2f 깊이%.2f  점프%.2f 달리는중%d\n", nb->kind, st->an, fi, dx, dy, dz, jy, st->run);
#endif
    bool f2 = false;
    if (!st->an || fi != dir_frame(contact_frame(st->an), st->facing, &f2)) dbg_badf++;   // 방향 그림도 같은 접촉 프레임
    if ((nb->kind == BK_ATTACK || nb->kind == BK_SERVE) && flip != (side(nb->team) == 1)) dbg_backhit++;   // 네트를 등지고 때림
    float ddx = st->to.x - st->pos.x, ddz = st->to.z - st->pos.z;
    if (st->run && ddx * ddx + ddz * ddz > 0.01f) dbg_moving++;
    snprintf(dbg_txt, sizeof(dbg_txt), "n%d dx%.2f dy%.2f max%.2f badf%d mov%d", dbg_n, dbg_dx / dbg_n, dbg_dy / dbg_n, dbg_max, dbg_badf, dbg_moving);
}
// 접촉 순간 손-공 거리 통계 (m): PC 판 검사 도구 native/contact_test.c 가 읽는다
void view_contact_stats(int *n, float *dx, float *dy, float *mx, int *badf) {
    *n = dbg_n; *dx = dbg_n ? dbg_dx / dbg_n : 0; *dy = dbg_n ? dbg_dy / dbg_n : 0; *mx = dbg_max; *badf = dbg_badf;
}
void view_contact_stats2(float *dz, int *moving) { *dz = dbg_n ? dbg_dz / dbg_n : 0; *moving = dbg_moving; }
static uint32_t pf_t[8];   // 그리기 구간별 시간 (us): 관중, 지우기, 바닥, 그림자, 선수·공, 효과, HUD
const char *view_debug(void) {
    snprintf(dbg_txt, sizeof(dbg_txt), "ba%lu cr%lu cl%lu fl%lu sh%lu ob%lu hud%lu", pf_t[7], pf_t[0], pf_t[1], pf_t[2], pf_t[3], pf_t[4], pf_t[6]);
    return dbg_txt;
}

// 공 비행 (2026-11-26 "엔진 정밀도"): 예전엔 비트마다 '시간'과 '최고 높이'를 둘 다 맞춘 포물선이라 거꾸로 계산하면
// 중력이 비트마다 18~27m/s² 로 제각각이었다(어떤 공은 둥둥, 어떤 공은 뚝). 이제 중력 하나 + 공기 저항 + 회전:
// - 중력 G_EFF: TV 중계 템포(실제 시간의 약 1.46배 빠르기)에 맞춘 9.8×1.46². 높이는 비트 시간에서 저절로 나온다
// - 공기 저항: 가로 속도가 빠를수록 날아가며 느려진다 (배구공 항력 계수로 k ≈ 0.045×속력)
// - 회전: 강타·스파이크 서브는 톱스핀으로 더 빨리 떨어지고, 무회전 플로터는 덜 떨어지며 흔들린다
#define G_EFF 21.0f
static float spin_g(const Beat *b) {
    if (b->kind == BK_ATTACK && b->shot == SH_POWER && b->akind != AK_DUMP) return 1.35f;
    if (b->kind == BK_SERVE) return b->wobble > 0 ? 0.85f : 1.3f;
    return 1.0f;
}
static V3 flight(V3 a, V3 c, float T, float t, float gm) {
    // 공기 저항(선형화)을 세 방향 모두에: dv/dt = -k·v - g.  k = 배구공 항력 계수 0.042/m × 평균 속력
    // (중계 템포 1.46배 시간에서도 같은 식). 도착 지점·시각이 정해져 있으므로 처음 속도를 거꾸로 구한다:
    //   x(t) = a + v0·(1-e^-kt)/k ,  y(t) = a.y + (v0y + g/k)(1-e^-kt)/k - g·t/k
    // → 맞는 순간 가장 빠르고 점점 느려진다 (강타 출발 속도 ≈ 도착 속도의 1.5배)
    T = maxf(T, 0.05f); t = clampf(t, 0, T);
    float g = G_EFF * gm, hx = c.x - a.x, hy = c.y - a.y, hz = c.z - a.z;
    float k = minf(0.042f * sqrtf(hx * hx + hy * hy + hz * hz) / T, 2.5f);
    if (k < 0.01f) k = 0.01f;
    float E = 1 - expf(-k * T), En = 1 - expf(-k * t);
    float u = En / E;                                   // 가로 진행률
    // 세로: y(t) = 직선 성분 + g·w(t),  w(t) = (T·En/E - t)/k ≥ 0
    float w = (T * u - t) / k;
    // 네트를 넘는 공은 반드시 네트 위로 (2.42m): 그 시각의 y 가 모자라면 g(회전·띄움)를 키운다
    // (화면 점프 한계로 타점이 2.6m 까지 내려간 강타가 네트 바로 뒤를 노리면 네트를 뚫고 지나갔다: 540번 중 39번)
    if ((a.x < 0) != (c.x < 0) && absf(hx) > 0.01f) {
        float un = -a.x / hx;
        float tn = -logf(1 - un * E) / k;
        if (tn > 0 && tn < T) {
            float wn = (T * un - tn) / k, lin = a.y + hy * un;
            if (wn > 0.0001f) g = maxf(g, (2.42f - lin) / wn);
        }
    }
    return v3(a.x + hx * u, a.y + hy * u + g * w, a.z + hz * u);
}

static void update_play(float dt) {
    Beat *b = &R.beats[bi];
    bt += dt;
    float u = clampf(bt / b->dur, 0, 1);
    V3 was = ball;
    // 카메라가 이동해도 선 직사각형인 손과 공의 수평 투영을 일치시킨다.
    if (bi+1<R.nbeats) {
        const Beat *nb=&R.beats[bi+1];
        if(nb->team>=0 && nb->team<2 && nb->pi>=0 && nb->kind!=BK_BLOCK && nb->kind!=BK_TOUCH) {
            const PState *st=&ps[nb->team][nb->pi];
            if(st->on && st->an && st->toucher) {
                const Player *p=&M.teams[nb->team].roster[nb->pi]; float dir;
                const SprFrame *fr=contact_fr(nb->team,p,st->an,st->facing,&dir);
                float dz=b->to.z-CAM_Z, db=dz*cos_t-(b->to.y*H_K-CAM_H)*sin_t;
                float jump=b->to.y-(fr->ground-fr->ny)*tex_m(p,fr)*db/dz/H_K;
                b->to.x=hand_world(p,st->to,jump,fr,dir).x;
            }
        }
    }
#ifdef OLD_ARC
    ball = arc(ball_from, b->to, b->peak, u);
#else
    ball = flight(ball_from, b->to, b->dur, bt, spin_g(b));
#endif
    ball_ang += ball_spin * dt;
    // 계측: 네트를 넘는 순간 공 높이 (네트 2.24m + 공 반지름) — native/contact_test.c
    if ((was.x < 0) != (ball.x < 0) && ball.z > -0.2f && ball.z < 9.2f) {
        float f = was.x / (was.x - ball.x), y = was.y + (ball.y - was.y) * f;
        dbg_net_n++; if (y < 2.35f) { dbg_net_low++; if (getenv("SPIKE_NET_LOG")) fprintf(stderr, "네트낮음 종류%d 기술%d 높이%.2f 시간%.2f 출발(%.1f,%.1f) 도착(%.1f,%.1f)\n", b->kind, b->shot, y, b->dur, ball_from.x, ball_from.y, b->to.x, b->to.y); } if (y < dbg_net_min || dbg_net_n == 1) dbg_net_min = y;
    }
    if (b->wobble > 0) {   // 무회전 플로터: 공이 흔들리며 날아온다
        float env = 4 * u * (1 - u);
        ball.z += sinf(u * 11) * b->wobble * env;
        ball.y += sinf(u * 17) * b->wobble * 0.5f * env;
    }
    if (bt >= b->dur) {
        if (bi + 1 < R.nbeats) measure_contact(b, &R.beats[bi + 1]);
        bi++;
        if (bi >= R.nbeats) finish_rally();
        else start_beat(bi);
    }
}

void view_update(float rdt) {
    camera_frame_dt=clampf(rdt,0.001f,0.05f);
    if (replay_on) {
        replay_time += rdt * 0.5f;
        float time = replay_frames[replay_first].time + replay_time;
        while (replay_index + 1 < replay_length && replay_frames[(replay_first + replay_index + 1) % REPLAY_N].time <= time) replay_index++;
        if (time > replay_frames[(replay_first + replay_length - 1) % REPLAY_N].time + 0.18f) view_replay_skip();
        return;
    }
    tm_ += rdt;
    caption_t += rdt;
    cheer = maxf(0, cheer - rdt * 0.6f);
    if (phase == PH_CUT) {
        cut_t += rdt;
        float len = cut_video ? (float)cutv->n / CUT_FPS : CUT_DUR;
        if (cut_t >= len) { phase = cut_ret; ui_hide_card(); if (cut_video) { cut_video = false; crowd_force = true; } }
        return;
    }
    if (phase == PH_END || phase == PH_DECIDE) {
        update_players(rdt);
        return;
    }
    impact_t = maxf(0, impact_t - rdt);
    if (hitstop > 0) { hitstop -= rdt; return; }   // 타격 순간: 모든 움직임을 잠깐 멈춘다
    float dt = rdt * speed;
    phase_t += dt;
    ball_sq_t += dt;
    if (cut_wait > 0) {
        if (phase != PH_PLAY && phase != PH_AFTER) cut_wait = 0;
        else if ((cut_wait -= dt) <= 0) { start_cut(cut_w_kind, cut_w_team, cut_w_pi); return; }
    }
    // 배속에서도 스프링·이동이 터지지 않게 1/15초 이하로 나눠서 (1/30초로 나누면 프레임이 한 번 밀린 2배속에서
    // 갱신이 두 배가 되고 → 또 밀리는 악순환으로 30fps에 갇혔다)
    { int n = (int)(dt / 0.07f) + 1; for (int k = 0; k < n; k++) update_players(dt / n); }
    switch (phase) {
    case PH_SETUP: update_setup(dt); break;
    case PH_PLAY: update_play(dt); break;
    case PH_AFTER: {
        // 바닥에 떨어진 공 (2026-12-07 다시 씀: 첫 튐이 약하고 1.6초 만에 딱 멈추고 회전이 따로 놀았다)
        //  · 닿는 순간 속도는 부드럽게 만든 ball_v 가 아니라 바로 앞 프레임의 실제 속도
        //  · 튈 때: 세로 반발 0.68, 가로는 바닥 마찰로 0.85 — 그 순간 회전도 굴러가는 속도에 맞춰진다
        //  · 구를 때: 굴림 저항이 작아 한참 굴러간다(게임 중력 21 기준 0.7m/s²), 회전 = 속도 / 반지름
        static V3 bp, bv;
        if (phase_t <= dt + 0.0001f) {
            bp = ball; bv = ball_vraw;
            float h = sqrtf(bv.x * bv.x + bv.z * bv.z);
            if (h < 0.5f) { bv.x = (bounce_to.x - bounce_from.x) * 0.8f; bv.z = (bounce_to.z - bounce_from.z) * 0.8f; }
            else if (h > 9) { bv.x *= 9 / h; bv.z *= 9 / h; }
            if (bv.y > -1.0f && bp.y <= 0.05f) bv.y = -absf(bv.y) - 4.0f;   // 이미 바닥이면 떨어지던 걸로
        }
        bool ground = false;
        for (int n = 0; n < 4; n++) {
            float h = dt / 4;
            bv.y -= G_EFF * h;
            bv.x -= bv.x * 0.12f * h; bv.z -= bv.z * 0.12f * h;   // 공기 저항
            bp = v3(bp.x + bv.x * h, bp.y + bv.y * h, bp.z + bv.z * h);
            if (bp.y < 0) {
                bp.y = 0; ground = true;
                if (bv.y < -1.5f) {   // 튐: 세기에 비례해 납작
                    ball_squash(clampf(-bv.y / 22, 0.08f, 0.3f), 1.5707963f);
                    bv.y = -0.68f * bv.y; bv.x *= 0.85f; bv.z *= 0.85f;
                } else {              // 구름
                    bv.y = 0;
                    float sp = sqrtf(bv.x * bv.x + bv.z * bv.z), dec = 0.7f * h;
                    float f = sp > dec ? (sp - dec) / sp : 0;
                    bv.x *= f; bv.z *= f;
                }
            }
        }
        ball = bp;
        {   // 회전: 바닥에 닿아 있으면 굴러가는 속도에 맞추고, 공중에선 그대로 (공기 중 감쇠는 아주 작게)
            float sp = sqrtf(bv.x * bv.x + bv.z * bv.z);
            if (ground) ball_spin = sp / 0.105f;
            else ball_spin *= expf(-0.3f * dt);
            if (sp > 0.05f) {   // 화면에서 굴러가는 방향에 수직인 축
                V2 a = p2(bp), c = p2(v3(bp.x + bv.x * 0.1f, bp.y, bp.z + bv.z * 0.1f));
                if (absf(c.x - a.x) + absf(c.y - a.y) > 0.01f) ball_axis = atan2f(c.y - a.y, c.x - a.x) + 1.5707963f;
            }
            ball_ang += ball_spin * dt;
        }
        after_react();
        if (phase_t >= 1.35f && phase_t - dt < 1.35f) after_gather();
        if (phase_t >= 1.35f)
            for (int t = 0; t < 2; t++)
                for (int pi = 0; pi < MAX_ROSTER; pi++) {
                    PState *st = &ps[t][pi];
                    if (!st->on || st->leaving || st->an != AN_NONE) continue;
                    if (t != after_w) { st->ap = st->home; continue; }   // 진 팀은 천천히 제자리로
                    float dx = st->ap.x - st->pos.x, dz = st->ap.z - st->pos.z;
                    if (st->react == 1 && dx * dx + dz * dz < 0.01f) { st->react = 2; anim(t, pi, AN_HIFIVE, 0.25f + randf() * 0.15f); }
                }
        if (phase_t >= 3.0f) after_done();
        break; }
    case PH_TIMEOUT:
        if (phase_t >= 3.4f) end_timeout();
        break;
    case PH_SUB:
        if (phase_t >= 2.6f) end_sub();
        break;
    case PH_SETBREAK:
        if (phase_t >= 3.2f) { nbanner = 0; nsubs = 0; prepare_rally(true); phase = PH_SETUP; phase_t = 0; toss_t = -1; }
        break;
    }
    V2 pb = p2(ball);
    for (int i = 5; i > 0; i--) { trail[i] = trail[i - 1]; trail_w[i] = trail_w[i - 1]; }
    trail[0] = pb; trail_w[0] = ball;
    if (ntrail < 6) ntrail++;
    // ── 중계 카메라 연출
    V3 bv = dt > 0.0001f ? v3((ball.x - ball_prev.x) / dt, (ball.y - ball_prev.y) / dt, (ball.z - ball_prev.z) / dt) : v3(0, 0, 0);
    ball_v = v3_lerp(ball_v, bv, 0.4f);
    ball_vraw = bv;
    ball_prev = ball;
    V3 bl = v3(ball.x + clampf(ball_v.x * 0.12f, -1.2f, 1.2f), ball.y, ball.z + clampf(ball_v.z * 0.12f, -1.0f, 1.0f));   // 공이 갈 곳
    V3 ft = v3(0, 0.6f, 4.5f);
    float zt = 1.0f, fs = 2.2f;
    switch (phase) {
    case PH_SETUP: {
        V3 sp = ps[R.serving][R.server].pos;
        Quirk sq = quirk_of(&M.teams[R.serving].roster[R.server]);
        float rt = R.routine * sq.bounce + sq.pause;   // update_setup 과 같은 계산
        if (toss_t < 0) { ft = v3(sp.x * 0.85f, 1.0f, sp.z * 0.7f + 1.4f); zt = 1.8f; }
        else if (toss_t < rt - 0.3f) { ft = v3(sp.x, 1.1f, sp.z * 0.9f + 0.4f); zt = 2.6f; fs = 3.0f; }   // 서브 루틴 클로즈업 (토스 0.3초 전부터 미리 넓혀 공과 발이 같이 들어오게)
        else { ft = v3(sp.x * 0.6f, 1.0f, lerpf(4.5f, sp.z, 0.4f)); zt = 1.45f; fs = 3.2f; }
        break;
    }
    case PH_PLAY: {
        const Beat *cb = bi < R.nbeats ? &R.beats[bi] : 0;
        V3 target = cb ? cb->to : bl;
        // 공만 뒤쫓지 않고 다음 접촉 지점도 함께 보며 들어간다.
        ft = v3(lerpf(bl.x, target.x, 0.35f), clampf(lerpf(ball.y, target.y, 0.35f)*0.55f, 0.9f, 2.2f), lerpf(4.5f, lerpf(bl.z,target.z,0.35f),0.65f));
        zt = 1.55f; fs = 6.0f;
        if (cb && cb->kind == BK_SET) zt = 1.7f;
        if (cb && (cb->kind == BK_ATTACK || cb->kind == BK_BLOCK)) zt = 1.95f;
        // 공과 접촉 지점이 멀면 먼저 풀어 주고, 가까워질 때 당긴다.
        float spread = sqrtf((ball.x-target.x)*(ball.x-target.x)+(ball.z-target.z)*(ball.z-target.z));
        zt -= clampf(spread-2.0f,0,6.0f)*0.07f;
        break;
    }
    case PH_AFTER: {   // 득점한 쪽 세리머니로 다가간다
        int w = after_w;
        if (phase_t < 1.2f) { ft = v3(ball.x, 0.8f, lerpf(4.5f, ball.z, 0.7f)); zt = 1.9f; fs = 6.0f; }   // 먼저 공이 떨어져 튀는 곳
        else {   // 그다음 이긴 팀 세리머니, 굴러가는 공도 화면 안에 걸치게
            float cx = side(w) == 0 ? -4.0f : 4.0f;
            ft = v3(lerpf(cx, ball.x, 0.25f), 1.0f, 4.0f);
            zt = 1.9f; fs = 1.8f;
        }
        break;
    }
    case PH_SUB:
        if (nsubs > 0) { ft = v3(side(subs[0].team) == 0 ? -1.9f : 1.9f, 1.0f, -1.8f); zt = 2.6f; fs = 2.2f; }
        break;
    case PH_TIMEOUT:
    case PH_DECIDE: {
        int t = phase == PH_TIMEOUT ? timeout_team : M.human;
        if (t < 0) t = 0;
        ft = v3(side(t) == 0 ? -6.0f : 6.0f, 1.0f, -1.2f);
        zt = 2.6f; fs = 1.8f;
        break;
    }
    default: break;
    }
    float camera_dt = minf(rdt, 0.05f);
    float a = 1 - expf(-camera_dt * fs);
    focus = v3_lerp(focus, ft, a);
    zt = minf(zt * ZOOM_K, 3.6f);   // 자세별 스프라이트 영역은 최대 160×128
    zoom += clampf((zt-zoom)*(1-expf(-camera_dt*4.0f)), -camera_dt*2.0f, camera_dt*1.2f);
    cam_x = lerpf(cam_x, clampf(focus.x * 0.6f, -4.5f, 4.5f), 1 - expf(-camera_dt * 7.0f));
    shake_amt = maxf(0, shake_amt - rdt * 18);
    if (phase == PH_PLAY && !replay_on) replay_record(dt);
}

// ─────────────────────────────── 그리기: 코트

static Col team_col(int t) { return col_rgb(M.teams[t].rgb); }

static void quad3(V3 a, V3 b, V3 c, V3 d, Col col, int alpha) { r3_quad(p2(a), p2(b), p2(c), p2(d), col, alpha); }
static void line3(V3 a, V3 b, float w, Col col, int alpha) { V2 p = p2(a), q = p2(b); r3_line(p.x, p.y, q.x, q.y, w, col, alpha); }
// 바닥: 격자 꼭짓점을 한 번만 투영해서 사각형·코트 라인이 같이 쓴다 (FPU가 없어 투영이 비싸다: 약 230회 → 64회)
static bool offscreen4(V2 a, V2 b, V2 c, V2 d) {
    if (a.x < 0 && b.x < 0 && c.x < 0 && d.x < 0) return true;
    if (a.x > 256 && b.x > 256 && c.x > 256 && d.x > 256) return true;
    if (a.y < 0 && b.y < 0 && c.y < 0 && d.y < 0) return true;
    return a.y > 192 && b.y > 192 && c.y > 192 && d.y > 192;
}
// 경기장 조명: 코트 가운데가 가장 밝고 바깥으로 갈수록 어두워진다. 네트 쪽에 반사광 띠
static Col lit(Col base, float x, float z, float amb) {
    float dx = x * 0.07f, dz = (z - 4.5f) * 0.11f;
    float k = amb + (1.0f - amb) * maxf(0.0f, 1.0f - (dx * dx + dz * dz));
    float sheen = maxf(0.0f, 1.0f - absf(z - 3.2f) * 0.35f) * maxf(0.0f, 1.0f - absf(x) * 0.08f) * 0.18f;   // 광택
    int r = (int)(base.r * k + 255 * sheen), g = (int)(base.g * k + 230 * sheen), bb = (int)(base.b * k + 200 * sheen);
    return (Col){(uint8_t)(r > 255 ? 255 : r), (uint8_t)(g > 255 ? 255 : g), (uint8_t)(bb > 255 ? 255 : bb)};
}
static void draw_floor(void) {
    static V2 FO[9][4], FC[7][4];   // 바깥 바닥 (x -40..40 8칸, z -5..13 3칸) / 코트 (x -9..9 3m 간격, z 0..9 3m 간격)
    // 같은 y·z 줄 위의 점은 깊이가 같아 화면 x가 월드 x에 정비례: 줄마다 양 끝 두 점만 투영하고 사이는 보간
    for (int k = 0; k <= 3; k++) {
        V2 a = p2(v3(-40, 0, -5.0f + 6.0f * k)), b = p2(v3(40, 0, -5.0f + 6.0f * k));
        for (int i = 0; i <= 8; i++) FO[i][k] = v2(lerpf(a.x, b.x, i / 8.0f), a.y);
        V2 c = p2(v3(-9, 0, 3.0f * k)), d = p2(v3(9, 0, 3.0f * k));
        for (int i = 0; i <= 6; i++) FC[i][k] = v2(lerpf(c.x, d.x, i / 6.0f), c.y);
    }
    Col out = col_hex(0x2a6e9c), court = col_hex(0xe88440), mid = col_hex(0xf09a58), L = col_hex(0xf4f4f4);
    static Col CO[9][4], CC[7][4], CM[7][4];   // 조명 색은 카메라와 무관: 처음 한 번만 계산
    static bool lit_done;
    if (!lit_done) {
        for (int i = 0; i <= 8; i++)
            for (int k = 0; k <= 3; k++) CO[i][k] = lit(out, -40.0f + 10.0f * i, -5.0f + 6.0f * k, 0.45f);
        for (int i = 0; i <= 6; i++)
            for (int k = 0; k <= 3; k++) {
                CC[i][k] = lit(court, -9.0f + 3.0f * i, 3.0f * k, 0.62f);
                CM[i][k] = lit(mid, -9.0f + 3.0f * i, 3.0f * k, 0.62f);
            }
        lit_done = true;
    }
    for (int i = 0; i < 8; i++)
        for (int k = 0; k < 3; k++)
            if (!offscreen4(FO[i][k], FO[i + 1][k], FO[i + 1][k + 1], FO[i][k + 1]))
                r3_quad_g(FO[i][k], FO[i + 1][k], FO[i + 1][k + 1], FO[i][k + 1], CO[i][k], CO[i + 1][k], CO[i + 1][k + 1], CO[i][k + 1]);
    // 코트 끝 벽 광고판 띠: 3m 판마다 다른 색, 아래 어둡고 위 밝게 (관중석 그림의 광고판과 같은 색 계열)
    {
        static const uint32_t ADC[6] = {0xe6338c, 0x20b8d8, 0xf2c230, 0xf07a2a, 0x3a5ce0, 0x9a3ad8};
        V2 A = p2(v3(-30, 0, 13)), B = p2(v3(30, 0, 13)), At = p2(v3(-30, 0.9f, 13)), Bt = p2(v3(30, 0.9f, 13));
        for (int i = -10; i < 10; i++) {
            float u0 = (i * 3.0f + 30) / 60.0f, u1 = (i * 3.0f + 32.9f) / 60.0f;
            V2 a0 = v2(lerpf(A.x, B.x, u0), A.y), a1 = v2(lerpf(A.x, B.x, u1), A.y);
            V2 b0 = v2(lerpf(At.x, Bt.x, u0), At.y), b1 = v2(lerpf(At.x, Bt.x, u1), At.y);
            if (offscreen4(a0, a1, b1, b0)) continue;
            Col c = col_hex(ADC[(i + 10) % 6]);
            Col dk = (Col){(uint8_t)(c.r / 2), (uint8_t)(c.g / 2), (uint8_t)(c.b / 2)};
            r3_quad_g(a0, a1, b1, b0, dk, dk, c, c);
        }
        line3(v3(-40, 0.9f, 13), v3(40, 0.9f, 13), 1, col_hex(0xffffff), 31);   // 위 테두리
    }
    for (int i = 0; i < 6; i++)
        for (int k = 0; k < 3; k++)
            if (!offscreen4(FC[i][k], FC[i + 1][k], FC[i + 1][k + 1], FC[i][k + 1]))
            {
                Col (*G)[4] = (i == 2 || i == 3) ? CM : CC;
                r3_quad_g(FC[i][k], FC[i + 1][k], FC[i + 1][k + 1], FC[i][k + 1], G[i][k], G[i + 1][k], G[i + 1][k + 1], G[i][k + 1]);
            }
    // 엔드라인: 원근 투영에서도 직선은 직선이라 한 줄로 (조각내면 AA 비용이 6배)
    r3_line_aa(FC[0][0].x, FC[0][0].y, FC[6][0].x, FC[6][0].y, 1, L);
    r3_line_aa(FC[0][3].x, FC[0][3].y, FC[6][3].x, FC[6][3].y, 1, L);
    static const int LX_[5] = {0, 6, 3, 2, 4};   // 사이드라인 둘, 센터라인, 3m 라인 둘
    static const float LW_[5] = {1, 1, 1, 0.8f, 0.8f};
    for (int j = 0; j < 5; j++) r3_line_aa(FC[LX_[j]][0].x, FC[LX_[j]][0].y, FC[LX_[j]][3].x, FC[LX_[j]][3].y, LW_[j], L);
}

static V3 foot_p[2][MAX_ROSTER];   // 그림자에서 투영한 발 위치: 땅에 있는 선수는 draw_player가 다시 쓴다 (FPU가 없어 투영이 비싸다)
static void draw_shadows(void) {
    for (int t = 0; t < 2; t++)
        for (int pi = 0; pi < MAX_ROSTER; pi++) {
            if (!ps[t][pi].on) continue;
            V3 f = foot_p[t][pi] = proj(v3(ps[t][pi].pos.x, 0, ps[t][pi].pos.z));
            r3_ellipse(roundf(f.x), roundf(f.y), roundf(0.36f * f.z * 2) * 0.5f, roundf(0.13f * f.z * 2) * 0.5f, col_hex(0x000000), 10);
        }
    if (phase != PH_SETBREAK) {
        V3 g = proj(v3(ball.x, 0, ball.z));
        float hk = clampf(ball.y / 4, 0, 1);
        r3_ellipse(g.x, g.y, 0.15f * g.z * (0.85f + 0.5f * hk), 0.055f * g.z * (0.85f + 0.5f * hk), col_hex(0x000000), (int)clampf(16 - ball.y * 3, 3, 16));
    }
}

static void line3_aa(V3 a, V3 b, float w, Col col) { V2 p = p2(a), q = p2(b); r3_line_aa(p.x, p.y, q.x, q.y, w, col); }

static void draw_net(void) {
    float nh = 2.24f;
    Col post = col_hex(0xc9ccd6);
    line3_aa(v3(0, 0, -0.7f), v3(0, nh + 0.2f, -0.7f), 1.6f, post);
    line3_aa(v3(0, 0, 9.7f), v3(0, nh + 0.2f, 9.7f), 1.6f, post);
    quad3(v3(0, nh, 0), v3(0, nh, 9), v3(0, nh - 1, 9), v3(0, nh - 1, 0), col_hex(0x0a0c14), 15);
    for (int i = 1; i < 6; i++) line3(v3(0, nh, i * 1.5f), v3(0, nh - 1, i * 1.5f), 0.5f, col_hex(0xffffff), 6);
    line3_aa(v3(0, nh, -0.7f), v3(0, nh, 9.7f), 1.7f, col_hex(0xffffff));
    line3_aa(v3(0, nh - 1, 0), v3(0, nh - 1, 9), 0.8f, col_hex(0xd8d8d8));
    for (int k = 0; k < 2; k++) {   // 안테나: 빨강·흰색 두 토막
        line3(v3(0, nh - 0.2f, k * 9.0f), v3(0, nh + 0.3f, k * 9.0f), 1.1f, col_hex(0xe63946), 31);
        line3(v3(0, nh + 0.3f, k * 9.0f), v3(0, nh + 0.8f, k * 9.0f), 1.1f, col_hex(0xffffff), 31);
    }
}

// 지금 보여줄 프레임: 동작 중이면 동작 표, 아니면 이동·대기
// 방향 그림 고르기: E·NE·N·SE·S 는 그 그림(없으면 원래 프레임), W·NW·SW 는 E·NE·SE 를 좌우 반전 (sprite_data SPR_DIR)
static int dir_frame(int f, int facing, bool *flip) {
    switch (facing & 7) {
    case 1: return SPR_DIR[f][0];
    case 2: return SPR_DIR[f][1];
    case 3: *flip = !*flip; return SPR_DIR[f][0];
    case 4: *flip = !*flip; return f;
    case 5: *flip = !*flip; return SPR_DIR[f][2];
    case 6: return SPR_DIR[f][3];
    case 7: return SPR_DIR[f][2];
    }
    return f;
}

static bool defensive_wait(int t, const PState *st) {
    if(st->leaving) return false;
    if(phase==PH_SETUP) return t!=R.serving;
    if(phase!=PH_PLAY || bi>=R.nbeats) return false;
    const Beat *b=&R.beats[bi];
    return b->team!=t && (b->kind==BK_SERVE || b->kind==BK_SET || b->kind==BK_ATTACK || b->kind==BK_FREE);
}

static bool receiving_anim(int an) {
    return an==AN_PASS || an==AN_PASSSIDE || an==AN_PASSLOW || an==AN_PASSCHEST || an==AN_OVERPASS ||
           an==AN_DIG || an==AN_DIGLOW || an==AN_DIGKNEE || an==AN_DIGSIDE || an==AN_DIGHIGH;
}

// 걷기 14장: 한 걸음 = 디딤·사이·무릎 굽힘·사이·교차·사이 6장을 고르게, 겹치는 디딤 자세(WALK3·WALK7)는 짧게
// (2026-12-06 사용자 "걸을 때 또각또각" — 한 걸음이 3장뿐이던 것에 사이 그림 6장을 넣음)
static int step14_at(float distance,float cycle,bool backward) {   // 14장 걷기 주기의 칸 번호 (걷기·공 들고 걷기 공용)
    float phase=distance/cycle;phase-=floorf(phase);
    if(backward)phase=0.999999f-phase;
    int half=phase>=0.5f?7:0;float h=(phase-(half?0.5f:0.0f))*2.0f;   // 반걸음 안 0..1
    int k=h>=0.92f?6:(int)(h/0.92f*6.0f);
    return half+k;
}

static int walk_frame_at(float distance,bool backward) {
    static const int frames[14]={FR_WALK0,FR_WALK0_WALK1,FR_WALK1,FR_WALK1_WALK2,FR_WALK2,FR_WALK2_WALK3,FR_WALK3,
                                 FR_WALK4,FR_WALK4_WALK5,FR_WALK5,FR_WALK5_WALK6,FR_WALK6,FR_WALK6_WALK7,FR_WALK7};
    return frames[step14_at(distance,1.08f,backward)];
}

static bool walking_frame(int f) {
    switch(f) {
    case FR_WALK0:case FR_WALK1:case FR_WALK2:case FR_WALK3:
    case FR_WALK4:case FR_WALK5:case FR_WALK6:case FR_WALK7:
    case FR_WALK0_WALK1:case FR_WALK1_WALK2:case FR_WALK2_WALK3:
    case FR_WALK4_WALK5:case FR_WALK5_WALK6:case FR_WALK6_WALK7:return true;
    default:return false;
    }
}

static int pick_frame(int t, int pi, PState *st, bool *flip) {
    if (replay_on) {
        const ReplayPlayer *p = &replay_frames[(replay_first + replay_index) % REPLAY_N].players[t][pi];
        *flip = p->flip; return p->frame;
    }
    *flip = side(t) == 1;    // 기본: 네트를 본다 (팀0 오른쪽, 팀1 왼쪽)
    float sp = sqrtf(st->vx * st->vx + st->vz * st->vz);
    float motion_speed=maxf(sp,st->cs);
    if(phase==PH_SETUP && t==R.serving && pi==R.server && toss_t<0) {
        // 공을 든 양팔은 고정하고 전용 보행 주기만 진행한다. 공도 이 프레임의 받침점에 붙인다.
        if((side(t)==0?-st->vx:st->vx)>0.1f) *flip=!*flip;
        static const int CARRY[14]={FR_CARRY0,FR_CARRY0_CARRY1,FR_CARRY1,FR_CARRY1_CARRY2,FR_CARRY2,FR_CARRY2_CARRY3,FR_CARRY3,
                                    FR_CARRY4,FR_CARRY4_CARRY5,FR_CARRY5,FR_CARRY5_CARRY6,FR_CARRY6,FR_CARRY6_CARRY7,FR_CARRY7};
        return sp<0.22f ? FR_CARRY2 : CARRY[step14_at(st->dist,1.12f,false)];
    }
    V3 move_target=st->run?st->to:st->home;
    float remaining=absf(move_target.x-st->pos.x)+absf(move_target.z-st->pos.z);
    bool migrating=motion_speed>0.2f && remaining>0.04f;
    bool moving_receive=receiving_anim(st->an) && migrating && (st->at< -0.035f || st->at>0.075f);
    if (st->an && !moving_receive && st->at >= ADEF[st->an].k[0].t) {
        const AnimDef *d = &ADEF[st->an];
        int f = d->k[0].f;
        for (int i = 0; i < d->n; i++) if (st->at >= d->k[i].t) f = d->k[i].f;
        // 도움닫기 첫 자세에서 아직 달리고 있으면 달리기 동작을 이어 간다
        bool upright_recovery=(f==FR_READY0 || f==FR_IDLE0) && migrating;
        if(!upright_recovery && !(f==FR_APPR0 && sp>2.0f && st->jt<0))return dir_frame(f,st->facing,flip);
    }
    if (phase == PH_SETUP && t == R.serving && pi == R.server && toss_t >= 0 && bounce_frame) return FR_BOUNCE;
    st->gait_moving=motion_speed>(st->gait_moving?0.12f:0.28f);
    if (st->gait_moving) {
        float away = side(t) == 0 ? -st->vx : st->vx;
        if(away>0.45f)st->gait_away=true;
        else if(away< -0.45f)st->gait_away=false;
        if(st->gait_kind==2 && sp<2.7f)st->gait_kind=1;
        if(st->gait_kind==1 && sp<2.0f)st->gait_kind=0;
        if(st->gait_kind==0 && sp>2.4f)st->gait_kind=1;
        if(st->gait_kind==1 && sp>3.3f)st->gait_kind=2;
        bool urgent=st->an!=AN_NONE && st->at<0;
        bool in_play = defensive_wait(t,st) || urgent;
        // 경기 중이어도 급한 접촉·수비가 아닌 느린 자리 이동은 팔을 풀고 걷는다.
        if(!in_play && st->gait_kind==0) {
            if(st->gait_away)*flip=!*flip;
            return walk_frame_at(st->dist,false);
        }
        // 옆걸음·블로킹 이동 대체 그림은 손을 모은 정지 자세라 이동에 쓰지 않는다.
        // 별도 이동 원화가 생기기 전까지는 이동 방향과 속도에 맞는 보행을 사용한다.
        if(in_play && st->gait_away && st->gait_kind==0)return walk_frame_at(st->dist,true);
        if(st->gait_away)*flip=!*flip;
        if(st->gait_kind==0)return walk_frame_at(st->dist,false);
        if(st->gait_kind==1) {
            static const int JOG[6]={FR_JOG0,FR_JOG1,FR_JOG2,FR_JOG3,FR_JOG4,FR_JOG5};
            return JOG[(int)(st->dist/0.20f)%6];
        }
        static const int RUN[12]={FR_RUN0,FR_RUN0_RUN4,FR_RUN4,FR_RUN4_RUN1,FR_RUN1,FR_RUN1_RUN2,FR_RUN2,FR_RUN2_RUN5,FR_RUN5,FR_RUN5_RUN3,FR_RUN3,FR_RUN3_RUN0};
        return RUN[(int)(st->dist/0.19f)%12];
    }
    st->gait_kind=0;
    // 접촉 준비가 시작되기 전에는 손을 벌려 둔다. 손을 모으는 단계는 동작 표에서만 부른다.
    if(receiving_anim(st->an) && st->at<0) return dir_frame(FR_DIG0,st->facing,flip);
    if(defensive_wait(t,st)) return absf(st->pos.x)<1.6f ? FR_BLOCKREADY : FR_DIG0;
    return FR_IDLE0;
}

static void replay_record(float dt) {
    if (!replay_frames) return;
    replay_clock += dt;
    ReplayFrame *f = &replay_frames[replay_write];
    f->time = replay_clock; f->ball = ball; f->zoom = zoom; f->cam = cam_x;
    f->ball_angle=ball_ang;f->ball_axis=ball_axis;
    for (int t=0;t<2;t++) for (int i=0;i<MAX_ROSTER;i++) {
        PState *p=&ps[t][i]; ReplayPlayer *r=&f->players[t][i]; bool flip;
        r->pos=p->pos; r->on=p->on; r->jump=p->jt>=0?jump_curve(p->jt/JUMP_DUR)*p->jh:0;
        r->frame=pick_frame(t,i,p,&flip); r->flip=flip;
    }
    replay_write=(replay_write+1)%REPLAY_N; if(replay_count<REPLAY_N) replay_count++;
}
static void replay_start(void) {
    replay_first=(replay_write-replay_count+REPLAY_N)%REPLAY_N;
    float end=replay_frames[(replay_write+REPLAY_N-1)%REPLAY_N].time;
    while(replay_count>1 && replay_frames[replay_first].time<end-2.2f) { replay_first=(replay_first+1)%REPLAY_N; replay_count--; }
    replay_length=replay_count; replay_index=0; replay_time=0;
    replay_live_focus=focus; replay_live_zoom=zoom; replay_live_cam=cam_x; replay_on=true;
}

// 텍스처 칸 빌려주기: 이번 프레임에 그려지는 선수에게만 칸을 준다 (두 뱅크 총 12칸)
static int slot_owner[SLOT_TOTAL], slot_used[SLOT_TOTAL], draw_frame_no = 1;
static void slots_reset(void) {
    for (int i = 0; i < SLOT_TOTAL; i++) { slot_owner[i] = -1; slot_used[i] = 0; }
}
static int slot_for(int key) {
    for (int i = 0; i < SLOT_TOTAL; i++)
        if (slot_owner[i] == key) { slot_used[i] = draw_frame_no; return i; }
    int best = -1;
    for (int i = 0; i < SLOT_TOTAL; i++)
        if (slot_used[i] < draw_frame_no && (best < 0 || slot_used[i] < slot_used[best])) best = i;
    if (best < 0) best = 0;
    slot_owner[best] = key;
    slot_used[best] = draw_frame_no;
    slot_frame[best] = -1;   // 새 주인: 프레임을 다시 올린다
    return best;
}

// 프레임 풀기: 롬에는 LZ 압축(5배). 푼 프레임은 최근에 쓴 24장까지 기억해 둔다 (여러 선수가 같은 자세 프레임을 같이 쓴다)
// 칸 전송(수직 귀선 때)이 기다리는 프레임은 이번에 쓴 것이라 가장 최근 → 24장 안에서 지워지지 않는다
#define SPR_CACHE 24   // 최대 칸 확장 후에도 이전과 비슷한 캐시 메모리 사용
_Static_assert(SPR_W == SLOT_W && SPR_H == SLOT_H, "압축 프레임과 텍스처 행 간격 불일치");
_Static_assert(SPR_CACHE >= SLOT_TOTAL * 2, "전송 대기 프레임을 보존할 캐시 부족");
static uint8_t spr_cache[SPR_CACHE][SPR_BYTES] __attribute__((aligned(32)));
static int16_t spr_cache_fi[SPR_CACHE] = {[0 ... SPR_CACHE - 1] = -1};
static uint32_t spr_cache_t[SPR_CACHE], spr_clock;
uint32_t spr_unpacks;   // 성능 확인용: 실제로 푼 횟수
static const uint8_t *spr_unpack(int slot, int fi) {
    (void)slot;
    int old = 0;
    for (int i = 0; i < SPR_CACHE; i++) {
        if (spr_cache_fi[i] == fi) { spr_cache_t[i] = ++spr_clock; return spr_cache[i]; }
        if (spr_cache_t[i] < spr_cache_t[old]) old = i;
    }
    swiDecompressLZSSWram(spr_store_frame(fi), spr_cache[old]);   // NDS 는 롬 파일 시스템에서 이 프레임만 읽어 온다 (spr_store.c)
    DC_FlushRange(spr_cache[old], SPR_BYTES);   // DMA 는 캐시가 아닌 메모리를 읽는다
    spr_cache_fi[old] = (int16_t)fi;
    spr_cache_t[old] = ++spr_clock;
    spr_unpacks++;
    return spr_cache[old];
}

static void draw_player(int t, int pi) {
    PState *st = &ps[t][pi];
    const Player *d = &M.teams[t].roster[pi];
    float jy = st->jt >= 0 ? jump_curve(st->jt / JUMP_DUR) * st->jh : 0;
    V3 f = jy > 0 ? proj(v3(st->pos.x, jy, st->pos.z)) : foot_p[t][pi];
    bool flip;
    int fi = pick_frame(t, pi, st, &flip);
    int fz = hair_frame(d, fi);
    const SprFrame *fr = &SPR_FRAMES[fz];
    float s = tex_m(d, fr) * f.z;
    // 떨림 막기 (2026-11-26 "엔진 정밀도"): DS 3D 는 꼭짓점을 화면 픽셀에 맞춘다. 네 모서리가 따로 반올림되면
    // 폭·높이가 프레임마다 ±1픽셀 바뀌어 그림이 숨 쉬듯 떨렸다 → 폭을 정수로 정하고(0.6픽셀 넘게 변할 때만 갱신),
    // 높이도 정수, 위치는 왼쪽 위 한 점만 반올림한다
    bool smooth_walk=walking_frame(fi) || (fi>=FR_CARRY0 && fi<=FR_CARRY7);
    float wpx = fr->w * s;
    if(!smooth_walk) {
        if(st->wpx<1 || absf(wpx-st->wpx)>0.6f)st->wpx=roundf(wpx);
        wpx=st->wpx;s=wpx/fr->w;
    }
    float hpx=smooth_walk?fr->h*s:roundf(fr->h*s);
    float fx = flip ? (fr->w - fr->fx) : fr->fx;
    float left = f.x - fx * s, top = f.y - fr->ground * s;
    if (fi == FR_READY0 || fi == FR_IDLE0) { Quirk qk = quirk_of(d); top += sinf(tm_ * qk.bob_hz + pi * 1.7f + qk.sway) * qk.bob_amp * (s > 0.5f ? 1.0f : 0.5f); }   // 숨쉬기
    if(!smooth_walk){left=roundf(left);top=roundf(top);}
    V2 q[4] = {v2(left, top), v2(left + wpx, top), v2(left + wpx, top + hpx), v2(left, top + hpx)};
    // v0.3 코드 연출: 발(바닥선)을 고정한 채 세로로 누르고·늘이고(넓이는 대략 유지), 머리 쪽을 가속도 방향으로 민다.
    // 리플레이는 기록된 그림만 다시 보여 주므로 연출을 끈다
    if (!replay_on) {
        float sq = 1;
        if (st->jd >= 0 && st->jd < 0.09f) sq = 1 - SQ_PRE * (1 - st->jd / 0.09f);               // 도약 직전 웅크림
        else if (st->jt >= 0 && st->jt < 0.14f) sq = 1 + SQ_UP * (1 - st->jt / 0.14f);           // 떠오르며 늘어남
        else if (st->land_t < 0.35f) sq = 1 - SQ_LAND * st->land_k * expf(-st->land_t * 12) * cosf(st->land_t * 24);   // 착지 눌림 → 출렁
        float lean = st->lean;   // 스프링이 늦게 풀려도 접촉 순간엔 정확히 0 (접촉 계산은 기울지 않은 그림 기준)
        if (st->an) lean *= clampf((absf(st->at) - 0.05f) / 0.15f, 0, 1);
        if (sq != 1 || absf(lean) > 0.004f) {
            float gy = top + fr->ground * s, gx = f.x, wq = 1 + (1 - sq) * 0.6f;
            for (int i = 0; i < 4; i++) {
                float y = gy + (q[i].y - gy) * sq;
                q[i] = v2(gx + (q[i].x - gx) * wq + lean * (gy - y), y);
            }
        }
    }
    int slot = slot_for(t * 12 + pi);
    if (slot_frame[slot] != fz) { r3_slot_set(slot, spr_unpack(slot, fz), fr->w, fr->h); slot_frame[slot] = fz; }
    float u0 = slot_u(slot), u1 = u0 + fr->w, v0 = slot_v(slot);
    if (flip) { float k = u0; u0 = u1; u1 = k; }
    int pal = t * 12 + pi;
    r3_sprite_bank(slot_bank(slot));
    r3_sprite(q, u0, v0, u1, v0 + fr->h, pal, 31);
    r3_sprite_bank(0);
    // 헤어 장식 (포니테일·똥머리·긴 묶음): 머리 중심에 붙이고 고개 각도만큼 돌린다
    if (d->hair_style && !SPR_BUILTIN_HAIR) {
        float hx = flip ? fr->w - fr->hx : fr->hx;
        V2 hc = v2(left + hx * s, top + fr->hy * s);
        float ang = (fr->ha * 0.0174533f + st->hair_a) * (flip ? -1.0f : 1.0f);
        float c = cosf(ang), sn = sinf(ang), h8 = 8 * s * (SPR_BASE_W / 48.0f);   // 헤어 타일은 48폭 기준 크기
        static const float OFF[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        V2 hq[4];
        for (int i = 0; i < 4; i++) {
            float ox = OFF[i][0] * h8, oy = OFF[i][1] * h8;
            hq[i] = v2(hc.x + ox * c - oy * sn, hc.y + ox * sn + oy * c);
        }
        float hu0 = d->hair_style * 16, hu1 = hu0 + 16;
        if (flip) { float k = hu0; hu0 = hu1; hu1 = k; }
        r3_sprite(hq, hu0, SLOT_HAIR_V, hu1, SLOT_HAIR_V + 16, pal, 31);
    }
}

// 구면 패널은 처음 한 번만 만들고 매 프레임 회전한다. 가장자리에서 무늬가 압축돼 구르는 느낌을 낸다.
// 공 모양 조절: 바깥 테두리 두께 둘, 음영 세기(1=예전, 0=평면)
static float bs_o1 = 0.7f, bs_o2 = 0.0f, bs_shade = 0.0f;   // 선수 그림처럼 평면: 얇은 테두리 하나, 음영 없음 (시험: PC 에서 환경변수 SPIKE_BALL=1.3,0.6,1.0 으로 예전 모양)
static V3 ball_mesh[7][7];
static bool ball_mesh_ready;
// m: 화면 2x2 변형 (찌그러짐·늘어남), 단위원 점 q → (m0 q.x + m1 q.y, m2 q.x + m3 q.y)
static void draw_ball_surface(float x,float y,float r,float angle,float axis,const float *m) {
    if(!ball_mesh_ready) {
        for(int j=0;j<=6;j++) {
            float t=j*3.14159265f/6,st=sinf(t),ct=cosf(t);
            for(int i=0;i<=6;i++) {
                float p=i*6.2831853f/6+0.38f*ct;
                ball_mesh[j][i]=v3(st*cosf(p),ct,st*sinf(p));
            }
        }
        ball_mesh_ready=true;
    }
// 변형이 없으면(대부분) 예전 계산 그대로: 곱셈 2번. 변형이 있을 때만 행렬 곱 (소프트 실수라 곱셈 하나가 비싸다)
    bool ident=(m[0]==1.0f&&m[1]==0.0f&&m[2]==0.0f&&m[3]==1.0f);
#define BP(p) (ident?v2(x+(p).x*r,y+(p).y*r):v2(x+r*(m[0]*(p).x+m[1]*(p).y),y+r*(m[2]*(p).x+m[3]*(p).y)))
    V3 n[7][7];float ca=cosf(angle),sa=sinf(angle),cx=cosf(axis),sx=sinf(axis);
    for(int j=0;j<=6;j++) for(int i=0;i<=6;i++) {
        V3 a=ball_mesh[j][i];float b=a.y*ca-a.z*sa;
        n[j][i]=v3(a.x*cx-b*sx,a.x*sx+b*cx,a.y*sa+a.z*ca);
    }
    static const uint32_t colors[6]={0x2863c8,0xf6d743,0xfff7dc,0x2863c8,0xf6d743,0xf6d743};
    for(int j=0;j<6;j++) for(int i=0;i<6;i++) {
        V3 q[4]={n[j][i],n[j][i+1],n[j+1][i+1],n[j+1][i]};
        Col paint=col_hex(colors[(i+j/2)%6]);
        float a0=(q[1].x-q[0].x)*(q[2].y-q[0].y)-(q[1].y-q[0].y)*(q[2].x-q[0].x);
        float a1=(q[2].x-q[0].x)*(q[3].y-q[0].y)-(q[2].y-q[0].y)*(q[3].x-q[0].x);
        if(a0>0.00001f && a1>0.00001f) {
            float light=clampf(0.72f+0.07f*(q[0].z+q[1].z+q[2].z+q[3].z)-0.03f*(q[0].y+q[1].y+q[2].y+q[3].y)-0.02f*(q[0].x+q[1].x+q[2].x+q[3].x),0.54f,1.04f);light=0.95f+(light-0.95f)*bs_shade;
            r3_quad(BP(q[0]),BP(q[1]),BP(q[2]),BP(q[3]),col_mul(paint,light),31);
            continue;
        }
        for(int k=0;k<2;k++) {
            V3 a=q[0],b=q[k+1],c=q[k+2];
            float area=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
            if(area<=0.00001f) continue;
            float light=clampf(0.72f+0.28f*(a.z+b.z+c.z)/3-0.12f*(a.y+b.y+c.y)/3-0.08f*(a.x+b.x+c.x)/3,0.54f,1.04f);light=0.95f+(light-0.95f)*bs_shade;
            r3_tri(BP(a),BP(b),BP(c),col_mul(paint,light),31);
        }
    }
}


static void draw_ball(void) {
#ifdef SPIKE_HOST
    { static bool env_done; if (!env_done) { env_done = true; const char *e = getenv("SPIKE_BALL"); if (e) sscanf(e, "%f,%f,%f", &bs_o1, &bs_o2, &bs_shade); } }
#endif
    // 잔상: 스파이크·서브만 (공 하나당 원 3~5개, 속도와 관계없이 비용 일정)
    if (phase == PH_PLAY && bi < R.nbeats && (R.beats[bi].kind == BK_ATTACK || R.beats[bi].kind == BK_SERVE))
        for (int i = 1; i < ntrail; i++) { V2 tp = p2(trail_w[i]); r3_circle(tp.x, tp.y, maxf(1, 2.2f - i * 0.3f), col_hex(0xfff2a0), 12 - i * 2); }
    V3 f = proj(ball);
    float r = roundf(maxf(2.6f, 0.17f * f.z) * 2) * 0.5f;
    f.x = roundf(f.x); f.y = roundf(f.y);
    static const float I4[4] = {1, 0, 0, 1};
    const float *m = I4;
    float mm[4];
    if (!replay_on && ball_sq_t < SQ_LEN) {   // 맞은 직후·바닥에 닿은 직후 잠깐만: 납작 → 출렁이며 복원 (파형 표)
        static bool wave_ready;
        if (!wave_ready) { for (int k = 0; k < 8; k++) { float t = (k + 0.5f) * SQ_LEN / 8; sq_wave[k] = expf(-t / 0.04f) * cosf(t * 60); } wave_ready = true; }
        float w = sq_wave[(int)(ball_sq_t * (8 / SQ_LEN))], sq = ball_sq_amp * w;
        float c = ball_sq_c, s = ball_sq_s, a = 1 - sq, b = 1 + sq * 0.6f;   // 맞은 방향으로 납작, 옆으로 퍼짐
        mm[0] = a * c * c + b * s * s; mm[1] = (a - b) * c * s; mm[2] = mm[1]; mm[3] = a * s * s + b * c * c;
        m = mm;
    } else if (!replay_on && phase == PH_PLAY && ntrail > 1) {   // 날아가는 중: 속도 방향으로 윤곽만 늘인다 (표면 그물은 그대로)
        float sx = trail[0].x - trail[1].x, sy = trail[0].y - trail[1].y, l2 = sx * sx + sy * sy;
        if (l2 > 9.0f) {                       // 갱신당 3픽셀 이상일 때만
            float spd = sqrtf(l2), k = clampf((spd - 3) / 20, 0, 0.25f), c = sx / spd, s = sy / spd;
            mm[0] = 1 + k * c * c; mm[1] = k * c * s; mm[2] = mm[1]; mm[3] = 1 + k * s * s;   // 단위원을 포함하는 타원 (짧은 축은 그대로)
            m = mm;
        }
    }
    if (m == I4) {   // 평소: 예전 그대로
        r3_circle(f.x, f.y, r + bs_o1, col_hex(0x182439), 28);
        if (bs_o2 > 0) r3_circle(f.x, f.y, r + bs_o2, col_hex(0xfff7dc), 31);
        r3_circle(f.x, f.y, r, col_hex(0xf6d743), 31);
    } else {
        r3_ellipse_m(f.x, f.y, r + bs_o1, m, col_hex(0x182439), 28);
        if (bs_o2 > 0) r3_ellipse_m(f.x, f.y, r + bs_o2, m, col_hex(0xfff7dc), 31);
        r3_ellipse_m(f.x, f.y, r, m, col_hex(0xf6d743), 31);
    }
    uint32_t surface_start=cpuGetTiming();
    draw_ball_surface(f.x,f.y,r,ball_ang,ball_axis,I4);   // 표면 무늬는 변형 없이
    pf_t[7]=(cpuGetTiming()-surface_start)/34;
}

typedef struct { int side; float depth; int type, t, pi; } Item;

static void draw_objects(void) {
    Item it[32];
    int n = 0;
    int cam_side = cam_x < 0 ? -1 : 1;
    for (int t = 0; t < 2; t++)
        for (int pi = 0; pi < MAX_ROSTER; pi++)
            if (ps[t][pi].on) it[n++] = (Item){ps[t][pi].pos.x * cam_side > 0 ? 2 : 0, depth_of(ps[t][pi].pos), 0, t, pi};
    it[n++] = (Item){1, 0, 2, 0, 0};
    for (int i = 1; i < n; i++) {   // 카메라 반대편 → 네트 → 카메라 쪽, 그룹 안은 먼 것부터
        Item x = it[i];
        int j = i - 1;
        while (j >= 0 && (it[j].side > x.side || (it[j].side == x.side && it[j].depth < x.depth))) { it[j + 1] = it[j]; j--; }
        it[j + 1] = x;
    }
    for (int i = 0; i < n; i++) {
        if (it[i].type == 0) draw_player(it[i].t, it[i].pi);
        else draw_net();
    }
    // 중계에서 공을 놓치지 않도록 선수·네트에 가려지기 전에 마지막에 표시한다.
    if(phase!=PH_SETBREAK)draw_ball();
}

// ─────────────────────────────── 그리기: 컷인 (유사 라이브2D 레이어 리그)

typedef struct { float a, b, c, d, tx, ty; } Xf;
static V2 xp(Xf m, V2 p) { return v2(m.a * p.x + m.c * p.y + m.tx, m.b * p.x + m.d * p.y + m.ty); }
static Xf xmul(Xf m, Xf n) {
    Xf r = {m.a * n.a + m.c * n.b, m.b * n.a + m.d * n.b, m.a * n.c + m.c * n.d, m.b * n.c + m.d * n.d,
            m.a * n.tx + m.c * n.ty + m.tx, m.b * n.tx + m.d * n.ty + m.ty};
    return r;
}
static Xf xrot(float ang, V2 at) {   // at 기준 회전
    float c = cosf(ang), s = sinf(ang);
    Xf r = {c, s, -s, c, at.x - (c * at.x - s * at.y), at.y - (s * at.x + c * at.y)};
    return r;
}
static float xscale(Xf m) { return sqrtf(absf(m.a * m.d - m.b * m.c)); }
static void xpoly(Xf m, const V2 *pts, int n, Col col) {
    V2 q[24];
    for (int i = 0; i < n; i++) q[i] = xp(m, pts[i]);
    r3_poly(q, n, col, 31);
}
static void xcircle(Xf m, V2 c, float r, Col col) { V2 p = xp(m, c); r3_circle(p.x, p.y, r * xscale(m), col, 31); }
static void xline(Xf m, V2 a, V2 b, float w, Col col) { V2 p = xp(m, a), q = xp(m, b); r3_line(p.x, p.y, q.x, q.y, w * xscale(m), col, 31); }

typedef struct { float lean, f1, f2, b1, b2; } Pose;
typedef struct { float t; Pose p; } Key;
static const Key K_SPIKE[] = {{0, {0, 1.9f, 0.3f, 1.9f, 0.3f}}, {0.6f, {-0.14f, 0.86f, -0.5f, 1.08f, 0.1f}}, {1.12f, {-0.18f, 0.84f, -0.7f, 1.1f, 0.05f}},
                              {1.26f, {0.08f, 1.14f, 0, 1.6f, 0.4f}}, {1.65f, {0.18f, 1.6f, 0.25f, 1.85f, 0.4f}}, {CUT_DUR, {0.18f, 1.62f, 0.28f, 1.85f, 0.4f}}};
static const Key K_BLOCK[] = {{0, {0.05f, 1.9f, 0.3f, 1.9f, 0.3f}}, {0.6f, {-0.02f, 1.02f, 0, 0.98f, 0}}, {1.12f, {-0.04f, 1.0f, 0, 0.97f, 0}},
                              {1.24f, {0.12f, 1.1f, 0.1f, 1.08f, 0.1f}}, {CUT_DUR, {0.1f, 1.09f, 0.08f, 1.07f, 0.08f}}};
static const Key K_DIG[] = {{0, {0.1f, 1.9f, 0, 1.9f, 0}}, {0.6f, {0.34f, 1.78f, 0, 1.76f, 0}}, {1.12f, {0.38f, 1.77f, 0, 1.75f, 0}},
                            {1.26f, {0.26f, 1.6f, 0, 1.58f, 0}}, {CUT_DUR, {0.22f, 1.56f, 0, 1.54f, 0}}};

static Pose pose_at(float t) {
    const Key *k = cut_kind == HL_BLOCK ? K_BLOCK : (cut_kind == HL_DIG ? K_DIG : K_SPIKE);
    int n = cut_kind == HL_BLOCK ? 5 : (cut_kind == HL_DIG ? 5 : 6);
    for (int i = 0; i < n - 1; i++)
        if (t <= k[i + 1].t) {
            float u = clampf((t - k[i].t) / (k[i + 1].t - k[i].t), 0, 1);
            u = u * u * (3 - 2 * u);
            Pose a = k[i].p, b = k[i + 1].p, r;
            r.lean = lerpf(a.lean, b.lean, u); r.f1 = lerpf(a.f1, b.f1, u); r.f2 = lerpf(a.f2, b.f2, u);
            r.b1 = lerpf(a.b1, b.b1, u); r.b2 = lerpf(a.b2, b.b2, u);
            return r;
        }
    return k[n - 1].p;
}

static float smooth(float a, float b, float x) { float u = clampf((x - a) / (b - a), 0, 1); return u * u * (3 - 2 * u); }

static Xf xf_base(float t, V2 shake) {
    float push = 1.22f + 0.07f * smooth(0, T_IMP, t);
    if (t > T_IMP) push += 0.06f * expf(-(t - T_IMP) * 9);
    V2 bp = cut_kind == HL_DIG ? v2(74, 224) : v2(80, 212);
    float breath = 1.0f + 0.012f * sinf(t * 6);
    Xf m = {push, 0, 0, push * breath, bp.x + shake.x, bp.y + shake.y};
    return m;
}

static void arm_pts(V2 sh, float a1, float a2, V2 *el, V2 *hd) {
    float r1 = a1 * 3.14159265f;
    *el = v2(sh.x - 30 * sinf(r1), sh.y + 30 * cosf(r1));
    *hd = v2(el->x - 27 * sinf(r1 + a2), el->y + 27 * cosf(r1 + a2));
}

static V2 front_hand(float t) {
    Pose p = pose_at(t);
    Xf body = xmul(xf_base(t, v2(0, 0)), xrot(p.lean, v2(0, 0)));
    V2 el, hd;
    arm_pts(v2(22, -68), p.f1, p.f2, &el, &hd);
    return xp(body, hd);
}

static void draw_arm(Xf m, V2 sh, float a1, float a2, Col jersey, Col trim, bool near) {
    V2 el, hd;
    arm_pts(sh, a1, a2, &el, &hd);
    Col skin = near ? col_hex(0xf3cdb0) : col_hex(0xdca889);
    xline(m, sh, el, 11, skin);
    xline(m, el, hd, 10, skin);
    xcircle(m, el, 5.2f, skin);
    xcircle(m, hd, 6.6f, skin);
    V2 sl = v2(sh.x + (el.x - sh.x) * 0.4f, sh.y + (el.y - sh.y) * 0.4f);
    Col jc = near ? jersey : col_mul(jersey, 0.75f);
    xline(m, sh, sl, 14, jc);
    xcircle(m, sh, 7, jc);
    (void)trim;
}

static void draw_cut(Canvas *hud) {
    float t = cut_t;
    Team *tm = &M.teams[cut_team];
    const Player *pl = &tm->roster[cut_pi];
    Col c1 = team_col(cut_team), c2 = col_rgb(tm->rgb2), hair = col_rgb(tm->hair);
    Col skin = col_hex(0xf3cdb0), skin_sh = col_hex(0xdca889);
    // 배경: 팀 색 대각 스트라이프 + 스피드 라인
    r3_rect(0, 0, W, H, col_mul(c1, 0.4f), 31);
    for (int i = -4; i < 12; i++) {
        float x = i * 34.0f + fmodf(t * 70, 34);
        V2 q[4] = {v2(x, 0), v2(x + 15, 0), v2(x - 41, 192), v2(x - 56, 192)};
        r3_quad(q[0], q[1], q[2], q[3], col_mul(c1, 0.58f), 31);
    }
    for (int i = 0; i < 34; i++) {
        float lx = fmodf(lines_[i][0] - t * lines_[i][3] + 3800, 380) - 60;
        r3_line(lx, lines_[i][1], lx + lines_[i][2], lines_[i][1] - lines_[i][2] * 0.2f, 1, col_hex(0xffffff), 9);
    }
    V2 hit = front_hand(T_IMP);
    hit.x += 4; hit.y -= 6;
    if (t >= T_IMP) {
        float e = t - T_IMP, a = clampf(1 - e * 2.2f, 0, 1);
        for (int i = 0; i < 18; i++) {
            float ang = i * 6.2831853f / 18 + 0.1f, r0 = 12 + e * 260;
            r3_line(hit.x + cosf(ang) * r0, hit.y + sinf(ang) * r0, hit.x + cosf(ang) * (r0 + 26), hit.y + sinf(ang) * (r0 + 26), 2, col_hex(0xffffd8), (int)(a * 30) + 1);
        }
    }
    // 리그
    V2 shake = v2(0, 0);
    if (t > T_IMP && t < T_IMP + 0.3f) { float s = (1 - (t - T_IMP) / 0.3f) * 3.5f; shake = v2(randf_range(-s, s), randf_range(-s, s)); }
    Pose p = pose_at(t);
    Xf base = xf_base(t, shake);
    Xf body = xmul(base, xrot(p.lean, v2(0, 0)));
    Xf head = xmul(body, xrot(0.035f * sinf(t * 3.1f) - p.lean * 0.35f, v2(1, -80)));
    float sway = 0.22f * sinf(t * 7);
    if (t > T_IMP) sway += 0.6f * expf(-(t - T_IMP) * 5) * sinf((t - T_IMP) * 18);
    Xf tail = xmul(head, xrot(sway, v2(-16, -112)));
    bool behind = (cut_kind == HL_SPIKE || cut_kind == HL_ACE) && t < T_IMP + 0.02f;
    draw_arm(body, v2(-18, -70), p.b1, p.b2, c1, c2, false);
    static const V2 TAIL[8] = {{-16, -112}, {-24, -120}, {-42, -116}, {-58, -100}, {-66, -76}, {-56, -85}, {-46, -93}, {-30, -102}};
    xpoly(tail, TAIL, 8, hair);
    xcircle(tail, v2(-16, -112), 3.6f, c1);
    // 몸
    xline(body, v2(0, -88), v2(0, -74), 13, skin_sh);
    static const V2 TORSO[8] = {{-25, -72}, {-8, -79}, {10, -79}, {27, -71}, {22, -32}, {18, 8}, {-17, 8}, {-22, -32}};
    xpoly(body, TORSO, 8, c1);
    static const V2 SIDE[6] = {{-25, -72}, {-15, -71}, {-11, -30}, {-8, 8}, {-17, 8}, {-22, -32}};
    xpoly(body, SIDE, 6, col_mul(c1, 0.75f));
    static const V2 COLLAR[3] = {{-8, -79}, {10, -79}, {1, -64}};
    xpoly(body, COLLAR, 3, skin);
    xline(body, v2(-9, -79), v2(1, -63), 2, c2);
    xline(body, v2(1, -63), v2(11, -79), 2, c2);
    if (behind) draw_arm(body, v2(22, -68), p.f1, p.f2, c1, c2, true);
    // 머리
    xcircle(head, v2(0, -102), 23, hair);
    xcircle(head, v2(3, -99), 18.5f, skin);
    static const V2 JAW[5] = {{-14, -96}, {20, -98}, {11, -82}, {2, -79}, {-9, -86}};
    xpoly(head, JAW, 5, skin);
    xcircle(head, v2(-12, -97), 4, skin_sh);
    for (int e = 0; e < 2; e++) {
        V2 ec = e ? v2(15, -99) : v2(3, -99);
        V2 c = xp(head, ec);
        float s = xscale(head);
        r3_ellipse(c.x, c.y, 3.2f * s * (e ? 0.78f : 1.0f), 4.3f * s, col_hex(0x1d1626), 31);
        r3_ellipse(c.x, c.y + 0.8f * s, 1.8f * s * (e ? 0.78f : 1.0f), 2.4f * s, col_hex(0x4a3b78), 31);
        r3_circle(c.x + 0.9f * s, c.y - 1.4f * s, 1.0f * s, col_hex(0xffffff), 31);
    }
    xline(head, v2(-3, -108), v2(7, -105), 2.2f, hair);
    xline(head, v2(12, -105), v2(19, -108), 2.2f, hair);
    xcircle(head, v2(17, -91), 2.6f, col_hex(0xf59a9a));
    if (t > T_IMP - 0.05f && t < T_IMP + 0.7f) xcircle(head, v2(10, -87), 3, col_hex(0x7a2a32));
    else xline(head, v2(7, -87), v2(13, -88), 1.3f, col_hex(0xa2525a));
    static const V2 BANGS[14] = {{-21, -100}, {-22, -114}, {-12, -125}, {2, -128}, {16, -123}, {24, -111}, {23, -98},
                                 {18, -106}, {14, -99}, {9, -108}, {4, -101}, {-2, -110}, {-8, -101}, {-13, -108}};
    xpoly(head, BANGS, 14, hair);
    static const V2 LOCK[4] = {{-20, -104}, {-14, -104}, {-12, -84}, {-17, -88}};
    xpoly(head, LOCK, 4, hair);
    xline(head, v2(-22, -113), v2(22, -116), 3, c1);
    if (!behind) draw_arm(body, v2(22, -68), p.f1, p.f2, c1, c2, true);
    // 공
    V2 start, vel;
    if (cut_kind == HL_BLOCK) { start = v2(280, 40); vel = v2(300, 520); }
    else if (cut_kind == HL_DIG) { start = v2(260, 0); vel = v2(140, -520); }
    else { start = v2(hit.x + 40, hit.y - 64); vel = v2(840, 430); }
    V2 bp;
    if (t < T_IMP) { float u = smooth(0.1f, T_IMP, t); bp = v2(lerpf(start.x, hit.x, u), lerpf(start.y, hit.y, u)); }
    else {
        bp = v2(hit.x + vel.x * (t - T_IMP), hit.y + vel.y * (t - T_IMP));
        for (int i = 1; i < 7; i++) {
            float dt = maxf(0, t - T_IMP - i * 0.012f);
            r3_circle(hit.x + vel.x * dt, hit.y + vel.y * dt, 8 - i, col_hex(0xffff99), 9 - i);
        }
    }
    r3_circle(bp.x, bp.y, 9.3f, col_hex(0x3a3000), 31);
    r3_circle(bp.x, bp.y, 8.5f, col_hex(0xf6d743), 31);
    float sp = t * 14;
    r3_circle(bp.x + cosf(sp) * 3.5f, bp.y + sinf(sp) * 3.5f, 3, col_hex(0x2f6fd6), 31);
    // 이름 플레이트
    float py = cut_kind == HL_DIG ? 100 : 142;
    float px = lerpf(270, 126, smooth(0.15f, 0.45f, t));
    r3_quad(v2(px + 8, py), v2(px + 150, py), v2(px + 142, py + 32), v2(px, py + 32), col_hex(0x0a0d17), 31);
    r3_quad(v2(px + 8, py), v2(px + 13, py), v2(px + 5, py + 32), v2(px, py + 32), c1, 31);
    if (t < 0.12f) r3_rect(0, 0, W, H, col_hex(0xffffff), (int)((1 - t / 0.12f) * 26) + 1);
    if (t >= T_IMP && t < T_IMP + 0.18f) r3_rect(0, 0, W, H, col_hex(0xffffff), (int)((1 - (t - T_IMP) / 0.18f) * 27) + 1);
    // 글자 (HUD 캔버스)
    char buf[64];
    cv_text(hud, &FONT_REG, (int)px + 14, (int)py + 4, pl->name, C_WHITE, 0);
    snprintf(buf, sizeof(buf), "#%d %s · %s", pl->num, pos_name(pl->pos), tm->short_name);
    cv_text(hud, &FONT_COND, (int)px + 14, (int)py + 18, buf, C_DIM, 0);
    // 등번호 (가슴)
    V2 nb = xp(body, v2(0, -50));
    snprintf(buf, sizeof(buf), "%d", pl->num);
    cv_text_big(hud, &FONT_REG, (int)nb.x - text_w(&FONT_REG, buf), (int)nb.y - 16, buf, C_WHITE, cut_team == 0 ? C_T0D : C_T1D, 2);
    if (t >= T_IMP) {
        static const char *LBL[] = {"", "SPIKE!", "SERVICE ACE!", "BLOCK!", "SUPER DIG!"};
        static const char *SUB[] = {"", "강스파이크", "서브 에이스", "철벽 블로킹", "슈퍼 디그"};
        const char *l = LBL[cut_kind];
        int sc = strlen(l) > 8 ? 2 : 3;
        int lw = text_w(&FONT_REG, l) * sc;
        cv_text_big(hud, &FONT_REG, 176 - lw / 2, 12, l, C_GOLD, C_BLACK, sc);
        cv_text_o(hud, &FONT_REG, 176 - text_w(&FONT_REG, SUB[cut_kind]) / 2, 12 + 12 * sc + 4, SUB[cut_kind], C_WHITE, C_BLACK);
    }
}

// ─────────────────────────────── 그리기: HUD

static void draw_hud(Canvas *c) {
    // 스코어 버그 (TV 중계식, 비스듬한 판): [팀 색 띠 / 팀 이름 / 세트 / 점수], 앞서는 팀 점수는 팀 색으로 밝게
    const int X = 4, Y = 3, RH = 13;
    cv_para(c, X - 1, Y - 1, 104, 2 * RH + 3, 1, C_BLACK);                 // 바깥 그림자 판
    for (int t = 0; t < 2; t++) {
        int yy = Y + t * (RH + 1);
        uint8_t tc = t == 0 ? C_T0 : C_T1, tl = t == 0 ? C_T0L : C_T1L, td = t == 0 ? C_T0D : C_T1D;
        bool lead = M.score[t] > M.score[1 - t];
        int sh = t == 0 ? 7 : 0;                                         // 윗줄은 더 오른쪽 (판 전체가 하나의 평행사변형)
        cv_para(c, X + sh, yy, 5, RH, 1, tc);                            // 팀 색 띠
        cv_para(c, X + sh + 5, yy, 52, RH, 1, C_HUD);                    // 이름
        cv_rect(c, X + sh + 12, yy, 46, 1, C_NAVY_L);                    // 윗줄 빛
        cv_text(c, &FONT_REG, X + sh + 11, yy, M.teams[t].short_name, C_WHITE, 34);
        if (M.serving == t && phase != PH_END) { cv_circle(c, X + sh + 50, yy + 6, 2, C_BALL); cv_dot(c, X + sh + 49, yy + 5, C_WHITE); }
        cv_para(c, X + sh + 57, yy, 14, RH, 1, C_ORN_D);                 // 세트
        char buf[8];
        snprintf(buf, sizeof(buf), "%d", M.sets[t]);
        cv_text_c(c, &FONT_REG, X + sh + 60, 14, yy, buf, C_ORN_L);
        cv_para(c, X + sh + 71, yy, 26, RH, 1, lead ? tc : td);          // 점수
        cv_rect(c, X + sh + 78, yy, 25, 1, lead ? tl : tc);
        snprintf(buf, sizeof(buf), "%d", M.score[t]);
        cv_text_o(c, &FONT_REG, X + sh + 74 + (26 - text_w(&FONT_REG, buf)) / 2, yy, buf, C_WHITE, C_BLACK);
    }
    cv_para(c, X, Y + 2 * RH + 1, 104, 2, 0, C_ORN);                     // 금색 밑줄
    cv_rect(c, X, Y + 2 * RH + 1, 104, 1, C_ORN_L);
    char sl[24];
    if (M.finished) snprintf(sl, sizeof(sl), "경기 종료");
    else snprintf(sl, sizeof(sl), "%d세트", M.set_no);
    int sw = text_w(&FONT_COND, sl) + 12;
    cv_para(c, X, Y + 2 * RH + 3, sw, 11, 1, C_ORN);                     // 세트 탭
    cv_rect(c, X + 5, Y + 2 * RH + 3, sw - 5, 1, C_ORN_L);
    cv_text_c(c, &FONT_COND, X + 2, sw, Y + 2 * RH + 2, sl, C_BLACK);
    if (point_tag[0] && point_tag_team >= 0 && (phase == PH_SETUP || phase == PH_PLAY)) {
        char buf[32];
        snprintf(buf, sizeof(buf), "%s %s", M.teams[point_tag_team].short_name, point_tag);
        int pw = text_w(&FONT_COND, buf) + 12;
        bool blink = ((int)(tm_ * 3)) % 2 == 0;
        cv_para(c, X + sw + 1, Y + 2 * RH + 3, pw, 11, 1, blink ? C_GOLD : (point_tag_team == 0 ? C_T0 : C_T1));
        cv_text_c(c, &FONT_COND, X + sw + 3, pw, Y + 2 * RH + 2, buf, blink ? C_BLACK : C_WHITE);
    }
    // LIVE 배지
    cv_rect(c, 214, 4, 38, 12, C_LIVE);
    if (((int)(tm_ * 2)) % 2 == 0) cv_circle(c, 220, 10, 2, C_WHITE);
    cv_text(c, &FONT_COND, 226, 4, "LIVE", C_WHITE, 0);
    if (speed > 1) {
        char buf[16];
        snprintf(buf, sizeof(buf), "▶▶ x%d", (int)speed);
        cv_text_r(c, &FONT_COND, 252, 19, buf, C_GOLD);
    }
    // 광고판
    V2 bp = p2(v3(0, 0.62f, 13));
    if (bp.y - 9 > 46)   // 점수판(왼쪽 위)과 겹치는 높이면 그리지 않는다
    cv_text_c(c, &FONT_COND, (int)bp.x - 70, 140, (int)bp.y - 9, "V-STAR LEAGUE · 여자부", ((int)(tm_ / 4)) % 2 ? C_T1L : C_T0L);
    // 하단 자막
    if (caption[0] && caption_t < 2.6f && phase != PH_SETBREAK && phase != PH_END) {
        int cw = text_w(&FONT_REG, caption) + 16;
        if (cw > 256) cw = 256;
        int slide = (int)((1 - clampf(caption_t / 0.15f, 0, 1)) * cw);
        cv_rect(c, -slide, 175, cw, 16, C_HUD);
        uint8_t sc = caption_gold ? C_GOLD : (caption_team == 0 ? C_T0 : (caption_team == 1 ? C_T1 : C_GRAY));
        cv_rect(c, -slide, 175, 4, 16, sc);
        cv_text(c, &FONT_REG, 9 - slide, 177, caption, caption_gold ? C_GOLD : C_WHITE, cw - 12);
    }
    // 배너
    if (nbanner > 0) {
        int bh = 22 + nbanner * 17, by = (192 - bh) / 2;
        cv_rect(c, 20, by, 216, bh, C_HUD);
        cv_rect(c, 20, by, 108, 3, C_T0);
        cv_rect(c, 128, by, 108, 3, C_T1);
        for (int i = 0; i < nbanner; i++) {
            const Font *f = i == 0 ? &FONT_REG : &FONT_COND;
            cv_text_c(c, f, 20, 216, by + 9 + i * 17, banner[i], i == 0 ? C_GOLD : C_WHITE);
        }
    }
}

// 관중 (BG3, 3D 뒤)
// 경기장 관중석 그림 (bg_data ARENA): 함성 때는 세로 띠마다 1~2픽셀씩 들썩인다 (bump 0~2)
static void draw_arena(Canvas *c, int bump) {
    for (int i = 0; i < ARENA_N; i++) BG_PALETTE[64 + i] = ARENA_PAL[i];
    for (int x0 = 0; x0 < 256; x0 += 6) {
        int ph = ((x0 * 7) >> 3) % 3, d = bump ? (ph + bump) % 3 : 0;   // 띠마다 다른 박자
        for (int y = 0; y < 192; y++) {
            int sy = y + (y < 104 ? d : 0);   // 관중석 부분만 (광고판 아래는 그대로)
            if (sy > 191) sy = 191;
            const uint8_t *src = ARENA_PIX + sy * 256 + x0;
            uint8_t *dst = c->px + y * 256 + x0;
            for (int k = 0; k < 6 && x0 + k < 256; k++) dst[k] = (uint8_t)(src[k] + 64);
        }
    }
}

static void draw_crowd(Canvas *c) {
    static bool made;
    static uint8_t cx_[4800], cy_[4800], cc[4800], cph[4800];
    static int n;
    if (!made) {
        made = true;
        n = 0;
        for (int row = 0; row < 58 && n < 4800; row++) {
            for (int x = (row & 1) * 2; x < 256 && n < 4800; x += 3) {
                cx_[n] = x + randi_range(0, 1);
                cy_[n] = row * 3 + 1;
                cc[n] = C_CROWD0 + randi_range(0, 7) * 2 + (randf() < 0.5f ? 1 : 0);
                cph[n] = randi_range(0, 255);
                n++;
            }
        }
    }
    cv_clear(c, C_HUD);
    int off[16];
    float amp = cheer * 2.2f, fr = 11;
    for (int k = 0; k < 16; k++) off[k] = (int)(absf(sinf(tm_ * fr + k * 0.39f)) * amp + 0.5f);
    for (int i = 0; i < n; i++) {
        int y = cy_[i] - off[cph[i] & 15];
        if (y < 0) y = 0;
        uint8_t *row = c->px + y * 256 + cx_[i];
        row[0] = row[1] = row[256] = row[257] = cc[i];
    }
}

// 임팩트: 공 위치에서 번쩍임 + 사방으로 뻗는 집중선 (만화식 연출)
static void draw_impact(void) {
    if (impact_t <= 0) return;
    V3 f = proj(impact_at);
    float k = clampf(impact_t / 0.3f, 0, 1);   // 1 → 0
    int a = (int)(10 + 21 * k);
    r3_circle(f.x, f.y, 4 + (1 - k) * 10, col_hex(0xffffff), (int)(18 * k) + 2);
    for (int i = 0; i < 12; i++) {
        float ang = i * 0.5236f + 0.26f;
        float c = cosf(ang), sn = sinf(ang);
        float r0 = 7 + (1 - k) * 8, r1 = r0 + 10 + 14 * k;
        r3_line(f.x + c * r0, f.y + sn * r0, f.x + c * r1, f.y + sn * r1, i & 1 ? 1.0f : 1.6f, col_hex(0xfff6c8), a);
    }
}

static void stage_draw(Canvas *hud, Canvas *crowd, bool *crowd_dirty);
// 함성 관중 3장: 처음 득점 때 그리면 한 프레임에 60ms 멈칫해서, 경기 시작(화면 전환) 때 미리 그린다
static uint8_t *crowd_cf;
static void crowd_cache(void) {
    if (crowd_cf || !(crowd_cf = malloc(3 * 256 * 192))) return;
    float keep_t = tm_, keep_c = cheer;
    cheer = 1.0f;
    for (int k = 0; k < 3; k++) { Canvas t = {crowd_cf + k * 256 * 192, 256, 192}; tm_ = k * 0.095f; draw_arena(&t, k + 1); }
    tm_ = keep_t; cheer = keep_c;
}

void view_draw(Canvas *hud, Canvas *crowd, bool *crowd_dirty) {
    draw_frame_no++;
    if (stage_on) { stage_draw(hud, crowd, crowd_dirty); return; }
    static PState replay_saved[2][MAX_ROSTER];
    V3 live_ball=ball; float live_ball_angle=ball_ang,live_ball_axis=ball_axis;int live_phase=phase;
    if (replay_on) {
        const ReplayFrame *f=&replay_frames[(replay_first+replay_index)%REPLAY_N];
        const ReplayFrame *next=&replay_frames[(replay_first+(replay_index+1<replay_length?replay_index+1:replay_index)) % REPLAY_N];
        float span=next->time-f->time;
        float mix=span>0?clampf((replay_frames[replay_first].time+replay_time-f->time)/span,0,1):0;
        memcpy(replay_saved,ps,sizeof(ps));
        for(int t=0;t<2;t++) for(int i=0;i<MAX_ROSTER;i++) {
            const ReplayPlayer *r=&f->players[t][i]; ps[t][i].pos=v3_lerp(r->pos,next->players[t][i].pos,mix); ps[t][i].on=r->on;
            float jump=lerpf(r->jump,next->players[t][i].jump,mix);
            ps[t][i].jt=jump>0?JUMP_DUR*0.5f:-1; ps[t][i].jh=jump;
        }
        ball=v3_lerp(f->ball,next->ball,mix); phase=PH_PLAY;
        ball_ang=lerpf(f->ball_angle,next->ball_angle,mix);ball_axis=f->ball_axis;
        V3 at=ball;
        if(replay_team>=0 && replay_team<2 && replay_player>=0 && replay_player<MAX_ROSTER) {
            V3 p=ps[replay_team][replay_player].pos;
            float center=1.3f+ps[replay_team][replay_player].jh;
            at=v3_lerp(v3(p.x,center,p.z),ball,0.4f);
            at.y=maxf(at.y,center);
        }
        focus=at; zoom=minf(lerpf(f->zoom,next->zoom,mix)*1.28f,3.35f); cam_x=lerpf(f->cam,next->cam,mix);
    }
    V3 fb = proj_base(focus);
    pf = v2(fb.x, fb.y);
    camera_keep_ball();
    shake_off = !replay_on && shake_amt > 0 ? v2(randf_range(-shake_amt, shake_amt), randf_range(-shake_amt, shake_amt)) : v2(0, 0);
    static int frame;
    static bool calm_drawn;
    frame++;
    if (phase == PH_CUT && cut_video) {   // 애니 컷신 영상: 관중 배경 자리에 프레임을 그린다
        int k = (int)(cut_t * CUT_FPS);
        if (k >= cutv->n) k = cutv->n - 1;
        static int cut_panel = -2;
        if (cut_video_frame < 0) cut_panel = -2;
        int pn = cutv->key[k][0];
        if (pn != cut_panel) {   // 그림이 바뀔 때만 푼다 (줌·이동은 view_cam 이 BG3 아핀으로)
            int y0 = (192 - CUT_H) / 2;
            if (pn < 0) cv_clear(crowd, C_WHITE);
            else {
                static uint8_t src[CUT_W * CUT_H] __attribute__((aligned(4)));
                swiDecompressLZSSWram(cutv->lz + cutv->off[pn], src);
                cv_clear(crowd, C_BLACK);
                for (int y = 0; y < CUT_H; y++) {
                    uint8_t *dst = crowd->px + (y0 + y) * crowd->w;
                    for (int x = 0; x < CUT_W; x++) dst[x] = (uint8_t)(src[y * CUT_W + x] + 64);
                }
            }
            cut_panel = pn;
            *crowd_dirty = true;
        }
        cut_video_frame = k;
        cv_clear(hud, C_CLEAR);
        r3_begin();
        r3_end();
        return;
    }
    uint32_t pt0 = cpuGetTiming();
#define PF(i) do { uint32_t t_ = cpuGetTiming(); pf_t[i] = (t_ - pt0) / 34; pt0 = t_; } while (0)
    if (crowd_force) { calm_drawn = false; crowd_force = false; }
    if (cheer > 0.01f) {
        if (frame % 3 == 0) {   // 함성: 미리 그린 3장을 돌려 쓴다 (매번 다시 그리면 득점 장면에서 45~50fps로 떨어졌다)
            crowd_cache();
            uint8_t *cf = crowd_cf;
            if (cf) { for (int i = 0; i < ARENA_N; i++) BG_PALETTE[64 + i] = ARENA_PAL[i]; memcpy(crowd->px, cf + ((frame / 3) % 3) * 256 * 192, 256 * 192); }
            else draw_crowd(crowd);
            *crowd_dirty = true;
        }
        calm_drawn = false;
    } else if (!calm_drawn) { draw_arena(crowd, 0); *crowd_dirty = true; calm_drawn = true; }
    PF(0);
    cv_clear(hud, C_CLEAR);
    r3_begin();
    PF(1);
    if (phase == PH_CUT) draw_cut(hud);
    else {
        draw_floor(); PF(2);
        draw_shadows(); PF(3);
        draw_objects(); PF(4);
        draw_impact(); PF(5);
        draw_hud(hud); PF(6);
    }
    if(replay_on) {
        cv_rect(hud,176,3,78,14,C_HUD);
        cv_text(hud,&FONT_COND,180,3,"리플레이",C_GOLD,0);
        cv_text(hud,&FONT_COND,158,176,"A: 건너뛰기",C_WHITE,0);
    }
    r3_end();
    if(replay_on) { memcpy(ps,replay_saved,sizeof(ps)); ball=live_ball;ball_ang=live_ball_angle;ball_axis=live_ball_axis;phase=live_phase; }
#undef PF
}

// ─────────────────────────────── 무대 (스토리 장면·허브·훈련): 배경 + 인물 스프라이트 크게
typedef struct { bool on, lit; int team, pi, frame, frame2; float x, scale; bool flip; } Actor;
static Actor actors[STAGE_MAX];
static int stage_bg = -1, stage_bg_drawn = -2;
static int pt_id[2] = {-1, -1};
static bool pt_lit[2];
static int pt_rect[2][4] = {{6,4,PT_W,PT_H},{138,4,PT_W,PT_H}};
static float stage_t;
static Player coach_look, staff_look;

void view_stage(const Team *a, const Team *b) {
    M.teams[0] = *a;
    M.teams[1] = *b;
    stage_on = true;
    memset(actors, 0, sizeof(actors));
    memset(slot_frame, 0xff, sizeof(slot_frame));
    slots_reset();
    static bool tex_loaded2;
    if (!tex_loaded2) { r3_tex_init(SPR_HAIR); tex_loaded2 = true; }
    memset(&coach_look, 0, sizeof(coach_look));
    coach_look.hair_style = 1; coach_look.height = 172;
    memset(&staff_look, 0, sizeof(staff_look));
    staff_look.hair_style = 0; staff_look.height = 178;
    build_palettes();
    stage_bg_drawn = -2;
}
void view_stage_off(void) { stage_on = false; }
bool view_stage_active(void) { return stage_on; }
void view_stage_bg(int bg) { stage_bg = bg; }

static const Player *actor_player(const Actor *a) {
    if (a->team == STAGE_COACH) return &coach_look;
    if (a->team == STAGE_STAFF) return &staff_look;
    return &M.teams[a->team].roster[a->pi];
}
static int actor_pal(const Actor *a) {
    if (a->team == STAGE_COACH) return 24;
    if (a->team == STAGE_STAFF) return 25;
    return a->team * 12 + a->pi;
}

// frame2 >= 0 이면 두 프레임을 번갈아 (훈련 동작)
void view_stage_actor(int i, int team, int pi, int frame, int frame2, float x, float scale, bool flip, bool lit) {
    if (i < 0 || i >= STAGE_MAX) return;
    Actor *a = &actors[i];
    bool pal_change = !a->on || a->team != team || a->pi != pi || a->lit != lit;
    *a = (Actor){true, lit, team, pi, frame, frame2, x, scale, flip};
    if (pal_change && !lit) {   // 말하지 않는 인물은 어둡게: 팔레트 26+i 에 어두운 사본
        const uint16_t *src = &pals[actor_pal(a) * SPR_PAL_COLORS];
        uint16_t *dst = &pals[(26 + i) * SPR_PAL_COLORS];
        for (int k = 0; k < SPR_PAL_COLORS; k++) {
            int r = src[k] & 31, g = (src[k] >> 5) & 31, b = (src[k] >> 10) & 31;
            dst[k] = (uint16_t)((r * 3 / 5) | ((g * 3 / 5) << 5) | ((b * 3 / 5) << 10));
        }
        r3_pal_upload(pals, 32);
    }
}
void view_stage_portrait_rect(int side, int id, bool lit, int x, int y, int w, int h) {
    if (side < 0 || side > 1) return;
    int r[4] = {x,y,w,h};
    if (memcmp(pt_rect[side],r,sizeof(r))) { memcpy(pt_rect[side],r,sizeof(r)); stage_bg_drawn = -2; }
    pt_id[side]=id; pt_lit[side]=lit;
}
void view_stage_portrait(int side, int id, bool lit) {
    view_stage_portrait_rect(side,id,lit,side==0?6:138,4,PT_W,PT_H);
}
void view_stage_hide(int i) {
    if (i < 0) { for (int k = 0; k < STAGE_MAX; k++) actors[k].on = false; pt_id[0] = pt_id[1] = -1; return; }
    if (i < STAGE_MAX) actors[i].on = false;
}
void view_stage_tick(float dt) { stage_t += dt; }

// 배경 이미지(bg_data): 얼굴이 없으면 풍부(120색, 64~183), 얼굴이 있으면 간소(28색, 32~59)
static bool stage_bg_image(Canvas *c, int bg, bool rich) {
    int id = bg == BG_GYM ? BGI_GYM : (bg == BG_OFFICE ? BGI_OFFICE : (bg == BG_LOCKER ? BGI_LOCKER : (bg == BG_TITLE ? BGI_TITLE : -1)));
    if (id < 0) return false;
    const uint8_t *src = rich ? BGI_RICH_PIX[id] : BGI_LITE_PIX[id];
    const uint16_t *pal = rich ? BGI_RICH_PAL[id] : BGI_LITE_PAL[id];
    int base = rich ? 64 : 32, n = rich ? BGI_NRICH : BGI_NLITE;
    for (int i = 0; i < n; i++) BG_PALETTE[base + i] = pal[i];
    for (int i = 0; i < BGI_W * BGI_H; i++) c->px[i] = (uint8_t)(src[i] + base);
    return true;
}

static void stage_background(Canvas *c, int bg, bool rich) {
    if (stage_bg_image(c, bg, rich)) return;
    switch (bg) {
    case BG_GYM: case BG_COURT: {   // 체육관: 벽·창문·바닥·코트 선
        cv_rect(c, 0, 0, 256, 118, bg == BG_COURT ? C_HUD : C_ROW);
        if (bg == BG_COURT) {
            for (int y = 6; y < 96; y += 7)
                for (int x = (y / 7) % 2 * 3; x < 256; x += 6) cv_rect(c, x, y, 4, 4, C_CROWD0 + (x * 7 + y * 3) % 16);
        } else {
            for (int k = 0; k < 4; k++) { cv_rect(c, 14 + k * 62, 14, 44, 30, C_DIM); cv_frame(c, 14 + k * 62, 14, 44, 30, C_PANEL); }
            cv_rect(c, 0, 100, 256, 6, C_PANEL);
        }
        cv_rect(c, 0, 118, 256, 74, C_FLOOR);
        cv_rect(c, 0, 118, 256, 2, C_LINE);
        cv_rect(c, 20, 150, 216, 1, C_LINE);
        cv_rect(c, 0, 176, 256, 16, C_COURT);
        cv_line(c, 128, 40, 128, 118, C_GRAY);       // 네트 기둥
        cv_rect(c, 60, 56, 136, 18, C_DIM);          // 네트
        for (int x = 62; x < 196; x += 6) cv_line(c, x, 56, x, 73, C_PANEL);
        cv_rect(c, 60, 55, 136, 2, C_WHITE);
        break;
    }
    case BG_OFFICE:   // 사무실: 벽·창·책상·화이트보드
        cv_rect(c, 0, 0, 256, 192, C_PANEL);
        cv_rect(c, 150, 18, 90, 60, C_DIM); cv_frame(c, 150, 18, 90, 60, C_GRAY); cv_line(c, 195, 18, 195, 77, C_GRAY);
        cv_rect(c, 16, 22, 110, 62, C_WHITE); cv_frame(c, 16, 22, 110, 62, C_GRAY);
        for (int k = 0; k < 4; k++) cv_line(c, 26, 34 + k * 12, 26 + 40 + k * 14, 34 + k * 12, C_T0D);
        cv_rect(c, 0, 140, 256, 52, C_ROW);
        cv_rect(c, 0, 138, 256, 3, C_GRAY);
        break;
    case BG_LOCKER:   // 라커룸: 사물함 줄
        cv_rect(c, 0, 0, 256, 192, C_ROW);
        for (int k = 0; k < 8; k++) {
            cv_rect(c, 4 + k * 32, 10, 28, 120, C_GRAY);
            cv_frame(c, 4 + k * 32, 10, 28, 120, C_PANEL);
            cv_rect(c, 10 + k * 32, 20, 16, 2, C_PANEL); cv_rect(c, 10 + k * 32, 26, 16, 2, C_PANEL);
            cv_rect(c, 26 + k * 32, 70, 2, 8, C_PANEL);
        }
        cv_rect(c, 0, 140, 256, 52, C_PANEL);
        cv_rect(c, 0, 150, 256, 8, C_DIM);
        break;
    case BG_NIGHT:   // 밤 체육관 밖
        cv_rect(c, 0, 0, 256, 192, C_BLACK);
        for (int k = 0; k < 40; k++) cv_dot(c, (k * 97) % 256, (k * 53) % 100, C_DIM);
        cv_rect(c, 30, 60, 196, 80, C_HUD);
        for (int k = 0; k < 5; k++) cv_rect(c, 42 + k * 38, 74, 24, 16, C_GOLD_D);
        cv_rect(c, 0, 140, 256, 52, C_PANEL);
        break;
    default:
        cv_rect(c, 0, 0, 256, 192, C_BLACK);
    }
}

static void stage_draw(Canvas *hud, Canvas *crowd, bool *crowd_dirty) {
    int sig = stage_bg | ((pt_id[0] + 1) << 4) | (pt_lit[0] << 10) | ((pt_id[1] + 1) << 11) | (pt_lit[1] << 17);
    if (sig != stage_bg_drawn) {   // 배경 + 얼굴 컷은 바뀔 때만 다시 그린다
        stage_background(crowd, stage_bg, pt_id[0] < 0 && pt_id[1] < 0);
        static const int BASE[2] = {PT_BASE0, PT_BASE1};
        for (int k = 0; k < 2; k++)
            if (pt_id[k] >= 0) {
                portrait_pal(pt_id[k], BASE[k], pt_lit[k] ? 100 : 50);
                portrait_blit_rect(crowd, pt_id[k], pt_rect[k][0], pt_rect[k][1], pt_rect[k][2], pt_rect[k][3], BASE[k], pt_lit[k]);
            }
        *crowd_dirty = true;
        stage_bg_drawn = sig;
    }
    cv_clear(hud, C_CLEAR);
    r3_begin();
    for (int i = 0; i < STAGE_MAX; i++) {
        Actor *a = &actors[i];
        if (!a->on) continue;
        const Player *d = actor_player(a);
        int fi = a->frame;
        if (a->frame2 >= 0 && ((int)(stage_t * 2.2f + i * 0.5f) & 1)) fi = a->frame2;
        fi = hair_frame(d, fi);
        const SprFrame *fr = &SPR_FRAMES[fi];
        float s = a->scale * (48.0f / SPR_BASE_W) * (d->height ? d->height / 175.0f : 1.0f) * fr->scale_q12 / 4096.0f;   // scale 은 48폭 스프라이트 기준
        float breathe = a->lit ? sinf(stage_t * 2.4f + i) * 0.6f : 0;
        float fx = a->flip ? (fr->w - fr->fx) : fr->fx;
        float left = a->x - fx * s, top = 182 - fr->ground * s + breathe;
        V2 q[4] = {v2(left, top), v2(left + fr->w * s, top), v2(left + fr->w * s, top + fr->h * s), v2(left, top + fr->h * s)};
        int slot = slot_for(100 + i);
        if (slot_frame[slot] != fi) { r3_slot_set(slot, spr_unpack(slot, fi), fr->w, fr->h); slot_frame[slot] = fi; }
        float u0 = slot_u(slot), u1 = u0 + fr->w, v0 = slot_v(slot);
        if (a->flip) { float k = u0; u0 = u1; u1 = k; }
        int pal = a->lit ? actor_pal(a) : 26 + i;
        r3_ellipse(a->x, 183, 15 * a->scale / 2.3f, 3.5f, col_hex(0x000000), 10);
        r3_sprite_bank(slot_bank(slot));
        r3_sprite(q, u0, v0, u1, v0 + fr->h, pal, 31);
        r3_sprite_bank(0);
        if (d->hair_style && !SPR_BUILTIN_HAIR) {
            float hx = a->flip ? fr->w - fr->hx : fr->hx;
            V2 hc = v2(left + hx * s, top + fr->hy * s);
            float ang = (fr->ha * 0.0174533f + sinf(stage_t * 1.7f + i) * 0.08f) * (a->flip ? -1.0f : 1.0f);
            float c = cosf(ang), sn = sinf(ang), h8 = 8 * s * (SPR_BASE_W / 48.0f);   // 헤어 타일은 48폭 기준 크기
            static const float OFF[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
            V2 hq[4];
            for (int k = 0; k < 4; k++) {
                float ox = OFF[k][0] * h8, oy = OFF[k][1] * h8;
                hq[k] = v2(hc.x + ox * c - oy * sn, hc.y + ox * sn + oy * c);
            }
            float hu0 = d->hair_style * 16, hu1 = hu0 + 16;
            if (a->flip) { float k = hu0; hu0 = hu1; hu1 = k; }
            r3_sprite(hq, hu0, SLOT_HAIR_V, hu1, SLOT_HAIR_V + 16, pal, 31);
        }
    }
    r3_end();
}

// 시험용: 경기 중 L+SELECT 로 스파이크 컷신을 바로 재생
void view_debug_cut(void) {
    if (stage_on || phase != PH_PLAY) return;
    static int n;
    static const int K[3] = {HL_SPIKE, HL_BLOCK, HL_DIG};
    start_cut(K[n++ % 3], 0, R.lineup[0][4]);   // 누를 때마다 스파이크 → 블로킹 → 디그
}
