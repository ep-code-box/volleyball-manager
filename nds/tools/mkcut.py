#!/usr/bin/env python3
"""하이라이트 컷신 영상(GIF) → DS 위 화면용 프레임 (source/cut_data.c/.h)
   python3 tools/mkcut.py

- art/cuts/spike.gif → 256x144 (위 화면 가운데, 위아래 검은 띠), 모든 프레임이 함께 쓰는 192색 팔레트
- 팔레트는 BG 팔레트 64~255 번에 올린다 (경기 화면에서 비어 있는 자리)
"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lz10
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W, H, NC, FPS = 256, 144, 192, 10
CUTS = [("spike", "art/cuts/spike.gif")]


def c15(r, g, b):
    return (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)


def load(path):
    im = Image.open(os.path.join(ROOT, path))
    frames = []
    for k in range(getattr(im, "n_frames", 1)):
        im.seek(k)
        f = im.convert("RGB")
        s = max(W / f.width, H / f.height)
        f = f.resize((round(f.width * s), round(f.height * s)), Image.LANCZOS)
        l, t = (f.width - W) // 2, (f.height - H) // 2
        frames.append(f.crop((l, t, l + W, t + H)))
    return frames


def main():
    h = ["// 자동 생성: tools/mkcut.py", "#pragma once", "#include <stdint.h>", "",
         f"#define CUT_W {W}", f"#define CUT_H {H}", f"#define CUT_NCOL {NC}", f"#define CUT_FPS {FPS}"]
    c = ["// 자동 생성: tools/mkcut.py", '#include "cut_data.h"', ""]
    for name, path in CUTS:
        frames = load(path)
        sheet = Image.new("RGB", (W, H * len(frames)))
        for i, f in enumerate(frames):
            sheet.paste(f, (0, i * H))
        q = sheet.quantize(colors=NC, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.FLOYDSTEINBERG)
        pal = (q.getpalette() or [])[:NC * 3]
        pal += [0] * (NC * 3 - len(pal))
        up = name.upper()
        h += [f"#define CUT_{up}_N {len(frames)}", f"extern const uint16_t CUT_{up}_PAL[CUT_NCOL];",
              f"extern const uint8_t CUT_{up}_LZ[];   // 프레임마다 LZ77 압축 (swiDecompressLZSSWram)",
              f"extern const uint32_t CUT_{up}_OFF[CUT_{up}_N];"]
        c.append(f"const uint16_t CUT_{up}_PAL[CUT_NCOL] = {{" + ",".join(str(c15(pal[i*3], pal[i*3+1], pal[i*3+2])) for i in range(NC)) + "};")
        data = bytes(q.getdata())
        blob, offs = bytearray(), []
        for i in range(len(frames)):
            offs.append(len(blob))
            blob += lz10.compress(data[i * W * H:(i + 1) * W * H])
        c.append(f"const uint8_t CUT_{up}_LZ[{len(blob)}] __attribute__((aligned(4))) = {{")
        for k in range(0, len(blob), 64):
            c.append("    " + ",".join(str(v) for v in blob[k:k + 64]) + ",")
        c.append("};")
        c.append(f"const uint32_t CUT_{up}_OFF[CUT_{up}_N] = {{" + ",".join(map(str, offs)) + "};")
        q.convert("RGB").crop((0, 0, W, H * min(4, len(frames)))).save(os.path.join(ROOT, f"gfx/cut_{name}_preview.png"))
        print(f"컷신 {name}: {len(frames)}프레임, {len(frames) * W * H // 1024}KB")
    open(os.path.join(ROOT, "source/cut_data.h"), "w").write("\n".join(h) + "\n")
    open(os.path.join(ROOT, "source/cut_data.c"), "w").write("\n".join(c) + "\n")


if __name__ == "__main__":
    main()
