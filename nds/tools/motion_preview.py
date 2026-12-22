#!/usr/bin/env python3
"""연결 자세 검토용 움직임. 게임에 반영하지 않고 시안 GIF를 만든다.

자세 측정: HF_HUB_OFFLINE=1 <OpenPose 환경의 python> tools/motion_preview.py measure <그림 폴더>
움직임: python3 tools/motion_preview.py animate <그림 폴더> <출력.gif>
비교: python3 tools/motion_preview.py compare <기존 폴더> <보강 폴더> <출력.gif>
"""
from pathlib import Path
import json
import math
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont


def ordered(folder):
    import re
    return sorted(Path(folder).glob('*.png'), key=lambda p: int(re.search(r'(\d+)$', p.stem)[1]))


def split_grid(source, folder, cols, rows):
    import cutsheet
    from scipy import ndimage
    folder = Path(folder)
    folder.mkdir(parents=True, exist_ok=True)
    rgb = np.asarray(Image.open(source).convert('RGB'))
    foreground = ~cutsheet.background_mask(rgb)
    labels, _ = ndimage.label(foreground, np.ones((3, 3)))
    counts = np.bincount(labels.ravel())
    counts[0] = 0
    h, w = rgb.shape[:2]
    seen = set()
    # 격자선으로 자르면 높은 손이 잘리거나 다음 줄 머리 조각이 섞인다.
    # 실제 연결된 인물 덩어리를 찾고, 격자는 시간 순서 판정에만 쓴다.
    for label in np.argsort(counts)[-cols * rows:]:
        mask = labels == label
        yy, xx = np.nonzero(mask)
        x0, x1, y0, y1 = xx.min(), xx.max() + 1, yy.min(), yy.max() + 1
        c = min(cols - 1, int((x0 + x1) / 2 * cols / w))
        r = min(rows - 1, int((y0 + y1) / 2 * rows / h))
        i = r * cols + c
        assert i not in seen, f'같은 칸의 인물이 둘입니다: {i + 1}'
        seen.add(i)
        rgba = np.dstack([rgb[y0:y1, x0:x1], mask[y0:y1, x0:x1].astype(np.uint8) * 255])
        crop = Image.fromarray(rgba)
        crop = crop.crop(crop.getbbox())
        crop.save(folder / f'pose_{i + 1}.png')
    print(f'격자 자르기: {cols * rows}자세', flush=True)


def measure(folder):
    from controlnet_aux import OpenposeDetector
    detector = OpenposeDetector.from_pretrained('lllyasviel/Annotators')
    result = []
    for path in ordered(folder):
        im = Image.open(path).convert('RGB')
        poses = detector.detect_poses(np.asarray(im))
        if not poses:
            raise ValueError(f'자세 측정 실패: {path}')
        points = max(poses, key=lambda p: sum(q is not None for q in p.body.keypoints)).body.keypoints
        pts = [None if p is None else [p.x * im.width, p.y * im.height] for p in points]
        hips = [pts[i] for i in (8, 11) if pts[i] is not None]
        if not hips or pts[1] is None:
            raise ValueError(f'몸통 측정 실패: {path}')
        hip = np.mean(hips, axis=0).tolist()
        pairs = [(1, 8, 45), (1, 11, 45), (8, 9, 48), (11, 12, 48), (9, 10, 45), (12, 13, 45), (2, 3, 30), (5, 6, 30)]
        ratios = [math.dist(pts[a], pts[b]) / target for a, b, target in pairs if pts[a] and pts[b]]
        scale = 1 / float(np.percentile(ratios, 75))
        result.append(dict(file=path.name, hip=hip, scale=scale, points=pts))
        print(f'{path.name}: 골반 {hip[0]:.1f},{hip[1]:.1f} 배율 {scale:.3f}', flush=True)
    (Path(folder) / 'motion.json').write_text(json.dumps(result, ensure_ascii=False, indent=2) + '\n')


def assets(folder):
    frames = json.loads((Path(folder) / 'motion.json').read_text())
    median = float(np.median([f['scale'] for f in frames]))
    for f in frames:
        # 자세 검출기의 원근·가림 오차가 프레임마다 몸 크기 변동으로 보이지 않게 제한한다.
        f['scale'] = min(max(f['scale'], median * 0.97), median * 1.03)
        im = Image.open(Path(folder) / f['file']).convert('RGBA')
        f['image'] = im.resize((round(im.width * f['scale']), round(im.height * f['scale'])), Image.Resampling.LANCZOS)
    return frames


def hip_height(t):
    # 발을 딛는 구간 → 공중의 포물선 → 착지 충격 흡수. 골반 위치를 연속으로 움직인다.
    if t < 0.2:
        return 0.72 + 0.23 * (t / 0.2) ** 2
    if t < 1.05:
        u = (t - 0.2) / 0.85
        return 0.95 + 0.70 * 4 * u * (1 - u)
    if t < 1.2:
        return 0.95 - 0.23 * (t - 1.05) / 0.15
    return 0.72


def frame_at(n, t):
    if n == 6:
        times = [0, 0.15, 0.35, 0.55, 0.67, 1.05]
    elif n == 12:
        times = [0, 0.1, 0.2, 0.3, 0.4, 0.5, 0.55, 0.62, 0.74, 0.86, 1.0, 1.1]
    else:
        raise ValueError(f'자세 개수는 6 또는 12여야 합니다: {n}')
    return max(i for i, start in enumerate(times) if start <= t)


def panel(frames, t, title):
    canvas = Image.new('RGBA', (360, 390), '#f5f1e9')
    draw = ImageDraw.Draw(canvas)
    fontpath = '/System/Library/Fonts/AppleSDGothicNeo.ttc'
    font = ImageFont.truetype(fontpath, 19)
    small = ImageFont.truetype(fontpath, 13)
    draw.text((16, 12), title, font=font, fill='#222a3a')
    draw.line((16, 344, 344, 344), fill='#bbb3a6', width=1)
    f = frames[frame_at(len(frames), t)]
    im = f['image']
    x = round(190 - f['hip'][0] * f['scale'])
    y = round(344 - hip_height(t) * 105 - f['hip'][1] * f['scale'])
    # 지면에 있는 준비·착지 자세는 발을 바닥에 고정한다. 공중 자세도 바닥을 뚫지 않는다.
    index = frame_at(len(frames), t)
    grounded = index in ((0, 1, 5) if len(frames) == 6 else (0, 1, 11))
    if grounded:
        y = 344 - im.height
    else:
        y = min(y, 344 - im.height)
    canvas.alpha_composite(im, (x, y))
    draw.text((16, 359), '연결 자세 검토용 · 게임 화면 아님', font=small, fill='#555d6a')
    return canvas.convert('RGB')


def animate(folders, output):
    data = [assets(f) for f in folders]
    images = []
    # 50fps로 위치를 움직이되 자세는 실제 그림으로만 전환한다. 잔상·교차 흐림 없음.
    for i in range(80):
        t = min(i / 50, 1.35)
        panels = [panel(d, t, f'{len(d)}자세 · 스파이크') for d in data]
        im = Image.new('RGB', (360 * len(panels), 390), '#f5f1e9')
        for j, p in enumerate(panels):
            im.paste(p, (360 * j, 0))
        images.append(im)
    images[0].save(output, save_all=True, append_images=images[1:], duration=20, loop=0, disposal=2, optimize=False)
    print(f'움직임 저장: {output}', flush=True)


def nds_preview(folder, output):
    import re
    frames = assets(folder)
    source = (Path(__file__).resolve().parents[1] / 'source/sprite_data.c').read_text()
    body = re.search(r'const uint8_t SPR_RGB\[32\]\[3\] = \{(.*?)\n\};', source, re.S)[1]
    palette = np.array(list(map(int, re.findall(r'\d+', body))), np.int32).reshape(32, 3)
    scale = 0.30
    for f in frames:
        im = f['image']
        rgba = np.array(im.resize((round(im.width * scale), round(im.height * scale)), Image.Resampling.LANCZOS))
        idx = ((rgba[..., :3].astype(np.int32)[..., None, :] - palette[None, None, 1:]) ** 2).sum(3).argmin(2) + 1
        rgba[..., :3] = palette[idx]
        rgba[..., 3] = np.round(np.round(rgba[..., 3].astype(float) * 7 / 255) * 255 / 7).astype(np.uint8)
        f['small'] = Image.fromarray(rgba)
    images = []
    font = ImageFont.truetype('/System/Library/Fonts/AppleSDGothicNeo.ttc', 12)
    for i in range(80):
        t = min(i / 50, 1.35)
        index = frame_at(len(frames), t)
        f, im = frames[index], frames[index]['small']
        x = round(138 - f['hip'][0] * f['scale'] * scale)
        y = round(164 - hip_height(t) * 105 * scale - f['hip'][1] * f['scale'] * scale)
        y = min(y, 164 - im.height)
        if index in (0, 1, 11):
            y = 164 - im.height
        canvas = Image.new('RGBA', (256, 192), '#e18a4d')
        draw = ImageDraw.Draw(canvas)
        draw.text((8, 8), '선수 키 약 60칸 · 표시 크기 참고', font=font, fill='#182239')
        draw.text((8, 176), '32색·8단계 알파 / 게임 화면 아님', font=font, fill='#182239')
        draw.line((16, 164, 240, 164), fill='#fff3dd')
        canvas.alpha_composite(im, (x, y))
        images.append(canvas.convert('RGB').resize((512, 384), Image.Resampling.NEAREST))
    images[0].save(output, save_all=True, append_images=images[1:], duration=20, loop=0, disposal=2, optimize=False)


def timing_revision(folder, output):
    """발 지지점·실제 체공시간·빠른 타격으로 재생을 다시 잡은 두 번째 시안."""
    frames = assets(folder)
    assert len(frames) == 12
    for f in frames:
        # 몸통 길이를 기준으로 같은 선수의 크기를 맞춘다. 자세 검출기 전체 비율의 흔들림을 피한다.
        torso = math.dist(f['points'][1], f['hip'])
        f['scale'] = 44 / torso
        src = Image.open(Path(folder) / f['file']).convert('RGBA')
        im = src.resize((round(src.width * f['scale']), round(src.height * f['scale'])), Image.Resampling.LANCZOS)
        f['image'] = im
        a = np.asarray(im)[..., 3]
        bottom = np.nonzero(a > 127)[0].max()
        yy, xx = np.nonzero((a > 127) & (np.arange(im.height)[:, None] >= bottom - 3))
        f['foot'] = (float(xx.mean()), float(bottom))
        f['hip_px'] = np.array(f['hip']) * f['scale']
    times = [0, .10, .18, .24, .29, .34, .37, .40, .46, .54, .64, .72]
    takeoff, touchdown = .18, .64
    first, last = frames[2], frames[10]
    start_h = first['foot'][1] - first['hip_px'][1]
    end_h = last['foot'][1] - last['hip_px'][1]
    start_x = 175 + first['hip_px'][0] - first['foot'][0]
    end_x = 175 + last['hip_px'][0] - last['foot'][0]
    fontpath = '/System/Library/Fonts/AppleSDGothicNeo.ttc'
    font = ImageFont.truetype(fontpath, 19)
    small = ImageFont.truetype(fontpath, 13)
    images, trace = [], []
    for i in range(75):
        t = i / 50
        index = max(k for k, start in enumerate(times) if start <= t)
        # 착지 뒤 다시 준비 자세로 돌아가 반복 경계에서 몸이 순간 이동하지 않게 한다.
        if t >= 1.10:
            index = 0
        elif t >= .98:
            index = 1
        elif t >= .88:
            index = 10
        f, im = frames[index], frames[index]['image']
        if t < takeoff or t >= touchdown:
            foot_x = 175
            x, y = foot_x - f['foot'][0], 344 - f['foot'][1]
        else:
            u = (t - takeoff) / (touchdown - takeoff)
            # 중력 가속도 9.81m/s²로 계산한 체공 0.46초의 포물선.
            height = start_h * (1 - u) + end_h * u + .5 * 9.81 * (touchdown - takeoff) ** 2 * u * (1 - u) * 105
            x = start_x * (1 - u) + end_x * u - f['hip_px'][0]
            y = min(344 - height - f['hip_px'][1], 344 - f['foot'][1])
        canvas = Image.new('RGBA', (360, 390), '#f5f1e9')
        draw = ImageDraw.Draw(canvas)
        draw.text((16, 12), '체공·타격·착지 연결 수정 시안', font=font, fill='#222a3a')
        draw.line((16, 344, 344, 344), fill='#bbb3a6')
        canvas.alpha_composite(im, (round(x), round(y)))
        draw.text((16, 359), '체공·타격·착지 시간 조정 / 게임 화면 아님', font=small, fill='#555d6a')
        images.append(canvas.convert('RGB'))
        trace.append(dict(time=t, pose=index + 1, x=round(float(x), 2), y=round(float(y), 2)))
    images[0].save(output, save_all=True, append_images=images[1:], duration=20, loop=0, disposal=2, optimize=False)
    Path(output).with_suffix('.json').write_text(json.dumps(trace, ensure_ascii=False, indent=2) + '\n')
    contact = Image.new('RGB', (360 * 4, 390 * 3), 'white')
    for j, time in enumerate(times):
        contact.paste(images[math.ceil(time * 50)], ((j % 4) * 360, (j // 4) * 390))
    contact.save(Path(output).with_suffix('.png'))


if __name__ == '__main__':
    mode = sys.argv[1]
    if mode == 'measure':
        measure(sys.argv[2])
    elif mode == 'animate':
        animate([sys.argv[2]], sys.argv[3])
    elif mode == 'compare':
        animate(sys.argv[2:4], sys.argv[4])
    elif mode == 'split':
        split_grid(sys.argv[2], sys.argv[3], int(sys.argv[4]), int(sys.argv[5]))
    elif mode == 'nds':
        nds_preview(sys.argv[2], sys.argv[3])
    elif mode == 'timing':
        timing_revision(sys.argv[2], sys.argv[3])
