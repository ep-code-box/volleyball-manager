// tools/mkui.py 가 만든다 — 손으로 고치지 말 것
#pragma once
#include <stdint.h>
#define SKIN_PAL0 232
#define SKIN_NPAL 23
typedef struct Skin { uint8_t k; const uint8_t *px; } Skin;   // px: (2k+1)^2, 0 투명 1 채움 2.. 팔레트
extern const uint16_t SKIN_PAL[SKIN_NPAL];
extern const Skin SKIN_PANEL;
extern const Skin SKIN_BOX;
extern const Skin SKIN_BTN;
extern const Skin SKIN_SLOT;
