#!/usr/bin/env python3
"""통일 배치 결과(~/Code/sd15-test/unify/<프레임>_<강도>.png) → 프레임마다 한 장 골라 art/xl/<프레임>.png 로
   python3 tools/unify_apply.py [결과 폴더]
   기준: 지금 art/xl 그림(밑그림)과 실루엣이 가장 많이 겹치는 장 (둘 다 몸을 감싸는 상자로 잘라 같은 크기로 맞춘 뒤 비교)
   모든 프레임을 바꾸고 art/xl/style2.txt 에 이름을 적는다 (변환기가 통일 화풍 색 규칙을 쓴다)"""
import os, sys, glob
import numpy as np
from PIL import Image
SRC = os.path.expanduser(sys.argv[1] if len(sys.argv) > 1 else '~/Code/sd15-test/unify')
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
XL = os.path.join(ROOT, 'art/xl')
def mask(im):
    a = np.asarray(im.convert('RGB'), np.int16)
    m = (a.min(2) < 225) | (a.max(2) - a.min(2) > 30)
    ys, xs = np.nonzero(m)
    m = m[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
    return np.asarray(Image.fromarray(m.astype(np.uint8) * 255).resize((96, 128))) > 127
names = sorted({os.path.basename(f).rsplit('_', 1)[0] for f in glob.glob(f'{SRC}/*.png')})
done = []
for n in names:
    ref_p = f'{XL}/{n}.png'
    if not os.path.exists(ref_p): continue
    ref = mask(Image.open(ref_p))
    best = None
    for f in sorted(glob.glob(f'{SRC}/{n}_*.png')):
        m = mask(Image.open(f))
        iou = (m & ref).sum() / max((m | ref).sum(), 1)
        if best is None or iou > best[0]: best = (iou, f)
    Image.open(best[1]).convert('RGB').resize((256, 384), Image.LANCZOS).save(ref_p)
    done.append(n)
    print(f'{n:12s} {os.path.basename(best[1]):22s} 겹침 {best[0]:.2f}')
open(f'{XL}/style2.txt', 'w').write('\n'.join(done) + '\n')
print('바꾼 프레임', len(done))
