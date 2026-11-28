#include "sprite_attachments.h"
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define ATTACH_CACHE 24

typedef struct {
    int frame, key;
    uint32_t used;
} AttachmentCache;
static AttachmentCache cache[ATTACH_CACHE];
static uint8_t *allocation, *pixels;
static uint32_t clock_;
uint32_t sprite_attachment_errors, sprite_attachment_composes;

bool sprite_attachments_active(void) {
    return SPR_ATTACHMENTS.bald_body && !SPR_BUILTIN_HAIR &&
        SPR_ATTACHMENTS.pose_count==FR_COUNT && SPR_ATTACHMENTS.mounts && SPR_ATTACHMENTS.hair &&
        SPR_ATTACHMENTS.style_count && SPR_ATTACHMENTS.style_count<=256 &&
        SPR_ATTACHMENTS.view_count && SPR_ATTACHMENTS.view_count<=256;
}

void sprite_attachments_reset(void) {
    // 수직 귀선 전송 대기 포인터가 남을 수 있으므로 버퍼 수명은 유지한다.
    clock_=0;
    for(int i=0;i<ATTACH_CACHE;i++)cache[i]=(AttachmentCache){.frame=-1,.key=-1};
    sprite_attachment_errors=sprite_attachment_composes=0;
}

int sprite_attachments_key(int frame,int style,float sway,float velocity) {
    if (!sprite_attachments_active() || frame<0 || frame>=FR_COUNT || style<0 ||
        !isfinite(sway) || !isfinite(velocity)) return -1;
    style%=SPR_ATTACHMENTS.style_count;
    const SpriteHairMount *mount=&SPR_ATTACHMENTS.mounts[frame];
    if(mount->view>=SPR_ATTACHMENTS.view_count)return -1;
    const SpriteHairView *view=&SPR_ATTACHMENTS.hair[style*SPR_ATTACHMENTS.view_count+mount->view];
    if(!view->back || !view->back_count)return -1;
    int target=(int)lroundf(fmaxf(-1,fminf(1,sway))*4096),direction=velocity<-.01f?-1:(velocity>.01f?1:0);
    int best=0,cost=INT_MAX;
    for(unsigned i=0;i<view->back_count;i++) {
        int d=abs(target-view->back[i].sway_q12);
        if(direction && view->back[i].velocity_sign && direction!=view->back[i].velocity_sign)d+=1024;
        if(d<cost){best=(int)i;cost=d;}
    }
    return (style<<16)|best;
}

static SpriteLayerPart mounted(const SpriteHairPiece *piece,const SpriteHairMount *mount) {
    return (SpriteLayerPart){.image=piece->image,.pivot_x_q8=piece->pivot_x_q8,.pivot_y_q8=piece->pivot_y_q8,
        .x_q8=mount->x_q8,.y_q8=mount->y_q8,.scale_q12=mount->scale_q12,.angle_q8=mount->angle_q8};
}

const uint8_t *sprite_attachments_frame(int frame,int key,const uint8_t *body,const SprFrame *geometry) {
    if(key<0 || !sprite_attachments_active())return body;
    if(frame<0 || frame>=FR_COUNT || !body || !geometry || !geometry->w || !geometry->h ||
       (size_t)geometry->w*geometry->h>SPR_BYTES){sprite_attachment_errors++;return body;}
    unsigned style=(unsigned)key>>16,variant=(unsigned)key&65535;
    const SpriteHairMount *mount=&SPR_ATTACHMENTS.mounts[frame];
    if(style>=SPR_ATTACHMENTS.style_count || mount->view>=SPR_ATTACHMENTS.view_count){sprite_attachment_errors++;return body;}
    const SpriteHairView *view=&SPR_ATTACHMENTS.hair[style*SPR_ATTACHMENTS.view_count+mount->view];
    if(!view->back || variant>=view->back_count){sprite_attachment_errors++;return body;}
    if(!pixels) {
        allocation=malloc((size_t)(ATTACH_CACHE+1)*SPR_BYTES+31);
        if(!allocation){sprite_attachment_errors++;return body;}
        pixels=(uint8_t *)(((uintptr_t)allocation+31)&~(uintptr_t)31);
        for(int i=0;i<ATTACH_CACHE;i++)cache[i]=(AttachmentCache){.frame=-1,.key=-1};
    }
    int oldest=0;
    for(int i=0;i<ATTACH_CACHE;i++) {
        if(cache[i].frame==frame && cache[i].key==key){cache[i].used=++clock_;return pixels+(size_t)i*SPR_BYTES;}
        if(cache[i].used<cache[oldest].used)oldest=i;
    }
    SpriteLayerImage mask={0};
    if(mount->occlusion_count) {
        if(!mount->occlusion_runs){sprite_attachment_errors++;return body;}
        uint8_t *data=pixels+(size_t)ATTACH_CACHE*SPR_BYTES;
        memset(data,0,(size_t)geometry->w*geometry->h);
        for(unsigned i=0;i<mount->occlusion_count;i++) {
            SpriteMaskRun run=mount->occlusion_runs[i];
            if(run.y>=geometry->h || run.x>=geometry->w || run.n>geometry->w-run.x){sprite_attachment_errors++;return body;}
            memset(data+run.y*geometry->w+run.x,255,run.n);
        }
        mask=(SpriteLayerImage){data,(size_t)geometry->w*geometry->h,geometry->w,geometry->h,geometry->w};
    }
    SpriteLayerPose pose={.w=geometry->w,.h=geometry->h,
        .body={body,(size_t)geometry->w*geometry->h,geometry->w,geometry->h,geometry->w},
        .front=mounted(&view->front,mount),.back=mounted(&view->back[variant].piece,mount),.occlusion=mask};
    uint8_t *output=pixels+(size_t)oldest*SPR_BYTES;
    if(sprite_layers_compose(output,SPR_BYTES,geometry->w,&pose)!=SPR_LAYER_OK){sprite_attachment_errors++;return body;}
    cache[oldest]=(AttachmentCache){.frame=frame,.key=key,.used=++clock_};sprite_attachment_composes++;
    return output;
}
