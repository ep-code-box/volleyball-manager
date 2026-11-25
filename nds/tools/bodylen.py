# 스프라이트 원본(art/xl/*.png)마다 OpenPose 뼈 길이로 "몸 크기"를 잰다 → art/xl/body_size.json
# 몸통(목→엉덩이), 허벅지, 정강이, 위팔: 자세가 바뀌어도 길이가 거의 같다 (앞뒤로 기울면 짧아만 진다 → 큰 쪽을 믿는다)
import sys, os, json, math, glob
import numpy as np
from PIL import Image
from controlnet_aux import OpenposeDetector
det = OpenposeDetector.from_pretrained('lllyasviel/Annotators')
XL = sys.argv[1]
REF = sys.argv[2] if len(sys.argv) > 2 else None   # 기준 body_size.json: 그 뼈 길이 중앙값과 비교 (다른 해상도·다른 묶음 그림을 같은 몸 크기로)
SEG = {'torso': [(1, 8), (1, 11)], 'thigh': [(8, 9), (11, 12)], 'shin': [(9, 10), (12, 13)], 'uarm': [(2, 3), (5, 6)], 'head': [(0, 1)]}
raw = {}
for f in sorted(glob.glob(os.path.join(XL, '*.png'))):
    name = os.path.basename(f)[:-4]
    im = Image.open(f).convert('RGB')
    W, H = im.size
    big = Image.new('RGB', (W * 2, H * 2), (255, 255, 255))
    big.paste(im.resize((W * 2, H * 2), Image.LANCZOS))
    poses = det.detect_poses(np.asarray(big))
    if not poses:
        print(name, '사람 못 찾음'); continue
    k = max(poses, key=lambda p: sum(q is not None for q in p.body.keypoints)).body.keypoints
    def P(i):
        q = k[i] if i < len(k) else None
        return None if q is None else (q.x * W * 2, q.y * H * 2)
    seg = {}
    for s, pairs in SEG.items():
        ls = [math.hypot(P(a)[0] - P(b)[0], P(a)[1] - P(b)[1]) / 2 for a, b in pairs if P(a) and P(b)]
        if ls: seg[s] = max(ls)
    raw[name] = seg
    print(name, {s: round(v, 1) for s, v in seg.items()}, flush=True)
med = {s: float(np.median([r[s] for r in raw.values() if s in r])) for s in SEG}
if REF:
    med = json.load(open(REF, encoding='utf-8'))['median_seg']
out = {}
for name, seg in raw.items():
    rs = sorted(seg[s] / med[s] for s in seg if med[s] > 0)
    if len(rs) >= 2:
        out[name] = float(np.percentile(rs, 75))   # 짧아진(기운) 뼈보다 긴 쪽을 믿는다
json.dump({'median_seg': med, 'size': out, 'raw': raw}, open(os.path.join(XL, 'body_size_ref.json' if REF else 'body_size.json'), 'w'), ensure_ascii=False, indent=1)
print('저장', len(out), '프레임')
