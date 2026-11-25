// tools/mklogo.py 가 만든다 — 손으로 고치지 말 것
#pragma once
#include <stdint.h>
#define LOGO_W 251
#define LOGO_H 61
#define LOGO_PAL0 184
#define LOGO_N 13
extern const uint8_t LOGO_PIX[LOGO_W * LOGO_H];   // 0 = 투명, k = 팔레트 LOGO_PAL0 + k - 1
extern const uint16_t LOGO_PAL[LOGO_N];
