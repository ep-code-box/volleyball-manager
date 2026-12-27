// 게임 두 개를 서로 붙여 한 경기를 끝까지: 지연 속에서 두 화면의 점수가 랠리마다 같은지, 중간에 끊기면 남은 쪽이 AI 와 끝까지 가는지
//   net_play_test 0: 끝까지 / 1: 주인이 사라진다 / 2: 손님이 사라진다
#include <assert.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#include <nds.h>
#include "host.h"
#include "view.h"
#include "net.h"
#define DELAY 5                 // 한 번에 네 프레임씩 진행하므로 약 330ms
static int fd, me, tick; static uint32_t rs;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static bool gone, linked;
static volatile int *at_replay;      // 두 게임이 같이 보는 자리: 어느 랠리의 하이라이트에 들어와 있나
static char dir[] = "/tmp/spike_net_XXXXXX";      // 실행마다 따로: 동시에 돌려도 결과 파일이 섞이지 않는다
static struct { int at, n; uint8_t *p; } q[256]; static int qh, qt;
static uint8_t rx[1 << 18]; static int nrx;
static void pump(void) {
    static uint8_t b[65540]; int n;
    while ((n = host_net_out(b)) > 0) for (int k = 0; k < n && !gone;) { ssize_t w = write(fd, b + k, (size_t)(n - k)); if (w <= 0) { if (w < 0) usleep(200); else gone = true; if (w < 0 && getppid() == 1) gone = true; static int stuck; if (w < 0 && ++stuck > 20000) gone = true; } else k += (int)w; }
    ssize_t r;
    while ((r = read(fd, rx + nrx, sizeof(rx) - (size_t)nrx)) > 0) {
        nrx += (int)r;
        for (int len; nrx >= 4 && nrx >= (len = rx[0] | rx[1] << 8 | rx[2] << 16) + 4;) {
            uint8_t *p = malloc((size_t)len + 4); memcpy(p, rx, (size_t)len + 4);
            q[qt % 256].at = tick + DELAY; q[qt % 256].p = p; qt++;
            nrx -= len + 4; memmove(rx, rx + len + 4, (size_t)nrx);
        }
    }
    if (r == 0) gone = true;
    while (qh < qt && q[qh % 256].at <= tick) { assert(host_net_in(q[qh % 256].p)); free(q[qh % 256].p); qh++; }
}
static void step(uint32_t k) { if (linked) pump(); host_frame_el(k, k, -1, -1, false, 4); tick++; }
static void press(uint32_t k) { step(k); step(0); step(0); }
static int play(int kind) {
    char name[64]; snprintf(name, sizeof(name), "%s/%d.txt", dir, me);
    FILE *f = fopen(name, "w"); setvbuf(f, NULL, _IOLBF, 0);
    rs = 1234u + (uint32_t)me * 777u;
    host_init(1, 50u + (uint32_t)me); r3_gpu = 1;
    for (int i = 0; i < 5; i++) step(0);
    press(KEY_DOWN); press(KEY_RIGHT); press(KEY_A);         // 타이틀 → 온라인 대전
    if (me) { press(KEY_DOWN); press(KEY_DOWN); }            // 손님은 다른 팀
    press(KEY_A);
    if (!me) { press(KEY_A); int c = -1; assert(net_state() == NS_WAIT); (void)c; net_code(105559); step(0); assert(net_room_code() == 105559); }
    else { assert(net_state() == NS_SEARCH); uint8_t rooms[3] = {1, 1, 1}; host_net_rooms(rooms); press(KEY_DOWN);
        if (kind == 2) {      // 코드로: 1 0 5 5 5 9 를 누르고 하나 지웠다 다시
            press(KEY_A); press(KEY_A); press(KEY_UP); press(KEY_RIGHT); press(KEY_A);
            press(KEY_UP); press(KEY_UP); press(KEY_A); press(KEY_A); press(KEY_A);
            press(KEY_DOWN); press(KEY_DOWN); press(KEY_LEFT); press(KEY_A); press(KEY_UP); press(KEY_UP); press(KEY_RIGHT); press(KEY_A);
            press(KEY_DOWN); press(KEY_RIGHT); press(KEY_A);      // 여섯 자리가 차면 들어가기로 옮겨 간다
            press(KEY_A); assert(net_state() == NS_JOIN); int c = host_net_cmd(); assert((c & 255) == NM_CODE && (c >> 8 & 0xfffff) == 105559);
            net_code(0); step(0); assert(net_calling());
        } else { press(KEY_DOWN); press(KEY_A); assert(net_state() == NS_JOIN); }
    }
    { char c = 1; while (write(fd, &c, 1) != 1) usleep(500); while (read(fd, &c, 1) != 1) usleep(500); }      // 둘 다 접속한 뒤에 이어진다
    host_net_cmd(); net_link(true); linked = true;
    int last = -1, points = 0, solo = 0, idle = 0, wait = 0; bool cut = false; uint32_t t0 = 0; (void)t0;
    view_set_speed(4);
    static const uint32_t KEYS[] = {KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_A, KEY_A, KEY_A, KEY_X, KEY_B, KEY_START};
    int rep = 0;                    // 지금 하이라이트가 나온 지 몇 번째 걸음인가
    while (!(view_over() && M.finished)) {
        uint32_t k = tick % 9 == 0 && (net_state() == NS_PLAY || cut) && !M.finished ? KEYS[rnd() % 10] : 0;
        if (view_deciding() && me && rnd() % 4) k = 0;
        if (k == KEY_START && !cut) k = 0;                      // 온라인에서는 두 번 누르면 나가기다
        rep = view_replay_active() ? rep + 1 : 0;
        if (!cut && rep && M.rally_no % 4) {      // 네 번에 세 번은 두 화면이 같은 하이라이트에 들어온 뒤 함께 누른다: 득점한 쪽은 넘어가고 상대는 막힌다. 맥이 바빠 한쪽이 늦어도 운을 타지 않는다 (나머지는 무작위)
            k = rep == 3 ? KEY_A : 0;
            if (rep == 3) { at_replay[me] = M.rally_no; for (int i = 0; i < 1000 && at_replay[1 - me] < M.rally_no && !gone; i++) usleep(1000); }
        }
        step(k);
        if (gone && !cut) { cut = true; net_link(false); }
        int now = M.nsets * 1000000 + M.score[0] * 1000 + M.score[1];
        if (net_state() != NS_PLAY && !cut) { const char *e = net_error(); if (e) printf("%s: %s (%d점)\n", me ? "손님" : "주인", e, points); usleep(300); assert(++wait < 20000); continue; }
        if (now != last) { fprintf(f, "%d %d %d:%d %d:%d\n", M.nsets, M.rally_no, M.score[0], M.score[1], M.sets[0], M.sets[1]); points++; idle = 0; last = now; if (cut) solo++; }
        else if (++idle > 400) usleep(500);                     // 상대를 기다린다
        if (idle > 12000) { printf("%s 멈춤: 종류 %d, 끊김 %d, 상태 %d, %s\n", me ? "손님" : "주인", kind, cut, net_state(), view_debug()); exit(9); }
        if (kind == 1 + me && points == 25) { fclose(f); _exit(7); }      // 갑자기 사라진다
    }
    { extern int view_tmo[2]; if (!kind) { fprintf(f, "작전타임 %d %d\n", view_tmo[0], view_tmo[1]); if (!me) printf("작전타임: 주인 %d번, 손님 %d번\n", view_tmo[0], view_tmo[1]); } }
    if (!kind) {      // 하이라이트는 득점한 쪽만 넘기고, 넘기면 상대 화면도 같이 넘어간다
        printf("%s 하이라이트: 넘김 %d, 막힘 %d, 상대가 넘김 %d\n", me ? "손님" : "주인", view_skips[0], view_skips[1], view_skips[2]);
        assert(view_skips[0] && view_skips[1] && view_skips[2]);
    }
    fprintf(f, "끝 %d %d %d:%d mask %d\n", M.nsets, M.winner, M.sets[0], M.sets[1], M.human_mask); fclose(f);
    if (kind == 0) {      // 작전판: 손님이 마지막에 바꾼 값이 주인에게 와 있다
        for (int i = 0; i < 40; i++) { step(0); usleep(2000); }
        const Coach *c = &M.teams[1].coach;
        printf("%s: %d점, %s 승. 손님 작전판 %d%d%d%d%d%d%d\n", me ? "손님" : "주인", points, M.teams[M.winner].name, c->defense, c->receive, c->route, c->cover, c->course, c->tips, c->versus);
    } else { printf("%s 쪽이 남아 %d점 더 치르고 끝냈다 (사람 감독 표시 %d)\n", me ? "손님" : "주인", solo, M.human_mask); assert(solo > 0 && M.human_mask == 1 << me); }
    return 0;
}
int main(int argc, char **argv) {
    int kind = argc > 1 ? atoi(argv[1]) : 0, s[2];
    signal(SIGPIPE, SIG_IGN);
    if (!mkdtemp(dir)) return 1;
    at_replay = mmap(NULL, 2 * sizeof(int), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
    if (at_replay == MAP_FAILED) return 1;
    socketpair(AF_UNIX, SOCK_STREAM, 0, s);
    int big = 1 << 19; for (int i = 0; i < 2; i++) { setsockopt(s[i], SOL_SOCKET, SO_SNDBUF, &big, sizeof(big)); setsockopt(s[i], SOL_SOCKET, SO_RCVBUF, &big, sizeof(big)); fcntl(s[i], F_SETFL, O_NONBLOCK); }
    pid_t p[2];
    for (int i = 0; i < 2; i++) { fflush(stdout); if (!(p[i] = fork())) { close(s[1 - i]); fd = s[i]; me = i; exit(play(kind)); } }
    close(s[0]); close(s[1]);
    int bad = 0;
    for (int i = 0; i < 2; i++) { int st; waitpid(p[i], &st, 0); bool quit = kind == 1 + i; if (!WIFEXITED(st) || WEXITSTATUS(st) != (quit ? 7 : 0)) { printf("%d번 기기가 비정상으로 끝났다 (%x)\n", i, st); bad = 1; } }
    if (!kind && !bad) bad = ({ char c[120]; snprintf(c, sizeof(c), "cmp %s/0.txt %s/1.txt", dir, dir); system(c) != 0; });
    if (!kind && !bad) puts("두 화면의 점수가 처음부터 끝까지 같다");
    if (bad) printf("기록: %s\n", dir);
    else { for (int i = 0; i < 2; i++) { char f[64]; snprintf(f, sizeof(f), "%s/%d.txt", dir, i); unlink(f); } rmdir(dir); }
    return bad;
}
