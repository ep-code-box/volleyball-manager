// 해설: 캐스터(C_)와 해설위원(A_). 한 번에 한 사람만 말한다. 대사는 tools/voice/lines.py
#pragma once
#include <stdbool.h>
#include "engine.h"
#include "voice_data.h"
extern bool vo_on;
void vo_tick(float dt);
void vo_reset(void);                         // 말을 끊고 비운다
bool vo_talking(void);
void vo_begin(const Match *m);               // 경기 시작
void vo_serve(const Match *m, const Rally *r);
void vo_beat(const Match *m, const Rally *r, int i, float speed);
void vo_point(const Match *m, const Rally *r, PointInfo info);
void vo_say(int group);
void plat_voice_init(void);
bool plat_voice_ready(int clip);             // 미리 읽어 둔다. 준비되면 true (NDS 는 여러 화면에 나눠 읽는다)
void plat_voice(int clip, float rate);       // rate: 1 보다 크면 빠르고 높게
