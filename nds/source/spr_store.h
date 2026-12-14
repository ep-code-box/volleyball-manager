// 선수 그림 압축 데이터 읽기 (v0.3 2단계, docs/PLAN_v0.3.0.md 축 B)
// NDS: 롬 파일 시스템(NitroFS)의 spr_lz.bin 에서 필요한 프레임만 읽는다 → 실행 메모리에 0.94MB 를 올리지 않는다
// PC 판(SPIKE_HOST)·SPR_IN_RAM 빌드: 예전처럼 sprite_data.c 의 SPR_LZ 배열을 바로 쓴다
#pragma once
#include <stdbool.h>
#include <stdint.h>

bool spr_store_init(void);              // 시작할 때 한 번. 실패하면 false (NDS: 롬 파일 시스템을 못 엶)
const uint8_t *spr_store_frame(int fi); // 프레임 fi 의 LZ 압축 데이터 (다음 호출 전까지 유효)
const char *spr_store_error(void);      // 실패 이유 (화면 표시용)
