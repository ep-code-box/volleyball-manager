// 자동 생성: tools/mkportrait.py (portraits/raw/*.png)
#pragma once
#include <stdint.h>

#define PT_W 112
#define PT_H 136
#define PT_NCOL 96
enum { PE_NEUTRAL, PE_SMILE, PE_SAD, PE_FIERCE, PE_SURPRISE, PE_ANGRY, PE_COUNT };   // 표정
enum {   // 인물
    PTC_EUNBI,
    PTC_SEA,
    PTC_COUNT
};
enum {   // 이미지 (인물 × 표정)
    PT_EUNBI_NEUTRAL,
    PT_EUNBI_SMILE,
    PT_EUNBI_SAD,
    PT_EUNBI_FIERCE,
    PT_EUNBI_SURPRISE,
    PT_EUNBI_ANGRY,
    PT_SEA_NEUTRAL,
    PT_COUNT
};
extern const int16_t PORTRAIT_OF[PTC_COUNT][PE_COUNT];   // 인물·표정 → 이미지 번호 (없는 표정은 기본)
extern const uint8_t PORTRAIT_PIX[PT_COUNT][PT_W * PT_H];
extern const uint16_t PORTRAIT_PAL[PT_COUNT][PT_NCOL];
