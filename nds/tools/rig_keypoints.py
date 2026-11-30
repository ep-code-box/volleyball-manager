#!/usr/bin/env python3
"""v0.3.0 리그 0단계: 확정 원화에서 관절 좌표를 뽑는다 (OpenPose, 키 자세 각도의 근거).
실행 (sd15-test venv): ~/Code/sd15-test/.venv/bin/python3 nds/tools/rig_keypoints.py gpt_h0 RUN0 RUN4 RUN1 RUN2 RUN5 RUN3
출력: nds/art/rig/<세트>_keypoints.json (원화 픽셀 좌표, 없으면 null), <세트>_<자세>_pose.png (원화 위 뼈대 확인용)
"""
import sys, json
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
from controlnet_aux import OpenposeDetector
ROOT = Path(__file__).resolve().parents[1]
NAMES = ['코', '목', '오른어깨', '오른팔꿈치', '오른손목', '왼어깨', '왼팔꿈치', '왼손목', '오른엉덩이', '오른무릎', '오른발목', '왼엉덩이', '왼무릎', '왼발목', '오른눈', '왼눈', '오른귀', '왼귀']
LIMBS = [(1, 2), (2, 3), (3, 4), (1, 5), (5, 6), (6, 7), (1, 8), (8, 9), (9, 10), (1, 11), (11, 12), (12, 13), (0, 1)]
det = OpenposeDetector.from_pretrained('lllyasviel/Annotators')
art, poses = sys.argv[1], sys.argv[2:]
out_json = ROOT / f'art/rig/{art}_keypoints.json'
data = json.loads(out_json.read_text()) if out_json.exists() else {}
for name in poses:
    im = Image.open(ROOT / f'art/{art}/{name}.png').convert('RGB')
    W, H = im.size
    big = Image.new('RGB', (W * 2, H * 2), (255, 255, 255))
    big.paste(im.resize((W * 2, H * 2), Image.LANCZOS))
    found = det.detect_poses(np.asarray(big))
    if not found:
        print(name, '사람 못 찾음'); data[name] = None; continue
    k = max(found, key=lambda p: sum(q is not None for q in p.body.keypoints)).body.keypoints
    pts = [None if (i >= len(k) or k[i] is None) else [round(k[i].x * W, 1), round(k[i].y * H, 1)] for i in range(18)]
    data[name] = pts
    vis = im.copy(); d = ImageDraw.Draw(vis)
    for a, b in LIMBS:
        if pts[a] and pts[b]:
            col = (230, 40, 40) if a in (2, 3, 8, 9) or b in (3, 4, 9, 10) else ((40, 90, 230) if a in (5, 6, 11, 12) or b in (6, 7, 12, 13) else (40, 180, 40))
            d.line([tuple(pts[a]), tuple(pts[b])], fill=col, width=5)
    for p in pts:
        if p: d.ellipse([p[0] - 6, p[1] - 6, p[0] + 6, p[1] + 6], fill=(255, 220, 0))
    vis.save(ROOT / f'art/rig/{art}_{name}_pose.png')
    print(name, '관절', sum(p is not None for p in pts), '/ 18', flush=True)
out_json.write_text(json.dumps(data, ensure_ascii=False, indent=1))
