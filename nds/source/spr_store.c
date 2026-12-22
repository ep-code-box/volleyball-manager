#include "spr_store.h"
#include "sprite_data.h"
#ifdef M3D
#include "m3d_data.h"
#endif

#if defined(SPIKE_HOST) || defined(SPR_IN_RAM)

bool spr_store_init(void) { return true; }
const uint8_t *spr_store_frame(int fi) {
#ifdef M3D
    if (fi >= M3_BASE) return M3D_LZ + M3D_OFF[fi - M3_BASE];
#endif
    return SPR_LZ + SPR_LZ_OFF[fi];
}
const char *spr_store_error(void) { return ""; }

#else

#include <filesystem.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>

// LZ77 최악의 경우: 원본 + 8바이트마다 표식 1바이트 + 머리 4바이트 (가장 큰 실제 프레임은 2944 바이트)
#define SPR_LZ_MAX (SPR_BYTES + SPR_BYTES / 8 + 8)
static uint8_t buf[SPR_LZ_MAX] __attribute__((aligned(4)));
static FILE *spr_fp;
#ifdef M3D
static FILE *m3_fp;   // 3D 모델 동작 시험판
#endif
static long total;
static int count;   // 프레임 수 = SPR_SETS * FR_COUNT
static char err[64];

bool spr_store_init(void) {
    count = SPR_SETS * FR_COUNT;
    if (!nitroFSInit(NULL)) { snprintf(err, sizeof(err), "nitroFSInit 실패 (errno %d)", errno); return false; }
    spr_fp = fopen("nitro:/spr_lz.bin", "rb");
    if (!spr_fp) { snprintf(err, sizeof(err), "spr_lz.bin 없음 (errno %d)", errno); return false; }
    setvbuf(spr_fp, NULL, _IONBF, 0);   // 프레임 하나씩 정확히 읽는다 (stdio 버퍼로 2배 읽지 않게)
    fseek(spr_fp, 0, SEEK_END);
    total = ftell(spr_fp);
    if (total <= (long)SPR_LZ_OFF[count - 1]) { snprintf(err, sizeof(err), "spr_lz.bin 크기 이상 (%ld)", total); return false; }
#ifdef M3D
    m3_fp = fopen("nitro:/m3d_lz.bin", "rb");
    if (!m3_fp) { snprintf(err, sizeof(err), "m3d_lz.bin 없음 (errno %d)", errno); return false; }
    setvbuf(m3_fp, NULL, _IONBF, 0);
#endif
    return true;
}

const uint8_t *spr_store_frame(int fi) {
    static const uint8_t empty[4] __attribute__((aligned(4))) = {0x10, 0, 0, 0};   // 길이 0 의 LZ 머리 (읽기 실패 때 아무것도 안 풂)
#ifdef M3D
    if (fi >= M3_BASE) {
        int k = fi - M3_BASE;
        if (!m3_fp || k >= M3D_N * M3D_SETS) return empty;
        fseek(m3_fp, M3D_OFF[k], SEEK_SET);
        return fread(buf, 1, M3D_LEN[k], m3_fp) == M3D_LEN[k] ? buf : empty;
    }
#endif
    if (!spr_fp || fi < 0 || fi >= count) return empty;
    long a = SPR_LZ_OFF[fi], b = fi + 1 < count ? (long)SPR_LZ_OFF[fi + 1] : total;
    long n = b - a;
    if (n > SPR_LZ_MAX) n = SPR_LZ_MAX;
    fseek(spr_fp, a, SEEK_SET);
    if (fread(buf, 1, (size_t)n, spr_fp) != (size_t)n) return empty;
    return buf;
}

const char *spr_store_error(void) { return err; }

#endif
