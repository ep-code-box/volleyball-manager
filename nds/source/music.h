// 배경 음악. 어떤 곡을 틀지는 game.c 가 화면을 보고 정하고, 바꿀 때는 앞 곡이 잦아든 뒤 새 곡이 나온다
#pragma once
#include <stdint.h>
#include "music_data.h"
void mus_play(int slot, float vol);      // 매 화면 부른다. slot 이 바뀌면 갈아탄다 (-1: 끈다)
void mus_tick(float dt);
void plat_music_init(void);
void plat_music(int slot);               // 처음부터 튼다 (-1: 멈춘다)
void plat_music_vol(float v);
void plat_music_tick(void);              // NDS: 파일에서 읽어 풀어 넣는다
