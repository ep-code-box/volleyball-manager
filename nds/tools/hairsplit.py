# ChatGPT 헤어 시트 결과(~/Downloads/gpt_images/hairsheets/g<시트>_h<스타일>.png)를 칸별로 잘라 art/gpt_h<스타일>/<프레임>.png
#   칸 배치는 art/hair/sheets/groups.json (tools/gpt/hairsheet_queue.sh 가 쓴 모음 시트와 같다: 4열×4행, 칸 256×384)
#   다 잘랐으면: 세트마다 bodylen.py → SPRITE_SETS=gpt_h0,gpt_h1,gpt_h2,gpt_h3 python3 tools/mksprite.py
import os, json, glob, sys
from PIL import Image
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
G = json.load(open(os.path.join(ROOT, 'art/hair/sheets/groups.json')))
IN = os.path.expanduser(os.environ.get('SHEETS', '~/Downloads/gpt_images/hairsheets'))   # 체형까지 고친 것: SHEETS=~/Downloads/gpt_images/bodysheets
CW, CH, C = 256, 384, 4
cnt = {}
for f in sorted(glob.glob(os.path.join(IN, 'g*_h*.png'))):
    g, s = os.path.basename(f)[1:-4].split('_h'); g, s = int(g), int(s)
    im = Image.open(f).convert('RGB')
    if im.size != (CW * C, CH * 4): im = im.resize((CW * C, CH * 4), Image.LANCZOS)
    out = os.path.join(ROOT, f'art/gpt_h{s}'); os.makedirs(out, exist_ok=True)
    for k, n in enumerate(G[g]):
        x, y = (k % C) * CW, (k // C) * CH
        im.crop((x, y, x + CW, y + CH)).resize((CW * 2, CH * 2), Image.LANCZOS).save(os.path.join(out, n + '.png'))   # 2배: 부위 판정(3배 해상도)에 여유
        cnt[s] = cnt.get(s, 0) + 1
print({f'h{s}': n for s, n in sorted(cnt.items())}, '/', sum(len(x) for x in G), '프레임씩')
