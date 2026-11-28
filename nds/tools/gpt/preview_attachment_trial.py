#!/usr/bin/env python3
"""검토한 생성 후보의 부착값으로 조립 미리보기만 만든다. 원본·게임 데이터는 바꾸지 않는다."""
import argparse
import hashlib
import json
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage
from layer_batch import ROOT


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--recipe', type=Path, default=ROOT/'art/attachment_trial_20261128.json')
    args = parser.parse_args()
    recipe = json.loads(args.recipe.read_text())
    folder = ROOT/recipe['source_folder']
    for name, sha in recipe['source_sha256'].items():
        path = folder/name
        if not path.exists() or hashlib.sha256(path.read_bytes()).hexdigest() != sha:
            raise SystemExit(f'측정한 원본과 다르거나 없음. 부착값 재검토 필요: {path}')
    output = ROOT/recipe.get('preview_folder', str(Path(recipe['source_folder'])/'review/attachment_trial'))
    output.mkdir(parents=True, exist_ok=True)
    parts = {}
    for layer in ['front', 'back']:
        part = recipe[layer]
        im = Image.open(folder/part['file']).convert('RGBA')
        parts[layer] = im.resize((round(im.width*part['scale']), round(im.height*part['scale'])), Image.Resampling.LANCZOS)
    rule = recipe['head_anchor_rule']
    font = ImageFont.truetype('/System/Library/Fonts/AppleSDGothicNeo.ttc', 20)
    sheet = Image.new('RGB', (len(recipe['frames'])*320, 400), 'white')
    animation, measured = [], []
    for i, source in enumerate(recipe['frames']):
        body = Image.open(folder/source['file']).convert('RGBA')
        rgb = np.asarray(body)[..., :3]
        # 검토용 전경 분리. 흰 장비 내부는 남기고 테두리에서 연결된 배경만 투명하게 한다.
        white = rgb.min(2) > 244
        seed = np.zeros(white.shape, bool)
        seed[[0, -1], :] = white[[0, -1], :]
        seed[:, [0, -1]] = white[:, [0, -1]]
        background = ndimage.binary_propagation(seed, mask=white)
        body.putalpha(Image.fromarray(np.where(background, 0, 255).astype(np.uint8)))
        yy, xx = np.indices(white.shape)
        r, g, b = rgb.astype(float).transpose(2, 0, 1)
        x0, y0, x1, y1 = rule['roi']
        skin = (r > 150) & (r-g > 8) & (r-b > 20) & (yy >= y0) & (yy < y1) & (xx >= x0) & (xx < x1)
        sy, _ = np.nonzero(skin)
        if not len(sy):
            raise SystemExit(f'{source["file"]}: 정수리 검토 기준 검출 실패')
        top = int(sy.min())
        crown_x = float(np.median(xx[skin & (yy < top+rule['top_band'])]))
        anchor = [crown_x+rule['offset_from_crown'][0], top+rule['offset_from_crown'][1]]
        canvas = Image.new('RGBA', body.size, 'white')

        def attach(layer):
            part = recipe[layer]
            offset = tuple(round(anchor[k]-part['pivot'][k]*part['scale']) for k in range(2))
            canvas.alpha_composite(parts[layer], offset)

        attach('back')
        canvas.alpha_composite(body)
        attach('front')
        # 이 구간의 팔은 머리와 겹치지 않는다. 다른 동작의 팔 가림을 검증한 결과가 아니다.
        canvas = canvas.convert('RGB')
        canvas.save(output/f'frame_{i}.png')
        sheet.paste(canvas.resize((320, 320), Image.Resampling.LANCZOS), (i*320, 40))
        ImageDraw.Draw(sheet).text((i*320+15, 12), source['label'], font=font, fill='black')
        canvas.crop((440, 25, 760, 270)).resize((640, 490)).save(output/f'head_{i}.png')
        frame = Image.new('RGB', (512, 552), 'white')
        frame.paste(canvas.resize((512, 512), Image.Resampling.LANCZOS), (0, 40))
        ImageDraw.Draw(frame).text((12, 10), '하이파이브 팔 뻗기 · 부착 시험', font=font, fill='black')
        animation.append(frame)
        measured.append({'source': source['file'], 'head_anchor': anchor})
    ImageDraw.Draw(sheet).text((15, 370), '공통 머리 부품 재사용 · 게임 적용 전 조립 미리보기', font=font, fill='black')
    sheet.save(output/'comparison.png')
    for speed in ['normal', 'slow']:
        animation[0].save(output/f'reach_{speed}.gif', save_all=True, append_images=animation[1:],
                          duration=recipe[f'{speed}_durations_ms'], disposal=2)
    (output/'measured_trial.json').write_text(json.dumps({'selected_for_game': False, 'frames': measured,
        'note': '정수리 피부 검출은 이 시험 원화에 맞춘 검토 보조값이다. 게임 부착 좌표 자동 확정 아님.'}, ensure_ascii=False, indent=2)+'\n')
    print(f'조립 시험 {len(animation)}장 저장: {output}')


if __name__ == '__main__':
    main()
