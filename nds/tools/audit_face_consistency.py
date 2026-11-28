#!/usr/bin/env python3
"""몸 크기 검사와 별개로 원화의 얼굴 폭을 실제 표시 배율에서 비교한다.

코 근처 피부 연결 성분을 찾는다. 손·목과 이어진 성분이나 관절 검출
오류가 있으므로 결과는 검토 후보이며 자동 합격 판정에 사용하지 않는다.
원화·롬을 변경하면 측정 기준도 다시 만들어야 한다.
"""
from pathlib import Path
import hashlib
import json
import re

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage
from preview_sprite_color import array

ROOT = Path(__file__).resolve().parents[1]
BASELINE = ROOT / 'art/face_audit_20261128/baseline.json'


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def face_box(rgb, nose):
    """코에 가장 가까운 피부 성분의 경계와 코까지 거리를 반환한다."""
    r, g, b = rgb.astype(float).transpose(2, 0, 1)
    skin = (r > 150) & (r-g > 4) & (r-g < 85) & (g-b > 3) & (r-b > 20)
    labels, _ = ndimage.label(skin, np.ones((3, 3)))
    y, x = np.nonzero(skin)
    if not len(x):
        return None, None
    distances = (x-nose[0])**2 + (y-nose[1])**2
    nearest = int(np.argmin(distances))
    yy, xx = np.nonzero(labels == labels[y[nearest], x[nearest]])
    return [int(xx.min()), int(yy.min()), int(xx.max()+1), int(yy.max()+1)], float(np.sqrt(distances[nearest]))


def main():
    baseline = json.loads(BASELINE.read_text())
    scale_ratios = {}
    if sha256(ROOT / 'source/sprite_data.c') != baseline['sprite_sha256']:
        source = (ROOT/'source/sprite_data.c').read_text()
        header = (ROOT/'source/sprite_data.h').read_text()
        names = re.findall(r'^\s+FR_(\w+),', header, re.M)
        digest = hashlib.sha256(bytes(array(source, 'SPR_LZ'))).hexdigest()
        if digest != baseline.get('compressed_sha256'):
            raise SystemExit('롬 텍셀이 바뀌었으므로 실제 표시 배율과 측정 기준을 갱신해야 한다.')
        body = re.search(r'const SprFrame SPR_FRAMES\[\] = \{(.*?)\n\};', source, re.S)[1]
        metas = [list(map(int, re.findall(r'-?\d+', v))) for v in re.findall(r'\{([^{}]+)\}', body)]
        if len(metas) != len(baseline['frames']):
            raise SystemExit('프레임 수가 바뀌었으므로 재측정해야 한다.')
        for frame in baseline['frames']:
            current = metas[frame['hair']*len(names)+names.index(frame['pose'])]
            old = frame['frame_meta']
            if current[:6]+current[7:] != old[:6]+old[7:]:
                raise SystemExit('표시 배율 외 프레임 기준점이 바뀌었으므로 재측정해야 한다.')
            scale_ratios[frame['hair'], frame['pose']] = current[6]/old[6]
    out = ROOT / 'gfx/face_audit'
    out.mkdir(parents=True, exist_ok=True)
    font_path = Path('/System/Library/Fonts/AppleSDGothicNeo.ttc')
    font = ImageFont.truetype(str(font_path), 14) if font_path.exists() else ImageFont.load_default()
    results, crops = [], {}
    for frame in baseline['frames']:
        frame = dict(frame)
        hair, pose = frame['hair'], frame['pose']
        frame['scale'] *= scale_ratios.get((hair, pose), 1.0)
        path = ROOT / f'art/gpt_h{hair}/{pose}.png'
        if sha256(path) != frame['source_sha256']:
            raise SystemExit(f'원화가 바뀌었으므로 관절과 배율 재측정 필요: {path}')
        im = Image.open(path).convert('RGB')
        pts = frame['points']
        row = dict(hair=hair, pose=pose, face_width=None, box=None, review=[])
        nose = pts[0] if pts else None
        if nose is None:
            row['review'].append('코 검출 없음')
        else:
            box, distance = face_box(np.asarray(im), nose)
            row['box'] = box
            if box:
                width = (box[2]-box[0])*frame['scale']
                height = (box[3]-box[1])*frame['scale']
                row['face_width'] = width
                if distance*frame['scale'] > 2:
                    row['review'].append('코와 피부 성분 거리 큼')
                if not 4 <= width <= 17 or not 5 <= height <= 22:
                    row['review'].append('피부 성분에 목·손 혼입 또는 얼굴 누락 가능')
                ears = [pts[i] for i in (16, 17) if pts[i] is not None]
                if ears:
                    ear = max(ears, key=lambda p: abs(p[0]-nose[0]))
                    span = abs(ear[0]-nose[0])
                    # 현재 원화는 오른쪽을 향한다. 코 앞의 팔이나 귀 뒤로
                    # 이어진 목을 얼굴 폭으로 잘못 확정하지 않는다.
                    if span < 1 or box[2] > nose[0]+span*.30 or box[0] < ear[0]-span*.40:
                        row['review'].append('코·귀 범위 밖 피부 혼입 가능')
                else:
                    row['review'].append('귀 검출 없음')
                diag = ImageDraw.Draw(im)
                diag.rectangle(box, outline='cyan', width=2)
            # 오래된 SprFrame.hx/hy 대신 원화에서 다시 검출한 코를 쓴다.
            radius = 13/frame['scale']
            crop = im.crop((round(nose[0]-radius), round(nose[1]-radius),
                            round(nose[0]+radius), round(nose[1]+radius)))
            crops[hair, pose] = crop.resize((156, 156))
        if frame['aspect_error'] > .08:
            row['review'].append('원화→롬 배율 역산 경계 오차 큼')
        results.append(row)
    for hair in range(4):
        group = [r for r in results if r['hair'] == hair]
        idle = next(r for r in group if r['pose'] == 'IDLE0')['face_width']
        sheet = Image.new('RGB', (1800, 2100), '#c7c7c7')
        draw = ImageDraw.Draw(sheet)
        for i, row in enumerate(group):
            width = row['face_width']
            row['relative_idle_width'] = width/idle if width and idle else None
            x, y = i % 10*180, i//10*210
            draw.text((x+4, y+2), row['pose'], font=font, fill='black')
            label = f'{width:.1f} / {width/idle:.0%}' if width and idle else '측정 누락'
            if row['review'] and width:
                label = '수치 미확정'
            draw.text((x+4, y+20), label, font=font, fill='black')
            if (hair, row['pose']) in crops:
                sheet.paste(crops[hair, row['pose']], (x+12, y+42))
            if row['review']:
                draw.text((x+4, y+192), '수동 검토 필요', font=font, fill='darkred')
        sheet.save(out / f'h{hair}_face_widths.png')
    (out/'face_measurements.json').write_text(json.dumps(results, ensure_ascii=False, indent=2)+'\n')
    print(f'{len(results)}프레임 얼굴 검토 자료 생성. 피부 높이는 목이 포함되므로 얼굴 높이로 판정하지 않는다.')
    print('가로폭도 손·원근·얼굴 방향에 영향을 받는다. 청록 경계를 보고 확인해야 한다.')


if __name__ == '__main__':
    main()
