// Spike Manager (가제) — NDS
// 위 화면: TV 중계 (3D 하드웨어 + HUD 비트맵 + 관중 비트맵) / 아래 화면: 감독 태블릿
#include <nds.h>
#include "task.h"
#include <fat.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "gfx.h"
#include "r3d.h"
#include "ui.h"
#include "view.h"
#include "story.h"
#include "game.h"
#include "spr_store.h"
#include "sound.h"
#include "voice.h"
#include "music.h"
#include "version.h"
#include <malloc.h>
#include <errno.h>

static uint8_t __attribute__((aligned(32))) buf_hud[256 * 192], buf_crowd[256 * 192], buf_sub[256 * 192];      // 낱말·줄 단위로 쓰고 보낸다
volatile uint32_t vblanks;        // music.c 도 본다
// 공이 윗줄 표시(점수판·세트 표시·LIVE) 뒤로 지나갈 때 그 줄만 옅게 얹는다 (규격 C5). 표시는 자막 띠·배너와 같은 층(BG2)이라
// 층을 통째로 흐리지 않고, 화면이 그려지는 도중에 섞기 값을 바꾼다: 수직 귀선에서 윗줄 값으로, 윗줄이 끝나는 주사선에서 다시 또렷하게(16:0).
// 윗줄 표시는 35번 줄에서 끝나고 그 아래 네 줄은 비어 있어, 바꾸는 순간이 한두 줄 늦어도 보이지 않는다
static volatile uint16_t hud_blend = 16;      // REG_BLDALPHA: 아래 5비트 = 표시 몫(EVA), 8비트부터 = 뒤 그림 몫(EVB)
// 다 그린 장을 화면에 내보내는 일. 초당 60장으로 가는 경기 장면에서는 다 그린 뒤 수직 귀선을 기다리지 않고 다음 장의 갱신(선수 이동·공)을 미리 하고,
// 내보내기는 수직 귀선 인터럽트가 맡는다. 셈이 몰린 장(박자가 바뀌며 길을 찾는 장)이 귀선을 조금 넘겨도 다음 그리기에서 따라잡아 장을 놓치지 않는다
static struct {
    volatile bool on;              // 내보낼 장이 기다린다
    volatile uint32_t shown, was;  // 마지막으로 나간 장·그 앞 장의 수직 귀선
    uint32_t rows[6]; bool hud, sub; const uint8_t *crowd;
    int inv, bx, by; uint16_t blend; uint8_t late;
    uint8_t *to_hud, *to_crowd, *to_sub;
} out;
static void present_now(void) {      // 인터럽트에서도 부르므로 본체가 쓰는 DMA 3 대신 1 을 쓴다
    r3_live_vblank();
    REG_BG3PA = (int16_t)out.inv; REG_BG3PB = 0; REG_BG3PC = 0; REG_BG3PD = (int16_t)out.inv; REG_BG3X = out.bx; REG_BG3Y = out.by;
    hud_blend = out.blend;
    if (out.hud)
        for (int y = 0; y < 192; y++)
            if (out.rows[y >> 5] >> (y & 31) & 1) {
                int y1 = y;
                while (y1 < 192 && (out.rows[y1 >> 5] >> (y1 & 31) & 1)) y1++;
                dmaCopyWords(1, buf_hud + y * 256, out.to_hud + y * 256, (uint32_t)(y1 - y) * 256);
                y = y1;
            }
    if (out.crowd) dmaCopyWords(1, out.crowd, out.to_crowd, sizeof(buf_crowd));
    if (out.sub) dmaCopyWords(1, buf_sub, out.to_sub, sizeof(buf_sub));
    out.was = out.shown; out.shown = vblanks; out.on = false;
}
static void on_vblank(void) {
    vblanks++;
    if (out.on) {
        if (r3_live_sent() || ++out.late > 2) { out.late = 0; present_now(); }      // 3D 칩이 아직 선수를 받는 중이면 그 장은 다음 귀선에 함께 나간다
    }
    REG_BLDALPHA = hud_blend;
}
static void on_vcount(void) { REG_BLDALPHA = 16; }

// 박자: 하이라이트 컷만 초당 30장으로 고르게, 나머지 장면은 랠리까지 60장으로 간다. 어쩌다 한 장이 60장 시간을 넘기면 그 한 장만 길어지고,
// 잇달아 넘칠 때만 30장으로 내린다. 랠리에서는 한번 내리면 그 랠리가 끝날 때까지 30장이고(오가면 더 끊겨 보인다), 다른 장면은 한동안 넉넉하면 되돌린다. 모든 장면을 30장으로 묶었더니 느려 보였다 (2027-01-01 사용자 "30프레임이 유지인데 느려보이는 기분").
// 움직임은 흐른 시간으로 셈하므로 몇 장이든 빠르기는 같다
static uint32_t frame_vb;      // 이번 화면의 일을 시작한 수직 귀선
static int pace = 1;           // 한 장에 쓰는 수직 귀선 수
static bool ahead;             // 지난 장을 인터럽트에 맡겨 내보냈다 (앞질러 가는 중)
void plat_frame_gate(void) {
    if (!ahead) return;
    while (out.on) swiIntrWait(INTRWAIT_KEEP_FLAGS, IRQ_VBLANK);
    frame_vb = out.shown;
}
int plat_lines(void) {
    uint32_t v; int l;
    do { v = vblanks; l = REG_VCOUNT; } while (v != vblanks);
    return (int)(v - frame_vb) * 263 + (l >= 192 ? l - 192 : l + 71);
}
bool plat_room(int lines) { return plat_lines() + lines < (pace > 1 ? 410 : 263 - 16); }      // 30장 장면에서는 27ms 를 넘기지 않게 여유를 둔다
static void pace_scene(bool in_match) {      // 한 장의 일이 끝났을 때
    static int scene = -1, n, easy; static uint16_t over;      // over: 지난 열여섯 장 가운데 넘친 장
    if (!in_match) { scene = -1; pace = 1; return; }
    const int now = view_scene() & 31, used = plat_lines() - (int)(game_t_ui / 2130);      // 아래 화면은 남는 시간에 그리는 것이라 뺀다
    if (now != scene) { scene = now; n = easy = 0; over = 0; pace = now == VIEW_SCENE_CUT ? 2 : 1; }
    if (++n <= 12 || view_rally_busy() || now == VIEW_SCENE_CUT) return;      // 장면이 바뀌는 첫머리(다음 랠리 준비)는 빼고 본다
    over = (uint16_t)(over << 1 | (ahead ? out.shown - out.was > 1 : used > 257)); easy = used < 252 ? easy + 1 : 0;      // 한 장은 263줄
    if (pace == 1 && __builtin_popcount(over) >= 6) { pace = 2; easy = 0; }
    else if (pace == 2 && easy >= 20 && now != VIEW_SCENE_RALLY) { pace = 1; over = 0; }
}

int main(void) {
    videoSetMode(MODE_5_3D);
    videoSetModeSub(MODE_5_2D);
    vramSetBankA(VRAM_A_MAIN_BG);
    vramSetBankC(VRAM_C_SUB_BG);
    r3_init();
    int bg2 = bgInit(2, BgType_Bmp8, BgSize_B8_256x256, 0, 0);   // HUD (3D 앞)
    int bg3 = bgInit(3, BgType_Bmp8, BgSize_B8_256x256, 4, 0);   // 관중 (3D 뒤)
    bgSetPriority(bg2, 0);
    bgSetPriority(bg3, 3);
    REG_BG0CNT = BG_PRIORITY(1);                                 // 3D 레이어
    REG_BLDCNT = BLEND_ALPHA | BLEND_SRC_BG0 | BLEND_DST_BG3     // 3D 의 반투명(네트 천)이 뒤의 관중석과 섞이게. 없으면 관중석 위에서 까맣게 칠해진다
               | BLEND_SRC_BG2 | BLEND_DST_BG0;                  // 표시 층(BG2)도 3D·관중석 위에 섞어 얹는다. 보통은 16:0 이라 그대로 덮는다 (on_vblank)
    REG_BLDALPHA = 16;
    int sbg = bgInitSub(3, BgType_Bmp8, BgSize_B8_256x256, 0, 0);

    // 선수 그림은 롬 파일 시스템에서 읽는다 (spr_store.c). 못 열면 경기 화면이 비므로 이유를 띄우고 멈춘다
    bool files = spr_store_init(), live = files && r3_live_load();
    if (!files || !live) {
        consoleDemoInit();
        printf("Spike Manager\n\nsprite data load failed:\n%s\n\nPlease run with a launcher\nthat passes argv (TWiLight,\nnds-bootstrap).", spr_store_error());
        while (1) swiWaitForVBlank();
    }

    plat_snd_init();
    plat_voice_init();
    plat_music_init();
#ifdef SAVETEST
    extern void save_diag(void); save_diag();
#endif
    game_init((uint32_t)time(NULL) ^ 0x5EED);

    Canvas hud = {buf_hud, 256, 192}, crowd = {buf_crowd, 256, 192}, sub = {buf_sub, 256, 192};
    irqSet(IRQ_VBLANK, on_vblank);
    irqEnable(IRQ_VBLANK);
    SetYtrigger(VIEW_HUD_ROWS - 2);
    irqSet(IRQ_VCOUNT, on_vcount);
    irqEnable(IRQ_VCOUNT);
    out.to_hud = (uint8_t *)bgGetGfxPtr(bg2); out.to_crowd = (uint8_t *)bgGetGfxPtr(bg3); out.to_sub = (uint8_t *)bgGetGfxPtr(sbg);
    uint32_t game_vb = vblanks, fps_mark = vblanks;      // game_vb: 지금 장이 화면에 나갈 수직 귀선 (게임 시간은 여기까지 흘렀다)
    int loops = 0, fps = 60;
    while (1) {
        static int dbg_vc, dbg_late, dbg_top, dbg_w;
        dbg_top = REG_VCOUNT;
        scanKeys();
        uint32_t down = keysDown(), held = keysHeld();
        // 터치: 누르는 첫 프레임은 좌표가 (0,0)으로 오는 기기·에뮬이 있다.
        // 누르고 있는 동안 처음 들어온 유효 좌표로 한 번만 처리한다.
        static bool touch_used;
        touchPosition tp = {0};
        bool touched = false;
        if (held & KEY_TOUCH) {
            touchRead(&tp);
            if (!touch_used && (tp.px || tp.py) && tp.px < 256 && tp.py < 192) { touched = true; touch_used = true; }
        } else touch_used = false;
        // 실제 흐른 vblank 수로 게임 시간 진행 (프레임이 떨어져도 속도는 유지)
        uint32_t now = vblanks;
        const int ime = enterCriticalSection();
        const uint32_t show = (out.on ? vblanks + 1 : out.shown) + (uint32_t)pace;      // 앞 장이 나갈(나간) 귀선 다음 박자
        leaveCriticalSection(ime);
        int el = (int)(show - game_vb);
        if (el < 1) el = 1; else game_vb = show;
        if (el > 4) el = 4;
        if (!ahead) frame_vb = now;
        bool was_match = story_match_mode();
        GameFrame gf = game_frame(&hud, &crowd, &sub, down, held, tp.px, tp.py, touched, el);
        if (gf.in_match != was_match) touch_used = true;   // 화면이 바뀐 터치는 한 번만
        { int k = gf.in_match ? view_hud_fade() : 0; out.blend = (uint16_t)((16 - k) | k << 8); }
        loops++;
        // 1초 동안 가장 무거웠던 프레임 (L 표시용): 평균 fps가 떨어질 때 범인 찾기
        static uint32_t mx_u, mx_d, mx_ui, sh_u, sh_d, sh_ui, sh_fl, sh_fn;
        static int miss, sh_miss;
        if (game_t_upd > mx_u) mx_u = game_t_upd;
        if (game_t_draw > mx_d) mx_d = game_t_draw;
        if (gf.sub_dirty && game_t_ui > mx_ui) mx_ui = game_t_ui;
        if (el >= 2) miss++;
        if (now - fps_mark >= 60) {
            fps = loops * 60 / (int)(now - fps_mark); loops = 0; fps_mark = now;
            sh_u = mx_u; sh_d = mx_d; sh_ui = mx_ui; sh_miss = miss; mx_u = mx_d = mx_ui = 0; miss = 0;
            extern uint32_t r3_flush_dbg[2]; sh_fl = r3_flush_dbg[0]; sh_fn = r3_flush_dbg[1]; r3_flush_dbg[0] = r3_flush_dbg[1] = 0;
        }
        if (gf.in_match && (held & KEY_L) && (down & KEY_SELECT)) view_debug_cut();
        if (held & KEY_L) {   // L: 성능 표시
            extern uint32_t r3_peak;
            char b[64];
            snprintf(b, sizeof(b), "%d fps u%lu d%lu ui%lu t%d e%d+%d w%d", fps, game_t_upd / 34, game_t_draw / 34, game_t_ui / 34, dbg_top, dbg_vc, dbg_late, dbg_w);
            cv_rect(&hud, 0, 60, 200, 13, C_HUD);
            cv_text(&hud, &FONT_COND, 2, 61, b, C_GOLD, 0);
            cv_rect(&hud, 0, 74, 200, 13, C_HUD);
            cv_text(&hud, &FONT_COND, 2, 75, view_debug(), C_GOLD, 0);
            { char b2[64]; snprintf(b2, sizeof(b2), "max u%lu d%lu ui%lu %lu/%lu^%lu hw%d/%d-%d", sh_u / 34, sh_d / 34, sh_ui / 34, sh_fl, sh_fn, r3_peak, r3_hw[0], r3_hw[1], r3_hw[2]); cv_rect(&hud, 0, 88, 200, 13, C_HUD); cv_text(&hud, &FONT_COND, 2, 89, b2, C_GOLD, 0); }
            {   // 소리: 효과음 읽음 / 중계 읽음 / 음악 상태(2 = 나오는 중) / 남은 메모리(KB)
                extern int plat_snd_state(void), plat_voice_state(void), plat_music_state(void); extern uint8_t *getHeapEnd(void), *getHeapLimit(void); struct mallinfo mi = mallinfo(); char b3[64];
                snprintf(b3, sizeof(b3), "snd%d vo%d mu%d free%dK  %s", plat_snd_state(), plat_voice_state(), plat_music_state(), (int)((getHeapLimit() - getHeapEnd()) + mi.fordblks) / 1024, GAME_VERSION);
                cv_rect(&hud, 0, 102, 200, 13, C_HUD); cv_text(&hud, &FONT_COND, 2, 103, b3, C_GOLD, 0);
            }
        }

        pace_scene(gf.in_match);
        if (task_busy()) r3_live_wait(), task_run(pace > 1 || !ahead ? 405 : maxi(263 - 48, plat_lines() + 24));      // 나눠 하는 일: 남는 시간만큼
        // 관중 배경(BG3)을 카메라 줌에 맞춰 확대
        float cz, ctx, cty;
        view_cam(&cz, &ctx, &cty);
        if (cz < 1.0f) cz = 1.0f;
        int inv = (int)(256.0f / cz);
        dbg_vc = REG_VCOUNT; dbg_late = (int)(vblanks - now);   // 프레임 작업이 끝난 줄 (192 넘거나 vblank를 넘기면 30fps)
        // 내보낼 것을 적어 둔다: 표시는 이번에 그린 줄 + 지난번에 그렸다 지운 줄만, 지난 장 그대로면 보내지 않는다
        out.inv = inv; out.bx = (int)(ctx * 256.0f); out.by = (int)(cty * 256.0f);
        static uint16_t hud_sent; static bool hud_any;
        out.hud = !hud_any || hud_sent != hud.gen || !hud.track || (held & KEY_L);
        if (out.hud) {
            const int from = hud_any && hud.track && !(held & KEY_L) ? view_hud_from : 0;
            hud_sent = hud.gen; hud_any = true;
            for (int i = 0; i < 6; i++) out.rows[i] = !hud.track ? 0xFFFFFFFFu : i * 32 + 32 <= from ? 0 : (hud.cr[i] | hud.dr[i]) & (i * 32 >= from ? 0xFFFFFFFFu : 0xFFFFFFFFu << (from & 31));
            for (int i = 0; i < 6; i++) if (out.rows[i]) DC_FlushRange(buf_hud + i * 32 * 256, 32 * 256);
        }
        out.crowd = gf.crowd_dirty ? view_crowd_src ? view_crowd_src : buf_crowd : NULL;
        if (out.crowd) DC_FlushRange(out.crowd, sizeof(buf_crowd));
        out.sub = gf.sub_dirty;
        if (out.sub) DC_FlushRange(buf_sub, sizeof(buf_sub));
        ahead = gf.in_match && was_match && pace == 1;
        if (ahead) { const int ime2 = enterCriticalSection(); r3_present(); out.on = true; leaveCriticalSection(ime2); }      // 나머지는 on_vblank 가
        else {      // 30장 박자의 앞 귀선은 KEEP 으로 기다린다: 견주고 나서 온 귀선을 놓치면 한 장을 통째로 더 기다린다
            uint32_t vb0 = vblanks;
            while (gf.in_match && (int)(vblanks - frame_vb) < pace - 1) swiIntrWait(INTRWAIT_KEEP_FLAGS, IRQ_VBLANK);
            r3_present(); swiWaitForVBlank(); dbg_w = (int)(vblanks - vb0);
            r3_live_wait(); present_now();
        }
    }
    return 0;
}

// 저장: 플래시카트·DSi 의 SD(FAT)가 있으면 파일로, 없으면 카트리지 저장 칩(EEPROM 64KB, 에뮬레이터의 .sav)에.
// 칩에는 같은 내용을 두 칸에 번갈아 쓴다: 쓰는 도중 꺼져도 앞의 저장이 남는다 (맞는 쪽은 읽는 곳에서 검사값으로 고른다)
#define SAVE_FILE "/spike_manager.sav"
#define SAVE_SLOT 4096
static int save_fat = -1, save_slot;
char save_why[16] = "";          // 저장이 안 된 까닭: S 카드 파일, C 저장 칩 (뒤는 상태값과 단계). 안내문에 붙인다
static bool fat_ok(void) { if (save_fat < 0) save_fat = fatInitDefault(); return save_fat; }

// 저장 칩. libnds 의 함수는 "다 썼다"는 답을 끝없이 기다려서, 칩이 없는 기기·에뮬에서 게임이 멈췄다 (2026-12-22) → 기다림에 끝을 둔다.
// 주소 길이는 칩(에뮬레이터는 짐작)마다 1~3바이트로 다르다. 쓰고 되읽어 맞는 길이를 찾고, 읽을 때는 표시가 맞는 길이를 찾는다
static bool spi_dead;            // 답이 없다: 이번 저장·읽기는 바로 그만둔다
static uint16_t card_own;
static int chip_al = 2;
static uint8_t chip_wr = 0x02;     // 쓰기 명령: 0x02(EEPROM), 0x0A(플래시: 지우고 쓴다)
static uint8_t spi(uint8_t v) {
    if (spi_dead) return 0xff;
    REG_AUXSPIDATA = v;
    int i = 0;
    while (REG_AUXSPICNT & CARD_SPI_BUSY) if (++i > 20000) { spi_dead = true; return 0xff; }
    return (uint8_t)REG_AUXSPIDATA;
}
static bool chip_sdk = true;      // 명령 끝내기: 참 = 마지막 바이트를 HOLD 없이 보낸다 (상용 게임 방식), 거짓 = HOLD 를 켠 채 연결만 끊는다 (libnds 방식)
static uint8_t spi_z(uint8_t v) { if (chip_sdk) REG_AUXSPICNT = CARD_ENABLE | CARD_SPI_ENABLE; return spi(v); }      // 마지막 바이트
static void spi_on(uint8_t cmd) { REG_AUXSPICNT = CARD_ENABLE | CARD_SPI_ENABLE | CARD_SPI_HOLD; spi(cmd); }
static void spi_off(void) { REG_AUXSPICNT = chip_sdk ? 0 : CARD_SPI_HOLD; }
static void spi_cmd(uint8_t cmd) { REG_AUXSPICNT = CARD_ENABLE | CARD_SPI_ENABLE | (chip_sdk ? 0 : CARD_SPI_HOLD); spi(cmd); spi_off(); }      // 한 바이트짜리 명령
static void spi_at(int at) { for (int k = chip_al - 1; k >= 0; k--) spi((uint8_t)(at >> (8 * k))); }
static void card_take(void) { spi_dead = false; card_own = REG_EXMEMCNT; sysSetCardOwner(true); }   // 슬롯을 주 CPU 가 쓴다
static void card_give(void) { REG_AUXSPICNT = 0; REG_EXMEMCNT = card_own; }
static bool chip_wait(void) {
    for (int i = 0; i < 400; i++) {      // 한 번 쓰기는 길어야 10ms
        spi_on(0x05); uint8_t st = spi_z(0); spi_off();
        if (spi_dead) return false;
        if (!(st & 1)) return true;
        swiDelay(1000);
    }
    return false;
}
static void chip_read(int at, uint8_t *d, int n) {
    spi_on(0x03); spi_at(at);
    for (int i = 0; i < n; i++) d[i] = i == n - 1 ? spi_z(0) : spi(0);
    spi_off();
}
static bool chip_write(int at, const uint8_t *d, int n) {
    while (n > 0) {
        int k = 32 - (at & 31);          // 8KB 칩의 한 쪽 32바이트를 넘지 않게
        if (k > n) k = n;
        spi_cmd(0x06);
        spi_on(chip_wr); spi_at(at);
        for (int i = 0; i < k; i++) (i == k - 1 ? spi_z : spi)(d[i]);
        spi_off();
        if (!chip_wait()) return false;
        at += k; d += k; n -= k;
    }
    return true;
}
static const uint8_t AL[3] = {2, 3, 3}, WR[3] = {0x02, 0x0A, 0x02};      // 저장 한 칸이 4KB 라 주소 1바이트(512B) 칩에는 못 넣는다
static bool chip_find(uint32_t h[2][2]) {   // 저장이 있는 칸의 머리말을 읽는다. 어느 주소 길이로도 없으면 false
    for (int k = 0; k < 3; k++) {
        chip_al = AL[k]; chip_wr = WR[k];
        for (int s = 0; s < 2; s++) chip_read(s * SAVE_SLOT, (uint8_t *)h[s], 8);
        if (h[0][0] == 0x5350u || h[1][0] == 0x5350u) return !spi_dead;
    }
    chip_al = 2; chip_wr = 0x02;
    return false;
}
bool plat_save(const void *data, int size) {
    if (fat_ok()) {
        FILE *f = fopen(SAVE_FILE, "wb");
        if (f) { bool ok = fwrite(data, 1, size, f) == (size_t)size; ok = fclose(f) == 0 && ok; if (!ok) snprintf(save_why, sizeof(save_why), "S%d", errno); return ok; }
    }
    static uint8_t chk[SAVE_SLOT];
    if (size + 8 > SAVE_SLOT) return false;
    uint32_t h[2][2], hd[2] = {0x5350u, 1};
    card_take();
    bool had = chip_find(h), ok = false;
    if (had) {
        bool a = h[0][0] == hd[0], b = h[1][0] == hd[0];
        save_slot = a && b ? h[1][1] > h[0][1] : b;
        hd[1] = h[save_slot][1] + 1;
    }
    int to = save_slot ^ 1;
    for (int k = 0; k < 3 && !ok && !spi_dead; k++) {
        if (!had) { chip_al = AL[k]; chip_wr = WR[k]; } else if (k) break;
        if (!chip_write(to * SAVE_SLOT + 8, data, size)) continue;
        chip_read(to * SAVE_SLOT + 8, chk, size);
        ok = !memcmp(chk, data, size) && chip_write(to * SAVE_SLOT, (uint8_t *)hd, 8);
    }
    if (!ok) { spi_dead = false; spi_on(0x05); uint8_t st = spi_z(0); spi_off(); snprintf(save_why, sizeof(save_why), "C%02X-%d%d", st, had, spi_dead); }
    card_give();
    if (ok) save_slot = to;
    return ok;
}
#ifdef SAVETEST
// 저장 진단 (make SAVETEST=1): 켤 때마다 방식마다 켠 횟수를 적어 두고 타이틀에 보여 준다. 껐다 켜서 숫자가 늘면 그 방식은 살아남는다
char save_test[3][48];
void save_diag(void) {
    static const struct { char nm; uint8_t al, wr; uint16_t at; } W[4] = {{'2', 2, 0x02, 0x1E00}, {'A', 3, 0x0A, 0x1C00}, {'3', 3, 0x02, 0x1D00}, {'1', 1, 0x02, 0x40}};
    bool f0 = fat_ok(); int fn = 0, fw = 0;
    if (f0) {
        FILE *f = fopen("/spike_test.bin", "rb"); if (f) { if (fread(&fn, 4, 1, f) != 1) fn = -1; fclose(f); }
        int v = fn + 1; f = fopen("/spike_test.bin", "wb"); if (f) { fw = fwrite(&v, 4, 1, f) == 1; if (fclose(f)) fw = 0; }
    }
    card_take();
    int m = snprintf(save_test[0], 48, "SD%d%d%d", f0, fn, fw), n = 0;
    for (int z = 0; z < 2; z++) {      // z 0 = 상용 게임 방식, 1 = libnds 방식
        chip_sdk = !z;
        uint8_t id[3]; spi_on(0x9F); for (int i = 0; i < 3; i++) id[i] = i == 2 ? spi_z(0) : spi(0); spi_off();
        spi_on(0x05); uint8_t st = spi_z(0); spi_off();
        m += snprintf(save_test[0] + m, (size_t)(48 - m), " %02X/%02X%02X%02X", st, id[0], id[1], id[2]);
        for (int i = 0; i < 4; i++) {
            uint8_t d[4], e[4]; int at = W[i].at + z * 16; chip_al = W[i].al; chip_wr = W[i].wr; spi_dead = false;
            chip_read(at, d, 4); int c = d[0] == 'S' && d[1] == 'P' ? d[2] : 0;
            e[0] = 'S'; e[1] = 'P'; e[2] = (uint8_t)(c + 1); e[3] = (uint8_t)~e[2];
            bool w = chip_write(at, e, 4); chip_read(at, d, 4);
            n += snprintf(save_test[1] + n, (size_t)(48 - n), "%c%d%s ", W[i].nm, c, !memcmp(d, e, 4) ? "O" : spi_dead ? "D" : w ? "X" : "B");
        }
        n += snprintf(save_test[1] + n, (size_t)(48 - n), z ? "" : "/ ");
    }
    chip_sdk = true;
    chip_al = 2; chip_wr = 0x02; card_give();
    snprintf(save_test[2], 48, "%s", save_why);
}
#endif
bool plat_load(void *data, int size) {
    if (fat_ok()) {
        FILE *f = fopen(SAVE_FILE, "rb");
        if (f) { bool ok = fread(data, 1, size, f) == (size_t)size; fclose(f); return ok; }
    }
    uint32_t h[2][2];
    card_take();
    bool ok = chip_find(h);
    if (ok) {
        bool a = h[0][0] == 0x5350u, b = h[1][0] == 0x5350u;
        save_slot = a && b ? h[1][1] > h[0][1] : b;
        chip_read(save_slot * SAVE_SLOT + 8, data, size);
        ok = !spi_dead;
    }
    card_give();
    return ok;
}

// 아래 화면을 다시 그릴 여유: 주사선이 화면 밖(수직 귀선)이거나 위쪽 70줄 안 (그리기 약 60줄)
bool plat_sub_room(void) {
    int vc = REG_VCOUNT;
    return vc >= 192 || vc < 192 - 70;
}
