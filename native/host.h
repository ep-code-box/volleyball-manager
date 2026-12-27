// PC(Godot) 판 본체 API
#pragma once
#include <stdbool.h>
#include <stdint.h>

void host_init(int scale, uint32_t seed);   // scale: 위 화면 3D 해상도 배수 (1~4)
int host_scale(void);
void host_wide(int w, bool land);           // 가로 모드: 중계 화면 폭 (256~456)
void host_set_save_path(const char *path);   // Godot의 user:// 절대 경로 (안드로이드)
// 한 프레임 (1/60초). down: 이번에 눌린 키, held: 누르고 있는 키 (KEY_* 비트), 터치는 아래 화면 좌표
int host_frame(uint32_t down, uint32_t held, int tx, int ty, bool touching);
int host_frame_el(uint32_t down, uint32_t held, int tx, int ty, bool touching, int el);   // el 프레임을 한 번에 진행·한 번 그림
int host_layers(uint8_t *out, int cap);   // GPU 모드: 관중석·HUD RGBA + 배경색 + 카메라 (host.c)
extern int r3_gpu;                        // 1 이면 소프트웨어로 칠하지 않고 삼각형 목록만 (r3d_host.c)
int r3_gpu_export(uint8_t *out, int cap);
int r3_gpu_tex(uint8_t *out, int cap);   // 비트0 경기 화면, 비트1 아래 화면 새로 그림
extern int r3_models;
int r3_cut_frames(const uint8_t *in, int n);   // 3D 컷신 (cut3d.c)
int r3_cut_export(uint8_t *out);
int host_sounds(uint8_t *out);                 // 이번에 난 소리 (sound.h)
int r3_actor_export(uint8_t *out);      // 이번 화면의 모델 선수 목록 (r3d.h R3Actor, 최대 16명)
// 온라인 대전의 전송 (scripts/net.gd 가 나른다). 메시지는 앞 4바이트가 길이
int host_net_cmd(void);                        // 새로 시킨 일: 종류 | 값 << 8, 없으면 -1
int host_net_out(uint8_t *out);                // 보낼 메시지 하나 (전체 바이트 수, 없으면 0)
int host_net_in(const uint8_t *in);            // 받은 메시지 하나
int host_net_rooms(const uint8_t *in);         // 찾은 방: 개수, 이어서 방마다 {팀, 버전 같음}
void host_top(uint8_t *rgba);      // 256*S x 192*S x 4
void host_bottom(uint8_t *rgba);   // 256 x 192 x 4
