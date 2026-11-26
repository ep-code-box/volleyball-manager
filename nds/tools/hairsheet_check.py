# 헤어 시트 결과 검사: 칸마다 머리 아래 몸(아래 65%)의 모양이 원본 모음 시트와 겹치는지 (IoU)
#   칸 배치·자세·크기가 바뀐 결과(ChatGPT 가 사람을 옮기거나 키운 것)를 골라 _다시/ 로 옮긴다 → 큐를 다시 돌리면 그것만 새로 요청
#   python3 tools/hairsheet_check.py [--move]
import os, json, glob, sys, shutil
import numpy as np
from PIL import Image
from scipy import ndimage
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
G = json.load(open(os.path.join(ROOT, 'art/hair/sheets/groups.json')))
IN = os.path.expanduser(os.environ.get('SHEETS', '~/Downloads/gpt_images/hairsheets'))
CW, CH, C = 256, 384, 4
def body(cell):
    """피부·빨강 유니폼만 (머리카락은 견본마다 달라 뺀다)"""
    c = np.asarray(cell.convert('RGB')).astype(int); r, g, b = c[..., 0], c[..., 1], c[..., 2]
    a = (r > b + 20) & (r > g + 8) & (r > 90)
    a = ndimage.binary_opening(a, iterations=1)
    ys, xs = np.nonzero(a)
    if not len(ys): return np.zeros((64, 64), bool)
    a = a[ys.min():ys.max() + 1, xs.min():xs.max() + 1]   # 위치·크기는 맞춘다 (칸 안에서 옮기거나 키운 건 변환기가 알아서 맞춘다)
    h, w = a.shape; k = 60 / max(h, w)                     # 가로세로 비율은 그대로 (가는 블로킹 자세가 납작해지지 않게)
    im = Image.fromarray(a.astype(np.uint8) * 255).resize((max(1, round(w * k)), max(1, round(h * k))))
    c = Image.new('L', (64, 64), 0); c.paste(im, ((64 - im.width) // 2, 64 - im.height - 2))   # 발 기준으로 맞춤
    a = np.asarray(c) > 127
    return ndimage.binary_dilation(a, iterations=2)
SRC = {g: Image.open(os.path.join(ROOT, f'art/hair/sheets/g{g}.png')).convert('RGB') for g in range(len(G))}
def cells(im, g):
    out = []
    for k, n in enumerate(G[g]):
        x, y = (k % C) * CW, (k // C) * CH
        out.append(im.crop((x, y, x + CW, y + CH)))
    return out
SRCB = {g: [body(c) for c in cells(SRC[g], g)] for g in SRC}
def iou(a, b): return float((a & b).sum() / max(1, (a | b).sum()))
bad = []
for f in sorted(glob.glob(os.path.join(IN, 'g*_h*.png'))):
    g, s = os.path.basename(f)[1:-4].split('_h'); g, s = int(g), int(s)
    out = Image.open(f).convert('RGB')
    if out.size != SRC[g].size: out = out.resize(SRC[g].size, Image.LANCZOS)
    ob = [body(c) for c in cells(out, g)]
    # 다른 시트 동작을 그렸나: 같은 칸 수인 시트들과 평균 겹침 비교
    score = {h: np.mean([iou(ob[k], SRCB[h][k]) for k in range(min(len(ob), len(SRCB[h])))]) for h in SRCB}
    best = max(score, key=score.get)
    low = []
    for k, n in enumerate(G[g]):
        v = iou(ob[k], SRCB[g][k])
        oc = np.asarray(cells(out, g)[k].convert('L')) < 200
        edge = int(oc[:3].sum() + oc[-3:].sum() + oc[:, :3].sum() + oc[:, -3:].sum())
        if v < 0.4 or edge > 120: low.append((n, round(v, 2), edge))
    why = []
    if best != g: why.append(f'시트 g{best} 동작을 그림 ({score[best]:.2f} > 자기 {score[g]:.2f})')
    if len(low) >= 3: why.append(f'{len(low)}칸 어긋남 {low[:4]}')
    print(os.path.basename(f), '통과' if not why else '다시: ' + ' / '.join(why), f'(평균 {score[g]:.2f}, 낮은 칸 {len(low)})')
    if why: bad.append(f)
if '--move' in sys.argv and bad:
    d = os.path.join(IN, '_다시'); os.makedirs(d, exist_ok=True)
    for f in bad: shutil.move(f, os.path.join(d, os.path.basename(f)))
    print('옮김', len(bad))
