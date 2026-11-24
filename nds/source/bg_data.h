// 자동 생성: tools/mkbg.py (art/src/bg_*.png)
#pragma once
#include <stdint.h>

#define BGI_W 256
#define BGI_H 192
#define BGI_NRICH 120
#define BGI_NLITE 28
enum { BGI_GYM, BGI_OFFICE, BGI_LOCKER, BGI_TITLE, BGI_COUNT };
extern const uint8_t BGI_RICH_PIX[BGI_COUNT][BGI_W * BGI_H];
extern const uint16_t BGI_RICH_PAL[BGI_COUNT][BGI_NRICH];
extern const uint8_t BGI_LITE_PIX[BGI_COUNT][BGI_W * BGI_H];
extern const uint16_t BGI_LITE_PAL[BGI_COUNT][BGI_NLITE];
#define ARENA_N 192
extern const uint8_t ARENA_PIX[BGI_W * BGI_H];
extern const uint16_t ARENA_PAL[ARENA_N];
#define UIBG_N 56
extern const uint8_t UIBG_PIX[BGI_W * BGI_H];
extern const uint16_t UIBG_PAL[3][UIBG_N];
