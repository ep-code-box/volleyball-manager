// 좌우 반전·원근·선수 키 배율은 조립 뒤 전신과 함께 적용한다.
#include "sprite_layers.h"
#include <limits.h>
#include <math.h>
#include <stdbool.h>
#include <string.h>

#define LAYER_MAX 256
#define Q16 65536

typedef struct {
    const SpriteLayerPart *part;
    int x0, y0, x1, y1;
    int32_t ci, si;
} PreparedPart;

static bool image_ok(const SpriteLayerImage *im) {
    return im->pixels && im->w && im->h && im->w <= LAYER_MAX && im->h <= LAYER_MAX &&
           im->stride >= im->w && im->bytes >= (size_t)(im->h-1)*im->stride+im->w;
}

static bool overlap(const uint8_t *out, size_t n, const SpriteLayerImage *im) {
    if (!im->pixels) return false;
    uintptr_t a = (uintptr_t)out, b = (uintptr_t)im->pixels;
    return a <= b ? b-a < n : a-b < im->bytes;
}

static int prepare(PreparedPart *out, const SpriteLayerPart *part, int w, int h) {
    memset(out, 0, sizeof(*out));
    if (!part->image.pixels) return SPR_LAYER_OK;
    if (!image_ok(&part->image) || !part->scale_q12 ||
        part->x_q8 < -65536 || part->x_q8 > 131072 ||
        part->y_q8 < -65536 || part->y_q8 > 131072 ||
        part->pivot_x_q8 < -65536 || part->pivot_x_q8 > 131072 ||
        part->pivot_y_q8 < -65536 || part->pivot_y_q8 > 131072) return SPR_LAYER_INVALID;
    float angle = (part->angle_q8 % (360*256)) * (3.14159265358979323846f/(180*256));
    float c = cosf(angle), s = sinf(angle), scale = part->scale_q12/4096.0f;
    float x0=1e9f, y0=1e9f, x1=-1e9f, y1=-1e9f;
    for (int i=0;i<4;i++) {
        float x=((i&1)?part->image.w:0)-part->pivot_x_q8/256.0f;
        float y=((i&2)?part->image.h:0)-part->pivot_y_q8/256.0f;
        float tx=part->x_q8/256.0f+scale*(x*c-y*s);
        float ty=part->y_q8/256.0f+scale*(x*s+y*c);
        x0=fminf(x0,tx);y0=fminf(y0,ty);x1=fmaxf(x1,tx);y1=fmaxf(y1,ty);
    }
    // 회전한 사각형 전체가 들어갈 여백을 변환 단계에서 확보해야 한다.
    if (x0 < -0.001f || y0 < -0.001f || x1 > w+0.001f || y1 > h+0.001f) return SPR_LAYER_BOUNDS;
    out->part=part;
    out->x0=(int)floorf(fmaxf(0,x0));out->y0=(int)floorf(fmaxf(0,y0));
    out->x1=(int)ceilf(fminf(w,x1));out->y1=(int)ceilf(fminf(h,y1));
    out->ci=(int32_t)lroundf(c/scale*Q16);out->si=(int32_t)lroundf(s/scale*Q16);
    return SPR_LAYER_OK;
}

static uint8_t over(uint8_t bottom, uint8_t top) {
    unsigned a=top>>5,b=bottom>>5;
    if (!a) return bottom;
    if (a==7 || !b) return top;
    unsigned wa=a*7,wb=b*(7-a),alpha=(wa+wb+3)/7;
    // 공통 팔레트의 색 번호를 섞지 않는다. 가장자리 알파는 두 층의 덮임을 합친다.
    return (uint8_t)((alpha<<5)|((wa>=wb?top:bottom)&31));
}

static void draw(uint8_t *out, unsigned stride, const PreparedPart *p) {
    if (!p->part) return;
    const SpriteLayerPart *part=p->part;
    int64_t dx=p->x0*256+128-part->x_q8;
    for (int y=p->y0;y<p->y1;y++) {
        int64_t dy=y*256+128-part->y_q8;
        int64_t sx=(int64_t)part->pivot_x_q8*256+(dx*p->ci+dy*p->si)/256;
        int64_t sy=(int64_t)part->pivot_y_q8*256+(-dx*p->si+dy*p->ci)/256;
        for (int x=p->x0;x<p->x1;x++,sx+=p->ci,sy-=p->si) {
            if (sx<0 || sy<0 || sx>=(int64_t)part->image.w*Q16 || sy>=(int64_t)part->image.h*Q16) continue;
            uint8_t color=part->image.pixels[(sy>>16)*part->image.stride+(sx>>16)];
            out[y*stride+x]=over(out[y*stride+x],color);
        }
    }
}

int sprite_layers_compose(uint8_t *out, size_t capacity, unsigned stride, const SpriteLayerPose *pose) {
    if (!out || !pose || !pose->w || !pose->h || pose->w>LAYER_MAX || pose->h>LAYER_MAX ||
        stride<pose->w || stride>UINT16_MAX) return SPR_LAYER_INVALID;
    size_t needed=(size_t)(pose->h-1)*stride+pose->w;
    if (capacity<needed || !image_ok(&pose->body) || pose->body.w!=pose->w || pose->body.h!=pose->h) return SPR_LAYER_INVALID;
    bool mask=pose->occlusion.pixels!=NULL;
    if (mask && (!image_ok(&pose->occlusion) || pose->occlusion.w!=pose->w || pose->occlusion.h!=pose->h)) return SPR_LAYER_INVALID;
    if (overlap(out,needed,&pose->body) || overlap(out,needed,&pose->occlusion) ||
        overlap(out,needed,&pose->back.image) || overlap(out,needed,&pose->front.image)) return SPR_LAYER_INVALID;
    PreparedPart back,front;
    int result=prepare(&back,&pose->back,pose->w,pose->h);
    if (result!=SPR_LAYER_OK) return result;
    result=prepare(&front,&pose->front,pose->w,pose->h);
    if (result!=SPR_LAYER_OK) return result;
    for (int y=0;y<pose->h;y++) memset(out+y*stride,0,pose->w);
    draw(out,stride,&back);
    for (int y=0;y<pose->h;y++) for (int x=0;x<pose->w;x++) {
        uint8_t body=pose->body.pixels[y*pose->body.stride+x];
        out[y*stride+x]=over(out[y*stride+x],body);
    }
    draw(out,stride,&front);
    if (mask) for (int y=0;y<pose->h;y++) for (int x=0;x<pose->w;x++) {
        uint8_t body=pose->body.pixels[y*pose->body.stride+x];
        unsigned a=((body>>5)*pose->occlusion.pixels[y*pose->occlusion.stride+x]+127)/255;
        out[y*stride+x]=over(out[y*stride+x],(uint8_t)((a<<5)|(body&31)));
    }
    return SPR_LAYER_OK;
}
