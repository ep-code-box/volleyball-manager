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
W, H, NC, FPS = 256, 144, 192, 15
# 컷신: GIF 경로 또는 "스토리보드"(그림 컷 + 카메라 움직임). 영상 생성이 막혀도 Gemini 그림 몇 장으로 박력 있는 컷신을 만든다
#   컷 = (그림, 프레임 수, 시작 줌, 끝 줌, 시작 중심(x,y 비율), 끝 중심, 흔들림 px)   / "flash" = 흰 번쩍임 1프레임
SPIKE_BOARD = [
    ("art/cuts/spike2/p1.png", 13, 1.10, 1.28, (0.55, 0.45), (0.58, 0.32), 0),   # 도약: 천천히 다가가며 위로
    "flash",
    ("art/cuts/spike2/p2.png", 10, 1.35, 1.12, (0.45, 0.42), (0.48, 0.46), 3),   # 임팩트: 확 들어갔다 빠지며 흔들림
    "flash",
    ("art/cuts/spike2/p3.png", 12, 1.30, 1.08, (0.48, 0.62), (0.50, 0.55), 4),   # 바닥에 꽂힘: 흔들림이 잦아든다
]
CUTS = [("spike", SPIKE_BOARD)]


def render_board(board):
    frames = []
    for cut in board:
        if cut == "flash":
            frames.append(Image.new("RGB", (W, H), (255, 250, 235)))
            continue
        path, n, z0, z1, c0, c1, shake = cut
        src = Image.open(os.path.join(ROOT, path)).convert("RGB")
        base = max(W / src.width, H / src.height)
        for i in range(n):
            t = i / max(n - 1, 1)
            e = 1 - (1 - t) ** 2                       # 처음 빠르고 끝에 느려지는 카메라
            z = base * (z0 + (z1 - z0) * e)
            cx = (c0[0] + (c1[0] - c0[0]) * e) * src.width
            cy = (c0[1] + (c1[1] - c0[1]) * e) * src.height
            amp = shake * (1 - t)
            sx = ((i * 7919) % 5 - 2) * amp / 2.0
            sy = ((i * 104729) % 5 - 2) * amp / 2.0
            w, h = W / z, H / z
            l = min(max(cx - w / 2 + sx / z, 0), src.width - w)
            tp = min(max(cy - h / 2 + sy / z, 0), src.height - h)
            frames.append(src.crop((int(l), int(tp), int(l + w), int(tp + h))).resize((W, H), Image.LANCZOS))
    return frames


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
        frames = render_board(path) if isinstance(path, list) else load(path)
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
