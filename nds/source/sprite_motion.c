#include "sprite_motion.h"
#include "sprite_data.h"
#include <math.h>
#include <stddef.h>
#include <string.h>

static const SpriteMotionClip *get(int id) {
    if(id<0 || (unsigned)id>=SPR_MOTION_COUNT)return NULL;
    const SpriteMotionClip *clip=&SPR_MOTIONS[id];
    return clip->keys && clip->count ? clip:NULL;
}
int sprite_motion_find(const char *name) {
    if(!name)return -1;
    for(unsigned i=0;i<SPR_MOTION_COUNT;i++)if(SPR_MOTIONS[i].name && !strcmp(SPR_MOTIONS[i].name,name))return (int)i;
    return -1;
}
int sprite_motion_sample(int id,float time) {
    const SpriteMotionClip *clip=get(id);
    if(!clip || !isfinite(time))return -1;
    float start=clip->keys[0].time,end=clip->keys[clip->count-1].time;
    if(clip->loop && end>start){time=start+fmodf(time-start,end-start);if(time<start)time+=end-start;}
    unsigned lo=0,hi=clip->count;
    while(lo+1<hi){unsigned mid=(lo+hi)/2;if(clip->keys[mid].time<=time)lo=mid;else hi=mid;}
    int frame=clip->keys[lo].frame;
    return frame<FR_COUNT?frame:-1;
}
int sprite_motion_cycle(int id,float distance,bool backward) {
    const SpriteMotionClip *clip=get(id);
    if(!clip || !clip->loop || !(clip->distance_per_cycle>0) || !isfinite(distance))return -1;
    float phase=distance/clip->distance_per_cycle;phase-=floorf(phase);
    if(backward)phase=0.999999f-phase;
    float first=clip->keys[0].time,last=clip->keys[clip->count-1].time;
    return sprite_motion_sample(id,first+(last-first)*phase);
}
bool sprite_motion_contains(int id,int frame) {
    const SpriteMotionClip *clip=get(id);
    if(!clip)return false;
    for(unsigned i=0;i<clip->count;i++)if(clip->keys[i].frame==frame)return true;
    return false;
}
float sprite_motion_start(int id,float fallback) {
    const SpriteMotionClip *clip=get(id);return clip?clip->keys[0].time:fallback;
}
float sprite_motion_end(int id,float fallback) {
    const SpriteMotionClip *clip=get(id);return clip?fmaxf(fallback,clip->keys[clip->count-1].time):fallback;
}
