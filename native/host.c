// PC(Godot) 판 본체: NDS main.c 가 하던 하드웨어 일을 대신한다 (게임 흐름은 nds/source/game.c 를 그대로)
// 위 화면 = 관중 비트맵(카메라 줌) → 3D(소프트웨어, r3_scale 배) → HUD 비트맵 순으로 합성, 아래 화면 = 비트맵 하나
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif
#include <nds.h>
#include "host.h"
#include "game.h"
#include "gfx.h"
#include "r3d.h"
#include "view.h"
#include "story.h"
#include "ui.h"

uint16_t host_pal_main[256], host_pal_sub[256];
int host_vcount;
extern int r3_scale;
float *r3_host_fb(int *w, int *h);

static uint8_t buf_hud[VIEW_W_MAX * 192], buf_crowd[256 * 192], buf_sub[256 * 192];
static Canvas hud = {buf_hud, 256, 192}, crowd = {buf_crowd, 256, 192}, sub = {buf_sub, 256, 192};
static int hud_fade;      // 윗줄 표시를 옅게 얹는 정도 (view_hud_fade: DS 의 섞기 값과 같은 16분의 몇)
static bool touch_used;

bool plat_sub_room(void) { return true; }
// 소리: 이번 화면에 난 것을 모아 두면 Godot(scripts/sound.gd)이 가져가 낸다
#include "sound.h"
static struct { float crowd, n, ev[24][3]; } snd_out;
void plat_snd_init(void) {}
void plat_snd(int id, float vol, float pan) { int n = (int)snd_out.n; if (n < 24) { snd_out.ev[n][0] = id; snd_out.ev[n][1] = vol; snd_out.ev[n][2] = pan; snd_out.n = n + 1; } }
bool plat_voice_ready(int clip) { (void)clip; return true; }
void plat_voice(int clip, float rate) { plat_snd(1000 + clip, rate, 0); if (getenv("SPIKE_VOLOG")) { fprintf(stderr, "VO %d\n", clip); } }      // 1000 부터는 해설 음성
void plat_snd_crowd(float level) { snd_out.crowd = level; }
// 음악: 바뀐 것만 알린다 (2000 + 칸 번호, 1999 는 멈춤), 크기는 3000
void plat_music_init(void) {}
void plat_music(int slot) { plat_snd(slot < 0 ? 1999 : 2000 + slot, 1, 0); }
void plat_music_vol(float v) { plat_snd(3000, v, 0); }
void plat_music_tick(void) {}
int host_sounds(uint8_t *out) { memcpy(out, &snd_out, sizeof(snd_out)); snd_out.n = 0; return (int)(sizeof(snd_out) / 4); }

// 저장 파일: 맥 ~/Library/Application Support/SpikeManager, 윈도우 %APPDATA%\\SpikeManager. SPIKE_SAVE 로 바꿀 수 있다 (검사용, "-" 이면 저장 안 함)
static char user_save_path[1024];
void host_set_save_path(const char *path) {
    snprintf(user_save_path, sizeof(user_save_path), "%s", path);
}
static const char *save_path(void) {
    static char p[1024];
    const char *e = getenv("SPIKE_SAVE");
    if (e) return e[0] == '-' ? NULL : e;
    if (user_save_path[0]) return user_save_path;
#ifdef __ANDROID__
    return NULL;   // 앱 전용 경로를 지정하지 않으면 저장하지 않는다.
#endif
#ifdef _WIN32
    const char *b = getenv("APPDATA");
    if (!b) return NULL;
    snprintf(p, sizeof(p), "%s\\SpikeManager", b); _mkdir(p);
    snprintf(p, sizeof(p), "%s\\SpikeManager\\save.dat", b);
#else
    const char *b = getenv("HOME");
    if (!b) return NULL;
#ifdef __APPLE__
    snprintf(p, sizeof(p), "%s/Library/Application Support/SpikeManager", b); mkdir(p, 0755);
    snprintf(p, sizeof(p), "%s/Library/Application Support/SpikeManager/save.dat", b);
#else
    snprintf(p, sizeof(p), "%s/SpikeManager", b); mkdir(p, 0755);
    snprintf(p, sizeof(p), "%s/SpikeManager/save.dat", b);
#endif
#endif
    return p;
}
char save_why[16] = "";
bool plat_save(const void *data, int size) {
    const char *p = save_path();
    if (!p) return true;
    char tmp[1100];
    snprintf(tmp, sizeof(tmp), "%s.new", p);          // 새 파일을 다 쓴 뒤 바꿔 끼운다 (쓰다 꺼져도 예전 저장이 남는다)
    FILE *f = fopen(tmp, "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, (size_t)size, f) == (size_t)size;
    ok = fclose(f) == 0 && ok;
#ifdef _WIN32
    if (ok) remove(p);
#endif
    return ok && rename(tmp, p) == 0;
}
bool plat_load(void *data, int size) {
    const char *p = save_path();
    FILE *f = p ? fopen(p, "rb") : NULL;
    if (!f) return false;
    bool ok = fread(data, 1, (size_t)size, f) == (size_t)size;
    fclose(f);
    return ok;
}

void host_init(int scale, uint32_t seed) {
    r3_scale = scale < 1 ? 1 : (scale > 4 ? 4 : scale);
    r3_init();
    game_init(seed);
}

int host_scale(void) { return r3_scale; }

// 가로 모드 (2026-12-27): 중계 폭을 화면 비율에 맞춘다
static int turn_ask;
void plat_turn(void) { turn_ask = 1; }
void host_wide(int w, bool land) { if (land != view_land) story_redraw(); view_set_wide(w, land); }

// el: 이번에 진행할 프레임 수 (1~4). 밀렸을 때 여러 번 따로 그리지 않고 한 번에 진행·한 번만 그린다 (NDS 판과 같은 방식)
int host_frame_el(uint32_t down, uint32_t held, int tx, int ty, bool touching, int el);
int host_frame(uint32_t down, uint32_t held, int tx, int ty, bool touching) { return host_frame_el(down, held, tx, ty, touching, 1); }
int host_frame_el(uint32_t down, uint32_t held, int tx, int ty, bool touching, int el) {
    if (el < 1) el = 1;
    if (el > 4) el = 4;
    // 터치는 누르는 동안 한 번만 (NDS main.c 와 같게)
    bool touched = false;
    if (touching) {
        held |= KEY_TOUCH;
        if (!touch_used && tx >= 0 && ty >= 0 && tx < 256 && ty < 192) { touched = true; touch_used = true; }
    } else touch_used = false;
    bool was_match = story_match_mode();
    GameFrame gf = game_frame(&hud, &crowd, &sub, down, held, tx, ty, touched, el);   // 3D 시작·끝은 view.c 가 부른다
    hud_fade = gf.in_match ? view_hud_fade() : 0;
    if (gf.in_match != was_match) touch_used = true;
    int us = ui_state(), turn = turn_ask; turn_ask = 0;
    return (gf.in_match ? 1 : 0) | (gf.sub_dirty ? 2 : 0) | (us & 1 ? 4 : 0) | (us & 2 ? 8 : 0) | (gf.in_match && view_cutting() ? 16 : 0) | (turn ? 32 : 0) | (gf.in_match && us & 4 ? 64 : 0) | (us >> 8 << 8);
}

static inline void c15(uint16_t c, uint8_t *o) {
    o[0] = (uint8_t)(((c & 31) * 255) / 31);
    o[1] = (uint8_t)((((c >> 5) & 31) * 255) / 31);
    o[2] = (uint8_t)((((c >> 10) & 31) * 255) / 31);
    o[3] = 255;
}

// 위 화면 RGBA (256*S x 192*S)
void host_top(uint8_t *out) {
    int W, H;
    float *fb = r3_host_fb(&W, &H);
    int S = r3_scale;
    float cz, ctx, cty;
    view_cam(&cz, &ctx, &cty);
    if (cz < 1.0f) cz = 1.0f;
    float inv = 1.0f / cz;
    uint8_t back[4];
    c15(host_pal_main[0], back);
    for (int y = 0; y < H; y++) {
        float sy = (y + 0.5f) / S;
        int hy = (int)sy;
        int cy = (int)floorf(cty + sy * inv);
        for (int x = 0; x < W; x++) {
            float sx = (x + 0.5f) / S;
            uint8_t *o = out + ((size_t)y * W + x) * 4;
            uint8_t h = buf_hud[hy * 256 + (int)sx], hk = hy < VIEW_HUD_ROWS ? hud_fade : 0;
            if (h && !hk) { c15(host_pal_main[h], o); continue; }
            uint8_t px[4];
            memcpy(px, back, 4);
            int cx = (int)floorf(ctx + sx * inv);
            if (cx >= 0 && cx < 256 && cy >= 0 && cy < 192) {
                uint8_t c = buf_crowd[cy * 256 + cx];
                if (c) c15(host_pal_main[c], px);
            }
            const float *f = fb + ((size_t)y * W + x) * 4;
            float k = 1 - f[3];
            o[0] = (uint8_t)fminf(255, f[0] * 255 + px[0] * k);
            o[1] = (uint8_t)fminf(255, f[1] * 255 + px[1] * k);
            o[2] = (uint8_t)fminf(255, f[2] * 255 + px[2] * k);
            o[3] = 255;
            if (h) { uint8_t t[4]; c15(host_pal_main[h], t); for (int i = 0; i < 3; i++) o[i] = (uint8_t)((t[i] * (16 - hk) + o[i] * hk) / 16); }      // 옅게 얹은 윗줄 표시
        }
    }
}

// 아래 화면 RGBA (256 x 192)
void host_bottom(uint8_t *out) {
    for (int i = 0; i < 256 * 192; i++) c15(host_pal_sub[buf_sub[i]], out + i * 4);
}

// GPU 모드용 위 화면 층 (2026-11-30): 관중석 256x192 RGBA(0번 색은 투명), 배경색 RGBA 4바이트,
// 카메라 줌·관중석 좌상단(관중석 텍셀 좌표) float 3개, HUD 폭 int, HUD 폭x192 RGBA. 합성(배경 → 관중석 → 3D → HUD)은 Godot 가 GPU 로 한다
int host_layers(uint8_t *out, int cap) {
    int need = 256 * 192 * 4 + 20 + hud.w * 192 * 4;
    if (cap < need) return 0;
    uint8_t *c = out, *b = out + 256 * 192 * 4, *h = b + 20;
    for (int i = 0; i < 256 * 192; i++) {
        uint8_t v = buf_crowd[i];
        if (v) c15(host_pal_main[v], c + i * 4); else memset(c + i * 4, 0, 4);
    }
    for (int i = 0; i < hud.w * 192; i++) {
        uint8_t v = buf_hud[i];
        if (v) c15(host_pal_main[v], h + i * 4); else memset(h + i * 4, 0, 4);
        if (v && hud_fade && i < hud.w * VIEW_HUD_ROWS) h[i * 4 + 3] = (uint8_t)(255 * (16 - hud_fade) / 16);      // 공이 뒤로 지나가는 윗줄 표시는 옅게 (Godot 가 이 불투명도로 얹는다)
    }
    c15(host_pal_main[0], b);
    float cam[3];
    view_cam(&cam[0], &cam[1], &cam[2]);
    if (cam[0] < 1.0f) cam[0] = 1.0f;
    memcpy(b + 4, cam, 12);
    memcpy(b + 16, &hud.w, 4);
    return need;
}

// ── 온라인 대전: 게임 코드와 Godot 사이의 우편함 (전송 자체는 scripts/net.gd)
#include "net.h"
typedef struct { uint8_t b[1 << 18]; int r, w; } Mail;      // 메시지를 {길이 4바이트, 내용} 으로 이어 적은 고리
static Mail mail_out, mail_in;
static int net_todo = -1;
static int mail_n(const Mail *m) { return (m->w - m->r) & ((int)sizeof(m->b) - 1); }
static void mail_put(Mail *m, const uint8_t *p, int n) { for (int i = 0; i < n; i++) { m->b[m->w] = p[i]; m->w = (m->w + 1) & ((int)sizeof(m->b) - 1); } }
static void mail_get(Mail *m, uint8_t *p, int n) { for (int i = 0; i < n; i++) { if (p) p[i] = m->b[m->r]; m->r = (m->r + 1) & ((int)sizeof(m->b) - 1); } }
static bool mail_push(Mail *m, const uint8_t *p, int n) {
    uint8_t h[4] = {(uint8_t)n, (uint8_t)(n >> 8), (uint8_t)(n >> 16), (uint8_t)(n >> 24)};
    if (n <= 0 || mail_n(m) + n + 5 > (int)sizeof(m->b)) return false;
    mail_put(m, h, 4); mail_put(m, p, n);
    return true;
}
static int mail_pop(Mail *m, uint8_t *p, int cap) {
    uint8_t h[4];
    if (!mail_n(m)) return 0;
    mail_get(m, h, 4);
    int n = h[0] | h[1] << 8 | h[2] << 16 | h[3] << 24;
    mail_get(m, n <= cap ? p : NULL, n);
    return n <= cap ? n : 0;
}
void plat_net_cmd(int mode, int arg) { net_todo = mode | arg << 8; mail_in.r = mail_in.w = 0; if (mode != NM_OFF) mail_out.r = mail_out.w = 0; }      // 나갈 때 하는 인사는 남겨 둔다
void plat_net_send(const uint8_t *msg, int len) { mail_push(&mail_out, msg, len); }
int plat_net_recv(uint8_t *msg, int cap) { return mail_pop(&mail_in, msg, cap); }
int host_net_cmd(void) { int c = net_todo; net_todo = -1; return c; }
int host_net_out(uint8_t *out) {
    int n = mail_pop(&mail_out, out + 4, 65536);
    if (n) for (int i = 0; i < 4; i++) out[i] = (uint8_t)(n >> (8 * i));
    return n ? n + 4 : 0;
}
int host_net_in(const uint8_t *in) {
    int n = in[0] | in[1] << 8 | in[2] << 16 | in[3] << 24;
    return n > 0 && n <= 65536 && mail_push(&mail_in, in + 4, n);
}
int host_net_rooms(const uint8_t *in) {
    NetRoom r[NET_ROOMS]; int n = 0;
    for (int i = 0; i < in[0] && n < NET_ROOMS; i++) if (in[1 + i * 2] < 8) r[n++] = (NetRoom){in[1 + i * 2], in[2 + i * 2] != 0};
    net_found(r, n);
    return n;
}
