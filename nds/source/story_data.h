// 자동 생성: tools/mkstory.py (story/*.txt)
#pragma once
#include <stdint.h>

enum { SO_SAY, SO_BG, SO_TITLE, SO_SHOW, SO_HIDE, SO_CHOICE, SO_OPT, SO_JUMP, SO_IF, SO_HUB, SO_MATCH, SO_END, SO_RETURN, SO_DO, SO_EMO, SO_EPISODE, SO_OPP, SO_ENDING };
// op, a, b, c(대상 라벨), d, e: 명령마다 뜻이 다르다 (story.c 참고)
typedef struct { uint8_t op, a, b; int16_t c, d, e; const char *s; uint8_t f, g; } SOp;   // f 스프라이트 프레임, g 얼굴 컷 표정
typedef struct { uint8_t kind, who, attr; int16_t val; } SEff;   // kind 0 자신감(x100) 1 능력치 2 피로 3 플래그 4 영입(who 선수, attr 명단 번호)
typedef struct { const char *name; int8_t kind, idx, portrait; } SChar;   // kind -1 감독 -2 스태프 0 우리 1 상대, portrait -1 없음
typedef struct { uint8_t chr, n; int16_t op; uint8_t ep, flag; } STalk;   // ep 화부터, flag 가 켜져 있을 때 (255 = 늘)
typedef struct { uint8_t pos, f, g; } STag;   // 대사의 pos 번째 글자가 나올 때 표정 전환
extern const STag STORY_TAGS[];
extern const SOp STORY_OPS[];
extern const SEff STORY_EFFS[];
extern const SChar STORY_CHARS[];
extern const char *const STORY_FLAGS[];
extern const STalk STORY_TALKS[];
#define STORY_NOPS 1222
#define STORY_NCHARS 27
#define STORY_NFLAGS 38
#define STORY_NTALKS 26
#define STORY_START 0
#define SFLAG_BRAIN 2   // 분석가: 상대 분석이 한 주에 둘
#define SFLAG_CHAMP 35
#define SFLAG_0 0   // 승부사
#define SFLAG_1 1   // 신중
#define SFLAG_2 2   // 분석가
#define SFLAG_3 3   // 세아마음
#define SFLAG_4 4   // 침착
#define SFLAG_5 5   // 패배
#define SFLAG_6 6   // 채원정보
#define SFLAG_7 7   // 해강승
#define SFLAG_8 8   // 예진약속
#define SFLAG_9 9   // 서연
#define SFLAG_10 10   // 지아
#define SFLAG_11 11   // 해솔
#define SFLAG_12 12   // 은비세아
#define SFLAG_13 13   // 은비마음
#define SFLAG_14 14   // 이군승
#define SFLAG_15 15   // 계속
#define SFLAG_16 16   // 세아복귀
#define SFLAG_17 17   // 다연잔류
#define SFLAG_18 18   // 하늘마음
#define SFLAG_19 19   // 재대결승
#define SFLAG_20 20   // 재대결패
#define SFLAG_21 21   // 하윤합류
#define SFLAG_22 22   // 이름유지
#define SFLAG_23 23   // 이름투표
#define SFLAG_24 24   // 세아확신
#define SFLAG_25 25   // 미끼다연
#define SFLAG_26 26   // 미끼보람
#define SFLAG_27 27   // 팔강승
#define SFLAG_28 28   // 하늘믿음
#define SFLAG_29 29   // 사강승
#define SFLAG_30 30   // 하늘완성
#define SFLAG_31 31   // 서진약속
#define SFLAG_32 32   // 마지막세아
#define SFLAG_33 33   // 마지막하윤
#define SFLAG_34 34   // 마지막은비
#define SFLAG_35 35   // 우승
#define SFLAG_36 36   // 진엔딩
#define SFLAG_37 37   // 준우승
