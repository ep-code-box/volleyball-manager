# 스프라이트 원본(art/gpt/*.png)마다 OpenPose 로 머리 위치·고개 각도를 잰다 → <폴더>/head.json
#   머리 중심 = 귀(없으면 눈) 와 코 사이, 고개 각도 = 귀→코 방향 (오른쪽 수평 = 0도, 아래로 + )
#   헤어 조각(art/hair)을 얹을 자리와, 원래 그림의 포니테일을 지울 두개골 원을 정한다
import sys, os, json, math, glob
import numpy as np
from PIL import Image
from controlnet_aux import OpenposeDetector
det = OpenposeDetector.from_pretrained('lllyasviel/Annotators')
D = sys.argv[1]
out = {}
for f in sorted(glob.glob(os.path.join(D, '*.png'))):
    name = os.path.basename(f)[:-4]
    im = Image.open(f).convert('RGB'); W, H = im.size
    poses = det.detect_poses(np.asarray(im.resize((W * 2, H * 2), Image.LANCZOS)))
    if not poses: print(name, '사람 못 찾음'); continue
    k = max(poses, key=lambda p: sum(q is not None for q in p.body.keypoints)).body.keypoints
    P = lambda i: None if i >= len(k) or k[i] is None else (k[i].x * W, k[i].y * H)
    nose, neck = P(0), P(1)
    ear = P(16) or P(17)
    eye = P(14) or P(15)
    back = ear or eye
    if not (nose and back): print(name, '머리 못 찾음', bool(nose), bool(back)); continue
    ang = math.degrees(math.atan2(nose[1] - back[1], nose[0] - back[0]))
    out[name] = {'nose': nose, 'ear': ear, 'eye': eye, 'neck': neck, 'ang': round(ang, 1), 'size': [W, H]}
    print(name, round(ang), [round(v) for v in back], flush=True)
json.dump(out, open(os.path.join(D, 'head.json'), 'w'), ensure_ascii=False, indent=1)
print('저장', len(out))
