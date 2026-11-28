// 실제 입력 흐름으로 허브 진입·능력치 확인·훈련 선택을 검사한다.
#include <assert.h>
#include <stdio.h>
#include <sys/stat.h>
#include "host.h"
#include "../nds/source/story.c"

static void key(uint32_t k) {
    host_frame(k,k,-1,-1,false);
    host_frame(0,0,-1,-1,false);
}
static void capture(const char *name) {
    uint8_t pixels[256*192*4];char path[256];
    snprintf(path,sizeof(path),"../nds/gfx/story_hub/%s.ppm",name);
    FILE *f=fopen(path,"wb");assert(f);
    fputs("P6\n256 384\n255\n",f);
    host_top(pixels);
    for(int i=0;i<256*192;i++)fwrite(pixels+i*4,1,3,f);
    host_bottom(pixels);
    for(int i=0;i<256*192;i++)fwrite(pixels+i*4,1,3,f);
    fclose(f);
}
int main(void) {
    mkdir("../nds/gfx/story_hub",0755);
    host_init(1,1234);key(KEY_A);
    for(int i=0;i<100 && S.mode!=MODE_HUB;i++)key(S.choice_on?KEY_A:KEY_START);
    assert(S.mode==MODE_HUB && S.hub_row_on);
    capture("hub");
    // 목록의 선택만 바꿔도 기본 상단의 감독·팀 상황판은 바뀌지 않는다.
    uint8_t before[256*192*4],after[256*192*4];
    host_top(before);key(KEY_DOWN);host_top(after);
    assert(!memcmp(before,after,sizeof(before)));
    key(KEY_UP);

    key(KEY_A);assert(S.mode==MODE_PROFILE && S.prof_i==S.row_sel);
    key(KEY_R);assert(S.prof_i==1);
    key(KEY_B);assert(S.mode==MODE_HUB && S.row_sel==1 && S.hub_row_on);
    key(KEY_DOWN);assert(S.row_sel==2);
    key(KEY_A);assert(S.mode==MODE_PROFILE && S.prof_i==2);
    key(KEY_B);
    // 메뉴를 고른 뒤에만 A로 훈련에 들어간다.
    key(KEY_RIGHT);assert(!S.hub_row_on && S.hub_sel==0);
    key(KEY_A);assert(S.mode==MODE_TRAIN && !S.trained);
    capture("training");
    key(KEY_DOWN);key(KEY_DOWN);key(KEY_DOWN);key(KEY_DOWN);key(KEY_DOWN);key(KEY_DOWN);
    assert(S.tr_menu==6);capture("rest");
    key(KEY_B);assert(S.mode==MODE_HUB && !S.trained);
    host_frame(0,0,225,32,true);host_frame(0,0,0,0,false);
    assert(S.mode==MODE_PROFILE && S.prof_i==0);
    key(KEY_B);
    S.ours.roster[3].fatigue=65;S.ours.roster[0].confidence=-1;
    host_frame(0,0,-1,-1,false);capture("fatigue");
    // 비교 대상이 없는 팀은 0으로 나누지 않는다.
    Team empty={0};assert(team_metric(&empty,0)==0);
    puts("허브 입력·선수 복귀·훈련 취소·휴식 미리보기·빈 팀 비교 검사 통과");
}
