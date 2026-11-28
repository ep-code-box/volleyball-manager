// 새 원화의 실제 키 시간을 기존 공 접촉 시계와 보행 거리 위상에 연결한다.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct { float time; uint16_t frame; } SpriteMotionKey;
typedef struct {
    const char *name;
    const SpriteMotionKey *keys;
    uint16_t count;
    bool loop;
    float distance_per_cycle;
} SpriteMotionClip;
extern const SpriteMotionClip SPR_MOTIONS[];
extern const unsigned SPR_MOTION_COUNT;
int sprite_motion_find(const char *name);
int sprite_motion_sample(int clip,float time);
int sprite_motion_cycle(int clip,float distance,bool backward);
bool sprite_motion_contains(int clip,int frame);
float sprite_motion_start(int clip,float fallback);
float sprite_motion_end(int clip,float fallback);
