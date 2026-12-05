#!/usr/bin/env python3
"""원화를 바꿨을 때 sprite_layout.json 의 고정 좌표(hand_xy·head_xy·anchor_x)를 새 원화로 옮긴다.
고정 좌표는 옛 원화의 픽셀 좌표라 새 원화에선 엉뚱한 곳을 가리킨다(손과 공이 어긋남).
새 원화는 옛 원화 자세를 그대로 따라 그렸으므로, 옛 그림의 사람 테두리 안 상대 위치를 새 그림 테두리로 옮긴다.
  python3 tools/remap_layout_points.py <옛 세트> <새 세트>     예) gpt_h0 gpt_r0
옛 배치(git HEAD~ 의 layout)에서 <옛 세트> 프레임 항목을 읽어 모든 세트의 같은 이름 프레임에 넣는다."""
import json, sys, subprocess
from pathlib import Path
import numpy as np
from PIL import Image
sys.path.insert(0, str(Path(__file__).parent))
import mksprite_color as M, mkanim
ROOT = Path(__file__).resolve().parents[1]
old, new = sys.argv[1], sys.argv[2]
src = sys.argv[3] if len(sys.argv) > 3 else 'b072699~1'
OLD = json.loads(subprocess.run(['git', 'show', f'{src}:nds/tools/sprite_layout.json'], capture_output=True, text=True, cwd=ROOT, check=True).stdout)
oframes = {f['name']: f for s in OLD['sets'] if s['art'] == old for f in s['frames']}
mkanim.XLMODE = mkanim.STYLE3 = True
from functools import lru_cache
@lru_cache(maxsize=None)
def bbox(art, n):
    rgb = np.asarray(Image.open(ROOT / f'art/{art}/{n}.png').convert('RGB'))
    m = M.closed_mask(rgb, mkanim.biggest_component(~mkanim.bg_mask(rgb)))
    ys, xs = np.nonzero(m)
    return xs.min(), ys.min(), xs.max(), ys.max()
L = json.loads(M.LAYOUT.read_text())
for st in L['sets']:
    st['art'] = new
    fr = []
    for f in st['frames']:
        o = json.loads(json.dumps(oframes[f['name']]))
        if any(k in o for k in ('hand_xy', 'head_xy', 'anchor_x')):
            a, b = bbox(old, o['name']), bbox(new, o['name'])
            mx = lambda x: b[0] + (x - a[0]) / max(1, a[2] - a[0]) * (b[2] - b[0])
            my = lambda y: b[1] + (y - a[1]) / max(1, a[3] - a[1]) * (b[3] - b[1])
            if 'hand_xy' in o: o['hand_xy'] = [round(mx(o['hand_xy'][0]), 2), round(my(o['hand_xy'][1]), 2)]
            if 'head_xy' in o: o['head_xy'] = [round(mx(o['head_xy'][0]), 2), round(my(o['head_xy'][1]), 2)]
            if 'anchor_x' in o: o['anchor_x'] = round(mx(o['anchor_x']), 2)
        fr.append(o)
    st['frames'] = fr
M.LAYOUT.write_text(json.dumps(L, ensure_ascii=False, indent=2) + '\n')
print('옮김', sum(any(k in f for k in ('hand_xy', 'head_xy', 'anchor_x')) for f in L['sets'][0]['frames']), '프레임 × 세트', len(L['sets']))
