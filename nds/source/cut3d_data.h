// 자동 생성: tools/mkcut3d.py
#pragma once
#include <stdint.h>
extern const int16_t CUT_SIL_V[226][2];
extern const uint16_t CUT_SIL_T[218][3], CUT_SIL_N[5];      // 종류마다 삼각형 구간
#define CUT_HAND_W 71
#define CUT_HAND_H 84
extern const uint8_t CUT_HAND[CUT_HAND_W * CUT_HAND_H];   // 0 없음 1 선 2~4 피부 밝기
