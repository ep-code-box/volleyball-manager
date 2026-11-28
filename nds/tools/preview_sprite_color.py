#!/usr/bin/env python3
"""기존 원화의 NDS 32색 보존 변환 비교. 게임 데이터는 건드리지 않는다.

실행: python3 nds/tools/preview_sprite_color.py
출력: nds/gfx/color_study/compare.png, 자세별 A3I5 및 공통 RGB555 팔레트
원화색 고정 실험이므로 선수별 피부·머리·팀색 교체는 아직 포함하지 않는다.
"""
from pathlib import Path
import re
import numpy as np
from PIL import Image, ImageDraw, ImageFont
import mkanim

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'gfx/color_study'
POSES = [('IDLE0', '준비'), ('PASS1', '리시브'), ('HIT', '스파이크')]


def array(source, name):
    body = re.search(r'\b' + name + r'\[\][^=]*=\s*\{(.*?)\};', source, re.S)[1]
    return [int(x) for x in re.findall(r'\d+', body)]


def unpack(data, start, width=96, height=112):
    """현재 게임에 들어간 LZ77 프레임을 그대로 읽는다."""
    assert data[start] == 0x10
    size = int.from_bytes(bytes(data[start + 1:start + 4]), 'little')
    pos, result = start + 4, bytearray()
    while len(result) < size:
        flags = data[pos]
        pos += 1
        for bit in range(7, -1, -1):
            if len(result) >= size:
                break
            if flags & (1 << bit):
                a, b = data[pos:pos + 2]
                pos += 2
                length, distance = (a >> 4) + 3, ((a & 15) << 8 | b) + 1
                for _ in range(length):
                    result.append(result[-distance])
            else:
                result.append(data[pos])
                pos += 1
    packed=np.frombuffer(result,np.uint8)
    if len(packed)==height*width:return packed.reshape(height,width)
    if len(packed)==160*128 and width<=160 and height<=128:
        return packed.reshape(128,160)[:height,:width]
    raise ValueError('압축 프레임 크기 불일치')


def original(name, current):
    """현재 프레임의 인물 영역 크기·위치에 같은 원화를 맞춘다."""
    rgb = np.asarray(Image.open(ROOT / f'art/gpt_h0/{name}.png').convert('RGB'))
    mkanim.XLMODE = mkanim.STYLE3 = True
    mask = mkanim.remove_pockets(rgb, mkanim.biggest_component(~mkanim.bg_mask(rgb)))
    sy, sx = np.nonzero(mask)
    ty, tx = np.nonzero(current >> 5)
    crop = rgb[sy.min():sy.max() + 1, sx.min():sx.max() + 1]
    alpha = mask[sy.min():sy.max() + 1, sx.min():sx.max() + 1].astype(np.float32)
    size = (int(tx.max() - tx.min() + 1), int(ty.max() - ty.min() + 1))
    # 배경의 흰색이 가장자리에 섞이지 않도록 알파를 미리 곱해서 축소한다.
    a = np.asarray(Image.fromarray(alpha, 'F').resize(size, Image.Resampling.LANCZOS)).clip(0, 1)
    premul = crop.astype(np.float32) * alpha[..., None]
    channels = [np.asarray(Image.fromarray(premul[..., k], 'F').resize(size, Image.Resampling.LANCZOS)) for k in range(3)]
    color = np.stack(channels, axis=2) / np.maximum(a[..., None], 1e-5)
    rgba = np.zeros((112, 96, 4), np.uint8)
    small = np.dstack([color.clip(0, 255).astype(np.uint8), np.zeros(a.shape, np.uint8)])
    # uint8 곱셈이 넘치지 않게 알파를 별도로 계산한다.
    small[..., 3] = np.round(np.round(a * 7) * 255 / 7).astype(np.uint8)
    rgba[ty.min():ty.max() + 1, tx.min():tx.max() + 1] = small
    return rgba


def main():
    import argparse
    parser = argparse.ArgumentParser(description='16색 생성 데이터와 원화 보존 변환을 비교합니다')
    parser.add_argument('--source-dir', type=Path, default=ROOT / 'source', help='비교할 16색 sprite_data.c/.h 폴더')
    args = parser.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    source = (args.source_dir / 'sprite_data.c').read_text()
    header = (args.source_dir / 'sprite_data.h').read_text()
    if '#define SPR_PAL_COLORS 32' in header:
        parser.error('16색 변환 기준이 필요합니다. --source-dir로 기존 sprite_data.c/.h 폴더를 지정하세요')
    names = re.findall(r'^\s+FR_(\w+),', header, re.M)
    data, offsets = array(source, 'SPR_LZ'), array(source, 'SPR_LZ_OFF')
    current = [unpack(data, offsets[names.index(name)]) for name, _ in POSES]
    rgba = [original(name, frame) for (name, _), frame in zip(POSES, current)]
    # 세 자세가 하나의 팔레트를 함께 쓴다.
    pixels = np.concatenate([r[..., :3][r[..., 3] >= 128] for r in rgba])
    palette_image = Image.fromarray(pixels.reshape(1, -1, 3)).quantize(colors=31, method=Image.Quantize.MEDIANCUT)
    palette = np.asarray(palette_image.getpalette(), np.uint8).reshape(-1, 3)[:31]
    palette = palette >> 3
    palette = ((palette.astype(np.uint16) * 255 + 15) // 31).astype(np.uint8)
    oldpal = np.asarray([(0, 0, 0), (26, 20, 30), (241, 199, 165), (205, 155, 122),
                         (77, 63, 88), (46, 38, 53), (208, 66, 69), (145, 46, 48),
                         (255, 255, 255), (32, 30, 48), (20, 18, 32), (32, 30, 48),
                         (240, 240, 244), (168, 168, 180), (20, 14, 30), (255, 255, 255)], np.uint8)
    # 비교는 같은 빨간 상의·보라색 머리로 한다.
    oldpal = ((oldpal.astype(np.uint16) >> 3) * 255 // 31).astype(np.uint8)
    fontpath = '/System/Library/Fonts/AppleSDGothicNeo.ttc'
    font = ImageFont.truetype(fontpath, 20)
    smallfont = ImageFont.truetype(fontpath, 15)
    sheet = Image.new('RGB', (1020, 940), '#151a28')
    draw = ImageDraw.Draw(sheet)
    draw.text((24, 14), 'NDS 선수 표현 비교 — 같은 원화 · 같은 96×112 칸', font=font, fill='white')
    draw.text((24, 46), '왼쪽: 현재 색 분류 / 오른쪽: 원화 선·명암 보존 32색 실험', font=smallfont, fill='#bfc8dc')
    draw.text((24, 70), '각 자세 아래는 축소 표시(높이 56칸). 확대는 2배. 실제 에뮬레이터 화면은 아님.', font=smallfont, fill='#bfc8dc')
    for row, ((name, label), packed, r) in enumerate(zip(POSES, current, rgba)):
        rgb = r[..., :3].astype(np.int32)
        dist = ((rgb[..., None, :] - palette.astype(np.int32)[None, None]) ** 2).sum(axis=3)
        indices = dist.argmin(axis=2).astype(np.uint8)
        alpha = np.round(r[..., 3].astype(float) * 7 / 255).astype(np.uint8)
        raw = (alpha << 5) | (indices + 1)
        raw[alpha == 0] = 0
        (OUT / f'{name}.a3i5').write_bytes(raw.tobytes())
        improved = np.dstack([palette[indices], np.round(alpha.astype(float) * 255 / 7).astype(np.uint8)])
        baseline = np.dstack([oldpal[packed & 31], np.round((packed >> 5).astype(float) * 255 / 7).astype(np.uint8)])
        y = 110 + row * 270
        draw.text((24, y), label, font=font, fill='white')
        for col, arr in enumerate((baseline, improved)):
            sprite = Image.fromarray(arr, 'RGBA')
            sprite.save(OUT / f'{name}_{col}.png')
            # 같은 배경·배율로 원본 크기와 축소 크기를 나란히 표시한다.
            x = 145 + col * 440
            panel = Image.new('RGBA', (420, 245), '#c67a4c')
            panel.alpha_composite(sprite.resize((192, 224), Image.Resampling.NEAREST), (0, 10))
            panel.alpha_composite(sprite.resize((48, 56), Image.Resampling.NEAREST), (220, 140))
            panel.alpha_composite(sprite, (300, 90))
            sheet.paste(panel.convert('RGB'), (x, y))
    # RGB555: 투명용 0번 + 공통 31색.
    p5 = palette.astype(np.uint16) >> 3
    words = p5[:, 0] | (p5[:, 1] << 5) | (p5[:, 2] << 10)
    (OUT / 'palette.rgb555').write_bytes(b'\0\0' + words.astype('<u2').tobytes())
    sheet.save(OUT / 'compare.png')
    print(f'비교본: {OUT / "compare.png"}')


if __name__ == '__main__':
    main()
