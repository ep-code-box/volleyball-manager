// 자동 생성: tools/mkstory.py (story/*.txt)
#pragma once
#include <stdint.h>

enum { SO_SAY, SO_BG, SO_TITLE, SO_SHOW, SO_HIDE, SO_CHOICE, SO_OPT, SO_JUMP, SO_IF, SO_HUB, SO_MATCH, SO_END, SO_RETURN, SO_DO, SO_EMO };
// op, a, b, c(대상 라벨), d, e: 명령마다 뜻이 다르다 (story.c 참고)
typedef struct { uint8_t op, a, b; int16_t c, d, e; const char *s; uint8_t f, g; } SOp;   // f 스프라이트 프레임, g 얼굴 컷 표정
typedef struct { uint8_t kind, who, attr; int16_t val; } SEff;   // kind 0 자신감(x100) 1 능력치 2 피로 3 플래그
typedef struct { const char *name; int8_t kind, idx, portrait; } SChar;   // kind -1 감독 -2 스태프 0 우리 1 상대, portrait -1 없음
typedef struct { uint8_t chr, n; int16_t op; } STalk;
typedef struct { uint8_t pos, f, g; } STag;   // 대사의 pos 번째 글자가 나올 때 표정 전환
extern const STag STORY_TAGS[];
extern const SOp STORY_OPS[];
extern const SEff STORY_EFFS[];
extern const SChar STORY_CHARS[];
extern const char *const STORY_FLAGS[];
extern const STalk STORY_TALKS[];
#define STORY_NOPS 169
#define STORY_NCHARS 10
#define STORY_NFLAGS 6
#define STORY_NTALKS 5
#define STORY_START 0
#define SFLAG_0 0   // 승부사
#define SFLAG_1 1   // 신중
#define SFLAG_2 2   // 분석가
#define SFLAG_3 3   // 세아마음
#define SFLAG_4 4   // 침착
#define SFLAG_5 5   // 패배
