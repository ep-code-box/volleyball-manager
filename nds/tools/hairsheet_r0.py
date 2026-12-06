#!/usr/bin/env python3
"""8.5등신 원화(art/gpt_r0) 머리 모양 바꾸기 — 16동작 모음 시트를 ChatGPT 로 통째로 편집
  extra 이름...  이미 만든 시트는 두고 그 프레임들만 다음 번호 시트로 덧붙임
  make           원화 110장 → art/hair/sheets_r0/g<번호>.png (4열×4행, 칸 256×384) + cells.json(칸마다 원래 자르기 위치)
  run S [G..]    스타일 S(0 단발 1 짧은 포니테일 2 똥머리)의 시트 요청 → art/hair/sheets_r0/out/g<G>_h<S>.png (있으면 건너뜀)
  split S        결과를 칸별로 잘라 원래 원화 크기·위치로 되돌림 → art/gpt_h<S>r/<프레임>.png
                 (같은 자리에 되돌리므로 sprite_layout.json 의 box·head_xy·anchor_x 를 그대로 쓸 수 있다)
스타일 번호 = 엔진 hair_style. 3(긴 포니테일)은 gpt_r0 그대로."""
import sys, os, json, glob, subprocess, time
import numpy as np
from PIL import Image
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
D = os.path.join(ROOT, 'art/hair/sheets_r0')
SRC = os.path.join(ROOT, 'art/gpt_r0')
CW, CH, C, R, PAD = 256, 384, 4, 4, 10
HAIR = {0: '귀 아래 길이의 단정한 단발(앞머리 있음, 묶지 않음)',
        1: '뒤통수 높이로 묶은 짧은 포니테일(목덜미까지만 내려옴, 앞머리 있음)',
        2: '정수리 뒤에 둥글게 틀어 올린 똥머리(앞머리 있음, 늘어지는 머리 없음)'}

def bbox(im):
    a = np.asarray(im.convert('L')) < 235
    ys, xs = np.nonzero(a)
    return int(xs.min()), int(ys.min()), int(xs.max()) + 1, int(ys.max()) + 1

def make(extra=None):
    """extra: 이미 만든 시트는 그대로 두고 이 프레임들만 새 시트로 덧붙인다 (나중에 생긴 사이 그림)"""
    os.makedirs(D, exist_ok=True)
    names = extra or [f['name'] for f in json.load(open(os.path.join(ROOT, 'tools/sprite_layout.json')))['sets'][0]['frames']]
    cells = json.load(open(f'{D}/cells.json')) if extra else []
    for g in range(0, len(names), C * R):
        sheet = Image.new('RGB', (CW * C, CH * R), 'white'); grp = []
        for k, n in enumerate(names[g:g + C * R]):
            im = Image.open(f'{SRC}/{n}.png').convert('RGB')
            x0, y0, x1, y1 = bbox(im)
            s = min((CW - 2 * PAD) / (x1 - x0), (CH - 2 * PAD) / (y1 - y0))
            w, h = round((x1 - x0) * s), round((y1 - y0) * s)
            cx, cy = (k % C) * CW + (CW - w) // 2, (k // C) * CH + (CH - h) - PAD   # 칸 아래쪽 정렬(발이 바닥)
            sheet.paste(im.crop((x0, y0, x1, y1)).resize((w, h), Image.LANCZOS), (cx, cy))
            grp.append(dict(name=n, src=[x0, y0, x1, y1], size=list(im.size), dst=[cx, cy, cx + w, cy + h]))
        sheet.save(f'{D}/g{len(cells)}.png'); cells.append(grp)
    json.dump(cells, open(f'{D}/cells.json', 'w'), ensure_ascii=False, indent=1)
    print(len(cells), '시트', [len(x) for x in cells])

def run(s, gs):
    cells = json.load(open(f'{D}/cells.json'))
    os.makedirs(f'{D}/out', exist_ok=True)
    for g in gs or range(len(cells)):
        o = f'{D}/out/g{g}_h{s}.png'
        if os.path.exists(o): print(f'g{g}_h{s} 있음', flush=True); continue
        n = len(cells[g])
        msg = (f'첫 번째 그림은 같은 선수의 동작 {n}개를 칸에 놓은 것입니다. 두 번째 그림은 머리 모양 견본입니다. '
               f'첫 번째 그림을 칸 배치·자세·몸·얼굴·팔다리·손·옷·선화·크기·여백까지 완전히 똑같이 두고, {n}명 모두의 머리 모양만 '
               f'두 번째 그림처럼({HAIR[s]}) 바꿔 주세요. 지금 있는 긴 포니테일은 완전히 지우고, 긴 머리에 가려졌던 어깨·등·팔·배경은 자연스럽게 채우기. '
               '각 동작에 맞게 머리카락이 자연스럽게 움직이게. 머리색은 거의 검정, 순백 배경, 칸을 옮기거나 사람을 더하거나 빼지 않음, 사람 크기·위치 그대로.')
        t0 = time.time()
        r = subprocess.run(['python3', '-u', 'tools/gpt/gpt_edit.py', f'{D}/g{g}.png,art/hair/sheets/hair{s}.png', msg, o],
                           cwd=ROOT, capture_output=True, text=True, env={**os.environ, 'NEWCHAT': '1'})
        ok = os.path.exists(o); log = r.stdout + r.stderr
        print(f'g{g}_h{s}', '받음' if ok else '실패', f'{time.time() - t0:.0f}초', '' if ok else log[-200:].replace('\n', ' '), flush=True)
        if not ok and '한도' in log: print('한도 — 멈춤'); sys.exit(9)

def split(s):
    cells = json.load(open(f'{D}/cells.json'))
    out = os.path.join(ROOT, f'art/gpt_h{s}r'); os.makedirs(out, exist_ok=True); cnt = 0
    for g, grp in enumerate(cells):
        f = f'{D}/out/g{g}_h{s}.png'
        if not os.path.exists(f): continue
        im = Image.open(f).convert('RGB')
        if im.size != (CW * C, CH * R): im = im.resize((CW * C, CH * R), Image.LANCZOS)
        for k, c in enumerate(grp):
            x0, y0, x1, y1 = c['src']; dx0, dy0, dx1, dy1 = c['dst']
            # 머리가 칸 밖으로 커질 수 있으니 칸 전체를 같은 배율로 되돌린다
            kx, ky = (k % C) * CW, (k // C) * CH
            sc = (x1 - x0) / (dx1 - dx0)
            cell = im.crop((kx, ky, kx + CW, ky + CH)).resize((round(CW * sc), round(CH * sc)), Image.LANCZOS)
            page = Image.new('RGB', tuple(c['size']), 'white')
            page.paste(cell, (round(x0 - (dx0 - kx) * sc), round(y0 - (dy0 - ky) * sc)))
            page.save(f'{out}/{c["name"]}.png'); cnt += 1
    print(f'gpt_h{s}r: {cnt}장')

if __name__ == '__main__':
    cmd = sys.argv[1]
    if cmd == 'make': make()
    elif cmd == 'extra': make(sys.argv[2:])   # extra 프레임이름... → 다음 번호 시트로 덧붙임
    elif cmd == 'run': run(int(sys.argv[2]), [int(x) for x in sys.argv[3:]])
    elif cmd == 'split': split(int(sys.argv[2]))
