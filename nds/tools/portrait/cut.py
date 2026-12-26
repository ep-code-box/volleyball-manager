#!/usr/bin/env python3
"""ChatGPT 초상 시트(3×2칸)를 한 명·한 표정씩 잘라 게임 초상 원본을 만든다.

  python3 nds/tools/portrait/cut.py 시트폴더 출력폴더 [확인시트.png]

시트: emo_이름.png (여섯 표정), mix_번호.png (mix.json 의 여섯 명). 이름 → 키는 nds/portraits/people.json 과 names.tsv.
얼굴 크기·눈높이를 맞춘다: 칸마다 머리 꼭대기와 턱(목이 시작되는 좁은 곳)을 재서 같은 자리·같은 크기로 놓는다.
"""
import json, sys
from pathlib import Path
import numpy as np
from PIL import Image
from scipy import ndimage
R = Path(__file__).resolve().parents[3]; SRC, OUT = Path(sys.argv[1]), Path(sys.argv[2]); OUT.mkdir(parents=True, exist_ok=True)
KEY = {v["name"]: k for k, v in json.load(open(R / "nds/portraits/people.json")).items()}
KEY.update({x.split("|")[1]: x.split("|")[0] for x in open(R / "nds/portraits/names.tsv", encoding="utf-8").read().split("\n") if "|" in x})
EMO = ["", "_smile", "_sad", "_fierce", "_surprise", "_angry"]
W, H = 448, 544                        # 게임 초상 112×136 의 네 배


def cells(im):
    """칸마다 (그 칸, 인물 마스크). 칸을 넘은 머리카락은 칸 안쪽만 쓴다"""
    cw, ch = im.width / 3, im.height / 2
    for i in range(6):
        x, y = i % 3, i // 3; yield im.crop((round(x * cw), round(y * ch), round((x + 1) * cw), round((y + 1) * ch)))


def measure(c):
    a = np.asarray(c).astype(float); bg = np.median(np.concatenate([a[:12].reshape(-1, 3), a[:120, :12].reshape(-1, 3), a[:120, -12:].reshape(-1, 3)]), 0)
    m = np.abs(a - bg).max(-1) > 22; m[-3:] = 0; lab, n = ndimage.label(m); s = ndimage.sum(m, lab, range(1, n + 1)); m = lab == 1 + int(np.argmax(s))
    # 피부: 머리·외곽선·옷보다 밝고 붉은 기운 → 얼굴 폭이 가장 넓은 곳과 목
    top = np.where(m.any(1))[0][0]
    return m, top, bg


def main():
    sheets = sorted(SRC.glob("emo_*.png")) + sorted(SRC.glob("mix_*.png")); mix = json.load(open(SRC / "mix.json")); done = []
    for f in (x for x in sheets if x.stat().st_size > 10000):
        kind, n = f.stem.split("_", 1); im = Image.open(f).convert("RGB")
        cs = list(cells(im)); names = [KEY[n] + e for e in EMO] if kind == "emo" else [KEY[x] for x in mix[int(n)]]
        for c, name in zip(cs, names):
            m, top, bg = measure(c); s = H / c.height * 1.0
            # 어깨 폭의 한가운데(칸 아래쪽)와 머리 가운데의 중간을 화면 가운데로
            yb = int(c.height * .30); row = np.where(m[max(0, yb - 40):yb + 40].any(0))[0]; low = np.where(m[int(c.height * .9)])[0]
            cx = (np.median(np.where(m[yb - 40:yb + 40])[1]) * .7 + (low[0] + low[-1]) / 2 * .3)
            w = W / s; x0 = int(np.clip(cx - w / 2, 0, c.width - w)); o = c.crop((x0, 0, int(x0 + w), c.height)).resize((W, H), Image.LANCZOS)
            o.save(OUT / f"{name}.png"); done.append(name)
    print(len(done), "장")
    if len(sys.argv) > 3:
        cols = 12; o = Image.new("RGB", (cols * 114, -(-len(done) // cols) * 138), (30, 34, 56))
        for i, k in enumerate(done): o.paste(Image.open(OUT / f"{k}.png").resize((112, 136), Image.LANCZOS), (i % cols * 114, i // cols * 138))
        o.resize((o.width * 3 // 2, o.height * 3 // 2), Image.LANCZOS).save(sys.argv[3])


main()
