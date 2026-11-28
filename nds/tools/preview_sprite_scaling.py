#!/usr/bin/env python3
"""현재 롬 텍셀만 사용해 달리기 표시 배율 후보를 비교한다. 게임 데이터는 변경하지 않는다."""
from pathlib import Path
import json
import re

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from preview_sprite_color import array, unpack

ROOT = Path(__file__).resolve().parents[1]


def main():
    source = (ROOT/'source/sprite_data.c').read_text()
    names = re.findall(r'^\s+FR_(\w+),', (ROOT/'source/sprite_data.h').read_text(), re.M)
    body = re.search(r'const SprFrame SPR_FRAMES\[\] = \{(.*?)\n\};', source, re.S)[1]
    meta = [list(map(int, re.findall(r'-?\d+', v))) for v in re.findall(r'\{([^{}]+)\}', body)]
    body = re.search(r'const uint8_t SPR_RGB\[32\]\[3\] = \{(.*?)\n\};', source, re.S)[1]
    palette = np.array(list(map(int, re.findall(r'\d+', body))), np.uint8).reshape(32, 3)
    blob, offsets = array(source, 'SPR_LZ'), array(source, 'SPR_LZ_OFF')
    font = ImageFont.truetype('/System/Library/Fonts/AppleSDGothicNeo.ttc', 18)
    out = ROOT/'gfx/scale_comparison'
    out.mkdir(exist_ok=True, parents=True)
    sprites = {}
    for hair in range(4):
        for pose in ['IDLE0']+[f'WALK{i}' for i in range(8)]+[f'RUN{i}' for i in range(6)]:
            index = hair*len(names)+names.index(pose)
            m = meta[index]
            pixels = unpack(blob, offsets[index], m[7], m[8])
            rgba = np.dstack([palette[pixels & 31], np.round((pixels >> 5).astype(float)*255/7).astype(np.uint8)])
            sprites[hair, pose] = Image.fromarray(rgba), m

    def paste(canvas, hair, pose, x, ground, scale, magnify=2.2):
        sprite, m = sprites[hair, pose]
        q = m[6]/4096*scale*magnify
        sprite = sprite.resize((round(m[7]*q), round(m[8]*q)), Image.Resampling.NEAREST)
        canvas.paste(sprite, (round(x-m[3]*q), round(ground-m[9]*q)), sprite)

    modes = [('현재 배율', 1.0), ('달리기만 5% 축소', .95), ('달리기만 10% 축소', .90)]
    sheet = Image.new('RGB', (1080, 1200), '#dad7cf')
    draw = ImageDraw.Draw(sheet)
    for hair in range(4):
        for col, (label, scale) in enumerate(modes):
            x, y = col*360, hair*300
            draw.text((x+12, y+8), f'머리 {hair} · {label}', font=font, fill='black')
            for j, pose in enumerate(['IDLE0', 'WALK0', 'RUN0']):
                paste(sheet, hair, pose, x+58+j*115, y+260, scale if pose.startswith('RUN') else 1, 1.9)
                draw.text((x+22+j*115, y+272), ['대기', '걷기', '달리기'][j], font=font, fill='black')
            draw.line((x, y+261, x+359, y+261), fill='#8a8a8a')
    sheet.save(out/'all_hairs.png')
    # 대표 세트는 실제 텍셀을 확대해서 정지 비교와 전환 반복을 모두 제공한다.
    sheet.crop((0, 300, 1080, 600)).save(out/'short_pony.png')
    sequence = ['IDLE0']*8 + [f'WALK{i}' for _ in range(2) for i in range(8)] + [f'RUN{i}' for _ in range(3) for i in range(6)] + [f'WALK{i}' for i in range(8)]
    frames = []
    for pose in sequence:
        canvas = Image.new('RGB', (1080, 380), '#dad7cf')
        draw = ImageDraw.Draw(canvas)
        for col, (label, scale) in enumerate(modes):
            x = col*360
            draw.text((x+15, 12), label, font=font, fill='black')
            draw.text((x+15, 40), '달리기' if pose.startswith('RUN') else ('걷기' if pose.startswith('WALK') else '대기'), font=font, fill='black')
            draw.line((x, 340, x+359, 340), fill='#8a8a8a')
            paste(canvas, 1, pose, x+180, 340, scale if pose.startswith('RUN') else 1, 2.7)
        frames.append(canvas)
    frames[0].save(out/'transition.gif', save_all=True, append_images=frames[1:], duration=110, loop=0, disposal=2)
    (out/'settings.json').write_text(json.dumps({'note':'현재 롬 압축 텍셀의 표시 배율 비교. 에뮬레이터 화면이 아니며 게임 데이터 변경 없음.', 'run_scales':[v for _, v in modes]}, ensure_ascii=False, indent=2)+'\n')
    print('현재 롬 텍셀의 4세트 정지 비교·걷기↔달리기 전환 비교 생성:', out)


if __name__ == '__main__':
    main()
