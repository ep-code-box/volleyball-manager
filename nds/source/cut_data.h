// 자동 생성: tools/mkcut.py
#pragma once
#include <stdint.h>

#define CUT_W 256
#define CUT_H 144
#define CUT_NCOL 192
#define CUT_FPS 15
#define CUT_SPIKE_N 37
extern const uint16_t CUT_SPIKE_PAL[CUT_NCOL];
extern const uint8_t CUT_SPIKE_LZ[];   // 프레임마다 LZ77 압축 (swiDecompressLZSSWram)
extern const uint32_t CUT_SPIKE_OFF[CUT_SPIKE_N];
