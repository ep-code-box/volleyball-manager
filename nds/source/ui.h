// 아래 화면: 세트 스코어, 문자중계, 선수 카드, 지시 카드, 작전판, 버튼 (터치 + 버튼)
#pragma once
#include "engine.h"
#include "gfx.h"

void ui_init(void);
void ui_log(const char *s);
void ui_toast(const char *s);
void ui_clear_log(void);
void ui_show_decision(const Decision *d);
void ui_hide_decision(void);
void ui_show_card(int team, int pi);
void ui_hide_card(void);
void ui_update(uint32_t down, uint32_t held, int tx, int ty, bool touched);
void ui_draw(Canvas *c);
bool ui_take_dirty(void);
