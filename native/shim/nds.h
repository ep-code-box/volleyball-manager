// PC(Godot) 판에서 NDS 소스를 그대로 빌드하기 위한 libnds 대역 — 게임 코드가 쓰는 것만
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int16_t s16; typedef int32_t s32;

enum {
    KEY_A = 1 << 0, KEY_B = 1 << 1, KEY_SELECT = 1 << 2, KEY_START = 1 << 3,
    KEY_RIGHT = 1 << 4, KEY_LEFT = 1 << 5, KEY_UP = 1 << 6, KEY_DOWN = 1 << 7,
    KEY_R = 1 << 8, KEY_L = 1 << 9, KEY_X = 1 << 10, KEY_Y = 1 << 11, KEY_TOUCH = 1 << 12, KEY_LID = 1 << 13,
};

extern uint16_t host_pal_main[256], host_pal_sub[256];
#define BG_PALETTE host_pal_main
#define BG_PALETTE_SUB host_pal_sub
extern int host_vcount;
#define REG_VCOUNT host_vcount

static inline void cpuStartTiming(int t) { (void)t; }
static inline uint32_t cpuGetTiming(void) { return 0; }
static inline uint32_t cpuEndTiming(void) { return 0; }
static inline void DC_FlushRange(const void *p, uint32_t n) { (void)p; (void)n; }
static inline void dmaCopy(const void *s, void *d, uint32_t n) { memcpy(d, s, n); }
static inline void dmaCopyWords(int ch, const void *s, void *d, uint32_t n) { (void)ch; memcpy(d, s, n); }

// LZ77 (GBA/NDS BIOS 형식 0x10) 풀기
static inline void swiDecompressLZSSWram(const void *src, void *dst) {
    const uint8_t *s = (const uint8_t *)src;
    uint8_t *d = (uint8_t *)dst;
    uint32_t size = s[1] | (s[2] << 8) | (s[3] << 16), n = 0;
    s += 4;
    while (n < size) {
        uint8_t flags = *s++;
        for (int b = 0; b < 8 && n < size; b++, flags <<= 1) {
            if (flags & 0x80) {
                int len = (s[0] >> 4) + 3, disp = (((s[0] & 15) << 8) | s[1]) + 1;
                s += 2;
                for (int i = 0; i < len && n < size; i++, n++) d[n] = d[n - disp];
            } else d[n++] = *s++;
        }
    }
}
