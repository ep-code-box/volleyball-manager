// 효과음. 게임 코드는 여기 함수만 부르고, 실제로 내는 일은 NDS(sound.c)·PC(host → scripts/sound.gd)가 한다
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "sound_data.h"

void snd(int id, float vol, float pan);                    // vol 0~1, pan -1 왼쪽 ~ 1 오른쪽
void snd_after(int id, float vol, float pan, float sec);   // 조금 뒤에
void snd_tick(float dt);                                   // 매 화면: 예약한 소리
void snd_crowd(float level);                               // 관중 웅성거림 크기 0~1
void plat_snd_init(void);
void plat_snd(int id, float vol, float pan);
void plat_snd_crowd(float level);
