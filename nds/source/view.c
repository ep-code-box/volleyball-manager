// 위 화면 TV 중계: 엔진이 만든 비트를 재생한다. 사이드 하이 앵글 카메라가 공을 따라 좌우로 팬.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "r3d.h"
#include "look.h"
#include "sprite_data.h"
#ifdef M3D
#include "m3d_data.h"
#include "hand3d_data.h"
#endif
#include "spr_store.h"
#include "strutil.h"
#include "ui.h"
#include "cut3d.h"
#include "sound.h"
#include "voice.h"
#include "music.h"
#include "net.h"
#include "view.h"
#include "task.h"
#include "portrait.h"
#include "bg_data.h"
#include "cut_data.h"
#include <nds.h>
#include <stdlib.h>

#define W 256.0f
#define H 192.0f
// 카메라: 코트 한가운데를 19.3m 떨어져서 CAM_DEG 도로 내려다본다. 각도만 바꾸면 위치·높이 늘림·관중석 자리가 따라온다
#ifndef CAM_DEG
#define CAM_DEG 20.0f   // 2026-12-21 사용자 결정: 중계 영상처럼 낮게 (전에는 38도)
#endif
#define CAM_SIN __builtin_sinf(CAM_DEG * 0.01745329252f)
#define CAM_COS __builtin_cosf(CAM_DEG * 0.01745329252f)
#define CAM_Z (4.5f - 19.3f * CAM_COS)
#define CAM_H (19.3f * CAM_SIN)
#define CAM_Z0 (4.5f - 19.3f * 0.93969262f)      // 처음 값 (CAM_DEG 20). view_begin 이 다시 채운다
#define CAM_H0 (19.3f * 0.34202014f)
// 높이 과장: 선수를 실제의 약 1.43배(BODY_SCALE×텍셀 기준)로 그리므로 높이(네트·공·점프)도 화면에서 1.35배로 키운다.
// 2026-12-06 사용자 "점프를 좀 더 시원하게, 블록 위치 고려해서 네트 높이": 높이가 실제 그대로면 블로킹 때 엉덩이까지
// 네트 위로 올라가고 스파이크 타점에 거의 서서 손이 닿았다. 엔진(2.24m 네트·타점)은 실제 값 그대로, 화면 투영만 세로로 늘린다
#define H_K (1.1746f / CAM_COS)      // 20도에서 1.25: 몸(BODY_SCALE)과 네트·공·점프가 한 비율. 1.13 이던 때는 네트가 몸에 비해 10% 낮았다 (2026-12-28)
#define FOCAL 240.0f
#define CX 128.0f
#define CY 113.0f
#define MAX_RUN 8.5f      // 최고 속력 m/s (스프린트·다이빙 직전)
#define ACCEL 20.0f       // 가속·감속 m/s²
#define WALK_MAX 3.0f     // 이 속력 아래는 걷기 프레임
#define JUMP_DUR 0.62f
#define JUMP_H 0.77f      // 미끼 속공 점프와 착지 세기의 기준. 블로킹은 blk_jump, 스파이크는 jump_for 가 정한다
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
#define ARENA_OFF (11.7f + 2040.0f * CAM_SIN / (8.5f * CAM_COS + 19.3f)) // 38도에서 60. 코트 끝 벽(z=13)이 그림의 광고판 아랫단에 오게
//  // 경기 관중석 배경을 캔버스에서 내려 그리는 양 (view_cam 과 mkbg.py ARENA_SHIFT 가 함께 맞춘다)

enum { PH_SETUP, PH_PLAY, PH_CUT, PH_AFTER, PH_SETBREAK, PH_TIMEOUT, PH_DECIDE, PH_END, PH_SUB, PH_WAIT };   // PH_WAIT: 온라인에서 상대가 다 보기를 기다린다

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
    bool gait_back;    // 이번 걸음은 네트를 본 채 뒷걸음 (출발할 때 정하고 멈출 때까지 바꾸지 않는다)
    bool gait_moving;  // 느린 걸음의 시작·정지 경계에서 서기 자세가 끼어들지 않게 유지
    uint8_t gait_kind; // 0 걷기, 1 조깅, 2 달리기. 속도 경계에서 그림이 반복 교체되지 않게 유지
    uint8_t gait_vert; // DS 그림: 0 옆모습, 1 등(화면 위로), 2 얼굴(화면 아래로). 대각선에서 그림이 깜빡 바뀌지 않게 유지
    bool gait_away;    // 이동의 좌우 방향도 작은 속도 흔들림만으로 뒤집지 않는다
    float wpx;         // 그리는 폭 (정수 픽셀, 0.6픽셀 넘게 바뀔 때만 갱신 — draw_player)
    float lean, lean_w, pvx;   // 가감속 기울기 (스프링): 기울기·그 속도·지난 프레임 vx
    float land_t;      // 착지 뒤 지난 시간 (착지 눌림), 9 = 없음
    float land_k;      // 이번 착지 눌림 세기 (점프 높이 비례)
    bool toucher;      // 이 동작으로 실제로 공을 만진다 (못 받는 공에 날리는 다이빙은 false)
    float need_max;    // 계측: 이번 접촉까지 맞추느라 낸 가장 빠른 속력
    V3 ap;             // 득점 뒤(PH_AFTER) 서 있을 자리: 처음엔 공이 떨어진 순간의 자리, 이긴 팀은 모이는 자리
    uint8_t react;     // 득점 뒤 반응: 0 아직, 1 환호·실망함, 2 모여서 하이파이브함
    float yaw;         // 지금 동작에서 몸을 튼 각도 (화면 안쪽 +): 공이 오는 쪽·날아가는 쪽·때리는 쪽을 실제로 본다
    bool gait_side;              // 네트를 본 채 옆걸음으로 옮기는 중
    float slx, slz;              // 몸을 날려 받은 뒤 미끄러지는 방향
    float v0, slt;               // 몸을 날려 받는 순간의 속력(m/s)과, 그 속력이 0 이 될 때까지의 시간 (규격 M8: 접촉에서 멈추지 않고 줄어들기만 한다)
    bool dash;                   // 몸을 날리러 달려 나갔다 (그 전에는 준비 자세로 공을 본다)
    bool rolled;                 // 구르기 디그는 뒤돌아선 채 끝난다: 다음 동작이 그 방향을 이어받는다
    bool was_flip, flip_known;   // 앞 장면의 좌우: 돌아설 때 거울처럼 뒤집지 않고 몸을 돌린다
    float turn;        // 걷고 뛸 때 화면 안쪽(+)·앞쪽(-)으로 돌아선 각도: 위아래로 움직이면 등이나 얼굴이 보인다
    V3 gpos; float gth; bool gon, gthon;   // 안전장치(guard_motion·guard_turn)가 기억하는 앞 장면의 자리와 몸 방향
    float later;       // 자리를 옮기기 시작할 때까지 남은 시간: 여섯 명이 한순간에 같이 발을 떼지 않는다
    float back_t;      // 블로킹 착지 뒤 다음 자리로 뛰기까지 남은 시간 (0 이면 없음)
    V3 pre; bool pre_on, appr;   // 곧 때릴 선수의 도움닫기: 시작 자리(pre)로 물러났다가(pre_on) 때가 되면 때릴 자리(to)로 달려 들어온다(appr) (규격 N7·N11)
    float rise_t;      // 받는 자세·몸을 날린 자세에서 나온 뒤 지난 시간 (9 = 없음): 그동안은 몸을 천천히 돌린다 (규격 N9)
    float up_t;        // 몸을 날려 받고 일어선 뒤 지난 시간 (9 = 없음): 1초 동안은 다음에 공을 다룰 선수가 아니면 뛰지 않는다 (규격 G5)
} PState;

// 선수마다 다른 쿠세: 이름에서 정해지는 버릇 + 능력치(스피드)에서 정해지는 달리기 속력
typedef struct { float run, bob_hz, bob_amp, pause, sway, jump, lean, bounce, beat, cheer_jump; bool hair, bow; } Quirk;
static Quirk quirk_calc(const Player *p) {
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
    q.beat = 0.50f + ((h >> 16) & 7) * (0.12f / 7);                  // 3D 동작판: 몸이 같이 움직이므로 실제 박자(0.50~0.62초)
    q.hair = (h >> 24) & 1; q.bow = ((h >> 25) & 3) == 0;            // 튕기다 머리를 넘기는 버릇, 쥐고 나서 숙였다 펴는 버릇
    q.bounce = 0.36f + ((h >> 16) & 7) * (0.12f / 7);
    q.cheer_jump = 0.25f + ((h >> 21) & 3) * 0.2f;                             // 환호하며 얼마나 높이 뛰나 0.25~0.85
    return q;
}

// 이름과 능력치에서만 정해지므로 바뀔 때만 셈한다 (한 장에 스무 번 넘게 불러 0.5ms 가 들었다)
static const Quirk *quirk_at(const Player *p) {
    static struct { const Player *p; const char *name; uint8_t speed, jump; Quirk q; } C[32];
    const unsigned k = (unsigned)((uintptr_t)p / sizeof(Player)) & 31;
    if (C[k].p != p || C[k].name != p->name || C[k].speed != p->a[A_SPEED] || C[k].jump != p->a[A_JUMP]) {
        C[k].q = quirk_calc(p); C[k].p = p; C[k].name = p->name; C[k].speed = p->a[A_SPEED]; C[k].jump = p->a[A_JUMP];
    }
    return &C[k].q;
}
#define quirk_of(p) (*quirk_at(p))

// ─────────────────────────────── 동작 표 (공 접촉 시각 기준 키프레임)
typedef struct { float t; uint8_t f; } KF;
typedef struct { const KF *k; uint8_t n; float end; } AnimDef;
enum {
    AN_NONE, AN_PASS, AN_PASSSIDE, AN_OVERPASS, AN_DIG, AN_DIVE, AN_SET, AN_BACKSET, AN_JUMPSET, AN_UNDERSET,
    AN_SPIKE, AN_QUICK, AN_TIP, AN_ROLL, AN_PUSH, AN_DUMP_TIP, AN_DUMP_PUSH, AN_BLOCK, AN_SOFTBLOCK, AN_HELPBLOCK,      // 막는 사람, 카메라 쪽·먼 쪽에서 붙어 돕는 사람
    AN_SERVE_SPIKE, AN_SERVE_JF, AN_SERVE_FLOAT, AN_CHEER, AN_CHEER2, AN_SAD, AN_HUDDLE,
    AN_DIGKNEE, AN_DIGLOW, AN_DIGSIDE, AN_DIGHIGH, AN_DIVEROLL, AN_PANCAKE, AN_HIFIVE, AN_PASSLOW, AN_PASSCHEST,
    AN_SAD2, AN_SAD3, AN_SAD4, AN_CHEER3, AN_HIGH2,      // 득점 뒤: 허리에 손, 한 무릎 꿇기, 머리 감싸기 / 한 팔 들고 뛰기, 두 손 하이파이브
#ifdef M3D
    AN_BACKATK, AN_SETFAST, AN_JSETFAST, AN_JBACKSET, AN_RUNBACK, AN_SERVE_UNDER,   // 3D 모델 동작 시험판에만 있는 동작
#endif
    AN_COUNT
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
static const KF k_digside[] = {{-0.4f, FR_DIG0}, {-0.12f, FR_DIGSIDE0}, {0.05f, FR_DIGSIDE1}};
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
    AD(k_dump_tip, 0.45f), AD(k_dump_push, 0.45f), AD(k_block, 0.55f), AD(k_softblock, 0.55f), AD(k_softblock, 0.55f),
    AD(k_serve_spike, 0.55f), AD(k_serve_jf, 0.45f), AD(k_serve_float, 0.35f),
    AD(k_cheer, 1.25f), AD(k_cheer2, 1.25f), AD(k_sad, 1.3f), AD(k_huddle, 99.0f),
    AD(k_digknee, 0.75f), AD(k_diglow, 0.75f), AD(k_digside, 0.7f), AD(k_dighigh, 0.55f),
    AD(k_diveroll, 1.05f), AD(k_pancake, 1.0f), AD(k_hifive, 0.6f), AD(k_passlow, 0.4f), AD(k_passchest, 0.35f),
    AD(k_sad, 2.2f), AD(k_sad, 2.5f), AD(k_sad, 2.3f), AD(k_cheer, 1.5f), AD(k_hifive, 1.1f),
#ifdef M3D
    AD(k_spike, 0.5f), AD(k_set, 0.3f), AD(k_jumpset, 0.5f), AD(k_jumpset, 0.5f), AD(k_dig, 0.75f), AD(k_serve_float, 0.35f),
#endif
};

// 선수 그림 정보: 2000 번부터는 3D 모델에서 뽑은 동작 장면 (tools/mk3d.py, make M3D=1)
static inline const SprFrame *spr_of(int fz) {
#ifdef M3D
    if (fz >= M3_BASE) return &M3D_FRAMES[fz - M3_BASE];
#endif
    return &SPR_FRAMES[fz];
}
#ifdef M3D
static const int8_t M3_OF[AN_COUNT] = {[0 ... AN_COUNT - 1] = -1,
    [AN_PASS] = M3_PASS, [AN_PASSSIDE] = M3_PASS, [AN_PASSLOW] = M3_PASSLOW, [AN_PASSCHEST] = M3_PASSCHEST, [AN_OVERPASS] = M3_SET, [AN_UNDERSET] = M3_PASS,
    [AN_DIG] = M3_PASSLOW, [AN_DIGLOW] = M3_PASSLOW, [AN_DIGKNEE] = M3_DIGKNEE, [AN_DIGSIDE] = M3_LUNGE, [AN_DIGHIGH] = M3_DIGHIGH,
    [AN_DIVE] = M3_DIVE, [AN_DIVEROLL] = M3_DIGROLL, [AN_PANCAKE] = M3_PANCAKE, [AN_RUNBACK] = M3_RUNBACK,
    [AN_SET] = M3_SET, [AN_SETFAST] = M3_SETFAST, [AN_BACKSET] = M3_BACKSET, [AN_JUMPSET] = M3_JSET, [AN_JSETFAST] = M3_JSETFAST, [AN_JBACKSET] = M3_JBACKSET,
    [AN_SPIKE] = M3_SPIKE, [AN_BACKATK] = M3_BACKATK, [AN_QUICK] = M3_QUICK, [AN_TIP] = M3_TIP, [AN_ROLL] = M3_ROLL, [AN_PUSH] = M3_PUSH,
    [AN_DUMP_TIP] = M3_DUMP, [AN_DUMP_PUSH] = M3_DUMP, [AN_BLOCK] = M3_BLOCK, [AN_SOFTBLOCK] = M3_BLOCKN, [AN_HELPBLOCK] = M3_BLOCKF,
    [AN_SERVE_SPIKE] = M3_SRV_SPIKE, [AN_SERVE_JF] = M3_SRV_JF, [AN_SERVE_FLOAT] = M3_SRV_STAND, [AN_SERVE_UNDER] = M3_SRV_UNDER,
    [AN_CHEER] = M3_CHEER, [AN_CHEER2] = M3_CHEER2, [AN_SAD] = M3_SAD, [AN_HUDDLE] = M3_HUDDLE, [AN_HIFIVE] = M3_HIFIVE,
    [AN_SAD2] = M3_SAD2, [AN_SAD3] = M3_SAD3, [AN_SAD4] = M3_SAD4, [AN_CHEER3] = M3_CHEER3, [AN_HIGH2] = M3_HIGH2};
static float m3_now = -1;   // 3D 모델용: 방금 고른 장면의 정확한 시각 (되풀이 동작은 0~1 바퀴), 모르면 -1
static int m3_at(int c, float at) {   // 시각(초, 0 = 공에 닿는 순간)에 나올 장면
    const M3Clip *m = &M3D_CLIP[c];
    m3_now = at + 10;
    const int ms = (int)floorf(at * 1000.0f + 0.5f); int k = 0, hi = m->n;      // 표는 시각 순서다: 반씩 좁혀 찾는다
    while (hi - k > 1) { const int c_ = (k + hi) >> 1; if (M3D_T[m->first + c_] <= ms) k = c_; else hi = c_; }
    return M3_BASE + m->first + k;
}
static float tm_;
static int m3_loop(int c, float u) {   // 되풀이 동작: u 바퀴째의 장면
    const M3Clip *m = &M3D_CLIP[c];
    m3_now = u - floorf(u) + 10;
    int k = (int)((u - floorf(u)) * m->n);
    return M3_BASE + m->first + (k < m->n ? k : m->n - 1);
}
static bool m3_in(int f, int c) { return f >= M3_BASE + M3D_CLIP[c].first && f < M3_BASE + M3D_CLIP[c].first + M3D_CLIP[c].n; }
// 한 바퀴에 나아가는 거리(m): 모델 보폭 × 화면 과장 배율. 이 거리로 돌려야 발이 미끄러지지 않는다
#define M3_WALK_M 1.92f
#define M3_JOG_M 3.40f
#define M3_RUN_M 5.20f
#define M3_SIDE_M 1.42f
#define M3_HOLD (M3_BASE + M3D_CLIP[M3_CARRY].first + 17)   // 공을 들고 두 발을 모은 장면 (걷기를 다시 뽑으면 번호 확인)
// 동작·방향·시각 → 장면 번호. 왼쪽 세 방향(3·4·5)은 좌우 반전
static int m3_frame(int an, int facing, float at, bool *flip) {
    int c = M3_OF[an];
    if (facing >= 3 && facing <= 5 && c == M3_HUDDLE) *flip = !*flip;
    if (c == M3_HUDDLE) return m3_loop(c, tm_ * 0.5f);      // 어깨를 겯었으니 박자가 모두 같다
    if (c == M3_DIVE) c = facing == 1 || facing == 3 ? M3_DIVE_NE : facing == 5 || facing == 7 ? M3_DIVE_SE : M3_DIVE;
#ifdef M3D_VERT
    // 네트를 따라 올리는 토스: 화면 위로는 등, 아래로는 얼굴이 보인다 (2026-12-22 사용자)
    if (c >= M3_SET && c <= M3_JBACKSET && (facing == 2 || facing == 6)) c = M3_SET_UP + (c - M3_SET) * 2 + (facing == 6);
#endif
    if (facing >= 3 && facing <= 5) *flip = !*flip;
    return m3_at(c, at);
}
#endif
static float an_start(int an) {
#ifdef M3D
    if (M3_OF[an] >= 0) return M3D_T[M3D_CLIP[M3_OF[an]].first] / 1000.0f;
#endif
    return ADEF[an].k[0].t;
}
static float an_end(int an) {
#ifdef M3D
    if (an == AN_HUDDLE) return ADEF[an].end;
    if (M3_OF[an] >= 0) { const M3Clip *m = &M3D_CLIP[M3_OF[an]]; return M3D_T[m->first + m->n - 1] / 1000.0f + 0.08f; }
#endif
    return ADEF[an].end;
}

Match M;
#ifdef SPIKE_HOST
typedef struct { float x, z, th, now; int clip; bool on; } Drawn;      // 검사용: 이번 장면에 실제로 그린 몸 (native/jump_test.c)
static Drawn view_drawn[2][MAX_ROSTER]; static bool view_drawn_on;
#endif
int view_me;
#define NET_THINK 20.0f   // 온라인에서 지시를 고르는 시간 (초)
static Rally R;
static PState ps[2][MAX_ROSTER];
int dbg_catch, dbg_net_n, dbg_net_low; float dbg_catch_max, dbg_net_min;   // 계측: 접촉 맞추기가 최고 속력을 넘긴 횟수, 가장 빨랐던 속력 (native/contact_test.c)
static int phase;
static float feed_u = 1, feed_len; static V3 feed_from; static bool feed_roll;      // 서버에게 돌아오는 공: feed_u 1 = 손에 있다, -1 = 이번 장면에 시작
static float phase_t, toss_t = -1, tm_, speed = 1, cos_t, sin_t, cam_x;
static bool cut_on = true, cut_queued;
static int bi;
static float beat_z0[MAX_BEATS];   // 엔진이 계산한 비트 도착점의 옆 위치 (z). 화면은 공이 닿는 손 자리로 b->to 를 고치므로(start_beat) 수비 자리는 엔진이 본 이 값으로 계산한다
static float bt;
static V3 ball, ball_from;
static V3 ball_vraw;   // 비행 곡선의 순간 속도 (득점 뒤에도 그대로 잇는다)
static V3 after_ball_pos, after_ball_vel;
static float ball_ang, ball_spin, ball_axis=0.5f;   // 공 표면 회전 각도·속도·화면상 회전축
// 공 찌그러짐: 맞는 순간(또는 바닥에 닿는 순간) 진행 방향으로 납작 → 스프링처럼 출렁이며 복원
static float ball_sq_t = 9, ball_sq_amp, ball_sq_c = 1, ball_sq_s;   // 지난 시간·세기·방향(cos, sin) — 시작할 때 한 번만 계산
static void ball_squash(float amp, float dir) { ball_sq_t = 0; ball_sq_amp = amp; ball_sq_c = cosf(dir); ball_sq_s = sinf(dir); }
#define SQ_LEN 0.14f   // 찌그러짐이 풀리는 시간 (초). 출렁임 파형은 표로 (NDS 는 프레임마다 expf·cosf 를 부르면 느리다)
static float sq_wave[8];
static V2 trail[6];     // 화면 좌표 자취 (속도 방향 계산용)
static V3 trail_w[6];   // 월드 좌표 자취 — 잔상은 이걸 지금 카메라로 투영해서 그린다 (카메라가 움직여도 공 뒤에 붙는다)
static int ntrail;
static char caption[160] __attribute__((aligned(4)));   // 자막을 만드는 버퍼(150)보다 커야 한글이 중간에서 안 잘린다
static int caption_team = -1;
static bool caption_gold;
static float caption_t = 99, cheer;
static int since_hl = 99;
static PointInfo pending;
static bool pending_has;
static char banner[4][72] __attribute__((aligned(4)));
static int nbanner;
static char point_tag[16] __attribute__((aligned(4)));
static int point_tag_team = -1, timeout_team = -1;
static char timeout_say[80];      // 상대 감독이 바꾼 공격 지시 (engine.c ai_plan)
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
static float cut_t;
static bool cut3_on;            // 스파이크: 3D 컷신 (cut3d.c)
static int cut_hold;            // DS: 1 컷신 재료를 읽는 중, 2 경기 그림을 되돌리는 중. 그동안 화면은 그대로 두고 나눠 한다 (task.h)
static float lines_[34][4];

// ─────────────────────────────── 투영

// ── 카메라: 원근 투영(팬) 뒤에 초점 기준 2D 줌. 관중 배경(BG3)도 같은 줌으로 맞춘다.
#define ZOOM_K 1.35f   // 카메라 줌 배율 (2026-11-26 사용자 "줌 키워": 휴대기 사진 빌드처럼 1.35. 1.15 는 코트가 넓어 보였고, 1.0 은 관중 배경 끝이 보인다)
static float zoom = 1.0f, shake_amt;
static V3 ball_prev, ball_v;   // 카메라가 공 진행 방향을 미리 본다
static float hitstop, impact_t;   // 타격 순간 정지(히트스톱)·임팩트 효과 남은 시간
static V3 impact_at;
#define IMPACT_T 0.10f
static V3 focus = {0, 0, 4.5f};
static V2 pf;                 // 줌 전 화면에서 초점 위치 (프레임마다 갱신)
static V2 shake_off;
static float camera_guard_x, camera_guard_y, camera_frame_dt=1.0f/60.0f;
static bool stage_on;   // 무대 모드 (스토리 장면)
static int venue;               // 경기장 (view.h VENUE_*)
static const float VENUE_FILL[VENUE_N] = {[VENUE_ARENA] = .8f, [VENUE_RBT] = .3f, [VENUE_PNK] = 1, [VENUE_GRN] = .9f, [VENUE_STW] = .75f, [VENUE_HGE] = .45f, [VENUE_PN2] = .2f, [VENUE_HBU] = .85f, [VENUE_FINAL] = 1, [VENUE_PAS] = .7f};   // 관중이 얼마나 찼나 (소리 크기)
static bool replay_on, replay_queued;
static float cam_anchor;   // 1 이면 코트 앞줄이 화면 아래(CAM_FLOOR_Y)에 붙어 있다
#define AFTER_LIVE_TIME 4.0f   // 바운드·선수 반응을 보여 준 뒤에만 컷인·재생으로 넘어간다
#ifndef CAM_ZOOM
#define CAM_ZOOM 1.40f     // 랠리 중 배율 (고정)
#define CAM_PAN 0.80f      // 공이 코트 중앙에서 벗어난 만큼 중 몇 할을 따라가나
#define CAM_DEPTH 0.08f    // 앞뒤로는 거의 따라가지 않는다 (화면에서는 위아래로 움직여 보인다)
#define CAM_FOLLOW 2.8f    // 따라가는 빠르기
#define CAM_EYE 1.2f       // 보는 높이(m). 20도로 낮춘 뒤 선수 발이 자막에 가리지 않게 (전에는 2.2)
#define CAM_LEAD 10.0f     // 빠른 공을 미리 보는 한도(픽셀)
// 공이 이 높이 사이에 있으면 카메라가 위아래로 움직이지 않는다 (화면 y). 전에는 44~140 이라 토스마다 올라갔다 내려왔다
// (2026-12-22 사용자 "카메라가 너무 위아래 무빙이 크네"). 5m 토스까지는 그대로 화면 안에 들어온다
#define CAM_TOP 14.0f
#define CAM_BOTTOM 156.0f
#define CAM_TOP_MIN 6.0f   // 아주 높은 공도 이보다 위로는 놓치지 않는다
#define CAM_BOTTOM_MAX 166.0f
#endif
#define SCR_CX 128.0f
#define SCR_CY 112.0f

// 하이라이트 카메라: 경기 카메라는 한 방향이지만, 선수가 진짜 3D 라서 재생할 때는 사건 자리 둘레를 돌며 찍는다.
// 세상을 (fx, fz) 둘레로 yaw 만큼 돌려 경기 카메라의 식에 그대로 넣는다. yaw 0 = 평소, +90 = 왼쪽 엔드라인에서 오른쪽을 본다
#define WIPE_T 0.16f      // 장면을 넘기는 띠가 화면을 덮는 데 걸리는 시간
static struct { bool on, bg; float yaw, c, s, fx, fz, deg, dist, near_, bz, bx, by; } rc;
static float vz_ = CAM_Z0, vh_ = CAM_H0;      // 지금 카메라의 앞뒤 자리와 높이
HOT static V3 to_view(V3 p) {      // 화면 가로, 화면 세로, 깊이
    if (rc.on) { float dx = p.x - rc.fx, dz = p.z - rc.fz; p.x = dx * rc.c - dz * rc.s; p.z = 4.5f + dx * rc.s + dz * rc.c; }
    float dz = p.z - vz_, dy = p.y * H_K - vh_;
    return v3(p.x - cam_x, dz * sin_t + dy * cos_t, dz * cos_t - dy * sin_t);
}
#if defined(M3D) && !defined(SPIKE_HOST)
// 경기 카메라의 투영을 정수로: 소수로 하면 한 점에 셈이 스무 번 남짓이라 한 장에 1.5ms 가 들었다. 소수로 구한 자리와 화면 안에서 1/100 픽셀 안쪽으로 같다.
// 하이라이트 카메라(rc.on)는 아래 소수 식을 그대로 쓴다
static struct { float cam, sn, cs, vz, vh, zoom, px, py, sx, sy; int cam_, sn_, cs_, vz_, vh_, zoom_, px_, py_, sx_, sy_; } pj;
static inline uint32_t bits_of(const float *f) { uint32_t u; memcpy(&u, f, 4); return u; }
static __attribute__((noinline)) void pj_sync(void) {      // 카메라가 움직인 뒤 처음 한 번
    pj.cam = cam_x; pj.cam_ = f2q(cam_x, 16); pj.sn = sin_t; pj.sn_ = f2q(sin_t, 24); pj.cs = cos_t; pj.cs_ = f2q(cos_t, 24); pj.vz = vz_; pj.vz_ = f2q(vz_, 16); pj.vh = vh_; pj.vh_ = f2q(vh_, 16);
    pj.zoom = zoom; pj.zoom_ = f2q(zoom, 16); pj.px = pf.x; pj.px_ = f2q(pf.x, 16); pj.py = pf.y; pj.py_ = f2q(pf.y, 16); pj.sx = shake_off.x; pj.sx_ = f2q(shake_off.x, 12); pj.sy = shake_off.y; pj.sy_ = f2q(shake_off.y, 12);
}
#define NE(f, v) (bits_of(&pj.f) ^ bits_of(&(v)))
HOT __attribute__((noinline)) static void pj_base(const V3 *p, int o[3]) {      // 줌 전 화면 자리와 1m 의 픽셀 수 (1/65536)
    if (NE(cam, cam_x) | NE(sn, sin_t) | NE(cs, cos_t) | NE(vz, vz_) | NE(vh, vh_) | NE(zoom, zoom) | NE(px, pf.x) | NE(py, pf.y) | NE(sx, shake_off.x) | NE(sy, shake_off.y)) pj_sync();
    const int dz = f2q(p->z, 16) - pj.vz_, dy = mulsh(f2q(p->y, 16), (int)(H_K * 16777216.0f), 24) - pj.vh_, wx = f2q(p->x, 16) - pj.cam_;
    const int vert = (int)(((int64_t)dz * pj.sn_ + (int64_t)dy * pj.cs_) >> 24); int depth = (int)(((int64_t)dz * pj.cs_ - (int64_t)dy * pj.sn_) >> 24);
    if (depth < 32768) depth = 32768;
    const int k = div64q((int64_t)(int)FOCAL << 32, depth);
    o[0] = ((int)CX << 16) + mulsh(wx, k, 16); o[1] = ((int)CY << 16) - mulsh(vert, k, 16); o[2] = k;
}
#undef NE
static inline __attribute__((always_inline)) void pj_zoom(int o[3]) {      // 화면 자리 (1/4096 픽셀)
    o[0] = ((int)SCR_CX << 12) + mulsh(o[0] - pj.px_, pj.zoom_, 20) + pj.sx_; o[1] = ((int)SCR_CY << 12) + mulsh(o[1] - pj.py_, pj.zoom_, 20) + pj.sy_; o[2] = mulsh(o[2], pj.zoom_, 16);
}
#endif
HOT __attribute__((noinline)) static V3 proj_base(V3 p) {
#if defined(M3D) && !defined(SPIKE_HOST)
    if (!rc.on) { int o[3]; pj_base(&p, o); return v3(q2f(o[0], 16), q2f(o[1], 16), q2f(o[2], 16)); }
#endif
    V3 w = to_view(p);
    float depth = maxf(w.z, 0.5f), vert = w.y;
    float k = FOCAL / depth;
    return v3(CX + w.x * k, CY - vert * k, k);
}

HOT __attribute__((noinline)) static V3 proj(V3 p) {
#if defined(M3D) && !defined(SPIKE_HOST)
    if (!rc.on) { int o[3]; pj_base(&p, o); pj_zoom(o); return v3(q2f(o[0], 12), q2f(o[1], 12), q2f(o[2], 16)); }
#endif
    V3 b = proj_base(p);
    return v3(SCR_CX + (b.x - pf.x) * zoom + shake_off.x, SCR_CY + (b.y - pf.y) * zoom + shake_off.y, b.z * zoom);
}

// 초점을 화면 가운데로. 랠리 중에는 코트 앞줄을 화면 아래에 고정한다: 줌이 바뀌어도 바닥은 제자리이고 위쪽만 넓어졌다 좁아진다
// (2026-12-22 사용자 "줌인아웃 하단 고정으로")
#define CAM_FLOOR_Y 186.0f
static void camera_place(void) {
    V3 fb = proj_base(focus);
    pf = v2(fb.x, fb.y);
    float k = replay_on ? 1.0f : cam_anchor;      // 리플레이도 바닥을 고정한다
    if (k > 0) pf.y = lerpf(pf.y, proj_base(v3(focus.x, 0, 0)).y - (CAM_FLOOR_Y - SCR_CY) / maxf(zoom, 0.1f), k);
}
// 이 높이의 공이 화면 위 여백 안에 들어오는 가장 큰 배율
static float camera_fit(float y, float z) {
    float up = proj_base(v3(focus.x, 0, 0)).y - proj_base(v3(focus.x, y, z)).y;
    return (CAM_FLOOR_Y - CAM_TOP) / maxf(up, 1.0f);
}

// 빠른 좌우 이동과 낮은 공을 놓치지 않도록 실제 화면 여백을 확인한다.
// 카메라의 마지막 문 (2026-12-29 jump-check): 득점 뒤 서브 준비로 넘어갈 때 화면이 한 장 만에 100점, 작전타임 뒤에는 600점 넘게 튀어
// 선수가 모두 순간이동한 것처럼 보였다. 하이라이트·컷신처럼 일부러 장면을 바꾸는 때가 아니면, 튈 만큼을 짧은 이동으로 풀어 준다
// 재는 것은 화면이 실제로 움직인 양이다: 앞 장면의 코트 가운데(mark)가 화면에서 옮겨 간 거리. 전에는 pf 가 바뀐 몫만 20점으로 묶어서,
// 같은 장에 cam_x(가로 카메라)와 배율이 바뀐 몫이 그 위에 얹혔다 (2026-12-31 작전타임 뒤 서브 준비: pf 18점 + cam_x 4점 + 배율 1점 = 23~24점)
static bool cam_cut = true;
static void camera_glide(void) {
    static V2 off, seen; static V3 mark; static float gt = 9, len = 1;
    float z = maxf(zoom, 0.1f);
    if (replay_on || phase == PH_CUT || cam_cut) { gt = 9; cam_cut = replay_on || phase == PH_CUT; }
    else {
        gt += camera_frame_dt;
        V3 m = proj_base(mark); V2 last = v2(m.x - seen.x / z, m.y - seen.y / z);      // 화면이 앞 장면 그대로 서 있게 되는 pf (지금의 cam_x·배율로)
        float u = clampf(gt / len, 0, 1), k = 1 - u * u * (3 - 2 * u);
        V2 at = v2(pf.x + off.x * k, pf.y + off.y * k);
        float dx = (last.x - at.x) * z, dy = (last.y - at.y) * z, lim = maxf(20.0f, 1200.0f * camera_frame_dt);
        if (phase != PH_PLAY && dx * dx + dy * dy > lim * lim) {      // 랠리 중에는 공을 화면에 두는 것이 먼저다 (camera-check)
            off = v2(last.x - pf.x, last.y - pf.y);
            len = clampf(sqrtf(off.x * off.x + off.y * off.y) * z / 430.0f, 0.35f, 1.6f); gt = 0; at = last;
        }
        pf = at;
    }
    mark = v3(focus.x, 1, 4.5f); V3 m = proj_base(mark); seen = v2((m.x - pf.x) * z, (m.y - pf.y) * z);
}
// 서브 토스 (규격 C4): 뛰어 치는 서브의 토스는 5m 넘게 올라, 공만 따라가면 늦고 서버 발을 먼저 챙기면 공이 화면 위로 나갔다 (경기당 서브 두세 번, 16점까지).
// 토스 0.6초 전부터 접촉까지는 공이 그릴 길의 꼭대기를 미리 화면에 넣는다. 발은 조금 잘려도 되고 무릎 위는 보인다 (둘이 같이 안 들어가면 공이 먼저)
// 꼭대기를 지난 공이 내려오는 동안에는 남은 길만 본다: 화면이 공을 따라 제자리로 돌아와, 서브를 때릴 때는 랠리 화면과 같다 (랠리 중 위아래 움직임을 늘리지 않는다)
static bool cam_toss_on; static V3 cam_toss_from; static float cam_toss_peak, cam_toss_u;
static V3 arc(V3 a, V3 c, float peak, float t);
static int side(int t);
static float serve_prep(const Player *p, float *bt);
#define TOSS_KNEE_Y 188.0f
#ifndef SERVE_LIFT
#define SERVE_LIFT 9.0f      // 서브 때 화면이 위아래로 따라가는 세기 (클수록 빨리 따라간다)
#endif
static float __attribute__((noinline)) cam_toss_top(void) {      // 토스의 남은 길에서 가장 높은 데가 지금 화면에서 놓이는 높이 (공 윗면)
    float top = 1e9f;
    for (int i = 0; i <= 8; i++) {
        V3 q = arc(cam_toss_from, R.serve_contact, cam_toss_peak, lerpf(cam_toss_u, 1, i / 8.0f)), b = proj_base(v3(q.x, q.y + 0.11f, q.z));
        top = minf(top, SCR_CY + (b.y - pf.y) * zoom);
    }
    return top;
}
// 서브 카메라 (규격 C6, 2027-01-01 사용자 "서브 위치에 따른 카메라 세팅이 전혀 없는 기분"): 서버가 선 깊이(serve_z)·코트·서브 종류로 구도를 정하고,
// 쥐고 고르는 때부터 때리는 순간을 지나 받는 순간까지를 한 움직임으로 잇는다. 전에는 깊이를 거의 안 썼고, 때리는 그 장에 카메라가 한 장 0.9점에서 7.7점으로 뛰었다.
//   가까운 쪽 서버: 등 뒤에서 코트를 비스듬히 본다 (카메라가 바깥, 서버가 크게 화면 끝에) / 먼 쪽 서버: 코트 너머로 본다 (카메라가 안쪽, 넓게, 서버가 더 안에). 그 사이는 serve_z 로 이어진다
//   빠른 서브일수록 때리기 전부터 네트 쪽을 더 열고 더 빨리 돈다. 좌우 코트는 거울이다
// 두 토막(준비 → 때림, 때림 → 받음)의 3차 곡선이고 때리는 순간의 값과 빠르기가 같다. 계수는 토막마다 한 번 셈하고, 장마다는 곱셈 열두 번뿐이다
// 때리기 전의 구도에는 공이 갈 곳을 쓰지 않는다 (범실인지 미리 새지 않게: 규격 P6)
enum { SC_X, SC_Z, SC_ZOOM, SC_CAM, SC_N };      // 초점 가로·앞뒤, 배율, 카메라 가로 자리
#define SERVE_CAM_LEAD 0.8f      // 토스하기 이만큼 전부터 움직인다 (초)
#define SERVE_CAM_EASE 0.35f     // 받은 뒤 랠리 카메라의 빠르기로 돌아오는 시간 (초)
static struct { bool on; int seg; float t, t0, len, ease, k[SC_N][4], last[SC_N], v[SC_N]; } sc = {.ease = 9};
static float serve_toss_len(int style) { return style == SV_SPIKE ? 0.8f : style == SV_JFLOAT ? 0.62f : 0.5f; }
static float serve_far(void) { return clampf((R.serve_contact.z - 1.2f) / 6.6f, 0, 1); }      // 0 = 카메라 쪽 옆줄, 1 = 먼 쪽
static float serve_cam_x(void) { return (side(R.serving) == 0 ? -1.0f : 1.0f) * lerpf(8.5f, 0.8f, serve_far()); }      // 서브하는 동안 카메라가 서는 가로 자리
static float serve_focus_x(V3 p, float sx, float zm, float cam, float fz) {      // 점 p 를 화면 sx 에 놓는 초점
    return cam + ((p.x - cam) * proj_base(p).z - (sx - SCR_CX) / zm) / proj_base(v3(0, CAM_EYE, fz)).z;
}
static float rally_fit(int from) {      // 앞으로 아홉 번의 공이 모두 들어오는 랠리 배율 (CAM_ZOOM 의 78%까지만 넓힌다)
    float fit = CAM_ZOOM;
    for (int k = from; k < R.nbeats && k < from + 9; k++) fit = minf(fit, camera_fit(maxf(R.beats[k].peak, R.beats[k].to.y), R.beats[k].to.z) / ZOOM_K);
    return maxf(fit, CAM_ZOOM * 0.78f);
}
static void serve_cam_seg(const float *to, const float *v1, float t, float len) {      // 지금 값·빠르기에서 to·v1 까지
    const float now[SC_N] = {focus.x, focus.z, zoom, cam_x};
    sc.t0 = t; sc.len = len;
    for (int i = 0; i < SC_N; i++) {
        float d = to[i] - now[i], a = sc.v[i] * len, b = v1[i] * len;
        if (a * d <= 0) a = 0; else if (absf(a) > absf(3 * d)) a = 3 * d;      // 지나쳤다 돌아오지 않게 (한 방향으로만 간다)
        if (b * d <= 0) b = 0; else if (absf(b) > absf(3 * d)) b = 3 * d;
        sc.k[i][0] = now[i]; sc.k[i][1] = a; sc.k[i][2] = 3 * d - 2 * a - b; sc.k[i][3] = a + b - 2 * d;
        sc.v[i] = b / len;      // 다음 토막이 이어받을 빠르기
    }
}
// 이번 장의 카메라를 서브 곡선에 놓는다. 서브 카메라가 맡는 때가 아니면 false
static bool serve_cam(float dt) {
    const float d = side(R.serving) == 0 ? 1.0f : -1.0f;
    if (phase == PH_SETUP && toss_t >= 0) {
        float bt, rt = serve_prep(&M.teams[R.serving].roster[R.server], &bt), t = toss_t - rt - serve_toss_len(R.serve_style);
        if (toss_t < rt - SERVE_CAM_LEAD) return sc.on = false;
        if (!sc.on) {      // 준비 → 때리는 순간
            const float u = serve_far(), slow = R.serve_style == SV_SPIKE ? 0 : R.serve_style == SV_JFLOAT ? 0.4f : R.serve_style == SV_FLOAT ? 0.75f : 1;
            float zm = lerpf(1.72f, 1.48f, u) + 0.02f * slow, cam = serve_cam_x(), fz = lerpf(3.6f, 5.0f, u);
            float x = serve_focus_x(R.serve_contact, SCR_CX - d * lerpf(lerpf(88, 74, u), lerpf(86, 68, u), slow), zm, cam, fz);
            const float to[SC_N] = {x, fz, zm, cam}, v[SC_N] = {d * lerpf(9.0f, 5.5f, slow), 0, 0, 0};
            sc.on = true; sc.seg = 0;
            focus.x += camera_guard_x / (maxf(zoom, 0.1f) * proj_base(focus).z); camera_guard_x = 0;      // 화면 여백을 지키던 몫을 이어받는다
            serve_cam_seg(to, v, t, maxf(-t, 0.05f));
        }
        sc.t = t;
    } else if (phase == PH_PLAY && bi == 0 && sc.on) {
        sc.t += dt;
        if (!sc.seg) {      // 때리는 순간 → 받는 순간: 받을 사람을 화면 안쪽에 두고 랠리 배율로 끝난다
            const Beat *b = &R.beats[0]; float zm = rally_fit(0) * ZOOM_K;
            float x = clampf(d * serve_focus_x(b->to, SCR_CX + d * 58, zm, 0, 4.5f), -2.0f, 7.0f) * d, cam = x * 0.6f;
            const float to[SC_N] = {x, 4.5f, zm, cam}, v[SC_N] = {0};
            sc.seg = 1; serve_cam_seg(to, v, sc.t - dt, maxf(b->dur - sc.t + dt, 0.1f));      // 지난 장의 자리에서 이어 간다 (때리는 장에 반 걸음 멈칫하지 않게)
        }
    } else {
        if (sc.on) sc.ease = 0;      // 받았다: 랠리 카메라가 멈춘 데서부터 천천히 이어 간다
        return sc.on = false;
    }
    float u = clampf((sc.t - sc.t0) / sc.len, 0, 1), o[SC_N];
    for (int i = 0; i < SC_N; i++) o[i] = ((sc.k[i][3] * u + sc.k[i][2]) * u + sc.k[i][1]) * u + sc.k[i][0];
    focus.x = o[SC_X]; focus.z = o[SC_Z]; zoom = o[SC_ZOOM]; cam_x = o[SC_CAM];
    return true;
}
static void camera_keep_ball(void) {
    float desired=0, desired_x=0, sx=0, sy=0, floor_y=0, toss_hi=0, toss_lo=0;
    // 공을 들고 걷거나 드리블할 때는 몸통을 따라가는 중계 초점을 쓴다.
    // 걷기 손 프레임의 교체와 바닥 드리블을 빠른 공으로 해석해 화면을 흔들지 않는다.
    const PState *server=&ps[R.serving][R.server];
    bool airborne_serve=phase==PH_SETUP && toss_t>=0 &&
        (server->an==AN_SERVE_SPIKE || server->an==AN_SERVE_JF || server->an==AN_SERVE_FLOAT);
    bool setup_body=phase==PH_SETUP && !airborne_serve;
    bool track=phase==PH_PLAY || phase==PH_SETUP;
    bool toss_view=phase==PH_SETUP && toss_t>=0 && cam_toss_on;
    if(track) {
        V3 subject=setup_body?v3(server->pos.x,1.15f,server->pos.z):ball;
        V3 b=proj_base(subject);
        sx=SCR_CX+((sc.on ? proj_base(ball).x:b.x)-pf.x)*zoom;      // 서브 카메라에서 가로는 공만 지킨다 (서버는 곡선이 화면 끝에 세워 둔다)
        sy=SCR_CY+(b.y-pf.y)*zoom;
        desired=setup_body?sy-clampf(sy,44.0f,140.0f):sy-clampf(sy,CAM_TOP,CAM_BOTTOM);
        if(setup_body) {
            // 드리블의 최저점을 고정 기준으로 사용해 공이 튈 때마다 카메라가 오르내리지 않게 한다.
            V3 low=proj_base(v3(server->pos.x,0.11f,server->pos.z));
            floor_y=SCR_CY+(low.y-pf.y)*zoom;
            desired=maxf(desired,floor_y-146.0f);
        }
        if(toss_view) {
            V3 kn=proj_base(v3(server->pos.x,0.5f,server->pos.z));
            toss_hi=cam_toss_top()-CAM_TOP; toss_lo=SCR_CY+(kn.y-pf.y)*zoom-TOSS_KNEE_Y;
            desired=maxf(minf(desired,toss_hi),toss_lo);      // 둘 다 안 들어가는 동안(배율이 아직 덜 넓어졌을 때)은 무릎을 두고, 공이 실제로 올라오면 아래에서 공을 먼저 챙긴다
        }
        // 배속에서도 화면에 보일 진행량을 미리 본다. 리플레이는 보간한 현재 공을 따른다.
        float ahead=replay_on || phase!=PH_PLAY ? 0:minf(0.07f*speed,0.20f);
        V3 next=proj_base(v3(subject.x+clampf(ball_v.x*ahead,-2,2),subject.y,
                             subject.z+clampf(ball_v.z*ahead,-2,2)));
        float lead=sc.on ? 0:clampf((next.x-b.x)*zoom,-CAM_LEAD,CAM_LEAD);
        float anticipated=sx+lead;
        desired_x=anticipated-(sc.on ? clampf(anticipated,28.0f,228.0f):clampf(anticipated,56.0f,200.0f));      // 서브 카메라는 서버를 화면 끝에 세운다
        if(phase==PH_PLAY && sc.ease<SERVE_CAM_EASE)desired_x*=sc.ease/SERVE_CAM_EASE;
    }
    camera_guard_x=lerpf(camera_guard_x,desired_x,1-expf(-camera_frame_dt*16.0f));
    // 토스부터 받을 때까지는 빠르기도 0 에서 서서히 붙는 용수철로 든다 (거리에 비례해 따라가면 서버가 가만히 서 있는데 첫 장부터 화면이 툭 들렸다)
    static float lift_v;
    const float guard_was=camera_guard_y; const bool lift=toss_view || (phase==PH_PLAY && sc.on);
    if(lift) {
        const float w=camera_frame_dt*SERVE_LIFT;
        lift_v=(lift_v+w*w*(desired-camera_guard_y))/(1+2*w+w*w);      // 한 장에 가는 양
        camera_guard_y+=lift_v;
    }
    else camera_guard_y=lerpf(camera_guard_y,desired,1-expf(-camera_frame_dt*(phase==PH_PLAY?4.0f:10.0f)));
    // 안쪽 여백에서 먼저 반응하고, 빠른 공도 바깥쪽 한계 아래로 놓치지 않는다.
    if(track) {
        camera_guard_x=clampf(camera_guard_x,sx-(setup_body && !sc.on ? 208.0f:232.0f),sx-(setup_body && !sc.on ? 48.0f:24.0f));
        if(toss_view) {      // 꼭대기를 미리 넣어 두었으니 여기 걸릴 일은 없다: 공은 화면 위 끝 아래에, 무릎은 화면 안에 (공이 먼저)
            float by=SCR_CY+(proj_base(ball).y-pf.y)*zoom;
            camera_guard_y=minf(maxf(camera_guard_y,toss_lo),by-CAM_TOP_MIN);
        }
        else camera_guard_y=setup_body?clampf(camera_guard_y,sy-156.0f,sy-56.0f):clampf(camera_guard_y,sy-CAM_BOTTOM_MAX,sy-CAM_TOP_MIN);
        if(setup_body && !toss_view)camera_guard_y=maxf(camera_guard_y,floor_y-156.0f);
        if(airborne_serve && !toss_view) {   // 서브 토스: 공만 따라 올라가면 웅크린 서버가 화면 아래에 잘려 누운 것처럼 보였다 → 발도 화면 안에
            V3 f=proj_base(v3(server->pos.x,0,server->pos.z));
            camera_guard_y=maxf(camera_guard_y,SCR_CY+(f.y-pf.y)*zoom-184.0f);
        }
    }
    lift_v=lift ? camera_guard_y-guard_was:0;
    pf.x+=camera_guard_x/maxf(zoom,0.1f);
    pf.y+=camera_guard_y/maxf(zoom,0.1f);
    camera_glide();
}

// 실제 화면 동작 기록. 경기 계산은 재실행하지 않고 위치·자세·공만 재생한다.
#define REPLAY_N 96
typedef struct { V3 pos; float jump; int16_t frame; uint8_t on, flip;
#if defined(SPIKE_HOST) || defined(M3D)
    float now, turn;
#endif
} ReplayPlayer;
typedef struct { ReplayPlayer players[2][MAX_ROSTER]; V3 ball; float time, zoom, cam, ball_angle, ball_axis; } ReplayFrame;
static ReplayFrame *replay_frames;
static int replay_write, replay_count, replay_first, replay_length, replay_index, replay_points;
static float replay_clock, replay_time, replay_live_zoom, replay_live_cam;
static V3 replay_live_focus;
static int replay_team, replay_player, replay_kind, replay_pass, replay_no; static float replay_hit, replay_wipe;      // 누가 무엇을 했나, 몇 번째로 다시 보나, 공에 닿은 시각
static float beat_clock[MAX_BEATS];      // 비트마다 공에 닿은 시각 (replay_clock 기준)
static void replay_record(float dt);
static void replay_start(void);
// 하이라이트 편집: 실제 중계를 보고 잰 순서다 (docs/VOLLEYBALL_RESEARCH.md 5-2).
// ② 엔드라인 위에서 코스를 보여 주고 → ③ 무릎 높이에서 멀리 당겨 느리게 (또는 ④ 네트 밑에서 올려다보기) → ⑤ 얼굴.
// 각은 왼쪽 팀이 오른쪽으로 공격할 때 기준이고, 오른쪽 팀이면 좌우를 뒤집는다
typedef struct { float yaw, deg, dist, ppm, drift, eye, lead, near_, speed, from, to; } Shot;      // 도는 각, 내려다보는 각, 거리(m), 1m 의 크기(점), 더 도는 각, 보는 높이, 공이 갈 쪽을 비우는 폭(점), 이보다 가까운 선수는 뺀다(m), 빠르기, 공에 닿은 순간부터 잰 시작과 끝(초)
static const Shot SHOTS[] = {
    {  76, 36, 24.0f, 24,  8, 0.9f, 26, 13.0f, 0.70f, -1.30f, 0.90f},      // 0 엔드라인 위: 코스와 빈 곳
    {  14,  4, 24.0f, 54,  7, 1.45f, 34, 5.0f, 0.27f, -0.48f, 0.42f},      // 1 코트 옆 낮은 망원
    { -66, -7,  7.5f, 44, 10, 1.75f, 10, 3.0f, 0.27f, -0.45f, 0.40f},      // 2 상대 코트 네트 밑에서 올려다보기
    { -46,  5, 26.0f, 160, 10, 1.84f,  0, 0.7f, 0.40f, 0.05f, 0.60f},      // 3 얼굴·상반신
    { 166,  5, 24.0f, 54, -7, 1.45f, 34, 5.0f, 0.27f, -0.48f, 0.42f},      // 4 맞은편 낮은 망원
};
static const Shot *shot_now(void) {
    static const uint8_t MID[3][3] = {{1, 2, 4}, {2, 1, 2}, {1, 4, 1}};      // 가운데 컷: 공격·블로킹·디그마다 번갈아
    int kind = replay_kind == BK_BLOCK ? 1 : replay_kind == BK_DIG ? 2 : 0;
    return &SHOTS[replay_pass == 0 ? 0 : replay_pass == 1 ? MID[kind][replay_no % 3] : 3];
}
bool view_replay_active(void) { return replay_on; }
static void replay_stop(void) {
    if (!replay_on) return;
    replay_on = false; focus = replay_live_focus; zoom = replay_live_zoom; cam_x = replay_live_cam;
    replay_count = 0; ntrail = 0; rc.bg = false;
}

// 하이라이트 컷신 영상 (mkcut 스토리보드): 스파이크·블로킹·디그
typedef struct { const uint16_t *pal; const uint8_t *lz; const uint32_t *off; const int16_t (*key)[4]; int n; } CutVid;
static const CutVid CUTV_SPIKE = {CUT_SPIKE_PAL, CUT_SPIKE_LZ, CUT_SPIKE_OFF, CUT_SPIKE_KEY, CUT_SPIKE_N};
static const CutVid CUTV_BLOCK = {CUT_BLOCK_PAL, CUT_BLOCK_LZ, CUT_BLOCK_OFF, CUT_BLOCK_KEY, CUT_BLOCK_N};
static const CutVid CUTV_DIG = {CUT_DIG_PAL, CUT_DIG_LZ, CUT_DIG_OFF, CUT_DIG_KEY, CUT_DIG_N};
static const CutVid *cutv;

void view_cam(float *z, float *px, float *py) {
    if (stage_on || (phase == PH_CUT && (cut3_on || cut_hold == 2))) { *z = 1; *px = 0; *py = 0; return; }
    if (phase == PH_CUT && cut_video) {   // 컷신 카메라: 키의 줌·중심을 BG3 아핀으로
        int k = (int)(cut_t * CUT_FPS);
        if (k >= cutv->n) k = cutv->n - 1;
        float zz = cutv->key[k][1] / 256.0f, cx = cutv->key[k][2] / 8.0f, cy = cutv->key[k][3] / 8.0f + (192 - CUT_H) / 2;
        *z = zz; *px = cx - 128.0f / zz; *py = cy - 96.0f / zz;
        return;
    }
    if (replay_on && rc.bg) { *z = rc.bz; *px = rc.bx; *py = rc.by; return; }
    *z = zoom;
    *px = clampf(pf.x - (SCR_CX + shake_off.x) / zoom, 0, maxf(0, 256.0f - 256.0f / zoom));   // 관중석 그림 밖으로 나가면 구석이 검게 비었다 (서브 때)
    *py = pf.y - (SCR_CY + shake_off.y) / zoom + ARENA_OFF;   // 경기 배경은 60픽셀 내려 그린다 (관중석이 캔버스 위로 잘리지 않게)
}
static V2 p2(V3 p) { V3 v = proj(p); return v2(v.x, v.y); }
#define OFF_Z (-6.0f)      // 교체 선수가 드나드는 화면 밖 자리
static bool __attribute__((unused)) body_seen(V3 p) {
    V2 a = p2(p), b = p2(v3(p.x, 2.1f, p.z));
    return a.x > -24 && a.x < 280 && b.y < 196;
}
static float depth_of(V3 p) { return to_view(p).z; }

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

// 이 팀이 지금 서 있는 코트 쪽 (0 왼쪽). 엔진의 match_swap 은 세트가 끝나는 순간 바뀌지만 선수는 아직 그 자리에 있으므로,
// 다음 랠리 자리로 옮길 때(prepare_rally) 따라 바꾼다 (예전엔 마지막 득점 순간 모두가 한꺼번에 뒤돌았다)
static int view_swap;
static int side(int t) { return t ^ view_swap; }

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

#ifdef SPIKE_NET
static int net_busy;                 // 상대가 지시를 고르는 중: 1 결정적 순간, 2 작전타임
int view_tmo[2];                     // 이 화면에 나온 작전타임 횟수 (검사용)
static bool net_game, net_late;      // 온라인으로 연 경기 / 점수 뒤 소식을 아직 못 받았다
static float net_t;
static void solo_from_net(void) {      // 연결이 끊겼다: 상대 팀은 AI 감독이 이어받는다
    if (!net_game) return;
    net_game = false;
    M.human_mask = (uint8_t)(1 << view_me);
    char buf[96];
    snprintf(buf, sizeof(buf), "연결 끊김 · %s은(는) AI 감독이 이어받는다", M.teams[1 - view_me].short_name);
    ui_log(buf); ui_toast("상대와 연결이 끊겼다 · AI 가 이어받는다");
}
#endif

// 다음 랠리 계산(길면 12ms 가 넘는다)을 DS 에서는 몇 화면에 나눠 미리 한다. 다 됐으면 참: 그때 prepare_rally() 를 부른다. 그사이 조작은 game.c 가 붙들어 둔다
static Rally spare;      // 미리 계산한 랠리 / 득점 기록을 쓰는 동안의 사본 (finish_rally)
static int ahead;        // 0 없음 1 계산 중 2 다 됨
static bool decided;     // 지시를 골랐고 다음 랠리 계산을 기다린다 (view_update)
#if defined(__NDS__) && !defined(SPIKE_HOST)
static void ahead_job(void) { match_sim_rally(&M, &spare); ahead = 2; }
static bool rally_ahead(void) {
    if (ahead == 2) return true;
#ifdef SPIKE_NET
    if (net_on()) return true;      // 온라인은 방 주인이 계산해 보낸다
#endif
    if (!ahead) { task_finish(); ui_sync(); ahead = 1; if (!task_start(ahead_job)) { ahead = 0; return true; } }
    return false;
}
#else
static bool rally_ahead(void) { return true; }
#endif
int view_scene(void) { return replay_on ? 16 + replay_pass : phase; }
_Static_assert(VIEW_SCENE_RALLY == PH_PLAY && VIEW_SCENE_CUT == PH_CUT, "view.h 의 장면 번호");
bool view_rally_busy(void) { return ahead != 0 || cut_hold; }
static void prepare_rally(bool teleport) {
    if (!replay_on && !replay_queued) replay_count = 0;
    if (ahead != 2) ui_sync();      // 이 랠리의 결과가 섞이기 전에
#ifdef SPIKE_NET
    if (net_guest() && net_take_rally(&M, &R)) {}
    else {   // 연결이 끊겨 받지 못했으면 이 기기가 이어서 계산한다
        if (!net_on()) solo_from_net();
        if (ahead == 2) { R = spare; M.cur = &R; } else match_sim_rally(&M, &R);
        ahead = 0;
        if (net_host()) net_send_rally(&M, &R);
    }
#else
    if (ahead == 2) { R = spare; M.cur = &R; } else match_sim_rally(&M, &R);
    ahead = 0;
#endif
    view_swap = match_swap;
    bi = 0; bt = 0;
    for (int k = 0; k < R.nbeats; k++) beat_z0[k] = R.beats[k].to.z;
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
                ps[t][i].home = v3(ps[t][i].pos.x, 0, OFF_Z);
                ps[t][i].run = false;
                ps[t][i].an = AN_NONE;
            } else if (!stays[i] && !(ps[t][i].on && ps[t][i].leaving && !teleport)) { ps[t][i].on = false; ps[t][i].leaving = false; }      // 아직 걸어 나가는 선수는 화면 밖에 닿을 때까지 둔다 (update_players 가 끈다)
        }
        for (int pos = 1; pos <= 6; pos++) {
            int pi = R.lineup[t][pos];
            PState *st = &ps[t][pi];
            if (!was[pi] || teleport) {
                st->pos = homes[pi];
                bool sub_in = false;
                for (int k = 0; k < nsubs; k++) if (subs[k].team == t && subs[k].in == pi) sub_in = true;
                if (sub_in && !teleport) st->pos = v3(side(t) == 0 ? -2.2f : 2.2f, 0, -2.6f);   // 교체 구역에서 입장
                else if (!teleport) st->pos = v3(homes[pi].x, 0, OFF_Z);                 // 리베로: 화면 밖에서 걸어 들어온다
                st->an = AN_NONE; st->leaving = false; st->vx = st->vz = 0;
                st->gon = st->gthon = false;      // 새로 자리를 잡았다 (guard_reset)
            }
            st->on = true;
            st->home = homes[pi];
            st->run = false;
            st->jt = -1; st->jd = -1; st->jh = JUMP_H;
            st->pre_on = st->appr = false; st->rise_t = st->up_t = 9;
            st->lean = st->lean_w = 0; st->pvx = st->vx; st->land_t = 9;
        }
    }
    PState *srv = &ps[s][R.server];
    srv->home = R.serve_pos;
    feed_from = ball; feed_u = teleport ? 1 : -1; if (teleport) cam_cut = true;
    if (teleport) { srv->pos = R.serve_pos; srv->gon = srv->gthon = false; ball = v3(R.serve_pos.x, 1.1f, R.serve_pos.z); }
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
    st->run = true; st->later = 0;
    st->pre_on = st->appr = false;      // 다른 일로 불려 가면 도움닫기 계획은 없던 일이다 (다시 세우는 곳: appr_plan, start_beat)
    st->spd = clampf(d / maxf(dur * 0.72f, 0.12f), 2.2f, quirk_of(&M.teams[t].roster[pi]).run);   // 가속에 걸리는 시간만큼 서둘러 출발
    st->hold = 0.7f;
}

int dbg_roll_n, dbg_roll_cut;      // 계측: 구르기 디그 수, 일어서기 전에 다른 동작으로 끊긴 수
static void anim(int t, int pi, int an, float contact_in) {
    if (t < 0 || pi < 0 || !ps[t][pi].on) return;
    if (an == AN_DIVEROLL) dbg_roll_n++;
    if (ps[t][pi].an == AN_DIVEROLL && ps[t][pi].at > 0 && ps[t][pi].at < 1.06f) dbg_roll_cut++;
    ps[t][pi].an = an;
    ps[t][pi].at = -contact_in;
    ps[t][pi].yaw = 0;
    ps[t][pi].facing = 0;   // 기본은 네트 쪽 (공을 받는 동작은 부른 쪽이 다시 정한다)
    ps[t][pi].toucher = ps[t][pi].dash = false;
    ps[t][pi].need_max = ps[t][pi].v0 = 0;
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
// 예전 그림 세트는 넷(단발·포니테일·똥머리·긴 묶음)뿐이라 땋은 머리(4)는 긴 묶음 그림을 쓴다
static inline int old_set(const Player *d) { int h = d->hair_style % HAIR_STYLES; return h < SPR_SETS ? h : SPR_SETS - 1; }
static inline int hair_frame(const Player *d, int fi) {
#ifdef M3D
    // 3D 모델 그림은 머리 모양 다섯 벌 (tools/mk3d.py): 같은 장면이 M3D_N 칸씩 떨어져 있다
    return fi >= M3_BASE ? fi + (d->hair_style % HAIR_STYLES % M3D_SETS) * M3D_N : fi + old_set(d) * FR_COUNT;
#elif SPR_SETS > 1
    return fi + old_set(d) * FR_COUNT;
#else
    (void)d; return fi;
#endif
}

// 접촉 순간 실제로 그려질 프레임 (보는 방향 그림 포함) — 서는 자리·점프 높이·공 높이를 모두 이 그림의 손 위치로 잰다
// (2026-11-26: 정면 그림 손 위치로 계산하고 비스듬한 방향 그림을 그려서 토스·리시브 때 공이 손에서 18~52cm 어긋났다)
static int dir_frame(int f, int facing, bool *flip);
static const SprFrame *contact_fr(int team, const Player *p, int an, int facing, float *dirx) {
    bool flip = side(team) == 1;
    int f;
#ifdef M3D
    if (M3_OF[an] >= 0) f = m3_frame(an, facing, 0, &flip); else
#endif
    f = dir_frame(contact_frame(an), facing, &flip);
    *dirx = flip ? -1.0f : 1.0f;
    return spr_of(hair_frame(p, f));
}

// 공이 닿는 순간의 손 자리. 3D 판은 모델의 뼈에서 잰 자리(hand3d_data.h)를 몸을 튼 각도(yaw, 화면 안쪽 +)만큼 돌려
// 선수를 그리는 카메라(옆으로 15도, 아래로 8도)로 옮긴다. *in = 화면 안쪽으로 뻗은 거리(m)
static const SprFrame *touch_fr(int team, const Player *p, int an, int facing, float yaw, float *dirx, float *in) {
    const SprFrame *fr = contact_fr(team, p, an, facing, dirx);
    if (in) *in = 0;
#ifdef M3D
    int c = M3_OF[an];
    if (c < 0 || HAND3D[c][1] == 0) return fr;
    static SprFrame o;
    const float *h = HAND3D[c];
#ifdef M3D_VERT
    if (c >= M3_SET && c <= M3_JBACKSET) yaw += facing == 2 ? 1.5708f : facing == 6 ? -1.5708f : 0;
#endif
    float cs = cosf(yaw), sn = sinf(yaw), f = h[0] * cs - h[2] * sn, i = h[0] * sn + h[2] * cs;
    float x = f * 0.96593f + i * 0.25882f, y = h[1] * 0.99027f + (i * 0.96593f - f * 0.25882f) * 0.13917f;
    const float K = 101 / 1.70f * 16;      // 1/16 점 단위
    memset(&o, 0, sizeof(o));
    o.nx = (int16_t)roundf(x * K); o.ny = (int16_t)-roundf(y * K); o.scale_q12 = 4096 / 16;
    if (in) *in = i * K * tex_m(p, &o);
    return &o;
#else
    (void)yaw; return fr;
#endif
}

// 자세가 시작되기 전에 자리에 도착해 있어야 미끄러지지 않는다 (다이빙·스파이크 도움닫기는 움직이며 한다)
static float arrive_lead(int an) {
    switch (an) {
#ifdef M3D
    case AN_RUNBACK: return 0.0f;
    case AN_BACKATK: return 0.36f;
#endif
#ifdef M3D
    case AN_DIGSIDE:
#endif
    case AN_DIVE: case AN_DIVEROLL: case AN_PANCAKE: return 0.0f;
    case AN_SPIKE: case AN_QUICK: case AN_TIP: case AN_ROLL: case AN_PUSH: return 0.36f;   // 점프 전까지 달린다
    }
    const AnimDef *a = &ADEF[an];
    return a->n ? clampf(-an_start(an) + 0.05f, 0.0f, 0.4f) : 0.0f;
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
static float jump_for(int team, int an, const Player *p, int facing, float yaw, float ball_y, float ball_z) {
    float dx;
    const SprFrame *fr = touch_fr(team, p, an, facing, yaw, &dx, NULL);
    float dz=ball_z-CAM_Z, db=dz*cos_t-(ball_y*H_K-CAM_H)*sin_t;
    return clampf(ball_y-(fr->ground-fr->ny)*tex_m(p,fr)*db/dz/H_K,0.2f,1.15f);
}

// 블로킹 점프: 막는 손이 그 선수의 블로킹 도달 높이(키·점프 능력치)까지 오르는 만큼.
// 높이를 고정했을 때는 막는 손이 때리는 손보다 40cm 높았다 (2026-12-28)
static float blk_jump(int team, int pi, V3 at) {
    const Player *p = &M.teams[team].roster[pi];
    float dx;
    const SprFrame *fr = touch_fr(team, p, AN_BLOCK, 0, 0, &dx, NULL);
    return clampf(player_block_reach(p) * 0.01f - hand_world(p, at, 0, fr, dx).y, 0.3f, 0.9f);
}

// 공 위치에 손이 오도록 서는 자리: 손이 몸(발)보다 앞(dirx 쪽)에 있는 만큼 뒤에 선다
static V3 stand_for_f(int team, int pi, V3 ball_at, int an, int facing, float yaw) {
    const Player *p = &M.teams[team].roster[pi];
    float dirx;
    float in;
    const SprFrame *fr = touch_fr(team, p, an, facing, yaw, &dirx, &in);
    return v3(ball_at.x - dirx * (fr->nx - fr->fx) * tex_m(p, fr), 0, ball_at.z - in);
}
static V3 stand_for(int team, int pi, V3 ball_at, int an) { return stand_for_f(team, pi, ball_at, an, 0, 0); }

// 선수 → 목표 방향을 8방향으로 (네트 쪽 = E, 코트 안쪽(카메라 반대) = N)
static uint8_t facing_to(int team, V3 from, V3 to) {
    float rx = (to.x - from.x) * (side(team) == 0 ? 1.0f : -1.0f), rz = to.z - from.z;
    if (rx * rx + rz * rz < 0.04f) return 0;
    float a = atan2f(rz, rx);   // -pi~pi, 0 = 네트 쪽
    int o = (int)floorf(a / 0.785398f + 0.5f);
    return (uint8_t)((o + 8) & 7);
}

#ifdef M3D
#define BOUNCE_FR M3_HOLD
#define JBACK(an) ((an) == AN_JBACKSET)
#define JSET(an) ((an) == AN_JUMPSET || (an) == AN_JSETFAST)
#define RUNBACK(an) ((an) == AN_RUNBACK)
#define SETFAST(an) ((an) == AN_SETFAST)
#else
#define BOUNCE_FR FR_BOUNCE
#define JBACK(an) false
#define JSET(an) ((an) == AN_JUMPSET)
#define RUNBACK(an) false
#define SETFAST(an) false
#endif
#ifdef M3D
#define RCV_EARLY 0.16f
#define LUNGE_PRE 0.24f      // 한 팔 뻗어 받기: 마지막 한 걸음(동작의 첫 장면)부터 손 짚고 일어서는 때까지는 이동 동작으로 바꾸지 않는다
#define LUNGE_RUN 0.25f      // 이만큼은 달려 들어야 한 팔로 뻗는다 (서 있다 튀어 나가 초속 2m 로 닿는 거리. 규격 M8)
#define LUNGE_POST 0.70f      // 규격 문서의 수치 표가 이 줄의 숫자를 본다 (make check). 일어서는 시각은 엔진(toss_need)과 같아야 한다: engine.h 의 RISE_DIG_DIVE
_Static_assert((int)((LUNGE_POST - RISE_DIG_DIVE) * 1000) == 0, "한 팔 뻗어 받고 일어서는 시각이 엔진(RISE_DIG_DIVE)과 다르다");
#else
#define RCV_EARLY 0.035f
#define LUNGE_PRE 0.035f
#define LUNGE_POST 0.095f
#endif
static bool blocking_anim(int an) { return an == AN_BLOCK || an == AN_SOFTBLOCK || an == AN_HELPBLOCK; }
static bool diving_anim(int an) { return an==AN_DIVE || an==AN_DIVEROLL || an==AN_PANCAKE; }
static float dive_up(int an) { return an == AN_DIVEROLL ? 1.40f : 1.10f; }      // 몸을 날린 뒤 두 발로 일어서는 때 (접촉 뒤 초)
static bool receiving_anim(int an);
static float up_at(int an);
#ifdef M3D
static bool flung(int an) { return diving_anim(an) || an == AN_DIGSIDE; }      // 달리던 힘으로 몸을 던져 한 팔로 받는 것 (규격 M8·M9)
#endif
static uint8_t dive_facing(int team,V3 from,V3 to) {
    // 현재 원화는 옆모습이다. 입사점 대신 이동 목적지의 좌우를 따라 반전한다.
    return (to.x-from.x)*(side(team)==0?1.0f:-1.0f)<0 ? 4:0;
}

// 몸을 날리는 방향: 지금 선 자리에서 공이 떨어질 자리 쪽 좌우. 비스듬한 만큼은 aim_yaw 로 몸을 돌린다.
// 엔진의 방향은 전술 자리 기준이라 이미 움직인 선수는 절반이 가는 쪽과 반대로 날았다 (2026-12-27 사용자)
static uint8_t dive_dir(uint8_t engine_face, int team, V3 from, V3 to) { (void)engine_face; return dive_facing(team, from, to); }
// from 에서 to 를 보는 각도 (좌우는 facing 이 맡고 여기서는 화면 안쪽·앞쪽으로 튼 만큼만), 최대 lim
static float aim_yaw(V3 from, V3 to, float lim) {
#ifdef M3D
    float dx = absf(to.x - from.x), dz = to.z - from.z;
    return dx + absf(dz) < 0.2f ? 0 : clampf(atan2f(dz, dx), -lim, lim);
#else
    (void)from; (void)to; (void)lim; return 0;
#endif
}

// 몸을 날리는 방향의 마지막 확정: 갈 곳이 모두 정해진 뒤, 실제로 움직일 쪽을 본다.
// 갈 곳이 바로 옆이거나 (공을 받는 선수가) 등 뒤면 물러나지 않고 그 자리에서 뻗는다 (2026-12-27 사용자 "반대비행 0 되야지")
static void dive_aim(int t, int pi) {
    PState *st = &ps[t][pi];
    float ex = st->to.x - st->pos.x, ez = st->to.z - st->pos.z, ed = sqrtf(ex * ex + ez * ez);
    if (st->toucher) return;
    if (ed < 0.35f) { st->to = v3(st->pos.x, 0, st->pos.z); return; }
    st->facing = dive_facing(t, st->pos, st->to); st->yaw = aim_yaw(st->pos, st->to, 1.55f);
}

// 이 공을 받은 뒤, 같은 선수에게 다음 일(토스·공격)을 시킬 때까지 남는 시간 (초). 이 랠리에서 할 일이 없으면 넉넉한 값
static float free_after(const Beat *nb) {
    float s = 0;
    for (const Beat *k = nb + 1; k < R.beats + R.nbeats; k++) {
        if (k->team == nb->team && k->pi == nb->pi) return s;
        s += (k - 1)->dur;
    }
    return 9;
}
// 공을 만진 자세에서 걸음을 뗄 수 있을 때까지 남은 시간 (초). update_players 가 동작을 푸는 때와 같다
static float rise_in(const PState *st) {
    int a = st->an;
    if (!a) return 0;
    return maxf(0, (receiving_anim(a) ? up_at(a) : diving_anim(a) ? dive_up(a) : RUNBACK(a) ? an_end(a) : 0.12f) - st->at);
}
#define ROLL_UP 1.06f      // 구르기에서 발을 딛고 일어서기 시작하는 때
// 몸을 날리는 것(구르기·다이빙·팬케이크)은 실제로 멀리 빠르게 옮겨 갈 때만. 엔진은 지키던 자리에서 공까지만 재므로, 이미 공 가까이 온 선수도
// 날린다고 적는다. 그때는 한 발 내디뎌 받는다 (2026-12-29 사용자 "그냥 디그인데 롤링한 것처럼", "엔진이 롤링 디그랑 헷갈려 하는 느낌")
static bool dive_fits(V3 from, V3 to, float dur) {
    float dx = to.x - from.x, dz = to.z - from.z, d = sqrtf(dx * dx + dz * dz);
    return d >= 1.2f && d >= 2.2f * dur;
}
#ifdef M3D
// 구르기는 멀리 있던 공으로 달려가 못 멈추고 넘어지는 것이다: 공까지 2.3m 넘게 남았고(팔 길이를 빼고 1.4m 를 달린다), 네트 쪽이 아니고
// (네트와 나란하거나 멀어지는 쪽), 굴러 갈 자리가 비어 있을 때만 (규격 M10). 네트 쪽은 슬라이딩·팬케이크, 가까우면 한 팔 뻗기
#define ROLL_RUN 1.4f
#define ROLL_LEN 2.2f
static bool __attribute__((noinline)) roll_ok(int t, int pi, V3 from, V3 to) {
    float dx = to.x - from.x, dz = to.z - from.z, d = sqrtf(dx * dx + dz * dz);
    if (d < ROLL_RUN) return false;
    dx /= d; dz /= d;
    if (dx * (side(t) == 0 ? 1.0f : -1.0f) > 0.5f) return false;
    V3 e = v3(to.x + dx * ROLL_LEN, 0, to.z + dz * ROLL_LEN);
    if (absf(e.x) < 0.9f || e.z < -4.2f || e.z > 12.0f) return false;      // 네트, 앞뒤 광고판
    for (int o = 0; o < MAX_ROSTER; o++) {
        const PState *ot = &ps[t][o];
        if (o == pi || !ot->on || ot->leaving) continue;
        V3 q = ot->run ? ot->to : ot->pos; float k = clampf((q.x - to.x) * dx + (q.z - to.z) * dz, 0, ROLL_LEN), x = to.x + dx * k - q.x, z = to.z + dz * k - q.z;
        if (x * x + z * z < 0.7f * 0.7f) return false;
    }
    return true;
}
// 몸을 날리러 가는 걸음 (규격 M8): 일찍 가서 낮게 기다리지 않는다. 준비 자세로 공을 보다가, 지금 나가야 힘껏 달려 닿는 때가 되면 튀어 나가
// 그 속력 그대로 공에 닿는다 (도착 지점에서 줄이지 않는다). 이번 장에 낼 속력을 돌려준다. 나가는 동안만 부른다
static float __attribute__((noinline)) dig_pace(int t, int pi, float dx, float dz, float dist, float dt) {
    PState *st = &ps[t][pi];
    int n = st->at < 0 ? (int)ceilf(-st->at / dt - 0.003f) + 1 : 1;      // 접촉하는 장까지 이번 장을 넣어 몇 장 남았나
    float left = n * dt, v, room = 9; const float c = st->cs;
    if (!st->toucher) left += 0.05f;      // 못 받는 공: 한 뼘 모자라게 닿는다
    if (dist > 0.01f) { st->slx = dx / dist; st->slz = dz / dist; }
    float in = st->slx * (side(t) == 0 ? 1.0f : -1.0f);
    if (in > 0.05f) room = maxf(0.05f, (absf(st->to.x) - 0.5f) / in);      // 네트 밑 반 미터 앞까지 미끄러질 수 있는 거리
    // 지금부터 힘껏 붙여 v 로 달리면 꼭 닿는다 (한 장에 한 번 빨라지므로 반 장을 더한다). spare < 0 이면 힘껏 붙여도 늦는다
    const float l = left + dt * 0.5f, far_ = dist - c * left, spare = l * l - 2.0f * far_ / ACCEL;
    v = far_ <= 0 ? dist / left : c + ACCEL * (l - sqrtf(maxf(spare, 0)));
    if (!st->dash) {
        const bool lg = st->an == AN_DIGSIDE, roll = st->an == AN_DIVEROLL;
        float top = minf(lg ? 3.2f : 5.4f, sqrtf(90.0f * room));
        if (c > 1.0f) top = minf(top, lg ? 2.4f : roll ? 4.0f : 3.4f);      // 이미 움직이던 선수는 섰다 가지 않고 그대로 이어 간다
        if (v < top && (l - dt) * (l - dt) > 2.0f * (dist - c * (left - dt)) / ACCEL && n > 1) return 0;      // 한 장 더 기다려도 닿는다
        st->dash = true;
        if (c < 1.0f) st->dist = (roll ? 0.62f : 0.13f) * M3_RUN_M - maxf(0, dist - 0.2334f * minf(v, 6.0f)) + M3_RUN_M;      // 마지막 한 걸음의 첫 자세와 발이 이어지게
    }
    if (st->toucher && (n <= 2 || spare < -0.1f * l * l)) { v = dist / left; if (v > c) st->cs = v; if (v > st->need_max) st->need_max = v; }      // 반드시 도착한다
    if (n == 1) {      // 닿는 장: 이 속력을 이어받아 미끄러진다
        st->v0 = v;
        st->slt = clampf(2.0f * room / maxf(v, 0.1f), v / 55.0f, st->an == AN_DIGSIDE ? clampf(0.05f * v / maxf(v - 1.7f, 0.1f), 0, 0.14f) : 0.45f);      // 한 팔 뻗기는 0.09~0.14초 밀려가다 선다 (0.05초 뒤에는 초속 1.7m 아래: 규격 M2)
    }
    return v;
}
// 한 팔로 뻗으러 달려 들 거리가 없나: 움직이던 선수는 멈춰 서는 동안 공 쪽으로 더 간다
static bool __attribute__((noinline)) lunge_near(const PState *st, V3 to) {
    float x = to.x - st->pos.x, z = to.z - st->pos.z, d = LUNGE_RUN + st->cs * st->cs / (3.2f * ACCEL);
    return x * x + z * z < d * d;
}
// 닿은 뒤 at 초의 속력 (m/s): 닿던 속력에서 줄어들기만 한다. 구르기는 2/3 를 0.35초 안에 가고(모두 1.3~2.2m) 나머지는 어깨로 넘는 동안 간다
static float __attribute__((noinline)) dig_slide(const PState *st, float at) {
    float v = st->v0;
    if (st->an != AN_DIVEROLL) return st->slt > 0 ? maxf(0, v * (1 - at / st->slt)) : 0;
    float k = clampf((ROLL_LEN - 0.175f * v) / 0.168f, 0, v) * 0.32f;
    return at < 0.35f ? lerpf(v, k, at / 0.35f) : maxf(0, k * (1.05f - at) / 0.70f);
}
#endif
// 낮은 공은 셋에 둘을 한 무릎으로 받는다 (난수는 엔진과 같이 쓰므로 새로 뽑지 않는다)
static int low_dig(int pi) { return (pi * 5 + bi * 3) % 3 ? AN_DIGKNEE : AN_DIGLOW; }
#ifdef M3D
// 몸을 날려 ball_at 에서 받으려면 설 자리 (start_beat 이 잡는 방향 그대로)
static V3 dive_stand(int t, int pi, V3 from, V3 ball_at, int an) { return stand_for_f(t, pi, ball_at, an, dive_dir(0, t, from, ball_at), aim_yaw(from, ball_at, 1.4f)); }
#endif
static int action_for(const Beat *cur, const Beat *nb, const PState *st) {
    float dx = cur->to.x - st->pos.x, dz = cur->to.z - st->pos.z, d = sqrtf(dx * dx + dz * dz);
#ifdef M3D
    // 3D 모델 동작 시험판: 엔진이 비트에 적어 둔 동작 종류를 그대로 보여 준다
    static const uint8_t MV_AN[MV_COUNT] = {[MV_SPIKE] = AN_SPIKE, [MV_ROLL] = AN_ROLL, [MV_TIP] = AN_TIP, [MV_BACKATK] = AN_BACKATK, [MV_QUICK] = AN_QUICK,
        [MV_PUSH] = AN_PUSH, [MV_DUMP] = AN_DUMP_TIP, [MV_SET_BACK] = AN_BACKSET, [MV_SET_HIGH] = AN_SET, [MV_SET_FAST] = AN_SETFAST,
        [MV_JSET_BACK] = AN_JBACKSET, [MV_JSET_HIGH] = AN_JUMPSET, [MV_JSET_FAST] = AN_JSETFAST, [MV_RCV_LOW] = AN_PASSLOW, [MV_RCV_MID] = AN_PASS,
        [MV_RCV_HIGH] = AN_PASSCHEST, [MV_OVERHAND] = AN_OVERPASS, [MV_DIVE] = AN_DIVE, [MV_RUNBACK] = AN_RUNBACK};
    if (nb->mv == MV_DIVE) {   // 몸을 날리는 디그는 거리와 때에 따라 다섯 가지 (2026-12-27 사용자 "디그가 슬라이딩 뿐이라")
        if (d < 1.0f) return low_dig(nb->pi);          // 이미 공 옆: 날지 않고 낮게 받는다
        if (d < 1.9f) return AN_DIGSIDE;         // 한 발 크게 내딛어 한 팔로
        float r = randf();
        if (free_after(nb) >= ROLL_UP && roll_ok(nb->team, nb->pi, st->pos, dive_stand(nb->team, nb->pi, st->pos, cur->to, AN_DIVEROLL))) return AN_DIVEROLL;      // 곧바로 공격해야 하면 구를 틈이 없다 (구르다 말고 벌떡 서던 것)
        return r < 0.24f ? AN_PANCAKE : AN_DIVE;
    }
    if (nb->kind == BK_DIG && nb->mv == MV_OVERHAND) return AN_DIGHIGH;      // 토스 자세를 빌리지 않고 손바닥으로 막아 올린다
    if (nb->kind == BK_DIG && nb->mv == MV_RCV_LOW) return low_dig(nb->pi);
    if (nb->mv) return MV_AN[nb->mv];
#endif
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
    char buf[150];
    int len = strlen(r->summary);
    bool err = len >= 6 && strcmp(r->summary + len - 6, "범실") == 0;
    if (err) snprintf(buf, sizeof(buf), "%d:%d %s 득점 (상대 %s)", a, b, M.teams[r->winner].short_name, r->summary);
    else snprintf(buf, sizeof(buf), "%d:%d %s %s", a, b, M.teams[r->winner].short_name, r->summary);
    ui_log(buf);
    if (info.set_end) { snprintf(buf, sizeof(buf), "▶ %d세트 종료", M.nsets); ui_log(buf); }
}

static void show_events(const Event *ev, int n) {
    ui_sync();
    for (int i = 0; i < n; i++) {
        char buf[150];
        if (ev[i].type == EV_SCOUT && ev[i].team != view_me) {      // 상대 벤치가 우리 버릇을 읽었다. 단서를 모으는 중인 것은 알 수 없다
            const char *q = strncmp(ev[i].text, "분석 · ", strlen("분석 · ")) ? NULL : ev[i].text + strlen("분석 · ");
            if (!q) continue;
            snprintf(buf, sizeof(buf), " ▷ 읽혔다! %s", q); ui_log(buf); caption_set(buf + strlen(" ▷ "), ev[i].team);
            continue;
        }
        snprintf(buf, sizeof(buf), " ▷ %s %s", M.teams[ev[i].team].short_name, ev[i].text);
        ui_log(buf);
        if (ev[i].type == EV_TIMEOUT) { timeout_team = ev[i].team; const char *w = strchr(ev[i].text, ':'); snprintf(timeout_say, sizeof(timeout_say), "%s", w ? w + 2 : ""); }
        if (ev[i].type == EV_SUB && nsubs < 4) subs[nsubs++] = (SubShow){ev[i].team, ev[i].p_out, ev[i].p_in};
        else if (ev[i].type == EV_ORDER) { caption_set(ev[i].text, ev[i].team); caption_gold = true; cheer = 1; snd(SND_CARD, 0.6f, 0); }
        else { snprintf(buf, sizeof(buf), "%s %s", M.teams[ev[i].team].short_name, ev[i].text); caption_set(buf, ev[i].team); }
    }
}
// 점수가 난 뒤 감독들의 판단: 교체·작전타임, 이어서 사람 감독에게 지시를 물을 차례인가
static void bench_turn(bool ask) {
    Event ev[16];
    int n = match_coach_decisions(&M, ev, 16);
    show_events(ev, n);
    if (ask) decision_has = match_check_decision(&M, view_me, &decision);
#ifdef SPIKE_NET
    if (net_host()) {
        static Decision other;
        bool has = ask && match_check_decision(&M, 1, &other);
        net_busy = has ? 1 + other.timeout : 0;
        net_send_point(&M, ev, n, decision_has ? 1 + decision.timeout : 0, has ? &other : NULL);
    }
#endif
}
#ifdef SPIKE_NET
static void net_point_poll(void) {      // 손님: 방 주인의 판단이 도착하면 반영한다
    if (!net_late) return;
    if (net_guest()) {
        Event ev[16]; int n;
        if (net_take_point(&M, ev, &n, &net_busy, &decision_has, &decision)) { net_late = false; show_events(ev, n); return; }
        if (net_on()) return;
    }
    net_late = false;
    solo_from_net();
    bench_turn(!pending.side_switch);
}
#endif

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

static Look looks[2][12];      // 선수마다의 머리·장비 (look.c). 경기를 시작할 때 한 번 정한다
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
    for (int t = 0; t < 2; t++) for (int i = 0; i < M.teams[t].n && i < 12; i++) looks[t][i] = look_of(&M.teams[t].roster[i]);
#if defined(M3D) && !defined(SPIKE_HOST)
    if (r3_models) {
        for (int t = 0; t < 2; t++) for (int i = 0; i < M.teams[t].n && i < 12; i++) { const Player *p = &M.teams[t].roster[i]; r3_live_player(t * 12 + i, t, (p->pos == POS_L) != M.teams[t].away, p->skin, p->hair_rgb, &looks[t][i]); }
        r3_live_pal();
    }
#endif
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
    view_me = 0;
#ifdef SPIKE_NET
    net_game = net_on(); net_busy = 0; net_late = false; view_tmo[0] = view_tmo[1] = 0;
    if (net_game) { view_me = net_guest(); M.human_mask = 3; }
#endif
    cam_cut = true;
    crowd_force = true;   // 앞 화면(타이틀·이야기)이 관중석 자리에 그림을 남겼다: 경기마다 새로 그린다
    crowd_cache();
    float th = CAM_DEG * 3.14159265f / 180.0f;
    cos_t = cosf(th); sin_t = sinf(th); vz_ = CAM_Z; vh_ = CAM_H; rc.on = false;
    stage_on = false;
    zoom = 1.0f; camera_guard_x=camera_guard_y=0;
    if (!replay_frames) replay_frames = calloc(REPLAY_N, sizeof(*replay_frames));
#if defined(__NDS__) && !defined(SPIKE_HOST)
    task_finish(); if (cut3_on) cut3_end(); cut3_on = false;
#endif
    ahead = cut_hold = 0; decided = false;
    replay_on = replay_queued = cut_queued = false;
    replay_count = replay_write = replay_points = 0; replay_clock = 0;
    focus = v3(0, 0.6f, 4.5f); cam_x = 0; ball_v = v3(0,0,0);
    ball_ang=ball_spin=0;ball_axis=0.5f;
    memset(ps, 0, sizeof(ps));
    static bool tex_loaded;
    if (!tex_loaded) { r3_tex_init(SPR_HAIR); tex_loaded = true; }
#if defined(M3D) && !defined(SPIKE_HOST)
    if (r3_live_load()) { for (int t = 0; t < 2; t++) { r3_live_team(t, M.teams[t].short_name); for (int i = 0; i < M.teams[t].n && i < 12; i++) r3_live_hair(t * 12 + i, look_of(&M.teams[t].roster[i]).hair); } r3_live_vram(); }
#endif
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
    char buf[150];
    snprintf(buf, sizeof(buf), "경기 시작 %s vs %s", M.teams[0].name, M.teams[1].name);
    ui_log(buf);
    snprintf(buf, sizeof(buf), "당신은 %s 감독입니다", M.teams[view_me].name);
    ui_log(buf);
    vo_begin(&M);
}

static void start_cut(int kind, int team, int pi);

// 시험용: 컷인 바로 보기 (R+Y). 종류를 돌아가며
void view_demo_cut(void) {
    static int k;
    if (phase != PH_PLAY) return;
    int kinds[4] = {HL_SPIKE, HL_BLOCK, HL_DIG, HL_ACE};
    if (replay_on) return;
    start_cut(kinds[k++ % 4], 0, 1);
}

void view_set_speed(float s) { speed = s; }
float view_speed(void) { return speed; }
void view_toggle_cut(void) { cut_on = !cut_on; if (!cut_on) cut_queued = replay_queued = false; }
bool view_cut_enabled(void) { return cut_on; }
bool view_deciding(void) { return phase == PH_DECIDE; }
bool view_over(void) { return phase == PH_END; }
int view_music(void) {      // 끝나면 승패 음악, 세트·매치 포인트부터는 막판 음악
    if (phase == PH_END) return M.winner == view_me ? MU_WIN : MU_LOSE;
    int a = M.score[0], b = M.score[1], hi = a > b ? a : b, goal = M.set_no >= 5 ? 14 : 24;
    return hi >= goal && phase != PH_SETBREAK ? MU_TENSE : MU_MATCH;
}

static bool hl_ok(const Beat *b) {
    float prio = b->hlp;
    bool clutch = point_tag[0] != 0;
    if (clutch) prio += 2;
    if (prio < 4.2f) return false;
    return since_hl >= 4 || clutch;
}


// 랠리 중에는 후보만 기억한다. 랠리와 득점 뒤 바운드·반응이 끝난 뒤 보여 준다.
static int cut_w_kind, cut_w_team, cut_w_pi, cut_ret = PH_PLAY;
static void cut_open(void) { cut3_on = cut3_start(cut_kind == HL_ACE ? CUT3_SERVE : cut_kind == HL_DIG ? CUT3_DIG : cut_kind == HL_BLOCK ? CUT3_BLOCK : CUT3_SPIKE, &M.teams[cut_team], &M.teams[cut_team].roster[cut_pi]); }
static void cut_opened(void) {
    cut_hold = 0;
    cut_video = cutv != NULL && !cut3_on;
    cut_video_frame = -1;
    if (cut_video) for (int i = 0; i < CUT_NCOL; i++) BG_PALETTE[64 + i] = cutv->pal[i];
}
static void start_cut(int kind, int team, int pi) {
    cut_queued = false;
    cut_ret = phase == PH_AFTER ? PH_AFTER : PH_PLAY;   // 기다리는 사이 득점이 나면 컷 뒤 득점 장면으로
    cut_kind = kind; cut_team = team; cut_pi = pi; cut_t = 0;
    cutv = kind == HL_SPIKE || kind == HL_ACE ? &CUTV_SPIKE : (kind == HL_BLOCK ? &CUTV_BLOCK : (kind == HL_DIG ? &CUTV_DIG : NULL));
#if defined(__NDS__) && !defined(SPIKE_HOST)
    task_finish(); cut3_on = cut_video = false; cut_hold = 1; if (!task_start(cut_open)) { cut_open(); }      // 재료를 읽는 0.2초 동안 앞 화면(뒤에는 하얀 번쩍임)에 멈춰 있되 본체는 계속 돈다
#else
    cut_open(); cut_opened();
#endif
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
// 자리 계산은 엔진의 match_stand 하나로 한다 (공을 받을 선수를 고르는 기준과 같다)
static V2 role_spot(int t, int pi, bool offense, const Beat *b) {
    if (offense) return match_stand(&M, t, pi, ST_ATTACK, 0);
    if (b->kind != BK_SET) return match_stand(&M, t, pi, ST_WAIT, 0);
    V3 o = match_world(t, 0, 0, 0), w = match_world(t, 0, 1, 0);
    float ay = (beat_z0[b - R.beats] - o.z) * (w.z - o.z);      // 엔진이 본 공격 옆 위치. 화면이 손 자리로 고친 b->to 로 재면 가운데(4.5) 근처 공격에서 엔진과 반대쪽으로 돌았다
    if (b->late == pi && b->team != t) return v2(0.95f, b->guess == 0 ? 1.5f : b->guess == 2 ? 7.5f : 4.5f);   // 엉뚱한 쪽을 찍고 뛰어간 블로커 (상대 왼쪽 = 우리 오른쪽)
    return match_defend(&M, t, pi, ay, b->dur, b->lean);   // 토스가 향하는 쪽에서 공격이 온다. 엔진이 결과를 낼 때 본 자리 그대로: 토스가 떠 있던 시간만큼만 옮겨 선다
}

// 도움닫기 (규격 N7·N10·N11): 곧 뛰어서 때릴 선수는 때릴 자리로 곧장 걸어가 서 있다가 제자리에서 뜨지 않는다. 네트와 공을 본 채 도움닫기
// 시작 자리로 물러났다가, 뜨는 순간에 맞춰 달려 들어온다. 예전엔 두 박자 앞서 때릴 자리로 보내, 블로킹하고 내려온 선수 열에 아홉과
// 그 밖의 공격수 열에 일곱이 뜨기 직전 0.3초를 초속 2.5m 아래로(거의 서서) 보냈다 (2027-01-01 PC 화면)
#define APPR_V 5.0f      // 도움닫기 평균 속력 (m/s)
#define BACK_MAX 3.5f    // 도움닫기 시작 자리로 물러나는 뒷걸음의 가장 빠른 속력 (m/s)
#define BACK_V 3.0f      // 그 뒷걸음의 보통 속력
#define APPR_MIN 1.0f    // 도움닫기의 가장 짧은 거리 (m). 0.8m 는 서 있다 출발해 0.28초라, 뜨기 전 0.3초 평균 초속 2.5m(0.75m, 규격 N11)를 5cm 차이로만 넘었다
// 서 있다가 출발해 d 를 달려 들어오는 데 걸리는 시간: ACCEL 로 빨라져 APPR_V 로 닿는다 (멈추지 않고 그대로 뜬다)
static float appr_time(float d) { const float da = APPR_V * APPR_V / (2.0f * ACCEL); return d < da ? sqrtf(2.0f * d / ACCEL) : d / APPR_V + APPR_V / (2.0f * ACCEL); }
// 이 선수가 이번 공격 차례에 토스를 받아 때린다면 뜰 때까지 남은 시간 (초, 닿기 0.34초 전에 뜬다). 아니면 -1
static float takeoff_in(int t, int pi) {
    if (phase != PH_PLAY || bi >= R.nbeats) return -1;
    float s = R.beats[bi].dur - bt;
    for (int k = bi + 1; k < R.nbeats && k <= bi + 3; k++) {
        const Beat *b = &R.beats[k];
        if (b->team == t && b->pi == pi) return b->kind == BK_ATTACK && R.beats[k - 1].kind == BK_SET ? s - 0.34f : -1;
        if (b->pi >= 0 && b->team != t && b->kind != BK_BLOCK && b->kind != BK_TOUCH) return -1;      // 공이 넘어간다
        s += b->dur;
    }
    return -1;
}
#define SETTER_GAP 0.95f
#define BODY_R 0.62f
// k 번째 비트의 공격을 때릴 때 설 자리: 토스가 뜰 때 start_beat 가 재는 것과 같은 식 (동작·때리는 쪽으로 튼 몸까지). 예전엔 강타 자세로만 어림해
// 밀어 넣기·연타 때 토스가 뜨는 순간 때릴 자리가 0.5m 옮겨졌다
static V3 hit_spot(int k) {
    const Beat *sb = &R.beats[k - 1], *ab = &R.beats[k];
    int an = action_for(sb, ab, &ps[ab->team][ab->pi]);
    float yaw = 0;
#ifdef M3D
    if (an == AN_SPIKE || an == AN_QUICK || an == AN_BACKATK) yaw = aim_yaw(sb->to, ab->to, 0.9f) * 0.6f;
#endif
    return stand_for_f(ab->team, ab->pi, sb->to, an, 0, yaw);
}
// 도움닫기를 세운다. k: 때리는 비트, T: 지금부터 공을 때릴 때까지 (초), wait: 받은 자세에서 일어서느라 발을 못 떼는 시간.
// 물러나는 거리는 남은 시간으로 정한다: 물러남 초속 3m, 도움닫기 평균 초속 5m, 뜨는 데 0.34초 → (T - 0.5) × 1.9, 0.8~3.0m.
// 물러나는 쪽은 공격 대형의 출발 자리(match_stand ST_ATTACK, 엔진과 같은 기준) 쪽이다. 그 길이 토스할 세터의 몸을 지나거나(규격 N2) 시간 안에
// 다녀올 수 없으면, 네트에서 멀어지는 쪽을 벗어나지 않는 안에서 지금 선 쪽으로 돌리고 거리를 줄여 다녀올 수 있는 자리를 고른다.
// 그래도 다 못 물러나면 들어올 때가 됐을 때 거기서 돌아선다 (update_players)
// 돌려 보는 각도의 cos·sin: 각도가 열한 가지 × 도는 쪽 둘뿐이라 처음 쓸 때 한 번만 구해 둔다. 같은 각도에 같은 함수를 부른 값이라 결과는 그대로다.
// (DS 는 cosf·sinf 한 번이 소수 덧셈 수십 번 값이다. 다녀올 자리를 못 찾는 박자에는 길 일흔여덟 개를 다 보느라 그 한 장을 놓쳤다: 2027-01-01 재 본 값, 공을 받는 순간의 한 장이 50ms)
static void appr_rot(int ai, float turn, float *c, float *sn) {
    static float C[11][2], S[11][2]; static uint32_t have;
    const int side_ = turn > 0, bit = ai * 2 + side_;
    if (!(have >> bit & 1)) { const float ang = ((ai + 1) / 2) * 0.35f * (ai & 1 ? turn : -turn); C[ai][side_] = cosf(ang); S[ai][side_] = sinf(ang); have |= 1u << bit; }
    *c = C[ai][side_]; *sn = S[ai][side_];
}
HOTRAM static void appr_plan(int k, float T, float wait) {      // 길을 일흔 개까지 견준다
    const int t = R.beats[k].team, pi = R.beats[k].pi;
    const V3 hit = hit_spot(k);
    PState *st = &ps[t][pi];
    const float out = side(t) == 0 ? -1.0f : 1.0f;
    V2 a = match_stand(&M, t, pi, ST_ATTACK, 0);
    V3 from = match_world(t, a.x, a.y, 0);
    float ux = from.x - hit.x, uz = from.z - hit.z, ul = sqrtf(ux * ux + uz * uz);
    if (ul < 0.3f || ux * out < ul * 0.6f) { ux = out; uz = 0; ul = 1; }
    ux /= ul; uz /= ul;
    const bool set = k >= 2 && R.beats[k - 1].kind == BK_SET && R.beats[k - 1].pi >= 0 && R.beats[k - 1].pi != pi;
    const PState *ss = set ? &ps[t][R.beats[k - 1].pi] : st;
    const V3 sp = ss->run ? ss->to : ss->pos;      // 세터가 토스할 때 설 자리
    // 지금 선 쪽으로 먼저 돌려 본다
    const float turn = (st->pos.x - hit.x) * -uz + (st->pos.z - hit.z) * ux >= 0 ? 1.0f : -1.0f, left = T - 0.34f - wait - 0.05f;
    // 때릴 자리가 세터 몸 안이면 그 몸 둘레까지만 달려 들어올 수 있다 (appr_cut): 도움닫기 거리는 거기까지로 잰다
    const float cut = set ? maxf(0, BODY_R + 0.04f - sqrtf((sp.x - hit.x) * (sp.x - hit.x) + (sp.z - hit.z) * (sp.z - hit.z))) : 0;
    const float d0 = clampf((T - 0.5f) * 1.9f, APPR_MIN, 3.0f) + cut;
    const float sgap = minf(SETTER_GAP, sqrtf((sp.x - hit.x) * (sp.x - hit.x) + (sp.z - hit.z) * (sp.z - hit.z)) - 0.05f);
    V3 pre = hit; float best = 1e9f; bool ok = false;
    // 동료가 서 있거나 가고 있는 자리: 길을 하나 볼 때마다 다시 모으지 않는다 (이 함수 안에서는 아무도 움직이지 않는다)
    float mx[MAX_ROSTER], mz[MAX_ROSTER]; int nm = 0;
    for (int o = 0; o < MAX_ROSTER; o++) {
        const PState *ot = &ps[t][o];
        if (o == pi || !ot->on || ot->leaving) continue;
        const V3 w = ot->run ? ot->to : ot->pos;
        mx[nm] = w.x; mz[nm] = w.z; nm++;
    }
    // 먼저 네트 쪽으로 들어오는 길에서 찾고(flat 0), 하나도 못 다녀오면 네트와 거의 나란한 길(flat 1)도 본다: 세터가 때릴 자리 바깥쪽에 서 있어
    // 바깥에서 들어오는 길이 모두 그 몸에 막히면, 예전엔 때릴 자리 건너편으로 3m 를 돌아가다 시간이 모자라 반 걸음만 되돌아와 떴다
    for (int flat = 0; flat < 2 && !ok; flat++)
    for (int di = 0; di < 6 && !ok; di++) {
        const float d = maxf(d0 - di * 0.45f, APPR_MIN + cut), run_in = appr_time(d - cut);      // 달려 들어오는 시간은 거리마다 하나다
        for (int ai = flat ? 7 : 0; ai < (flat ? 11 : 9) && !ok; ai++) {
            float c, sn; appr_rot(ai, turn, &c, &sn);
            const float vx = ux * c - uz * sn, vz = ux * sn + uz * c;
            if (vx * out < (flat ? -0.2f : 0.3f)) continue;      // 네트 쪽으로 들어오는 길만 (나란한 길은 네트에서 멀어지는 쪽으로 열 도 남짓까지)
            V3 q = v3(hit.x + vx * d, 0, hit.z + vz * d);
            if (q.z < 0.4f || q.z > 8.6f || q.x * out > 8.6f || q.x * out < 1.0f) continue;
            bool taken = false;      // 동료가 서 있거나 가고 있는 자리는 시작 자리로 못 쓴다
            for (int o = 0; o < nm && !taken; o++) taken = (mx[o] - q.x) * (mx[o] - q.x) + (mz[o] - q.z) * (mz[o] - q.z) < 0.75f * 0.75f;
            if (taken) continue;
            if (set) {      // 들어오는 길이 세터 몸을 지나지 않게. 속공처럼 때릴 자리부터 세터 바로 옆이면 그보다 더 다가서는 길만 막는다
                // (예전엔 그런 자리에서 모든 길이 막힌 것으로 쳐, 동료가 서 있어도 곧장 뒤로 0.8m 를 시작 자리로 잡았다: 거기 못 서고 맴돌다 반 걸음만 들어와 떴다)
                float w = clampf(((sp.x - hit.x) * vx + (sp.z - hit.z) * vz) / d, 0, 1), ex = hit.x + vx * d * w - sp.x, ez = hit.z + vz * d * w - sp.z;
                if (ex * ex + ez * ez < sgap * sgap) continue;
            }
            const float px = q.x - st->pos.x, pz = q.z - st->pos.z, pl = sqrtf(px * px + pz * pz);
            float need = pl / BACK_MAX + BACK_MAX / (2.0f * ACCEL) * 2.6f + run_in;      // 발을 떼어 뒷걸음으로 가서 서고, 달려 들어온다
            if (set && pl > 0.3f) {      // 물러나는 길에 세터가 서 있으면 돌아가는 만큼 더 걸린다
                float w = clampf(((sp.x - st->pos.x) * px + (sp.z - st->pos.z) * pz) / (pl * pl), 0, 1), ex = st->pos.x + px * w - sp.x, ez = st->pos.z + pz * w - sp.z;
                if (ex * ex + ez * ez < SETTER_GAP * SETTER_GAP) need += 0.25f;
            }
            if (need <= left) { pre = q; ok = true; }
            else if (need - left < best) { best = need - left; pre = q; }
        }
        if (d <= APPR_MIN + cut) break;
    }
    if (!ok) {      // 어디로도 못 다녀온다: 지금 선 데서(네트에 붙어 있으면 한 걸음 물러나) 기다렸다가 그대로 달려 들어온다. 네트 쪽에서 나오며 때리는 길과 세터 몸을 지나는 길은 빼고.
        // 예전엔 가장 덜 늦는 자리로 보내, 때릴 자리를 지나쳐 가다 말고 반 걸음 되돌아와 떴다
        V3 q = v3(maxf(st->pos.x * out, 1.2f) * out, 0, st->pos.z);
        float vx = q.x - hit.x, vz = q.z - hit.z, d = sqrtf(vx * vx + vz * vz), pl = absf(q.x - st->pos.x);
        if (d >= APPR_MIN + cut && vx * out >= -0.3f * d) {
            float w = set ? clampf(((sp.x - hit.x) * vx + (sp.z - hit.z) * vz) / (d * d), 0, 1) : 0, ex = hit.x + vx * w - sp.x, ez = hit.z + vz * w - sp.z;
            if ((!set || ex * ex + ez * ez >= sgap * sgap) && pl / BACK_MAX + (pl > 0.05f ? BACK_MAX / (2.0f * ACCEL) * 2.6f : 0) + appr_time(d - cut) <= left) { pre = q; ok = true; }
        }
    }
    if (!ok && best > 1e8f) pre = v3(hit.x + ux * APPR_MIN, 0, clampf(hit.z + uz * APPR_MIN, 0.4f, 8.6f));
    run_to(t, pi, hit, maxf(T, 0.15f));
    st->pre = pre; st->pre_on = true;
    float px = pre.x - st->pos.x, pz = pre.z - st->pos.z, hx = pre.x - hit.x, hz = pre.z - hit.z;
    // 물러나는 걸음은 초속 3m 부터: 남은 시간에 꼭 맞춰 걸으면 동료를 비켜 도는 사이 시작 자리에 못 닿고, 들어올 길이 반 걸음밖에 안 남았다. 일찍 닿으면 거기서 기다린다
    st->spd = clampf(sqrtf(px * px + pz * pz) / maxf((left - appr_time(sqrtf(hx * hx + hz * hz))) * 0.72f, 0.12f), BACK_V, px * out > 0.3f ? BACK_MAX : quirk_of(&M.teams[t].roster[pi]).run);
}

// 블로커는 착지하자마자 다음 자리로 뛴다: 공이 우리 편으로 넘어왔으면 도움닫기 자리, 아니면 다시 블로킹 준비
// (중계 영상: 착지에서 다시 공격 준비까지 1.5초쯤. 예전엔 블로킹 동작이 끝날 때까지 서 있다 다음 박자에야 움직였다.
//  docs/VOLLEYBALL_RESEARCH.md 6-3)
static void __attribute__((noinline)) block_back(int t, int pi) {      // 착지 때 한 번만 부른다: update_players() 에 합쳐지면 DS 의 빠른 메모리(ITCM 32KB)가 넘친다
    PState *st = &ps[t][pi];
    if (phase != PH_PLAY || bi >= R.nbeats || !st->on || st->leaving || st->jt >= 0) return;
    st->gait_moving = false;      // 블로킹하러 오던 걸음은 끝났다: 뒷걸음으로 갈지 돌아설지는 지금 갈 길로 다시 정한다 (pick_frame)
    for (int k = bi; k < R.nbeats && k <= bi + 3; k++) {
        if (R.beats[k].team != t || R.beats[k].pi != pi || R.beats[k].kind == BK_BLOCK) continue;
        // 두세 박자 뒤에 때릴 선수: start_beat 가 미리 보낼 때는 아직 블로킹 중이라 빠졌다. 내려왔으니 지금 도움닫기 시작 자리로 물러난다
        // (예전엔 때릴 자리로 곧장 보내 네트를 등지고 걸어가 서 있다가 제자리에서 떴다)
        bool hit = k >= bi + 2 && R.beats[k].kind == BK_ATTACK && R.beats[k - 1].kind == BK_SET && takeoff_in(t, pi) > -0.5f && (blocking_anim(st->an) || st->an == AN_NONE);
        if (k == bi + 3 && !hit) break;      // 세 박자 뒤의 다른 일은 아직 멀다: 아래에서 제자리로 간다
        if (hit) {
            float T = R.beats[bi].dur - bt;
            for (int j = bi + 1; j < k; j++) T += R.beats[j].dur;
            st->an = AN_NONE;
            appr_plan(k, maxf(T, 0.15f), 0);
        }
        return;      // 곧 공을 만질 선수는 그쪽 준비가 먼저
    }
    const Beat *b = &R.beats[bi];
    int own = -1;
    for (int k = bi; k < R.nbeats; k++) if (R.beats[k].kind != BK_BLOCK && R.beats[k].kind != BK_TOUCH && R.beats[k].pi >= 0) { own = R.beats[k].team; break; }
    if (own < 0) return;
    V2 r = role_spot(t, pi, own == t, b);
    V3 to = match_world(t, r.x, r.y, 0);
    if (blocking_anim(st->an)) st->an = AN_NONE;
    st->home = to;
    run_to(t, pi, to, 1.1f);
}

// from 에서 to 로 뛰는 길이 토스한 세터의 몸을 지나면, 자기가 있던 쪽으로 비켜 뜰 자리(z)를 돌려준다 (규격 N2)
static float clear_of(V3 from, V3 to, V3 s) {
    float ux = to.x - from.x, uz = to.z - from.z, l2 = maxf(ux * ux + uz * uz, 0.01f);
    float k = clampf(((s.x - from.x) * ux + (s.z - from.z) * uz) / l2, 0, 1);
    float x = from.x + ux * k - s.x, z = from.z + uz * k - s.z;
    if (x * x + z * z >= SETTER_GAP * SETTER_GAP) return to.z;
    return clampf(s.z + (from.z < s.z ? -SETTER_GAP : SETTER_GAP), 0.6f, 8.4f);
}
// 동시 도움닫기: 토스가 올라가면 실제로 때리지 않는 전위 공격수도 자기 공격 자리로 뛰어든다. 미들은 빠른 토스 때
// 속공처럼 먼저 뜬다 (상대 블로커를 묶는 미끼). 중계 영상에서는 매번 셋 이상이 함께 뛴다 (VOLLEYBALL_RESEARCH 6-3)
static void decoys(const Beat *b, const Beat *nb) {
    int t = b->team;
    for (int pos = 2; pos <= 4; pos++) {
        int pi = R.lineup[t][pos];
        PState *st = &ps[t][pi];
        if (pi == nb->pi || pi == b->pi || !st->on || st->leaving || st->an != AN_NONE || st->jt >= 0) continue;
        int role = M.teams[t].roster[pi].pos;
        if (role == POS_S || role == POS_L) continue;
        V2 a = match_stand(&M, t, pi, ST_ATTACK, 0);                     // 도움닫기 출발 자리 (엔진과 같은 기준)
        bool mid = role == POS_MB;
        V2 hit = v2(mid ? 1.0f : 1.3f, mid ? 4.4f : a.y);                 // 공격 자리: 네트 앞 (미들은 세터 바로 앞 왼쪽, 속공 자리)
        float tl = b->dur;                                                // 토스가 공격수 손에 닿기까지
        float go = mid ? tl * 0.6f : tl - 0.1f;
        if (go < 0.35f) continue;
        V3 to = match_world(t, hit.x, hit.y, 0);
        to.z = clear_of(st->pos, to, ps[t][b->pi].pos);
        float d = sqrtf((to.x - st->pos.x) * (to.x - st->pos.x) + (to.z - st->pos.z) * (to.z - st->pos.z));
        if (mid && b->decoy != pi) go = tl;                               // 미끼가 아니면 뒤따라 들어가기만 한다
        if (d > quirk_of(&M.teams[t].roster[pi]).run * go) continue;      // 못 닿는 자리면 뛰지 않는다 (자리를 잃은 선수)
        st->home = match_world(t, a.x, a.y, 0);
        run_to(t, pi, to, go);
        if (b->decoy == pi) {                                             // 미끼 속공 점프: 누가 뜨고 누가 속는지는 엔진이 정한다
            anim(t, pi, AN_QUICK, go);
            st->jd = maxf(0, go - 0.34f);
            st->jh = JUMP_H * 0.85f * quirk_of(&M.teams[t].roster[pi]).jump;
            int o = 1 - t, f = b->fool;                                   // 속은 블로커: 미끼와 같이 떠서 진짜 공격 때는 내려와 있다
            if (f >= 0 && ps[o][f].on && !ps[o][f].leaving && ps[o][f].jt < 0) {
                PState *fb = &ps[o][f];
                run_to(o, f, v3(side(o) == 0 ? -0.85f : 0.85f, 0, to.z), maxf(go - 0.1f, 0.2f));
                anim(o, f, AN_BLOCK, go + 0.06f);
                fb->jd = maxf(0, go - 0.25f);
                fb->jh = blk_jump(o, f, fb->to);
            }
        }
    }
}

static V3 flight(V3 a, V3 c, float T, float t, float gm);
static float spin_g(const Beat *b);
#define PATH_GAP 0.50f   // 공이 지나는 길과 몸 중심 사이 최소 거리 (어깨 반폭 + 공 반지름)
// 날아가는 공의 길목에 선 선수는 옆으로 비켜 준다: 공이 몸을 뚫고 지나가지 않게 (2026-12-20)
static void clear_path(int i) {
    const Beat *b = &R.beats[i], *nb = i + 1 < R.nbeats ? &R.beats[i + 1] : NULL;
    float hx = b->to.x - ball_from.x, hz = b->to.z - ball_from.z, l2 = hx * hx + hz * hz;
    if (l2 < 1.0f) return;
    for (int t = 0; t < 2; t++)
        for (int pi = 0; pi < MAX_ROSTER; pi++) {
            PState *st = &ps[t][pi];
            if (!st->on || st->leaving || st->jt >= 0 || st->jd > -0.5f || diving_anim(st->an)) continue;
            if (nb && nb->team == t && nb->pi == pi) continue;      // 이 공을 받을 선수
            if (st->an && st->at > -0.05f && st->toucher) continue; // 방금 친 선수
            const bool plan = st->run && (st->pre_on || st->appr);      // 도움닫기를 세운 선수: 때릴 자리는 이 공이 지나간 뒤의 일이다. 지금 가는 곳(물러날 자리)만 본다
            if (plan && !st->pre_on) continue;
            V3 p = plan ? st->pre : st->run ? st->to : st->pos;
            float u = ((p.x - ball_from.x) * hx + (p.z - ball_from.z) * hz) / l2;
            if (u < 0.04f || u > 1.0f) continue;
            float ox = p.x - (ball_from.x + hx * u), oz = p.z - (ball_from.z + hz * u), d2 = ox * ox + oz * oz;
            if (d2 > PATH_GAP * PATH_GAP) continue;
            float when = b->dur * u;
            if (flight(ball_from, b->to, b->dur, when, spin_g(b)).y > 2.1f) continue;   // 머리 위로 지나간다
            float l = sqrtf(l2), nx = -hz / l, nz = hx / l;         // 길에 수직인 방향, 이미 치우친 쪽으로
            float off = ox * nx + oz * nz, go = (off < 0 ? -PATH_GAP : PATH_GAP) - off;
            V3 to = v3(p.x + nx * go, 0, p.z + nz * go);
            if (to.x * p.x < 0 || absf(to.x) < 0.8f) to.x = p.x;
            if (plan) { st->pre = to; continue; }      // 물러날 자리만 옆으로 옮긴다. 예전처럼 새로 보내면 도움닫기가 지워지고 초속 8m 로 돌아서 뛰었다
            // 자리를 고치러 가던 선수의 목표만 길에 걸렸으면 목표만 옆으로 옮긴다: 공이 지나간 뒤에야 길에 닿거나(건너편에서 올 때) 끝까지 길에
            // 들어서지 않으면(같은 쪽에서 올 때) 서두를 까닭이 없다. 예전엔 받는 선수 옆이 목표인 후위 공격수가 3m 를 초속 8m 로 뛰어들었다 (규칙 G5)
            if (st->run && st->an == AN_NONE) {
                float e = ((st->pos.x - ball_from.x) * nx + (st->pos.z - ball_from.z) * nz) * (off < 0 ? -1.0f : 1.0f);      // 길에서 떨어진 거리 (목표 쪽이 +)
                float pu = ((st->pos.x - ball_from.x) * hx + (st->pos.z - ball_from.z) * hz) / l2;
                if (e > PATH_GAP) { st->to = to; continue; }
                // 건너편에서 온다: 가던 길(지금 자리 → 목표)이 공 길에 들어서는 곳과 때를 재서, 그곳을 공이 먼저 지나가면 그대로 걷는다.
                // 전에는 길까지 곧장 가는 거리로만 재서, 받은 선수 바로 옆이 목표인 선수가 3m 밖에서 초속 8m 로 뛰어들었다 (공은 0.1초 만에 그 옆을 떠난다)
                if (e < -PATH_GAP) {
                    float e1 = absf(off), k = (-PATH_GAP - e) / (e1 - e), ui = pu + (u - pu) * k;
                    float dx = p.x - st->pos.x, dz = p.z - st->pos.z;
                    if (k * sqrtf(dx * dx + dz * dz) / maxf(st->spd, st->cs) > b->dur * clampf(ui, 0, 1) + 0.1f) { st->to = to; continue; }
                }
            }
            run_to(t, pi, to, maxf(when * 0.9f, 0.15f));
        }
}

static float pan_of(V3 p) { return clampf((p.x - focus.x) / 9.0f, -0.9f, 0.9f); }
// 공을 건드리는 순간의 소리: 누가 무엇으로 쳤는지는 엔진이 정한 비트 그대로
static void beat_sound(const Beat *b, const Beat *nb) {
    float p = pan_of(ball);
    switch (b->kind) {
    case BK_SERVE: snd(R.serve_style == SV_SPIKE ? SND_SERVE : SND_HIT, R.serve_style == SV_SPIKE ? 1.0f : R.serve_style == SV_JFLOAT ? 0.8f : 0.6f, p); break;
    case BK_PASS: case BK_DIG: snd(b->mv == MV_OVERHAND ? SND_SET : SND_PASS, b->kind == BK_DIG ? 1.0f : 0.8f, p);
#ifdef M3D
        if (b->kind == BK_DIG && b->pi >= 0 && flung(ps[b->team][b->pi].an)) {      // 몸을 날려 받는 순간: 공 둘레에 짧은 표시와 더 또렷한 소리. 바닥에 쓸리는 소리는 엉덩이·가슴이 닿는 때에
            int a = ps[b->team][b->pi].an;
            if (a != AN_PANCAKE) snd(SND_HIT, 0.6f, p);
            impact_at = ball; impact_t = IMPACT_T;
            if (a != AN_DIGSIDE) snd_after(SND_SLIDE, 0.7f, p, (a == AN_DIVEROLL ? 0.15f : a == AN_DIVE ? 0.10f : 0.02f) / maxf(speed, 1));
        }
#endif
        break;
    case BK_SET: snd(SND_SET, 0.9f, p); break;
    case BK_FREE: snd(SND_PASS, 0.6f, p); break;
    case BK_ATTACK:
        if (b->shot == SH_POWER || b->shot == SH_TOOL) snd(SND_SPIKE, b->duel & DUEL_BLK_BEAT ? 1.0f : 0.88f, p);
        else snd(b->shot == SH_ROLL ? SND_HIT : SND_SET, 0.7f, p);
        break;
    case BK_BLOCK: snd(SND_BLOCK, 1.0f, p); break;
    case BK_TOUCH: case BK_DEFLECT: snd(SND_HIT, 0.55f, p); break;
    case BK_LAND: snd(SND_NETBALL, 0.8f, p); break;
    }
#ifdef M3D
    if (nb && nb->mv == MV_RUNBACK)
#else
    if (nb && (nb->mv == MV_DIVE || nb->mv == MV_RUNBACK))
#endif
        snd_after(SND_SLIDE, 0.7f, pan_of(b->to), (b->dur + 0.06f) / maxf(speed, 1));
    if (b->nmoves) snd_after(SND_SLIDE, 0.8f, pan_of(b->moves[0].to), (b->dur + 0.05f) / maxf(speed, 1));
    if (b->kind == BK_SET || b->kind == BK_SERVE) {      // 다들 자리를 잡으려고 뛰는 순간: 신발 끌리는 소리
        static uint8_t k;
        k = (uint8_t)(k * 5 + 3);
        snd_after(k & 4 ? SND_SQUEAK1 : SND_SQUEAK2, 0.35f + (k & 3) * 0.12f, ((k >> 3 & 7) - 3.5f) * 0.2f, 0.10f + (k >> 4 & 3) * 0.09f);
    }
}
// 블로커 n명이 설 자리 (z 오름차순): 공격 지점 앞에 BLK_GAP 간격으로, 코트 끝에서도 서로 겹치지 않게. 공이 지나갈 zc 가 있으면 그 양옆으로 갈라선다
#define BLK_GAP (0.8f * BODY_SCALE)      // 선수를 1.25배로 그리므로 간격도 같이 넓힌다
#define BLK_BACK 0.5f
#define BLK_LO 0.3f
#define BLK_HI 8.7f
static void block_spots(float at, float zc, int n, float *z) {
    int lo = 0;
    for (int k = 0; k < n; k++) { z[k] = at + (k - (n - 1) * 0.5f) * BLK_GAP; if (z[k] < zc) lo = k + 1; }
    if (zc >= 0) {
        while (lo > 0 && zc - PATH_GAP - (lo - 1) * BLK_GAP < BLK_LO) lo--;
        while (lo < n && zc + PATH_GAP + (n - lo - 1) * BLK_GAP > BLK_HI) lo++;
        for (int k = 0; k < n; k++) z[k] = k < lo ? minf(z[k], zc - PATH_GAP - (lo - 1 - k) * BLK_GAP) : maxf(z[k], zc + PATH_GAP + (k - lo) * BLK_GAP);
    }
    for (int k = 0; k < n; k++) z[k] = clampf(z[k], BLK_LO + k * BLK_GAP, BLK_HI - (n - 1 - k) * BLK_GAP);
}
// 미끼에 속아 먼저 뜨는 블로커 f 는 엔진의 블로커 목록(ab->blk)에 없다. 진짜 블로커는 그 사람이 뜰 자리를 모르고 자리를 잡아,
// 급히 붙는 옆 블로커가 속은 사람 몸에 겹쳐 떴다 (규칙 N2). 지금 선 순서대로 한 줄로 세워 BLK_GAP 씩 벌린다:
// 공격 앞을 막는 사람은 그대로 두고 (손이 공에 닿아야 한다) 거기서 바깥쪽으로 속은 사람과 돕는 사람이 비킨다
static void fool_room(int o, int f, const Beat *ab) {
    int ln[4], n = 0, a = 0;
    if (f < 0 || !ps[o][f].on || ps[o][f].an != AN_BLOCK || ps[o][f].at >= 0 || ps[o][f].jt >= 0) return;      // 속아서 뜨지 않았다
    ln[n++] = f;
    for (int k = 0; k < ab->nblk && n < 4 && ab->blk_team == o; k++) {
        const PState *q = &ps[o][ab->blk[k]];
        if (ab->blk[k] != f && q->on && blocking_anim(q->an) && q->at < 0 && q->jt < 0) ln[n++] = ab->blk[k];
    }
    for (int k = 1; k < n; k++) for (int q = k; q > 0 && ps[o][ln[q]].pos.z < ps[o][ln[q - 1]].pos.z; q--) { int w = ln[q]; ln[q] = ln[q - 1]; ln[q - 1] = w; }
    for (int k = 0; k < n; k++) if (ln[k] == f) a = k;
    for (int k = 0; k < n; k++) if (ln[k] != f && ps[o][ln[k]].an == AN_BLOCK) a = k;
    for (int d = 1; d >= -1; d -= 2)      // 막는 사람에서 z 가 큰 쪽으로, 다시 작은 쪽으로
        for (int k = a + d; k >= 0 && k < n; k += d) {
            PState *st = &ps[o][ln[k]];
            float edge = ps[o][ln[a]].to.z;
            bool near = false;
            for (int j = a; j != k; j += d) {
                float z = ps[o][ln[j]].to.z;
                if (absf(st->to.z - z) < BLK_GAP) near = true;
                if ((z - edge) * d > 0) edge = z;
            }
            if (!near) continue;
            run_to(o, ln[k], v3(st->to.x, 0, clampf(edge + d * BLK_GAP, BLK_LO, BLK_HI)), maxf(st->jd, 0.15f));      // 뜨기 전에 도착한다
            st->jh = blk_jump(o, ln[k], st->to);
        }
}
#define CALM_V 2.2f      // 공이 떠 있는 동안 공을 안 다루는 선수가 자리를 고치는 빠르기 (m/s)
#define SERVER_IN_V 4.0f // 서브를 넣은 선수가 끝줄 밖에서 수비 자리로 들어오는 빠르기: 가볍게 뛴다. 걸어서는 상대 공격까지 자리에 못 닿았다 (2026-12-31)
#define HURRY_V 6.0f     // 토스가 올라 수비 자리로 걸음을 재촉할 때의 가장 빠른 속력: 온 힘으로 내닫지 않는다. 0.3초 만에 초속 2.2 → 8.4m 로 튀어 나갔다 (2027-01-01, 규격 N8·N12)
#define SERVER_HURRY_V 5.5f      // 서브를 넣고 들어오던 선수가 토스에 재촉할 때 (초속 4 → 8m 로 바뀌었다)
#define UP_SLOW_V 4.0f   // 몸을 날려 받고 방금 일어선 선수(UP_SLOW_T 초 안)가 낼 수 있는 속력. 다음에 공을 다룰 선수는 뺀다 (규격 G5)
#define UP_SLOW_T 1.0f
// i 번째 비트가 시작될 때 공을 안 다루는 선수 한 명의 자리 잡기: 다음에 공을 가진 팀은 공격 대형, 상대는 수비 대형으로
static void settle(int i, int t, int pi) {
    const Beat *b = &R.beats[i], *nb = &R.beats[i + 1];
    const int own = (nb->kind == BK_BLOCK || nb->pi < 0) ? -1 : nb->team;
    const bool up = b->kind == BK_PASS || b->kind == BK_DIG || b->kind == BK_FREE;      // 받은 공이 높이 떠 있는 동안: 공을 다룰 선수만 뛰고 나머지는 걷는다 (규칙 G5)
    const bool sv = t == R.serving && pi == R.server && i <= 2 && R.beats[0].kind == BK_SERVE;      // 서브를 넣고 들어오는 선수
    const float hurry = sv ? SERVER_HURRY_V : HURRY_V;
    PState *st = &ps[t][pi];
    if (!st->on || st->leaving || st->an != AN_NONE || st->jt >= 0) return;
    if (b->kind == BK_SERVE && t != b->team) return;   // 서브가 날아가는 동안 받는 팀은 리시브 대형 그대로
    if (t == nb->team && pi == nb->pi) return;
    // 두 박자 뒤에 칠 선수는 미리 준비하게 둔다 — 단 공격·토스할 선수만. 수비 팀의 디그 담당은 먼저 전술 자리에 선 뒤
    // 공격 순간에 공으로 뛴다 (예전엔 디그 담당도 빠져서 전술 자리에 안 서고 엉뚱한 곳에서 뛰어갔다)
    if (i + 2 < R.nbeats && t == R.beats[i + 2].team && pi == R.beats[i + 2].pi &&
        (R.beats[i + 2].kind == BK_ATTACK || R.beats[i + 2].kind == BK_SET)) return;
    V2 r = role_spot(t, pi, t == own, b);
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
    float far2 = dx * dx + dz * dz;
    if (far2 < (b->kind == BK_SET && t != own ? 0.25f : 0.81f)) { if (!st->run) return; to = st->pos; far2 = 0; }      // 이미 그 근처다: 자잘하게 고쳐 서지 않는다
    // 공이 한 번 움직일 때마다 가던 길을 되돌아 뛰지 않는다 (2026-12-29 사용자 "부산스런 움직임"): 목표가 거의 같으면 가던 대로, 새 자리가 등 뒤로 가까우면 그 자리에 선다
    if (st->run && far2 > 0) {
        float cx = to.x - st->to.x, cz = to.z - st->to.z;
        if (cx * cx + cz * cz < 0.49f) {
            if (up || (sv && i <= 1)) st->spd = minf(st->spd, sv && i <= 1 ? SERVER_IN_V : CALM_V);
            // 토스가 올랐다: 받은 공이 떠 있을 때 걷던 걸음(CALM_V) 그대로면 공격이 올 때까지 수비 자리에 못 닿는다. 가던 길은 그대로 두고 걸음만 남은 시간에 맞춘다
            else if (b->kind == BK_SET && t != own) st->spd = clampf(sqrtf(far2) / (maxf(b->dur, 0.3f) * 0.72f), st->spd, maxf(st->spd, hurry));      // 재촉해도 HURRY_V 까지
            return;
        }
        if (far2 < 1.7f && dx * st->vx + dz * st->vz < 0 && !(b->kind == BK_SET && t != own)) { to = st->pos; far2 = 0; }      // 토스가 오른 수비 팀은 뺀다: 공격이 맞을 자리라 등 뒤라도 간다 (앞으로 기운 블록 뒤 수비가 1.6~1.9m 뒤에 서 있었다, 규칙 N8)
    }
    if (far2 == 0) { st->home = v3(st->pos.x, 0, st->pos.z); st->run = false; return; }
    st->home = to;   // 도착 뒤에도 그 자리에 머문다 (로테이션 자리로 돌아가지 않게)
    run_to(t, pi, to, b->kind == BK_SET && t != own ? maxf(b->dur, 0.3f) : maxf(b->dur * 1.4f, 0.6f));   // 공격이 오기 전에 자리를 잡는다
    st->spd = clampf(sqrtf(far2) / ((b->kind == BK_SET && t != own ? maxf(b->dur, 0.3f) : maxf(b->dur * 1.4f, 0.6f)) * 0.72f), 1.3f, st->spd);      // 가까운 자리는 튀어 나가지 않고 걸어서
    st->spd = minf(st->spd, hurry);      // 자리를 고치는 걸음은 서둘러도 HURRY_V 까지: 수비 자리로 가는 선수도, 받고 나서 공격 대형으로 가는 선수도 (규격 N12)
    if (sv && i <= 1) st->spd = minf(st->spd, SERVER_IN_V);      // 서브를 넣고 들어오는 선수는 자리를 고치는 것이 아니다
    else if (up) { st->spd = minf(st->spd, CALM_V); st->later = (pi * 3 + t * 5 + i) % 4 * 0.07f; }
    st->hold = 0.2f;
}
static void start_beat(int i) {
    Beat *b = &R.beats[i];
    beat_clock[i] = replay_clock;
    bt = 0;
    if (b->has_from) ball = b->from;
    ball_from = ball;
    beat_sound(b, i + 1 < R.nbeats ? &R.beats[i + 1] : NULL);
    vo_beat(&M, &R, i, speed);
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
            if (nb->kind == BK_SET) fc = an == AN_BACKSET || JBACK(an) ? 0 : facing_to(nb->team, b->to, nb->to);
#ifdef M3D_VERT
            // 백토스는 공이 갈 곳을 등진다
            if (nb->kind == BK_SET && (an == AN_BACKSET || JBACK(an))) { fc = (facing_to(nb->team, b->to, nb->to) + 4) & 7; fc = fc == 3 ? 2 : fc == 5 ? 6 : fc == 4 ? 0 : fc; }
#endif
            else if (nb->kind == BK_PASS || nb->kind == BK_DIG || nb->kind == BK_FREE)
                fc=RUNBACK(an)?4:diving_anim(an)?dive_dir(nb->face,nb->team,np->pos,b->to):facing_to(nb->team, b->to, ball_from);
            if ((fc == 3 || fc == 4 || fc == 5) && (an == AN_SET || JSET(an) || SETFAST(an))) fc = fc == 5 ? 6 : 2;   // 뒤를 보는 토스 그림이 생기기 전엔 옆으로
            float yaw = 0;
#ifdef M3D
            if (diving_anim(an) || an == AN_DIGSIDE) {
                fc = dive_dir(0, nb->team, np->pos, b->to); yaw = aim_yaw(np->pos, b->to, 1.4f);
                if (diving_anim(an) && !dive_fits(np->pos, stand_for_f(nb->team, nb->pi, b->to, an, fc, yaw), b->dur)) an = AN_DIGSIDE;
                V3 l = stand_for_f(nb->team, nb->pi, b->to, an, fc, yaw);
                float lx = l.x - np->pos.x, lz = l.z - np->pos.z;
                if (lx * (b->to.x - np->pos.x) + lz * (b->to.z - np->pos.z) <= 0 || (an == AN_DIGSIDE && lunge_near(np, l))) {      // 팔 길이 안: 뒤로 물러나며 날지 않고 낮게 받는다. 달려 들 거리가 없어도 마찬가지 (규격 M8)
                    an = AN_DIGLOW; fc = facing_to(nb->team, b->to, ball_from); yaw = 0;
                }
            }
            if (diving_anim(an) || an == AN_DIGSIDE) {}
            else if (receiving_anim(an) && !RUNBACK(an)) {      // 공이 오는 쪽으로 몸을 튼다 (좌우는 네트 쪽이 기본, 뒤에서 오는 공만 돌아선다)
                fc = fc >= 3 && fc <= 5 ? 4 : 0;
                yaw = aim_yaw(b->to, ball_from, 0.9f);
            } else if (an == AN_SPIKE || an == AN_QUICK || an == AN_BACKATK) yaw = aim_yaw(b->to, nb->to, 0.9f) * 0.6f;   // 때리는 코스 쪽
#endif
            // 최고 속력으로도 접촉 시각까지 못 닿는 자리면 공이 가는 자리(타점·디그 지점)를 선수 쪽으로 당긴다
            // (세터는 공격수가 닿는 곳으로 올린다. 2026-11-26: 접촉 3%에서 마지막 순간 10~17m/s 로 미끄러졌다)
            for (int again = 0; again < 2 && (nb->kind == BK_ATTACK || nb->kind == BK_DIG || nb->kind == BK_PASS || nb->kind == BK_SET); again++) {
                V3 sf = stand_for_f(nb->team, nb->pi, b->to, an, fc, yaw);
                float qr = quirk_of(&M.teams[nb->team].roster[nb->pi]).run;
                float ex = sf.x - np->pos.x, ez = sf.z - np->pos.z, ed = sqrtf(ex * ex + ez * ez);
                float reach = maxf(0.3f, qr * 0.9f * maxf(0, b->dur - (blocking_anim(np->an) ? (np->jt >= 0 ? JUMP_DUR - np->jt : 0) + maxf(np->back_t, 0) : 0)) - qr * qr / (2.0f * ACCEL));   // 서 있다 출발해 가속하는 시간을 뺀 거리. 동료를 비켜 도는 만큼 1할 여유
                if (ed > reach) { float k = (ed - reach) / ed; b->to.x -= ex * k; b->to.z -= ez * k; }
                // 당기고 나니 몸을 날릴 거리가 아니면 옆으로 뻗어 받고, 그 자세로 닿는 자리를 다시 잰다 (rules-check M1)
                if (!diving_anim(an) || dive_fits(np->pos, stand_for_f(nb->team, nb->pi, b->to, an, fc, yaw), b->dur)) break;
#ifdef M3D
                an = AN_DIGSIDE;
#else
                break;
#endif
            }
#ifdef M3D
            if (an == AN_DIGSIDE) {      // 당기고 나니 달려 들 거리가 없다: 낮게 받는다
                if (lunge_near(np, stand_for_f(nb->team, nb->pi, b->to, an, fc, yaw))) { an = AN_DIGLOW; fc = facing_to(nb->team, b->to, ball_from); fc = fc >= 3 && fc <= 5 ? 4 : 0; yaw = aim_yaw(b->to, ball_from, 0.9f); }
            }
#endif
            const bool was_pre = np->pre_on, was_appr = np->appr; const V3 pre0 = np->pre, to0 = np->to; const float spd0 = np->spd;
            run_to(nb->team, nb->pi, stand_for_f(nb->team, nb->pi, b->to, an, fc, yaw), maxf(b->dur - arrive_lead(an), 0.15f));
            const Player *npl = &M.teams[nb->team].roster[nb->pi];
            float jump = 0;
            if (nb->kind == BK_ATTACK && b->to.y > 2.0f) { np->jd = maxf(0, b->dur - 0.34f); jump = np->jh = jump_for(nb->team, an, npl, fc, yaw, b->to.y, b->to.z); }
            if (JSET(an) || JBACK(an) || an == AN_DUMP_TIP || an == AN_DUMP_PUSH) { np->jd = maxf(0, b->dur - 0.3f); jump = np->jh = jump_for(nb->team, an, npl, fc, yaw, b->to.y, b->to.z); }
            // 화면의 공은 실제 손 높이로 들어온다 (점프 높이 한계·자세마다 다른 손 높이 보정)
            float cdx;
            const SprFrame *cf = touch_fr(nb->team, npl, an, fc, yaw, &cdx, NULL);
            if (jump > 0) jump *= jump_curve(0.34f / JUMP_DUR);
            b->to = hand_world(npl, np->to, jump, cf, cdx);
            if (b->to.y < 2.24f) {      // 네트 아래에서 받는 손이 상대 코트로 넘어가면 그만큼 물러선다 (거기서 네트를 넘기려고 공이 38m 까지 솟았다)
                float sgn = side(nb->team) == 0 ? -1.0f : 1.0f, over = 0.15f - b->to.x * sgn;
                if (over > 0) { np->to.x += sgn * over; b->to = hand_world(npl, np->to, jump, cf, cdx); }
            }
            anim(nb->team, nb->pi, an, b->dur);
            np->facing = fc; np->yaw = yaw;
            np->toucher = true;
            // 뛰어서 때린다: 곧장 달려가 서서 기다리지 않고, 뜨는 순간에 닿게 때를 맞춰 달려 들어온다 (규격 N11). 물러나던 선수는 물러나던 자리로 마저 가고,
            // 빠른 토스라 이미 달려 들어오던 선수는 그대로 온다. 그 밖에는 지금 선 자리가 도움닫기 시작 자리다
            if (nb->kind == BK_ATTACK && np->jd > 0) {
                if (was_appr) np->appr = true;
                else { np->pre_on = true; np->pre = was_pre ? v3(pre0.x + np->to.x - to0.x, 0, pre0.z + np->to.z - to0.z) : v3(np->pos.x, 0, np->pos.z); if (was_pre) np->spd = spd0; }
            }
        }
        // 두 번 앞을 읽는다: 다다음에 공을 만질 선수는 지금부터 그 자리로 움직이기 시작한다 (순간이동처럼 달리지 않게)
        if (i + 2 < R.nbeats) {
            Beat *n2 = &R.beats[i + 2];
            // 방금 공을 받은 선수가 곧 때린다: 받은 자세에서 일어서는 대로 도움닫기에 들어간다. 예전엔 토스가 뜰 때까지 받은 자리에 서 있다가
            // 토스 시간만으로는 못 닿아, 공격 지점이 선수 쪽으로 몇 m 끌려오고 공격선 뒤에서 떠서 때렸다
            bool again = n2->pi >= 0 && n2->kind == BK_ATTACK && nb->kind == BK_SET && n2->team == b->team && n2->pi == b->pi && ps[n2->team][n2->pi].jt < 0;
            if (n2->pi >= 0 && n2->kind != BK_BLOCK && n2->kind != BK_TOUCH && ps[n2->team][n2->pi].on && !ps[n2->team][n2->pi].leaving &&
                (ps[n2->team][n2->pi].an == AN_NONE || again) && !(n2->team == nb->team && n2->pi == nb->pi) && (again || !(n2->team == b->team && n2->pi == b->pi))) {
                int an2 = n2->kind == BK_ATTACK ? AN_SPIKE : (n2->kind == BK_SET ? AN_SET : AN_DIG);
                V3 early = stand_for(n2->team, n2->pi, nb->to, an2);
#ifdef M3D
                // 몸을 날려 받을 공은 미리 붙지 않는다: 날아갈 거리(2.3m)를 남기고 다가간다
                if (n2->mv == MV_DIVE) {
                    V3 at = ps[n2->team][n2->pi].pos; float ex = nb->to.x - at.x, ez = nb->to.z - at.z, ed = sqrtf(ex * ex + ez * ez), k = ed > 2.3f ? (ed - 2.3f) / ed : 0;
                    early = v3(at.x + ex * k, 0, at.z + ez * k);
                }
#endif
                // 뛰어서 때릴 선수는 때릴 자리가 아니라 도움닫기 시작 자리로 간다 (이미 물러나는 중이면 그대로 둔다)
                PState *q2 = &ps[n2->team][n2->pi];
                if (n2->kind == BK_ATTACK && nb->kind == BK_SET && nb->to.y > 2.0f) { if (!q2->pre_on && !q2->appr) appr_plan(i + 2, maxf(b->dur + nb->dur, 0.15f), again ? rise_in(q2) : 0); }
                else run_to(n2->team, n2->pi, early, maxf(b->dur + nb->dur - (again ? rise_in(q2) : 0), 0.15f));
            }
        }
        if (nb->kind == BK_ATTACK && nb->blk_team >= 0) {
            // 블로킹에 안 걸리는 공격이면 공이 지나갈 자리를 비운다 (예전엔 공이 블로커 몸을 뚫고 지나갔다)
            int bt_ = nb->blk_team, af = i + 2 < R.nbeats ? R.beats[i + 2].kind : BK_LAND;
            float bx = side(bt_) == 0 ? -0.85f : 0.85f, zc = -9, spot[3];   // 블로킹 점프 자리: 손만 네트 위로 (0.6m 는 커진 그림이 네트에 달라붙어 보였다, 2026-12-06)
            if (af != BK_BLOCK && af != BK_TOUCH && absf(nb->to.x - b->to.x) > 0.3f) zc = b->to.z + (nb->to.z - b->to.z) * clampf((bx - b->to.x) / (nb->to.x - b->to.x), 0, 1);
            int who[3], nw = 0;
            for (int k = 0; k < nb->nblk && nw < 3; k++) if (ps[bt_][nb->blk[k]].on) who[nw++] = nb->blk[k];
            // 지금 서 있는 순서대로 자리를 나눈다: 번호 순서로 나누면 둘이 엇갈려 서로의 몸을 지나갔다 (2026-12-26 사용자)
            for (int k = 1; k < nw; k++) for (int q = k; q > 0 && ps[bt_][who[q]].pos.z < ps[bt_][who[q - 1]].pos.z; q--) { int w = who[q]; who[q] = who[q - 1]; who[q - 1] = w; }
            block_spots(b->to.z, zc, nw, spot);
            // 옆에서 보는 카메라라 나란히 서면 한 몸으로 포개져 보인다: 공을 막는 사람(없으면 공에 가까운 사람)만 네트에 붙고 나머지는 한 어깨 뒤에 선다
            int lead = 0;
            for (int k = 1; k < nw; k++) if (absf(spot[k] - b->to.z) < absf(spot[lead] - b->to.z)) lead = k;
            if (af == BK_BLOCK || af == BK_TOUCH) for (int k = 0; k < nw; k++) if (R.beats[i + 2].team == bt_ && R.beats[i + 2].pi == who[k]) lead = k;
            for (int k = 0; k < nw; k++) {
                int bp_ = who[k];
                float bz = spot[k];
                V3 bt3 = v3(bx + (bx < 0 ? -1.0f : 1.0f) * BLK_BACK * absf((float)(k - lead)), 0, bz), bf = ps[bt_][bp_].pos;
                bool hits = k == lead && (af == BK_BLOCK || af == BK_TOUCH);
                if (!hits) {      // 뛰어서 못 닿는 자리면 닿는 데까지만 가서 뜬다 (마지막 0.4초에 초속 14m 로 끌려가던 것)
                    float ex = bt3.x - bf.x, ez = bt3.z - bf.z, ed = sqrtf(ex * ex + ez * ez), can = maxf(0.3f, 7.0f * (b->dur - 0.22f) - 0.8f);
                    if (ed > can) { bt3.x = bf.x + ex * can / ed; bt3.z = bf.z + ez * can / ed; }
                }
                run_to(bt_, bp_, bt3, maxf(b->dur - 0.25f, 0.15f));      // 뜨기 전에 도착한다
                float late = k == lead ? 0 : 0.04f + 0.03f * absf((float)(k - lead));      // 돕는 사람은 막는 사람을 보고 조금 늦게 뜬다
                ps[bt_][bp_].jd = maxf(0, b->dur - 0.22f + late);
                ps[bt_][bp_].jh = blk_jump(bt_, bp_, ps[bt_][bp_].to);
                anim(bt_, bp_, k == lead ? AN_BLOCK : spot[k] < spot[lead] ? AN_SOFTBLOCK : AN_HELPBLOCK, b->dur + 0.09f + late);      // z 가 작은 쪽이 카메라 쪽
            }
        }
    }
    for (int k = 0; k < b->nmoves; k++)
        if (ps[b->moves[k].team][b->moves[k].pi].on) {
            float r = randf();
            int mt=b->moves[k].team,mp=b->moves[k].pi;
            int dv = r < 0.25f ? AN_PANCAKE : (r < 0.55f ? AN_DIVEROLL : AN_DIVE);
#ifdef M3D
            if (dv == AN_DIVEROLL && !roll_ok(mt, mp, ps[mt][mp].pos, dive_stand(mt, mp, ps[mt][mp].pos, b->moves[k].to, dv))) dv = AN_DIVE;
#endif
            uint8_t fc=dive_dir(b->moves[k].face,mt,ps[mt][mp].pos,b->moves[k].to);
            float dy_=aim_yaw(ps[mt][mp].pos,b->moves[k].to,1.4f);
            V3 land=stand_for_f(mt,mp,b->moves[k].to,dv,fc,dy_), at=ps[mt][mp].pos, aim=b->moves[k].to;
            if((land.x-at.x)*(aim.x-at.x)+(land.z-at.z)*(aim.z-at.z)<0) land=at;   // 팔 길이 안의 공: 물러나지 않고 그 자리에서 뻗는다
            if (!dive_fits(at, land, b->dur)) {
                dv = AN_DIGSIDE; land = stand_for_f(mt, mp, aim, dv, fc, dy_);
                if ((land.x - at.x) * (aim.x - at.x) + (land.z - at.z) * (aim.z - at.z) < 0) land = at;
            }
            run_to(mt,mp,land,b->dur*1.3f);
            anim(b->moves[k].team, b->moves[k].pi, dv, b->dur);   // 못 받는 공에 몸을 날린다
            ps[mt][mp].facing=fc; ps[mt][mp].yaw=dy_;
        }
    // 나머지 선수: 다음에 공을 가진 팀은 공격 대형, 상대는 수비 대형으로 (서 있지 않고 계속 자리를 잡는다)
    if (i + 1 < R.nbeats && b->kind != BK_ATTACK)
        for (int t = 0; t < 2; t++) for (int pos = 1; pos <= 6; pos++) settle(i, t, R.lineup[t][pos]);
    if (b->kind == BK_SET && i + 1 < R.nbeats && R.beats[i + 1].kind == BK_ATTACK && R.beats[i + 1].team == b->team) { decoys(b, &R.beats[i + 1]); fool_room(1 - b->team, b->fool, &R.beats[i + 1]); }
    clear_path(i);
    for (int t = 0; t < 2; t++) for (int pi = 0; pi < MAX_ROSTER; pi++) if (ps[t][pi].on && diving_anim(ps[t][pi].an) && ps[t][pi].at < 0) dive_aim(t, pi);
    if (b->txt[0]) caption_set(b->txt, b->team);
    if (b->kind == BK_ATTACK && b->shot == SH_POWER && b->akind != AK_DUMP) {
        shake_amt = 1.2f;
    }
    if (b->kind == BK_BLOCK) shake_amt = 1.0f;   // 집중선·히트스톱 같은 만화 효과는 컷신에서만
    if (b->hl && cut_on && hl_ok(b)) { since_hl = 0; cut_queued = true; cut_w_kind = b->hl; cut_w_team = b->team; cut_w_pi = b->pi; }
}

#ifdef SPIKE_NET
static void gate(bool teleport);
#endif
// 작전타임: 그 팀이 벤치 앞에 둥글게 모인다
static void huddle(int t) {
    for (int pi = 0, i = 0; pi < MAX_ROSTER; pi++) {
        if (!ps[t][pi].on) continue;
        float ang = i++ * 6.2831853f / 7.0f;
        ps[t][pi].home = v3((side(t) == 0 ? -6.0f : 6.0f) + cosf(ang) * 0.9f, 0, -2.6f + sinf(ang) * 0.6f);
        ps[t][pi].run = false;
        ps[t][pi].an = AN_NONE;
    }
}
static void to_decide(void) {
    snd(SND_CARD, 0.8f, 0);
    phase = PH_DECIDE; phase_t = 0;
#ifdef SPIKE_NET
    net_t = 0;
#endif
    int h = view_me;
    if (decision.timeout) {
        huddle(h);
#ifdef SPIKE_NET
        view_tmo[h]++;
        if (net_on()) { snd(SND_BUZZER, 0.7f, 0); vo_say(VO_C_TIMEOUT); vo_say(VO_A_TIMEOUT); }
#endif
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
    match_apply_order(&M, view_me, c);
    char buf[100];
    snprintf(buf, sizeof(buf), " ▶ 지시 · %s", c->title);
    ui_log(buf);
    snprintf(buf, sizeof(buf), "지시 · %s", c->title);
    caption_set(buf, view_me);
    caption_gold = true;
    nbanner = 0;
    decision_has = false;
    ui_hide_decision();
#ifdef SPIKE_NET
    if (net_on()) { net_card(&M, k); gate(false); return; }
#endif
    if (!rally_ahead()) { decided = true; return; }      // DS: 계산이 끝나면 view_update 가 시작한다
    prepare_rally(false);
    phase = PH_SETUP; phase_t = 0; toss_t = -1;
}

static void to_timeout(void) {
    snd(SND_BUZZER, 0.7f, 0);
    vo_say(VO_C_TIMEOUT); vo_say(VO_A_TIMEOUT);
    phase = PH_TIMEOUT; phase_t = 0;
    int t = timeout_team;
    huddle(t);
    nbanner = 2;
    snprintf(banner[0], 72, "작전 타임");
    if (timeout_say[0]) snprintf(banner[1], 72, "%s", timeout_say);      // 무엇을 노리는지 알려 줘야 받아칠 수 있다
    else snprintf(banner[1], 72, "%s · %s 감독", M.teams[t].name, M.teams[t].coach.name);
    timeout_say[0] = 0;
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

// 득점 뒤 반응 (규칙 A1~A3). 같은 자세는 한 화면에 둘까지: 코트의 여섯 명에게 0~5 번을 하나씩 주고, 번호가 자세와 시작하는 때를 정한다.
// 엔진과 같이 쓰는 난수(randf)는 부르지 않는다: 화면 연출이 경기 전개를 바꾸지 않게
static int after_w;
static uint8_t after_rank[2][MAX_ROSTER], after_mate[MAX_ROSTER];      // after_mate: 손을 마주칠 짝 (자기 번호면 없음)
static bool after_ring;      // 이번에는 어깨 겯고 모이기 (아니면 둘씩 두 손 하이파이브)
#define AFTER_GO 1.20f       // 이긴 팀이 모이기 시작하는 때 (초)
#define AFTER_LIE 1.70f      // 몸을 날렸지만 못 받은 선수가 엎드려 있는 때까지
#define CHEER_LAND 0.95f     // 뛰는 환호가 두 발을 디딘 때
static bool after_sad(int an) { return an == AN_SAD || an == AN_SAD2 || an == AN_SAD3 || an == AN_SAD4; }
static bool after_cheer(int an) { return an == AN_CHEER || an == AN_CHEER2 || an == AN_CHEER3; }
static bool after_body(int an) { return after_sad(an) || after_cheer(an) || an == AN_HUDDLE || an == AN_HIFIVE || an == AN_HIGH2; }      // 그 자리에서 끝까지 하는 동작
static bool after_lies(int t, const PState *st) { return phase == PH_AFTER && t != after_w && phase_t < AFTER_LIE && (st->an == AN_DIVE || st->an == AN_PANCAKE) && st->at >= 0.31f; }
static void after_deal(void) {
    int no = M.score[0] + M.score[1];
    after_ring = (no & 1) || pending.set_end;
    for (int t = 0; t < 2; t++) {
        int n = 0, who[MAX_ROSTER];
        for (int pi = 0; pi < MAX_ROSTER; pi++) if (ps[t][pi].on && !ps[t][pi].leaving) who[n++] = pi;
        for (int k = 0; k < n; k++) after_rank[t][who[k]] = (k * 5 + no) % (n % 5 ? n : n + 1);
        if (t == after_w) continue;
        int calm = 0;      // 가장 침착한 선수는 실망을 드러내지 않고 자리로 돌아간다 (맨 끝 번호)
        for (int k = 1; k < n; k++) if (M.teams[t].roster[who[k]].a[A_COMPOSURE] > M.teams[t].roster[who[calm]].a[A_COMPOSURE]) calm = k;
        for (int k = 0; k < n; k++) if (after_rank[t][who[k]] == 5) { after_rank[t][who[k]] = after_rank[t][who[calm]]; after_rank[t][who[calm]] = 5; break; }
    }
}
// 공을 다루던 동작·점프가 끝난 선수부터 반응한다
static void after_react(void) {
    static const uint8_t SAD[5] = {AN_SAD, AN_SAD2, AN_SAD3, AN_SAD4, AN_SAD}, CHEER[3] = {AN_CHEER, AN_CHEER2, AN_CHEER3};
    for (int t = 0; t < 2; t++)
        for (int pi = 0; pi < MAX_ROSTER; pi++) {
            PState *st = &ps[t][pi];
            if (!st->on || st->leaving || st->react || st->an != AN_NONE || st->jt >= 0 || st->jd > -0.5f) continue;
            st->react = 1;
            int k = after_rank[t][pi];
            if (phase_t > (t == after_w ? 0.9f : 1.4f)) continue;      // 늦게 끝난 선수는 바로 다음 자리로
            float wait = maxf(0, 0.05f + k * (t == after_w ? 0.07f : 0.17f) - phase_t);
            if (t == after_w) {
                int an = CHEER[k % 3];
                Quirk qk = quirk_of(&M.teams[t].roster[pi]);
                anim(t, pi, an, wait);
                if (an != AN_CHEER2) { st->jd = wait + 0.24f; st->jh = (0.22f + 0.28f * qk.cheer_jump) * qk.jump; }      // 자세가 0.24초에 바닥을 찬다 (tools/blender/after.py)
            } else if (k < 5) anim(t, pi, SAD[k], wait);
            else continue;
            st->yaw = ((pi * 5 + k * 3) % 7 - 3) * 0.13f;      // 모두 네트를 똑바로 보지 않게 조금씩 다른 쪽
        }
}
// 이긴 팀이 가운데로 모인다: 각자 지금 있는 방향 쪽 둘레 자리로 (서로 가로지르지 않게)
static void after_gather(void) {
    int t = after_w, n = 0; float cx = 0, cz = 0;
    for (int pi = 0; pi < MAX_ROSTER; pi++) { after_mate[pi] = pi; if (ps[t][pi].on && !ps[t][pi].leaving) { cx += ps[t][pi].ap.x; cz += ps[t][pi].ap.z; n++; } }
    if (n < 2) return;
    cx /= n; cz /= n;
    float sx = side(t) == 0 ? -1.0f : 1.0f;
    cx = sx * clampf(cx * sx, 2.4f, 6.5f); cz = clampf(cz, after_ring ? 2.0f : 2.8f, after_ring ? 7.0f : 6.2f);   // 네트·코트 끝에서 떨어진 곳
    // 지금 있는 방향 순서대로 둘레를 고르게 나눠 선다: 방향만 따르면 같은 쪽에 있던 둘이 한자리에 포개졌다. 짝을 지을 때는 앞뒤(z) 순서로
    int who[MAX_ROSTER], m = 0; float an[MAX_ROSTER], off = 0;
    for (int pi = 0; pi < MAX_ROSTER; pi++) {
        const PState *st = &ps[t][pi];
        if (!st->on || st->leaving) continue;
        float g = after_ring ? atan2f(st->ap.z - cz, st->ap.x - cx) : st->ap.z; int q = m++;
        while (q > 0 && an[q - 1] > g) { an[q] = an[q - 1]; who[q] = who[q - 1]; q--; }
        an[q] = g; who[q] = pi;
    }
    if (after_ring) {
        float rr = 0.45f / sinf(3.14159f / maxi(m, 3));      // 옆 사람과 0.9m: 어깨에 손이 닿는 거리
        for (int k = 0; k < m; k++) off += an[k] - k * 6.28318f / m;
        off /= m;
        for (int k = 0; k < m; k++) { float g = off + k * 6.28318f / m; ps[t][who[k]].ap = v3(cx + cosf(g) * rr, 0, cz + sinf(g) * rr); }
        return;
    }
    for (int k = 0; k + 1 < m; k += 2) {
        int a = who[k], b = who[k + 1];
        if (ps[t][a].ap.x > ps[t][b].ap.x) { a = who[k + 1]; b = who[k]; }
        float mx = cx + clampf((ps[t][a].ap.x + ps[t][b].ap.x) * 0.5f - cx, -1.0f, 1.0f), mz = cz + (k / 2 - (m / 2 - 1) * 0.5f) * 1.7f;
        ps[t][a].ap = v3(mx - 0.565f, 0, mz); ps[t][b].ap = v3(mx + 0.565f, 0, mz);      // 두 손바닥이 닿는 거리 1.13m
        after_mate[a] = b; after_mate[b] = a;
    }
}
static bool after_there(int t, int pi) {
    const PState *st = &ps[t][pi]; float dx = st->ap.x - st->pos.x, dz = st->ap.z - st->pos.z;
    return st->react == 1 && st->an == AN_NONE && dx * dx + dz * dz < 0.01f;
}
// 다 온 선수: 어깨를 겯거나, 짝도 다 왔으면 같은 순간에 손을 마주친다
static void after_meet(void) {
    int t = after_w;
    for (int pi = 0; pi < MAX_ROSTER; pi++) {
        PState *st = &ps[t][pi];
        if (!st->on || st->leaving || !after_there(t, pi)) continue;
        if (after_ring) {
            V3 c = v3(0, 0, 0); int n = 0;
            for (int o = 0; o < MAX_ROSTER; o++) if (ps[t][o].on && !ps[t][o].leaving) { c.x += ps[t][o].ap.x; c.z += ps[t][o].ap.z; n++; }
            c.x /= n; c.z /= n;
            st->react = 2; anim(t, pi, AN_HUDDLE, 0);
            st->facing = dive_facing(t, st->pos, c); st->yaw = aim_yaw(st->pos, c, 1.55f);
        } else if (after_mate[pi] != pi && after_there(t, after_mate[pi])) {
            int o = after_mate[pi];
            st->react = ps[t][o].react = 2;
            anim(t, pi, AN_HIGH2, 0.35f); anim(t, o, AN_HIGH2, 0.35f);
            st->facing = dive_facing(t, st->pos, ps[t][o].pos); ps[t][o].facing = dive_facing(t, ps[t][o].pos, st->pos);
        }
    }
}

// 이 랠리의 점수를 만든 플레이: 득점한 팀의 마지막 공격·블로킹·서브. 그 뒤로 상대가 공을 제대로 이어 갔다면(토스·공격) 상대 범실이라 -1
static int point_beat(int w) {
    for (int i = R.nbeats - 1; i >= 0; i--) {
        const Beat *b = &R.beats[i];
        if (b->team == w) return b->pi >= 0 && b->pi < MAX_ROSTER && (b->kind == BK_ATTACK || b->kind == BK_BLOCK || b->kind == BK_SERVE) ? i : -1;
        if (b->kind == BK_SET || b->kind == BK_ATTACK || b->kind == BK_FREE || b->kind == BK_SERVE) return -1;
    }
    return -1;
}

#if defined(M3D) && !defined(SPIKE_HOST)
static void hero_load(void) { const Player *p = &M.teams[replay_team].roster[replay_player]; r3_hero_load(replay_team * 12 + replay_player, look_of(p).hair, r3_kit(M.teams[replay_team].short_name)); }
#endif
static void finish_rally(float dt) {
    after_ball_pos = ball; after_ball_pos.y = maxf(0, ball.y);
    after_ball_vel = ball_vraw;
    int w = R.winner;
    replay_queued = false;
    // 컷신도 점수를 딴 쪽의 장면만: 잘 걷어 올렸지만 결국 진 랠리를 하이라이트로 보여 주지 않는다
    if (cut_queued && cut_w_team != w) { cut_queued = false; since_hl = 99; }
    bool again = replay_points++ % 4 == 0;
#ifdef SPIKE_HOST
    if (getenv("SPIKE_REPLAY")) { again = true; cut_queued = false; }      // 시험: 랠리마다 하이라이트
#endif
    if (cut_on && !cut_queued && replay_frames && replay_count >= 24 && again) {
        int h = point_beat(w);
        replay_team = -1; replay_player = -1;
        if (h >= 0) { replay_team = R.beats[h].team; replay_player = R.beats[h].pi; replay_kind = R.beats[h].kind; replay_hit = beat_clock[h]; }
        else replay_points--;      // 상대 범실로 얻은 점수: 보여 줄 장면이 없다. 다음 점수로 미룬다
        replay_record(dt);   // 공이 실제로 도착한 마지막 장면까지 남긴다
        replay_queued = h >= 0 && replay_hit > replay_clock - (REPLAY_N - 8) / 60.0f;
#if defined(M3D) && !defined(SPIKE_HOST)
        if (replay_queued) task_start(hero_load);      // 다시보기 주인공: 득점 장면 4초 동안 남는 시간에 읽어 둔다
#endif
    }
    spare = R;   // 다음 랠리를 미리 계산해도 로그는 이 랠리로
    pending = match_apply_point(&M, w);
    ui_sync();
    pending_has = true;
    after_w = w; after_deal();
    for (int t = 0; t < 2; t++)   // 공이 닿는 순간 모두 그 자리에 멈춘다 (다음 대형으로 곧장 걸어가지 않게)
        for (int pi = 0; pi < MAX_ROSTER; pi++) { ps[t][pi].ap = v3(ps[t][pi].pos.x, 0, ps[t][pi].pos.z); ps[t][pi].react = 0; ps[t][pi].run = false; }
    cheer = 1;
    snd_after(M.finished || pending.set_end ? SND_WHISTLE2 : SND_WHISTLE, 0.8f, 0, 0.12f);
    {   // 우리 팀이 딴 점수에 더 크게 환호한다. 내준 점수는 탄식
        bool us = w == view_me;
        float full = VENUE_FILL[venue];
        snd_after(SND_CHEER, (us ? 0.95f : 0.45f) * (0.45f + 0.55f * full), side(w) == 0 ? -0.25f : 0.25f, 0.05f);
        if (!us) snd_after(SND_OOH, 0.7f * (0.4f + 0.6f * full), 0, 0.15f);
        snd_after(us ? SND_POINT : SND_LOST, 0.7f, 0, 0.35f);
    }
    char buf[150];
    snprintf(buf, sizeof(buf), "%s 득점 · %s", M.teams[w].short_name, spare.summary);
    caption_set(buf, w);
    log_point(&spare, pending);
    vo_point(&M, &spare, pending);
    timeout_team = -1;
    decision_has = false;
    if (!pending.set_end) {
#ifdef SPIKE_NET
        if (net_guest()) { net_late = true; net_point_poll(); }
        else
#endif
        bench_turn(!pending.side_switch);   // 5세트 코트 교대: 안내 뒤 반대편에서 시작
    }
    phase = PH_AFTER; phase_t = 0;
    after_react();   // 마지막 공격·점프를 끝낸 선수부터 반응한다
    since_hl++;
}

static void after_rest(void);

// 교체 장면: 나가는 선수와 들어오는 선수가 교체 구역에서 손을 마주친다
static void to_sub(void) {
    phase = PH_SUB; phase_t = 0;
    vo_say(VO_C_SUB);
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
            if (ps[t][i].leaving) {
                // 교체 장면이 끝났는데 아직 화면 안을 걷고 있으면 그 자리에서 꺼지지 않고 화면 밖까지 걸어 나간다
                // (코트 끝에서 4m 넘게 걸어 나오던 선수가 교체 구역 1.4m 앞에서 사라졌다: jump-check 씨앗 67 "갑자기 사라짐")
                if (body_seen(ps[t][i].pos)) ps[t][i].home.z = OFF_Z;
                else { ps[t][i].on = false; ps[t][i].leaving = false; }
            }
    nsubs = 0;
    after_rest();
}

static void after_rest(void);
static void to_decide(void);
#ifdef SPIKE_NET
// 온라인: 두 화면이 다 봤을 때만 다음 랠리로 간다
static bool gate_tp;
static void gate(bool teleport) {
    gate_tp = teleport; phase = PH_WAIT; phase_t = 0;
    net_ready(&M);
    if (net_busy == 2) {      // 상대가 부른 작전타임도 이 화면에서 똑같이 본다
        const int o = 1 - view_me; char b[100];
        huddle(o); view_tmo[o]++;
        snd(SND_BUZZER, 0.7f, 0); vo_say(VO_C_TIMEOUT); vo_say(VO_A_TIMEOUT);
        snprintf(b, sizeof(b), " ▷ %s 작전타임 · %s 감독", M.teams[o].short_name, M.teams[o].coach.name); ui_log(b);
        nbanner = 3;
        snprintf(banner[0], 72, "상대 작전 타임");
        snprintf(banner[1], 72, "%s · %s 감독", M.teams[o].name, M.teams[o].coach.name);
        snprintf(banner[2], 72, "작전판을 고칠 시간");
    }
}
static void gate_tick(void) {
    if (net_busy == 2 && phase_t < 3.0f) return;      // 상대가 벌써 골랐어도 모이는 장면은 보여 준다
    if (!net_go(&M)) {
        if (net_busy == 2) return;
        if (phase_t < 0.8f) return;
        nbanner = 2;
        snprintf(banner[0], 72, "%s", net_busy ? "상대 감독이 지시 중" : "상대를 기다리는 중");
        snprintf(banner[1], 72, "%s · %s 감독", M.teams[1 - view_me].name, M.teams[1 - view_me].coach.name);
        return;
    }
    nbanner = 0; net_busy = 0;
    if (gate_tp) { nsubs = 0; timeout_team = -1; }
    prepare_rally(gate_tp);
    if (nsubs > 0) to_sub();
    else if (timeout_team >= 0) to_timeout();
    else { phase = PH_SETUP; phase_t = 0; toss_t = -1; }
}
#endif

static void after_done(void) {
#ifdef SPIKE_NET
    net_point_poll();
    if (net_late) return;                                                   // 방 주인의 판단이 아직 안 왔다
#endif
    for (int pi = 0; pi < MAX_ROSTER; pi++) if (ps[after_w][pi].an == AN_HUDDLE) ps[after_w][pi].an = AN_NONE;      // 어깨를 풀고 다음 자리로
#ifdef SPIKE_NET
    if (net_on()) {
        if (pending_has && (pending.set_end || pending.match_end || pending.side_switch)) { nsubs = 0; after_rest(); return; }
        pending_has = false;
        if (decision_has) to_decide(); else gate(false);
        return;
    }
#endif
    // 다음 대형 준비가 마지막 공격수·블로커의 점프를 지우지 않도록 득점 장면 뒤로 미룬다.
    if (!decision_has && !(pending_has && (pending.set_end || pending.match_end || pending.side_switch))) { if (!rally_ahead()) return; prepare_rally(false); }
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
    if (net_on()) return;                 // 온라인에서는 혼자 건너뛸 수 없다
    replay_stop();
    cut_queued = replay_queued = false;
    if (phase == PH_END) return;
    if (phase == PH_AFTER && pending_has && pending.set_end) { after_done(); return; }
    timeout_team = -1;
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
                char buf[150];
                snprintf(buf, sizeof(buf), " ▷ %s %s", M.teams[ev[i].team].short_name, ev[i].text);
                ui_log(buf);
            }
        }
    }
    pending_has = false;
    ui_sync();
    if (M.finished) { phase = PH_END; make_banner_end(); }
    else { phase = PH_SETBREAK; phase_t = 0; make_banner_set(); }
}

// 걸어서 자리로 갈 때 서로 비켜 간다 (2026-12-23 사용자 "서브하러 갈때 애들끼리 걸리적 대는거 알아서 잘 피해주거나 피해가게").
// 걷는 사람: 앞길 1.9m 안에 사람이 있으면 빈 쪽으로 비스듬히 돌아간다. 정면이면 둘 다 자기 오른쪽으로 비켜 엇갈린다
#define AVOID_LOOK 1.9f
#define AVOID_R 0.80f
HOTRAM static void __attribute__((noinline)) avoid_dir(int t, int pi, float dist, float look, float *ux, float *uz) {      // look: 몇 m 앞까지 보나
    const PState *st = &ps[t][pi]; float side_sum = 0, bx = 0, bz = 0;
    for (int o = 0; o < MAX_ROSTER; o++) {
        const PState *ot = &ps[t][o];
        if (o == pi || !ot->on) continue;
        float rx = ot->pos.x + ot->vx * 0.30f - st->pos.x, rz = ot->pos.z + ot->vz * 0.30f - st->pos.z;
        if (rx > look + 0.3f || rx < -look - 0.3f || rz > look + 0.3f || rz < -look - 0.3f) continue;
        float qx = st->pos.x - ot->pos.x, qz = st->pos.z - ot->pos.z, q2 = qx * qx + qz * qz;
        if (q2 < 0.65f * 0.65f && q2 > 0.0001f) { float q = sqrtf(q2), k = (0.65f - q) / 0.65f * 2.2f / q; bx += qx * k; bz += qz * k; }      // 어깨가 닿을 만큼 가까우면 벌어진다
        float f = rx * *ux + rz * *uz, l = rz * *ux - rx * *uz;      // 앞으로 얼마, 옆으로 얼마
        if (f < -0.15f || f > look || f > dist + 0.5f || l > AVOID_R || l < -AVOID_R) continue;
        float w = (1 - maxf(f, 0) / look) * (1 - absf(l) / AVOID_R * 0.7f);
        side_sum += (l > 0.10f ? -1.0f : l < -0.10f ? 1.0f : -1.0f) * w;
    }
    if (side_sum == 0 && bx == 0 && bz == 0) return;
    side_sum = clampf(side_sum * 1.9f, -1.5f, 1.5f);
    float x = *ux - *uz * side_sum + bx, z = *uz + *ux * side_sum + bz, k = 1 / sqrtf(maxf(x * x + z * z, 0.01f));
    *ux = x * k; *uz = z * k;
}
// 랠리 중에 뛸 때도 동료를 돌아간다 (2026-12-26 사용자 "블럭하는데 사람을 지나가서 블럭이 떠"). 공을 만지기 직전(0.3초)과 점프 중에는 곧장
HOTRAM static void __attribute__((noinline)) dodge_dir(int t, int pi, float dist, float step, float *ux, float *uz) {
#ifndef NO_AVOID
    const PState *st = &ps[t][pi];
    if (dist <= 0.6f || st->jt >= 0 || (st->an != AN_NONE && st->at >= -0.3f)) return;
    if (st->toucher && st->at < 0 && dist > -st->at * MAX_RUN * 0.9f) return;      // 공을 만질 사람이 시간이 빠듯하면 곧장: 돌아가느라 맴돌다 마지막에 끌려갔다
    float ux0 = *ux, in = side(t) == 0 ? 1.0f : -1.0f;      // in: 네트 쪽
    float look = maxf(AVOID_LOOK, st->cs * 0.6f);      // 0.6초 앞까지 본다: 마주 뛰면 두 배로 빨리 가까워진다
    // 마주 뛰어오는 동료: 네트에서 먼 쪽(비슷하면 번호가 작은 쪽)이 크게 돌고, 가까운 쪽은 제 길로 간다.
    // 정하지 않으면 가운데 선 선수를 둘 다 뒤로 돌다가 서로 부딪친다 (서브 뒤 전위가 자리를 맞바꿀 때)
    int meet = 0;
    for (int o = 0; o < MAX_ROSTER; o++) {
        const PState *ot = &ps[t][o];
        if (o == pi || !ot->on || ot->vx * *ux + ot->vz * *uz > -1.5f) continue;
        float rx = ot->pos.x - st->pos.x, rz = ot->pos.z - st->pos.z, f = rx * *ux + rz * *uz, l = rz * *ux - rx * *uz;
        if (f < 0 || f > look * 1.6f || absf(l) > 0.95f) continue;
        float deep = absf(st->pos.x) - absf(ot->pos.x);
        meet = deep > 0.25f || (deep > -0.25f && pi < o) ? 1 : -1;
    }
    avoid_dir(t, pi, dist, look, ux, uz);
    if (meet > 0) { *ux -= in * 0.55f; float k = 1 / sqrtf(maxf(*ux * *ux + *uz * *uz, 0.01f)); *ux *= k; *uz *= k; }
    else if (absf(st->pos.x) < 1.4f && (*ux - ux0) * in > 0.05f && !meet) *ux = ux0 - (*ux - ux0);      // 네트 앞에서는 동료의 뒤로 돌아간다
    if ((st->pos.x + *ux * step) * in > -0.6f && *ux * in > 0) *ux = 0;                  // 돌아가다 네트에 들어가지 않게
#endif
}
// 서 있는 사람: 공을 든 서버가 자기 쪽으로 걸어오면 길을 한 걸음 내준다 (지나가면 제자리로 돌아온다)
static bool __attribute__((noinline)) give_way(int t, int pi, V3 *target) {
    const PState *sv = &ps[t][R.server], *st = &ps[t][pi];
    float gx = R.serve_pos.x - sv->pos.x, gz = R.serve_pos.z - sv->pos.z, g = sqrtf(gx * gx + gz * gz);
    if (g < 0.4f) return false;
    gx /= g; gz /= g;
    float rx = target->x - sv->pos.x, rz = target->z - sv->pos.z, f = rx * gx + rz * gz, l = rz * gx - rx * gz;
    if (f < -0.5f || f > minf(3.2f, g + 0.4f) || l > 1.0f || l < -1.0f) return false;
    float d = rz * gx - rx * gz + (st->pos.z - target->z) * gx * 0.5f >= 0 ? 1.0f : -1.0f, m = 1.05f - absf(l);
    target->x -= gz * d * m; target->z = clampf(target->z + gx * d * m, 0.3f, 8.7f);
    return true;
}
// 움직이는 사람은 동료 몸(지름 BODY_R)을 파고들지 못하고 옆으로 미끄러져 돈다. 공을 만지기 직전과 손을 마주치는 사람은 그대로
HOTRAM static void __attribute__((noinline)) body_push(int t, int pi, float dt) {
#ifndef NO_AVOID
    PState *st = &ps[t][pi];
    if (st->an == AN_HIFIVE || st->an == AN_HIGH2 || st->leaving || phase == PH_SUB || (st->an != AN_NONE && (st->at >= 0 || (st->toucher && st->at > -0.12f)))) return;
    for (int o = 0; o < MAX_ROSTER; o++) {
        const PState *ot = &ps[t][o];
        if (o == pi || !ot->on || ot->leaving) continue;
        float x = st->pos.x - ot->pos.x, z = st->pos.z - ot->pos.z;
        if (x > BODY_R || x < -BODY_R || z > BODY_R || z < -BODY_R) continue;
        float r = sqrtf(x * x + z * z);
        if (r >= BODY_R) continue;
        if (r < 0.02f) { x = 0; z = pi < o ? -1 : 1; r = 1; }
        float k = (BODY_R - minf(r, BODY_R)) * minf(dt * 18.0f, 1.0f) / r;
        if (r == 1) k = BODY_R * minf(dt * 18.0f, 1.0f);
        float nx = st->pos.x + x * k;
        if ((nx < 0) != (st->pos.x < 0) || absf(nx) < 0.6f) nx = st->pos.x;      // 네트 쪽으로는 밀지 않는다
        st->pos.x = nx; st->pos.z += z * k;
    }
#endif
}
// 도움닫기를 세운 선수가 가는 길(지금 자리 → target)에 서 있는 동료(토스할 세터, 방금 받은 선수)가 있으면 그 옆을 돌아가는 자리를 돌려준다.
// 곧장 가다 몸에 막히면 dodge_dir 는 네트 앞에서 뒤로 돌려다 되돌아와 0.6초를 제자리에서 맴돌았다 (세터 건너편에서 속공하러 가는 선수)
#define ROUND_R 0.85f
static bool __attribute__((noinline)) round_mate(int t, int pi, V3 target, float *ux, float *uz) {
#ifndef NO_AVOID
    const PState *st = &ps[t][pi];
    float gx = target.x - st->pos.x, gz = target.z - st->pos.z, g = sqrtf(gx * gx + gz * gz), near = 1e9f;
    if (g < 0.5f) return false;
    gx /= g; gz /= g;
    V3 w = target;
    for (int o = 0; o < MAX_ROSTER; o++) {
        const PState *ot = &ps[t][o];
        if (o == pi || !ot->on || ot->leaving || (ot->an == AN_NONE && ot->cs > 0.5f)) continue;      // 움직이는 동료는 dodge_dir 가 본다
        float rx = ot->pos.x - st->pos.x, rz = ot->pos.z - st->pos.z, f = rx * gx + rz * gz, l = rz * gx - rx * gz;
        if (f < 0.1f || f > g - 0.1f || f > near || l > ROUND_R || l < -ROUND_R) continue;
        float sgn = l > 0.05f ? -1.0f : l < -0.05f ? 1.0f : (gz * (side(t) == 0 ? -1.0f : 1.0f) > 0 ? -1.0f : 1.0f);      // 한가운데면 네트에서 먼 쪽으로
        V3 a = v3(ot->pos.x - gz * sgn * (ROUND_R + 0.2f), 0, ot->pos.z + gx * sgn * (ROUND_R + 0.2f));
        if ((a.x < 0) != (st->pos.x < 0) || absf(a.x) < 0.9f || a.z < 0.3f || a.z > 8.7f) a = v3(ot->pos.x + gz * sgn * (ROUND_R + 0.2f), 0, ot->pos.z - gx * sgn * (ROUND_R + 0.2f));      // 네트·옆줄 쪽이 막혔으면 반대로
        near = f; w = a;
    }
    if (near > 1e8f) return false;
    float x = w.x - st->pos.x, z = w.z - st->pos.z, k = sqrtf(x * x + z * z);
    if (k < 0.05f) return false;
    *ux = x / k; *uz = z / k;
    return true;
#else
    return false;
#endif
}
// 뛰는 걸음 가운데 바로 옆 동료 쪽으로 파고드는 몫만 없앤다: 몸 둘레를 따라 미끄러져 지나간다.
// 겹친 다음 밀어내는 것(초속 3m)은 뛰는 속력을 못 이겨, 나란히 섰다 엇갈려 뛰는 둘이 서로를 지나갔다 (규칙 N2)
HOTRAM static void __attribute__((noinline)) slide_dir(int t, int pi, float step, float *ux, float *uz) {
#ifndef NO_AVOID
    const PState *st = &ps[t][pi];
    if (st->jt >= 0 || (st->toucher && st->an != AN_NONE && st->at > -0.35f)) return;      // 공을 만지기 직전에는 곧장
    for (int o = 0; o < MAX_ROSTER; o++) {
        const PState *ot = &ps[t][o];
        if (o == pi || !ot->on || ot->leaving) continue;
        float x = ot->pos.x - st->pos.x, z = ot->pos.z - st->pos.z, lim = BODY_R + 0.04f + step;
        if (x > lim || x < -lim || z > lim || z < -lim) continue;
        float r = sqrtf(x * x + z * z);
        if (r >= lim || r < 0.05f) continue;
        x /= r; z /= r;
        float in = *ux * x + *uz * z;
        if (in > 0) { *ux -= x * in; *uz -= z * in; }
    }
#endif
}
// 제자리에 못 온 채 뜨는 블로커는 공중에서 옆으로 미끄러지며 사람을 지나갔다: 뜬 자리에서 한 뼘만 흐른다
static void __attribute__((noinline)) block_takeoff(PState *st) {
    float dx = st->to.x - st->pos.x, dz = st->to.z - st->pos.z, d = sqrtf(dx * dx + dz * dz);
    if (!st->run || d <= 0.3f) return;
    st->to = v3(st->pos.x + dx / d * 0.3f, 0, st->pos.z + dz / d * 0.3f);
}
// 같은 팀 선수 사이 화면 간격 (빠른 메모리를 아끼려고 따로 뺐다)
HOTRAM static void __attribute__((noinline)) spread(int t, int pi, float dt) {
    PState *st = &ps[t][pi];
    for (int o = 0; o < MAX_ROSTER; o++) {
        PState *ot = &ps[t][o];
        if (o == pi || !ot->on || ot->leaving) continue;
        float ox = st->pos.x - ot->pos.x, oz = st->pos.z - ot->pos.z;
        if (ox > SEP_R || ox < -SEP_R) continue;   // 대부분 여기서 걸러진다 (FPU가 없어 제곱근이 비싸다)
        float od2 = ox * ox + oz * oz * SEP_ZK * SEP_ZK;
        if (od2 >= SEP_R * SEP_R) continue;
        if (phase == PH_PLAY && st->cs < 0.15f && od2 > SEP_R * SEP_R * 0.36f) continue;      // 서 있는 선수는 많이 겹칠 때만 비킨다
        float od = sqrtf(od2);
        if (od < 0.001f) { ox = (pi < o) ? -0.1f : 0.1f; od = 0.1f; }
        bool busy = ot->an != AN_NONE || ot->jt >= 0 || ot->pre_on || ot->appr ||
            (phase==PH_SETUP && t==R.serving && o==R.server && toss_t<0);
        float push = (SEP_R - od) * (busy ? 1.0f : 0.5f) * minf(dt * 8.0f, 1.0f);
        float nx = ox / od, nz = oz * SEP_ZK * SEP_ZK / od;
        float nl = sqrtf(nx * nx + nz * nz);
        float px = st->pos.x + nx / nl * push;
        if ((side(t) == 0 ? px > -0.4f : px < 0.4f)) nx = -nx * 0.3f;   // 네트를 넘지 않게: 뒤로
        st->pos.x += nx / nl * push; st->pos.z = clampf(st->pos.z + nz / nl * push, minf(st->pos.z, -0.5f), maxf(st->pos.z, 9.5f));
    }
}
// 세트가 끝나면 코트가 바뀌어 side() 가 뒤집힌다: 예전엔 모두 네트 앞으로 순간이동해 몸이 포개졌다. 다음 세트까지 그 자리에 선다
static void __attribute__((noinline)) break_hold(void) {
    for (int t = 0; t < 2; t++) for (int pi = 0; pi < MAX_ROSTER; pi++) {
        PState *st = &ps[t][pi];
        st->run = false; st->home = st->ap = v3(st->pos.x, 0, st->pos.z); st->cs = 0; st->jd = -1; st->back_t = 0;
        if (st->an && st->at < 0) st->an = AN_NONE;      // 아직 시작하지 않은 블로킹·점프는 그만둔다
    }
}
static bool serving_anim(int an) {
#ifdef M3D
    if (an == AN_SERVE_UNDER) return true;
#endif
    return an == AN_SERVE_SPIKE || an == AN_SERVE_JF || an == AN_SERVE_FLOAT;
}
// 서브를 넣은 선수는 따라가는 팔이 끝나면 바로 수비 자리로 들어온다. 예전엔 받은 공이 뜰 때에야 불려서 끝줄 밖에 0.4~0.8초 서 있었다 (2027-01-01 PC 화면)
static void __attribute__((noinline)) server_in(int t, int pi) {
    if (phase != PH_PLAY || bi + 1 >= R.nbeats || R.beats[bi].kind == BK_ATTACK) return;
    settle(bi, t, pi);
    if (ps[t][pi].run && bi <= 1) ps[t][pi].spd = SERVER_IN_V;
}
// 다음에 공을 다룰 선수인가: 동작을 맡았거나(받기·토스·공격·블로킹·미끼), 한두 박자 뒤에 공을 만진다
static bool __attribute__((noinline)) handles_soon(int t, int pi) {
    const PState *st = &ps[t][pi];
    if ((st->an != AN_NONE && st->at < 0) || st->pre_on || st->appr) return true;
    for (int k = bi + 1; k < R.nbeats && k <= bi + 2; k++) if (R.beats[k].team == t && R.beats[k].pi == pi) return true;
    return false;
}
// 때릴 자리가 공을 다루는 동료(토스하는 세터)의 몸 안이면 그 몸 둘레까지만 달려 들어올 수 있다 (slide_dir): 도움닫기는 거기까지로 잰다.
// 때릴 자리까지로 재면 몸 앞에서 0.1초 남짓 막혀 서 있다가 떴다 (속공 자리가 세터와 0.3m)
static float __attribute__((noinline)) appr_cut(int t, int pi) {
    const PState *st = &ps[t][pi]; float cut = 0;
    for (int o = 0; o < MAX_ROSTER; o++) {
        const PState *ot = &ps[t][o];
        if (o == pi || !ot->on || ot->leaving || ot->an == AN_NONE) continue;
        const V3 w = ot->run ? ot->to : ot->pos;
        const float r = sqrtf((st->to.x - w.x) * (st->to.x - w.x) + (st->to.z - w.z) * (st->to.z - w.z));
        if (r < BODY_R + 0.04f) cut = maxf(cut, BODY_R + 0.04f - r);
    }
    return cut;
}
HOT static void update_players(float dt) {
    bool rest = phase == PH_SETBREAK || phase == PH_END;
    if (rest) break_hold();
    for (int t = 0; t < 2; t++)
        for (int pi = 0; pi < MAX_ROSTER; pi++) {
            PState *st = &ps[t][pi];
            if (!st->on) continue;
            if (st->jd > -0.5f) { st->jd -= dt; if (st->jd <= 0) { st->jt = 0; st->jd = -1; if (blocking_anim(st->an)) block_takeoff(st); } }
            if (st->jt >= 0) { st->jt += dt; if (st->jt >= JUMP_DUR) { st->jt = -1; if (st->jh > JUMP_H * 0.6f) snd(SND_LAND, 0.45f, pan_of(st->pos)); st->land_t = 0; st->land_k = clampf(st->jh / JUMP_H, 0.4f, 1.3f);
                if (blocking_anim(st->an)) st->back_t = takeoff_in(t, pi) > 0 ? 0.08f : 0.2f; } }      // 곧 때릴 선수는 착지하자마자 물러난다 (0.2초를 서 있으면 물러났다 들어올 시간이 모자랐다)
            else if (st->land_t < 9) st->land_t += dt;
            if (st->an) {
                float was_at = st->at;
                st->at += dt;
                if (after_lies(t, st)) st->at = 0.34f + 0.025f * sinf((phase_t - 0.3f) * 4.0f);      // 못 받은 선수는 엎드린 채 숨을 고른다
                if (diving_anim(st->an) && was_at < -0.45f && st->at >= -0.45f) dive_aim(t, pi);      // 달려오는 동안 동료를 비키느라 달라진 방향을 다시 맞춘다
                if (st->at > an_end(st->an)) st->an = AN_NONE;
                else if (serving_anim(st->an) && st->at > an_end(st->an) - 0.08f && st->jt < 0 && phase == PH_PLAY && t == R.serving && pi == R.server) { st->an = AN_NONE; server_in(t, pi); }      // 서브 동작의 마지막 장면이 나왔다
            }
            if ((receiving_anim(st->an) || diving_anim(st->an)) && st->at > 0.05f) st->rise_t = 0; else if (st->rise_t < 9) st->rise_t += dt;
            if (diving_anim(st->an)) st->up_t = 0; else if (st->up_t < 9) st->up_t += dt;
            if (st->back_t > 0) { st->back_t -= dt; if (st->back_t <= 0) block_back(t, pi); }
            // 몸을 날려 받고 일어선 선수는 공을 받으러 달리던 일이 끝났다. 구르는 동안 디딘 자리(to)에서 1m 넘게 밀려나 있는데 run 이 남아,
            // 일어서자마자 받으러 뛰던 빠르기(초속 6m 남짓) 그대로 디딘 자리로 되돌아 뛰었다 (규칙 G5). 여기서 끝내고 제자리로 걸어서 돌아간다
            if (st->run && diving_anim(st->an) && st->at > dive_up(st->an)) st->run = false;
            // 도움닫기 (appr_plan): 시작 자리로 물러나다가, 지금 출발해야 뜨는 순간에 닿는 때가 되면 달려 들어온다.
            // 물러나던 발은 그때에 맞춰 미리 늦춰 세운다 (brake: 지금 선다면 남는 시간 안에 멈출 수 있는 빠르기. 멈추는 동안 더 물러난 만큼 들어올 길도 길어진다)
            float tk = (st->pre_on || st->appr) && st->run && st->jt < 0 ? takeoff_in(t, pi) : -1, brake = -1, cut = tk > 0 ? appr_cut(t, pi) : 0;
            if (tk <= 0) st->pre_on = st->appr = false;      // 떴거나 공격이 없어졌다
            if (st->pre_on) {
                float hx = st->to.x - st->pos.x, hz = st->to.z - st->pos.z, spare = tk - appr_time(maxf(sqrtf(hx * hx + hz * hz) - cut, 0)) - 0.02f;
                if (spare <= 0) { st->pre_on = false; st->appr = true; }
                else if ((st->pre.x - st->pos.x) * hx + (st->pre.z - st->pos.z) * hz < 0) brake = APPR_V * (sqrtf(1.0f + 2.0f * spare * ACCEL * 1.6f / APPR_V) - 1.0f);
            }
            V3 target = phase == PH_AFTER ? st->ap : st->run ? (st->pre_on ? st->pre : st->to) : st->home;
            bool walk_in = phase == PH_SETUP && !st->run && st->an == AN_NONE && st->jt < 0 && !(t == R.serving && pi == R.server && toss_t >= 0);      // 랠리 전 제자리로 걷는 중
#ifdef NO_AVOID
            walk_in = false;
#endif
            if (walk_in && t == R.serving && pi != R.server && toss_t < 0 && !st->leaving) give_way(t, pi, &target);
            float dx = target.x - st->pos.x, dz = target.z - st->pos.z, dist = sqrtf(dx * dx + dz * dz);
            // 랠리 중 다 와서 서 있는 선수는 반 걸음 남짓 어긋난 자리를 맞추려고 다시 발을 떼지 않는다 (동료에게 밀렸다 되돌아오기를 되풀이했다)
            if (phase == PH_PLAY && st->an == AN_NONE && !st->leaving && st->cs < 0.15f && dist < 0.55f && !st->pre_on && !st->appr) {
                st->run = false; st->home = target = v3(st->pos.x, 0, st->pos.z); dx = dz = dist = 0;
            }
            // 공을 만진 뒤(접촉 0.12초 후) 다음 자리가 멀면 동작 자세를 풀고 걷기·달리기로 (리시브 자세로 미끄러지지 않게)
            // 다이빙·구르기·환호 같은 몸 전체 동작과 점프 중은 끝까지
            if (st->an && st->at > (receiving_anim(st->an) ? up_at(st->an) : 0.12f) && dist > (receiving_anim(st->an)?0.15f:0.45f) && st->jt < 0) {
                int a = st->an;
                bool whole = RUNBACK(a) || a == AN_DIVE || a == AN_DIVEROLL || a == AN_PANCAKE || after_body(a);
                if (after_cheer(a) && phase_t >= AFTER_GO && st->at > CHEER_LAND) whole = false;      // 두 발을 디뎠으면 동료에게 간다
                if (diving_anim(a) && st->at > dive_up(a)) whole = false;      // 두 발로 일어섰으면 바로 움직인다
                if (!whole) st->an = AN_NONE;
            }
            // 환호·실망·하이파이브·허들 중에는 그 자리에서 (미끄러지지 않게)
            bool stay = st->an && st->at >= 0 && after_body(st->an);
            float spd = st->run ? st->spd : clampf(dist / 1.9f, 1.0f, 2.6f);   // 제자리로 돌아갈 땐 걸어서 (남은 거리에 맞춰)
            if (st->appr) spd = clampf(maxf(dist - cut, 0) / maxf(tk, dt), APPR_V, quirk_of(&M.teams[t].roster[pi]).run);      // 도움닫기: 출발하는 때를 appr_time 으로 쟀으니 그 빠르기(APPR_V)까지 힘껏 내딛는다. 남은 거리를 남은 시간으로 나눈 빠르기로만 가면 발을 떼는 동안 밀려 늦게 닿고, 뜨기 직전을 걷다시피 했다 (규격 N11)
            if (brake >= 0) spd = minf(spd, brake);
            if (phase == PH_PLAY && st->up_t < UP_SLOW_T && spd > UP_SLOW_V && !handles_soon(t, pi)) spd = UP_SLOW_V;      // 방금 일어선 선수는 공을 다룰 일이 없으면 내닫지 않는다
            if (!st->run && phase == PH_PLAY && bi < R.nbeats && !(bi <= 1 && t == R.serving && pi == R.server) && (R.beats[bi].kind == BK_PASS || R.beats[bi].kind == BK_DIG || R.beats[bi].kind == BK_FREE)) spd = minf(spd, CALM_V);      // 받은 공이 떠 있는 동안은 제자리로 갈 때도 걷는 빠르기까지 (규칙 G5)
            bool carry_server=phase==PH_SETUP && t==R.serving && pi==R.server && toss_t<0;
            if (phase == PH_AFTER && t == after_w && phase_t >= AFTER_GO) spd = clampf(dist * 1.8f, 1.4f, 3.8f);      // 모일 때는 가볍게 뛰어서
            if (st->leaving) spd = 2.4f;
            if(carry_server)spd=clampf(dist/1.4f,1.65f,2.4f);
            if (stay) spd = 0;
            if (st->later > 0) { st->later -= dt; if (st->an == AN_NONE && phase == PH_PLAY) spd = 0; }
            // 동작 자세(리시브·토스 등)로 있는 동안엔 미끄러지지 않게 속도를 낮춘다 (다이빙·구르기는 제외)
            if (st->an && st->at >= 0 && !diving_anim(st->an) && !stay) spd = receiving_anim(st->an) ? 0 : minf(spd, 1.1f);      // 쪼그려 받은 채로는 옮겨 가지 않는다
#ifdef M3D
            const bool fling = st->run && flung(st->an) && st->at < dt * 0.999f;      // 몸을 날리러 가는 중 (닿는 장까지)
#else
            const bool fling = false;
#endif
            float want = st->appr ? spd : minf(spd, sqrtf(2.0f * ACCEL * dist) + 0.4f);          // 도착 지점에서 멈출 수 있게 미리 감속 (도움닫기는 달리던 그대로 뜬다)
            // 접촉 0.4초 전부터는 남은 거리를 남은 시간에 맞춰 반드시 도착한다 (2026-11-26: 빠른 토스에 도움닫기가 늦어
            // 공을 달리면서 치거나 깊이로 1.9m 빗나갔다). 못 받는 공에 몸을 날리는 다이빙은 빼고
            if (!fling && st->run && st->an && st->at < 0 && (st->toucher || (st->an != AN_DIVE && st->an != AN_DIVEROLL && st->an != AN_PANCAKE))) {
                float left = -st->at - (blocking_anim(st->an) ? 0.31f : 0);      // 블로커는 뜨는 순간까지
                if (left < 0.4f && left > -0.05f) {
                    float need = dist / maxf(left, dt);
                    if (!st->toucher) need = minf(need, MAX_RUN);
                    if (need > want) { want = need; st->cs = maxf(st->cs, need); if (need > st->need_max) st->need_max = need; }
                }
            }
#ifdef M3D
            if (fling) want = dig_pace(t, pi, dx, dz, dist, dt);
#endif
            st->cs += clampf(want - st->cs, -ACCEL * 1.6f * dt, ACCEL * dt);
            float step = st->cs * dt;
            V3 before = st->pos;
            if (stay) { step = 0; st->cs = 0; }
            if (dist <= step || (dist < 0.03f)) {
                st->pos = v3(target.x, 0, target.z);
                st->cs = 0;
                if (st->leaving && phase != PH_SUB && phase != PH_AFTER) {      // 화면에 보이는 채로 사라지지 않는다
                    if (st->home.z <= OFF_Z || !body_seen(st->pos)) { st->on = false; st->leaving = false; } else st->home.z = OFF_Z;
                }
                // 공을 기다리는 동안(접촉 전 동작)은 자리를 지킨다: 일찍 도착해 0.7초 뒤 run 이 풀리면 목표가 원래 자리(home)로
                // 바뀌어 공이 오기 전에 걸어 나갔다 (2026-11-26: 토스·리시브 때 공이 손에서 18~52cm 어긋난 원인)
                if (st->run && !(st->an && st->at < 0) && !st->pre_on && !st->appr) { st->hold -= dt; if (st->hold <= 0) st->run = false; }      // 도움닫기 시작 자리에서는 들어올 때까지 기다린다
            } else {
                float ux = dx / dist, uz = dz / dist;
                if (walk_in && dist > 0.25f) avoid_dir(t, pi, dist, AVOID_LOOK, &ux, &uz);
                else if (phase == PH_PLAY && (st->pre_on || (st->appr && tk > 0.3f)) && round_mate(t, pi, target, &ux, &uz)) {}
                else if (phase == PH_PLAY && st->run && !(diving_anim(st->an) && st->at > -0.45f)) dodge_dir(t, pi, dist, step, &ux, &uz);
                if (phase == PH_PLAY && !diving_anim(st->an)) slide_dir(t, pi, step, &ux, &uz);
                st->pos.x += ux * step; st->pos.z += uz * step;
            }
            V3 free_at = st->pos;
            if (!(diving_anim(st->an) && st->at > -0.45f && st->at < (st->an == AN_DIVEROLL ? 1.05f : 0.9f))) body_push(t, pi, dt);   // 나는 선수는 밀리지 않는다 (상대가 비킨다)
            // 같은 팀 선수끼리 화면에서 겹치면 밀어낸다. 카메라가 옆에서 보므로 앞뒤(z)로 1.8m 떨어져도 그림은 겹친다:
            // z를 줄인 거리로 재고, 밀 때는 화면 가로(x)로 주로 비켜 선다. 동작 중인 선수는 그대로, 비키는 쪽은 한가한 선수
            // 도움닫기를 세운 선수(곧 때린다)도 동작 중인 선수다: 밀리지 않고 한가한 쪽이 비킨다. 예전엔 세터 옆 시작 자리에서 밀려나 못 서고 제자리걸음을 했다
            if (st->an == AN_NONE && st->jt < 0 && !stay && !rest && !carry_server && !(phase == PH_AFTER && t == after_w) && !st->pre_on && !st->appr)
                spread(t, pi, dt);
            {   // 비켜서는 것도 발로 한다: 밀려나는 빠르기는 초속 3m 까지 (받고 나서 한두 장 만에 40cm 를 옆으로 옮겨졌다)
                float px = st->pos.x - free_at.x, pz = st->pos.z - free_at.z, pd = sqrtf(px * px + pz * pz), lim = 3.0f * dt;
                if (pd > lim) { st->pos.x = free_at.x + px * lim / pd; st->pos.z = free_at.z + pz * lim / pd; }
            }
            // 서 있는 선수는 네트에서 0.8m 안으로 들어오지 않는다 (큰 그림의 팔이 네트를 뚫어 보였다). 동작·점프 중은 그대로
            if (st->an == AN_NONE && st->jt < 0 && !rest) {
                float lim = 0.8f;
                float in = side(t) == 0 ? st->pos.x + lim : lim - st->pos.x;      // 네트 쪽으로 들어온 만큼, 한 걸음에 물러선다 (한 장 만에 옮기던 것)
                if (in > 0) st->pos.x += (side(t) == 0 ? -1 : 1) * minf(in, step + 1.8f * dt);
            }
#ifdef M3D
            // 몸을 날린 뒤에는 가던 쪽으로 미끄러지다 멈추고, 일어날 때까지 그 자리에 있는다 (누운 채 제자리로 끌려가던 것)
            if (flung(st->an) && st->at >= dt * 0.999f) {
                float v = dig_slide(st, after_lies(t, st) ? maxf(st->at, phase_t) : st->at) * dt;
                st->pos = v3(before.x + st->slx * v, 0, before.z + st->slz * v); st->cs = 0;
                if (side(t) == 0 ? st->pos.x > -0.5f : st->pos.x < 0.5f) st->pos.x = before.x;      // 네트 밑으로는 넘어가지 않는다
            }
#endif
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
#if !defined(M3D) || defined(SPIKE_HOST)      // 모델의 머리는 동작에 들어 있다
            // 포니테일: 달리면 뒤로 날리고, 점프 올라갈 땐 처지고 내려올 땐 떠오른다, 서 있으면 살랑
            float facing = side(t) == 0 ? 1.0f : -1.0f;
            float run_v = st->vx * facing;
            float h_tgt = -clampf(run_v * 0.11f, -0.7f, 0.7f) + sinf(tm_ * 2.3f + pi) * 0.06f;
            if (st->jt >= 0) h_tgt += cosf(st->jt / JUMP_DUR * 3.14159f) > 0 ? 0.35f : -0.55f;
            st->hair_w += ((h_tgt - st->hair_a) * 55.0f - st->hair_w * 5.5f) * dt;
            st->hair_a = clampf(st->hair_a + st->hair_w * dt, -1.1f, 1.1f);
#endif
        }
}

static int pick_frame(int t, int pi, PState *st, bool *flip);
static int serve_anim(int style) {
#ifdef M3D
    if (style == SV_UNDER) return AN_SERVE_UNDER;
#endif
    return style == SV_SPIKE ? AN_SERVE_SPIKE : style == SV_JFLOAT ? AN_SERVE_JF : AN_SERVE_FLOAT;
}

// 서브 전 길이: 공 튕기는 시간 *bt, 공을 쥐고 고르는 시간까지 더한 값을 돌려준다
static float serve_prep(const Player *p, float *bt) {
    Quirk q = quirk_of(p);
#ifdef M3D
    *bt = R.routine * q.beat;
    return *bt + 0.45f + (q.bow ? 1.0f : 0) + 0.35f + q.pause * 1.5f;   // 받아 쥐기 + (선수에 따라) 숙였다 펴기 + 숨 고르기
#else
    *bt = R.routine * q.bounce;
    return *bt + q.pause;
#endif
}
#ifdef M3D
// 서브 전 동작 장면: 튕기기 묶음(tools/blender/small.py 의 A~G)을 선수 횟수만큼 이어 틀고, 쥐고 고른다.
// 튕기는 동안 *ua·*ub 에 이번 튕김의 시작·끝 장면을 준다 (공이 떠나고 돌아오는 손)
static int serve_pre(const Player *p, float t, int *ua, int *ub) {
    static const float SEG[7] = {0, 0.62f, 1.24f, 1.86f, 2.48f, 3.10f, 4.00f};   // A B C D E F G
    float bt; serve_prep(p, &bt);
    Quirk q = quirk_of(p);
    int n = R.routine;
    if (t < bt && n > 0) {
        int k = (int)(t / q.beat); if (k >= n) k = n - 1;
        int lead, g;   // lead 번은 선 채로(A), 그 뒤는 정해진 차례
        if (q.hair && n >= 3) { lead = n > 5 ? n - 5 : 0; g = k < lead ? 0 : 1 + k - lead; }          // B C D (E F): 머리를 넘긴다
        else if (n >= 3) { lead = n - 2; g = k < lead ? 0 : k == lead ? 6 : 4; }                      // A … G E
        else g = k == 0 ? 0 : 6;
        float u = clampf(t / q.beat - k, 0, 1);
        *ua = m3_at(M3_BOUNCE, SEG[g]); *ub = m3_at(M3_BOUNCE, SEG[g] + 0.61f);
        return m3_at(M3_BOUNCE, SEG[g] + u * 0.61f);
    }
    float a = t - bt;
    if (a < 0.45f) return m3_at(M3_READY, a);
    a -= 0.45f;
    if (q.bow) { if (a < 1.0f) return m3_at(M3_READY, 0.45f + a); a -= 1.0f; }
    return m3_at(M3_READY, 1.45f + a);
}
#endif

// 지난 점수에서 굴러간 공은 서버에게 돌아온다 (예전엔 60m 밖의 공이 한 장 만에 손에 붙었다: 2026-12-29 jump-check).
// 화면 안에 있던 공은 바닥을 굴러오고, 화면 밖에 있던 공은 바로 바깥에서 누가 던져 준다. 불릴 때 ball 은 서버의 손 자리다
static void feed_ball(float dt) {
    if (feed_u >= 1) return;
    V3 hand = ball;
    if (feed_u < 0) {
        float dx = feed_from.x - hand.x, dz = feed_from.z - hand.z, d = sqrtf(dx * dx + dz * dz), k = 1;
        V2 at = p2(feed_from); feed_roll = at.x > -12 && at.x < 268 && at.y > -12 && at.y < 204;      // 화면에 보이는 공은 아무리 멀어도 굴러온다
        if (!feed_roll) for (k = 0.05f; k < 1; k += minf(0.05f, 0.5f / maxf(d, 0.5f))) {      // 보이지 않는 곳 가운데 가장 가까운 데서 온다
            V2 q = p2(v3(hand.x + dx * k, 1.2f, hand.z + dz * k));
            if (q.x < -60 || q.x > 316) break;      // 카메라가 움직여도 아직 밖인 자리
        }
        if (k >= 1) { k = 1; feed_roll = true; }
        feed_from = v3(hand.x + dx * k, feed_roll ? feed_from.y : 1.2f, hand.z + dz * k);
        feed_len = clampf(d * k / 11.0f, 0.45f, 1.8f); feed_u = 0;
    }
    feed_u = minf(1, feed_u + dt / feed_len);
    float u = feed_u;
    ball = v3(lerpf(feed_from.x, hand.x, u), lerpf(feed_from.y, hand.y, u), lerpf(feed_from.z, hand.z, u));
    if (feed_roll) { float w = clampf((u - 0.6f) / 0.4f, 0, 1); ball.y = lerpf(minf(feed_from.y, 0.0f) , hand.y, w * w * (3 - 2 * w)); }
    else ball.y += 4 * u * (1 - u) * 1.3f;
    ball_ang += 9.0f * dt;
}
static void update_setup(float dt) {
    int s = R.serving;
    PState *srv = &ps[s][R.server];
    V3 sp = R.serve_pos;
    // 드리블 공은 스프라이트의 실제 손 위치에서 바닥까지 오르내린다
    const Player *svp = &M.teams[s].roster[R.server];
    const SprFrame *bf = spr_of(hair_frame(svp, BOUNCE_FR));
    V3 bounce_hand=hand_world(svp,sp,0,bf,side(s)==0?1.0f:-1.0f);
    float fwd=bounce_hand.x-sp.x, hand_y=bounce_hand.y;
    if (toss_t < 0) {   // 서브 위치로 걸어가는 동안: 전용 보행의 허리 앞 받침점에 공을 둔다
        // 공을 든 채 걸을 때는 일반 걷기와 구분한 전용 프레임의 공 중심을 쓴다.
        bool fl;
        int carry_frame=pick_frame(s, R.server, srv, &fl);
        const SprFrame *idf = spr_of(hair_frame(svp, carry_frame));
        float dir = fl ? -1.0f : 1.0f;
        ball=hand_world(svp,srv->pos,0,feed_u < 1 ? spr_of(hair_frame(svp, BOUNCE_FR)) : idf,dir);
#ifdef M3D
        {   // 공은 몸이 도는 만큼 같이 돈다 (예전엔 공이 좌우로만 붙어 있어 몸을 한 장 만에 뒤집어 맞췄다: 2026-12-29 사용자 "순간이동")
            float ox = absf(ball.x - srv->pos.x), th = srv->gthon ? srv->gth : fl ? 3.14159f : 0;      // 화면에 그린 몸 방향 그대로
            ball.x = srv->pos.x + ox * cosf(th); ball.z = srv->pos.z + ox * sinf(th);
        }
#endif
        feed_ball(dt);
        float dist = sqrtf((srv->pos.x - sp.x) * (srv->pos.x - sp.x) + (srv->pos.z - sp.z) * (srv->pos.z - sp.z));
        // 멀리 있어도 시간이 지났다고 서브 위치로 순간이동시키지 않는다.
        static float settle;      // 다 돌아선 뒤에 공을 튕긴다 (그려지지 않아 방향이 안 바뀌는 때를 위해 0.6초까지만 기다린다)
        if (phase_t < 0.1f || dist >= 0.035f) settle = 0; else settle += dt;
        if (phase_t > 0.5f && feed_u >= 1 && dist < 0.035f && (settle > 0.6f || (srv->gthon && cosf(srv->gth) * (side(s) == 0 ? 1 : -1) > 0.99f))) { toss_t = 0; srv->pos = sp; snd(SND_WHISTLE, 0.45f, 0); if (speed <= 1) vo_serve(&M, &R); }
        return;
    }
    // 서브 루틴(공 튕기기) → 토스 → 런업·점프
    int style = R.serve_style;
    V3 c = R.serve_contact;
    float bt, rt = serve_prep(svp, &bt);
#ifdef M3D
    float face = side(s) == 0 ? 1.0f : -1.0f;
    {   // 토스는 마지막으로 공을 쥔 손에서 떠난다
        int a, b; V3 h = hand_world(svp, sp, 0, spr_of(hair_frame(svp, serve_pre(svp, rt, &a, &b))), face);
        fwd = h.x - sp.x; hand_y = h.y;
    }
#endif
    float tdur = serve_toss_len(style);
    float tpeak = style == SV_SPIKE ? 5.2f : (style == SV_JFLOAT ? 3.9f : style == SV_UNDER ? 1.7f : 3.0f);
    float prev = toss_t;
    toss_t += dt;
    cam_toss_on = toss_t >= rt - 0.6f; cam_toss_from = v3(sp.x + fwd, hand_y, sp.z); cam_toss_peak = tpeak; cam_toss_u = clampf((toss_t - rt) / tdur, 0, 1);      // 화면은 토스 0.6초 전부터 그 꼭대기를 넣어 둔다 (camera_keep_ball)
    if (toss_t < rt) {
#ifdef M3D
        int fa, fb, fn = serve_pre(svp, toss_t, &fa, &fb);
        if (toss_t < bt) {   // 손바닥 아래에서 떠나 바닥을 찍고, 돌아온 손에 맞는다
            float beat = quirk_of(svp).beat, u = fmodf(toss_t, beat) / beat, h = absf(2 * u - 1);
            V3 a = hand_world(svp, sp, 0, spr_of(hair_frame(svp, fa)), face), b = hand_world(svp, sp, 0, spr_of(hair_frame(svp, fb)), face);
            float top = (u < 0.5f ? a.y : b.y) - 0.11f;
            ball = v3(lerpf(a.x, b.x, u), 0.11f + (top - 0.11f) * h * (1.5f - 0.5f * h), sp.z);
        } else ball = hand_world(svp, sp, 0, spr_of(hair_frame(svp, fn)), face);
#else
        float beat = quirk_of(svp).bounce, u = toss_t < bt ? fmodf(toss_t, beat) / beat : 0.0f;
        ball = v3(sp.x + fwd, hand_y - (hand_y - 0.11f) * sinf(u * 3.14159f), sp.z);
#endif
        srv->an = AN_NONE;
        bounce_frame = toss_t < bt;
        if(bounce_frame) {ball_ang+=5.0f*dt;ball_axis=0.35f;}
        return;
    }
    if (prev < rt + 0.0001f && (toss_t >= rt || rt == 0) && srv->an != AN_SERVE_SPIKE && srv->an != AN_SERVE_JF && srv->an != serve_anim(style))
        anim(s, R.server, serve_anim(style), rt + tdur - toss_t);
    ball = arc(v3(sp.x + fwd, hand_y, sp.z), c, tpeak, clampf((toss_t - rt) / tdur, 0, 1));
    ball_ang+=(style==SV_SPIKE?5.0f:0.8f)*dt;
    int san = serve_anim(style);
    if (prev < rt && toss_t >= rt) {
        run_to(s, R.server, stand_for(s, R.server, c, san), tdur * 0.8f);   // 타점이 손에 오게
        const Player *sv = &M.teams[s].roster[R.server];
        float j = style == SV_FLOAT || style == SV_UNDER ? 0 : jump_for(s, san, sv, 0, 0, c.y, c.z) * jump_curve(0.32f / JUMP_DUR);
        float sdx; const SprFrame *sf = touch_fr(s, sv, san, 0, 0, &sdx, NULL);
        R.serve_contact = hand_world(sv, srv->to, j, sf, side(s)==0?1.0f:-1.0f);
        c = R.serve_contact;
        if (R.nbeats > 0 && R.beats[0].has_from) R.beats[0].from = c;
    }
    float jump_at = rt + tdur - 0.32f;
    if (style != SV_FLOAT && style != SV_UNDER && prev < jump_at && toss_t >= jump_at) { srv->jt = 0; srv->jh = jump_for(s, san, &M.teams[s].roster[R.server], 0, 0, c.y, c.z); }
    if (toss_t >= rt + tdur) {
        toss_t = -1; cam_toss_on = false;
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
    const SprFrame *fr = spr_of(hair_frame(pl, fi));
    float dir = flip ? -1.0f : 1.0f;
    float jy = st->jt >= 0 ? jump_curve(st->jt / JUMP_DUR) * st->jh : 0;
#ifdef M3D
    if (r3_models && M3_OF[st->an] >= 0 && (m3_in(fi, M3_OF[st->an]) || (nb->kind == BK_SET && M3_OF[st->an] <= M3_JBACKSET))) { float d_; fr = touch_fr(nb->team, pl, st->an, 0, st->turn, &d_, NULL); }   // 그 순간 실제로 돌아 있는 각도로 잰다
#endif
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
    int want = 0;
#ifdef M3D
    if (M3_OF[st->an] >= 0) want = m3_frame(st->an, st->facing, 0, &f2); else
#endif
    want = dir_frame(contact_frame(st->an), st->facing, &f2);
    if (!st->an || fi != want) dbg_badf++;   // 방향 그림도 같은 접촉 프레임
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
extern uint32_t spr_unpacks;
const char *view_debug(void) {
    snprintf(dbg_txt, sizeof(dbg_txt), "ba%lu up%lu cl%lu fl%lu sh%lu ob%lu hud%lu", pf_t[7], spr_unpacks, pf_t[1], pf_t[2], pf_t[3], pf_t[4], pf_t[6]);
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
static V3 flight_sample(V3 a, V3 c, float T, float t, float gm, V3 *velocity) {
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
            if (wn > 0.0001f) g = maxf(g, minf((2.42f - lin) / wn, maxf(g, 72.0f / (T * T))));      // 띄우는 높이는 9m 까지만
        }
    }
    if (velocity) {
        float du = k * expf(-k * t) / E;
        *velocity = v3(hx * du, hy * du + g * (T * du - 1) / k, hz * du);
    }
    return v3(a.x + hx * u, a.y + hy * u + g * w, a.z + hz * u);
}
static V3 flight(V3 a, V3 c, float T, float t, float gm) { return flight_sample(a, c, T, t, gm, NULL); }

// 코트 앞뒤 광고판: 바깥으로 튄 공은 여기 맞고 힘없이 돌아온다. 예전에는 막는 것이 없어서 앞으로 튄 공이
// 카메라 코앞까지 굴러와 화면을 공 색으로 덮었다 (득점의 12%, 2026-12-22)
#define BOARD_FRONT (-5.0f)
#define BOARD_BACK 12.8f
static void after_boards(V3 *p, V3 *v) {
    float w = v->z < 0 ? BOARD_FRONT : BOARD_BACK;
    if (v->z < 0 ? p->z >= w : p->z <= w) return;
    p->z = w + (w - p->z) * 0.35f;
    p->z = clampf(p->z, BOARD_FRONT, BOARD_BACK);
    v->z *= -0.35f; v->x *= 0.8f;
}
// 충돌 시각까지 날리고, 남은 시간에는 튀어 오른 공을 계산한다. 프레임 길이가 달라도
// 바닥을 뚫은 깊이만큼 속도·에너지가 달라지거나, 정지한 공에 힘이 생기지 않는다.
static void update_after_ball(float dt) {
    V3 *p = &after_ball_pos, *v = &after_ball_vel;
    float left = dt;
    while (left > 0.000001f) {
        if (p->y <= 0 && v->y == 0) {
            float sp = sqrtf(v->x * v->x + v->z * v->z);
            float t = minf(left, sp / 0.7f), next = maxf(0, sp - 0.7f * t);
            float travel = sp > 0 ? (sp + next) * 0.5f * t / sp : 0;
            p->x += v->x * travel; p->z += v->z * travel;
            if (sp > 0) { v->x *= next / sp; v->z *= next / sp; }
            after_boards(p, v);
            ball_spin = next / 0.105f;
            ball_ang += (sp + next) * 0.5f / 0.105f * t;
            break;
        }
        float hit = (v->y + sqrtf(v->y * v->y + 2 * G_EFF * maxf(0, p->y))) / G_EFF;
        float h = minf(left, maxf(0, hit)), decay = expf(-0.12f * h);
        p->x += v->x * (1 - decay) / 0.12f; p->z += v->z * (1 - decay) / 0.12f;
        p->y += v->y * h - 0.5f * G_EFF * h * h;
        v->x *= decay; v->z *= decay; v->y -= G_EFF * h;
        after_boards(p, v);
        ball_ang += ball_spin * h; left -= h;
        if (hit > h + 0.000001f) break;
        p->y = 0;
        if (v->y < -1.5f) {
            ball_squash(clampf(-v->y / 22, 0.08f, 0.3f), 1.5707963f);
            snd(SND_BOUNCE, clampf(-v->y / 14, 0.12f, 1), pan_of(*p));
            v->y *= -0.68f; v->x *= 0.85f; v->z *= 0.85f;
        } else v->y = 0;
        ball_spin = sqrtf(v->x * v->x + v->z * v->z) / 0.105f;
    }
    ball = *p;
    if (v->x * v->x + v->z * v->z > 0.0025f) {
        V2 a = p2(*p), c = p2(v3(p->x + v->x * 0.1f, p->y, p->z + v->z * 0.1f));
        if (absf(c.x - a.x) + absf(c.y - a.y) > 0.01f) ball_axis = atan2f(c.y - a.y, c.x - a.x) + 1.5707963f;
    }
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
                const SprFrame *fr=touch_fr(nb->team,p,st->an,st->facing,st->yaw,&dir,NULL);
                float dz=b->to.z-CAM_Z, db=dz*cos_t-(b->to.y*H_K-CAM_H)*sin_t;
                float jump=b->to.y-(fr->ground-fr->ny)*tex_m(p,fr)*db/dz/H_K;
                b->to.x=hand_world(p,st->to,jump,fr,dir).x;
            }
        }
    }
#ifdef OLD_ARC
    ball = arc(ball_from, b->to, b->peak, u);
    float end = minf(bt, b->dur), begin = maxf(0, end - 0.001f);
    V3 before = arc(ball_from, b->to, b->peak, begin / b->dur);
    ball_vraw = v3((ball.x - before.x) / maxf(end - begin, 0.0001f), (ball.y - before.y) / maxf(end - begin, 0.0001f), (ball.z - before.z) / maxf(end - begin, 0.0001f));
#else
    ball = flight_sample(ball_from, b->to, b->dur, bt, spin_g(b), &ball_vraw);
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
        float de = 4 * (1 - 2 * u) / b->dur;
        ball_vraw.z += b->wobble * (11 * cosf(u * 11) * env / b->dur + sinf(u * 11) * de);
        ball_vraw.y += b->wobble * 0.5f * (17 * cosf(u * 17) * env / b->dur + sinf(u * 17) * de);
    }
    if (bt >= b->dur) {
        if (bi + 1 < R.nbeats) {
            // 화면 한 장이 타격 시각을 조금 지나서 그려진다: 스파이크 손은 그 사이 30cm 를 지나가므로 닿는 장면만 정확히 그 순간으로 맞춘다
            const Beat *nb = &R.beats[bi + 1];
            if (nb->team >= 0 && nb->pi >= 0 && nb->kind != BK_BLOCK && nb->kind != BK_TOUCH) {
                PState *st = &ps[nb->team][nb->pi];
                if (st->on && st->an && st->toucher && st->at > 0 && st->at < 0.1f) { if (st->jt > st->at) st->jt -= st->at; st->at = 0; }
            }
            measure_contact(b, nb);
        }
        if (bi + 1 >= R.nbeats) finish_rally(dt);
        else start_beat(++bi);
    }
}

// 순간이동 막는 마지막 문 (2026-12-29 사용자 "코드로 무결성을 확보할 순 없는가"): 어디서 자리를 어떻게 바꿨든
// 그려지는 선수는 한 장에 GUARD_V 보다 멀리 가지 못한다. 나머지 거리는 다음 장면들에서 따라간다. 자리를 일부러 새로 잡는 곳(경기·세트 시작, 교체 입장)은
// 예외로 적어 둔다: guard_reset. 정상이면 한 번도 걸리지 않는 문이고, 걸린 횟수(guard_hits)는 make -C native jump-check 가 본다
#define GUARD_V 12.0f
int guard_hits;
static void guard_reset(PState *st) { st->gon = st->gthon = false; }
static void guard_motion(float dt) {
    for (int t = 0; t < 2; t++) for (int i = 0; i < MAX_ROSTER; i++) {
        PState *st = &ps[t][i];
        if (!st->on) { guard_reset(st); continue; }
        if (st->gon) {
            float dx = st->pos.x - st->gpos.x, dz = st->pos.z - st->gpos.z, d = sqrtf(dx * dx + dz * dz), lim = GUARD_V * dt + 0.04f;
            if (d > lim) { st->pos.x = st->gpos.x + dx * lim / d; st->pos.z = st->gpos.z + dz * lim / d; guard_hits++; }
        }
        st->gpos = st->pos; st->gon = true;
    }
}
static uint32_t upd_no;      // 몇 번째 갱신인가
static void update_frame(float rdt);
void view_update(float rdt) {
#if defined(M3D) && !defined(SPIKE_HOST)
    upd_no++;
#endif
    update_frame(rdt);
    if (!replay_on) guard_motion(rdt * maxi(speed, 1));
}
static void update_frame(float rdt) {
    camera_frame_dt=clampf(rdt,0.001f,0.05f);
#ifdef SPIKE_NET
    if (replay_on && net_skipped(&M) && R.winner != view_me) { view_skips[2]++; replay_stop(); return; }
#endif
    if (replay_on) {
        const float t0 = replay_frames[replay_first].time, last = replay_frames[(replay_first + replay_length - 1) % REPLAY_N].time;
        if (!r3_models) {
            replay_time += rdt * 0.5f;
            if (t0 + replay_time > last + 0.18f) { replay_stop(); return; }
        } else {
            const Shot *s = shot_now();
            replay_time += rdt * s->speed;
            if (replay_wipe <= 0 && t0 + replay_time >= minf(last, replay_hit + s->to)) replay_wipe = WIPE_T * 2;      // 장면이 끝나면 팀 색 띠가 화면을 덮는 사이에 다음 각도로
            float w0 = replay_wipe; replay_wipe = maxf(0, replay_wipe - rdt);
            if (w0 > WIPE_T && replay_wipe <= WIPE_T) {
                if (replay_pass == 2 || replay_team < 0) { replay_stop(); return; }
                replay_pass++; s = shot_now(); replay_index = 0; replay_time = clampf(replay_hit + s->from - t0, 0, last - t0);
            }
        }
        float time = t0 + replay_time;
        while (replay_index + 1 < replay_length && replay_frames[(replay_first + replay_index + 1) % REPLAY_N].time <= time) replay_index++;
        return;
    }
    tm_ += rdt;
    caption_t += rdt;
    replay_wipe = maxf(0, replay_wipe - rdt);
    cheer = maxf(0, cheer - rdt * 0.6f);
    if (phase == PH_CUT) {
#if defined(__NDS__) && !defined(SPIKE_HOST)
        if (cut_hold) {
            if (task_busy()) return;
            if (cut_hold == 1) cut_opened(); else { cut_hold = 0; phase = cut_ret; }
            return;
        }
#endif
        cut_t += rdt;
        float len = cut3_on ? cut3_len() : cut_video ? (float)cutv->n / CUT_FPS : CUT_DUR;
        if (cut_t >= len) { phase = cut_ret; ui_hide_card(); if (cut_video) { cut_video = false; crowd_force = true; } if (cut3_on) {
            cut3_on = false; crowd_force = true;
#if defined(__NDS__) && !defined(SPIKE_HOST)
            phase = PH_CUT; cut_hold = 2; if (!task_start(cut3_end)) cut3_end();
#else
            cut3_end();
#endif
        } }
        return;
    }
    if (phase == PH_END || phase == PH_DECIDE) {
        update_players(rdt);
        if (phase == PH_DECIDE && decided && rally_ahead()) { decided = false; prepare_rally(false); phase = PH_SETUP; phase_t = 0; toss_t = -1; return; }
#ifdef SPIKE_NET
        if (phase == PH_DECIDE && net_on()) {      // 상대가 기다린다: 20초 안에 고르지 않으면 첫 카드로
            net_t += rdt;
            snprintf(banner[2], 72, "남은 시간 %d초", maxi(0, (int)ceilf(NET_THINK - net_t)));
            if (net_t >= NET_THINK) view_resolve(0);
        }
#endif
        return;
    }
    impact_t = maxf(0, impact_t - rdt);
    if (hitstop > 0) { hitstop -= rdt; return; }   // 타격 순간: 모든 움직임을 잠깐 멈춘다
    float dt = rdt * speed;
    phase_t += dt;
    ball_sq_t += dt;
    // 배속에서도 스프링·이동이 터지지 않게 1/15초 이하로 나눠서 (1/30초로 나누면 프레임이 한 번 밀린 2배속에서
    // 갱신이 두 배가 되고 → 또 밀리는 악순환으로 30fps에 갇혔다)
    { int n = (int)(dt / 0.07f) + 1; for (int k = 0; k < n; k++) update_players(dt / n); }
    switch (phase) {
    case PH_SETUP: update_setup(dt); break;
    case PH_PLAY: update_play(dt); break;
    case PH_AFTER: {
        update_after_ball(dt);
        after_react();
        if (phase_t >= AFTER_GO && phase_t - dt < AFTER_GO) after_gather();
        if (phase_t >= AFTER_GO) {
            for (int pi = 0; pi < MAX_ROSTER; pi++) { PState *st = &ps[!after_w][pi]; if (st->on && !st->leaving && (st->an == AN_NONE || after_sad(st->an))) st->ap = st->home; st = &ps[after_w][pi]; if (st->on && !st->leaving && st->an == AN_HIGH2 && st->at >= 0) st->ap = st->home; }   // 진 팀은 천천히, 이긴 팀은 손을 마주친 다음 제자리로
            after_meet();
        }
        if (phase_t >= AFTER_LIVE_TIME) {
            if (cut_queued) { start_cut(cut_w_kind, cut_w_team, cut_w_pi); return; }
            if (replay_queued) { replay_queued = false; replay_start(); return; }
            after_done();
        }
        break; }
    case PH_TIMEOUT:
        if (phase_t >= 3.4f) end_timeout();
        break;
    case PH_SUB:
        if (phase_t >= 2.6f) end_sub();
        break;
#ifdef SPIKE_NET
    case PH_WAIT: gate_tick(); break;
#endif
    case PH_SETBREAK:
#ifdef SPIKE_NET
        if (phase_t >= 3.2f && net_on()) { nbanner = 0; gate(true); break; }
#endif
        if (phase_t >= 3.2f && rally_ahead()) { nbanner = 0; nsubs = 0; prepare_rally(true); phase = PH_SETUP; phase_t = 0; toss_t = -1; }
        break;
    }
    V2 pb = p2(ball);
    for (int i = 5; i > 0; i--) { trail[i] = trail[i - 1]; trail_w[i] = trail_w[i - 1]; }
    trail[0] = pb; trail_w[0] = ball;
    if (ntrail < 6) ntrail++;
    // ── 중계 카메라 연출
    V3 bv = dt > 0.0001f ? v3((ball.x - ball_prev.x) / dt, (ball.y - ball_prev.y) / dt, (ball.z - ball_prev.z) / dt) : v3(0, 0, 0);
    ball_v = v3_lerp(ball_v, bv, 0.4f);
    ball_prev = ball;
    V3 bl = v3(ball.x + clampf(ball_v.x * 0.12f, -1.2f, 1.2f), ball.y, ball.z + clampf(ball_v.z * 0.12f, -1.0f, 1.0f));   // 공이 갈 곳
    V3 ft = v3(0, 0.6f, 4.5f);
    float zt = 1.0f, fs = 2.2f, cx = 99;      // cx: 카메라 가로 자리를 따로 정할 때
    switch (phase) {
    case PH_SETUP: {
        V3 sp = ps[R.serving][R.server].pos;
        // 걸어가고 공을 튕기는 동안에도 선 자리에 맞춘다: 가까운 쪽은 등 뒤에서 낮은 배율로, 먼 쪽은 더 당겨서
        const float u = serve_far(), d = side(R.serving) == 0 ? 1.0f : -1.0f;
        cx = serve_cam_x();
        if (toss_t < 0) { ft = v3(sp.x * 0.85f, 1.0f, sp.z * 0.7f + 1.4f); zt = 1.7f; }
        else { ft = v3(sp.x + d * lerpf(0.9f, 0.3f, u), 1.1f, sp.z * 0.9f + 0.4f); zt = lerpf(1.85f, 2.25f, u); fs = 2.4f; }   // 서브 루틴 클로즈업. 토스하기 0.8초 전부터는 serve_cam 이 맡는다
        break;
    }
    case PH_PLAY: {
        const Beat *cb = bi < R.nbeats ? &R.beats[bi] : 0;
        V3 target = cb ? cb->to : bl;
        // 중계 기본 앵글처럼 랠리 중에는 배율을 고정하고 좌우로만 천천히 따라간다 (2026-12-21 사용자 "조금 정신없긴해":
        // 접촉마다 배율을 바꿔 랠리당 3.5번 당겼다 풀었다 했다). 공이 화면 밖으로 나가려 할 때는 camera_keep_ball 이 맡는다.
        float look = lerpf(bl.x, target.x, 0.5f);
        ft = v3(clampf(look * CAM_PAN, -5.5f, 5.5f), CAM_EYE, lerpf(4.5f, lerpf(bl.z,target.z,0.5f), CAM_DEPTH));
        zt = CAM_ZOOM; fs = CAM_FOLLOW;
        // 높이 뜨는 공: 이 비행의 꼭대기가 들어올 만큼만 미리 살짝 넓힌다
        // 접촉마다 당겼다 풀지 않게 앞으로 아홉 번의 공까지 함께 본다 (랠리는 미리 계산되어 있다)
        static int fit_bi = -1, fit_no = -1; static float fit = CAM_ZOOM;
        if (fit_bi != bi || fit_no != M.rally_no) {
            fit_bi = bi; fit_no = M.rally_no; fit = rally_fit(bi);
        }
        zt = fit;
        break;
    }
    case PH_AFTER: {   // 득점한 쪽 세리머니로 다가간다
        int w = after_w;
        if (phase_t < 1.8f) { ft = v3(clampf(ball.x, -7.0f, 7.0f), 0.8f, lerpf(4.5f, clampf(ball.z, 0.5f, 8.5f), 0.7f)); zt = 1.6f; fs = 3.5f; }   // 먼저 공이 떨어져 튀는 곳. 멀리 나간 공은 코트 끝까지만 따라간다 (빈 바닥만 비치지 않게)
        else {   // 그다음 이긴 팀 세리머니, 굴러가는 공도 화면 안에 걸치게
            float cx = side(w) == 0 ? -4.0f : 4.0f;
            ft = v3(lerpf(cx, clampf(ball.x, -9.0f, 9.0f), 0.25f), 1.0f, 4.0f);
            zt = 1.8f; fs = 1.8f;
        }
        break;
    }
    case PH_SUB:
        if (nsubs > 0) { ft = v3(side(subs[0].team) == 0 ? -1.9f : 1.9f, 1.75f, -1.8f); zt = 2.3f; fs = 2.2f; }   // 20도 카메라에서 머리가 잘리지 않게 높여 본다
        break;
#ifdef SPIKE_NET
    case PH_WAIT:
        if (net_busy != 2) break;      // 상대 작전타임이면 상대 벤치를 비춘다
#endif
    // fall through
    case PH_TIMEOUT:
    case PH_DECIDE: {
        int t = phase == PH_TIMEOUT ? timeout_team : phase == PH_WAIT ? 1 - view_me : view_me;
        if (t < 0) t = 0;
        ft = v3(side(t) == 0 ? -6.0f : 6.0f, 1.0f, -1.2f);
        zt = 2.6f; fs = 1.8f;
        break;
    }
    default: break;
    }
    float camera_dt = minf(rdt, 0.05f);
    const bool serving = serve_cam(dt);
    sc.ease += dt;
    const float ease = (phase == PH_PLAY || phase == PH_AFTER) && sc.ease < SERVE_CAM_EASE ? sc.ease / SERVE_CAM_EASE : 1;
    float a = 1 - expf(-camera_dt * fs * ease);
    if (serving) focus.y = lerpf(focus.y, CAM_EYE, a);
    else {
        focus = v3_lerp(focus, ft, a);
        zt = minf(zt * ZOOM_K, 3.6f);   // 자세별 스프라이트 영역은 최대 160×128
        if (phase == PH_PLAY) zoom += clampf((zt-zoom)*(1-expf(-camera_dt*4.0f)), -camera_dt*1.2f, camera_dt*0.06f);   // 넓힐 때는 제때, 돌아올 때는 천천히 (랠리 중 당겼다 풀었다 하지 않게)
        else zoom += clampf((zt-zoom)*(1-expf(-camera_dt*4.0f)), -camera_dt*2.0f, camera_dt*1.2f);
        cam_x = lerpf(cam_x, cx < 99 ? cx : clampf(focus.x * 0.6f, -4.5f, 4.5f), 1 - expf(-camera_dt * (cx < 99 ? 3.0f : 7.0f) * ease));
        if (phase == PH_SETUP) {      // 서브 카메라가 이어받을 빠르기
            const float now[SC_N] = {focus.x, focus.z, zoom, cam_x};
            for (int i = 0; i < SC_N; i++) { sc.v[i] = (now[i] - sc.last[i]) / maxf(dt, 0.001f); sc.last[i] = now[i]; }
        }
    }
    bool live = phase == PH_PLAY || phase == PH_AFTER || (phase == PH_SETUP && toss_t >= 0);
    const float floor_k = phase == PH_SETUP && !serving ? 1 - 0.5f * serve_far() : 1;      // 먼 쪽 서버를 당겨 볼 때 코트 앞줄까지 붙들면 머리가 점수판에 닿는다
    cam_anchor += clampf((live ? floor_k : 0.0f) - cam_anchor, -camera_dt * 1.6f, camera_dt * (serving ? 0.7f : 1.6f));
    shake_amt = maxf(0, shake_amt - rdt * 18);
    if (phase == PH_PLAY && !replay_on) replay_record(dt);
}

// ─────────────────────────────── 그리기: 코트

static Col team_col(int t) { return col_rgb(M.teams[t].rgb); }

// 하이라이트 카메라용 다각형: 카메라 뒤와 화면 밖을 잘라 내고 그린다 (경기 카메라에서는 그럴 일이 없다)
typedef struct { float x, y, z, r, g, b; } CVx;
static int rc_clip(CVx *v, int n) {
    CVx o[12]; const float f = FOCAL * zoom, ox = SCR_CX + (CX - pf.x) * zoom, oy = SCR_CY + (CY - pf.y) * zoom;
    const float P[5][4] = {{0, 0, 1, -1.2f}, {f, 0, ox + 16, 0}, {-f, 0, 272 - ox, 0}, {0, -f, oy + 16, 0}, {0, f, 208 - oy, 0}};
    for (int k = 0; k < 5 && n > 0; k++) {
        float d[12]; bool cut = false;
        for (int i = 0; i < n; i++) { d[i] = P[k][0] * v[i].x + P[k][1] * v[i].y + P[k][2] * v[i].z + P[k][3]; cut |= d[i] < 0; }
        if (!cut) continue;
        int m = 0;
        for (int i = 0; i < n; i++) {
            int j = i + 1 < n ? i + 1 : 0;
            if (d[i] >= 0) o[m++] = v[i];
            if ((d[i] < 0) != (d[j] < 0) && m < 11) {
                float t = d[i] / (d[i] - d[j]); const CVx *a = &v[i], *b = &v[j];
                o[m++] = (CVx){lerpf(a->x, b->x, t), lerpf(a->y, b->y, t), lerpf(a->z, b->z, t), lerpf(a->r, b->r, t), lerpf(a->g, b->g, t), lerpf(a->b, b->b, t)};
            }
        }
        n = m > 9 ? 9 : m; memcpy(v, o, (size_t)n * sizeof(CVx));
    }
    return n;
}
static void rc_quad(const V3 p[4], const Col c[4], int alpha) {
    CVx v[12];
    for (int i = 0; i < 4; i++) { V3 w = to_view(p[i]); v[i] = (CVx){w.x, w.y, w.z, c[i].r, c[i].g, c[i].b}; }
    int n = rc_clip(v, 4);
    if (n < 3) return;
    V2 s[12]; Col k[12];
    for (int i = 0; i < n; i++) { float f = FOCAL / v[i].z; s[i] = v2(SCR_CX + (CX + v[i].x * f - pf.x) * zoom, SCR_CY + (CY - v[i].y * f - pf.y) * zoom); k[i] = (Col){(uint8_t)v[i].r, (uint8_t)v[i].g, (uint8_t)v[i].b}; }
    for (int i = 1; i + 1 < n; i += 2) {
        if (i + 2 >= n) r3_tri(s[0], s[i], s[i + 1], k[i], alpha);
        else if (alpha < 31) r3_quad(s[0], s[i], s[i + 1], s[i + 2], k[0], alpha);
        else r3_quad_g(s[0], s[i], s[i + 1], s[i + 2], k[0], k[i], k[i + 1], k[i + 2]);
    }
}
// 꼭짓점을 이웃 면끼리 나눠 쓴다 (FPU 가 없어 투영이 비싸다). near_: 화면 근처라 자르지 않고 그대로 보내도 된다 (칩이 화면 밖을 버린다)
typedef struct { V3 w; V2 s; Col c; bool near_; } RP;
HOT static RP rc_point(V3 p, Col c) {
    RP o = {p, {0, 0}, c, false}; V3 v = to_view(p);
    if (v.z > 1.2f) {
        float k = FOCAL * zoom / v.z; o.s = v2(SCR_CX + (CX - pf.x) * zoom + v.x * k, SCR_CY + (CY - pf.y) * zoom - v.y * k);
        o.near_ = o.s.x > -900 && o.s.x < 900 && o.s.y > -900 && o.s.y < 900;
    }
    return o;
}
HOT static void rc_face(const RP *a, const RP *b, const RP *c, const RP *d) {
    if (a->near_ && b->near_ && c->near_ && d->near_) {
        if ((a->s.x < VX0 && b->s.x < VX0 && c->s.x < VX0 && d->s.x < VX0) || (a->s.x > VX1 && b->s.x > VX1 && c->s.x > VX1 && d->s.x > VX1) || (a->s.y < 0 && b->s.y < 0 && c->s.y < 0 && d->s.y < 0) || (a->s.y > 192 && b->s.y > 192 && c->s.y > 192 && d->s.y > 192)) return;
        r3_quad_g(a->s, b->s, c->s, d->s, a->c, b->c, c->c, d->c); return;
    }
    V3 p[4] = {a->w, b->w, c->w, d->w}; Col k[4] = {a->c, b->c, c->c, d->c}; rc_quad(p, k, 31);
}
// 바닥·벽처럼 큰 면: DS 는 3D 칩의 원근에 맡기고, PC 는 위의 것을 그대로 쓴다
#ifdef SPIKE_HOST
typedef RP FP;
#define fl_point(x, y, z, c) rc_point(v3(x, y, z), c)
#define fl_face rc_face
#define fl_begin() ((void)0)
#define fl_layer() ((void)0)
#define fl_end() ((void)0)
#else
typedef GP FP;
#define fl_point r3_cam_point
#define fl_face r3_cam_face
#define fl_layer r3_cam_layer
#define fl_end r3_cam_end
static void fl_begin(void) {      // to_view() 와 proj() 의 셈을 한 묶음으로
    const float f = FOCAL * zoom, ox = (SCR_CX + (CX - pf.x) * zoom) / 128 - 1, oy = 1 - (SCR_CY + (CY - pf.y) * zoom) / 96, tz = 4.5f - rc.fx * rc.s - rc.fz * rc.c - vz_;
    const float X[4] = {rc.c, 0, -rc.s, rc.fz * rc.s - rc.fx * rc.c - cam_x}, Y[4] = {rc.s * sin_t, H_K * cos_t, rc.c * sin_t, tz * sin_t - vh_ * cos_t}, Z[4] = {rc.s * cos_t, -H_K * sin_t, rc.c * cos_t, tz * cos_t + vh_ * sin_t};
    float m[3][4];
    for (int i = 0; i < 4; i++) { m[0][i] = X[i] * f / 128 + Z[i] * ox; m[1][i] = Y[i] * f / 96 + Z[i] * oy; m[2][i] = Z[i]; }
    r3_cam_begin(m);
}
#endif
static bool rc_seg(V3 a, V3 b, V2 *p, V2 *q) {      // 선분을 화면 안으로 자른다
    V3 u = to_view(a), w = to_view(b); CVx v[12] = {{u.x, u.y, u.z}, {w.x, w.y, w.z}}; float t0 = 0, t1 = 1;
    const float f = FOCAL * zoom, ox = SCR_CX + (CX - pf.x) * zoom, oy = SCR_CY + (CY - pf.y) * zoom, P[5][4] = {{0, 0, 1, -1.2f}, {f, 0, ox + 16, 0}, {-f, 0, 272 - ox, 0}, {0, -f, oy + 16, 0}, {0, f, 208 - oy, 0}};
    for (int k = 0; k < 5; k++) {
        float d0 = P[k][0] * v[0].x + P[k][1] * v[0].y + P[k][2] * v[0].z + P[k][3], d1 = P[k][0] * v[1].x + P[k][1] * v[1].y + P[k][2] * v[1].z + P[k][3];
        if (d0 < 0 && d1 < 0) return false;
        if (d0 < 0) t0 = maxf(t0, d0 / (d0 - d1)); else if (d1 < 0) t1 = minf(t1, d0 / (d0 - d1));
    }
    if (t0 >= t1) return false;
    *p = p2(v3_lerp(a, b, t0)); *q = p2(v3_lerp(a, b, t1));
    return true;
}
static bool rc_line(V3 a, V3 b, V2 *p, V2 *q) {
    RP s = rc_point(a, (Col){0}), t = rc_point(b, (Col){0});
    if (!s.near_ || !t.near_) return rc_seg(a, b, p, q);
    *p = s.s; *q = t.s;
    return !((p->x < VX0 && q->x < VX0) || (p->x > VX1 && q->x > VX1) || (p->y < 0 && q->y < 0) || (p->y > 192 && q->y > 192));
}
static void quad3(V3 a, V3 b, V3 c, V3 d, Col col, int alpha) {
    if (rc.on && alpha >= 31) { RP p[4] = {rc_point(a, col), rc_point(b, col), rc_point(c, col), rc_point(d, col)}; rc_face(&p[0], &p[1], &p[2], &p[3]); return; }
    if (rc.on) { V3 p[4] = {a, b, c, d}; Col k[4] = {col, col, col, col}; rc_quad(p, k, alpha); return; }
    r3_quad(p2(a), p2(b), p2(c), p2(d), col, alpha);
}
static void line3(V3 a, V3 b, float w, Col col, int alpha) {
    V2 p, q;
    if (rc.on) { if (!rc_line(a, b, &p, &q)) return; } else { p = p2(a); q = p2(b); }
    r3_line(p.x, p.y, q.x, q.y, w, col, alpha);
}
// 바닥: 격자 꼭짓점을 한 번만 투영해서 사각형·코트 라인이 같이 쓴다 (FPU가 없어 투영이 비싸다: 약 230회 → 64회)
// 경기장 조명: 코트 가운데가 가장 밝고 바깥으로 갈수록 어두워진다. 네트 쪽에 반사광 띠
static Col lit(Col base, float x, float z, float amb) {
    float dx = x * 0.07f, dz = (z - 4.5f) * 0.11f;
    float k = amb + (1.0f - amb) * maxf(0.0f, 1.0f - (dx * dx + dz * dz));
    float sheen = maxf(0.0f, 1.0f - absf(z - 3.2f) * 0.35f) * maxf(0.0f, 1.0f - absf(x) * 0.08f) * 0.18f;   // 광택
    int r = (int)(base.r * k + 255 * sheen), g = (int)(base.g * k + 230 * sheen), bb = (int)(base.b * k + 200 * sheen);
    return (Col){(uint8_t)(r > 255 ? 255 : r), (uint8_t)(g > 255 ? 255 : g), (uint8_t)(bb > 255 ? 255 : bb)};
}
#ifdef SPIKE_HOST
#define FXI(v) ((int)((v) * R3_FX))
#else
#define FXI(v) f2q(v, 5)      // 같은 값 (R3_FX = 32)
#endif
static inline int16_t fx(float v) { int i = FXI(v); return (int16_t)(i > 32000 ? 32000 : i < -32000 ? -32000 : i); }
// 가로줄 두 개 사이의 칸들: 같은 줄의 점은 y 가 같아서 화면 밖 판정도 칸마다 x 두 개씩만 본다
HOT static void floor_row(const int16_t *x0, int y0, const int16_t *x1, int y1, int i, Col a, Col b, Col c, Col d) {
    if ((x0[i + 1] < VX0 * R3_FX && x1[i + 1] < VX0 * R3_FX) || (x0[i] > VX1 * R3_FX && x1[i] > VX1 * R3_FX)) return;
    int16_t q[8] = {x0[i], (int16_t)y0, x0[i + 1], (int16_t)y0, x1[i + 1], (int16_t)y1, x1[i], (int16_t)y1};
    r3_quad_gxy(q, a, b, c, d);
}
static bool row_out(int y0, int y1) { return (y0 < 0 && y1 < 0) || (y0 > 192 * R3_FX && y1 > 192 * R3_FX); }
// 경기장: 팀마다 바닥 색·무늬·광고판이 다르다 (관중석 그림은 bg_data)
enum { CP_ZONE = 1, CP_TILE = 2, CP_BAND = 4, CP_PLANK = 8, CP_OLD = 16, CP_EDGE = 32 };
// ZONE 3m 앞 구역만 다른 색 / TILE 3m 판 엇갈림 / BAND 바깥 바닥 색 띠 / PLANK 마루 이음매 / OLD 다른 종목의 바랜 선 / EDGE 코트를 두른 테
static const struct { uint8_t pat; uint32_t out, out2, court, mid, edge, ad[3], ad_line; uint8_t light[3]; } VENUE[VENUE_N] = {
    [VENUE_ARENA] = {CP_ZONE, 0x2a6e9c, 0, 0xe88440, 0xf09a58, 0, {0x24386e, 0x2c447f, 0x35508f}, 0x8fa8dc, {100, 100, 100}},
    [VENUE_RBT]   = {CP_PLANK | CP_OLD, 0xa06a3c, 0, 0xd2b48c, 0xd2b48c, 0, {0x4a3020, 0x553724, 0x4a3020}, 0xa98660, {118, 96, 72}},
    [VENUE_PNK]   = {CP_ZONE | CP_EDGE, 0x33285e, 0, 0x4a63b0, 0x6f86cc, 0xe4789c, {0x5a1f4a, 0x7d3067, 0x5a1f4a}, 0xf0a8c8, {118, 86, 112}},
    [VENUE_GRN]   = {CP_ZONE | CP_BAND, 0x1f7560, 0x2a8a70, 0xe8a050, 0xf2bc78, 0, {0x144a3c, 0x1a5a49, 0x216b57}, 0x8fd8bc, {80, 110, 100}},
    [VENUE_STW]   = {CP_TILE | CP_EDGE, 0x474f5c, 0, 0x4a78a8, 0x5a88b8, 0xd8743a, {0x2a303c, 0x343c4a, 0x2a303c}, 0xd8743a, {92, 98, 104}},
    [VENUE_HGE]   = {CP_ZONE, 0x7c8ca0, 0, 0xc49a4a, 0xd8b468, 0, {0x2a4478, 0x2a4478, 0x35508a}, 0xe8c84a, {98, 100, 106}},
    [VENUE_PN2]   = {CP_OLD | CP_EDGE, 0x6a5f86, 0, 0x9c98c4, 0x9c98c4, 0xd890b0, {0x4a4060, 0x4a4060, 0x5a4e74}, 0xd8c0dc, {108, 98, 112}},
    [VENUE_HBU]   = {CP_ZONE | CP_PLANK, 0x4a94c0, 0, 0xd8a868, 0xecca7c, 0, {0x2a5a8c, 0x33689c, 0x2a5a8c}, 0xf2d23c, {108, 116, 120}},
    [VENUE_FINAL] = {CP_ZONE | CP_EDGE, 0x1c2036, 0, 0xc84c2a, 0xe0683c, 0xd8a83c, {0x3a2c10, 0x4a3814, 0x3a2c10}, 0xf0c860, {112, 98, 82}},
    [VENUE_PAS]   = {CP_PLANK | CP_EDGE, 0x5c3a28, 0, 0xe2bd86, 0xe2bd86, 0xd8406e, {0x1f3a8e, 0x2a4cb4, 0x1f3a8e}, 0xfff0d8, {116, 104, 92}},   // 온천장: 편백 마루, 파란 포렴과 분홍 테두리
};
float view_crowd_level(void) {
    if (stage_on) return 0;
    if (phase == PH_CUT) return 0.12f;
    float up = phase == PH_PLAY && !replay_on ? minf(bi * 0.07f, 0.9f) : 0;      // 랠리가 이어질수록 달아오른다
    int hi = M.score[0] > M.score[1] ? M.score[0] : M.score[1];
    if (hi >= (M.set_no >= 5 ? 13 : 23)) up += 0.35f;                               // 세트 막판
    return minf((0.20f + 0.30f * VENUE_FILL[venue]) * (1 + 0.5f * cheer + up), 1);
}
void view_set_venue(int k) { venue = k < 0 || k >= VENUE_N ? 0 : k; }
static void arena_pal(void) {
    static const uint8_t FULL[3] = {100, 100, 100};
    const uint8_t *l = ARENA_OWN[venue] ? FULL : VENUE[venue].light;   // 자기 그림이 있으면 그대로, 없으면 중립 경기장을 조명만 바꿔서
    static uint16_t lit_pal[ARENA_N]; static int of = -1;      // 경기장이 바뀔 때만 셈한다 (함성 동안 석 장마다 부른다)
    for (int i = 0; of != venue && i < ARENA_N; i++) {
        uint16_t c = ARENA_PAL[venue][i];
        lit_pal[i] = (uint16_t)(mini(31, (c & 31) * l[0] / 100) | mini(31, (c >> 5 & 31) * l[1] / 100) << 5 | mini(31, (c >> 10 & 31) * l[2] / 100) << 10);
    }
    of = venue;
    for (int i = 0; i < ARENA_N; i++) BG_PALETTE[64 + i] = lit_pal[i];
}
HOTRAM static void draw_floor(void) {      // 한 장에 한 번 도는 긴 코드라 ITCM(5KB) 을 여러 번 도는 것들에 내준다
    static int16_t FOX[4][9], FCX[4][7], FOY[4], FCY[4]; V2 FC[7][4];   // 바깥 바닥 (x -40..40 8칸, z -5..13 3칸) / 코트 (x -9..9 3m 간격, z 0..9 3m 간격)
    // 같은 y·z 줄 위의 점은 깊이가 같아 화면 x가 월드 x에 정비례: 줄마다 양 끝 두 점만 투영하고 사이는 보간
    for (int k = 0; k <= 3; k++) {
        V2 a = p2(v3(-40, 0, -5.0f + 6.0f * k)), b = p2(v3(40, 0, -5.0f + 6.0f * k));
        {   // 소수 덧셈 대신 1/32 픽셀 정수로 등분
            int xa = FXI(a.x), xb = FXI(b.x);
            for (int i = 0; i <= 8; i++) { int v = xa + (xb - xa) * i / 8; FOX[k][i] = (int16_t)(v > 32000 ? 32000 : v < -32000 ? -32000 : v); }
            FOY[k] = fx(a.y);
        }
        V2 c = p2(v3(-9, 0, 3.0f * k)), d = p2(v3(9, 0, 3.0f * k));
        float st6 = (d.x - c.x) * (1 / 6.0f);
        for (int i = 0; i <= 6; i++) { FC[i][k] = v2(c.x + st6 * i, c.y); FCX[k][i] = fx(FC[i][k].x); }
        FCY[k] = fx(c.y);
    }
    Col out = col_hex(VENUE[venue].out), court = col_hex(VENUE[venue].court), mid = col_hex(VENUE[venue].mid), L = col_hex(0xf4f4f4);
    const int pat = VENUE[venue].pat;
    static Col CO[9][4], CO2[9][4], CC[7][4], CM[7][4], CE[7][2];   // 조명 색은 카메라와 무관: 경기장이 바뀔 때만 계산
    static int lit_venue = -1;
    if (lit_venue != venue) {
        for (int i = 0; i <= 8; i++)
            for (int k = 0; k <= 3; k++) {
                CO[i][k] = lit(out, -40.0f + 10.0f * i, -5.0f + 6.0f * k, 0.45f);
                CO2[i][k] = lit(col_hex(VENUE[venue].out2), -40.0f + 10.0f * i, -5.0f + 6.0f * k, 0.45f);
            }
        for (int i = 0; i <= 6; i++)
            for (int k = 0; k < 2; k++) CE[i][k] = lit(col_hex(VENUE[venue].edge), -9.9f + 3.3f * i, k ? 9.9f : -0.9f, 0.62f);
        for (int i = 0; i <= 6; i++)
            for (int k = 0; k <= 3; k++) {
                CC[i][k] = lit(court, -9.0f + 3.0f * i, 3.0f * k, 0.62f);
                CM[i][k] = lit(mid, -9.0f + 3.0f * i, 3.0f * k, 0.62f);
            }
        lit_venue = venue;
    }
    for (int k = 0; k < 3; k++)
        if (!row_out(FOY[k], FOY[k + 1]))
            for (int i = 0; i < 8; i++) {
                Col (*G)[4] = (pat & CP_BAND) && (i & 1) ? CO2 : CO;
                floor_row(FOX[k], FOY[k], FOX[k + 1], FOY[k + 1], i, G[i][k], G[i + 1][k], G[i + 1][k + 1], G[i][k + 1]);
            }
    // 코트 끝 벽 광고판 띠: 3m 판마다 다른 색, 아래 어둡고 위 밝게 (관중석 그림의 광고판과 같은 색 계열)
    {
        static const uint8_t ADC[6] = {0, 0, 1, 0, 0, 2};   // 어두운 띠 전광판: 선수 유니폼보다 튀지 않게
        V2 A = p2(v3(-30, 0, 13)), B = p2(v3(30, 0, 13)), At = p2(v3(-30, 0.9f, 13)), Bt = p2(v3(30, 0.9f, 13));
        int y0 = fx(A.y), y1 = fx(At.y), xa = FXI(A.x), wa = FXI(B.x - A.x), xb = FXI(At.x), wb = FXI(Bt.x - At.x);
        if (!row_out(y0, y1))
            for (int i = 0; i < 20; i++) {   // 한 판 = 3m, 이음매 0.1m (60m 를 600 으로 나눈 자리)
                int a0 = xa + wa * (i * 30) / 600, a1 = xa + wa * (i * 30 + 29) / 600, b0 = xb + wb * (i * 30) / 600, b1 = xb + wb * (i * 30 + 29) / 600;
                if ((a1 < VX0 * R3_FX && b1 < VX0 * R3_FX) || (a0 > VX1 * R3_FX && b0 > VX1 * R3_FX)) continue;
                int16_t q[8] = {(int16_t)a0, (int16_t)y0, (int16_t)a1, (int16_t)y0, (int16_t)b1, (int16_t)y1, (int16_t)b0, (int16_t)y1};
                Col c = col_hex(VENUE[venue].ad[ADC[i % 6]]);
                Col dk = (Col){(uint8_t)(c.r / 2), (uint8_t)(c.g / 2), (uint8_t)(c.b / 2)};
                r3_quad_gxy(q, dk, dk, c, c);
            }
        line3(v3(-40, 0.9f, 13), v3(40, 0.9f, 13), 1, col_hex(VENUE[venue].ad_line), 31);   // 위 테두리
    }
    if (pat & CP_EDGE) {   // 코트를 두른 0.9m 테: 코트보다 한 겹 큰 판을 먼저 깐다
        int16_t ex[2][7], ey[2];
        for (int k = 0; k < 2; k++) {
            V2 a = p2(v3(-9.9f, 0, k ? 9.9f : -0.9f)), b = p2(v3(9.9f, 0, k ? 9.9f : -0.9f));
            int xa = FXI(a.x), xb = FXI(b.x);
            for (int i = 0; i <= 6; i++) { int v = xa + (xb - xa) * i / 6; ex[k][i] = (int16_t)(v > 32000 ? 32000 : v < -32000 ? -32000 : v); }
            ey[k] = fx(a.y);
        }
        for (int i = 0; i < 6; i++) floor_row(ex[0], ey[0], ex[1], ey[1], i, CE[i][0], CE[i + 1][0], CE[i + 1][1], CE[i][1]);
    }
    for (int k = 0; k < 3; k++)
        if (!row_out(FCY[k], FCY[k + 1]))
            for (int i = 0; i < 6; i++) {
                Col (*G)[4] = (pat & CP_TILE) ? ((i + k) & 1 ? CM : CC) : (pat & CP_ZONE) && (i == 2 || i == 3) ? CM : CC;
                floor_row(FCX[k], FCY[k], FCX[k + 1], FCY[k + 1], i, G[i][k], G[i + 1][k], G[i + 1][k + 1], G[i][k + 1]);
            }
    if (pat & CP_PLANK) {   // 마루 이음매: 코트 색보다 조금 짙은 가는 선
        Col c = VENUE[venue].pat & CP_OLD ? col_hex(0x8a5a30) : col_hex(0xa88048);
        for (int i = 1; i < 6; i++) line3(v3(-9, 0, 1.5f * i), v3(9, 0, 1.5f * i), 0.5f, c, 9);
    }
    if (pat & CP_OLD) {    // 다른 종목의 바랜 선 (농구 자유투 구역·배드민턴)
        Col g = col_hex(0x3f8a6a), y = col_hex(0xe8d070);
        for (int e = -1; e <= 1; e += 2) {
            float in = p2(v3(e * 5.8f, 0, 6.3f)).x;
            if (in < VX0 || in > VX1) continue;   // 화면 밖 쪽은 재지 않는다
            line3(v3(e * 11.5f, 0, 2.7f), v3(e * 5.8f, 0, 2.7f), 0.7f, g, 13);
            line3(v3(e * 11.5f, 0, 6.3f), v3(e * 5.8f, 0, 6.3f), 0.7f, g, 13);
            line3(v3(e * 5.8f, 0, 2.7f), v3(e * 5.8f, 0, 6.3f), 0.7f, g, 13);
            line3(v3(e * 7.0f, 0, 0.6f), v3(e * 7.0f, 0, 8.4f), 0.6f, y, 11);
        }
    }
    // 엔드라인: 원근 투영에서도 직선은 직선이라 한 줄로 (조각내면 AA 비용이 6배)
    r3_line_aa(FC[0][0].x, FC[0][0].y, FC[6][0].x, FC[6][0].y, 1, L);
    r3_line_aa(FC[0][3].x, FC[0][3].y, FC[6][3].x, FC[6][3].y, 1, L);
    static const int LX_[5] = {0, 6, 3, 2, 4};   // 사이드라인 둘, 센터라인, 3m 라인 둘
    static const float LW_[5] = {1, 1, 1, 0.8f, 0.8f};
    for (int j = 0; j < 5; j++) r3_line_aa(FC[LX_[j]][0].x, FC[LX_[j]][0].y, FC[LX_[j]][3].x, FC[LX_[j]][3].y, LW_[j], L);
}

// 하이라이트 카메라의 바닥: 체육관을 상자로 보고, 카메라 쪽 벽은 없는 셈 친다. 관중석 그림은 벽 위에 맞춰 놓는다
static void __attribute__((noinline)) draw_floor_rc(void) {
    const float X0 = -15.5f, X1 = 15.5f, Z0 = -4.0f, Z1 = 13.0f;
    const Col out = col_hex(VENUE[venue].out), court = col_hex(VENUE[venue].court), mid = col_hex(VENUE[venue].mid), L = col_hex(0xf4f4f4); const int pat = VENUE[venue].pat;
    const float ex = rc.fx - rc.s * rc.dist, ez = rc.fz - rc.c * rc.dist;      // 카메라 자리
    const bool wall[4] = {ez < Z1, ez > Z0, ex < X1, ex > X0};
    const float x0 = wall[3] ? X0 : X0 - 12, x1 = wall[2] ? X1 : X1 + 12, z0 = wall[1] ? Z0 : Z0 - 12, z1 = wall[0] ? Z1 : Z1 + 12;
    static Col OC[5][4], CC_[7][4], CM_[7][4], EC[4][2]; static int key = -1; int nk = venue * 16 + wall[0] + wall[1] * 2 + wall[2] * 4 + wall[3] * 8;      // 조명 색은 경기장과 보이는 벽이 바뀔 때만
    if (key != nk) {
        key = nk;
        for (int i = 0; i < 5; i++) for (int j = 0; j < 4; j++) OC[i][j] = lit(out, lerpf(x0, x1, i / 4.0f), lerpf(z0, z1, j / 3.0f), 0.45f);
        for (int i = 0; i < 7; i++) for (int j = 0; j < 4; j++) { CC_[i][j] = lit(court, -9.0f + 3 * i, 3.0f * j, 0.62f); CM_[i][j] = lit(mid, -9.0f + 3 * i, 3.0f * j, 0.62f); }
        for (int i = 0; i < 4; i++) for (int j = 0; j < 2; j++) EC[i][j] = lit(col_hex(VENUE[venue].edge), -9.9f + 6.6f * i, j ? 9.9f : -0.9f, 0.62f);
    }
    fl_begin(); fl_layer();
    {
        FP g[5][4]; float gx[5], gz[4];
        for (int i = 0; i < 5; i++) gx[i] = lerpf(x0, x1, i / 4.0f);
        for (int j = 0; j < 4; j++) gz[j] = lerpf(z0, z1, j / 3.0f);
        for (int i = 0; i < 5; i++) for (int j = 0; j < 4; j++) g[i][j] = fl_point(gx[i], 0, gz[j], OC[i][j]);
        for (int i = 0; i < 4; i++) for (int j = 0; j < 3; j++) fl_face(&g[i][j], &g[i + 1][j], &g[i + 1][j + 1], &g[i][j + 1]);
    }
    float low = -30;      // 벽 윗선이 화면에서 가장 낮은 곳: 그 위로 관중석이 보인다
    fl_layer();
    for (int w = 0; w < 4; w++) {
        if (!wall[w]) continue;
        int n = w < 2 ? 10 : 6; FP lo, hi; static const uint8_t ADC[6] = {0, 0, 1, 0, 0, 2};
        for (int i = 0; i <= n; i++) {
            float u = i / (float)n; V3 a = w < 2 ? v3(lerpf(X0, X1, u), 0, w ? Z0 : Z1) : v3(w == 2 ? X1 : X0, 0, lerpf(Z0, Z1, u));
            FP l1 = fl_point(a.x, 0, a.z, out), h1 = fl_point(a.x, 0.9f, a.z, out);
            if (i > 0) {
                Col c = col_hex(VENUE[venue].ad[ADC[(i - 1) % 6]]), d = col_mul(c, 0.5f);
                lo.c = l1.c = d; hi.c = h1.c = c; fl_face(&lo, &l1, &h1, &hi);
            }
            lo = l1; hi = h1;
        }
    }
    if (pat & CP_EDGE) {
        FP g[4][2];
        fl_layer();
        for (int i = 0; i < 4; i++) for (int j = 0; j < 2; j++) g[i][j] = fl_point(-9.9f + 6.6f * i, 0, j ? 9.9f : -0.9f, EC[i][j]);
        for (int i = 0; i < 3; i++) fl_face(&g[i][0], &g[i + 1][0], &g[i + 1][1], &g[i][1]);
    }
    fl_layer();
    {
        FP g[7][4];
        for (int i = 0; i < 7; i++) for (int j = 0; j < 4; j++) g[i][j] = fl_point(-9.0f + 3 * i, 0, 3.0f * j, CC_[i][j]);
        for (int i = 0; i < 6; i++) for (int j = 0; j < 3; j++) {
            bool md = (pat & CP_TILE) ? (i + j) & 1 : (pat & CP_ZONE) && (i == 2 || i == 3); FP *q[4] = {&g[i][j], &g[i + 1][j], &g[i + 1][j + 1], &g[i][j + 1]}; static const uint8_t DI[4] = {0, 1, 1, 0}, DJ[4] = {0, 0, 1, 1};
            for (int k = 0; k < 4; k++) q[k]->c = md ? CM_[i + DI[k]][j + DJ[k]] : CC_[i + DI[k]][j + DJ[k]];
            fl_face(q[0], q[1], q[2], q[3]);
        }
    }
    const float lw = 0.045f;
    fl_layer();
    for (int k = 0; k < 7; k++) {      // 엔드라인·사이드라인 둘씩, 센터라인, 3m 라인 둘
        static const float LX[5] = {-9, -3, 0, 3, 9}; const float x = k < 2 ? 0 : LX[k - 2], ax = k < 2 ? 9 : lw, z = k < 2 ? 9.0f * k : 0;
        const float a = k < 2 ? z - lw : 0, b = k < 2 ? z + lw : 9;
        FP p[4] = {fl_point(x - ax, 0, a, L), fl_point(x + ax, 0, a, L), fl_point(x + ax, 0, b, L), fl_point(x - ax, 0, b, L)}; fl_face(&p[0], &p[1], &p[2], &p[3]);
    }
    fl_end();
    for (int w = 0; w < 4; w++) {      // 벽 윗선: 관중석 그림이 이 선 위에 놓이므로 화면 자리를 셈한다
        if (!wall[w]) continue;
        const int n = w < 2 ? 10 : 6; RP hi;
        for (int i = 0; i <= n; i++) {
            const float u = i / (float)n; const RP h1 = rc_point(w < 2 ? v3(lerpf(X0, X1, u), 0.9f, w ? Z0 : Z1) : v3(w == 2 ? X1 : X0, 0.9f, lerpf(Z0, Z1, u)), L);
            if (i > 0) {
                V2 s = hi.s, t = h1.s; bool on = hi.near_ && h1.near_ ? !((s.x < VX0 && t.x < VX0) || (s.x > VX1 && t.x > VX1)) : rc_seg(hi.w, h1.w, &s, &t);
                if (on) {
                    r3_line(s.x, s.y, t.x, t.y, 1, col_hex(VENUE[venue].ad_line), 31);
                    float ax = clampf(s.x, VX0, VX1), bx = clampf(t.x, VX0, VX1), dx = t.x - s.x, m = absf(dx) > 0.5f ? (t.y - s.y) / dx : 0;      // 화면 안에 보이는 부분의 높이만 본다
                    low = maxf(low, maxf(s.y + (ax - s.x) * m, s.y + (bx - s.x) * m));
                }
            }
            hi = h1;
        }
    }
    rc.bz = maxf(1.35f, low / 114.0f); rc.by = 117.0f - low / rc.bz; rc.bx = (256 - 256 / rc.bz) * (0.5f + 0.5f * rc.s);
}
static V3 foot_p[2][MAX_ROSTER];   // 그림자에서 투영한 발 위치: 땅에 있는 선수는 draw_player가 다시 쓴다 (FPU가 없어 투영이 비싸다)
// 네트 앞 블로커는 지우지 않는다: 둘이 막았는데 다시보기에서는 한 명만 뜬 것처럼 보였다 (2026-12-27 사용자)
static bool rc_near(V3 p) { return rc.on && depth_of(p) < (replay_pass < 2 && absf(p.x) < 1.9f ? minf(2.2f, rc.dist - rc.near_) : rc.dist - rc.near_); }      // 카메라 바로 앞을 막는 선수는 그리지 않는다
HOT static void draw_shadows(void) {
    int seen = 0;
    for (int t = 0; t < 2; t++)
        for (int pi = 0; pi < MAX_ROSTER; pi++) {
            if (!ps[t][pi].on) continue;
            V3 f = foot_p[t][pi] = proj(v3(ps[t][pi].pos.x, 0, ps[t][pi].pos.z));
            seen += f.x + 1.6f * f.z > VX0 && f.x - 1.6f * f.z < VX1;
            if (rc.on && (f.x < VX0 - 40 || f.x > VX1 + 40 || f.y < -20 || f.y > 230 || rc_near(ps[t][pi].pos))) continue;
#if defined(M3D) && defined(SPIKE_HOST)
            if (r3_models) continue;          // PC 판: draw_player 가 선수 모습 그대로의 그림자를 끼운다
#endif
            // 떠오르면 작고 옅어지고, 몸을 날리면 몸 길이만큼 길게 (2026-12-22 사용자 "그림자 처리가")
            const PState *s = &ps[t][pi];
            float jy = s->jt >= 0 ? jump_curve(s->jt / JUMP_DUR) * s->jh : 0, k = 1 - 0.35f * clampf(jy, 0, 1);
#if defined(M3D) && !defined(SPIKE_HOST)
            if (jy == 0 && !diving_anim(s->an)) {      // 거의 모든 선수: 아래와 같은 값을 정수로 (반 픽셀에 맞춘 크기, 픽셀에 맞춘 자리)
                const int z = f2q(f.z, 16), rx = (mulsh(z, 41943, 16) + 32768) >> 16, ry = (mulsh(z, 14418, 16) + 32768) >> 16;      // 반 픽셀 단위: 0.32·z·2, 0.11·z·2
                if (rx > 0) r3_ellipse_i((f2q(f.x, 12) + 2048) >> 12 << 5, (f2q(f.y, 12) + 2048) >> 12 << 5, rx << 4, ry << 4, rx > 12 ? 12 : 8, col_hex(0x140a18), 11);
                continue;
            }
#endif
            bool lie = diving_anim(s->an) && s->at > -0.12f && s->at < (s->an == AN_DIVEROLL ? 1.05f : 0.9f);
            float dir = (side(t) == 0) == (s->facing < 3 || s->facing > 5) ? 1.0f : -1.0f, off = lie ? 0.18f * dir * cosf(s->yaw) * f.z : 0;
            r3_ellipse(roundf(f.x + off), roundf(f.y), roundf((lie ? 0.78f - 0.40f * absf(sinf(s->yaw)) : 0.32f) * k * f.z * 2) * 0.5f, roundf((lie ? 0.14f : 0.11f) * k * f.z * 2) * 0.5f, col_hex(0x140a18), (int)(11 - 4 * clampf(jy, 0, 1)));
        }
#if defined(M3D) && defined(SPIKE_HOST)
    if (r3_models) r3_shadow_mark();
#elif defined(M3D)
    r3_live_expect(seen);
#endif
    (void)seen;
    if (phase != PH_SETBREAK) {
        V3 g = proj(v3(ball.x, 0, ball.z));
        float hk = clampf(ball.y / 4, 0, 1);
        r3_ellipse(g.x, g.y, 0.15f * g.z * (0.85f + 0.5f * hk), 0.055f * g.z * (0.85f + 0.5f * hk), col_hex(0x000000), (int)clampf(16 - ball.y * 3, 3, 16));
    }
}

static void line3_aa(V3 a, V3 b, float w, Col col) { V2 p, q; if (rc.on) { if (!rc_line(a, b, &p, &q)) return; } else { p = p2(a); q = p2(b); } r3_line_aa(p.x, p.y, q.x, q.y, w, col); }

HOT static void draw_net(void) {
    float nh = 2.24f;
    Col post = col_hex(0xc9ccd6);
    line3_aa(v3(0, 0, -0.7f), v3(0, nh + 0.2f, -0.7f), 1.6f, post);
    line3_aa(v3(0, 0, 9.7f), v3(0, nh + 0.2f, 9.7f), 1.6f, post);
    quad3(v3(0, nh, 0), v3(0, nh, 9), v3(0, nh - 1, 9), v3(0, nh - 1, 0), col_hex(0x0a0c14), rc.on ? 6 : 15);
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

// 달려가던 선수가 받는 자세로 바뀌는 때(닿기 몇 초 전). 3D 판은 앞 자세에서 이어지는 0.1초와 몸을 트는 시간이 필요하다:
// 0.035초 전에 바꾸면 공이 닿을 때 팔이 아직 덜 나와 있었다 (2026-12-27 사용자 "타격이랑 미묘하게 빗나간듯")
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

#ifdef M3D_VERT
// 위아래로 걷고 뛰는 그림 (DS). PC 는 모델을 돌리므로 0. 화면 세로로 1.6배 넘게 기울면 바꾸고 1배 밑이면 돌아온다
static int gait_vert(PState *st) {
    if (r3_models) return st->gait_vert = 0;
    float x = absf(st->vx), z = absf(st->vz);
    if (z > x * (st->gait_vert ? 1.0f : 1.6f) && z > 0.3f) st->gait_vert = st->vz > 0 ? 1 : 2;
    else if (z < x) st->gait_vert = 0;
    return st->gait_vert;
}
#endif
static int walk_frame_at(float distance,bool backward) {
#ifdef M3D
    return m3_loop(M3_WALK, (backward?-distance:distance)/M3_WALK_M);
#endif
    static const int frames[14]={FR_WALK0,FR_WALK0_WALK1,FR_WALK1,FR_WALK1_WALK2,FR_WALK2,FR_WALK2_WALK3,FR_WALK3,
                                 FR_WALK4,FR_WALK4_WALK5,FR_WALK5,FR_WALK5_WALK6,FR_WALK6,FR_WALK6_WALK7,FR_WALK7};
    return frames[step14_at(distance,1.08f,backward)];
}

static bool walking_frame(int f) {
#ifdef M3D
    if(m3_in(f,M3_WALK) || m3_in(f,M3_CARRY)) return true;
#endif
#ifdef M3D_VERT
    if(m3_in(f,M3_WALK_UP) || m3_in(f,M3_WALK_DN)) return true;
#endif
    switch(f) {
    case FR_WALK0:case FR_WALK1:case FR_WALK2:case FR_WALK3:
    case FR_WALK4:case FR_WALK5:case FR_WALK6:case FR_WALK7:
    case FR_WALK0_WALK1:case FR_WALK1_WALK2:case FR_WALK2_WALK3:
    case FR_WALK4_WALK5:case FR_WALK5_WALK6:case FR_WALK6_WALK7:return true;
    default:return false;
    }
}

// 공을 받은 뒤 다리를 펴고 일어서서 걸음을 뗄 수 있는 때 (초).
// 닿고 0.1초 만에 달리기로 바꿔 쪼그린 몸이 단번에 56cm 솟던 것 (2026-12-29 사용자 "낮은 리시브 디그 하고 비정상적인 움직임")
static float up_at(int an) {
#ifdef M3D
    int c = M3_OF[an];
    // 엔진이 "받은 선수가 토스까지 닿나"(toss_need, 규격 E8)를 셈할 때 쓰는 값과 같아야 한다: 여기서 늦게 풀면 엔진이 닿는다고 본 선수가 화면에서는 못 닿는다.
    // 그래서 숫자를 여기 적지 않고 engine.h 의 이름을 쓴다 (낮게 0.40초, 한 무릎 0.50초, 높게 막아 올리기 0.24초, 보통 리시브 0.22초)
    return c == M3_LUNGE ? LUNGE_POST : c == M3_DIGKNEE ? RISE_DIG_LOW : c == M3_PASSLOW ? RISE_PASS_LOW : c == M3_DIGHIGH ? RISE_DIG : c == M3_PASS ? RISE_PASS : 0.16f;
#else
    return an == AN_DIGSIDE ? LUNGE_POST : 0.10f;
#endif
}
HOTRAM static int pick_frame(int t, int pi, PState *st, bool *flip) {
    if (replay_on) {
        const ReplayPlayer *p = &replay_frames[(replay_first + replay_index) % REPLAY_N].players[t][pi];
#if defined(M3D)
        m3_now = p->now;
#endif
        *flip = p->flip; return p->frame;
    }
    *flip = side(t) == 1;    // 기본: 네트를 본다 (팀0 오른쪽, 팀1 왼쪽)
    float sp = sqrtf(st->vx * st->vx + st->vz * st->vz);
    float motion_speed=maxf(sp,st->cs);
    if(phase==PH_SETUP && t==R.serving && pi==R.server && toss_t<0 && feed_u>=1) {
        // 공을 든 양팔은 고정하고 전용 보행 주기만 진행한다. 공도 이 프레임의 받침점에 붙인다.
        if((side(t)==0?-st->vx:st->vx)>0.1f) *flip=!*flip;
        st->gait_moving = sp >= 0.22f;
#ifdef M3D
        return sp<0.22f ? M3_HOLD : m3_loop(M3_CARRY, st->dist/M3_WALK_M);
#endif
        static const int CARRY[14]={FR_CARRY0,FR_CARRY0_CARRY1,FR_CARRY1,FR_CARRY1_CARRY2,FR_CARRY2,FR_CARRY2_CARRY3,FR_CARRY3,
                                    FR_CARRY4,FR_CARRY4_CARRY5,FR_CARRY5,FR_CARRY5_CARRY6,FR_CARRY6,FR_CARRY6_CARRY7,FR_CARRY7};
        return sp<0.22f ? FR_CARRY2 : CARRY[step14_at(st->dist,1.12f,false)];
    }
    const bool plan = phase == PH_PLAY && (st->pre_on || st->appr);      // 곧 뛰어서 때릴 선수 (도움닫기 시작 자리로 물러나거나 달려 들어오는 중)
    V3 move_target=st->run?(st->pre_on?st->pre:st->to):st->home;
    float remaining=absf(move_target.x-st->pos.x)+absf(move_target.z-st->pos.z);
    bool migrating=motion_speed>0.2f && remaining>0.04f;
    // 갈 길이 남았으면 아직 발을 떼기 전이어도 받는 자세를 미리 비치지 않는다 (받는 자세 → 걷기 → 받는 자세로 깜빡였다)
    bool moving_receive=receiving_anim(st->an) && ((st->at< (st->an==AN_DIGSIDE ? -LUNGE_PRE : -RCV_EARLY) && (migrating || remaining>0.3f)) || (migrating && st->at>up_at(st->an)-0.02f));
    // 도움닫기 시작 자리로 물러나거나 거기서 기다리는 동안은 때리는 동작(제자리 도움닫기 걸음)을 미리 틀지 않는다: 달려 들어올 때부터 튼다
    if (st->an && !moving_receive && st->at >= an_start(st->an) && !(st->pre_on && phase == PH_PLAY && st->at < -0.36f)) {
#ifdef M3D
        if (M3_OF[st->an] >= 0) return m3_frame(st->an, st->facing, st->at, flip);
#endif
        const AnimDef *d = &ADEF[st->an];
        int f = d->k[0].f;
        for (int i = 0; i < d->n; i++) if (st->at >= d->k[i].t) f = d->k[i].f;
        // 도움닫기 첫 자세에서 아직 달리고 있으면 달리기 동작을 이어 간다
        bool upright_recovery=(f==FR_READY0 || f==FR_IDLE0) && migrating;
        if(!upright_recovery && !(f==FR_APPR0 && sp>2.0f && st->jt<0))return dir_frame(f,st->facing,flip);
    }
#ifdef M3D
    if (phase == PH_SETUP && t == R.serving && pi == R.server && toss_t >= 0) { int a, b; return serve_pre(&M.teams[t].roster[pi], toss_t, &a, &b); }
#else
    if (phase == PH_SETUP && t == R.serving && pi == R.server && toss_t >= 0 && bounce_frame) return BOUNCE_FR;
#endif
    bool was_moving=st->gait_moving;
    st->gait_moving=motion_speed>(was_moving?0.12f:0.28f);
    if (st->gait_moving && !was_moving) st->gait_back = remaining < 2.0f;
    if (plan) st->gait_back = true;      // 때리러 갈 선수는 얼마를 물러나든 네트와 공을 본 채 뒷걸음·옆걸음으로 간다 (규격 N10)
    if (st->gait_moving) {
        float away = side(t) == 0 ? -st->vx : st->vx;
        if(away>0.45f)st->gait_away=true;
        else if(away< -0.45f)st->gait_away=false;
#ifdef M3D
        if(st->dash && st->an && st->at<0){st->gait_kind=2;st->gait_back=false;}      // 튀어 나가는 첫걸음부터 달리기 그림
        else
#endif
        if(st->gait_kind==2 && sp<2.7f)st->gait_kind=1;
        if(st->gait_kind==1 && sp<2.0f)st->gait_kind=0;
        if(st->gait_kind==0 && sp>2.4f)st->gait_kind=1;
        if(st->gait_kind==1 && sp>3.3f)st->gait_kind=2;
        if(st->gait_kind>(st->gait_side ? 1 : 0) && !plan)st->gait_back=false;      // 돌아서 뛰기 시작했으면 느려져도 다시 뒤집지 않는다
        bool urgent=st->an!=AN_NONE && st->at<0;
        bool in_play = defensive_wait(t,st) || urgent;
#ifdef M3D
        // 수비하며 옆으로 옮길 때는 등을 돌리지 않고 옆걸음으로 따라간다 (중계 화면: 네트 앞 블로커와 후위 모두)
        st->gait_side = (defensive_wait(t,st) || (phase == PH_PLAY && st->gait_back)) && !urgent && st->gait_kind<2 && absf(st->vz) > absf(st->vx) * (st->gait_side ? 0.8f : 1.4f);
        if (st->gait_side) return m3_loop(st->vz > 0 ? M3_SIDE_F : M3_SIDE_N, st->dist/M3_SIDE_M);
#endif
#ifdef M3D_VERT
        int gv = gait_vert(st);
        if (gv) {
            if(st->gait_away)*flip=!*flip;
            return st->gait_kind==0 ? m3_loop(M3_WALK_UP+gv-1, st->dist/M3_WALK_M) : m3_loop(M3_JOG_UP+gv-1, st->dist/M3_JOG_M);
        }
#endif
        // 경기 중이어도 급한 접촉·수비가 아닌 느린 자리 이동은 팔을 풀고 걷는다.
        in_play |= phase == PH_PLAY && st->gait_back;      // 랠리 중 짧은 물러남은 네트를 본 채 뒷걸음으로
        if(!in_play && st->gait_kind==0) {
            if(st->gait_away)*flip=!*flip;
            return walk_frame_at(st->dist,false);
        }
        // 옆걸음·블로킹 이동 대체 그림은 손을 모은 정지 자세라 이동에 쓰지 않는다.
        // 별도 이동 원화가 생기기 전까지는 이동 방향과 속도에 맞는 보행을 사용한다.
        if(in_play && st->gait_back && st->gait_away && (st->gait_kind==0 || plan))return walk_frame_at(st->dist,true);      // 도움닫기 시작 자리로는 빠른 뒷걸음(BACK_MAX)까지
        if(st->gait_away)*flip=!*flip;
        if(st->gait_kind==0)return walk_frame_at(st->dist,false);
        if(st->gait_kind==1) {
#ifdef M3D
            return m3_loop(M3_JOG, st->dist/M3_JOG_M);
#endif
            static const int JOG[6]={FR_JOG0,FR_JOG1,FR_JOG2,FR_JOG3,FR_JOG4,FR_JOG5};
            return JOG[(int)(st->dist/0.20f)%6];
        }
#ifdef M3D
        return m3_loop(M3_RUN, st->dist/M3_RUN_M);
#endif
        static const int RUN[12]={FR_RUN0,FR_RUN0_RUN4,FR_RUN4,FR_RUN4_RUN1,FR_RUN1,FR_RUN1_RUN2,FR_RUN2,FR_RUN2_RUN5,FR_RUN5,FR_RUN5_RUN3,FR_RUN3,FR_RUN3_RUN0};
        return RUN[(int)(st->dist/0.19f)%12];
    }
    st->gait_kind=0;
    // 접촉 준비가 시작되기 전에는 손을 벌려 둔다. 손을 모으는 단계는 동작 표에서만 부른다.
#ifdef M3D
    {   // 서 있는 동안: 선수마다 박자를 어긋나게
        float beat = tm_ * (0.86f + (pi * 7 + t * 3) % 6 * 0.055f) + (pi * 0.618f + t * 0.31f) * 1.5f;      // 빠르기도 시작도 달라 같은 박자로 들썩이지 않는다 (규칙 G5)
        if(receiving_anim(st->an) && st->at<0) return m3_loop(M3_WAIT, beat/1.5f);
        if(defensive_wait(t,st)) {
            if(absf(st->pos.x)>=1.6f) return m3_loop(M3_WAIT, beat/1.5f);
            // 네트 앞: 상대가 공격하러 들어올 때만 손을 올리고, 그 전에는 팔을 늘어뜨린 채 공을 본다
            return phase==PH_PLAY && R.beats[bi].kind==BK_ATTACK ? m3_loop(M3_NETUP, beat) : m3_loop(M3_NETWAIT, beat/1.8f);
        }
        // 랠리 중에는 공을 안 다루는 선수도 무릎을 굽히고 공을 좇는다 (공격하는 쪽 커버 포함). 편하게 서는 건 공이 죽었을 때만
        if(phase==PH_PLAY) return m3_loop(M3_NETWAIT, beat/1.8f);
#ifdef M3D_FOCUS
        {   // 서브를 기다릴 때는 정면에 집중한다. 점수가 난 뒤에는 허리에 손 얹고 쉬는 선수와 허벅지를 짚고 숨 고르는 선수가 섞인다
            int k=(pi*5+t*3)%3;
            if(phase==PH_SETUP) return m3_loop(k==1 ? M3_FOCUS2 : M3_FOCUS, beat/3.6f);
            if(phase==PH_AFTER) {
                if((st->an && st->at<0) || (t==after_w && phase_t>AFTER_GO)) return m3_loop(M3_NETWAIT, beat/1.8f);      // 반응하기 직전까지는 공을 보던 자세 그대로. 짝을 기다리는 이긴 팀도
                k=after_rank[t][pi]%3;
                return m3_loop(k==0 ? M3_IDLE : k==1 ? M3_FOCUS2 : M3_FOCUS, beat/3.6f);
            }
        }
#endif
        return m3_loop(M3_IDLE, beat/3.6f);
    }
#endif
    if(receiving_anim(st->an) && st->at<0) return dir_frame(FR_DIG0,st->facing,flip);
    if(defensive_wait(t,st)) return absf(st->pos.x)<1.6f ? FR_BLOCKREADY : FR_DIG0;
    return FR_IDLE0;
}

#if defined(M3D) && !defined(SPIKE_HOST)
static struct { uint32_t no; float now; int f; bool flip; } picked[2][MAX_ROSTER];      // 다시보기에 적느라 고른 장면: 같은 장을 그릴 때 그대로 쓴다
#endif
static void replay_record(float dt) {
    if (!replay_frames) return;
    replay_clock += dt;
#if defined(M3D) && !defined(SPIKE_HOST)
    static float since; since += dt;      // 초당 60장으로 갈 때도 다시보기는 30장으로 적는다: 2.2초를 담을 자리가 그만큼이고, 셈도 반으로 준다
    if (since < 0.025f && bi < R.nbeats && bt < R.beats[bi].dur) return;      // 공이 닿는 마지막 장면은 빠뜨리지 않는다
    since = 0;
#endif
    ReplayFrame *f = &replay_frames[replay_write];
    f->time = replay_clock; f->ball = ball; f->zoom = zoom; f->cam = cam_x;
    f->ball_angle=ball_ang;f->ball_axis=ball_axis;
    for (int t=0;t<2;t++) for (int i=0;i<MAX_ROSTER;i++) {
        PState *p=&ps[t][i]; ReplayPlayer *r=&f->players[t][i]; bool flip;
#if defined(M3D) && !defined(SPIKE_HOST)
        if (!p->on) { r->on = false; r->pos = p->pos; r->jump = 0; continue; }      // 코트에 없는 선수는 고르지 않는다
#endif
        r->pos=p->pos; r->on=p->on; r->jump=p->jt>=0?jump_curve(p->jt/JUMP_DUR)*p->jh:0;
#ifdef M3D
        m3_now = -1;
#endif
        r->frame=pick_frame(t,i,p,&flip); r->flip=flip;
#ifdef M3D
        r->now = m3_now; r->turn = p->turn;
#ifndef SPIKE_HOST
        picked[t][i].no = upd_no; picked[t][i].now = m3_now; picked[t][i].f = r->frame; picked[t][i].flip = flip;
#endif
#endif
    }
    replay_write=(replay_write+1)%REPLAY_N; if(replay_count<REPLAY_N) replay_count++;
}
int view_skips[3];
// 2026-12-27 사용자 "하이라이트는 득점한 쪽에서만 건너띌수 있게": 온라인에서 득점한 쪽이 넘기면 두 화면이 같이 넘어간다. 혼자 할 때는 언제나 넘길 수 있다
bool view_replay_skip(void) {
    if (!replay_on) return true;
#ifdef SPIKE_NET
    if (net_on()) {
        if (R.winner != view_me) { view_skips[1]++; return false; }
        view_skips[0]++; net_skip(&M);
    }
#endif
    replay_stop();
    return true;
}
static void replay_start(void) {
    replay_first=(replay_write-replay_count+REPLAY_N)%REPLAY_N;
    float end=replay_frames[(replay_write+REPLAY_N-1)%REPLAY_N].time;
    while(replay_count>1 && replay_frames[replay_first].time<end-2.2f) { replay_first=(replay_first+1)%REPLAY_N; replay_count--; }
    replay_length=replay_count; replay_index=0; replay_time=0; replay_pass=0; replay_no++;
    replay_wipe=WIPE_T;
    if(r3_models && replay_team>=0) replay_time=maxf(0, replay_hit+shot_now()->from-replay_frames[replay_first].time);
    replay_live_focus=focus; replay_live_zoom=zoom; replay_live_cam=cam_x; replay_on=true;
#if defined(M3D) && !defined(SPIKE_HOST)
    task_finish();
    if (replay_team >= 0) hero_load();      // 벌써 읽었으면 바로 돌아온다
#endif
}

// 프레임 풀기: 롬에는 LZ 압축. 푼 그림은 실제 크기만큼만 차례로 쌓아 두고(고리 모양 저장소), 꽉 차면 가장 오래된 것부터 덮는다.
// 예전엔 한 장에 최대 크기(20KB)를 잡아 24장뿐이었다 → 같은 메모리로 70장쯤. 걷기·대기처럼 되풀이하는 그림을 매번 다시 읽고 풀지 않는다
#if defined(M3D) && !defined(SPIKE_HOST)
#define SPR_POOL (8 * SPR_BYTES)       // 경기 선수는 실시간 3D 라, 이야기 화면 인물만 여기에 푼다
#else
#define SPR_POOL (24 * SPR_BYTES)
#endif
#define SPR_MEM 128
static uint8_t spr_pool[SPR_POOL] __attribute__((aligned(32)));
static struct { int16_t fi; int32_t at, n; } spr_mem[SPR_MEM] = {[0 ... SPR_MEM - 1] = {-1, 0, 0}};
static int spr_head, spr_next;
uint32_t spr_unpacks;   // 성능 확인용: 실제로 푼 횟수
static const uint8_t *spr_unpack(int fi, int bytes) {
    for (int i = 0; i < SPR_MEM; i++) if (spr_mem[i].fi == fi) return spr_pool + spr_mem[i].at;
    int n = (bytes + 31) & ~31;   // 캐시 줄(32바이트) 단위: 옆 그림과 줄을 나눠 쓰지 않게
    if (spr_head + n > SPR_POOL) spr_head = 0;
    for (int i = 0; i < SPR_MEM; i++)
        if (spr_mem[i].fi >= 0 && spr_mem[i].at < spr_head + n && spr_mem[i].at + spr_mem[i].n > spr_head) spr_mem[i].fi = -1;
    uint8_t *px = spr_pool + spr_head;
    swiDecompressLZSSWram(spr_store_frame(fi), px);   // NDS 는 롬 파일 시스템에서 이 프레임만 읽어 온다 (spr_store.c)
    DC_FlushRange(px, n);   // DMA 는 캐시가 아닌 메모리를 읽는다
    spr_mem[spr_next].fi = (int16_t)fi; spr_mem[spr_next].at = spr_head; spr_mem[spr_next].n = n;
    spr_next = (spr_next + 1) % SPR_MEM;
    spr_head += n;
    spr_unpacks++;
    return px;
}

// 이번 화면의 텍스처 뱅크에 그림을 놓는다 (없으면 풀어서 올린다). 자리가 모자라면 false
static bool spr_place(int fi, int w, int h, int *u, int *v) {
    int r = r3_tex_place(fi, w, h, u, v);
    if (r < 0) return false;
    if (r) r3_tex_put(spr_unpack(fi, w * h), w, h, *u, *v);
    r3_sprite_bank();
    return true;
}

#ifdef M3D
// 동작과 시각(초, 0 = 공에 닿는 순간)에 맞는 표정: 0 집중 1 기합 2 이 악물기 3 놀람 4 웃음 5 아쉬움
static int face_of(int c, float t) {
    switch (c) {
    case M3_SPIKE: case M3_BACKATK: case M3_QUICK: case M3_SRV_SPIKE: case M3_SRV_JF: case M3_PUSH: return t > -0.30f && t < 0.35f ? 1 : 0;
    case M3_BLOCK: case M3_BLOCKN: case M3_BLOCKF: return t > -0.25f && t < 0.45f ? 1 : 0;
    case M3_DIVE: case M3_DIVE_NE: case M3_DIVE_SE: case M3_RUNBACK: case M3_LUNGE: case M3_PANCAKE: case M3_DIGROLL: return t < -0.25f ? 3 : 2;
    case M3_PASSLOW: case M3_PASSCHEST: case M3_DIGKNEE: case M3_DIGHIGH: return t > -0.20f && t < 0.30f ? 2 : 0;
    case M3_CHEER: case M3_CHEER2: case M3_CHEER3: case M3_HIFIVE: case M3_HIGH2: case M3_HUDDLE: return 4;
    case M3_SAD: case M3_SAD2: case M3_SAD3: case M3_SAD4: return 5;
    default: return 0;
    }
}
#endif
#if defined(M3D) && !defined(SPIKE_HOST)
HOTRAM static float turn_of(float z, float x) {      // atan2f(z, x), x > 0. 몸을 트는 각도에만 쓴다 (0.4도 안쪽으로 같다)
    int a = f2q(z, 12); const int b = f2q(x, 12), m = a < 0 ? -a : a; const bool steep = m > b;
    const int r = steep ? div64q((int64_t)b << 15, m) : div64q((int64_t)m << 15, b ? b : 1);      // 0~1 (1/32768)
    int v = mulsh(r, 25736 + (8946 * (32768 - r) >> 15), 15);      // r·(π/4 + 0.273·(1 − r))
    if (steep) v = 51472 - v;
    return q2f(a < 0 ? -v : v, 15);
}
#endif
HOT __attribute__((noinline)) static void draw_player(int t, int pi) {
    PState *st = &ps[t][pi];
    const Player *d = &M.teams[t].roster[pi];
    float jy = st->jt >= 0 ? jump_curve(st->jt / JUMP_DUR) * st->jh : 0;
    V3 f = jy > 0 ? proj(v3(st->pos.x, jy, st->pos.z)) : foot_p[t][pi];
    bool flip;
#ifdef M3D
    m3_now = -1;
#endif
#if defined(M3D) && !defined(SPIKE_HOST)
    int fi;
    if (!replay_on && picked[t][pi].no == upd_no) { fi = picked[t][pi].f; flip = picked[t][pi].flip; m3_now = picked[t][pi].now; }
    else fi = pick_frame(t, pi, st, &flip);
#else
    int fi = pick_frame(t, pi, st, &flip);
#endif
#ifdef M3D
    float now = m3_now;
    bool model = r3_models && fi >= M3_BASE;
#endif
    int fz = 0; const SprFrame *fr = NULL; float wpx, hpx, left, top, gy;
#if defined(M3D) && !defined(SPIKE_HOST)
    if (!model)      // 모델은 그림의 자리를 쓰지 않는다
#endif
    {
    fz = hair_frame(d, fi);
    fr = spr_of(fz);
    float s = tex_m(d, fr) * f.z;
    // 떨림 막기 (2026-11-26 "엔진 정밀도"): DS 3D 는 꼭짓점을 화면 픽셀에 맞춘다. 네 모서리가 따로 반올림되면
    // 폭·높이가 프레임마다 ±1픽셀 바뀌어 그림이 숨 쉬듯 떨렸다 → 폭을 정수로 정하고(0.6픽셀 넘게 변할 때만 갱신),
    // 높이도 정수, 위치는 왼쪽 위 한 점만 반올림한다
    bool smooth_walk=walking_frame(fi) || (fi>=FR_CARRY0 && fi<=FR_CARRY7);
    wpx = fr->w * s;
    if(!smooth_walk) {
        if(st->wpx<1 || absf(wpx-st->wpx)>0.6f)st->wpx=roundf(wpx);
        wpx=st->wpx;s=wpx/fr->w;
    }
    hpx=smooth_walk?fr->h*s:roundf(fr->h*s);
    float fx = flip ? (fr->w - fr->fx) : fr->fx;
    left = f.x - fx * s; top = f.y - fr->ground * s;
    if (fi == FR_READY0 || fi == FR_IDLE0) { Quirk qk = quirk_of(d); top += sinf(tm_ * qk.bob_hz + pi * 1.7f + qk.sway) * qk.bob_amp * (s > 0.5f ? 1.0f : 0.5f); }   // 숨쉬기
    if(!smooth_walk){left=roundf(left);top=roundf(top);}
    gy = top + fr->ground * s;
    }
#ifdef M3D
    if (model) {   // 모델 한 칸: 크기는 그림과 같은 비율(101텍셀 = 1.70m), 위치는 픽셀에 맞추지 않고 부드럽게
#if defined(M3D) && !defined(SPIKE_HOST)
        static float body_k[256];      // 키마다 한 번만 나눈다
        if (!body_k[d->height]) body_k[d->height] = BODY_M(d) / SPR_REF_H;
        float ppm = body_k[d->height] * f.z * (101 / 1.70f);
#else
        float ppm = BODY_M(d) / SPR_REF_H * f.z * (101 / 1.70f);
#endif
        wpx = R3_CELL_W * ppm; hpx = R3_CELL_H * ppm; left = f.x - wpx * 0.5f; top = f.y - (R3_CELL_H - R3_CELL_UNDER) * ppm; gy = f.y;
    }
#endif
    V2 q[4] = {v2(left, top), v2(left + wpx, top), v2(left + wpx, top + hpx), v2(left, top + hpx)};
#if defined(M3D) && defined(SPIKE_HOST)
    float cell_w = wpx;
#endif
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
            float gx = f.x, wq = 1 + (1 - sq) * 0.6f;
            for (int i = 0; i < 4; i++) {
                float y = gy + (q[i].y - gy) * sq;
                q[i] = v2(gx + (q[i].x - gx) * wq + lean * (gy - y), y);
            }
        }
    }
#ifdef M3D
    if (model) {
        static uint8_t clip_no[M3D_N]; static bool clip_ready;      // 장면 번호 → 동작 번호. 선수마다 동작 표 일흔 줄을 훑던 것
        if (!clip_ready) { clip_ready = true; for (int i = 0, n = 0; i < M3D_N; i++) { while (i >= M3D_CLIP[n].first + M3D_CLIP[n].n) n++; clip_no[i] = (uint8_t)n; } }
        const int k = fi - M3_BASE; int c = clip_no[k];
        bool loop = (c >= M3_WALK && c <= M3_HUDDLE) || c == M3_SIDE_N || c == M3_SIDE_F;
        if (now < 0) now = 10 + (loop ? (k - M3D_CLIP[c].first) / (float)M3D_CLIP[c].n : M3D_T[k] / 1000.0f);
#ifdef SPIKE_HOST
        const uint8_t *jc = d->pos == POS_L ? M.teams[t].lib_rgb : M.teams[t].rgb;
#endif
        float want = 0;
#ifdef M3D_VERT
        if (c >= M3_SET_UP && c <= M3_JBACKSET_DN) { want = (c - M3_SET_UP) & 1 ? -1.5708f : 1.5708f; c = M3_SET + (c - M3_SET_UP) / 2; }   // 같은 동작의 모델을 돌려 세운다
#endif
        if (!replay_on) {
            if (st->gait_moving && (c == M3_WALK || c == M3_CARRY || c == M3_JOG || c == M3_RUN)) {
                float along = flip ? -st->vx : st->vx;
                bool back = c == M3_WALK && st->gait_away && flip == (side(t) == 1);      // 뒷걸음이면 몸은 앞을 본 채로
#if defined(M3D) && !defined(SPIKE_HOST)
                want = back ? turn_of(-st->vz, maxf(-along, 0.01f)) : turn_of(st->vz, maxf(along, 0.01f));
#else
                want = back ? atan2f(-st->vz, maxf(-along, 0.01f)) : atan2f(st->vz, maxf(along, 0.01f));
#endif
                want *= clampf(st->cs / 1.2f, 0, 1);      // 서다시피 할 때는 몸을 틀지 않는다
            }
            if (st->an && st->yaw != 0 && c == M3_OF[st->an]) want = st->yaw;
            if (c == M3_DIGROLL) st->rolled = st->at > 0.5f;
            else if (st->rolled) { st->rolled = false; st->turn += st->turn > 0 ? -3.14159f : 3.14159f; }
            if (st->flip_known && st->was_flip != flip && !(st->toucher && st->an && st->at > -0.05f && st->at < 0.15f)) {
                // 좌우가 바뀌어도 몸이 보던 쪽은 그대로 두고 거기서부터 돌아선다 (한 장 만에 거울처럼 뒤집히던 것)
                float k = 3.14159f - st->turn;
                if (k > 3.14159f) k -= 6.28319f;
                if (absf(k) > 1.6f && (want > 0.2f ? k < 0 : k > 0)) k += k > 0 ? -6.28319f : 6.28319f;   // 가는 쪽으로, 아니면 얼굴이 보이는 쪽으로 돈다
                st->turn = k;
            }
            st->was_flip = flip; st->flip_known = true;
            float ease = st->an && st->at > -0.35f ? 0.30f : 0.16f;
            if (st->toucher && st->an && st->at > -0.2f && st->at < 0.05f) ease = clampf(0.03f / maxf(-st->at, 0.001f), ease, 1);   // 닿는 순간에는 다 돌아 있다
            {   // 한 장에 도는 양을 막는다: 뒤로 돌아서는 데 0.2초쯤 (닿는 순간에 맞춰 트는 선수는 빼고)
#ifdef SPIKE_HOST
                const float cap = 0.26f;
#else
                const float cap = camera_frame_dt > 0.025f ? 0.50f : 0.26f;      // 초당 30장으로 내려간 장은 두 배
#endif
                // 받는 자세·몸을 날린 자세에서 나와 걸음을 뗄 때는 더 천천히 돈다: 초당 360도 안쪽 (웅크렸다 일어서며 한 장에 15도씩 휙 돌았다, 규격 N9)
                const float lim = st->rise_t < 0.6f ? cap * 0.4f : cap;
                float dq = (want - st->turn) * ease;
                if (!(st->toucher && st->an && st->at > -0.2f && st->at < 0.05f)) dq = clampf(dq, -lim, lim);
                st->turn += dq;
                // 마지막 문: 화면에 보이는 몸 방향(좌우 뒤집기까지 합친 것)은 한 장에 GUARD_TURN 넘게 돌지 않는다. 구르기는 뒤돌아 끝나므로 이어받는 장면만 뺀다
                float th = flip ? 3.14159f - st->turn : st->turn, dth = th - st->gth;
                while (dth > 3.14159f) dth -= 6.28319f;
                while (dth < -3.14159f) dth += 6.28319f;
                if (st->gthon && c != M3_DIGROLL && absf(dth) > cap * 2.2f) { th = st->gth + (dth > 0 ? cap : -cap) * 2.2f; st->turn = flip ? 3.14159f - th : th; }
                while (st->turn > 3.14159f) st->turn -= 6.28319f;
                while (st->turn < -3.14159f) st->turn += 6.28319f;
                st->gth = th; st->gthon = c != M3_DIGROLL;
#ifdef SPIKE_HOST
                if (view_drawn_on) view_drawn[t][pi] = (Drawn){st->pos.x, st->pos.z, th, now - 10, c, true};
#endif
            }
        }
        int mc = c >= M3_LUNGE ? c - M3_LUNGE + M3_MOVES : c;      // motion.bin 에는 위아래로 돌아선 동작이 없어 번호가 다르다
        const float turn = (replay_on ? replay_frames[(replay_first + replay_index) % REPLAY_N].players[t][pi].turn : st->turn) + (rc.on ? flip ? -rc.yaw : rc.yaw : 0);
        const float pitch = rc.on ? (rc.deg - CAM_DEG) * 0.01745329f : 0, hero = rc.on && t == replay_team && pi == replay_player ? replay_pass + 1 : 0;
#ifdef SPIKE_HOST
        Look lk = looks[t][pi];
        R3Actor a = {t * 12 + pi, mc, now - 10, d->skin, {jc[0], jc[1], jc[2]}, {d->hair_rgb[0], d->hair_rgb[1], d->hair_rgb[2]}, (float)lk.hair, turn, flip ? -(float)d->num : (float)d->num, pitch, (float)(r3_kit(M.teams[t].short_name) + ((d->pos == POS_L) != M.teams[t].away ? 8 : 0)), (float)face_of(c, now - 10), hero, lk.leg, lk.arm, lk.band};
#else      // DS 가 쓰는 값만 (live3d.c). 옷·머리색·장비는 경기를 시작할 때 색표로 올려 두었다
        R3Actor a; a.id = t * 12 + pi; a.clip = mc; a.t = now - 10; a.style = looks[t][pi].hair; a.turn = turn; a.pitch = pitch; a.hero = hero;
        r3_live_expr(t * 12 + pi, face_of(c, a.t));
#endif
        r3_actor(q, flip, &a);
#ifdef SPIKE_HOST
        // 그림자: 체육관 위쪽 뒤에서 비추는 빛. 높이 h 인 점은 바닥에서 오른쪽 앞으로 h 만큼의 일부를 옮긴 자리에 진다
        const float SX = 0.34f, SZ = -0.62f;
        float w = cell_w / f.z, kh = w / R3_CELL_W, h1 = jy + (R3_CELL_H - R3_CELL_UNDER) * kh, h0 = jy - R3_CELL_UNDER * kh;
        float X = st->pos.x, Z = st->pos.z;
        const float cr = rc.on ? rc.c : 1, sr = rc.on ? rc.s : 0;      // 화면 오른쪽 방향이 세상에서 어디인가
        #define SHP(a, b) p2(v3(X + (a) * cr + (b) * sr, 0, Z - (a) * sr + (b) * cr))
        V2 sq4[4] = {SHP(-w / 2 + h1 * SX, h1 * SZ), SHP(w / 2 + h1 * SX, h1 * SZ), SHP(w / 2 + h0 * SX, h0 * SZ), SHP(-w / 2 + h0 * SX, h0 * SZ)};
        #undef SHP
        r3_actor_shadow(sq4, flip, 0.34f - 0.10f * clampf(jy, 0, 1));
#endif
        return;
    }
#endif
    int tu, tv;
    if (!spr_place(fz, fr->w, fr->h, &tu, &tv)) return;
    float u0 = tu, u1 = u0 + fr->w, v0 = tv;
    if (flip) { float k = u0; u0 = u1; u1 = k; }
    int pal = t * 12 + pi;
    r3_sprite(q, u0, v0, u1, v0 + fr->h, pal, 31);
}

// 구면 패널은 처음 한 번만 만들고 매 프레임 회전한다. 가장자리에서 무늬가 압축돼 구르는 느낌을 낸다.
// 공 모양 조절: 바깥 테두리 두께 둘, 음영 세기(1=예전, 0=평면)
static float bs_o1 = 0.7f, bs_o2 = 0.0f;   // 선수 그림처럼 평면: 얇은 테두리 하나, 음영 없음 (시험: PC 에서 환경변수 SPIKE_BALL=1.3,0.6)
// 공 무늬: 정수(소수점 아래 12비트)로만 계산한다. 소수로 할 때 한 화면에 2ms 넘게 걸렸다 (2026-12-20)
static int16_t ball_mesh[7][7][3];
static bool ball_mesh_ready;
HOTRAM static void draw_ball_surface(float x, float y, float r, float angle, float axis, const float *m) {
    (void)m;   // 표면 무늬는 찌그러뜨리지 않는다
    if (!ball_mesh_ready) {
        for (int j = 0; j <= 6; j++) {
            float t = j * 3.14159265f / 6, st = sinf(t), ct = cosf(t);
            for (int i = 0; i <= 6; i++) {
                float p = i * 6.2831853f / 6 + 0.38f * ct;
                ball_mesh[j][i][0] = (int16_t)roundf(st * cosf(p) * 4096); ball_mesh[j][i][1] = (int16_t)roundf(ct * 4096); ball_mesh[j][i][2] = (int16_t)roundf(st * sinf(p) * 4096);
            }
        }
        ball_mesh_ready = true;
    }
#ifdef SPIKE_HOST
    int ca = (int)(cosf(angle) * 4096), sa = (int)(sinf(angle) * 4096), cx = (int)(cosf(axis) * 4096), sx = (int)(sinf(axis) * 4096);
#else      // 표로 (1/4096 안쪽으로 같다)
    const int16_t an_ = (int16_t)(int)(angle * (32768 / 6.2831853f)), ax_ = (int16_t)(int)(axis * (32768 / 6.2831853f));
    int ca = cosLerp(an_), sa = sinLerp(an_), cx = cosLerp(ax_), sx = sinLerp(ax_);
#endif
    int ox = FXI(x), oy = FXI(y), rr = FXI(r);
    int16_t px[7][7], py[7][7];
    for (int j = 0; j <= 6; j++)
        for (int i = 0; i <= 6; i++) {
            const int16_t *a = ball_mesh[j][i];
            int b = (a[1] * ca - a[2] * sa) >> 12;
            px[j][i] = (int16_t)((((a[0] * cx - b * sx) >> 12) * rr) >> 12);
            py[j][i] = (int16_t)((((a[0] * sx + b * cx) >> 12) * rr) >> 12);
        }
    static const Col paint[6] = {{38, 94, 190}, {233, 204, 63}, {242, 234, 209}, {38, 94, 190}, {233, 204, 63}, {233, 204, 63}};   // 밝기 0.95 를 곱해 둔 색
    for (int j = 0; j < 6; j++)
        for (int i = 0; i < 6; i++) {
            int X[4] = {px[j][i], px[j][i + 1], px[j + 1][i + 1], px[j + 1][i]}, Y[4] = {py[j][i], py[j][i + 1], py[j + 1][i + 1], py[j + 1][i]};
            int a0 = (X[1] - X[0]) * (Y[2] - Y[0]) - (Y[1] - Y[0]) * (X[2] - X[0]);
            int a1 = (X[2] - X[0]) * (Y[3] - Y[0]) - (Y[2] - Y[0]) * (X[3] - X[0]);
            const int THIN = (int)(R3_FX * R3_FX * 0.5f);                        // 넓이 1/4 픽셀이 안 되는 조각은 옆으로 새는 줄이 된다
            if (a0 <= THIN && a1 <= THIN) continue;                              // 뒷면·얇은 조각
            int k0 = 0, p = 1, k2 = 2, q = 3;                                    // 한쪽 삼각형만 앞면이면 남는 점은 끝에 겹쳐 둔다 (앞에 겹치면 면이 옆으로 샌다)
            if (a0 <= THIN) { p = 2; k2 = 3; } else if (a1 <= THIN) q = 2;
            int16_t xy[8] = {(int16_t)(ox + X[k0]), (int16_t)(oy + Y[k0]), (int16_t)(ox + X[p]), (int16_t)(oy + Y[p]),
                             (int16_t)(ox + X[k2]), (int16_t)(oy + Y[k2]), (int16_t)(ox + X[q]), (int16_t)(oy + Y[q])};
            r3_quad_xy(xy, paint[(i + j / 2) % 6]);
        }
}

#define BALL_R_MAX 14.0f   // 코트 앞줄 공의 두 배쯤. 이보다 크면 카메라 코앞이다
static float ball_radius(V3 p) { return roundf(maxf(2.6f, 0.17f * proj(p).z) * 2) * 0.5f; }
HOT static void draw_ball(void) {
#ifdef SPIKE_HOST
    { static bool env_done; if (!env_done) { env_done = true; const char *e = getenv("SPIKE_BALL"); if (e) sscanf(e, "%f,%f", &bs_o1, &bs_o2); } }
#endif
    // 잔상: 스파이크·서브만 (공 하나당 원 3~5개, 속도와 관계없이 비용 일정)
    if (phase == PH_PLAY && bi < R.nbeats && (R.beats[bi].kind == BK_ATTACK || R.beats[bi].kind == BK_SERVE))
        for (int i = 1; i < ntrail; i++) { V2 tp = p2(trail_w[i]); r3_circle(tp.x, tp.y, maxf(1, 2.2f - i * 0.3f), col_hex(0xfff2a0), 12 - i * 2); }
    V3 f = proj(ball);
    float r = ball_radius(ball);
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

void view_ball_at(float x, float y, float r, float ang) {
    static const float I4[4] = {1, 0, 0, 1};
    r3_circle(x, y, r, col_hex(0xf6d743), 31);
    draw_ball_surface(x, y, r, ang, .5f, I4);
}

typedef struct { int side; float depth; int type, t, pi; } Item;
#if defined(M3D) && !defined(SPIKE_HOST)
typedef struct { uint8_t t, pi; int slot; } ActorAt;
static ActorAt actor_q[2 * MAX_ROSTER]; static int actor_n;
#endif

#ifdef SPIKE_HOST
#define DEPTH_KEY(p) depth_of(p)
#else
#define DEPTH_KEY(p) (rc.on ? depth_of(p) : (p).z)      // 바닥에 선 선수들의 앞뒤는 z 의 차례와 같다
#endif
HOTRAM static void draw_objects(void) {
    Item it[32];
    int n = 0;
    int cam_side = (rc.on ? rc.fx - rc.s * rc.dist : cam_x) < 0 ? -1 : 1;
    for (int t = 0; t < 2; t++)
        for (int pi = 0; pi < MAX_ROSTER; pi++)
            if (ps[t][pi].on && !rc_near(ps[t][pi].pos)) it[n++] = (Item){ps[t][pi].pos.x * cam_side > 0 ? 2 : 0, DEPTH_KEY(ps[t][pi].pos), 0, t, pi};
    it[n++] = (Item){rc.on && replay_pass == 2 ? -1 : 1, 0, 2, 0, 0};      // 얼굴 컷에서는 네트가 얼굴을 가리지 않게 맨 뒤로
    for (int i = 1; i < n; i++) {   // 카메라 반대편 → 네트 → 카메라 쪽, 그룹 안은 먼 것부터
        Item x = it[i];
        int j = i - 1;
        while (j >= 0 && (it[j].side > x.side || (it[j].side == x.side && it[j].depth < x.depth))) { it[j + 1] = it[j]; j--; }
        it[j + 1] = x;
    }
    // 공도 깊이 순서에 넣는다: 예전엔 늘 맨 앞이라, 선수 뒤로 지나가는 공이 몸을 뚫고 나온 것처럼 보였다 (2026-12-20)
    int at = 0, bside = ball.x * cam_side > 0 ? 2 : 0;
    for (int i = 0; i < n; i++) {
        bool front = it[i].side > bside;   // 이 항목이 공보다 카메라에 가까운가
        if (it[i].type == 0 && it[i].side == bside) {
            const PState *st = &ps[it[i].t][it[i].pi];
            bool hands = (st->an && st->toucher && absf(st->at) < 0.3f) || (phase == PH_SETUP && it[i].t == R.serving);
            front = (rc.on ? 4.5f + depth_of(st->pos) - depth_of(v3(ball.x, 0, ball.z)) : st->pos.z - ball.z + 4.5f) < 4.5f - (hands ? 0.6f : 0.0f);   // 공을 다루는 선수의 손에 있을 때는 공이 앞
        }
        if (!front) at = i + 1;
    }
    for (int i = 0; i <= n; i++) {
        if (i == at && phase != PH_SETBREAK) draw_ball();
        if (i == n) break;
        if (it[i].type == 0) {
#if defined(M3D) && !defined(SPIKE_HOST)      // DS: 깊이 자리만 떼어 두고 draw_actors() 에서 몰아 보낸다. 그물·공을 먼저 그려 두면 선수 묶음이 나가는 동안 CPU 가 기다릴 일이 없다
            actor_q[actor_n++] = (ActorAt){(uint8_t)it[i].t, (uint8_t)it[i].pi, r3_actor_slot()};
#else
            draw_player(it[i].t, it[i].pi);
#endif
        }
        else draw_net();
    }
}
#if defined(M3D) && !defined(SPIKE_HOST)
static void draw_actors(void) { for (int i = 0; i < actor_n; i++) { r3_actor_use(actor_q[i].slot); draw_player(actor_q[i].t, actor_q[i].pi); } actor_n = 0; }
#else
static void draw_actors(void) {}
#endif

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

// 공이 윗줄 표시(점수판·세트 표시·LIVE) 뒤로 지나갈 때 (규격 C5): 카메라는 그대로 두고 그 줄의 표시를 옅게 얹는다.
// 5.7m 넘는 토스에서 공이 왼쪽 위 점수판 뒤에 숨는 장면이 랠리의 7% 쯤이었다. 0.15초에 옅어지고 공이 나가면 0.3초에 돌아온다.
// 옅게 얹는 일은 기기 쪽이 한다: DS 는 표시 층(BG2)과 3D 층의 섞기 값을 윗줄에서만 바꾸고(main.c), PC 는 같은 값으로 표시 층의 불투명도를 낮춘다(native/host.c)
#define HUD_DIM_IN 0.15f
#define HUD_DIM_OUT 0.30f
#define HUD_DIM_MAX 10      // 가장 옅을 때 16분의 10 을 뒤 그림에 내준다
#define HUD_DIM_GAP 4       // 표시 칸 둘레 여유 (점)
static float hud_dim;
int view_hud_fade(void) { return (int)(hud_dim * HUD_DIM_MAX + 0.5f); }
static float ball_radius(V3 p);
static void __attribute__((noinline)) hud_dim_step(const int box[][4], int n) {
    bool in = false;
    if (phase == PH_PLAY || phase == PH_SETUP || phase == PH_AFTER) {
        V3 b = proj(ball); float r = ball_radius(ball) + HUD_DIM_GAP, x = b.x - VX0;
        for (int i = 0; i < n && !in; i++) {
            float dx = x - clampf(x, box[i][0], box[i][2]), dy = b.y - clampf(b.y, box[i][1], box[i][3]);
            in = dx * dx + dy * dy <= r * r;
        }
    }
    hud_dim = clampf(hud_dim + (in ? camera_frame_dt / HUD_DIM_IN : -camera_frame_dt / HUD_DIM_OUT), 0, 1);
}
static int hud_box[3][4];      // 표시 칸 (hud_dim_step): 마지막으로 그린 때의 자리
#define CAP_Y 174      // 자막 띠가 놓이는 줄
static void draw_caption(Canvas *c) {
    // 하단 자막: 왼쪽 팀 색 사선 + 어두운 띠, 오른쪽 끝도 같은 각도
    if (caption[0] && caption_t < 2.6f && phase != PH_SETBREAK && phase != PH_END && !(replay_on && view_w <= 256)) {      // 좁은 화면의 다시보기에서는 "건너뛰기"와 겹친다
        const Font *cf = text_w(&FONT_REG, caption) + 22 <= view_w ? &FONT_REG : &FONT_COND;      // 이름이 긴 선수 둘이면 좁은 글꼴로
        int cw = text_w(cf, caption) + 22;
        if (cw > view_w) cw = view_w;
        int slide = (int)((1 - clampf(caption_t / 0.15f, 0, 1)) * (cw + 8));
        cv_sash(c, -slide, 174, cw, 16, C_HUD, 0);
        uint8_t sc = caption_gold ? C_GOLD : (caption_team == 0 ? C_T0 : (caption_team == 1 ? C_T1 : C_GRAY));
        cv_sash(c, -slide, 174, 6, 16, sc, sc);
        cv_text(c, cf, 18 - slide, cf == &FONT_REG ? 176 : 177, caption, caption_gold ? C_GOLD : C_WHITE, cw - 18);
    }
}
static void draw_hud(Canvas *c) {
    // 점수판: 한 줄짜리 사선 띠. [팀 색: 약칭·딴 세트 칸] [큰 점수 | 큰 점수] [팀 색]
    const int X = 4, Y = 4, RH = 19;
    char buf[32];
    cv_para(c, X + 38, Y, 66, RH, 1, C_HUD);
    cv_para(c, X + 70, Y + 3, 1, RH - 6, 1, C_BTN_LINE);
    for (int t = 0; t < 2; t++) {
        int bx = X + (t ? 104 : 0);
        uint8_t tc = t == 0 ? C_T0 : C_T1, td = t == 0 ? C_T0D : C_T1D, ink = cv_ink(M.teams[t].rgb);
        cv_para(c, bx, Y, 38, RH, 1, tc);
        cv_text(c, &FONT_REG, bx + 10, Y + 1, M.teams[t].short_name, ink, 26);
        for (int i = 0; i < 3; i++) cv_rect(c, bx + 5 + i * 9, Y + 15, 7, 2, i < M.sets[t] ? ink : td);   // 딴 세트
        int sx = X + (t ? 92 : 53);
        cv_num(c, sx - cv_num_w(M.score[t], 1) / 2, Y + 2, M.score[t], C_WHITE, 1);
        if (M.serving == t && phase != PH_END) { cv_circle(c, bx + 35, Y + 13, 3, C_HUD); cv_circle(c, bx + 35, Y + 13, 2, C_BALL); }
    }
    char sl[24];
    if (M.finished) snprintf(sl, sizeof(sl), "경기 종료");
    else snprintf(sl, sizeof(sl), "%d세트", M.set_no);
    int sw = text_w(&FONT_COND, sl) + 8;
    int hud_set_w = sw;
    cv_para(c, X, Y + RH + 1, sw, 12, 1, C_HUD);                         // 세트
    cv_text(c, &FONT_COND, X + 6, Y + RH + 1, sl, C_WHITE, 0);
    if (point_tag[0] && point_tag_team >= 0 && (phase == PH_SETUP || phase == PH_PLAY)) {
        snprintf(buf, sizeof(buf), "%s %s", M.teams[point_tag_team].short_name, point_tag);
        int pw = text_w(&FONT_COND, buf) + 8;
        cv_para(c, X + sw + 1, Y + RH + 1, pw, 12, 1, C_GOLD);           // 세트·매치 포인트
        hud_set_w = sw + 1 + pw;
        cv_text(c, &FONT_COND, X + sw + 7, Y + RH + 1, buf, C_BLACK, 0);
    }
    // 중계 표시
    cv_para(c, view_w - 42, 4, 34, 12, 1, C_HUD);
    cv_circle(c, view_w - 33, 10, 2, ((int)(tm_ * 2)) % 2 == 0 ? C_LIVE : C_T0D);
    cv_text(c, &FONT_COND, view_w - 27, 4, "LIVE", C_WHITE, 0);
    if (speed > 1) {
        char buf[16];
        snprintf(buf, sizeof(buf), "▶▶ x%d", (int)speed);
        cv_text_r(c, &FONT_COND, view_w - 4, 19, buf, C_GOLD);
    }
    {   // 표시 칸 (사선 띠라 오른쪽으로 높이의 절반까지 더 나간다): 점수판, 세트 표시(+세트·매치 포인트), LIVE(+배속·리플레이 표시)
        const int box[3][4] = {{X, Y, X + 142 + RH / 2 + 1, Y + RH}, {X, Y + RH + 1, X + hud_set_w + 6, Y + RH + 13}, {view_w - 51, 3, view_w - 3, speed > 1 ? 32 : 17}};      // 왼쪽·위·오른쪽 끝·아래 끝 (끝은 그 칸을 벗어난 첫 점)
        memcpy(hud_box, box, sizeof(box));
    }
    draw_caption(c);
    // 배너: 화면을 가로지르는 띠, 위아래 흰 코트 선, 양 끝에 두 팀 색
    if (nbanner > 0 && !(view_w > 256 && view_deciding())) {      // 가로에서는 감독 화면이 띠를 덮고, 같은 말이 카드 위에 있다
        bool big = text_w(&FONT_REG, banner[0]) * 2 <= 200;
        int th = big ? 30 : 20, bh = th + (nbanner - 1) * 16 + 8, by = (192 - bh) / 2;
        cv_rect(c, 0, by, view_w, bh, C_HUD);
        cv_rect(c, 0, by, view_w, 1, C_LINE); cv_rect(c, 0, by + bh - 1, view_w, 1, C_LINE);
        cv_sash(c, 0, by + 1, 6, bh - 2, C_T0, C_T0D);
        cv_para(c, view_w - 6 - bh / 2, by + 1, 80, bh - 2, 1, C_T1);
        if (big) cv_text_big(c, &FONT_REG, view_w / 2 - text_w(&FONT_REG, banner[0]), by + 4, banner[0], C_WHITE, 0, 2);
        else cv_text_c(c, &FONT_REG, 0, view_w, by + 6, banner[0], C_WHITE);
        for (int i = 1; i < nbanner; i++) cv_text_c(c, &FONT_COND, 0, view_w, by + th + 1 + (i - 1) * 16, banner[i], i == 1 ? C_GOLD : C_DIM);
    }
}

// 표시가 지난 장과 같은가: 점수·자막·배너는 몇 초씩 그대로인데 장마다 지우고 다시 그려 보내느라 2.5ms 를 썼다.
// 표시를 정하는 값을 모두 모아 지난번에 그린 값과 견준다. draw_hud 와 다시보기 표시에 새 값을 쓰면 여기에도 넣는다
enum { HUD_NEW, HUD_BLINK, HUD_SAME, HUD_CAP };      // 새로 그린다 / LIVE 점만 바뀌었다 / 그대로 둔다 / 자막 띠만 바뀌었다
typedef struct { int v[22]; uint32_t cap, text; } HudSig;
static HudSig hud_sig; static uint16_t hud_gen; static uint32_t hud_dr[6]; static bool hud_drawn;
HOTRAM static uint32_t hash_words(uint32_t h, const void *p, int bytes) {
    const uint32_t *w = (const uint32_t *)__builtin_assume_aligned(p, 4);
    for (int i = 0; i < bytes / 4; i++) h = (h ^ w[i]) * 16777619u;
    return h;
}
static void hud_done(const Canvas *c, bool keep) { hud_drawn = keep; hud_gen = c->gen; memcpy(hud_dr, c->dr, sizeof(hud_dr)); }
HOTRAM static int hud_state(const Canvas *c) {
    HudSig s; memset(&s, 0, sizeof(s));
    const bool cap = caption[0] && caption_t < 2.6f && phase != PH_SETBREAK && phase != PH_END && !(replay_on && view_w <= 256);
    const int nb = view_w > 256 && view_deciding() ? 0 : nbanner;
    int *v = s.v;
    v[0] = view_w; v[1] = phase; v[2] = M.score[0]; v[3] = M.score[1]; v[4] = M.sets[0]; v[5] = M.sets[1]; v[6] = M.serving; v[7] = M.finished; v[8] = M.set_no;
    v[9] = point_tag_team; v[10] = (int)speed; v[11] = nb; v[12] = cap; v[13] = cap ? caption_team : 0; v[14] = cap && caption_gold;
    if (cap && caption_t < 0.15f) memcpy(&v[15], &caption_t, 4);      // 미끄러져 들어오는 동안은 장마다 다르다
    v[16] = replay_on;
    if (replay_on) { v[17] = replay_team; v[18] = replay_player; v[19] = replay_kind; v[20] = (rc.bg && replay_pass == 2) | after_w << 1; }
    v[21] = !replay_on && ((int)(tm_ * 2)) % 2 == 0;      // LIVE 점
    uint32_t h = hash_words(2166136261u, point_tag, sizeof(point_tag));
    s.cap = cap ? hash_words(2166136261u, caption, sizeof(caption)) : 0;
    if (nb > 0) h = hash_words(h, banner, sizeof(banner));
    for (int t = 0; t < 2; t++) { for (int i = 0; i < 3; i++) h = (h ^ M.teams[t].rgb[i]) * 16777619u; for (const char *p = M.teams[t].short_name; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u; }
    s.text = h;
    const bool mine = c->track && hud_drawn && hud_gen == c->gen && !memcmp(hud_dr, c->dr, sizeof(hud_dr));      // 그 사이 다른 것이 캔버스에 그리지 않았다
    const int was = hud_sig.v[21], now = s.v[21];
    hud_sig.v[21] = now;
    const bool same = mine && !memcmp(&hud_sig, &s, sizeof(s));
#ifndef SPIKE_HOST      // 자막 띠(v[12]~v[15]·cap)만 다르면 그 줄만 다시 그린다: 미끄러져 들어오는 동안 점수판까지 장마다 다시 그려 2ms 씩 들었다
    HudSig o = hud_sig; memcpy(&o.v[12], &s.v[12], 4 * sizeof(int)); o.cap = s.cap;
    if (mine && !same && was == now && !replay_on && !memcmp(&o, &s, sizeof(s))) { hud_sig = s; return HUD_CAP; }
#endif
    hud_sig = s;
    return !same ? HUD_NEW : was != now ? HUD_BLINK : HUD_SAME;
}

// 관중 (BG3, 3D 뒤)
// 경기장 관중석 그림 (bg_data ARENA): 함성 때는 세로 띠마다 1~2픽셀씩 들썩인다 (bump 0~2)
static uint8_t *arena_px;      // 지금 경기장 그림 (경기장이 바뀔 때 푼다)
static int arena_v = -1;
const uint8_t *view_crowd_src;
int view_hud_from;
static bool arena_load(void) {   // 새로 풀었으면 true
    if (arena_v == venue || (!arena_px && !(arena_px = malloc(256 * 192)))) return false;
    swiDecompressLZSSWram(ARENA_LZ + ARENA_LZ_OFF[venue], arena_px);
    for (int i = 0; i < 256 * 192; i++) arena_px[i] = (uint8_t)(arena_px[i] + 64);      // 화면의 색 번호로 바꿔 둔다: 그릴 때마다 점 5만 개에 더하던 것
    arena_v = venue;
    return true;
}
static void draw_arena(Canvas *c, int bump) {
    arena_load();
    if (!arena_px) return;
    arena_pal();
    if (!bump) { memcpy(c->px, arena_px, 256 * 192); return; }
    for (int x0 = 0; x0 < 256; x0 += 6) {
        int ph = ((x0 * 7) >> 3) % 3, d = bump ? (ph + bump) % 3 : 0;   // 띠마다 다른 박자
        for (int y = 0; y < 192; y++) {
            int sy = y + (y < 104 ? d : 0);   // 관중석 부분만 (광고판 아래는 그대로)
            if (sy > 191) sy = 191;
            const uint8_t *src = arena_px + sy * 256 + x0;
            uint8_t *dst = c->px + y * 256 + x0;
            for (int k = 0; k < 6 && x0 + k < 256; k++) dst[k] = src[k];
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

// 임팩트: 몸을 날려 받는 순간 공 둘레에 0.1초 동안 퍼지는 짧은 선 여덟 (공과 얼굴을 덮지 않게 속은 비운다). 카메라·시간은 건드리지 않는다
static void draw_impact(void) {
    if (impact_t <= 0) return;
    V3 f = proj(impact_at);
    float k = clampf(impact_t / IMPACT_T, 0, 1), u = 1 - k, z = f.z / 20.0f;   // k 1 → 0
    for (int i = 0; i < 8; i++) {
        float ang = i * 0.7854f + 0.39f, c = cosf(ang), sn = sinf(ang), r0 = (4.8f + u * 4) * z, r1 = r0 + (1 + 3 * k) * z;
        r3_line(f.x + c * r0, f.y + sn * r0, f.x + c * r1, f.y + sn * r1, 1.2f, col_hex(0xfff6c8), (int)(12 + 19 * k));
    }
}

static void stage_draw(Canvas *hud, Canvas *crowd, bool *crowd_dirty);
// 함성 관중 3장: 처음 득점 때 그리면 한 프레임에 60ms 멈칫해서, 경기 시작(화면 전환) 때 미리 그린다
static uint8_t *crowd_cf;
static void crowd_cache(void) {
    if (!arena_load() && crowd_cf) return;
    if (!crowd_cf && !(crowd_cf = malloc(3 * 256 * 192))) return;
    float keep_t = tm_, keep_c = cheer;
    cheer = 1.0f;
    for (int k = 0; k < 3; k++) { Canvas t = {crowd_cf + k * 256 * 192, 256, 192}; tm_ = k * 0.095f; draw_arena(&t, k + 1); }
    tm_ = keep_t; cheer = keep_c;
}

// 미리 그려 둔 관중을 보인다: DS 는 그 자리에서 바로 비디오 메모리로 보낸다 (main.c). 캔버스에 옮겨 적고 다시 보내느라 한 번에 3ms, 함성이 끝날 때는 20ms 가 들었다
static void crowd_show(Canvas *crowd, const uint8_t *px) {
#ifdef SPIKE_HOST
    memcpy(crowd->px, px, 256 * 192);
#else
    (void)crowd; view_crowd_src = px;
#endif
}

static void rc_shot(V3 at) {
    const Shot *s = shot_now();
    float side_ = replay_team >= 0 && side(replay_team) == 1 ? -1.0f : 1.0f, now = replay_frames[replay_first].time + replay_time, u = clampf((now - replay_hit - s->from) / (s->to - s->from), 0, 1);
    float th = s->deg * 0.01745329f, yaw = side_ * (s->yaw + s->drift * (u - 0.5f)) * 0.01745329f, c = cosf(yaw), sn = sinf(yaw);
    if (replay_team >= 0) {
        const PState *st = &ps[replay_team][replay_player]; V3 p = st->pos;
        bool low = replay_kind == BK_DIG && replay_pass > 0;      // 몸을 날린 선수는 바닥에 있다
        V3 far_ = ball;      // 공이 갈 쪽: 0.35초 뒤의 공
        for (int i = replay_index; i < replay_length; i++) { const ReplayFrame *f = &replay_frames[(replay_first + i) % REPLAY_N]; far_ = f->ball; if (f->time > now + 0.35f) break; }
        float dx = (far_.x - p.x) * c - (far_.z - p.z) * sn, sh = clampf(dx * 0.35f, -s->lead / s->ppm, s->lead / s->ppm);      // 화면 가로로 얼마나 비울까
        at = v3(p.x + sh * c, (low ? (replay_pass == 2 ? 0.82f : s->eye * 0.55f) : s->eye) + st->jh * (replay_pass == 2 ? 1.0f : 0.62f), p.z - sh * sn);
        if (replay_pass == 0) at = v3(lerpf(p.x, ball.x, 0.35f), at.y * 0.6f + 0.3f, lerpf(p.z, ball.z, 0.35f));      // 코스를 보여 줄 때는 공도 함께
    } else at.y = minf(at.y, 1.6f);
    static V3 eye; static int last_no = -1, last_pass;      // 초점은 부드럽게 따라간다. 장면이 바뀌는 순간에는 바로 옮긴다
    if (last_no != replay_no || last_pass != replay_pass) { eye = at; last_no = replay_no; last_pass = replay_pass; }
    eye = v3_lerp(eye, at, 0.16f);
    rc.on = rc.bg = true; rc.yaw = yaw; rc.c = c; rc.s = sn; rc.fx = eye.x; rc.fz = eye.z; rc.deg = s->deg; rc.dist = s->dist; rc.near_ = s->near_;
    cos_t = cosf(th); sin_t = sinf(th); vz_ = 4.5f - s->dist * cos_t; vh_ = s->dist * sin_t + eye.y * H_K; cam_x = 0; focus = eye; zoom = s->ppm * s->dist / FOCAL;
}
static void rc_off(void) { rc.on = false; float th = CAM_DEG * 0.01745329f; cos_t = cosf(th); sin_t = sinf(th); vz_ = CAM_Z; vh_ = CAM_H; }

bool view_cutting(void) { return !stage_on && phase == PH_CUT; }
#ifdef SPIKE_HOST
int view_w = 256; bool view_land;
static int wide_w = 256;
void view_set_wide(int w, bool land) { wide_w = w < 256 ? 256 : w > VIEW_W_MAX ? VIEW_W_MAX : w & ~1; view_land = land; }
// 스토리 화면과 컷신은 256 폭 그대로, 중계만 넓게
static void wide_fit(Canvas *hud) {
    view_w = stage_on || phase == PH_CUT ? 256 : wide_w;
    if (hud->w == view_w) return;
    hud->w = view_w; memset(hud->px, 0, (size_t)view_w * 192);
}
#endif

void view_draw(Canvas *hud, Canvas *crowd, bool *crowd_dirty) {
#ifdef SPIKE_HOST
    wide_fit(hud);
#endif
    view_crowd_src = NULL;
    view_hud_from = 0;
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
        zoom=minf(zoom, maxf(camera_fit(maxf(ball.y,3.0f), ball.z), 1.3f));      // 높이 뜬 공은 카메라를 올리는 대신 조금 넓혀 담는다
        if (r3_models) rc_shot(at);
    }
    if (rc.on) { V3 fb = proj_base(focus); pf = v2(fb.x, fb.y); }
    else { camera_place(); camera_keep_ball(); }
    shake_off = !replay_on && shake_amt > 0 ? v2(randf_range(-shake_amt, shake_amt), randf_range(-shake_amt, shake_amt)) : v2(0, 0);
    static int frame;
    static bool calm_drawn;
    frame++;
    if (phase == PH_CUT && cut_hold) return;
    if (phase == PH_CUT && cut3_on) {      // 3D 컷신: 배경·선수·앞 그림을 모두 cut3d.c 가 그린다
        cv_clear(hud, C_CLEAR);
        r3_begin();
        *crowd_dirty = cut3_draw(cut_t, hud, crowd);
        r3_end();
        return;
    }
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
    uint32_t pt0 = cpuGetTiming(); bool pf4 = false;
#define PF(i) do { uint32_t t_ = cpuGetTiming(); pf_t[i] = ((i) == 4 && pf4 ? pf_t[i] : 0) + (t_ - pt0) / 34; pt0 = t_; if ((i) == 4) pf4 = !pf4; } while (0)
    if (crowd_force) { calm_drawn = false; crowd_force = false; }
    if (cheer > 0.01f) {
        if (frame % 3 == 0) {   // 함성: 미리 그린 3장을 돌려 쓴다 (매번 다시 그리면 득점 장면에서 45~50fps로 떨어졌다)
            crowd_cache();
            uint8_t *cf = crowd_cf;
            if (cf) { arena_pal(); crowd_show(crowd, cf + ((frame / 3) % 3) * 256 * 192); }
            else draw_crowd(crowd);
            *crowd_dirty = true;
        }
        calm_drawn = false;
    } else if (!calm_drawn) { arena_load(); if (arena_px) { arena_pal(); crowd_show(crowd, arena_px); } *crowd_dirty = true; calm_drawn = true; }
    PF(0);
    const bool wipe = replay_wipe > 0 && r3_models, anim_ = wipe || phase == PH_CUT;      // 장마다 움직이는 그림
#ifdef SPIKE_HOST
    const int hs = anim_ ? HUD_NEW : hud_state(hud);
#else      // 박자가 시작하며 셈이 몰린 장(4ms 넘게)에는 바뀐 표시를 다음 장에 그린다: 같은 장에 겹치면 60장 시간을 넘긴다. 경기 장면이 이어질 때 한 번만 미룬다
    extern uint32_t game_t_upd; static bool late; const HudSig old = hud_sig;
    int hs = anim_ ? HUD_NEW : hud_state(hud);
    if ((hs == HUD_NEW || hs == HUD_CAP) && !anim_ && !late && hud_drawn && hud_gen == hud->gen && game_t_upd > 4u * 33514 && old.v[0] == hud_sig.v[0] && old.v[1] == hud_sig.v[1] && old.v[16] == hud_sig.v[16]) { hud_sig = old; hs = HUD_SAME; late = true; }
    else late = false;
#endif
    if (hs == HUD_NEW) cv_clear(hud, C_CLEAR);
    r3_begin();
    PF(1);
    if (phase == PH_CUT) { draw_cut(hud); hud_dim = 0; }
    else {
        if (rc.on) draw_floor_rc(); else draw_floor();
        PF(2);
        draw_shadows(); PF(3);
        draw_objects(); PF(4);
        draw_impact(); PF(5);
        draw_actors(); PF(4);
        if (hs == HUD_NEW) draw_hud(hud);
#ifndef SPIKE_HOST
        else if (hs == HUD_CAP) { memset(hud->px + CAP_Y * hud->w, C_CLEAR, (size_t)(16 * hud->w)); draw_caption(hud); cv_mark(hud, CAP_Y, CAP_Y + 16); hud->gen++; view_hud_from = CAP_Y; }
#endif
        else if (hs == HUD_BLINK) { cv_circle(hud, view_w - 33, 10, 2, hud_sig.v[21] ? C_LIVE : C_T0D); hud->gen++; }
        hud_dim_step(hud_box, 3); PF(6);
    }
    if(replay_on && hs == HUD_NEW) {
        cv_rect(hud,view_w-51,3,48,14,C_HUD);
        cv_text(hud,&FONT_COND,view_w-47,3,"리플레이",C_GOLD,0);
        if (rc.bg && replay_pass == 2 && replay_team >= 0) {      // 얼굴 컷: 누가 했나
            static const char *const WHAT[3] = {"득점", "블로킹", "디그"};
            const Player *d = &M.teams[replay_team].roster[replay_player]; char b[48];
            snprintf(b, sizeof(b), "%d  %s  %s", d->num, d->name, replay_kind == BK_BLOCK ? WHAT[1] : replay_kind == BK_DIG ? WHAT[2] : replay_team == after_w ? WHAT[0] : "");
            int cw = text_w(&FONT_REG, b) + 26;
            cv_sash(hud, 0, 172, cw, 18, C_HUD, 0); cv_sash(hud, 0, 172, 6, 18, replay_team ? C_T1 : C_T0, replay_team ? C_T1 : C_T0); cv_text(hud, &FONT_REG, 17, 175, b, C_WHITE, 0);
        } else cv_text(hud,&FONT_COND,view_w-66,view_w>256?156:176,"A 건너뛰기",C_WHITE,0);
    }
    if (wipe) {      // 넘김 띠: 왼쪽에서 들어와 덮고 오른쪽으로 빠진다
        int t = replay_team > 0 ? 1 : 0, w = view_w + 124, x = (int)lerpf(view_w + 28, -w - 96, replay_wipe / (2 * WIPE_T));
        // 겹친 띠 셋을 줄마다 다섯 토막으로 나눠 한 번씩만 칠한다 (겹쳐 칠하면 화면을 두 번 반 칠했다)
        const int e[6] = {0, 24, 70, w - 70, w - 24, w}; const uint8_t tc = t ? C_T1 : C_T0, ec[5] = {C_HUD, tc, C_HUD, tc, C_HUD};
        for (int y = 0; y < 192; y++) {
            uint8_t *row = hud->px + y * hud->w; const int x0 = x + (191 - y) / 2;
            for (int k = 0; k < 5; k++) { int a = maxi(x0 + e[k], 0), b = mini(x0 + e[k + 1], hud->w); if (b > a) memset(row + a, ec[k], (size_t)(b - a)); }
        }
        cv_mark(hud, 0, 192);
    }
    if (hs != HUD_SAME) hud_done(hud, !anim_);
    r3_end();
    if (rc.on && !replay_on) rc.on = false;
    if(replay_on) { rc_off(); memcpy(ps,replay_saved,sizeof(ps)); ball=live_ball;ball_ang=live_ball_angle;ball_axis=live_ball_axis;phase=live_phase; }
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
    static bool tex_loaded2;
#if defined(M3D) && !defined(SPIKE_HOST)
    if (r3_live_on()) { r3_live_drop(); tex_loaded2 = false; }
#endif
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
        fi += old_set(d) * FR_COUNT;   // 이야기 장면은 늘 원래 그림과 선수 머리 모양으로
        const SprFrame *fr = &SPR_FRAMES[fi];
        float s = a->scale * (48.0f / SPR_BASE_W) * (d->height ? d->height / 175.0f : 1.0f) * fr->scale_q12 / 4096.0f;   // scale 은 48폭 스프라이트 기준
        float breathe = a->lit ? sinf(stage_t * 2.4f + i) * 0.6f : 0;
        float fx = a->flip ? (fr->w - fr->fx) : fr->fx;
        float left = a->x - fx * s, top = 182 - fr->ground * s + breathe;
        V2 q[4] = {v2(left, top), v2(left + fr->w * s, top), v2(left + fr->w * s, top + fr->h * s), v2(left, top + fr->h * s)};
        int tu, tv;
        if (!spr_place(fi, fr->w, fr->h, &tu, &tv)) continue;
        float u0 = tu, u1 = u0 + fr->w, v0 = tv;
        if (a->flip) { float k = u0; u0 = u1; u1 = k; }
        int pal = a->lit ? actor_pal(a) : 26 + i;
        r3_ellipse(a->x, 183, 15 * a->scale / 2.3f, 3.5f, col_hex(0x000000), 10);
        r3_sprite(q, u0, v0, u1, v0 + fr->h, pal, 31);
    }
    r3_end();
}

// 시험용: 경기 중 L+SELECT 로 스파이크 컷신을 바로 재생
void view_debug_cut(void) {
    if (stage_on || replay_on || phase == PH_CUT || phase == PH_END) return;
    int ph = phase;
    static int n;
    static const int K[4] = {HL_SPIKE, HL_BLOCK, HL_DIG, HL_ACE};
    start_cut(K[n++ % 4], 0, R.lineup[0][4]); cut_ret = ph;   // 누를 때마다 스파이크 → 블로킹 → 디그 → 서브
}
