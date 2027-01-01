// 자동 생성: tools/mk3d.py (3D 모델 동작 시험판)
#pragma once
#include "sprite_data.h"
#define M3D_N 1704      // 머리 모양 한 세트의 장면 수
#ifdef SPIKE_HOST
#define M3D_SETS 5   // 머리 모양 세트 수 (장면 번호 + 세트 × M3D_N)
#else
#define M3D_SETS 1   // DS 는 실시간 3D
#endif
#define M3D_LZ_MAX 2340
#define M3_BASE 2000   // 장면 번호가 이 값 이상이면 3D 동작 (아래는 원래 선수 그림)
enum {M3_SPIKE, M3_BACKATK, M3_QUICK, M3_TIP, M3_ROLL, M3_SET, M3_SETFAST, M3_BACKSET, M3_JSET, M3_JSETFAST, M3_JBACKSET, M3_PASSLOW, M3_PASS, M3_PASSCHEST, M3_DIVE, M3_DIVE_NE, M3_DIVE_SE, M3_RUNBACK, M3_SRV_STAND, M3_SRV_UNDER, M3_SRV_SPIKE, M3_SRV_JF, M3_BLOCK, M3_WALK, M3_CARRY, M3_JOG, M3_RUN, M3_IDLE, M3_WAIT, M3_NETWAIT, M3_NETUP, M3_FOCUS, M3_FOCUS2, M3_HUDDLE, M3_CHEER, M3_CHEER2, M3_SAD, M3_SAD2, M3_HIFIVE, M3_BOUNCE, M3_READY, M3_WALK_UP, M3_WALK_DN, M3_JOG_UP, M3_JOG_DN, M3_SET_UP, M3_SET_DN, M3_SETFAST_UP, M3_SETFAST_DN, M3_BACKSET_UP, M3_BACKSET_DN, M3_JSET_UP, M3_JSET_DN, M3_JSETFAST_UP, M3_JSETFAST_DN, M3_JBACKSET_UP, M3_JBACKSET_DN, M3_LUNGE, M3_PANCAKE, M3_DIGROLL, M3_SIDE_N, M3_SIDE_F, M3_BLOCKN, M3_BLOCKF, M3_SAD3, M3_SAD4, M3_CHEER3, M3_HIGH2, M3_PUSH, M3_DUMP, M3_DIGKNEE, M3_DIGHIGH, M3_COUNT};
#define M3D_N0 1057      // 그림에서 온 장면 수 (나머지는 tools/mkmoves.py)
#define M3_MOVES 41      // motion.bin 에서 M3_LUNGE 의 번호
#define M3D_VERT 1   // 위아래로 돌아선 동작이 들어 있다
#define M3D_FOCUS 1  // 서브를 기다리는 자세 두 가지가 들어 있다
typedef struct { uint16_t first, n; } M3Clip;
extern const M3Clip M3D_CLIP[];
extern const int16_t M3D_T[];        // 장면마다 나오는 시각(1/1000초, 0 = 공에 닿는 순간)
extern const uint32_t M3D_OFF[], M3D_LEN[];
extern const SprFrame M3D_FRAMES[];   // M3D_N × M3D_SETS
extern const uint8_t M3D_LZ[];
