// 자동 생성: tools/mksprite.py
#pragma once
#include <stdint.h>

typedef struct { int16_t hx, hy, ha, fx, nx, ny; uint16_t scale_q12; uint8_t w, h, ground; } SprFrame;   // 머리 중심, 고개 각도(도), 발 x, 가까운 손, 표시 배율(Q12)
extern const uint8_t SPR_LZ[];       // 프레임마다 LZ77 압축 (풀면 해당 SprFrame.w*h 바이트 A3I5)
extern const uint32_t SPR_LZ_OFF[];  // 프레임 → SPR_LZ 안 시작 위치 (세트 k 의 프레임 i = k*FR_COUNT+i)
extern const uint8_t SPR_HAIR[];     // 64x16 (헤어 장식 4종, 예전 방식)
extern const SprFrame SPR_FRAMES[];
extern const uint16_t SPR_STORAGE_SCALE_Q12[];   // 자세 보정을 적용하기 전 저장 칸 복원 배율
#define SPR_W 160
#define SPR_H 128
#define SPR_GROUND 108
#define SPR_BASE_W 96   // 무대 배율의 기존 기준 폭
#define SPR_BYTES 9632   // 최대 압축 해제 크기, 캐시 행은 32바이트 정렬
#define SPR_BUILTIN_HAIR 1   // 1이면 완성 그림, 0이면 분리 머리 부품을 실행 중 조립
#define SPR_SETS 4   // 헤어 모양별 프레임 세트 (gpt_h0r, gpt_h1r, gpt_h2r, gpt_r0) — 선수 hair_style 로 고른다
#define SPR_STAND_H 101.0f   // IDLE0 서 있는 키(텍셀)

enum {
    FR_IDLE0,
    FR_IDLE1,
    FR_READY0,
    FR_READY1,
    FR_RUN0,
    FR_RUN1,
    FR_RUN2,
    FR_RUN3,
    FR_SIDE0,
    FR_SIDE1,
    FR_WALK0,
    FR_WALK0_WALK1,
    FR_WALK1,
    FR_WALK1_WALK2,
    FR_PASS0,
    FR_PASS1,
    FR_PASSSIDE,
    FR_OVERPASS,
    FR_DIG0,
    FR_DIG1,
    FR_DIVE0,
    FR_DIVE1,
    FR_DIVE2,
    FR_ROLL0,
    FR_ROLL1,
    FR_PANCAKE,
    FR_DIGKNEE,
    FR_DIGLOW,
    FR_DIGSIDE0,
    FR_DIGSIDE1,
    FR_DIGHIGH0,
    FR_DIGHIGH1,
    FR_SET0,
    FR_SET1,
    FR_BACKSET,
    FR_JUMPSET0,
    FR_JUMPSET1,
    FR_UNDERSET,
    FR_APPR0,
    FR_APPR1,
    FR_JUMPUP,
    FR_BACKSWING,
    FR_HIT,
    FR_FOLLOW,
    FR_TIP,
    FR_ROLLSHOT,
    FR_PUSH,
    FR_LAND,
    FR_BLOCKREADY,
    FR_BLOCK0,
    FR_BLOCK1,
    FR_SOFTBLOCK,
    FR_STOSS,
    FR_SJUMPBACK,
    FR_SJUMPHIT,
    FR_FTOSS,
    FR_FHIT,
    FR_BOUNCE,
    FR_CHEER0,
    FR_CHEER1,
    FR_CHEER2,
    FR_SAD0,
    FR_SAD1,
    FR_HUDDLE,
    FR_WALK2,
    FR_WALK2_WALK3,
    FR_WALK3,
    FR_RUN4,
    FR_RUN5,
    FR_SIDE2,
    FR_SIDE3,
    FR_RCVCHEST,
    FR_RCVLOW,
    FR_DIG_MID1,
    FR_DIG_MID2,
    FR_DIG_FOLLOW,
    FR_DIG_RECOVER,
    FR_DIVE_PUSH,
    FR_DIVE_FLIGHT,
    FR_DIVE_LAND,
    FR_SET_RAISE,
    FR_SET_CATCH,
    FR_SET_FOLLOW,
    FR_SET_RECOVER,
    FR_BLOCK_CROUCH,
    FR_BLOCK_FALL,
    FR_BLOCK_LAND,
    FR_SPIKE_ELBOW,
    FR_SPIKE_ACCEL,
    FR_SPIKE_LAND,
    FR_CARRY0,
    FR_CARRY0_CARRY1,
    FR_CARRY1,
    FR_CARRY1_CARRY2,
    FR_CARRY2,
    FR_CARRY2_CARRY3,
    FR_CARRY3,
    FR_CARRY4,
    FR_CARRY4_CARRY5,
    FR_CARRY5,
    FR_CARRY5_CARRY6,
    FR_CARRY6,
    FR_CARRY6_CARRY7,
    FR_CARRY7,
    FR_WALK4,
    FR_WALK4_WALK5,
    FR_WALK5,
    FR_WALK5_WALK6,
    FR_WALK6,
    FR_WALK6_WALK7,
    FR_WALK7,
    FR_RUN0_RUN4,
    FR_RUN4_RUN1,
    FR_RUN1_RUN2,
    FR_RUN2_RUN5,
    FR_RUN5_RUN3,
    FR_RUN3_RUN0,
    FR_APPR1_JUMPUP,
    FR_JUMPUP_BACKSWING,
    FR_SET_FOLLOW_SET_RECOVER,
    FR_SET0_BACKSET,
    FR_DIVE_PUSH_DIVE_FLIGHT,
    FR_COUNT
};
// 대체 프레임: 그림이 생기면 FRAMES 에 들어와 이 줄이 사라진다
#define FR_BACK0 FR_WALK3
#define FR_BACK1 FR_WALK2
#define FR_BACK2 FR_WALK1
#define FR_BACK3 FR_WALK0
#define FR_JOG0 FR_RUN0
#define FR_JOG1 FR_RUN4
#define FR_JOG2 FR_RUN1
#define FR_JOG3 FR_RUN2
#define FR_JOG4 FR_RUN5
#define FR_JOG5 FR_RUN3
#define FR_SHUF0 FR_SIDE0
#define FR_SHUF1 FR_SIDE2
#define FR_SHUF2 FR_SIDE1
#define FR_SHUF3 FR_SIDE3
// 방향별 프레임: SPR_DIR[프레임][0 NE, 1 N, 2 SE, 3 S] (그림이 없으면 그 프레임 그대로)
extern const uint8_t SPR_DIR[][4];
#define SPR_PAL_COLORS 32
extern const uint8_t SPR_RGB[32][3];
extern const uint8_t SPR_GROUP[32];   // 2 피부, 4 머리, 6 상의, 0 원화 고정색
