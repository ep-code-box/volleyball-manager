// 한 프레임의 게임 흐름 (NDS main.c 와 Godot 판 native/host.c 가 같이 쓴다)
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "gfx.h"

typedef struct {
    bool in_match;      // 경기 화면 (아니면 스토리 화면)
    bool crowd_dirty;   // 관중(뒤 배경) 비트맵을 다시 보내야 한다
    bool sub_dirty;     // 아래 화면을 이번에 다시 그렸다
} GameFrame;

void game_init(uint32_t seed);
// el: 흐른 수직 귀선 수 (1~4)
GameFrame game_frame(Canvas *hud, Canvas *crowd, Canvas *sub, uint32_t down, uint32_t held, int tx, int ty, bool touched, int el);
// 플랫폼이 채운다: 이번 프레임에 아래 화면을 다시 그릴 시간 여유가 있나 (NDS: 주사선 위치, PC: 늘 참)
bool plat_sub_room(void);
#ifndef SPIKE_HOST
int plat_lines(void);            // 이번 화면의 일을 시작한 수직 귀선부터 지난 주사선 수 (한 번 도는 데 263줄)
void plat_frame_gate(void);      // 그리기 전에 부른다: 앞 장이 화면에 나갈 때까지 기다린다 (갱신까지는 앞 장이 나가기 전에 미리 한다)
bool plat_room(int lines);       // 주사선이 이만큼 드는 일을 지금 해도 박자(초당 60장 또는 30장)를 지키나
#endif
// 성능 표시 (L): game_frame 안에서 잰 값
extern uint32_t game_t_upd, game_t_draw, game_t_ui;
