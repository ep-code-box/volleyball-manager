// 선수마다 다른 겉모습을 정한다 (2026-12-27 사용자 "선수 개성이 뚜렷해 지겠네").
// 초상이 있는 선수의 머리는 초상 그대로, 없는 선수는 이름으로 정한다. 장비는 그 선수의 자리와 특기에서 나오므로 보면 어떤 선수인지 짐작이 된다
#include <string.h>
#include "look.h"

static const struct { const char *name; uint8_t hair, band; } FACE[] = {
    {"노은비", HAIR_SHORT}, {"차민서", HAIR_LONGSWEEP}, {"오다연", HAIR_BOBCENTER}, {"박세아", HAIR_BUNSLICK}, {"서하늘", HAIR_BOBSWEPT}, {"백하윤", HAIR_SHORT}, {"이다온", HAIR_BUNSLICK}, {"윤채원", HAIR_BRAID},
    {"김서진", HAIR_SHORT}, {"한채윤", HAIR_BRAID}, {"엘레나 보리소바", HAIR_LONG}, {"정하율", HAIR_BOBCENTER}, {"윤소담", HAIR_BRAID}, {"신아름", HAIR_SHORT}, {"백지우", HAIR_PONYBANGS}, {"박하린", HAIR_BOB},
    {"조아라", HAIR_BOBSWEPT}, {"송유나", HAIR_SHORT}, {"문서하", HAIR_LONGSWEEP}, {"오유진", HAIR_BUNLOCKS}, {"모니카 로하스", HAIR_BUNSLICK}, {"양효주", HAIR_BOBCENTER}, {"서예린", HAIR_PONYBANGS}, {"고은비", HAIR_BUNSLICK},
    {"최다빈", HAIR_BUN}, {"임가온", HAIR_BOBSWEPT}, {"남궁린", HAIR_BUNLOCKS}, {"하예슬", HAIR_BRAID}, {"류지안", HAIR_SHORT}, {"장민서", HAIR_LONGSWEEP}, {"나윤", HAIR_BUNLOCKS}, {"강보람", HAIR_BOB},
    {"임소율", HAIR_BUNSLICK}, {"정유리", HAIR_BOB}, {"한예진", HAIR_BOBSWEPT}, {"최다솜", HAIR_LONGSWEEP}, {"김나래", HAIR_BUNLOCKS}, {"윤가람", HAIR_BUNLOCKS}, {"도은솔", HAIR_BUNLOCKS}, {"김라희", HAIR_LONGSWEEP},
    {"유채아", HAIR_BOB}, {"송지민", HAIR_PONYBANGS}, {"이수아", HAIR_BUNSLICK}, {"조하린", HAIR_BOBSWEPT}, {"남윤서", HAIR_BOBCENTER}, {"강해솔", HAIR_BOBSWEPT}, {"문지아", HAIR_LONGSWEEP}, {"최하람", HAIR_LONGSWEEP},
    {"권도경", HAIR_LONGSWEEP}, {"서지원", HAIR_SHORT}, {"국보람", HAIR_BRAID}, {"이레나 노박", HAIR_LONG}, {"유노 하나에", HAIR_SHORT, BAND_TOWEL}, {"아츠이 유카", HAIR_BOBSWEPT}, {"타카이 카베", HAIR_BOBCENTER}, {"멘톨리나 쿨로바", HAIR_LONG},
    {"시미루 미나", HAIR_SHORT}, {"유게 노보리", HAIR_BOBSWEPT}, {"하리츠키 타마코", HAIR_BUNLOCKS}, {"하리카에 스루", HAIR_BRAID}, {"네츠 사마코", HAIR_BUNLOCKS}, {"유부네 나나", HAIR_SHORT}, {"캡사이나 페퍼로바", HAIR_PONYBANGS}, {"코시 이타미", HAIR_BOBCENTER},
};

Look look_of(const Player *p) {
    uint32_t h = 2166136261u;
    for (const char *c = p->name; c && *c; c++) h = (h ^ (uint8_t)*c) * 16777619u;
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
    static const uint8_t FREE[16] = {HAIR_CROP, HAIR_LOW, HAIR_SPIKY, HAIR_HALF, HAIR_LONGBANGS, HAIR_CROPBACK, HAIR_CROP, HAIR_LOW, HAIR_PONYBANGS, HAIR_TWIN, HAIR_SPIKY, HAIR_BOBCENTER, HAIR_HALF, HAIR_BUNLOCKS, HAIR_LONGSWEEP, HAIR_BRAID};
    static const uint8_t BANDS[8] = {BAND_TEAM, 0, 0, BAND_THIN, 0, 0, BAND_BLACK, 0};
    Look k = {FREE[h & 15], LEG_PADS, ARM_ELBOW, BANDS[h >> 4 & 7]};
    if (k.hair == HAIR_TWIN && p->age > 23) k.hair = HAIR_LOW;
    for (unsigned i = 0; p->name && i < sizeof(FACE) / sizeof(FACE[0]); i++) if (!strcmp(FACE[i].name, p->name)) { k.hair = FACE[i].hair; k.band = FACE[i].band; break; }
    int a = h >> 8 & 3, b = h >> 12 & 3;
    // 다리: 많이 구르는 리베로는 긴 보호대, 무릎을 아끼는 노장은 타이즈, 높이 뛰는 공격수는 종아리 슬리브, 신인은 긴 양말
    if (p->pos == POS_L || (p->traits & (TR_DIG_MASTER | TR_RECV_MASTER))) k.leg = LEG_LONGPADS;
    else if (p->age >= 31 || (p->age >= 29 && p->pos == POS_MB)) k.leg = LEG_TIGHTS;
    else if (p->a[A_JUMP] >= 78 && p->pos != POS_S) k.leg = LEG_CALF;
    else if (p->age <= 21) k.leg = LEG_SOCKS;
    else k.leg = (uint8_t[]){LEG_PADS, LEG_SOCKS, LEG_PADS, LEG_LONGPADS}[a];
    // 팔: 강서브·거포는 어깨부터 손목까지 토시, 세터는 손목 밴드, 리베로는 팔꿈치 밴드
    if ((p->traits & TR_POWER_SERVE) || p->a[A_SERVE_POWER] >= 80) k.arm = b & 1 ? ARM_BLACK : ARM_WHITE;
    else if (p->pos == POS_S) k.arm = ARM_WRIST;
    else if (p->pos != POS_L) k.arm = (uint8_t[]){ARM_ELBOW, ARM_BARE, ARM_WRIST, ARM_ELBOW}[b];
    return k;
}
