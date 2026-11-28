// 실제 화면 투영과 손 기준점이 일치하는지 모든 자세·방향·거리에서 검증한다.
#include <assert.h>
#include <stdio.h>
#include "../nds/source/view.c"
int main(void) {
    float th=38.0f*3.14159265f/180.0f; cos_t=cosf(th); sin_t=sinf(th);
    Player p={.height=180}; int n=0; float worst=0;
    for(int fi=0;fi<FR_COUNT*SPR_SETS;fi++) for(int d=-1;d<=1;d+=2)
    for(int z=0;z<=9;z+=3) for(int j=0;j<=1;j++) {
        cam_x=d*3; V3 foot=v3(2,0,z); const SprFrame *fr=&SPR_FRAMES[fi];
        V3 ball=hand_world(&p,foot,j,fr,d),b=proj_base(ball),f=proj_base(v3(foot.x,j,foot.z));
        float m=tex_m(&p,fr);
        float dx=absf(b.x-(f.x+d*(fr->nx-fr->fx)*m*f.z));
        float dy=absf(b.y-(f.y-(fr->ground-fr->ny)*m*f.z));
        float err=maxf(dx,dy); if(err>worst)worst=err; assert(err<0.002f);n++;
    }
    // 방향 경계에서 속도가 조금 바뀌어도 걷기와 옆걸음을 번갈아 고르지 않는다.
    phase=PH_AFTER; PState st={.vx=0.69f,.vz=1.0f,.dist=0.5f}; bool flip;
    int first=pick_frame(0,0,&st,&flip); st.vx=0.71f;
    assert(first==pick_frame(0,0,&st,&flip));
    st.gait_side=true; st.vx=0.69f; first=pick_frame(0,0,&st,&flip); st.vx=0.71f;
    assert(first==pick_frame(0,0,&st,&flip));
    // 새 중간 자세를 넣어도 접촉 시각의 그림과 손 계산이 모든 머리·방향에서 같아야 한다.
    int animations[]={AN_PASS,AN_DIG,AN_DIVE,AN_SET,AN_JUMPSET,AN_BLOCK,AN_SPIKE,AN_QUICK};
    for(unsigned ai=0;ai<sizeof(animations)/sizeof(animations[0]);ai++) {
        int an=animations[ai]; assert(ADEF[an].n>=6);
        for(int k=1;k<ADEF[an].n;k++) assert(ADEF[an].k[k].t>ADEF[an].k[k-1].t);
        for(int hair=0;hair<SPR_SETS;hair++) for(int team=0;team<2;team++) for(int facing=0;facing<8;facing++) {
            Player pl={.height=180,.hair_style=hair}; PState pose={.an=an,.at=0,.facing=facing}; bool fl; float dir;
            int frame=pick_frame(team,0,&pose,&fl);
            assert(contact_fr(team,&pl,an,facing,&dir)==&SPR_FRAMES[hair_frame(&pl,frame)]);
            assert((fl?-1.0f:1.0f)==dir);
        }
    }
    printf("실제 화면 손·공 투영 %d조건 검증, 최대 오차 %.5f픽셀\n",n,worst);
    return 0;
}
