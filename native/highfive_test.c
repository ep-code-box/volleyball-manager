// 두 선수의 키·머리·좌우 방향이 달라도 실제 손 투영이 같은 곳에서 만나는지 검사한다.
#include <assert.h>
#include <stdio.h>
#include "../nds/source/view.c"
// 분리 스프라이트 실험 수학만 검사한다. 현재 게임의 교체 동작에는 연결되지 않는다.
// hand_world 의 역계산. 높이는 화면 높이(H_K 배)로 풀고 실제 높이로 돌려준다 (hand_world 와 같은 규칙)
static float highfive_jump(const Player *p,const SprFrame *fr,V3 meet) {
    float dz=meet.z-CAM_Z,h=(fr->ground-fr->ny)*tex_m(p,fr),y=meet.y*H_K;
    return clampf((y*(dz+h*sin_t)-h*(dz*cos_t+CAM_H*sin_t))/dz/H_K,0,1.15f);
}
static V3 highfive_stand(const Player *p,const SprFrame *fr,float dir,V3 meet,float jump) {
    float dz=meet.z-CAM_Z,df=dz*cos_t-(jump*H_K-CAM_H)*sin_t,db=dz*cos_t-(meet.y*H_K-CAM_H)*sin_t;
    return v3(cam_x+(meet.x-cam_x)*df/db-dir*(fr->nx-fr->fx)*tex_m(p,fr),0,meet.z);
}

int main(void) {
    float angle=CAM_DEG*3.14159265f/180;cos_t=cosf(angle);sin_t=sinf(angle);
    float worst=0;int n=0;
    for(int hair=0;hair<SPR_SETS;hair++)for(int h1=155;h1<=205;h1+=10)for(int h2=155;h2<=205;h2+=10)
    for(int side_=-1;side_<=1;side_+=2)for(int camera=-6;camera<=6;camera+=3) {
        cam_x=camera;Player players[2]={{.height=h1,.hair_style=hair},{.height=h2,.hair_style=(hair+1)%SPR_SETS}};
        const SprFrame *frames[2]={&SPR_FRAMES[hair_frame(&players[0],FR_CHEER1)],&SPR_FRAMES[hair_frame(&players[1],FR_CHEER1)]};
        V3 meet=v3(side_*1.9f,0,-2);
        for(int i=0;i<2;i++)meet.y=maxf(meet.y,hand_world(&players[i],v3(meet.x,0,meet.z),0,frames[i],i?-1:1).y);
        for(int i=0;i<2;i++) {
            float jump=highfive_jump(&players[i],frames[i],meet),direction=i?-1:1;
            V3 stand=highfive_stand(&players[i],frames[i],direction,meet,jump);
            V3 hand=hand_world(&players[i],stand,jump,frames[i],direction);
            float error=sqrtf((hand.x-meet.x)*(hand.x-meet.x)+(hand.y-meet.y)*(hand.y-meet.y)+(hand.z-meet.z)*(hand.z-meet.z));
            if(error>worst)worst=error;
            assert(error<.0001f);assert(jump>=0 && jump<=1.15f);n++;
        }
    }
    printf("두 선수 손 맞대기 %d조건, 최대 거리 오차 %.6fm\n",n,worst);return 0;
}
