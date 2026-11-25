#!/usr/bin/env python3
"""타이틀 로고 (도트 로고: Galmuri 3배 + 기울임 + 금색 그라데이션 + 남색 테두리 + 붉은 입체 그림자 + 흰 스티커 테두리)
   python3 tools/mklogo.py  →  source/logo_data.c/.h, gfx/logo_preview.png
위 화면 팔레트 LOGO_PAL0~ (타이틀 배경은 64~183 을 쓴다)
"""
import os, sys
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mkfont import parse_bdf

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TITLE, SUB = "스파이크 매니저", "리부트 배구단의 1년"
S = 3            # 확대 배수
PAL0 = 184


def ascent(path):
    for l in open(os.path.join(ROOT, path), encoding="utf-8", errors="ignore"):
        if l.startswith("FONT_ASCENT"):
            return int(l.split()[1])
    return 9


def text_mask(text, path, kern=0):
    g = parse_bdf(path)
    asc = ascent(path)
    adv = lambda ch: g[ord(ch)][0] + (kern if ch != " " else kern * 2)
    w = sum(adv(ch) for ch in text)
    h = asc + 3
    m = [[0] * w for _ in range(h)]
    x = 0
    for ch in text:
        dw, (bw, bh, xo, yo), bm = g[ord(ch)]
        top = asc - (bh + yo)
        for j, row in enumerate(bm):
            bits = int(row, 16)
            nb = len(row) * 4
            for i in range(bw):
                if bits >> (nb - 1 - i) & 1:
                    yy, xx = top + j, x + xo + i
                    if 0 <= yy < h and 0 <= xx < w:
                        m[yy][xx] = 1
        x += adv(ch)
    return m


def grow(m, r, diamond=True):
    h, w = len(m), len(m[0])
    o = [[0] * w for _ in range(h)]
    for y in range(h):
        for x in range(w):
            if m[y][x]:
                for dy in range(-r, r + 1):
                    for dx in range(-r, r + 1):
                        if diamond and abs(dx) + abs(dy) > r:
                            continue
                        if 0 <= y + dy < h and 0 <= x + dx < w:
                            o[y + dy][x + dx] = 1
    return o


def main():
    base = text_mask(TITLE, "fonts/Galmuri11.bdf", kern=-1)
    bh, bw = len(base), len(base[0])
    PAD = 8
    H = bh * S + 2 * PAD
    shear = (bh * S) // 6
    W = bw * S + shear + 2 * PAD
    M = [[0] * W for _ in range(H)]
    for y in range(bh * S):
        for x in range(bw * S):
            if base[y // S][x // S]:
                M[y + PAD][x + PAD + (bh * S - 1 - y) // 6] = 1
    # 획을 굵게: 아래로 1, 오른쪽으로 1 (단, 오른쪽 2칸이 비어 있어야 — ㅐ·ㅔ 사이 틈이 막히지 않게)
    G = [row[:] for row in M]
    for y in range(H):
        for x in range(W - 2):
            if M[y][x] and not M[y][x + 2]:
                G[y][x + 1] = 1
    for y in range(H - 1):
        for x in range(W):
            if M[y][x]:
                G[y + 1][x] = 1
    M = G
    out = grow(M, 2)
    rim = grow(out, 1)
    shadow = [[0] * W for _ in range(H)]
    for k in (1, 2, 3):
        for y in range(H - k):
            for x in range(W - k):
                if out[y][x]:
                    shadow[y + k][x + k] = 1
    rim2 = grow(shadow, 1)
    ys = [y for y in range(H) if any(M[y])]
    y0, y1 = min(ys), max(ys)
    grad = [(255, 255, 214), (255, 238, 140), (255, 214, 82), (255, 176, 40), (255, 132, 30), (240, 96, 30)]
    NAVY, SHAD, WHITE, HI = (24, 30, 62), (120, 22, 40), (255, 255, 255), (255, 255, 250)
    img = Image.new("RGBA", (W, H + 20), (0, 0, 0, 0))
    px = img.load()
    for y in range(H):
        for x in range(W):
            if M[y][x]:
                t = (y - y0) / max(1, y1 - y0)
                c = grad[min(len(grad) - 1, int(t * len(grad)))]
                if y <= y0 + 1:
                    c = HI                                   # 글자 맨 윗줄만 빛
                px[x, y] = c + (255,)
            elif out[y][x]:
                px[x, y] = NAVY + (255,)
            elif shadow[y][x]:
                px[x, y] = SHAD + (255,)
            elif rim[y][x] or rim2[y][x]:
                px[x, y] = WHITE + (255,)
    # 부제 띠: 산호색 리본(양 끝 홈) + 흰 글씨
    sub = text_mask(SUB, "fonts/Galmuri11-Condensed.bdf")
    sw, sh = len(sub[0]), len(sub)
    rw, rh = sw + 24, 13
    rx, ry = (W - rw) // 2 + 4, H - 6
    CORAL, CORAL_D = (236, 86, 92), (150, 40, 56)
    for y in range(rh):
        for x in range(rw):
            notch = 4 - abs(y - rh // 2) * 4 // (rh // 2 + 1)
            if x < notch or x >= rw - notch:
                continue
            c = CORAL if y < rh - 2 else CORAL_D
            if y == 0:
                c = (255, 150, 150)
            px[rx + x, ry + y] = c + (255,)
    for y in range(sh):
        for x in range(sw):
            if sub[y][x]:
                px[rx + 12 + x, ry + y] = WHITE + (255,)
    # 투명 가장자리 잘라내기
    img = img.crop(img.getbbox())
    W, H = img.size
    rgb = Image.new("RGB", img.size, (0, 0, 0))
    rgb.paste(img, mask=img.split()[3])
    q = rgb.quantize(colors=31, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    pal = q.getpalette()[:31 * 3]
    alpha = img.split()[3].load()
    qi = q.load()
    pix = [0 if alpha[x, y] < 128 else qi[x, y] + 1 for y in range(H) for x in range(W)]
    n = max(pix)
    c15 = lambda r, g, b: (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)
    h = ["// tools/mklogo.py 가 만든다 — 손으로 고치지 말 것", "#pragma once", "#include <stdint.h>",
         f"#define LOGO_W {W}", f"#define LOGO_H {H}", f"#define LOGO_PAL0 {PAL0}", f"#define LOGO_N {n}",
         "extern const uint8_t LOGO_PIX[LOGO_W * LOGO_H];   // 0 = 투명, k = 팔레트 LOGO_PAL0 + k - 1",
         "extern const uint16_t LOGO_PAL[LOGO_N];"]
    c = ['#include "logo_data.h"', "const uint8_t LOGO_PIX[LOGO_W * LOGO_H] = {"]
    for k in range(0, len(pix), 64):
        c.append("    " + ",".join(map(str, pix[k:k + 64])) + ",")
    c.append("};")
    c.append("const uint16_t LOGO_PAL[LOGO_N] = {" + ",".join(str(c15(*pal[i * 3:i * 3 + 3])) for i in range(n)) + "};")
    open(os.path.join(ROOT, "source/logo_data.h"), "w").write("\n".join(h) + "\n")
    open(os.path.join(ROOT, "source/logo_data.c"), "w").write("\n".join(c) + "\n")
    prev = Image.new("RGB", (W, H), (60, 90, 140))
    prev.paste(img, mask=img.split()[3])
    os.makedirs(os.path.join(ROOT, "gfx"), exist_ok=True)
    prev.resize((W * 3, H * 3), Image.NEAREST).save(os.path.join(ROOT, "gfx/logo_preview.png"))
    print("로고", W, H, n, "색")


if __name__ == "__main__":
    main()
