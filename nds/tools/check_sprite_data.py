#!/usr/bin/env python3
"""선수 데이터의 프레임·방향·텍스처 칸 경계를 검사한다. 게임 파일은 바꾸지 않는다."""
from pathlib import Path
import re
import sys
import numpy as np
from preview_sprite_color import array, unpack

root = Path(__file__).resolve().parents[1]
source = (root / 'source/sprite_data.c').read_text()
header = (root / 'source/sprite_data.h').read_text()
r3 = (root / 'source/r3d.h').read_text()
names = re.findall(r'^\s+FR_(\w+),', header, re.M)
blob, offsets = array(source, 'SPR_LZ'), array(source, 'SPR_LZ_OFF')
sets = int(re.search(r'#define SPR_SETS (\d+)', header)[1])
width = int(re.search(r'#define SPR_W (\d+)', header)[1])
height = int(re.search(r'#define SPR_H (\d+)', header)[1])
meta_body = re.search(r'const SprFrame SPR_FRAMES\[\] = \{(.*?)\n\};', source, re.S)[1]
metas = [list(map(int, re.findall(r'-?\d+', row))) for row in re.findall(r'\{([^{}]+)\}', meta_body)]
errors, edge = [], []
if len(offsets) != len(names) * sets:
    errors.append('프레임 수와 머리 세트 수 불일치')
for i, offset in enumerate(offsets):
    name = f'머리{i // len(names)}:{names[i % len(names)]}'
    try:
        if offset % 4:
            errors.append(name + ': 압축 주소 정렬 오류')
        w, h, ground = metas[i][7:10]
        if int.from_bytes(bytes(blob[offset+1:offset+4]),'little')!=w*h:
            errors.append(name+': 실제 영역과 압축 해제 크기 불일치')
        packed = unpack(blob, offset, w, h)
        if np.any(packed[h:]) or np.any(packed[:, w:]):
            errors.append(name + ": 프레임 표시 영역 밖에 그림이 있음")
        alpha = packed >> 5
        if np.any((alpha > 0) & ((packed & 31) == 0)):
            errors.append(name + ': 불투명 칸에 투명 색 번호')
        if any(np.any(v >= 4) for v in (alpha[0, :w], alpha[h-1, :w], alpha[:h, 0], alpha[:h, w-1])):
            edge.append(name)
    except (IndexError, ValueError, AssertionError) as exc:
        errors.append(name + ': 압축 해제 실패 ' + str(exc))
if len(metas) != len(offsets) or any(len(row) != 10 or not 0 < row[6] <= 65535 for row in metas):
    errors.append('프레임 표시 배율 범위 또는 항목 수 오류')
for i, row in enumerate(metas):
    if len(row) != 10:
        continue
    w, h, ground = row[7:10]
    if not (0 < w <= width and w % 4 == 0 and 0 < ground < h <= height):
        errors.append(f'프레임 {i}: 표시 영역·바닥선 오류')
    if not (0 <= row[3] < w and 0 <= row[4] < w and 0 <= row[5] < h):
        errors.append(f'프레임 {i}: 발·손 기준점이 표시 영역 밖에 있음')
    if any(not -32768 <= row[j] <= 32767 for j in (0, 1, 3, 4, 5)):
        errors.append(f'프레임 {i}: 기준점 저장 범위 초과')
body = re.search(r'const uint(?:8|16)_t SPR_DIR\[\]\[4\] = \{(.*?)\n\};', source, re.S)[1]
dirs = [list(map(int, re.findall(r'\d+', row))) for row in re.findall(r'\{([^{}]+)\}', body)]
if len(dirs) != len(names) or any(f < 0 or f >= len(names) for row in dirs for f in row):
    errors.append('방향 프레임 표 범위 오류')
separate = sum(f != i for i, row in enumerate(dirs) for f in row)
macros = dict((k, int(v)) for k, v in re.findall(r'#define (SLOT_\w+|SLOTS_PER_BANK) (\d+)', r3))
cache_bytes=int(re.search(r'#define SPR_BYTES (\d+)',header)[1])
if cache_bytes%32 or any(row[7]*row[8]>cache_bytes for row in metas if len(row)==10):
    errors.append('압축 해제 캐시 크기 또는 정렬 오류')
if (width, height) != (macros['SLOT_W'], macros['SLOT_H']):
    errors.append('압축 프레임과 텍스처 행 간격 불일치')
if macros['SLOT_TOTAL'] < 12:
    errors.append('경기 선수 12명의 텍스처 칸 부족')
for slot in range(macros['SLOT_TOTAL']):
    local = slot % macros['SLOTS_PER_BANK']
    u = local % macros['SLOT_COLS'] * macros['SLOT_W']
    v = local // macros['SLOT_COLS'] * macros['SLOT_H']
    if u + macros['SLOT_W'] > 512 or v + macros['SLOT_H'] > 256:
        errors.append(f'텍스처 칸 {slot}: 뱅크 경계 초과')
print(f'검사: {sets}세트 × {len(names)}프레임, 텍스처 {macros["SLOT_TOTAL"]}칸')
print(f'별도 방향 그림 연결: {separate}/{len(names) * 4}')
print(f'그림 칸 가장자리에 닿는 프레임: {len(edge)}')
for name in edge:
    print('잘림 확인 필요:', name)
for error in errors:
    print('오류:', error)
print('데이터 경계 검사:', '실패' if errors else '통과')
if '--source' in sys.argv:
    from PIL import Image
    damaged = []
    for k in range(sets):
        for name in names:
            path = root / f'art/gpt_h{k}/{name}.png'
            rgb = np.asarray(Image.open(path).convert('RGB'))
            solid = rgb.min(2) < 200
            sides = [n for n, v in [('왼쪽', solid[:, 0]), ('오른쪽', solid[:, -1]), ('위', solid[0]), ('아래', solid[-1])] if v.sum() > 3]
            if sides:
                damaged.append(f'머리{k}:{name} ({", ".join(sides)})')
    print('원화 가장자리 잘림 후보:', len(damaged))
    for name in damaged:
        print('원화 확인 필요:', name)
raise SystemExit(bool(errors))
