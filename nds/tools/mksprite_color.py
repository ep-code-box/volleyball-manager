#!/usr/bin/env python3
"""확정 원화 → 선·명암 보존 32색 선수 데이터. 새 그림은 생성하지 않는다.

python3 nds/tools/mksprite_color.py
배치 기준은 sprite_layout.json. 자세별 직사각형과 같은 뼈 길이를 사용하고 손 위치를 다시 잰다.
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
GEOMETRY = {}
FRAME_W, FRAME_H = 160, 128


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


def retint(refresh=()):
    """기존 팔레트를 유지해 실제 영역으로 압축하고 선택한 원화만 다시 변환한다."""
    source = (ROOT / 'source/sprite_data.c').read_text()
    body = re.search(r'const uint8_t SPR_RGB\[32\]\[3\] = \{(.*?)\n\};', source, re.S)[1]
    palette = np.array(list(map(int, re.findall(r'\d+', body))), np.uint8).reshape(32, 3)
    body = re.search(r'const SprFrame SPR_FRAMES\[\] = \{(.*?)\n\};', source, re.S)[1]
    metas = [list(map(int, re.findall(r'-?\d+', row))) for row in re.findall(r'\{([^{}]+)\}', body)]
    data, offsets = bytes(array(source, 'SPR_LZ')), array(source, 'SPR_LZ_OFF')
    # 이미 보정된 표시 배율을 다시 곱하지 않도록 원래 저장 칸 배율을 읽는다.
    storage_scales = array(source, 'SPR_STORAGE_SCALE_Q12') if 'const uint16_t SPR_STORAGE_SCALE_Q12[]' in source else [m[6] for m in metas]
    header=(ROOT/'source/sprite_data.h').read_text()
    old_names=re.findall(r'^\s+FR_(\w+),',header,re.M)
    old_index={name:i for i,name in enumerate(old_names)}
    sets = []
    for k, st in enumerate(json.loads(LAYOUT.read_text())['sets']):
        table, compressed, output_meta = [], [], []
        for frame in st['frames']:
            name=frame['name']
            if st['art']+'/'+name in refresh or name not in old_index:
                rgba,meta=render(st['art'],frame)
                w,h,g=GEOMETRY[(st['art'],name)]
                delta=rgba[...,:3].astype(np.int32)[...,None,:]-palette[None,None,1:].astype(np.int32)
                idx=((delta**2).sum(3).argmin(2)+1).astype(np.uint8)
                packed=(rgba[...,3]<<5)|idx;packed[rgba[...,3]==0]=0;packed=packed[:h,:w]
                meta=meta+[RENDER_SCALE[(st['art'],name)],w,h,g]
            else:
                n=k*len(old_names)+old_index[name]
                meta=metas[n].copy();meta[6]=storage_scales[n];w,h,g=meta[7:10]
                packed=unpack(data,offsets[n],w,h)
            output_meta.append(meta)
            table.append((name,0,0,*meta[:6]))
            z=bytearray(lz10.compress(packed.copy().tobytes()));z.extend(bytes((-len(z))%4))
            compressed.append(bytes(z))
        sets.append(dict(table=table,lz=compressed,raw_n=sum(m[7]*m[8] for m in output_meta),stand_h=101,hair=bytes(512),art=st['art'],palette=palette.tolist(),groups=palette_groups(palette).tolist(),width=FRAME_W,height=FRAME_H,geometry=[m[7:10] for m in output_meta],scales=[m[6] for m in output_meta]))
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
            packed = unpack(blob, offsets[k * len(names) + i], *metas[k * len(names)+i][7:9])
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
    target_scale = base_scale * sizes['IDLE0'] / sizes[frame['name']]
    # 가로 동작은 넓고 낮게, 세로 동작은 좁고 높게 저장한다. 가로세로 배율은 같다.
    scale = min(target_scale, (FRAME_W - 4) / crop.shape[1], (FRAME_H - 8) / crop.shape[0])
    RENDER_SCALE[(art, frame['name'])] = round(4096 * target_scale / scale)
    size = (max(1, round(crop.shape[1] * scale)), max(1, round(crop.shape[0] * scale)))
    a = np.asarray(Image.fromarray(alpha).resize(size, Image.Resampling.LANCZOS)).clip(0, 1)
    premul = crop.astype(np.float32) * alpha[..., None]
    channels = [np.asarray(Image.fromarray(premul[..., k]).resize(size, Image.Resampling.LANCZOS)) for k in range(3)]
    color = (np.stack(channels, axis=2) / np.maximum(a[..., None], 1e-5)).clip(0, 255).astype(np.uint8)
    rgba = np.zeros((FRAME_H, FRAME_W, 4), np.uint8)
    # 복사는 4바이트 단위로 하고 실제 표시에는 이 프레임의 직사각형만 사용한다.
    width = (size[0] + 7) // 4 * 4
    height = size[1] + 8
    ground = height - 4
    GEOMETRY[(art, frame['name'])] = (width, height, ground)
    ox, oy = (width - size[0]) // 2, 4
    rgba[oy:oy + size[1], ox:ox + size[0], :3] = color
    rgba[oy:oy + size[1], ox:ox + size[0], 3] = np.round(a * 7).astype(np.uint8)
    # 색을 단순화하지 않고 손 측정에만 기존 부위 판정을 사용한다.
    labels = mkanim.classify(rgba[..., :3], rgba[..., 3] > 0, 0, height)
    name = frame['name']
    base = name.rsplit('_', 1)[0] if name.rsplit('_', 1)[-1] in anim_frames.DRAW_DIRS else name
    mode = frame.get('hand_mode', anim_frames.ANIM.get(base, ('', 0, 'up' if base.startswith(('SET', 'JUMPSET', 'BACKSET', 'BLOCK', 'OVERPASS')) else 'forward'))[2])
    meta = list(frame['meta'])
    # 칸 안의 배치가 달라진 만큼 머리·발 기준점도 옮긴다.
    ratio = min(size[0] / max(1, x1 - x0), size[1] / max(1, y1 - y0))
    meta[0] = round(ox + (meta[0] - x0) * ratio)
    meta[1] = round(oy + (meta[1] - y0) * ratio)
    meta[3] = round(ox + (meta[3] - x0) * ratio)
    if art == 'gpt_h1' and frame['name'] in ('WALK0', 'WALK1', 'WALK2', 'WALK3', 'UNDERSET'):
        fy, fx = np.nonzero(rgba[max(0, ground - 8):ground, :width, 3] >= 4)
        if len(fx):
            meta[3] = round(float(np.median(fx)))
    if 'anchor_x' in frame:
        meta[3] = round(ox + (frame['anchor_x'] - sx.min()) * scale)
    if 'head_xy' in frame:
        meta[0] = round(ox + (frame['head_xy'][0] - sx.min()) * scale)
        meta[1] = round(oy + (frame['head_xy'][1] - sy.min()) * scale)
    meta[4:] = mkanim.hand_xy(labels, mode)
    if 'hand_xy' in frame:
        meta[4:] = [round(ox+(frame['hand_xy'][0]-sx.min())*scale),round(oy+(frame['hand_xy'][1]-sy.min())*scale)]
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
        sheet = Image.new('RGBA', (10 * FRAME_W, ((len(frames) + 9) // 10) * FRAME_H), (31, 37, 48, 255))
        for i, ((r, meta), frame) in enumerate(zip(frames, st['frames'])):
            delta = r[..., :3].astype(np.int32)[..., None, :] - palette[None, None, 1:].astype(np.int32)
            idx = ((delta ** 2).sum(3).argmin(2) + 1).astype(np.uint8)
            raw = (r[..., 3] << 5) | idx
            raw[r[..., 3] == 0] = 0
            w,h,_=GEOMETRY[(st['art'],frame['name'])]
            z = bytearray(lz10.compress(raw[:h,:w].copy().tobytes()))
            z.extend(bytes((-len(z)) % 4))
            compressed.append(bytes(z))
            # mksprite.write_out 형식: 이름,u,v,hx,hy,ha,fx,nx,ny
            table.append((frame['name'], 0, 0, *meta))
            rgba = np.dstack([palette[idx], np.round(r[..., 3].astype(float) * 255 / 7).astype(np.uint8)])
            sheet.alpha_composite(Image.fromarray(rgba), ((i % 10) * FRAME_W, (i // 10) * FRAME_H))
        sheet.resize((sheet.width * 2, sheet.height * 2), Image.Resampling.NEAREST).save(OUT / f'{st["art"]}_all.png')
        sets.append(dict(table=table, lz=compressed, raw_n=sum(GEOMETRY[(st['art'],f['name'])][0]*GEOMETRY[(st['art'],f['name'])][1] for f in st['frames']), stand_h=101, hair=bytes(512), art=st['art'], palette=palette.tolist(), groups=groups.tolist(), width=FRAME_W, height=FRAME_H, geometry=[GEOMETRY[(st['art'], f['name'])] for f in st['frames']], scales=[RENDER_SCALE[(st['art'], f['name'])] for f in st['frames']]))
    mksprite.write_out(sets)


if __name__ == '__main__':
    import sys
    if '--capture-layout' in sys.argv:
        if LAYOUT.exists():
            raise SystemExit('배치 기준이 이미 있음: 덮어쓰지 않습니다')
        capture_layout()
    elif '--refresh' in sys.argv:
        retint(set(sys.argv[sys.argv.index('--refresh')+1:]))
    elif '--retint' in sys.argv:
        retint()
    else:
        main()
