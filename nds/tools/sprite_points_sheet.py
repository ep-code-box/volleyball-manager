#!/usr/bin/env python3
"""스프라이트마다 공 닿는 손(빨강 십자)과 발 기준(파랑 세로줄·바닥선)을 찍어 보는 시트.
원화를 바꾼 뒤 손·발 기준점이 새 그림과 맞는지 확인 (SPRITE_SPEC 검사 2번)
  python3 tools/sprite_points_sheet.py 출력.png [세트] [이름...]   (이름을 안 주면 전부)"""
import re, sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
sys.path.insert(0, str(Path(__file__).parent))
from preview_sprite_color import array, unpack
ROOT = Path(__file__).resolve().parents[1]
src = (ROOT / 'source/sprite_data.c').read_text()
names = re.findall(r'^\s+FR_(\w+),', (ROOT / 'source/sprite_data.h').read_text(), re.M)
pal = np.array(list(map(int, re.findall(r'\d+', re.search(r'const uint8_t SPR_RGB\[32\]\[3\] = \{(.*?)\n\};', src, re.S)[1])))).reshape(32, 3)
body = re.search(r'const SprFrame SPR_FRAMES\[\] = \{(.*?)\n\};', src, re.S)[1]
metas = [list(map(int, re.findall(r'-?\d+', r.split('//')[0]))) for r in re.findall(r'\{[^{}]+\}[^\n]*', body)]
data, off = bytes(array(src, 'SPR_LZ')), array(src, 'SPR_LZ_OFF')
out = sys.argv[1]; k = int(sys.argv[2]) if len(sys.argv) > 2 else 0
sel = sys.argv[3:] or names
Z, CW, CH, cols = 3, 160, 140, 8
sheet = Image.new('RGB', (cols * CW * Z, ((len(sel) + cols - 1) // cols) * CH * Z), (40, 44, 52))
dr = ImageDraw.Draw(sheet)
for j, n in enumerate(sel):
    i = k * len(names) + names.index(n); m = metas[i]
    hx, hy, ha, fx, nx, ny, sc, w, h, g = m
    p = np.asarray(unpack(data, off[i], w, h)).reshape(h, w)
    a = ((p >> 5).astype(np.int32) * 255 // 7).astype(np.uint8)
    im = Image.fromarray(np.dstack([pal[p & 31], a]).astype(np.uint8), 'RGBA').resize((w * Z, h * Z), Image.NEAREST)
    x0, y0 = (j % cols) * CW * Z, (j // cols) * CH * Z
    sheet.paste(im, (x0, y0 + 10), im)
    Y = lambda y: y0 + 10 + y * Z; X = lambda x: x0 + x * Z
    dr.line([X(0), Y(g), X(w), Y(g)], fill=(80, 160, 255)); dr.line([X(fx), Y(g - 12), X(fx), Y(g)], fill=(80, 160, 255), width=2)
    dr.line([X(nx) - 8, Y(ny), X(nx) + 8, Y(ny)], fill=(255, 40, 40), width=2); dr.line([X(nx), Y(ny) - 8, X(nx), Y(ny) + 8], fill=(255, 40, 40), width=2)
    dr.text((x0 + 3, y0), n, fill=(255, 255, 0))
sheet.save(out)
