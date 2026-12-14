// 구면 패널의 회전·반지름과 리플레이 회전 기록을 검사한다.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "host.h"
#include "../nds/source/view.c"
extern float *r3_host_fb(int *w,int *h);
static const float I4[4] = {1, 0, 0, 1};   // 변형 없음 (view.c 의 공 그리기와 같은 값)
int main(void) {
    host_init(1,777);r3_begin();draw_ball_surface(128,96,20,0,0.5f,I4);
    int w,h;float *fb=r3_host_fb(&w,&h);float *first=malloc(w*h*4*sizeof(float));memcpy(first,fb,w*h*4*sizeof(float));
    int changed=0;
    for(int k=1;k<=12;k++) {
        r3_begin();draw_ball_surface(128,96,20,k*0.22f,0.5f,I4);int covered=0,diff=0;
        for(int y=0;y<h;y++) for(int x=0;x<w;x++) {
            int i=(y*w+x)*4;
            if(fb[i+3]>0.5f) {float dx=x+0.5f-128,dy=y+0.5f-96;assert(dx*dx+dy*dy<20.01f*20.01f);covered++;}
            if(absf(fb[i]-first[i])+absf(fb[i+1]-first[i+1])+absf(fb[i+2]-first[i+2])>0.2f)diff++;
        }
        assert(covered>1000 && covered<1300);assert(diff>100);changed++;
    }
    // 한 바퀴를 넘는 각도도 그대로 기록해 리플레이 보간이 반대로 돌아가지 않게 한다.
    replay_frames=calloc(REPLAY_N,sizeof(ReplayFrame));replay_write=replay_count=0;
    ball_ang=6.2f;ball_axis=0.4f;replay_record(0.01f);ball_ang=6.5f;replay_record(0.01f);
    assert(replay_frames[0].ball_angle==6.2f && replay_frames[1].ball_angle==6.5f);
    assert(lerpf(replay_frames[0].ball_angle,replay_frames[1].ball_angle,0.5f)>6.3f);
    // 실제 렌더러의 각도별 확대 비교 자료를 저장한다.
    r3_begin();r3_rect(0,0,256,192,col_hex(0x555b65),31);
    for(int j=0;j<3;j++)for(int i=0;i<4;i++)draw_ball_surface(32+64*i,32+64*j,23,(j*4+i)*0.22f,0.5f,I4);
    fb=r3_host_fb(&w,&h);FILE *out=fopen("/tmp/spike_ball_rotation.ppm","wb");assert(out);fprintf(out,"P6\n%d %d\n255\n",w,h);
    for(int i=0;i<w*h;i++){unsigned char rgb[3];for(int c=0;c<3;c++)rgb[c]=(unsigned char)clampf(fb[i*4+c]*255,0,255);fwrite(rgb,1,3,out);}fclose(out);
    free(first);puts("공 구면 패널 12각도 회전·경계·화면 변화·리플레이 각도 기록 통과");return 0;
}
