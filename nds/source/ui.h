// 아래 화면: 세트 스코어, 문자중계, 선수 카드, 지시 카드, 작전판, 버튼 (터치 + 버튼)
#pragma once
#include "engine.h"
#include "gfx.h"

void ui_init(void);
void ui_sync(void);      // 화면에 보일 기록·체력·버릇을 지금 값으로 (랠리를 계산하기 직전, 점수가 난 순간)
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
int ui_state(void);      // 가로 모드가 감독 화면을 꺼낼지 본다: 비트0 꼭 골라야 한다, 비트1 작전판이 열려 있다, 비트2 경기가 끝났다, 비트8~ 알림 글 상자의 폭 (없으면 0)
