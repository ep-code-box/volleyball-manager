// 실제 인덱스 텍셀로 앞뒤 순서·팔 가림·회전·배율·잘림 거부를 검사한다.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "sprite_layers.h"

static SpriteLayerImage image(const uint8_t *data,unsigned w,unsigned h) {
    return (SpriteLayerImage){data,w*h,w,h,w};
}
static SpriteLayerPart part(const uint8_t *data,unsigned w,unsigned h,int x,int y) {
    return (SpriteLayerPart){.image=image(data,w,h),.x_q8=x*256,.y_q8=y*256,.scale_q12=4096};
}
int main(void) {
    uint8_t body[64]={0},mask[64]={0},out[80],saved[80];
    uint8_t back[]={0xe2},front[]={0xe3};
    SpriteLayerPose pose={.w=8,.h=8,.body=image(body,8,8)};
    pose.back=part(back,1,1,3,3);pose.front=part(front,1,1,3,3);
    body[3*8+3]=0xe1;
    memset(out,0x9a,sizeof(out));
    assert(sprite_layers_compose(out,sizeof(out),10,&pose)==SPR_LAYER_OK);
    assert(out[3*10+3]==0xe3);
    for(int y=0;y<8;y++) assert(out[y*10+8]==0x9a && out[y*10+9]==0x9a);
    mask[3*8+3]=255;pose.occlusion=image(mask,8,8);
    assert(sprite_layers_compose(out,sizeof(out),10,&pose)==SPR_LAYER_OK);
    assert(out[3*10+3]==0xe1);
    body[3*8+3]=0;pose.front.image.pixels=NULL;
    assert(sprite_layers_compose(out,sizeof(out),10,&pose)==SPR_LAYER_OK);
    assert(out[3*10+3]==0xe2);
    memset(body,0,sizeof(body));pose.occlusion.pixels=NULL;pose.back.image.pixels=NULL;
    uint8_t pattern[]={0xe1,0xe2,0xe3,0xe4};
    pose.front=part(pattern,2,2,4,4);pose.front.pivot_x_q8=256;pose.front.pivot_y_q8=256;
    pose.front.angle_q8=90*256;
    assert(sprite_layers_compose(out,sizeof(out),10,&pose)==SPR_LAYER_OK);
    assert(out[3*10+3]==0xe3 && out[3*10+4]==0xe1);
    assert(out[4*10+3]==0xe4 && out[4*10+4]==0xe2);
    pose.front.angle_q8=0;pose.front.scale_q12=8192;
    assert(sprite_layers_compose(out,sizeof(out),10,&pose)==SPR_LAYER_OK);
    for(int y=2;y<6;y++) for(int x=2;x<6;x++) assert(out[y*10+x]==pattern[(y-2)/2*2+(x-2)/2]);
    memset(out,0x6b,sizeof(out));memcpy(saved,out,sizeof(out));
    pose.front.x_q8=0;
    assert(sprite_layers_compose(out,sizeof(out),10,&pose)==SPR_LAYER_BOUNDS);
    assert(!memcmp(out,saved,sizeof(out)));
    pose.front.x_q8=4*256;pose.front.image.bytes=1;
    assert(sprite_layers_compose(out,sizeof(out),10,&pose)==SPR_LAYER_INVALID);
    assert(!memcmp(out,saved,sizeof(out)));
    pose.front.image.bytes=4;pose.front.image.pixels=out;
    assert(sprite_layers_compose(out,sizeof(out),10,&pose)==SPR_LAYER_INVALID);
    assert(!memcmp(out,saved,sizeof(out)));
    pose.front.image.pixels=pattern;
    assert(sprite_layers_compose(out,77,10,&pose)==SPR_LAYER_INVALID);
    assert(!memcmp(out,saved,sizeof(out)));
    puts("머리 부품의 앞뒤 순서·팔 가림·90도 회전·균등 배율·잘림 및 손상 거부 검사 통과");
    return 0;
}
