#!/usr/bin/env python3
"""검토한 머리·몸통·다리 길이로 기존 똥머리 자세의 균등 표시 배율을 계산한다."""
from pathlib import Path
import hashlib
import json
import math
import statistics

ROOT = Path(__file__).resolve().parents[1]


def main():
    folder = ROOT/'art/face_audit_20261128'
    measure = json.loads((folder/'bun_head_measurements.json').read_text())
    baseline = json.loads((folder/'baseline.json').read_text())
    frames = {r['pose']: r for r in baseline['frames'] if r['hair'] == 2}
    ref = frames[measure['reference']]
    head_ref = measure['samples'][measure['reference']]['display_head_length']
    sizes = json.loads((ROOT/'art/gpt_h2/body_size.json').read_text())['size']
    ref_body = sizes[measure['reference']]*ref['scale']
    limits = {}
    segments = [[(1, 8), (1, 11)], [(8, 9), (11, 12)], [(9, 10), (12, 13)]]

    def bone(frame, pairs):
        pts = frame['points']
        values = [math.dist(pts[a], pts[b])*frame['scale'] for a, b in pairs
                  if pts and pts[a] and pts[b]]
        return max(values) if values else None

    profile, report = {}, []
    for name, sample in measure['samples'].items():
        path = ROOT/f'art/gpt_h2/{name}.png'
        assert hashlib.sha256(path.read_bytes()).hexdigest() == sample['source_sha256'], f'{name}: 원화 재측정 필요'
        ratios = [(sample['display_head_length']/head_ref, measure['head_weight'])]
        for pairs in segments:
            a, b = bone(frames[name], pairs), bone(ref, pairs)
            if a and b:
                ratios.append((a/b, measure['bone_weight']))
        # 각 부위의 상대 오차 제곱합 Σw(sr-1)²를 최소화하는 균등 배율.
        factor = sum(r*w for r, w in ratios)/sum(r*r*w for r, w in ratios)
        body_ratio = sizes[name]*frames[name]['scale']/ref_body
        # 얼굴을 맞추느라 다이빙 전신이 다시 작아지는 것을 막는다.
        low = max(measure['factor_bounds'][0], .94/body_ratio)
        high = min(measure['factor_bounds'][1], 1.06/body_ratio)
        limits[name] = low, high
        factor = max(low, min(high, factor))
        if name == measure['reference']:
            factor = 1.0
        profile[name] = factor
        report.append(dict(pose=name, head_before=ratios[0][0], factor=factor,
                           head_after=ratios[0][0]*factor, body_before=body_ratio))
    # 보행 도중 몸이 숨 쉬듯 커졌다 작아지지 않도록 달리기는 한 주기에 같은 배율.
    for prefix, count in [('RUN', 6), ('SIDE', 4)]:
        factor = statistics.median(profile[f'{prefix}{i}'] for i in range(count))
        low = max(limits[f'{prefix}{i}'][0] for i in range(count))
        high = min(limits[f'{prefix}{i}'][1] for i in range(count))
        assert low <= high, f'{prefix}: 공통 보행 배율 범위 없음'
        factor = max(low, min(high, factor))
        for i in range(count):
            profile[f'{prefix}{i}'] = factor
    for row in report:
        row['factor'] = profile[row['pose']]
        row['head_after'] = row['head_before']*row['factor']
        row['body_after'] = row['body_before']*row['factor']
    output = {'note':'기존 원화의 균등 표시 배율 보정. 정수리·턱과 몸통·다리를 함께 비교한 절충값이며 신체 비율의 완전 일치를 뜻하지 않는다.',
              'sets': {'gpt_h2': {n: round(v, 6) for n, v in profile.items() if abs(v-1) > .001}}}
    (ROOT/'tools/sprite_scale_corrections.json').write_text(json.dumps(output, ensure_ascii=False, indent=2)+'\n')
    (folder/'bun_scale_report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2)+'\n')
    print(f'똥머리 {len(profile)}자세 측정, {len(output["sets"]["gpt_h2"])}자세 보정')
    for n in ['RUN0', 'SET_CATCH', 'SET1', 'BLOCK0', 'BLOCK1', 'DIVE_FLIGHT', 'DIVE_LAND']:
        print(n, f'{profile[n]:.3f}배')


if __name__ == '__main__':
    main()
