// 선수 그림 자리 배정 (NDS r3d.c 와 PC r3d_host.c 가 같이 쓴다).
// 텍스처 뱅크 두 장을 화면마다 번갈아 쓴다: 지금 화면에 나가는 뱅크는 절대 건드리지 않고, 쉬는 뱅크에 이번 화면의 그림을 모두 채운 뒤 통째로 바꾼다.
// (2026-12-20 실기 깜빡임: 기기 에뮬레이터는 3D를 따로 나중에 그려서, 그리는 중에 텍스처를 빼고 덮어쓰면 선수가 번쩍였다)
#pragma once
#include <stdint.h>
#include <stdbool.h>
#define TP_W 512
#define TP_H 256
#define TP_ROW 128   // 두 줄로 나눈다 (가장 큰 그림 높이 128)
#define TP_MAX 24
typedef struct { int16_t frame; int16_t u, v, w, h; } TexSpot;
void tp_reset(void);
int tp_begin(void);                             // 새 화면: 쉬는 뱅크 번호를 돌려준다
// 그림 자리 찾기. 0 = 이미 그 자리에 있음, 1 = 새로 올려야 함, -1 = 자리 없음
int tp_place(int frame, int w, int h, int *u, int *v);
extern int tp_fail;                             // 자리가 모자랐던 횟수 (검사용)
