// 자동 생성: tools/mkportrait.py (portraits/raw/*.png)
#pragma once
#include <stdint.h>

#define PT_W 112
#define PT_H 136
#define PT_NCOL 96
enum {
    PT_COACH,
    PT_EUNBI,
    PT_SEA,
    PT_COUNT
};
extern const uint8_t PORTRAIT_PIX[PT_COUNT][PT_W * PT_H];
extern const uint16_t PORTRAIT_PAL[PT_COUNT][PT_NCOL];
