#!/usr/bin/env python3
"""native/motion_gif.c 가 뽑은 PPM 연속 그림을 동작별 GIF 와 한눈에 보는 시트로 묶는다 (v0.3 PLAN 축 E).
  python3 tools/motion_gif.py /tmp/spike_motion gfx/motion
결과: <출력>/<동작>_<번호>.gif (60fps → 30fps, 실제 속도), <출력>/index.html (모든 GIF 한 페이지)"""
import sys
from pathlib import Path
from PIL import Image

src, out = Path(sys.argv[1]), Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)
for old in out.glob('*.gif'): old.unlink()
names = []
for d in sorted(p for p in src.iterdir() if p.is_dir()):
    fs = sorted(d.glob('f*.ppm'))
    if len(fs) < 4: continue
    frames = [Image.open(f).convert('RGB') for f in fs[::2]]
    pal = [fr.quantize(colors=96, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE) for fr in frames]
    pal[0].save(out / f'{d.name}.gif', save_all=True, append_images=pal[1:], duration=33, loop=0, optimize=True)
    names.append((d.name, len(fs)))
html = ['<!DOCTYPE html><meta charset="utf-8"><title>동작별 GIF</title><style>body{background:#222;color:#eee;font:13px sans-serif}'
        'figure{display:inline-block;margin:6px;text-align:center}img{image-rendering:pixelated;background:#111}</style>']
for n, c in names:
    html.append(f'<figure><img src="{n}.gif"><figcaption>{n} ({c / 60:.2f}초)</figcaption></figure>')
(out / 'index.html').write_text('\n'.join(html))
print(f'GIF {len(names)}개 → {out}/index.html')
