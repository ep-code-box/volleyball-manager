#!/usr/bin/env python3
"""원화 프레임 OpenPose 18관절 → JSON (원화 픽셀 좌표). sd15-test venv 로 실행
  python3 tools/kp_frames.py <세트(gpt_h0)> <출력.json> 이름...   (이름 없으면 전부)"""
import sys, os, json, numpy as np
from PIL import Image
from controlnet_aux import OpenposeDetector
s, out, names = sys.argv[1], sys.argv[2], sys.argv[3:]
if not names: names = sorted(f[:-4] for f in os.listdir(f'art/{s}') if f.endswith('.png'))
det = OpenposeDetector.from_pretrained('lllyasviel/Annotators')
res = json.load(open(out)) if os.path.exists(out) else {}
for n in names:
    im = Image.open(f'art/{s}/{n}.png').convert('RGB'); W, H = im.size
    ps = det.detect_poses(np.asarray(im.resize((W * 2, H * 2), Image.LANCZOS)))
    if not ps: res[n] = None; print(n, '없음', flush=True); continue
    p = max(ps, key=lambda p: sum(k is not None for k in p.body.keypoints))
    res[n] = [None if k is None else [k.x * W, k.y * H] for k in p.body.keypoints]
    print(n, sum(k is not None for k in res[n]), flush=True)
json.dump(res, open(out, 'w'))
