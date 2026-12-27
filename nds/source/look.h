// 선수의 겉모습: 머리 모양·보조 장비·헤어밴드. 화면에만 쓰고 선수 자료(세이브·온라인 규격)에는 넣지 않는다
#pragma once
#include "common.h"
#define LOOK_HAIRS 18      // 머리 모양 가짓수: tools/blender/hair.py STYLES 와 같은 순서
enum { HAIR_BOB, HAIR_SHORT, HAIR_BUN, HAIR_LONG, HAIR_BRAID, HAIR_BOBCENTER, HAIR_BOBSWEPT, HAIR_BUNSLICK, HAIR_BUNLOCKS, HAIR_PONYBANGS, HAIR_LONGBANGS, HAIR_LONGSWEEP, HAIR_CROP, HAIR_SPIKY, HAIR_CROPBACK, HAIR_HALF, HAIR_LOW, HAIR_TWIN };
enum { LEG_PADS, LEG_LONGPADS, LEG_CALF, LEG_SOCKS, LEG_TIGHTS };      // 무릎 보호대만 · 긴 보호대 · 종아리 슬리브 · 긴 양말 · 허벅지 타이즈
enum { ARM_ELBOW, ARM_BARE, ARM_BLACK, ARM_WHITE, ARM_WRIST };         // 팔꿈치 밴드 · 맨팔 · 검정 토시 · 흰 토시 · 손목 밴드
enum { BAND_NONE, BAND_TOWEL, BAND_TEAM, BAND_BLACK, BAND_THIN };      // 헤어밴드: 넓은 흰 수건 · 팀 색 · 검정 · 가는 흰 띠
typedef struct { uint8_t hair, leg, arm, band; } Look;
Look look_of(const Player *p);
