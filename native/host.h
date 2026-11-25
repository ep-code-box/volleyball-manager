// PC(Godot) 판 본체 API
#pragma once
#include <stdbool.h>
#include <stdint.h>

void host_init(int scale, uint32_t seed);   // scale: 위 화면 3D 해상도 배수 (1~4)
int host_scale(void);
// 한 프레임 (1/60초). down: 이번에 눌린 키, held: 누르고 있는 키 (KEY_* 비트), 터치는 아래 화면 좌표
int host_frame(uint32_t down, uint32_t held, int tx, int ty, bool touching);   // 비트0 경기 화면, 비트1 아래 화면 새로 그림
void host_top(uint8_t *rgba);      // 256*S x 192*S x 4
void host_bottom(uint8_t *rgba);   // 256 x 192 x 4
