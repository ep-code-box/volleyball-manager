#include <string.h>
#include "gfx.h"
#include "ui_skin.h"
#ifdef SPIKE_HOST   // PC(Godot) 판: 팔레트는 일반 배열
extern uint16_t host_pal_sub[256];
#define PAL_SUB host_pal_sub
#else
#define PAL_SUB ((uint16_t *)0x05000400)   // BG_PALETTE_SUB (libnds 를 넣으면 rgb 가 겹쳐서 주소로)
#endif

#define RGB15C(r, g, b) ((uint16_t)(((r) >> 3) | (((g) >> 3) << 5) | (((b) >> 3) << 10)))

static uint16_t rgb(uint32_t hex) { return RGB15C((hex >> 16) & 255, (hex >> 8) & 255, hex & 255); }
static uint16_t rgb3(const uint8_t c[3], float k) {
    int r = (int)(c[0] * k), g = (int)(c[1] * k), b = (int)(c[2] * k);
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return RGB15C(r, g, b);
}

void pal_init(uint16_t *pal, const uint8_t t0[3], const uint8_t t1[3]) {
    pal[C_CLEAR] = 0;
    pal[C_WHITE] = rgb(0xffffff);
    pal[C_GOLD] = rgb(0xffd166);
    pal[C_DIM] = rgb(0xa8b2d0);
    pal[C_HUD] = rgb(0x0c1222);
    pal[C_PANEL] = rgb(0x121a2e);
    pal[C_ROW] = rgb(0x1c2742);
    pal[C_BLACK] = rgb(0x07080d);
    pal[C_T0] = rgb3(t0, 1.0f); pal[C_T0L] = rgb3(t0, 1.3f); pal[C_T0D] = rgb3(t0, 0.45f);
    pal[C_T1] = rgb3(t1, 1.0f); pal[C_T1L] = rgb3(t1, 1.3f); pal[C_T1D] = rgb3(t1, 0.45f);
    if (pal == PAL_SUB)   // UI 틀 색은 아래 화면에만 (위 화면 232~ 는 얼굴이 쓴다)
        for (int i = 0; i < SKIN_NPAL; i++) pal[SKIN_PAL0 + i] = SKIN_PAL[i];
    pal[C_ORN_L] = rgb(0xffe9a3); pal[C_ORN] = rgb(0xdba545); pal[C_ORN_D] = rgb(0x7c4a16); pal[C_NAVY_L] = rgb(0x3a4c82);
    // 팀 색을 남색에 30% 섞은 면 (아래 화면·경기용. 위 화면은 얼굴 장면 배경이 32~59 를 덮어쓴다)
    pal[C_T0M] = RGB15C((t0[0] * 3 + 0x1a * 7) / 10, (t0[1] * 3 + 0x24 * 7) / 10, (t0[2] * 3 + 0x40 * 7) / 10);
    pal[C_T1M] = RGB15C((t1[0] * 3 + 0x1a * 7) / 10, (t1[1] * 3 + 0x24 * 7) / 10, (t1[2] * 3 + 0x40 * 7) / 10);
    pal[C_RED] = rgb(0xff6b6b);
    pal[C_GREEN] = rgb(0x6fd08c);
    pal[C_CAT_ATK] = rgb(0xc94a5a);
    pal[C_CAT_DEF] = rgb(0x3f7fcf);
    pal[C_CAT_SRV] = rgb(0x35a875);
    pal[C_CAT_MEN] = rgb(0x8f68c8);
    pal[C_CARD] = rgb(0x1a2440);
    pal[C_BTN] = rgb(0x283555);
    pal[C_BTN_LINE] = rgb(0x465882);
    pal[C_GOLD_D] = rgb(0x8a6d2a);
    pal[C_LIVE] = rgb(0xff3b3b);
    pal[C_BALL] = rgb(0xf6d743);
    pal[C_BALL2] = rgb(0x2f6fd6);
    pal[C_FLOOR] = rgb(0x1f5f86);
    pal[C_COURT] = rgb(0xde7a3a);
    pal[C_COURT2] = rgb(0xe88c4c);
    pal[C_LINE] = rgb(0xf4f4f4);
    pal[C_GRAY] = rgb(0x5a6078);
    // 관중: 두 팀 색 + 흰 옷 + 어두운 옷, 밝기 두 단계
    const uint32_t base[8] = {0, 0, 0xe8e8ee, 0x3a3f55, 0xc99a7a, 0x23263a, 0x6a5040, 0x8890a8};
    for (int i = 0; i < 8; i++) {
        for (int k = 0; k < 2; k++) {
            float dk = k ? 0.45f : 0.75f;
            uint16_t col;
            if (i == 0) col = rgb3(t0, dk);
            else if (i == 1) col = rgb3(t1, dk);
            else { uint8_t c[3] = {(base[i] >> 16) & 255, (base[i] >> 8) & 255, base[i] & 255}; col = rgb3(c, dk); }
            pal[C_CROWD0 + i * 2 + k] = col;
        }
    }
}

void cv_clear(Canvas *c, uint8_t col) {
    c->gen++;
    if (!c->track) {   // 전체 지우기. 다음에 track을 켜면 처음 한 번은 전체를 지우도록 모든 줄을 그린 것으로 둔다
        memset(c->px, col, c->w * c->h);
        for (int i = 0; i < 6; i++) c->cr[i] = c->dr[i] = 0xFFFFFFFFu;
        return;
    }
    for (int y = 0; y < c->h; y++)
        if (c->dr[y >> 5] >> (y & 31) & 1) {
            int y1 = y;
            while (y1 < c->h && (c->dr[y1 >> 5] >> (y1 & 31) & 1)) y1++;
            memset(c->px + y * c->w, col, (y1 - y) * c->w);
            y = y1;
        }
    for (int i = 0; i < 6; i++) { c->cr[i] = c->dr[i]; c->dr[i] = 0; }
}

void cv_rect(Canvas *c, int x, int y, int w, int h, uint8_t col) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > c->w) w = c->w - x;
    if (y + h > c->h) h = c->h - y;
    if (w <= 0 || h <= 0) return;
    cv_mark(c, y, y + h);
    for (int j = 0; j < h; j++) memset(c->px + (y + j) * c->w + x, col, w);
}

void cv_frame(Canvas *c, int x, int y, int w, int h, uint8_t col) {
    cv_rect(c, x, y, w, 1, col);
    cv_rect(c, x, y + h - 1, w, 1, col);
    cv_rect(c, x, y, 1, h, col);
    cv_rect(c, x + w - 1, y, 1, h, col);
}

static const int8_t RCUT[4][3] = {{0, 0, 0}, {1, 0, 0}, {2, 1, 0}, {3, 1, 1}};   // 모서리 줄마다 깎는 양
void cv_round(Canvas *c, int x, int y, int w, int h, int r, uint8_t col) {
    if (h < 7 && r > 1) r = 1;
    for (int j = 0; j < 3; j++) {
        int k = RCUT[r][j];
        cv_rect(c, x + k, y + j, w - 2 * k, 1, col);
        cv_rect(c, x + k, y + h - 1 - j, w - 2 * k, 1, col);
    }
    cv_rect(c, x, y + 3, w, h - 6, col);
}
void cv_round_frame(Canvas *c, int x, int y, int w, int h, int r, uint8_t col) {
    if (h < 7 && r > 1) r = 1;
    int k0 = RCUT[r][0];
    cv_rect(c, x + k0, y, w - 2 * k0, 1, col);
    cv_rect(c, x + k0, y + h - 1, w - 2 * k0, 1, col);
    for (int j = 1; j < 3; j++) {
        int a = RCUT[r][j], n = RCUT[r][j - 1] - a;   // 윗줄과 끊기지 않게 잇는다
        if (n < 1) n = 1;
        cv_rect(c, x + a, y + j, n, 1, col); cv_rect(c, x + w - a - n, y + j, n, 1, col);
        cv_rect(c, x + a, y + h - 1 - j, n, 1, col); cv_rect(c, x + w - a - n, y + h - 1 - j, n, 1, col);
    }
    cv_rect(c, x, y + 3, 1, h - 6, col);
    cv_rect(c, x + w - 1, y + 3, 1, h - 6, col);
}

void cv_dot(Canvas *c, int x, int y, uint8_t col) {
    if (x >= 0 && y >= 0 && x < c->w && y < c->h) { c->px[y * c->w + x] = col; cv_mark(c, y, y + 1); }
}

void cv_line(Canvas *c, int x0, int y0, int x1, int y1, uint8_t col) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        cv_dot(c, x0, y0, col);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void cv_circle(Canvas *c, int cx, int cy, int r, uint8_t col) {
    for (int y = -r; y <= r; y++)
        for (int x = -r; x <= r; x++)
            if (x * x + y * y <= r * r + r) cv_dot(c, cx + x, cy + y, col);
}

// ─────────────────────────────── 글자

static uint32_t utf8_next(const char **s) {
    const uint8_t *p = (const uint8_t *)*s;
    uint32_t cp;
    if (p[0] < 0x80) { cp = p[0]; *s += 1; }
    else if ((p[0] & 0xE0) == 0xC0) { cp = ((p[0] & 0x1F) << 6) | (p[1] & 0x3F); *s += 2; }
    else if ((p[0] & 0xF0) == 0xE0) { cp = ((p[0] & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F); *s += 3; }
    else { cp = '?'; *s += 4; }
    return cp;
}

static const Glyph *find_bs(const Font *f, uint32_t cp);
// 찾은 글자를 기억해 둔다: 이진 탐색이 글자마다 캐시 미스를 10번쯤 내서 하단 화면 글자가 느렸다
static const Glyph *find(const Font *f, uint32_t cp) {
    static struct { const Font *f; uint32_t cp; const Glyph *g; } C[512];
    unsigned h = (cp * 2654435761u ^ (uint32_t)(uintptr_t)f) >> 23;
    if (C[h].f == f && C[h].cp == cp) return C[h].g;
    const Glyph *g = find_bs(f, cp);
    C[h].f = f; C[h].cp = cp; C[h].g = g;
    return g;
}
static const Glyph *find_bs(const Font *f, uint32_t cp) {
    int lo = 0, hi = f->n - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (f->g[mid].cp == cp) return &f->g[mid];
        if (f->g[mid].cp < cp) lo = mid + 1; else hi = mid - 1;
    }
    return 0;
}

int text_w(const Font *f, const char *s) {
    int w = 0;
    while (*s) {
        const Glyph *g = find(f, utf8_next(&s));
        w += g ? g->adv : 6;
    }
    return w;
}

static void glyph(Canvas *c, const Glyph *g, const uint8_t *bits, int x, int base, uint8_t col, int scale) {
    int bpr = (g->w + 7) / 8;
    const uint8_t *b = bits + g->off;
    int top = base - (g->yo + g->h) * scale;
    int gx = x + g->xo * scale;
    if (scale == 1 && g->w <= 16 && gx >= 0 && top >= 0 && gx + g->w <= c->w && top + g->h <= c->h) {
        cv_mark(c, top, top + g->h);
        uint8_t *row = c->px + top * c->w + gx;   // 화면 안이면 경계 검사 없이 바로 쓴다
        for (int j = 0; j < g->h; j++, row += c->w, b += bpr) {
            uint32_t bitsrow = (uint32_t)(b[0] << 8 | (bpr > 1 ? b[1] : 0)) << 16;
            while (bitsrow) {   // 켜진 점만 건너뛰며 찍는다 (빈 비트를 하나씩 도는 것보다 2~3배 빠르다: 중계 로그가 7ms 걸렸다)
                int i = __builtin_clz(bitsrow);
                row[i] = col;
                bitsrow &= ~(0x80000000u >> i);
            }
        }
        return;
    }
    for (int j = 0; j < g->h; j++)
        for (int i = 0; i < g->w; i++)
            if (b[j * bpr + i / 8] & (0x80 >> (i & 7))) {
                if (scale == 1) cv_dot(c, x + g->xo + i, top + j, col);
                else cv_rect(c, x + (g->xo + i) * scale, top + j * scale, scale, scale, col);
            }
}

int cv_text(Canvas *c, const Font *f, int x, int y, const char *s, uint8_t col, int maxw) {
    int x0 = x, base = y + 11;
    while (*s) {
        const Glyph *g = find(f, utf8_next(&s));
        int adv = g ? g->adv : 6;
        if (maxw > 0 && x + adv - x0 > maxw) break;
        if (g) glyph(c, g, f->bits, x, base, col, 1);
        x += adv;
    }
    return x - x0;
}

void cv_text_c(Canvas *c, const Font *f, int x, int w, int y, const char *s, uint8_t col) {
    int tw = text_w(f, s);
    cv_text(c, f, x + (w - tw) / 2, y, s, col, 0);
}

void cv_text_r(Canvas *c, const Font *f, int right, int y, const char *s, uint8_t col) {
    cv_text(c, f, right - text_w(f, s), y, s, col, 0);
}

void cv_text_o(Canvas *c, const Font *f, int x, int y, const char *s, uint8_t col, uint8_t outline) {
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
            if (dx || dy) cv_text(c, f, x + dx, y + dy, s, outline, 0);
    cv_text(c, f, x, y, s, col, 0);
}

void cv_text_big(Canvas *c, const Font *f, int x, int y, const char *s, uint8_t col, uint8_t outline, int scale) {
    for (int pass = outline ? 0 : 1; pass < 2; pass++) {   // outline 0 = 테두리 없이 (가볍다)
        const char *p = s;
        int cx = x, base = y + 11 * scale;
        while (*p) {
            const Glyph *g = find(f, utf8_next(&p));
            if (g) {
                if (pass == 0) {
                    for (int dy = -2; dy <= 2; dy += 2)
                        for (int dx = -2; dx <= 2; dx += 2)
                            if (dx || dy) glyph(c, g, f->bits, cx + dx, base + dy, outline, scale);
                } else glyph(c, g, f->bits, cx, base, col, scale);
            }
            cx += (g ? g->adv : 6) * scale;
        }
    }
}

int cv_text_wrap(Canvas *c, const Font *f, int x, int y, int w, int line_h, int max_lines, const char *s, uint8_t col) {
    char line[160] = "", word[96];
    int n = 0;
    const char *p = s;
    while (*p && n < max_lines) {
        int k = 0;
        while (*p && *p != ' ' && k < 95) word[k++] = *p++;
        word[k] = 0;
        while (*p == ' ') p++;
        char test[160];
        if (line[0]) { strcpy(test, line); strcat(test, " "); strcat(test, word); }
        else strcpy(test, word);
        if (line[0] && text_w(f, test) > w) {
            if (c) cv_text(c, f, x, y + n * line_h, line, col, w);   // c 가 0 이면 줄 수만 센다
            n++;
            strcpy(line, word);
        } else strcpy(line, test);
    }
    if (line[0] && n < max_lines) { if (c) cv_text(c, f, x, y + n * line_h, line, col, w); n++; }
    return n;
}

// 판: 둥근 면 하나. fill 0 이면 테만 (배경이 보인다)
void cv_skin(Canvas *c, const Skin *sk, int x, int y, int w, int h, uint8_t fill) {
    (void)sk;
    if (fill) cv_round(c, x, y, w, h, 2, fill);
    else cv_round_frame(c, x, y, w, h, 2, C_BTN_LINE);
}
// 버튼: 지금 고르는 것은 노랑(공), 켜진 것은 팀 색, 나머지는 남색 면. 아랫변 어두운 선으로만 두께를 준다
void cv_button(Canvas *c, int x, int y, int w, int h, uint8_t fill) {
    int r = h >= 19 ? 3 : 2;
    uint8_t lo = fill == C_GOLD ? C_ORN : fill == C_T0 ? C_T0D : fill == C_T1 ? C_T1D : C_HUD;
    cv_round(c, x, y, w, h, r, lo);
    cv_round(c, x, y, w, h - (h >= 19 ? 2 : 1), r, fill);
}

void cv_para(Canvas *c, int x, int y, int w, int h, int slant, uint8_t col) {
    for (int j = 0; j < h; j++) cv_rect(c, x + (slant ? (h - 1 - j) / 2 : 0), y + j, w, 1, col);
}

void cv_bevel(Canvas *c, int x, int y, int w, int h, bool lit) {
    // 선수 카드 사진처럼: 바깥 어두운 선 1 + 흰 테 2 (말하지 않는 사람은 회색)
    uint8_t m = lit ? C_LINE : C_GRAY;
    cv_frame(c, x, y, w, h, C_HUD);
    cv_frame(c, x + 1, y + 1, w - 2, h - 2, m);
    cv_frame(c, x + 2, y + 2, w - 4, h - 4, m);
}

// ─────────────────────────────── 경기장 표지: 유니폼 사선 · 코트 선 · 등번호 숫자
// 등번호 숫자 (10x15, 획 3): 점수·종합·등번호처럼 화면의 주인공인 숫자에만 쓴다. 글꼴을 키우는 것보다 가볍다
static const uint16_t NUMG[10][15] = {
    {0x0fc, 0x1fe, 0x3ff, 0x387, 0x387, 0x387, 0x387, 0x387, 0x387, 0x387, 0x387, 0x387, 0x3ff, 0x1fe, 0x0fc},
    {0x0e0, 0x1e0, 0x3e0, 0x3e0, 0x1e0, 0x0e0, 0x0e0, 0x0e0, 0x0e0, 0x0e0, 0x0e0, 0x0e0, 0x3f8, 0x3f8, 0x3f8},
    {0x0fc, 0x1fe, 0x3ff, 0x007, 0x007, 0x007, 0x0ff, 0x1fe, 0x3fc, 0x380, 0x380, 0x380, 0x3ff, 0x3ff, 0x3ff},
    {0x0fc, 0x1fe, 0x3ff, 0x007, 0x007, 0x007, 0x3ff, 0x3fe, 0x3ff, 0x007, 0x007, 0x007, 0x3ff, 0x1fe, 0x0fc},
    {0x387, 0x387, 0x387, 0x387, 0x387, 0x387, 0x3ff, 0x3ff, 0x3ff, 0x007, 0x007, 0x007, 0x007, 0x007, 0x007},
    {0x3ff, 0x3ff, 0x3ff, 0x380, 0x380, 0x380, 0x3fc, 0x3fe, 0x3ff, 0x007, 0x007, 0x007, 0x3ff, 0x1fe, 0x0fc},
    {0x0fc, 0x1fe, 0x3ff, 0x380, 0x380, 0x380, 0x3fc, 0x3fe, 0x3ff, 0x387, 0x387, 0x387, 0x3ff, 0x1fe, 0x0fc},
    {0x3ff, 0x3ff, 0x3ff, 0x007, 0x007, 0x007, 0x007, 0x007, 0x00e, 0x00e, 0x01c, 0x01c, 0x01c, 0x038, 0x038},
    {0x0fc, 0x1fe, 0x3ff, 0x387, 0x387, 0x387, 0x3ff, 0x1fe, 0x3ff, 0x387, 0x387, 0x387, 0x3ff, 0x1fe, 0x0fc},
    {0x0fc, 0x1fe, 0x3ff, 0x387, 0x387, 0x387, 0x3ff, 0x1ff, 0x0ff, 0x007, 0x007, 0x007, 0x3ff, 0x1fe, 0x0fc},
};
int cv_num_w(int n, int scale) {
    int w = 0;
    do { w += (n % 10 == 1 ? 7 : 10) + 2; n /= 10; } while (n > 0);
    return (w - 2) * scale;
}
void cv_num(Canvas *c, int x, int y, int n, uint8_t col, int scale) {
    if (n < 0) n = 0;
    int rx = x + cv_num_w(n, scale);
    do {
        int d = n % 10;
        rx -= (d == 1 ? 7 : 10) * scale;
        for (int j = 0; j < 15; j++) {
            uint32_t b = (uint32_t)NUMG[d][j] << 22;
            for (int i = 0; b;) {   // 켜진 구간 단위로 긋는다
                int z = __builtin_clz(b); i += z; b <<= z;
                int o = __builtin_clz(~b);
                cv_rect(c, rx + i * scale, y + j * scale, o * scale, scale, col);
                i += o; b <<= o;
            }
        }
        rx -= 2 * scale;
        n /= 10;
    } while (n > 0);
}

// 왼쪽이 곧고 오른쪽 끝만 비스듬한 띠. 뒤에 가는 줄 하나가 따라온다 (유니폼 옆선)
void cv_sash(Canvas *c, int x, int y, int w, int h, uint8_t col, uint8_t trail) {
    for (int j = 0; j < h; j++) {
        int e = (h - 1 - j) / 2;
        cv_rect(c, x, y + j, w + e, 1, col);
        if (trail) cv_rect(c, x + w + e + 2, y + j, 2, 1, trail);
    }
}

// 머리띠: "제목 — 설명" 을 갈라 제목은 팀 색 사선 띠에, 설명은 옆에. 아래에 흰 코트 선
void cv_title(Canvas *c, const Font *f, int h, const char *s, uint8_t tc, uint8_t ink, int right) {
    static const char *const SEP[4] = {"  (", " — ", "  ·  ", " · "};
    const char *cut = 0;
    int skip = 0;
    for (int i = 0; i < 4; i++) {
        const char *p = strstr(s, SEP[i]);
        if (p && (!cut || p < cut)) { cut = p; skip = (int)strlen(SEP[i]) - (i == 0); }   // 괄호는 설명 쪽에 남긴다
    }
    char t[64];
    int n = cut ? (int)(cut - s) : (int)strlen(s);
    if (n > 63) n = 63;
    memcpy(t, s, n); t[n] = 0;
    int w = text_w(f, t) + 11;
    cv_sash(c, 0, 0, w, h, tc, tc);
    cv_text(c, f, 6, (h - 12) / 2, t, ink, 0);
    if (cut) cv_text(c, &FONT_COND, w + h / 2 + 9, (h - 12) / 2, cut + skip, C_WHITE, right - (w + h / 2 + 9));
    cv_rect(c, 0, h, 256, 1, C_LINE);
}

// 칸으로 나뉜 게이지: 4픽셀 칸 + 1픽셀 틈. v 는 0~w 사이의 채운 길이
void cv_gauge(Canvas *c, int x, int y, int w, int h, int v, uint8_t col, uint8_t back) {
    if (v > w) v = w;
    for (int i = 0; i < w; i += 5) {
        int cw = w - i < 4 ? w - i : 4, on = v - i < 0 ? 0 : (v - i > cw ? cw : v - i);
        if (on) cv_rect(c, x + i, y, on, h, col);
        if (on < cw) cv_rect(c, x + i + on, y, cw - on, h, back);
    }
}

// 위에서 본 코트를 옅은 선으로 (판이 빈 곳의 바탕): 옆으로 누운 전체 코트, 가운데가 네트, 양쪽이 3m 선
void cv_court_bg(Canvas *c, int x, int y, int w, int h, uint8_t col) {
    cv_frame(c, x, y, w, h, col);
    cv_rect(c, x + w / 2 - 1, y - 4, 2, h + 8, col);
    cv_rect(c, x + w / 3, y, 1, h, col);
    cv_rect(c, x + w - w / 3, y, 1, h, col);
}

// 9x9 도트 아이콘
static const uint16_t ICONG[IC_COUNT][9] = {
    {0x038, 0x0d6, 0x092, 0x193, 0x1ef, 0x139, 0x092, 0x0d6, 0x038},   // 공
    {0x000, 0x00e, 0x00a, 0x1fe, 0x1ff, 0x07b, 0x07b, 0x03f, 0x01e},   // 호각
    {0x0fe, 0x1ff, 0x1ff, 0x155, 0x1ff, 0x0fe, 0x030, 0x060, 0x000},   // 말풍선
    {0x070, 0x088, 0x104, 0x104, 0x104, 0x08c, 0x07e, 0x007, 0x003},   // 돋보기
    {0x010, 0x018, 0x01c, 0x1fe, 0x1ff, 0x1fe, 0x01c, 0x018, 0x010},   // 화살표
    {0x000, 0x110, 0x198, 0x1dc, 0x1fe, 0x1dc, 0x198, 0x110, 0x000},   // 빨리 감기
    {0x1ff, 0x111, 0x155, 0x111, 0x1ff, 0x111, 0x155, 0x111, 0x1ff},   // 작전판
    {0x000, 0x10c, 0x18c, 0x1cc, 0x1ec, 0x1cc, 0x18c, 0x10c, 0x000},   // 건너뛰기
    {0x1ff, 0x155, 0x1ff, 0x183, 0x183, 0x183, 0x1ff, 0x155, 0x1ff},   // 필름
    {0x000, 0x001, 0x003, 0x006, 0x10c, 0x198, 0x0f0, 0x060, 0x000},   // 체크
};
void cv_icon(Canvas *c, int x, int y, int k, uint8_t col) {
    for (int j = 0; j < 9; j++) {
        uint32_t b = (uint32_t)ICONG[k][j] << 23;
        while (b) { int i = __builtin_clz(b); cv_dot(c, x + i, y + j, col); b &= ~(0x80000000u >> i); }
    }
}
// 팀 색 위에 올릴 글자색: 밝은 팀 색(주황·노랑)이면 검정
uint8_t cv_ink(const uint8_t rgb[3]) { return rgb[0] * 3 + rgb[1] * 6 + rgb[2] > 1500 ? C_BLACK : C_WHITE; }
