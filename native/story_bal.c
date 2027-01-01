// 이야기 1~8화 승률: 훈련을 대충 고른 판과 착실히 준비한 판으로 나눠, 경기마다 40번씩 겨룬다. 저장 파일을 건드리지 않게 꼭 make story-bal 로 돌린다
//  둘째 인자 (없으면 0): 0 = 리부트도 감독(AI)이 지시를 고른다 / 1 = 사람 흉내: 리부트는 원래 대형 그대로이고 지시·카드·작전타임을 하나도 안 고른다 (상대만 감독이 맡는다)
#include <stdio.h>
#include <stdlib.h>
#include "host.h"
#include "../nds/source/story.c"
static void k(uint32_t d){host_frame(d,d,-1,-1,false);host_frame(0,0,-1,-1,false);}
int main(int c,char**v){int R=c>1?atoi(v[1]):80;const int HUMAN=c>2?atoi(v[2]):0;host_init(1,1);int N=40;      // R: 처음부터 끝까지 가는 판 수 (반은 대충, 반은 준비)
 static float w[2][9];static int n[2][9];static float ovr[2][9];
 for(int run=0;run<R;run++){int prep=run&1;S.title_sel=0;start_story();
  for(int st=0;S.mode!=MODE_TITLE&&st<20000;st++){
   if(S.mode==MODE_SCENE){if(S.choice_on)S.choice_sel=randi_range(0,S.choice_n-1);k(KEY_A);}
   else if(S.mode==MODE_HUB){int ch[8],op[8];int go;
     float fat=0;for(int i=0;i<7;i++)fat+=S.ours.roster[i].fatigue/7.f;
     if(!S.trained)go=0;else if(prep&&!S.indiv_done)go=1;else if(prep&&!S.talked&&talk_avail(ch,op,5))go=2;else if(prep&&!S.analyzed)go=3;else go=4;
     S.hub_row_on=false;S.hub_sel=go;k(KEY_A);
     if(go==0&&S.mode==MODE_TRAIN){static int r;S.tr_menu=fat>30?6:prep?(r++%6):randi_range(0,5);S.tr_int=prep?1:0;k(KEY_A);}
     if(go==1){S.row_sel=randi_range(0,6);} }
   else if(S.mode==MODE_TALKPICK){S.choice_sel=0;k(KEY_A);}
   else if(S.mode==MODE_MATCH){int e=S.ep;static Match m;static Rally r;static Event ev[16];Team a=M.teams[0],b=M.teams[1];int win=0;
     for(int g=0;g<N;g++){match_init_teams(&m,&a,&b,1000*run+g*7+e);m.human_mask=HUMAN?1:0;while(!m.finished){match_sim_rally(&m,&r);PointInfo p=match_apply_point(&m,r.winner);(void)p;if(!m.finished)match_coach_decisions(&m,ev,16);}win+=m.winner==0;}
     w[prep][e]+=win/(float)N;n[prep][e]++;float o=0,q=0;for(int i=0;i<7;i++){o+=player_ovr(&a.roster[a.starters[i<6?i:0]])/7.f;q+=player_ovr(&b.roster[i])/7.f;}ovr[prep][e]+=o-q;
     for(int i=0;i<7;i++)M.teams[0].roster[i<6?M.lineup[0][i]:6].energy-=40;M.finished=true;M.winner=0;story_match_done();}
   else k(KEY_A);} go_title();}
 for(int p=0;p<2;p++){printf("%s:",p?"준비함":"대충  ");for(int e=1;e<=8;e++)printf("  %d화 %.0f%%(%+.0f)",e,100*w[p][e]/n[p][e],ovr[p][e]/n[p][e]);puts("");}return 0;}
