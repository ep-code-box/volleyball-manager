#!/usr/bin/env python3
"""타이틀 로고 (매끈한 판): 굵은 제목 글꼴을 4배로 그려 효과를 넣고 줄인다
   python3 tools/mklogo.py [blackhan|dohyeon]  →  source/logo_data.c/.h, gfx/logo_preview_*.png, art/ui/logo.png
효과: 기울임 + 금색 그라데이션 + 윗면 빛 + 남색 테두리 + 붉은 입체 그림자 + 흰 스티커 테두리 + 부제 리본
위 화면 팔레트 LOGO_PAL0~255 (타이틀 배경은 64~183 을 쓴다) — 72색까지
글꼴: fonts/dl/ (SIL OFL 1.1, 구글 폰트 저장소)
"""
import os, sys
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TITLE, SUB = "스파이크 매니저", "리부트 배구단의 1년"
FONTS = {"blackhan": "fonts/dl/blackhansans_BlackHanSans-Regular.ttf", "dohyeon": "fonts/dl/dohyeon_DoHyeon-Regular.ttf"}
K = 4            # 그릴 때 배율
OUT_W = 236      # 최종 폭 (화면 256)
PAL0, NMAX = 184, 72


def dilate(m, r):
    return m.filter(ImageFilter.MaxFilter(2 * r + 1)) if r > 0 else m


def render(font_key):
    font = ImageFont.truetype(os.path.join(ROOT, FONTS[font_key]), 64 * K)
    bb = font.getbbox(TITLE)
    tw, th = bb[2] - bb[0], bb[3] - bb[1]
    pad = 24 * K
    W, H = tw + 2 * pad + th // 5, th + 2 * pad
    m = Image.new("L", (W, H), 0)
    ImageDraw.Draw(m).text((pad - bb[0], pad - bb[1]), TITLE, font=font, fill=255)
    m = m.transform(m.size, Image.AFFINE, (1, 0.18, -0.18 * H * 0.5, 0, 1, 0), Image.BICUBIC)   # 기울임
    box = m.getbbox()
    y0, y1 = box[1], box[3]
    grad = Image.new("RGB", (1, H))
    stops = [(0.0, (255, 252, 214)), (0.35, (255, 226, 110)), (0.6, (255, 190, 50)), (1.0, (240, 100, 28))]
    for y in range(H):
        t = min(1, max(0, (y - y0) / max(1, y1 - y0)))
        for (a, ca), (b, cb) in zip(stops, stops[1:]):
            if a <= t <= b:
                u = (t - a) / (b - a)
                grad.putpixel((0, y), tuple(int(ca[i] + (cb[i] - ca[i]) * u) for i in range(3)))
                break
    grad = grad.resize((W, H))
    shifted = ImageChops.offset(m, 0, 2 * K)
    hi = ImageChops.subtract(m, shifted).point(lambda v: 255 if v > 100 else 0).filter(ImageFilter.GaussianBlur(K * 0.6))
    outline = dilate(m, 3 * K)
    shadow = Image.new("L", (W, H), 0)
    for k in range(1, 5 * K + 1):
        shadow = ImageChops.lighter(shadow, ImageChops.offset(outline, k // 2, k))
    rim = dilate(ImageChops.lighter(outline, shadow), 2 * K)
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    img.paste((255, 255, 255, 255), mask=rim)
    img.paste((116, 20, 44, 255), mask=shadow)
    img.paste((22, 28, 64, 255), mask=outline)
    img.paste(grad, mask=m)
    img.paste((255, 255, 245), mask=hi.point(lambda v: int(v * 0.85)))
    img = img.crop(img.getbbox())
    # 부제 리본 (양 끝 홈)
    sf = ImageFont.truetype(os.path.join(ROOT, FONTS[font_key]), 19 * K)
    sb = sf.getbbox(SUB)
    rw, rh = sb[2] - sb[0] + 40 * K, 26 * K
    n = 9 * K
    shape = [(0, 0), (rw, 0), (rw - n, rh // 2), (rw, rh), (0, rh), (n, rh // 2)]
    rib = Image.new("RGBA", (rw, rh), (232, 74, 86, 255))
    d = ImageDraw.Draw(rib)
    d.rectangle([0, rh - 3 * K, rw, rh], fill=(150, 34, 54, 255))
    d.rectangle([0, 0, rw, 2 * K], fill=(255, 150, 150, 255))
    d.text(((rw - (sb[2] - sb[0])) // 2 - sb[0], (rh - 3 * K - (sb[3] - sb[1])) // 2 - sb[1]), SUB, font=sf, fill=(255, 255, 255, 255))
    cut = Image.new("L", (rw, rh), 0)
    ImageDraw.Draw(cut).polygon(shape, fill=255)
    rib.putalpha(cut)
    full = Image.new("RGBA", (max(img.width, rw), img.height + rh - 6 * K), (0, 0, 0, 0))
    full.alpha_composite(img, ((full.width - img.width) // 2, 0))
    full.alpha_composite(rib, ((full.width - rw) // 2, img.height - 6 * K))
    s = OUT_W / full.width
    return full.resize((OUT_W, round(full.height * s)), Image.LANCZOS)


def quantize(img):
    W, H = img.size
    a = img.split()[3]
    bg = Image.new("RGB", img.size, (20, 26, 50))      # 반투명 가장자리는 어두운 색과 섞어 둔다
    bg.paste(img.convert("RGB"), mask=a)
    q = bg.quantize(colors=NMAX - 1, method=Image.Quantize.MEDIANCUT, kmeans=3, dither=Image.Dither.NONE)
    pal = q.getpalette()[:(NMAX - 1) * 3]
    al, qi = a.load(), q.load()
    pix = [0 if al[x, y] < 110 else qi[x, y] + 1 for y in range(H) for x in range(W)]
    return pix, pal, max(pix)


def main():
    key = sys.argv[1] if len(sys.argv) > 1 else "blackhan"
    img = render(key)
    W, H = img.size
    pix, pal, n = quantize(img)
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
    rgb = [tuple(pal[i * 3:i * 3 + 3]) for i in range(n)]
    pp = prev.load()
    for i, v in enumerate(pix):
        if v:
            pp[i % W, i // W] = rgb[v - 1]
    os.makedirs(os.path.join(ROOT, "gfx"), exist_ok=True)
    prev.resize((W * 3, H * 3), Image.NEAREST).save(os.path.join(ROOT, f"gfx/logo_preview_{key}.png"))
    os.makedirs(os.path.join(ROOT, "art/ui"), exist_ok=True)
    img.save(os.path.join(ROOT, f"art/ui/logo_{key}.png"))
    print("로고", key, W, H, n, "색")


if __name__ == "__main__":
    main()
