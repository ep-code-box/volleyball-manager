// 온라인 대전의 전송, DS 판: 와이파이(dswifi) → 중계 서버(relay/)에 웹소켓. 하는 일은 scripts/net.gd 의 중계 쪽과 같다
// 암호화(TLS)를 할 힘이 없어 80번 포트로 붙는다. 오가는 것은 경기 내용뿐이고 이름·계정은 없다
#include "net.h"
#if defined(SPIKE_NET) && !defined(SPIKE_HOST)
#include <nds.h>
#include <dswifi9.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>

#define RELAY_HOST "spike-relay.spike-manager.workers.dev"
#define NO_NEWS (12 * 60)
#define PING_EVERY (4 * 60)
extern volatile uint32_t vblanks;

static int mode, arg0;                         // 게임이 시킨 일
static enum { W_OFF, W_SCAN, W_JOIN, W_UP } wifi;
static enum { L_IDLE, L_DIAL, L_HAND, L_OPEN } line;
static bool ver_done;                          // 새 버전을 물어봤다 (켠 뒤 한 번)
static uint32_t wifi_t, line_t, news_t, ping_t;
static int sock = -1;
static bool paired;                            // 상대와 이어졌다
static char room[48];                          // 내 방: "code=…&key=…&" (끊겼다 돌아올 때 쓴다)
static struct in_addr relay_ip; static bool have_ip;
static uint8_t rx[20480], tx[24576];
static int nrx, used, ntx;                     // used: 이미 읽은 앞부분

static bool past(uint32_t t, int n) { return (int32_t)(vblanks - t) >= n; }

// ─────────────────────────────── 와이파이
static void wifi_start(void) {
    static bool ready;
    if (!ready && !(ready = Wifi_InitDefault(INIT_ONLY | WIFI_INTERNET_AND_LOCAL))) return;
    Wifi_EnableWifi();
    Wifi_ScanMode();
    wifi = W_SCAN; wifi_t = vblanks;
}
static bool wifi_tick(void) {      // 이어져 있으면 참
    if (wifi == W_OFF) { if (past(wifi_t, 120)) { wifi_t = vblanks; wifi_start(); } return false; }
    if (wifi == W_SCAN) {
        Wifi_AccessPoint ap;
        for (int i = 0, n = Wifi_GetNumAP(); i < n; i++) {
            if (Wifi_GetAPData(i, &ap) || strncmp(ap.ssid, "melonAP", 7)) continue;
            // 에뮬레이터의 가상 공유기: 주소가 정해져 있다. 자동 받기(DHCP)에는 답하지 않아 바로 적는다 (2026-12-27 melonDS 1.1 확인)
            Wifi_SetIP(0x1000400A, 0x0100400A, 0x00FFFFFF, 0x0200400A, 0x01010101);
            Wifi_ConnectOpenAP(&ap);
            wifi = W_JOIN; wifi_t = vblanks;
            return false;
        }
        if (past(wifi_t, 240)) {       // 진짜 DS: 본체 와이파이 설정에 적힌 공유기로
            Wifi_SetIP(0, 0, 0, 0, 0);
            Wifi_AutoConnect();
            wifi = W_JOIN; wifi_t = vblanks;
        }
        return false;
    }
    int st = Wifi_AssocStatus();
    if (st == ASSOCSTATUS_ASSOCIATED) { wifi = W_UP; return true; }
    if (wifi == W_UP || st == ASSOCSTATUS_CANNOTCONNECT || past(wifi_t, 20 * 60)) { Wifi_DisconnectAP(); wifi = W_OFF; wifi_t = vblanks; }
    return false;
}

// ─────────────────────────────── 웹소켓
static void flush(void) {
    int at = 0;
    while (sock >= 0 && at < ntx) {
        int n = send(sock, tx + at, (size_t)(ntx - at), MSG_DONTWAIT);
        if (n <= 0) break;                     // 지금은 못 보낸다: 다음 프레임에
        at += n;
    }
    if (at) { memmove(tx, tx + at, (size_t)(ntx - at)); ntx -= at; }
}
static bool frame(int op, const void *d, int n) {      // 손님 쪽이 보내는 것은 꼭 가려서(mask) 보내야 한다
    if (sock < 0 || n > 65535 || ntx + n + 8 > (int)sizeof(tx)) return false;
    uint32_t r = vblanks * 2654435761u ^ (uint32_t)ntx * 40503u; const uint8_t k[4] = {(uint8_t)r, (uint8_t)(r >> 8), (uint8_t)(r >> 16), (uint8_t)(r >> 24)};
    uint8_t *p = tx + ntx;
    *p++ = (uint8_t)(0x80 | op);
    if (n < 126) *p++ = (uint8_t)(0x80 | n); else { *p++ = 0x80 | 126; *p++ = (uint8_t)(n >> 8); *p++ = (uint8_t)n; }
    memcpy(p, k, 4); p += 4;
    for (int i = 0; i < n; i++) *p++ = ((const uint8_t *)d)[i] ^ k[i & 3];
    ntx = (int)(p - tx);
    flush();
    return true;
}
static bool say(const char *s) { return frame(1, s, (int)strlen(s)); }
static void hang_up(void) {
    if (sock >= 0) {
        if (line == L_OPEN) { frame(8, NULL, 0); for (int i = 0; i < 20 && ntx; i++) { cothread_yield_irq(IRQ_VBLANK); flush(); } }
        closesocket(sock);
    }
    sock = -1; nrx = used = ntx = 0; paired = false; line = L_IDLE; line_t = vblanks;
}
static bool reach(void) {     // 중계 서버까지 잇는다. 이름 찾기와 연결은 잠깐(보통 0.1초쯤) 멈춘다
    if (!have_ip) {
        struct hostent *h = gethostbyname(RELAY_HOST);
        if (!h || !h->h_addr_list[0]) return false;
        memcpy(&relay_ip, h->h_addr_list[0], 4); have_ip = true;
    }
    sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) return false;
    struct sockaddr_in a = {0};
    a.sin_family = AF_INET; a.sin_port = htons(80); a.sin_addr = relay_ip;
    if (connect(sock, (struct sockaddr *)&a, sizeof(a))) { closesocket(sock); sock = -1; have_ip = false; return false; }
    return true;
}
static bool dial(void) {
    if (!reach()) return false;
    char path[80];
    if (mode == NM_HOST) snprintf(path, sizeof(path), "/host?%s", room);
    else snprintf(path, sizeof(path), "/join/%06d?", arg0 & 0xfffff);
    ntx = snprintf((char *)tx, sizeof(tx), "GET %steam=%d&tag=%lu HTTP/1.1\r\nHost: " RELAY_HOST "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                   "Sec-WebSocket-Key: c3Bpa2UtbWFuYWdlci1kcw==\r\nSec-WebSocket-Version: 13\r\n\r\n", path, mode == NM_HOST ? arg0 : arg0 >> 20, (unsigned long)net_tag());
    flush();
    line = L_HAND; news_t = ping_t = vblanks;
    return true;
}
static void broken(void) {     // 끊겼다: 이어진 뒤면 경기가 끊긴 것이고, 방에서 기다리던 주인은 같은 코드로 다시 들어간다
    bool was = paired;
    if (sock >= 0) closesocket(sock);
    sock = -1; nrx = used = ntx = 0; paired = false; line = L_IDLE; line_t = vblanks;
    if (was) net_link(false);
    else if (mode == NM_CODE || !room[0]) net_code(NC_DOWN);
}
static void word(char *s) {      // 서버의 약속 (relay/room.js 머리말)
    char code[8], key[36];
    if (sscanf(s, "room %7s %35s", code, key) == 2) { snprintf(room, sizeof(room), "code=%.6s&key=%.32s&", code, key); net_code(atoi(code)); }
    else if (!strcmp(s, "knock")) say("ok");
    else if (!strcmp(s, "wait")) net_code(0);
    else if (!strcmp(s, "up")) { paired = true; net_link(true); }
    else if (!strcmp(s, "gone")) { paired = true; broken(); }
    else if (!strcmp(s, "none") || !strcmp(s, "full") || !strcmp(s, "same") || !strcmp(s, "ver")) {
        if (mode == NM_CODE) net_code(*s == 's' ? NC_SAME : *s == 'v' ? NC_VER : NC_NONE);
        else { room[0] = 0; hang_up(); }       // 내 방이 만료됐다: 새 코드를 받는다
    }
}

// 새 버전 안내 (relay/version.js): 온라인 화면에서 방을 고르는 동안 한 번만 묻는다. 안 되면 조용히 넘어간다.
// 타이틀에서 묻지 않는 것은, 와이파이를 켜는 데 몇 초가 걸리고 와이파이가 없는 에뮬레이터도 있어서다
static void drop(void) { if (sock >= 0) closesocket(sock); sock = -1; nrx = used = ntx = 0; }
static void ver_tick(void) {
    if (ver_done) return;
    if (sock < 0) {
        if (!past(line_t, 30)) return;
        if (!reach()) { ver_done = true; return; }
        ntx = snprintf((char *)tx, sizeof(tx), "GET /version HTTP/1.1\r\nHost: " RELAY_HOST "\r\nConnection: close\r\n\r\n");
        nrx = 0; news_t = vblanks;
    }
    flush();
    int n = recv(sock, rx + nrx, 2047 - (size_t)nrx, MSG_DONTWAIT);
    if (n > 0) nrx += n;
    rx[nrx] = 0;
    const char *b = strstr((char *)rx, "\r\n\r\n"), *v = b ? strchr(b, 'v') : NULL;
    if (v && strchr(v, '\n')) { if (!memcmp(rx, "HTTP/1.1 200", 12)) net_latest(net_version_code(v)); ver_done = true; }
    else if (n == 0 || nrx >= 2047 || past(news_t, 8 * 60)) ver_done = true;
    if (ver_done) drop();
}

// ─────────────────────────────── 게임이 부르는 것
void plat_net_cmd(int m, int arg) {
    if (mode == NM_HOST && !paired && line == L_OPEN) say("bye");
    hang_up();
    mode = m; arg0 = arg; room[0] = 0;
    if (m != NM_OFF && wifi == W_OFF) wifi_start();      // 온라인 화면에 들어서면 미리 이어 둔다
    if (m == NM_HOST || m == NM_CODE) line = L_DIAL;
    line_t = vblanks;
}
void plat_net_send(const uint8_t *msg, int len) { if (paired && !frame(2, msg, len)) broken(); }

int plat_net_recv(uint8_t *msg, int cap) {      // 매 프레임 불린다: 연결도 여기서 돌본다
    if (mode == NM_OFF) return 0;
    cothread_yield();              // 받는 일은 dswifi 의 협력 스레드가 한다: 차례를 넘겨주지 않으면 아무것도 도착하지 않는다
    if (!wifi_tick()) {
        if (sock >= 0) { if (mode == NM_HOST || mode == NM_CODE) broken(); else drop(); }
        else if ((mode == NM_HOST || mode == NM_CODE) && past(line_t, 25 * 60)) { line_t = vblanks; net_code(NC_DOWN); }
        return 0;
    }
    if (mode != NM_HOST && mode != NM_CODE) { ver_tick(); return 0; }
    if (line == L_IDLE) { if (past(line_t, 180)) { line = L_DIAL; line_t = vblanks; } return 0; }
    if (line == L_DIAL) { if (past(line_t, 4) && !dial()) broken(); return 0; }      // "연결하는 중"을 먼저 그린 뒤에
    flush();
    cothread_yield();
    if (used) { memmove(rx, rx + used, (size_t)(nrx - used)); nrx -= used; used = 0; }
    while (nrx < (int)sizeof(rx)) {
        int n = recv(sock, rx + nrx, sizeof(rx) - (size_t)nrx, MSG_DONTWAIT);
        if (n > 0) { nrx += n; news_t = vblanks; continue; }
        if (n == 0 || (errno != EWOULDBLOCK && errno != EAGAIN)) { if (!nrx) { broken(); return 0; } }
        break;
    }
    if (line == L_HAND) {
        for (int i = 3; i < nrx; i++) if (!memcmp(rx + i - 3, "\r\n\r\n", 4)) {
            if (memcmp(rx, "HTTP/1.1 101", 12)) { broken(); return 0; }
            used = i + 1; line = L_OPEN;
            break;
        }
    }
    while (line == L_OPEN) {
        const uint8_t *p = rx + used; const int have = nrx - used;
        if (have < 2) break;
        int op = p[0] & 15, n = p[1] & 127, h = 2;
        if (n == 126) { if (have < 4) break; n = p[2] << 8 | p[3]; h = 4; }
        if (!(p[0] & 0x80) || p[1] & 0x80 || (p[1] & 127) == 127 || n > cap || n + h > (int)sizeof(rx)) { broken(); return 0; }
        if (have < h + n) break;
        used += h + n;
        if (op == 2) { if (paired && n) { memcpy(msg, p + h, (size_t)n); return n; } }
        else if (op == 9) frame(10, p + h, n);
        else if (op == 8) { broken(); return 0; }
        else if (op == 1 && n < 64) { char s[64]; memcpy(s, p + h, (size_t)n); s[n] = 0; word(s); if (mode == NM_OFF) return 0; }
    }
    if (line == L_IDLE) return 0;
    if (past(news_t, NO_NEWS)) { broken(); return 0; }
    if (line == L_OPEN && past(ping_t, PING_EVERY)) { ping_t = vblanks; say("p"); }
    return 0;
}
#endif
