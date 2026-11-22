// 위 화면: TV 중계 (사이드 하이 앵글) + 하이라이트 컷인
#pragma once
#include "engine.h"
#include "gfx.h"

extern Match M;

void view_init(uint32_t seed);
void view_update(float dt);
void view_draw(Canvas *hud, Canvas *crowd, bool *crowd_dirty);
void view_skip_set(void);
void view_demo_cut(void);
void view_cam(float *zoom, float *tex_x, float *tex_y);   // 관중 배경 확대용
void view_resolve(int card);          // 결정 카드 선택
void view_set_speed(float s);
float view_speed(void);
void view_toggle_cut(void);
const char *view_debug(void);
bool view_cut_enabled(void);
bool view_deciding(void);
bool view_over(void);
