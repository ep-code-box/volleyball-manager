#!/usr/bin/env python3
"""인물 초상(portraits/raw/*.png) → 게임용 8bpp 비트맵 + 96색 팔레트 (source/portrait_data.c/.h)
   python3 tools/mkportrait.py

규격
  - 원본: 세로로 긴 상반신 이미지 (권장 512x640). 위쪽 기준으로 112x136 에 맞춰 자른다 → 얼굴을 위쪽 가운데에 둔다
  - 인물마다 팔레트 96색 (한 화면에 두 명까지: 팔레트 번호 64~159, 160~255)
  - 이름 규칙: 파일 이름(영문 소문자·숫자) → 열거형 PT_이름(대문자). 대본에서는 `@portrait 이름 = 파일이름`
"""
import os, re, sys
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RAW = os.path.join(ROOT, "portraits/raw")
PW, PH, NC = 112, 136, 96


def c15(r, g, b):
    return (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)


def convert(path):
    im = Image.open(path).convert("RGB")
    s = max(PW / im.width, PH / im.height)
    im = im.resize((max(PW, round(im.width * s)), max(PH, round(im.height * s))), Image.LANCZOS)
    left = (im.width - PW) // 2
    im = im.crop((left, 0, left + PW, PH))
    q = im.quantize(colors=NC, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.FLOYDSTEINBERG)
    pal = (q.getpalette() or [])[:NC * 3]
    pal += [0] * (NC * 3 - len(pal))
    return list(q.getdata()), [c15(pal[i * 3], pal[i * 3 + 1], pal[i * 3 + 2]) for i in range(NC)], q.convert("RGB")


def main():
    names = sorted(f[:-4] for f in os.listdir(RAW) if f.endswith(".png")) if os.path.isdir(RAW) else []
    for n in names:
        if not re.fullmatch(r"[a-z0-9]+", n):
            sys.exit(f"초상 파일 이름은 영문 소문자·숫자만: {n}.png")
    if not names:
        sys.exit("portraits/raw/ 에 초상이 없다 (portraits/gen.sh 로 만든다)")
    h = ["// 자동 생성: tools/mkportrait.py (portraits/raw/*.png)", "#pragma once", "#include <stdint.h>", "",
         f"#define PT_W {PW}", f"#define PT_H {PH}", f"#define PT_NCOL {NC}", "enum {"]
    h += [f"    PT_{n.upper()}," for n in names] + ["    PT_COUNT", "};",
                                                     "extern const uint8_t PORTRAIT_PIX[PT_COUNT][PT_W * PT_H];",
                                                     "extern const uint16_t PORTRAIT_PAL[PT_COUNT][PT_NCOL];"]
    c = ["// 자동 생성: tools/mkportrait.py", '#include "portrait_data.h"', "",
         "const uint8_t PORTRAIT_PIX[PT_COUNT][PT_W * PT_H] __attribute__((aligned(4))) = {"]
    pals, previews = [], []
    for n in names:
        pix, pal, prev = convert(os.path.join(RAW, n + ".png"))
        pals.append(pal)
        previews.append(prev)
        c.append("    {  // " + n)
        for k in range(0, len(pix), 40):
            c.append("        " + ",".join(str(v) for v in pix[k:k + 40]) + ",")
        c.append("    },")
    c.append("};")
    c.append("const uint16_t PORTRAIT_PAL[PT_COUNT][PT_NCOL] = {")
    for pal in pals:
        c.append("    {" + ",".join(str(v) for v in pal) + "},")
    c.append("};")
    open(os.path.join(ROOT, "source/portrait_data.h"), "w").write("\n".join(h) + "\n")
    open(os.path.join(ROOT, "source/portrait_data.c"), "w").write("\n".join(c) + "\n")
    sheet = Image.new("RGB", (len(names) * (PW + 4), PH), (30, 30, 30))
    for i, p in enumerate(previews):
        sheet.paste(p, (i * (PW + 4), 0))
    os.makedirs(os.path.join(ROOT, "gfx"), exist_ok=True)
    sheet.save(os.path.join(ROOT, "gfx/portraits_preview.png"))
    print(f"초상 {len(names)}명: {', '.join(names)}")


if __name__ == "__main__":
    main()
