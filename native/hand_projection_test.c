// 실제 화면 투영과 손 기준점이 일치하는지 모든 자세·방향·거리에서 검증한다.
#include <assert.h>
#include <stdio.h>
#include "../nds/source/view.c"
int main(void) {
    float th=CAM_DEG*3.14159265f/180.0f; cos_t=cosf(th); sin_t=sinf(th);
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
    phase=PH_SETUP; R.serving=1; PState st={.vx=0.69f,.vz=1.0f,.dist=0.5f}; bool flip;
    int first=pick_frame(0,0,&st,&flip); st.vx=0.71f;
    assert(first==pick_frame(0,0,&st,&flip));
    // 같은 경기에서도 느린 자리 이동과 급한 수비 이동은 다르게 골라야 한다.
    phase=PH_PLAY;bi=0;R.nbeats=1;R.beats[0].kind=BK_SET;R.beats[0].team=0;
    int walks[]={FR_WALK0,FR_WALK1,FR_WALK2,FR_WALK3,FR_WALK4,FR_WALK5,FR_WALK6,FR_WALK7};
    const float phase_sample[8]={0.05f,0.20f,0.36f,0.48f,0.55f,0.72f,0.87f,0.98f};
    for(int k=0;k<8;k++) {
        PState walk={.pos={-4,0,3},.vx=1,.vz=0.8f,.dist=1.08f*phase_sample[k],.jt=-1};
        assert(pick_frame(0,0,&walk,&flip)==walks[k]);
    }
    // 규칙 G2: 2m 안쪽으로 물러날 때만 네트를 본 채 뒷걸음, 더 멀면 돌아서 간다 (docs/ENGINE_SPEC.md)
    // 뒷걸음도 새 8장을 역순으로 쓰고 예전 4장 대체 이름으로 돌아가지 않는다.
    R.beats[0].team=1;
    for(int k=0;k<8;k++) {
        PState back={.pos={-4,0,3},.home={-5,0,3},.vx=-1,.dist=1.08f*(1-phase_sample[7-k]),.jt=-1};
        assert(pick_frame(0,0,&back,&flip)==walks[7-k] && !flip);
        PState far=back; far.home.x=-7; far.gait_moving=far.gait_back=false; pick_frame(0,0,&far,&flip); assert(flip);
    }
    R.beats[0].team=0;
    PState wait={.pos={-4,0,3},.jt=-1};
    assert(pick_frame(0,0,&wait,&flip)==FR_IDLE0);
    R.beats[0].team=1;
    assert(pick_frame(0,0,&wait,&flip)==FR_DIG0);
    wait.pos.x=-0.9f;assert(pick_frame(0,0,&wait,&flip)==FR_BLOCKREADY);
    wait.pos.x=-4;wait.home=wait.pos;wait.an=AN_PASS;wait.at=-0.7f;      // 규칙 M4: 다 와 있을 때만 받는 자세를 미리 잡는다
    assert(pick_frame(0,0,&wait,&flip)==FR_DIG0);
    wait.at=-0.18f;assert(pick_frame(0,0,&wait,&flip)==FR_DIG_MID1);
    wait.at=0;assert(pick_frame(0,0,&wait,&flip)==FR_DIG1);
    phase=PH_SETUP;wait.an=AN_NONE;R.serving=1;
    assert(pick_frame(0,0,&wait,&flip)==FR_DIG0);
    phase=PH_AFTER;assert(pick_frame(0,0,&wait,&flip)==FR_IDLE0);
    phase=PH_SETUP;R.serving=1; st.vx=0.69f; first=pick_frame(0,0,&st,&flip); st.vx=0.71f;
    assert(first==pick_frame(0,0,&st,&flip));
    phase=PH_PLAY;
    // 새 중간 자세를 넣어도 접촉 시각의 그림과 손 계산이 모든 머리·방향에서 같아야 한다.
    int animations[]={AN_PASS,AN_DIG,AN_DIVE,AN_SET,AN_JUMPSET,AN_BLOCK,AN_SPIKE,AN_QUICK,AN_PASSSIDE,AN_PASSLOW,AN_PASSCHEST,AN_DIGKNEE,AN_DIGLOW,AN_DIGSIDE,AN_DIGHIGH};
    for(unsigned ai=0;ai<sizeof(animations)/sizeof(animations[0]);ai++) {
        int an=animations[ai]; assert(ADEF[an].n>0); if(ai<8) assert(ADEF[an].n>=6);
        for(int k=1;k<ADEF[an].n;k++) assert(ADEF[an].k[k].t>ADEF[an].k[k-1].t);
        for(int hair=0;hair<SPR_SETS;hair++) for(int team=0;team<2;team++) for(int facing=0;facing<8;facing++) {
            Player pl={.height=180,.hair_style=hair}; PState pose={.an=an,.at=0,.facing=facing}; bool fl; float dir;
            int frame=pick_frame(team,0,&pose,&fl);
            assert(contact_fr(team,&pl,an,facing,&dir)==&SPR_FRAMES[hair_frame(&pl,frame)]);
            assert((fl?-1.0f:1.0f)==dir);
        }
    }
    // 서브 위치까지 오래 걸려도 남은 거리를 순간이동으로 건너뛰지 않는다.
    phase=PH_SETUP;phase_t=3;R.serving=0;R.server=0;R.serve_pos=v3(-9,0,2);toss_t=-1;
    M.teams[0].roster[0].height=180;ps[0][0]=(PState){.pos={-6,0,2},.jt=-1};
    int carry[]={FR_CARRY0,FR_CARRY1,FR_CARRY2,FR_CARRY3,FR_CARRY4,FR_CARRY5,FR_CARRY6,FR_CARRY7};
    for(int hair=0;hair<SPR_SETS;hair++) {
        M.teams[0].roster[0].hair_style=hair;
        V3 low=v3(99,99,99),high=v3(-99,-99,-99);
        for(int k=0;k<8;k++) {
            PState *server=&ps[0][0];server->vx=-1;server->dist=1.12f*phase_sample[k];
            assert(pick_frame(0,0,server,&flip)==carry[k] && flip);
            update_setup(1.0f/60);
            const SprFrame *fr=&SPR_FRAMES[hair_frame(&M.teams[0].roster[0],carry[k])];
            V3 attached=hand_world(&M.teams[0].roster[0],server->pos,0,fr,-1);
            assert(absf(ball.x-attached.x)<0.00001f && absf(ball.y-attached.y)<0.00001f);
            low.x=minf(low.x,ball.x);high.x=maxf(high.x,ball.x);low.y=minf(low.y,ball.y);high.y=maxf(high.y,ball.y);
        }
        printf("머리%d 공 받침 보행 주기 흔들림 가로 %.3fm 세로 %.3fm\n",hair,high.x-low.x,high.y-low.y);
        assert(high.x-low.x<0.12f && high.y-low.y<0.12f);
    }
    update_setup(1.0f/60);assert(toss_t<0 && ps[0][0].pos.x==-6);
    // 규칙 P3: 자리에 서면 네트 쪽으로 돌아설 틈(길어야 0.6초)을 두고 튕기기 시작한다
    ps[0][0].pos=R.serve_pos;int turnf=0;while(toss_t<0 && turnf<45){update_setup(1.0f/60);turnf++;}
    assert(toss_t==0 && turnf>1 && ps[0][0].pos.x==R.serve_pos.x);
    printf("실제 화면 손·공 투영 %d조건 검증, 최대 오차 %.5f픽셀\n",n,worst);
    return 0;
}
