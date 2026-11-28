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
    columns = min(4, len(recipe['frames']))
    rows = (len(recipe['frames'])+columns-1)//columns
    sheet = Image.new('RGB', (columns*320, rows*360+40), 'white')
    animation, measured, characters, heads = [], [], [], []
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
        canvas = Image.new('RGBA', body.size, (0, 0, 0, 0))

        def attach(layer):
            part = recipe[layer]
            offset = tuple(round(anchor[k]-part['pivot'][k]*part['scale']) for k in range(2))
            canvas.alpha_composite(parts[layer], offset)

        attach('back')
        canvas.alpha_composite(body)
        attach('front')
        characters.append(canvas.copy())
        # 이 구간의 팔은 머리와 겹치지 않는다. 다른 동작의 팔 가림을 검증한 결과가 아니다.
        background = Image.new('RGBA', body.size, 'white')
        background.alpha_composite(canvas)
        canvas = background.convert('RGB')
        canvas.save(output/f'frame_{i}.png')
        x, y = i % columns*320, i//columns*360
        sheet.paste(canvas.resize((320, 320), Image.Resampling.LANCZOS), (x, y+40))
        ImageDraw.Draw(sheet).text((x+15, y+12), source['label'], font=font, fill='black')
        head = canvas.crop((440, 25, 760, 270)).resize((640, 490))
        head.save(output/f'head_{i}.png')
        heads.append(head)
        frame = Image.new('RGB', (512, 552), 'white')
        frame.paste(canvas.resize((512, 512), Image.Resampling.LANCZOS), (0, 40))
        ImageDraw.Draw(frame).text((12, 10), recipe.get('title', '하이파이브 팔 뻗기 · 부착 시험'), font=font, fill='black')
        animation.append(frame)
        measured.append({'source': source['file'], 'source_sha256': recipe['source_sha256'][source['file']], 'head_anchor': anchor})
    ImageDraw.Draw(sheet).text((15, rows*360+10), '공통 머리 부품 재사용 · 게임 적용 전 조립 미리보기', font=font, fill='black')
    sheet.save(output/'comparison.png')
    head_sheet = Image.new('RGB', (columns*256, rows*230+40), 'white')
    for i, head in enumerate(heads):
        x, y = i % columns*256, i//columns*230
        head_sheet.paste(head.resize((256, 196), Image.Resampling.LANCZOS), (x, y+28))
        ImageDraw.Draw(head_sheet).text((x+10, y+5), f'{i+1:02d} · 같은 머리 부품', font=font, fill='black')
    ImageDraw.Draw(head_sheet).text((12, rows*230+10), '수평 고개 각도의 부착 검토 · 얼굴은 프레임별 원화', font=font, fill='black')
    head_sheet.save(output/'head_comparison.png')
    for speed in ['normal', 'slow']:
        animation[0].save(output/f'reach_{speed}.gif', save_all=True, append_images=animation[1:],
                          duration=recipe[f'{speed}_durations_ms'], disposal=2)
    if recipe.get('pair_trial'):
        pair = recipe['pair_trial']
        q = pair['scale']
        root_x, root_y = pair['root_pivot']
        palm_x, _ = pair['palm_contact']
        contact_index = pair['contact_index']
        left_root = pair['left_root_x']
        right_root = left_root+2*(palm_x-root_x)*q
        pair_frames = []
        for i, character in enumerate(characters):
            # 한 명이 손을 들고 기다리고, 다른 한 명이 팔을 뻗는 역할을 구분한다.
            partner = characters[contact_index if i <= contact_index else i]
            left = character.resize((round(character.width*q), round(character.height*q)), Image.Resampling.LANCZOS)
            right = partner.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
            right = right.resize((round(right.width*q), round(right.height*q)), Image.Resampling.LANCZOS)
            stage = Image.new('RGBA', (500, 380), 'white')
            y = round(pair['ground']-root_y*q)
            stage.alpha_composite(left, (round(left_root-root_x*q), y))
            stage.alpha_composite(right, (round(right_root-(partner.width-1-root_x)*q), y))
            ImageDraw.Draw(stage).text((10, 10), '두 선수 손 위치 · 조립 시험', font=font, fill='black')
            pair_frames.append(stage.convert('RGB'))
        pair_frames[contact_index].save(output/'pair_contact.png')
        pair_frames[0].save(output/'pair_slow.gif', save_all=True, append_images=pair_frames[1:],
                            duration=recipe['slow_durations_ms'], disposal=2)
    (output/'measured_trial.json').write_text(json.dumps({'selected_for_game': False, 'frames': measured,
        'note': '정수리 피부 검출은 이 시험 원화에 맞춘 검토 보조값이다. 게임 부착 좌표 자동 확정 아님.'}, ensure_ascii=False, indent=2)+'\n')
    print(f'조립 시험 {len(animation)}장 저장: {output}')


if __name__ == '__main__':
    main()
