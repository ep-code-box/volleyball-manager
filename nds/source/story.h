// 스토리 모드: 타이틀, 대사 장면, 주간 허브(훈련·면담·상대 분석), 경기 연결
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "gfx.h"

bool plat_save(const void *data, int size);   // 저장 (NDS: main.c, PC: native/host.c)
bool plat_load(void *data, int size);
extern char save_why[16];                    // 저장이 안 된 까닭

void story_init(void);                 // 타이틀 화면에서 시작
// 경기 화면(중계 + 감독 태블릿)이 돌아가는 중인가: 이때는 main 이 view/ui 를 그대로 돌린다
bool story_match_mode(void);
int story_music(void);                   // 경기 밖에서 어울리는 음악
bool story_talking(void);               // 대사가 나오는 장면인가
bool story_in_story_match(void);       // 스토리 경기 (끝나면 "계속" → 이야기로)
void story_match_done(void);
void story_free_again(void);          // 일반 대전이 끝났다: 팀 고르기로
void story_update(uint32_t down, uint32_t held, int tx, int ty, bool touched, float dt);
void story_draw_top(Canvas *hud);      // 무대 위에 얹는 글자 (제목 카드 등)
void story_draw_sub(Canvas *c);        // 아래 화면
bool story_take_dirty(void);
void story_redraw(void);
