#!/usr/bin/env python3
"""UI 틀(패널·버튼·칸) 그림 → 9분할 조각 (source/ui_skin.c/.h)
   python3 tools/mkui.py

원본: art/ui/*.png (FLUX klein으로 뽑은 UI 시트, 흰 배경)
SKINS 의 각 항목: 시트에서 한 조각을 잘라 → design_w 폭으로 줄이고 → 모서리 k 픽셀씩 9분할.
조각 값: 0 = 투명(아래 그림 그대로), 1 = 안쪽 채움(그릴 때 색을 고른다), 2.. = 하단 팔레트 SKIN_PAL0+(v-2)
안쪽 채움: 조각 가운데 색과 비슷한 연결 영역 — 흰 안쪽을 게임의 어두운 패널색으로 바꿔 흰 글자가 읽히게 한다
팔레트: 아래 화면 232~254 (64~231 은 하단 배경 3벌이 쓴다)
"""
import os
from collections import deque
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "art/ui")
PAL0, NPAL = 232, 23

# 이름, 원본, (x, y, w, h) 원본 좌표, 줄인 폭, 모서리 k
SKINS = [
    ("PANEL", "kit_2_seed_2.png", (707, 63, 250, 372), 64, 9),   # 금색 제목줄 창 → 선수 카드·작전판
    ("BOX",   "kit_1_seed_1.png", (86, 73, 522, 360), 96, 9),    # 산호색 윗줄 대화창 → 문자중계·대사
    ("BTN",   "kit_2_seed_2.png", (84, 603, 296, 100), 60, 9),   # 산호+금 테 알약 버튼
    ("SLOT",  "kit_2_seed_2.png", (734, 492, 222, 213), 14, 4),  # 금 테 네모 칸 → 아이콘·작은 선택지
]


def is_bg(p):
    r, g, b = p[:3]
    return min(r, g, b) > 228 and max(r, g, b) - min(r, g, b) < 18


def interior_mask(im):
    """가운데 색과 비슷한 연결 영역 (원본 해상도)"""
    w, h = im.size
    px = im.load()
    c0 = px[w // 2, h // 2]
    seen = bytearray(w * h)
    q = deque([(w // 2, h // 2)])
    seen[h // 2 * w + w // 2] = 1
    while q:
        x, y = q.popleft()
        for nx, ny in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
            if 0 <= nx < w and 0 <= ny < h and not seen[ny * w + nx]:
                p = px[nx, ny]
                if sum(abs(p[i] - c0[i]) for i in range(3)) < 60:
                    seen[ny * w + nx] = 1
                    q.append((nx, ny))
    m = Image.new("L", (w, h))
    m.putdata([255 if v else 0 for v in seen])
    return m


def bg_mask(im):
    """바깥 흰 배경·옅은 그림자: 가장자리에서 이어진 밝은 픽셀"""
    w, h = im.size
    px = im.load()
    seen = bytearray(w * h)
    q = deque()
    for x in range(w):
        for y in (0, h - 1):
            q.append((x, y))
    for y in range(h):
        for x in (0, w - 1):
            q.append((x, y))
    for x, y in q:
        seen[y * w + x] = 1
    while q:
        x, y = q.popleft()
        for nx, ny in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
            if 0 <= nx < w and 0 <= ny < h and not seen[ny * w + nx]:
                r, g, b = px[nx, ny][:3]
                if min(r, g, b) > 185 and max(r, g, b) - min(r, g, b) < 30:   # 흰 배경 + 회색 그림자
                    seen[ny * w + nx] = 1
                    q.append((nx, ny))
    m = Image.new("L", (w, h))
    m.putdata([255 if v else 0 for v in seen])
    return m


def build(name, src, box, dw, k):
    im = Image.open(os.path.join(SRC, src)).convert("RGB")
    x, y, w, h = box
    im = im.crop((x, y, x + w, y + h))
    inner, outer = interior_mask(im), bg_mask(im)
    dh = max(2 * k + 1, round(h * dw / w))
    sm = im.resize((dw, dh), Image.LANCZOS)
    inn = inner.resize((dw, dh), Image.BILINEAR)
    out = outer.resize((dw, dh), Image.BILINEAR)
    # 9분할: 모서리 k, 가운데 한 줄·한 칸
    xs = list(range(k)) + [dw // 2] + list(range(dw - k, dw))
    ys = list(range(k)) + [dh // 2] + list(range(dh - k, dh))
    cells = []   # (rgb or None, kind)
    for yy in ys:
        for xx in xs:
            if out.getpixel((xx, yy)) > 140:
                cells.append(("T", None))
            elif inn.getpixel((xx, yy)) > 140:
                cells.append(("F", None))
            else:
                cells.append(("C", sm.getpixel((xx, yy))))
    return name, k, cells


def main():
    skins = [build(*s) for s in SKINS]
    # 모든 틀의 색을 한 팔레트로
    cols = [c for _, _, cells in skins for t, c in cells if t == "C"]
    strip = Image.new("RGB", (len(cols), 1))
    strip.putdata(cols)
    q = strip.quantize(colors=NPAL, method=Image.Quantize.MEDIANCUT, kmeans=4, dither=Image.Dither.NONE)
    pal = (q.getpalette() or [])[:NPAL * 3]
    pal += [0] * (NPAL * 3 - len(pal))
    idx = list(q.getdata())
    c15 = lambda r, g, b: (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)

    h = ["// tools/mkui.py 가 만든다 — 손으로 고치지 말 것", "#pragma once", "#include <stdint.h>",
         f"#define SKIN_PAL0 {PAL0}", f"#define SKIN_NPAL {NPAL}",
         "typedef struct Skin { uint8_t k; const uint8_t *px; } Skin;   // px: (2k+1)^2, 0 투명 1 채움 2.. 팔레트",
         "extern const uint16_t SKIN_PAL[SKIN_NPAL];"]
    c = ['#include "ui_skin.h"', "const uint16_t SKIN_PAL[SKIN_NPAL] = {" +
         ",".join(str(c15(pal[i * 3], pal[i * 3 + 1], pal[i * 3 + 2])) for i in range(NPAL)) + "};"]
    prev = []
    j = 0
    for name, k, cells in skins:
        n = 2 * k + 1
        vals = []
        for t, col in cells:
            if t == "T":
                vals.append(0)
            elif t == "F":
                vals.append(1)
            else:
                vals.append(2 + idx[j]); j += 1
        c.append(f"static const uint8_t PX_{name}[{n * n}] = {{" + ",".join(map(str, vals)) + "};")
        c.append(f"const Skin SKIN_{name} = {{{k}, PX_{name}}};")
        h.append(f"extern const Skin SKIN_{name};")
        prev.append((name, k, vals))
    open(os.path.join(ROOT, "source/ui_skin.h"), "w").write("\n".join(h) + "\n")
    open(os.path.join(ROOT, "source/ui_skin.c"), "w").write("\n".join(c) + "\n")

    # 미리보기: 여러 크기로 늘려 본 모습 (채움 = 어두운 남색, 투명 = 체크무늬)
    rgb = [(pal[i * 3], pal[i * 3 + 1], pal[i * 3 + 2]) for i in range(NPAL)]
    sizes = [(40, 20), (60, 23), (120, 60), (250, 126)]
    sheet = Image.new("RGB", (560, 160 * len(prev)), (50, 60, 50))
    for r, (name, k, vals) in enumerate(prev):
        ox = 4
        for (w, hh) in sizes:
            w, hh = max(w, 2 * k + 1), max(hh, 2 * k + 1)
            for yy in range(hh):
                sy = yy if yy < k else (2 * k - (hh - 1 - yy) if yy >= hh - k else k)
                for xx in range(w):
                    sx = xx if xx < k else (2 * k - (w - 1 - xx) if xx >= w - k else k)
                    v = vals[sy * (2 * k + 1) + sx]
                    if v == 1:
                        sheet.putpixel((ox + xx, r * 160 + 4 + yy), (0x1d, 0x22, 0x34))
                    elif v >= 2:
                        sheet.putpixel((ox + xx, r * 160 + 4 + yy), rgb[v - 2])
            ox += w + 6
    os.makedirs(os.path.join(ROOT, "gfx"), exist_ok=True)
    sheet.resize((sheet.width * 2, sheet.height * 2), Image.NEAREST).save(os.path.join(ROOT, "gfx/ui_skin_preview.png"))
    print("UI 틀", [s[0] for s in skins])


if __name__ == "__main__":
    main()
