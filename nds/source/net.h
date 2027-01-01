// 온라인 대전: 방을 만든 쪽만 엔진을 돌리고, 손님은 결과를 받아 같은 장면을 본다 (docs/MULTIPLAYER.md)
// 엔진을 고도화해도 여기서 다시 계산하는 것은 없다. 구조체에 칸이 생기면 net.c 의 표에 한 줄만 더한다 (make -C native net-check 가 빠진 칸을 잡는다)
#pragma once
#include "engine.h"

#if defined(SPIKE_HOST) || defined(M3D)
#define SPIKE_NET
#endif
#ifdef SPIKE_HOST
#define NET_LAN true       // 같은 와이파이의 방을 코드 없이 찾는다
#else
#define NET_LAN false      // DS 는 방 코드로만 (전송: net_ds.c)
#endif

#ifdef SPIKE_NET
enum { NM_OFF, NM_HOST, NM_SEARCH, NM_JOIN, NM_CODE, NM_PAGE };        // 바깥(전송)에 시키는 일. PAGE: 새 버전을 받는 곳을 연다 (PC·안드로이드)
enum { NS_OFF, NS_WAIT, NS_SEARCH, NS_JOIN, NS_HELLO, NS_READY, NS_PLAY };   // 지금 상태. READY: 두 팀이 정해져 경기를 열 차례
#define NET_ROOMS 3
typedef struct { uint8_t team; bool same; } NetRoom;             // 방 주인의 팀, 버전이 같은가

// 바깥에 맡기는 전송 (PC: native/host.c → scripts/net.gd, DS: net_ds.c). 보낸 순서대로, 빠짐없이 닿아야 한다
void plat_net_cmd(int mode, int arg);
void plat_net_send(const uint8_t *msg, int len);
int plat_net_recv(uint8_t *msg, int cap);                        // 없으면 0
// 바깥에서 알려 주는 것
uint32_t net_tag(void);                                          // 버전·전송 규격 확인값: 다르면 붙지 않는다
void net_link(bool up);                                          // 상대와 이어짐 / 끊김
void net_found(const NetRoom *r, int n);
enum { NC_NONE = -1, NC_SAME = -2, NC_VER = -3, NC_DOWN = -4 };  // 그런 방이 없다 / 같은 팀 / 버전이 다르다 / 중계 서버에 닿지 않는다
void net_code(int c);                                            // 방 주인: 받은 방 코드. 손님: 0 은 방을 찾아 주인을 부르는 중. 음수는 NC_*

// 새 버전 안내: 인터넷이 되면 바깥이 중계 서버에 가장 새 번호를 물어 알려 준다 (PC·안드로이드는 켤 때, DS 는 온라인 화면에서). 안 되면 조용히 넘어간다
int net_version_code(const char *s);                             // "v0.6.7" → 6007, 꼴이 아니면 0
void net_latest(int code);
const char *net_new_version(void);                               // 지금 것보다 새 버전이 있으면 그 이름, 없으면 NULL

void net_open_host(int team);
void net_open_search(void);
void net_join(int room, int team);
void net_join_code(int code, int team);                          // 친구가 보낸 여섯 자리 코드로
int net_room_code(void);                                         // 내 방 코드 (0: 받는 중, 음수: 못 쓴다)
bool net_calling(void);                                          // 방은 찾았고 주인의 답을 기다린다
void net_close(void);
void net_tick(void);                                             // 한 프레임에 한 번
int net_state(void);
const char *net_error(void);                                     // 한 번 읽으면 지워진다 (없으면 NULL)
const NetRoom *net_rooms(int *n);
void net_teams(int *host, int *guest);
bool net_host_side(void);                                         // 방을 만든 쪽인가 (경기 전에도)
void net_begin(void);                                            // 경기 화면으로 들어간다
bool net_on(void);                                               // 온라인 경기 중 (연결이 살아 있다)
bool net_guest(void);
bool net_host(void);

// 경기 (view.c·ui.c 가 부른다)
typedef struct { int timeout_team; char timeout_say[80]; bool busy; } NetPoint;      // busy: 상대 감독이 지시를 고르는 중
void net_send_rally(const Match *m, const Rally *r);
bool net_rally_here(void);
bool net_take_rally(Match *m, Rally *r);
void net_send_point(const Match *m, const Event *ev, int n, int host_busy, const Decision *guest_dec);   // guest_dec 없으면 NULL
bool net_take_point(Match *m, Event *ev, int *n, int *host_busy, bool *has_dec, Decision *dec);
void net_skip(const Match *m);                                   // 득점한 쪽이 이 랠리의 하이라이트를 넘겼다
bool net_skipped(const Match *m);                                // 상대가 넘겼다
void net_ready(const Match *m);                                  // 이 화면은 다음 랠리를 볼 준비가 됐다
bool net_go(const Match *m);                                     // 두 쪽 다 준비됐다
void net_card(const Match *m, int k);                            // 손님이 고른 지시 카드
void net_sheet(Match *m);                                        // 손님이 작전판을 고쳤다
#else
#define net_on() false
#define net_guest() false
#define net_host() false
#endif
