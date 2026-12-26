#!/usr/bin/env python3
"""장면 배경(art/src/bg_*.png) → 256x192 8bpp (source/bg_data.c/.h)
   python3 tools/mkbg.py

팔레트 현실 (docs/UI_DESIGN.md 8.6): 위 화면 팔레트 64~255 는 얼굴이 나눠 쓴다.
  RICH: 얼굴이 없는 화면(허브·타이틀)  — 120색, 인덱스 64~183 에 올린다
  LITE: 얼굴이 있는 화면(대사·프로필)  — 28색, 인덱스 32~59 (공통 색 0~31 은 건드리지 않는다)
이름 → 번호: BGI_GYM, BGI_OFFICE, BGI_LOCKER (view.h 의 BG_* 와 같은 순서가 아니어도 view.c 가 대응시킨다)
"""
import os
import lz10
import numpy as np
from PIL import Image, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "art/src")
NAMES = ["gym", "office", "locker", "title"]
W, H = 256, 192
NRICH, NLITE = 120, 28
NUI = 56            # 하단 화면 배경: 56색 × 밝기 3단계 (원본 / 유리 1 / 유리 2) = 팔레트 64~231


def c15(r, g, b):
    return (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)


def prep(name):
    im = Image.open(os.path.join(SRC, f"bg_{name}.png")).convert("RGB")
    w, h = im.size
    # Gemini 워터마크(오른쪽 아래 별): 왼쪽 같은 높이의 조각으로 덮는다
    bx0, by0, bx1, by1 = int(w * 0.925), int(h * 0.93), int(w * 0.99), int(h * 0.99)
    patch = im.crop((bx0 - (bx1 - bx0) - 8, by0, bx0 - 8, by1))
    im.paste(patch, (bx0, by0))
    # 4:3 로 맞춰 자르고 축소
    tw = h * 4 // 3
    left = (w - tw) // 2 if tw < w else 0
    im = im.crop((left, 0, left + min(tw, w), h)).resize((W, H), Image.LANCZOS)
    return im


def quant(im, n, dim=1.0):
    if dim != 1.0:
        im = im.point(lambda v: int(v * dim))
    q = im.quantize(colors=n, method=Image.Quantize.MEDIANCUT, kmeans=4, dither=Image.Dither.NONE)
    pal = (q.getpalette() or [])[:n * 3]
    pal += [0] * (n * 3 - len(pal))
    return list(q.getdata()), [c15(pal[i * 3], pal[i * 3 + 1], pal[i * 3 + 2]) for i in range(n)], q.convert("RGB")


def ui_bottom():
    """하단 화면 배경: 태블릿 틀을 잘라 내고 256x192, 56색 + 어둡게 한 두 벌의 팔레트 (반투명 패널은 인덱스에 56 을 더해 흉내 낸다)"""
    im = Image.open(os.path.join(SRC, "ui_bottom.png")).convert("RGB")
    w, h = im.size
    mx, my = int(w * 0.045), int(h * 0.05)
    im = im.crop((mx, my, w - mx, h - my)).resize((W, H), Image.LANCZOS)
    q = im.quantize(colors=NUI, method=Image.Quantize.MEDIANCUT, kmeans=4, dither=Image.Dither.NONE)
    pal = (q.getpalette() or [])[:NUI * 3]
    pal += [0] * (NUI * 3 - len(pal))
    sets = []
    for k in (1.45, 0.8, 0.46):
        sets.append([c15(min(255, int(pal[i * 3] * k)), min(255, int(pal[i * 3 + 1] * k)), min(255, int(pal[i * 3 + 2] * k * (1.0 if k > 1.2 else 1.08)))) for i in range(NUI)])
    return list(q.getdata()), sets, q.convert("RGB")


ARENA_N = 192      # 경기 화면 관중석: 팔레트 64~255 (경기 중에는 얼굴 컷이 없다)
ARENA_WALL = 120   # 관중석 아랫단이 오는 캔버스 높이 = 코트 끝 벽 (view.c ARENA_OFF 와 맞물린다). 그 아래는 3D 바닥이 덮는다


# 경기장마다 관중석 그림 (view.h VENUE_* 순서). 그림이 없는 곳은 중립 경기장 그림을 색만 바꿔 쓴다 (view.c VENUE light)
VENUES = ["arena3", "rbt", "pnk", "grn", "stw", "hge", "pn2", "hbu", "fin", "pas"]
VENUE_DIR = os.environ.get("VENUE_DIR", SRC)   # 시안을 볼 때만 다른 폴더


def venue_file(k):
    return os.path.join(SRC, "bg_arena3.png") if k == 0 else os.path.join(VENUE_DIR, ("venue_" if VENUE_DIR == SRC else "") + VENUES[k] + ".png")


def bench_bottom(im):
    """관중석 아랫단: 맨 아래의 무늬 없는 벽이 시작되는 줄 (그림마다 몇 픽셀씩 다르다)"""
    a = np.asarray(im.convert("L")).astype(float)
    y = im.height - 8
    while y > im.height * .8 and a[y].std() < 4:
        y -= 1
    return y + 1


def arena_strip(k=0):
    """관중석 띠: 정면으로 그린 관중석(bg_arena3, 2026-12-22 사용자가 고른 시안 A). 그림 속 벽은 잘라 관중석이 3D 벽 바로 위에 오게 하고, 선수가 떠 보이게 조금만 누른다"""
    im = Image.open(venue_file(k)).convert("RGB")
    return im.crop((0, 0, im.width, 928 if k == 0 else bench_bottom(im))).point(lambda v: int(v * .92))


def arena(k=0):
    im = arena_strip(k)
    h = im.height * W // im.width
    a = np.asarray(im.resize((W, h), Image.LANCZOS)).astype(float)
    a = a[-ARENA_WALL:]; h = len(a)                                   # 벽보다 높으면 위(천장)를 자른다
    y0, f = ARENA_WALL - h, 14
    cv = np.zeros((H, W, 3))
    cv[:] = a[:3].mean((0, 1)) * .9                                   # 관중석 위: 어두운 천장
    cv[y0:ARENA_WALL] = a
    t = np.linspace(0, 1, f)[:, None, None]
    cv[y0:y0 + f] = cv[0, 0] * (1 - t) + cv[y0:y0 + f] * t
    cv[ARENA_WALL:] = (28, 44, 88) if k == 0 else a[-3:].mean((0, 1)) * .6   # 광고판 이음매로 비치는 색
    q = Image.fromarray(cv.astype("uint8")).quantize(colors=ARENA_N, method=Image.Quantize.MEDIANCUT, kmeans=4, dither=Image.Dither.NONE)
    pal = (q.getpalette() or [])[:ARENA_N * 3]
    pal += [0] * (ARENA_N * 3 - len(pal))
    return list(q.getdata()), [c15(pal[i * 3], pal[i * 3 + 1], pal[i * 3 + 2]) for i in range(ARENA_N)], q.convert("RGB")


def main():
    names = [n for n in NAMES if os.path.exists(os.path.join(SRC, f"bg_{n}.png"))]
    h = ["// 자동 생성: tools/mkbg.py (art/src/bg_*.png)", "#pragma once", "#include <stdint.h>", "",
         f"#define BGI_W {W}", f"#define BGI_H {H}", f"#define BGI_NRICH {NRICH}", f"#define BGI_NLITE {NLITE}",
         "enum { " + ", ".join("BGI_" + n.upper() for n in names) + ", BGI_COUNT };",
         "extern const uint8_t BGI_RICH_PIX[BGI_COUNT][BGI_W * BGI_H];",
         "extern const uint16_t BGI_RICH_PAL[BGI_COUNT][BGI_NRICH];",
         "extern const uint8_t BGI_LITE_PIX[BGI_COUNT][BGI_W * BGI_H];",
         "extern const uint16_t BGI_LITE_PAL[BGI_COUNT][BGI_NLITE];"]
    c = ["// 자동 생성: tools/mkbg.py", '#include "bg_data.h"', ""]
    prev = []
    for kind, n, dim in (("RICH", NRICH, 1.0), ("LITE", NLITE, 0.85)):
        pixs, pals = [], []
        for nm in names:
            pix, pal, pv = quant(prep(nm), n, dim)
            pixs.append(pix)
            pals.append(pal)
            prev.append(pv)
        c.append(f"const uint8_t BGI_{kind}_PIX[BGI_COUNT][BGI_W * BGI_H] __attribute__((aligned(4))) = {{")
        for pix in pixs:
            c.append("    {")
            for k in range(0, len(pix), 64):
                c.append("        " + ",".join(str(v) for v in pix[k:k + 64]) + ",")
            c.append("    },")
        c.append("};")
        c.append(f"const uint16_t BGI_{kind}_PAL[BGI_COUNT][BGI_N{kind}] = {{")
        for pal in pals:
            c.append("    {" + ",".join(str(v) for v in pal) + "},")
        c.append("};")
    h += [f"#define ARENA_N {ARENA_N}", f"#define ARENA_COUNT {len(VENUES)}", "extern const uint8_t ARENA_LZ[];   // 경기장마다 LZ77 압축 (view.c 가 경기 시작 때 하나만 푼다)",
          "extern const uint32_t ARENA_LZ_OFF[ARENA_COUNT];", "extern const uint16_t ARENA_PAL[ARENA_COUNT][ARENA_N];", "extern const uint8_t ARENA_OWN[ARENA_COUNT];   // 자기 그림이 있나"]
    blob, off, pals, own, done = bytearray(), [], [], [], {}
    for k, nm in enumerate(VENUES):
        src = k if os.path.exists(venue_file(k)) else 0
        if src not in done:
            apix, apal, aprev = arena(src)
            aprev.save(os.path.join(ROOT, "gfx/arena_preview.png" if src == 0 else f"gfx/venue_{nm}_preview.png"))
            while len(blob) % 4:
                blob.append(0)
            done[src] = (len(blob), apal)
            blob += lz10.compress(bytes(apix))
        off.append(done[src][0]); pals.append(done[src][1]); own.append(int(src == k))
    c.append(f"const uint8_t ARENA_LZ[{len(blob)}] __attribute__((aligned(4))) = {{")
    for k in range(0, len(blob), 64):
        c.append("    " + ",".join(str(v) for v in blob[k:k + 64]) + ",")
    c.append("};")
    c.append("const uint32_t ARENA_LZ_OFF[ARENA_COUNT] = {" + ",".join(map(str, off)) + "};")
    c.append("const uint8_t ARENA_OWN[ARENA_COUNT] = {" + ",".join(map(str, own)) + "};")
    c.append("const uint16_t ARENA_PAL[ARENA_COUNT][ARENA_N] = {" + ",".join("{" + ",".join(map(str, p)) + "}" for p in pals) + "};")
    print(f"경기장 그림 {len(done)}장, 압축 {len(blob)} 바이트")
    upix, usets, uprev = ui_bottom()
    h += [f"#define UIBG_N {NUI}", "extern const uint8_t UIBG_PIX[BGI_W * BGI_H];", "extern const uint16_t UIBG_PAL[3][UIBG_N];"]
    c.append("const uint8_t UIBG_PIX[BGI_W * BGI_H] __attribute__((aligned(4))) = {")
    for k in range(0, len(upix), 64):
        c.append("    " + ",".join(str(v) for v in upix[k:k + 64]) + ",")
    c.append("};")
    c.append("const uint16_t UIBG_PAL[3][UIBG_N] = {")
    for sset in usets:
        c.append("    {" + ",".join(str(v) for v in sset) + "},")
    c.append("};")
    uprev.save(os.path.join(ROOT, "gfx/ui_bottom_preview.png"))
    open(os.path.join(ROOT, "source/bg_data.h"), "w").write("\n".join(h) + "\n")
    open(os.path.join(ROOT, "source/bg_data.c"), "w").write("\n".join(c) + "\n")
    sheet = Image.new("RGB", (W * len(names), H * 2), (30, 30, 30))
    for i, pv in enumerate(prev):
        sheet.paste(pv, ((i % len(names)) * W, (i // len(names)) * H))
    os.makedirs(os.path.join(ROOT, "gfx"), exist_ok=True)
    sheet.save(os.path.join(ROOT, "gfx/bg_preview.png"))
    print("배경", names)


if __name__ == "__main__":
    main()
