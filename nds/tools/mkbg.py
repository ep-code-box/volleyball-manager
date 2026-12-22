#!/usr/bin/env python3
"""장면 배경(art/src/bg_*.png) → 256x192 8bpp (source/bg_data.c/.h)
   python3 tools/mkbg.py

팔레트 현실 (docs/UI_DESIGN.md 8.6): 위 화면 팔레트 64~255 는 얼굴이 나눠 쓴다.
  RICH: 얼굴이 없는 화면(허브·타이틀)  — 120색, 인덱스 64~183 에 올린다
  LITE: 얼굴이 있는 화면(대사·프로필)  — 28색, 인덱스 32~59 (공통 색 0~31 은 건드리지 않는다)
이름 → 번호: BGI_GYM, BGI_OFFICE, BGI_LOCKER (view.h 의 BG_* 와 같은 순서가 아니어도 view.c 가 대응시킨다)
"""
import os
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


def arena_strip():
    """관중석 띠. 원본(bg_arena2)은 비스듬한 구도라 정면 카메라에서 기울어 보였다 (2026-12-22 사용자 "배경 엉망")
    → 관중석 단과 나란한 네 변을 잡아 정면으로 펴고, 광고판은 잘라 내고, 남색으로 눌러 선수가 떠 보이게 한다"""
    im = Image.open(os.path.join(SRC, "bg_arena2.png")).convert("RGB")
    s, ow, oh = im.width / 800, 1024, 440
    quad = [(215, 232), (215, 408), (795, 436), (795, 150)]   # 왼위·왼아래·오른아래·오른위 (폭 800 기준)
    st = im.transform((ow, oh), Image.QUAD, [c * s for p in quad for c in p], Image.BICUBIC).filter(ImageFilter.GaussianBlur(2.2))
    a = np.asarray(st).astype(float) / 255
    lo, hi = np.array([13, 20, 44]) / 255, np.array([84, 102, 150]) / 255
    t = np.clip((a @ [.3, .59, .11] - .08) / .75, 0, 1)[..., None]
    out = (lo + (hi - lo) * t) * .84 + (a * .7) * .16                 # 원래 색은 조금만 남긴다
    out *= .62 + .38 * np.clip(np.linspace(0, 1, oh)[:, None, None] * 1.6, 0, 1)   # 위로 갈수록 어둡게
    return Image.fromarray((np.clip(out, 0, 1) * 255).astype("uint8"))


def arena():
    im = arena_strip()
    h = im.height * W // im.width
    a = np.asarray(im.resize((W, h), Image.LANCZOS)).astype(float)
    y0, f = ARENA_WALL - h, 14
    cv = np.zeros((H, W, 3))
    cv[:] = a[:3].mean((0, 1)) * .9                                   # 관중석 위: 어두운 천장
    cv[y0:ARENA_WALL] = a
    k = np.linspace(0, 1, f)[:, None, None]
    cv[y0:y0 + f] = cv[0, 0] * (1 - k) + cv[y0:y0 + f] * k
    cv[ARENA_WALL:] = (28, 44, 88)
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
    apix, apal, aprev = arena()
    h += [f"#define ARENA_N {ARENA_N}", "extern const uint8_t ARENA_PIX[BGI_W * BGI_H];", "extern const uint16_t ARENA_PAL[ARENA_N];"]
    c.append("const uint8_t ARENA_PIX[BGI_W * BGI_H] __attribute__((aligned(4))) = {")
    for k in range(0, len(apix), 64):
        c.append("    " + ",".join(str(v) for v in apix[k:k + 64]) + ",")
    c.append("};")
    c.append("const uint16_t ARENA_PAL[ARENA_N] = {" + ",".join(str(v) for v in apal) + "};")
    aprev.save(os.path.join(ROOT, "gfx/arena_preview.png"))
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
