// Spike Manager (가제) — NDS
// 위 화면: TV 중계 (3D 하드웨어 + HUD 비트맵 + 관중 비트맵) / 아래 화면: 감독 태블릿
#include <nds.h>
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

static uint8_t buf_hud[256 * 192], buf_crowd[256 * 192], buf_sub[256 * 192];
volatile uint32_t vblanks;        // music.c 도 본다
static void on_vblank(void) { vblanks++; }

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
    REG_BLDCNT = BLEND_ALPHA | BLEND_SRC_BG0 | BLEND_DST_BG3;    // 3D 의 반투명(네트 천)이 뒤의 관중석과 섞이게. 없으면 관중석 위에서 까맣게 칠해진다
    int sbg = bgInitSub(3, BgType_Bmp8, BgSize_B8_256x256, 0, 0);

    // 선수 그림은 롬 파일 시스템에서 읽는다 (spr_store.c). 못 열면 경기 화면이 비므로 이유를 띄우고 멈춘다
#ifdef M3D
    bool files = spr_store_init(), live = files && r3_live_load();
    if (!files || !live) {
#else
    if (!spr_store_init()) {
#endif
        consoleDemoInit();
        printf("Spike Manager\n\nsprite data load failed:\n%s\n\nPlease run with a launcher\nthat passes argv (TWiLight,\nnds-bootstrap) or use the\nSPR_IN_RAM build.", spr_store_error());
        while (1) swiWaitForVBlank();
    }

    plat_snd_init();
    plat_voice_init();
    plat_music_init();
    game_init((uint32_t)time(NULL) ^ 0x5EED);

    Canvas hud = {buf_hud, 256, 192}, crowd = {buf_crowd, 256, 192}, sub = {buf_sub, 256, 192};
    irqSet(IRQ_VBLANK, on_vblank);
    irqEnable(IRQ_VBLANK);
    uint32_t last = vblanks, fps_mark = vblanks;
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
        int el = (int)(now - last);
        last = now;
        if (el < 1) el = 1;
        if (el > 4) el = 4;
        bool was_match = story_match_mode();
        GameFrame gf = game_frame(&hud, &crowd, &sub, down, held, tp.px, tp.py, touched, el);
        if (gf.in_match != was_match) touch_used = true;   // 화면이 바뀐 터치는 한 번만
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

        // 관중 배경(BG3)을 카메라 줌에 맞춰 확대
        float cz, ctx, cty;
        view_cam(&cz, &ctx, &cty);
        if (cz < 1.0f) cz = 1.0f;
        int inv = (int)(256.0f / cz);
        dbg_vc = REG_VCOUNT; dbg_late = (int)(vblanks - now);   // 프레임 작업이 끝난 줄 (192 넘거나 vblank를 넘기면 30fps)
        { uint32_t vb0 = vblanks; r3_present(); swiWaitForVBlank(); dbg_w = (int)(vblanks - vb0); }
        REG_BG3PA = inv; REG_BG3PB = 0; REG_BG3PC = 0; REG_BG3PD = inv;
        REG_BG3X = (int)(ctx * 256.0f);
        REG_BG3Y = (int)(cty * 256.0f);
        {   // HUD: 이번에 그린 줄 + 지난번에 그렸다 지운 줄만 이어진 덩어리로 보낸다
            uint32_t m[6];
            for (int i = 0; i < 6; i++) m[i] = hud.track ? (hud.cr[i] | hud.dr[i]) : 0xFFFFFFFFu;
            for (int y = 0; y < 192; y++)
                if (m[y >> 5] >> (y & 31) & 1) {
                    int y1 = y;
                    while (y1 < 192 && (m[y1 >> 5] >> (y1 & 31) & 1)) y1++;
                    DC_FlushRange(buf_hud + y * 256, (y1 - y) * 256);
                    dmaCopyWords(3, buf_hud + y * 256, (uint8_t *)bgGetGfxPtr(bg2) + y * 256, (y1 - y) * 256);
                    y = y1;
                }
        }
        if (gf.crowd_dirty) {
            DC_FlushRange(buf_crowd, sizeof(buf_crowd));
            dmaCopyWords(3, buf_crowd, bgGetGfxPtr(bg3), sizeof(buf_crowd));
        }
        if (gf.sub_dirty) {
            DC_FlushRange(buf_sub, sizeof(buf_sub));
            dmaCopyWords(3, buf_sub, bgGetGfxPtr(sbg), sizeof(buf_sub));
        }
    }
    return 0;
}

// 저장: 플래시카트·DSi 의 SD(FAT)가 있으면 파일로, 없으면 카트리지 저장 칩(EEPROM 64KB, 에뮬레이터의 .sav)에.
// 칩에는 같은 내용을 두 칸에 번갈아 쓴다: 쓰는 도중 꺼져도 앞의 저장이 남는다 (맞는 쪽은 읽는 곳에서 검사값으로 고른다)
#define SAVE_FILE "/spike_manager.sav"
#define SAVE_SLOT 4096
static int save_fat = -1, save_slot;
static bool fat_ok(void) { if (save_fat < 0) save_fat = fatInitDefault(); return save_fat; }

// 저장 칩. libnds 의 함수는 "다 썼다"는 답을 끝없이 기다려서, 칩이 없는 기기·에뮬에서 게임이 멈췄다 (2026-12-22) → 기다림에 끝을 둔다.
// 주소 길이는 칩(에뮬레이터는 짐작)마다 1~3바이트로 다르다. 쓰고 되읽어 맞는 길이를 찾고, 읽을 때는 표시가 맞는 길이를 찾는다
static bool spi_dead;            // 답이 없다: 이번 저장·읽기는 바로 그만둔다
static uint16_t card_own;
static int chip_al = 2;
static uint8_t spi(uint8_t v) {
    if (spi_dead) return 0xff;
    REG_AUXSPIDATA = v;
    int i = 0;
    while (REG_AUXSPICNT & CARD_SPI_BUSY) if (++i > 20000) { spi_dead = true; return 0xff; }
    return (uint8_t)REG_AUXSPIDATA;
}
static void spi_on(uint8_t cmd) { REG_AUXSPICNT = CARD_ENABLE | CARD_SPI_ENABLE | CARD_SPI_HOLD; spi(cmd); }
static void spi_off(void) { REG_AUXSPICNT = CARD_SPI_HOLD; }   // libnds 와 같게: 칩 선택을 놓는다
static void spi_at(int at) { for (int k = chip_al - 1; k >= 0; k--) spi((uint8_t)(at >> (8 * k))); }
static void card_take(void) { spi_dead = false; card_own = REG_EXMEMCNT; sysSetCardOwner(true); }   // 슬롯을 주 CPU 가 쓴다
static void card_give(void) { REG_AUXSPICNT = 0; REG_EXMEMCNT = card_own; }
static bool chip_wait(void) {
    for (int i = 0; i < 400; i++) {      // 한 번 쓰기는 길어야 10ms
        spi_on(0x05); uint8_t st = spi(0); spi_off();
        if (spi_dead) return false;
        if (!(st & 1)) return true;
        swiDelay(1000);
    }
    return false;
}
static void chip_read(int at, uint8_t *d, int n) {
    spi_on(0x03); spi_at(at);
    for (int i = 0; i < n; i++) d[i] = spi(0);
    spi_off();
}
static bool chip_write(int at, const uint8_t *d, int n) {
    while (n > 0) {
        int k = 128 - (at & 127);        // 한 쪽 128바이트를 넘지 않게
        if (k > n) k = n;
        spi_on(0x06); spi_off();
        spi_on(0x02); spi_at(at);
        for (int i = 0; i < k; i++) spi(d[i]);
        spi_off();
        if (!chip_wait()) return false;
        at += k; d += k; n -= k;
    }
    return true;
}
static const uint8_t AL[3] = {2, 3, 1};
static bool chip_find(uint32_t h[2][2]) {   // 저장이 있는 칸의 머리말을 읽는다. 어느 주소 길이로도 없으면 false
    for (int k = 0; k < 3; k++) {
        chip_al = AL[k];
        for (int s = 0; s < 2; s++) chip_read(s * SAVE_SLOT, (uint8_t *)h[s], 8);
        if (h[0][0] == 0x5350u || h[1][0] == 0x5350u) return !spi_dead;
    }
    chip_al = 2;
    return false;
}
bool plat_save(const void *data, int size) {
    if (fat_ok()) {
        FILE *f = fopen(SAVE_FILE, "wb");
        if (f) { bool ok = fwrite(data, 1, size, f) == (size_t)size; return fclose(f) == 0 && ok; }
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
        if (!had) chip_al = AL[k]; else if (k) break;
        if (!chip_write(to * SAVE_SLOT + 8, data, size)) continue;
        chip_read(to * SAVE_SLOT + 8, chk, size);
        ok = !memcmp(chk, data, size) && chip_write(to * SAVE_SLOT, (uint8_t *)hd, 8);
    }
    card_give();
    if (ok) save_slot = to;
    return ok;
}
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
