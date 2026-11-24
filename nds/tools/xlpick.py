#!/usr/bin/env python3
"""XL 화풍 변환 결과(~/Code/sd15-test/night/NAME_강도_시드.png) 중 동작마다 한 장 골라 art/xl/NAME.png 로
   python3 tools/xlpick.py [결과 폴더]
   기준: 밑그림(poses/src_NAME.png)과 실루엣이 가장 많이 겹치는 장 (자세가 어긋나지 않은 것)"""
import os, sys, shutil
import numpy as np
from PIL import Image
SRC = os.path.expanduser(sys.argv[1] if len(sys.argv) > 1 else '~/Code/sd15-test')
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
def fg(im):
    a = np.asarray(im.convert('RGB').resize((256, 384)), np.int16)
    return (a.min(2) < 225) | (a.max(2) - a.min(2) > 30)
names = sorted({f.rsplit('_', 2)[0] for f in os.listdir(f'{SRC}/night') if f.endswith('.png')})
for n in names:
    ref = fg(Image.open(f'{SRC}/poses/src_{n}.png'))
    best = None
    for f in sorted(os.listdir(f'{SRC}/night')):
        if f.rsplit('_', 2)[0] != n or not f.endswith('.png'):
            continue
        m = fg(Image.open(f'{SRC}/night/{f}'))
        iou = (m & ref).sum() / max((m | ref).sum(), 1)
        if best is None or iou > best[0]:
            best = (iou, f)
    shutil.copy(f'{SRC}/night/{best[1]}', f'{ROOT}/art/xl/{n}.png')
    print(f'{n:12s} {best[1]:28s} 겹침 {best[0]:.2f}')
