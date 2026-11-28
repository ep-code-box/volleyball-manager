// 공 접촉 보호 구간과 보행 거리 주기의 실제 프레임 선택을 검사한다.
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "sprite_motion.h"
#include "sprite_data.h"
static const SpriteMotionKey contact[]={ {-.3f,FR_DIG0},{-.1f,FR_DIG_MID2},{-.02f,FR_DIG1},{.1f,FR_DIG_FOLLOW} };
static const SpriteMotionKey walk[]={ {0,FR_WALK0},{.5f,FR_WALK4},{1,FR_WALK0} };
const SpriteMotionClip SPR_MOTIONS[]={ {"contact",contact,4,false,0},{"walk",walk,3,true,1.08f} };
const unsigned SPR_MOTION_COUNT=2;
int main(void) {
    assert(sprite_motion_find("contact")==0 && sprite_motion_find("walk")==1 && sprite_motion_find("missing")==-1);
    assert(sprite_motion_sample(0,-1)==FR_DIG0);
    assert(sprite_motion_sample(0,-.021f)==FR_DIG_MID2);
    assert(sprite_motion_sample(0,-.02f)==FR_DIG1);
    assert(sprite_motion_sample(0,0)==FR_DIG1 && sprite_motion_sample(0,.075f)==FR_DIG1);
    assert(sprite_motion_sample(0,.1f)==FR_DIG_FOLLOW);
    assert(sprite_motion_sample(0,NAN)==-1 && sprite_motion_sample(8,0)==-1);
    assert(sprite_motion_cycle(1,0,false)==FR_WALK0);
    assert(sprite_motion_cycle(1,.54f,false)==FR_WALK4);
    assert(sprite_motion_cycle(1,1.08f,false)==FR_WALK0);
    assert(sprite_motion_cycle(1,.1f,true)==FR_WALK4);
    assert(sprite_motion_cycle(1,-1.08f,false)==FR_WALK0);
    assert(sprite_motion_contains(1,FR_WALK4) && !sprite_motion_contains(1,FR_DIG0));
    assert(sprite_motion_start(0,99)==-.3f && sprite_motion_start(-1,99)==99);
    assert(sprite_motion_end(0,.3f)==.3f && sprite_motion_end(0,0)==.1f);
    puts("공 접촉 보호 시각·거리 기반 보행·역방향·주기 이음·예외 입력 검사 통과");
    return 0;
}
