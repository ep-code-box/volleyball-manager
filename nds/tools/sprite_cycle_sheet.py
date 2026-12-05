#!/usr/bin/env python3
"""스프라이트를 게임 표시 배율로 바닥선 맞춰 나란히: python3 tools/sprite_cycle_sheet.py 출력.png 세트 이름... (/ 로 줄 바꿈)"""
import re, sys
from pathlib import Path
import numpy as np
from PIL import Image
sys.path.insert(0, str(Path(__file__).parent))
from preview_sprite_color import array, unpack
ROOT = Path(__file__).resolve().parents[1]
src = (ROOT / 'source/sprite_data.c').read_text()
names = re.findall(r'^\s+FR_(\w+),', (ROOT / 'source/sprite_data.h').read_text(), re.M)
pal = np.array(list(map(int, re.findall(r'\d+', re.search(r'const uint8_t SPR_RGB\[32\]\[3\] = \{(.*?)\n\};', src, re.S)[1])))).reshape(32, 3)
body = re.search(r'const SprFrame SPR_FRAMES\[\] = \{(.*?)\n\};', src, re.S)[1]
metas = [list(map(int, re.findall(r'-?\d+', r.split('//')[0]))) for r in re.findall(r'\{[^{}]+\}[^\n]*', body)]
data, off = bytes(array(src, 'SPR_LZ')), array(src, 'SPR_LZ_OFF')
out, k, items = sys.argv[1], int(sys.argv[2]), sys.argv[3:]
rows, row = [], []
for it in items:
    if it == '/': rows.append(row); row = []; continue
    i = k * len(names) + names.index(it); m = metas[i]; w, h, g = m[7], m[8], m[9]
    p = np.asarray(unpack(data, off[i], w, h)).reshape(h, w); a = (p >> 5).astype(np.int32) * 255 // 7   # 알파 0~7 (uint8 로 곱하면 넘쳐서 옅게 나왔다)
    rgba = np.dstack([pal[p & 31], a]).astype(np.uint8)
    s = m[6] / 4096 * 0.6   # 게임 줌 근처 크기 (키 100 → 60px)
    im = Image.fromarray(rgba, 'RGBA').resize((max(1, round(w * s)), max(1, round(h * s))), Image.LANCZOS)
    row.append((im, g * s, m[3] * s))
rows.append(row)
CW, CH = 80, 90
sheet = Image.new('RGBA', (max(len(r) for r in rows) * CW, len(rows) * CH), (235, 235, 235, 255))
for ri, r in enumerate(rows):
    for ci, (im, gy, fx) in enumerate(r):
        sheet.alpha_composite(im, (round(ci * CW + CW / 2 - fx), round(ri * CH + CH - 6 - gy)))
sheet.resize((sheet.width * 3, sheet.height * 3), Image.NEAREST).save(out)
