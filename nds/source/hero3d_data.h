// 자동 생성: tools/mkhero.py
#pragma once
#define HERO_FRONT 1008      // 카메라를 보는 면 (사각형도 하나)
#define HERO_VERT 2763
#define HERO_PAIRS 10
static const uint8_t HERO_PAIR[HERO_PAIRS][2] = {{0,11}, {0,14}, {11,12}, {14,15}, {2,5}, {2,8}, {5,6}, {8,9}, {0,1}, {1,2}};      // 두 뼈를 반씩 섞는 행렬: 20번 자리부터
// 파일: 표지, 머리 목록, 몸 목록, 손 목록, 손 그림, 옷 그림 (팀마다 한 벌)
#define HERO_BODY 18
#define HERO_HAND 19
#define HERO_HTEX 20
#define HERO_KIT 21
#define HERO_SKIN 22      // 목·귀·뺨 옆 피부 목록
#define HERO_N 40
#define HERO_HTEX_BYTES 24576      // 손 그림 + 살색 단계 그림 (0x34000)
#define HERO_KIT_BYTES 65536
