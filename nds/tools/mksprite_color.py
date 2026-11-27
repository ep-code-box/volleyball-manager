#!/usr/bin/env python3
"""확정 원화 → 선·명암 보존 32색 선수 데이터. 새 그림은 생성하지 않는다.

python3 nds/tools/mksprite_color.py
배치 기준은 sprite_layout.json. 기존 몸 크기를 유지하고 손 위치는 다시 잰다.
"""
from pathlib import Path
import json
import re
from functools import lru_cache
import numpy as np
from PIL import Image, ImageDraw
import anim_frames
import lz10
import mkanim
import mksprite
from preview_sprite_color import array, unpack

ROOT = Path(__file__).resolve().parents[1]
LAYOUT = Path(__file__).with_name('sprite_layout.json')
OUT = ROOT / 'gfx/color_study'
RENDER_SCALE = {}


def palette_groups(palette):
    """살색 그늘을 빨간 상의로 오인하지 않도록 색상·채도 조건을 함께 쓴다."""
    c = palette.astype(np.float32)
    r, g, b = c.T
    mx, mn = c.max(1), c.min(1)
    sat = (mx - mn) / np.maximum(mx, 1)
    groups = np.zeros(len(c), np.uint8)
    red = (r > 80) & (r > g * 1.6) & (r > b * 1.6) & (sat > 0.45)
    skin = (r > 140) & (r > g) & (r - b >= 15) & ~red
    hair = (mx >= 55) & (mx <= 115) & (sat < 0.45) & ~red
    groups[skin], groups[hair], groups[red] = 2, 4, 6
    return groups


def retint():
    """이미 변환한 프레임은 그대로 두고 생성기를 통해 팔레트 분류만 갱신한다."""
    source = (ROOT / 'source/sprite_data.c').read_text()
    body = re.search(r'const uint8_t SPR_RGB\[32\]\[3\] = \{(.*?)\n\};', source, re.S)[1]
    palette = np.array(list(map(int, re.findall(r'\d+', body))), np.uint8).reshape(32, 3)
    body = re.search(r'const SprFrame SPR_FRAMES\[\] = \{(.*?)\n\};', source, re.S)[1]
    metas = [list(map(int, re.findall(r'-?\d+', row))) for row in re.findall(r'\{([^{}]+)\}', body)]
    data, offsets = bytes(array(source, 'SPR_LZ')), array(source, 'SPR_LZ_OFF')
    offsets.append(len(data))
    sets = []
    for k, st in enumerate(json.loads(LAYOUT.read_text())['sets']):
        table, compressed = [], []
        for i, frame in enumerate(st['frames']):
            n = k * len(st['frames']) + i
            table.append((frame['name'], 0, 0, *metas[n][:6]))
            compressed.append(data[offsets[n]:offsets[n + 1]])
        sets.append(dict(table=table, lz=compressed, raw_n=len(table) * 96 * 112, stand_h=101, hair=bytes(512), art=st['art'], palette=palette.tolist(), groups=palette_groups(palette).tolist(), scales=[metas[k * len(table) + i][6] if len(metas[k * len(table) + i]) > 6 else 4096 for i in range(len(table))]))
    mksprite.write_out(sets)


def capture_layout():
    """기존 생성 데이터에서 몸 크기·발 기준을 한 번 추출한다."""
    source = (ROOT / 'source/sprite_data.c').read_text()
    header = (ROOT / 'source/sprite_data.h').read_text()
    names = re.findall(r'^\s+FR_(\w+),', header, re.M)
    blob, offsets = array(source, 'SPR_LZ'), array(source, 'SPR_LZ_OFF')
    body = re.search(r'const SprFrame SPR_FRAMES\[\] = \{(.*?)\n\};', source, re.S)[1]
    metas = [list(map(int, re.findall(r'-?\d+', row))) for row in re.findall(r'\{([^{}]+)\}', body)]
    sets = []
    for k in range(4):
        frames = []
        for i, name in enumerate(names):
            packed = unpack(blob, offsets[k * len(names) + i])
            y, x = np.nonzero(packed >> 5)
            frames.append(dict(name=name, box=[int(x.min()), int(y.min()), int(x.max()) + 1, int(y.max()) + 1], meta=metas[k * len(names) + i][:6]))
        sets.append(dict(art=f'gpt_h{k}', frames=frames))
    LAYOUT.write_text(json.dumps(dict(sets=sets), ensure_ascii=False, indent=2) + '\n')


@lru_cache(maxsize=4)
def body_reference(art):
    """머리 세트의 서 있는 몸 크기는 한 번만 잰다."""
    sizes = json.loads((ROOT / f'art/{art}/body_size.json').read_text())['size']
    idle = Image.open(ROOT / f'art/{art}/IDLE0.png').convert('RGB')
    irgb = np.asarray(idle)
    ifg = mkanim.biggest_component(~mkanim.bg_mask(irgb))
    iy = np.nonzero(ifg)[0]
    idle_box = next(f['box'] for st in json.loads(LAYOUT.read_text())['sets'] if st['art'] == art for f in st['frames'] if f['name'] == 'IDLE0')
    return (idle_box[3] - idle_box[1]) / (iy.max() - iy.min() + 1), sizes

def render(art, frame):
    rgb = np.asarray(Image.open(ROOT / f'art/{art}/{frame["name"]}.png').convert('RGB'))
    mkanim.XLMODE = mkanim.STYLE3 = True
    mask = mkanim.remove_pockets(rgb, mkanim.biggest_component(~mkanim.bg_mask(rgb)))
    sy, sx = np.nonzero(mask)
    crop = rgb[sy.min():sy.max() + 1, sx.min():sx.max() + 1]
    alpha = mask[sy.min():sy.max() + 1, sx.min():sx.max() + 1].astype(np.float32)
    x0, y0, x1, y1 = frame['box']
    # 자세별 옛 경계 상자에 끼워 맞추지 않고 같은 뼈 길이로 크기를 맞춘다.
    base_scale, sizes = body_reference(art)
    scale = base_scale * sizes['IDLE0'] / sizes[frame['name']]
    if not frame['name'].startswith(('DIG', 'DIVE', 'ROLL', 'PANCAKE')):
        # 기존 칸의 해상도는 유지하고 표시 배율로 몸 크기를 맞춘다.
        scale = min((x1 - x0) / crop.shape[1], (y1 - y0) / crop.shape[0])
    scale = min(scale, 94 / crop.shape[1], 104 / crop.shape[0])
    # 칸에 맞추느라 줄인 배율을 보관한다. 엔진은 같은 뼈 길이로 되돌려 표시한다.
    RENDER_SCALE[(art, frame['name'])] = round(4096 * base_scale * sizes['IDLE0'] / (scale * sizes[frame['name']]))
    size = (max(1, round(crop.shape[1] * scale)), max(1, round(crop.shape[0] * scale)))
    a = np.asarray(Image.fromarray(alpha).resize(size, Image.Resampling.LANCZOS)).clip(0, 1)
    premul = crop.astype(np.float32) * alpha[..., None]
    channels = [np.asarray(Image.fromarray(premul[..., k]).resize(size, Image.Resampling.LANCZOS)) for k in range(3)]
    color = (np.stack(channels, axis=2) / np.maximum(a[..., None], 1e-5)).clip(0, 255).astype(np.uint8)
    rgba = np.zeros((112, 96, 4), np.uint8)
    ox, oy = (96 - size[0]) // 2, 108 - size[1]
    rgba[oy:oy + size[1], ox:ox + size[0], :3] = color
    rgba[oy:oy + size[1], ox:ox + size[0], 3] = np.round(a * 7).astype(np.uint8)
    # 색을 단순화하지 않고 손 측정에만 기존 부위 판정을 사용한다.
    labels = mkanim.classify(rgba[..., :3], rgba[..., 3] > 0, 0, 112)
    name = frame['name']
    base = name.rsplit('_', 1)[0] if name.rsplit('_', 1)[-1] in anim_frames.DRAW_DIRS else name
    mode = anim_frames.ANIM.get(base, ('', 0, 'up' if base.startswith(('SET', 'JUMPSET', 'BACKSET', 'BLOCK', 'OVERPASS')) else 'forward'))[2]
    meta = list(frame['meta'])
    # 칸 안의 배치가 달라진 만큼 머리·발 기준점도 옮긴다.
    ratio = min(size[0] / max(1, x1 - x0), size[1] / max(1, y1 - y0))
    meta[0] = round(ox + (meta[0] - x0) * ratio)
    meta[1] = round(oy + (meta[1] - y0) * ratio)
    meta[3] = round(ox + (meta[3] - x0) * ratio)
    if art == 'gpt_h1' and frame['name'] in ('WALK0', 'WALK1', 'WALK2', 'WALK3', 'UNDERSET'):
        fy, fx = np.nonzero(rgba[-12:, :, 3] >= 4)
        if len(fx):
            meta[3] = round(float(np.median(fx)))
    meta[4:] = mkanim.hand_xy(labels, mode)
    return rgba, meta


def main():
    layout = json.loads(LAYOUT.read_text())['sets']
    rendered = []
    for st in layout:
        rendered.append([render(st['art'], f) for f in st['frames']])
        print(f'{st["art"]}: 원화 {len(st["frames"])}장 변환', flush=True)
    pixels = np.concatenate([r[..., :3][r[..., 3] >= 4] for frames in rendered for r, _ in frames])
    # 네 머리 세트·모든 자세가 같은 팔레트를 써 프레임 사이 색 변화가 없다.
    quant = Image.fromarray(pixels.reshape(1, -1, 3)).quantize(colors=31, method=Image.Quantize.MEDIANCUT)
    palette = np.array(quant.getpalette(), np.uint8).reshape(-1, 3)[:31]
    palette = ((palette.astype(np.uint16) >> 3) * 255 // 31).astype(np.uint8)
    palette = np.vstack([np.zeros((1, 3), np.uint8), palette])
    groups = palette_groups(palette)
    sets = []
    OUT.mkdir(parents=True, exist_ok=True)
    for st, frames in zip(layout, rendered):
        compressed, table = [], []
        sheet = Image.new('RGBA', (10 * 96, ((len(frames) + 9) // 10) * 112), (31, 37, 48, 255))
        for i, ((r, meta), frame) in enumerate(zip(frames, st['frames'])):
            delta = r[..., :3].astype(np.int32)[..., None, :] - palette[None, None, 1:].astype(np.int32)
            idx = ((delta ** 2).sum(3).argmin(2) + 1).astype(np.uint8)
            raw = (r[..., 3] << 5) | idx
            raw[r[..., 3] == 0] = 0
            z = bytearray(lz10.compress(raw.tobytes()))
            z.extend(bytes((-len(z)) % 4))
            compressed.append(bytes(z))
            # mksprite.write_out 형식: 이름,u,v,hx,hy,ha,fx,nx,ny
            table.append((frame['name'], 0, 0, *meta))
            rgba = np.dstack([palette[idx], np.round(r[..., 3].astype(float) * 255 / 7).astype(np.uint8)])
            sheet.alpha_composite(Image.fromarray(rgba), ((i % 10) * 96, (i // 10) * 112))
        sheet.resize((sheet.width * 2, sheet.height * 2), Image.Resampling.NEAREST).save(OUT / f'{st["art"]}_all.png')
        sets.append(dict(table=table, lz=compressed, raw_n=len(frames) * 96 * 112, stand_h=101, hair=bytes(512), art=st['art'], palette=palette.tolist(), groups=groups.tolist(), scales=[RENDER_SCALE[(st['art'], f['name'])] for f in st['frames']]))
    mksprite.write_out(sets)


if __name__ == '__main__':
    import sys
    if '--capture-layout' in sys.argv:
        if LAYOUT.exists():
            raise SystemExit('배치 기준이 이미 있음: 덮어쓰지 않습니다')
        capture_layout()
    elif '--retint' in sys.argv:
        retint()
    else:
        main()
