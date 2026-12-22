#!/usr/bin/env python3
"""롬 아이콘(32x32, 16색) 시안: 컨셉아트(art/ref/style_ok_sheet.png) 얼굴을 잘라 줄인다.
  python3 tools/mkicon.py   → art/icon/icon_A.png … (아이콘), art/icon/시안.png (크게 보기)"""
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont
R = Path(__file__).resolve().parents[1]; O = R / "art/icon"
src = Image.open(R / "art/ref/style_ok_sheet.png").convert("RGB")
C = {"A": ((990, 26, 1122, 158), "옆얼굴 (보내 주신 화면 오른쪽)"), "B": ((818, 18, 950, 150), "뒤돌아보는 얼굴 (가운데 1번)"), "C": ((554, 14, 694, 154), "앞쪽 얼굴 (4번)")}
F = lambda n: ImageFont.truetype("/System/Library/Fonts/AppleSDGothicNeo.ttc", n)
sheet = Image.new("RGB", (3 * 380 + 20, 480), (40, 44, 60)); d = ImageDraw.Draw(sheet)
for i, (k, (box, name)) in enumerate(C.items()):
    big = src.crop(box)
    a = np.asarray(big).astype(int); r, g, b = a[..., 0], a[..., 1], a[..., 2]                    # 자주색 배경만 밝은 노랑으로
    bg = Image.fromarray(((abs(r - 190) < 34) & (abs(g - 155) < 30) & (abs(b - 163) < 30) & (r - g > 14) & (b - g > 0)).astype(np.uint8) * 255).filter(ImageFilter.MedianFilter(5))
    big.paste((255, 206, 84), mask=bg)
    if k == "C":                                                                                  # 옆 선수가 뻗은 팔을 지운다
        ImageDraw.Draw(big).polygon([(0, 84), (22, 84), (25, 93), (29, 101), (31, 108), (36, 114), (44, 117), (50, 119), (53, 140), (0, 140)], fill=(255, 206, 84))
    # 얼굴 선(눈·눈썹·코·입)이 줄이면서 사라지지 않게: 피부 안의 어두운 선만 굵고 진하게
    a = np.asarray(big).astype(float); near = np.asarray(big.filter(ImageFilter.MinFilter(5))).astype(float); lum = a.mean(-1); dn = near.mean(-1)
    skin = np.asarray(Image.fromarray(((a[..., 0] > 225) & (a[..., 2] > 190)).astype(np.uint8) * 255).filter(ImageFilter.MaxFilter(5))) > 0
    w = (np.clip((205 - dn) / 90, 0, 1) * skin)[..., None]; big = Image.fromarray(np.clip(a * (1 - w) + near * .75 * w, 0, 255).astype(np.uint8))
    s = big.resize((32, 32), Image.LANCZOS).filter(ImageFilter.UnsharpMask(0.6, 90, 0))
    q = s.quantize(15, Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    p = [255, 0, 255] + q.getpalette()[:45]; im = Image.fromarray(np.asarray(q) + 1); im = im.convert("P"); im.putpalette(p + [0] * (768 - len(p)))   # 0번은 투명색 자리
    im.save(O / f"icon_{k}.png")
    v = im.convert("RGB"); x = 20 + i * 380
    sheet.paste(v.resize((320, 320), Image.NEAREST), (x, 60)); sheet.paste(v.resize((64, 64), Image.NEAREST), (x, 396)); sheet.paste(v, (x + 84, 412)); sheet.paste(big.resize((64, 64), Image.LANCZOS), (x + 256, 396))
    d.text((x, 20), f"{k}. {name}", font=F(20), fill="white"); d.text((x + 130, 418), "실제 크기 / 원화", font=F(15), fill=(190, 196, 215))
sheet.save(O / "시안.png")
