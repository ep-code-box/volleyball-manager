// 자동 생성: tools/mkcut.py
#pragma once
#include <stdint.h>

#define CUT_W 256
#define CUT_H 144
#define CUT_NCOL 192
#define CUT_FPS 15
// 컷신 = 그림 몇 장(LZ77) + 프레임마다 카메라 키 {그림 번호(-1 흰 번쩍임), 줌×256, 중심x×8, 중심y×8}
#define CUT_SPIKE_N 37
#define CUT_SPIKE_NP 3
extern const uint16_t CUT_SPIKE_PAL[CUT_NCOL];
extern const uint8_t CUT_SPIKE_LZ[];
extern const uint32_t CUT_SPIKE_OFF[CUT_SPIKE_NP];
extern const int16_t CUT_SPIKE_KEY[CUT_SPIKE_N][4];
#define CUT_BLOCK_N 37
#define CUT_BLOCK_NP 3
extern const uint16_t CUT_BLOCK_PAL[CUT_NCOL];
extern const uint8_t CUT_BLOCK_LZ[];
extern const uint32_t CUT_BLOCK_OFF[CUT_BLOCK_NP];
extern const int16_t CUT_BLOCK_KEY[CUT_BLOCK_N][4];
#define CUT_DIG_N 37
#define CUT_DIG_NP 3
extern const uint16_t CUT_DIG_PAL[CUT_NCOL];
extern const uint8_t CUT_DIG_LZ[];
extern const uint32_t CUT_DIG_OFF[CUT_DIG_NP];
extern const int16_t CUT_DIG_KEY[CUT_DIG_N][4];
