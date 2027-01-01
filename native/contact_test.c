// 검사: 창 없이 자유 경기를 돌려 공이 손에 붙는지 잰다 (접촉 순간 손-공 거리, m)
//   make -C native contact   (SPRITE_SPEC.md 4절 4번). 둘째 인자 = 씨앗, 셋째 = 적어도 이만큼은 구르기가 나와야 한다 (안 나오면 M5 를 재지 못한 것이라 실패)
#include <stdio.h>
#include <stdlib.h>
#include "host.h"
#include "view.h"
int main(int argc, char **argv) {
    int frames = argc > 1 ? atoi(argv[1]) : 20000;
    r3_gpu = r3_models = 1;             // PC 판과 같게 (몸을 트는 각도까지) 재고, 소프트웨어 칠하기는 건너뛴다
    host_init(1, argc > 2 ? atoi(argv[2]) : 777);
    for (int f = 0; f < frames; f++) {
        unsigned d = 0;
        if (f == 10) d = 128;            // 아래 (자유 경기)
        if (f == 20) d = 1;              // A
        if (f > 40 && f % 600 == 0) d = 8;   // 가끔 START (경기 끝나면 다음 경기)
        host_frame(d, d, -1, -1, 0);
    }
    int n, bad; float dx, dy, mx;
    view_contact_stats(&n, &dx, &dy, &mx, &bad);
    extern int dbg_backhit, dbg_catch, dbg_net_n, dbg_net_low; extern float dbg_catch_max, dbg_net_min;
    printf("뒤돌아 공격 %d번\n", dbg_backhit);
    float dz; int moving;
    view_contact_stats2(&dz, &moving);
    printf("접촉 %d번  평균 가로 %.2fm 세로 %.2fm 깊이 %.2fm  최대 %.2fm  프레임 어긋남 %d  달리면서 접촉 %d\n", n, dx, dy, dz, mx, bad, moving);
    printf("접촉 맞추느라 최고 속력(8.5m/s)을 넘긴 접촉 %d번, 가장 빨랐던 속력 %.1fm/s\n", dbg_catch, dbg_catch_max);
    { extern int dbg_roll_n, dbg_roll_cut; printf("구르기 디그 %d번, 일어서기 전에 끊긴 것 %d번\n", dbg_roll_n, dbg_roll_cut); }
    printf("네트 넘기 %d번, 네트(2.24m)+공 높이보다 낮게 넘은 것 %d번, 가장 낮게 넘은 높이 %.2fm\n", dbg_net_n, dbg_net_low, dbg_net_min);
    { extern int dbg_roll_n; if (argc > 3 && dbg_roll_n < atoi(argv[3])) { puts("구르기 디그가 안 나와 M5(구르기 끊김)를 재지 못했다: native/Makefile 의 contact 씨앗을 바꾼다"); return 1; } }
    { extern int dbg_roll_cut; if (n < 30 || mx > 0.05f || bad || dbg_net_low || dbg_roll_cut) { puts("어김: B1(손과 공 5cm)·B4(네트 위로)·M5(구르기 끊김) 가운데 하나"); return 1; } }
    return 0;
}
