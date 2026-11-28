#!/usr/bin/env python3
"""측정한 관절 좌표를 사파리 생성 배치의 검토 가이드로 추가한다. 생성·승인·게임 적용은 하지 않는다."""
import argparse
import json
from pathlib import Path

from PIL import Image, ImageDraw

from layer_batch import DEFAULT_OUT, ROOT, atomic_json, digest, load, safari_lock, target


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, default=DEFAULT_OUT)
    parser.add_argument('--recipe', type=Path, default=ROOT/'art/hifive_joint_targets_20261128.json')
    args = parser.parse_args()
    recipe = json.loads(args.recipe.read_text())
    # 진행 중인 사파리 생성의 요청·참조를 바꾸지 않는다.
    with safari_lock():
        folder, plan, _ = load(args.out)
        by_id = {j['id']: j for j in plan['jobs']}
        prepared = []
        for guide in recipe['guides']:
            job = by_id[guide['job']]
            source = target(folder, by_id[guide['source_job']]['output'])
            if digest(source) != guide['source_sha256']:
                raise ValueError(f'측정 이후 기준 원본이 바뀜: {guide["source_job"]}')
            points = {int(k): tuple(v) for k, v in guide['points'].items()}
            if set(points) != {5, 6, 7}:
                raise ValueError('움직이는 팔의 어깨·팔꿈치·손목 좌표가 필요함')
            with Image.open(source) as original:
                image = original.convert('RGB')
            if any(len(p) != 2 or not (0 <= p[0] < image.width and 0 <= p[1] < image.height) for p in points.values()):
                raise ValueError('관절 좌표가 원본 캔버스 밖에 있음')
            draw = ImageDraw.Draw(image)
            for a, b in ((5, 6), (6, 7)):
                draw.line((points[a], points[b]), fill=(0, 100, 255), width=7)
            for x, y in points.values():
                draw.ellipse((x-9, y-9, x+9, y+9), fill=(0, 100, 255))
            path = folder/'review/generated_geometry'/(job['id'].split('/')[-1]+'_guide_v2.png')
            prompt_path = target(folder, job['prompt'])
            prompt = prompt_path.read_text().split('\n정밀 수정 지시:')[0]
            prompt += '\n정밀 수정 지시:'+guide['instruction']
            prepared.append((job, image, path, prompt_path, prompt))
        for job, image, path, prompt_path, prompt in prepared:
            path.parent.mkdir(parents=True, exist_ok=True)
            image.save(path)
            job['inputs'] = [i for i in job['inputs'] if 'file' not in i or '_guide_' not in i['file']]+[{'file': str(path)}]
            job['references'] = [p for p in job['references'] if '_guide_' not in p]+[str(path)]
            prompt_path.write_text(prompt)
        atomic_json(folder/'plan.json', plan)
    print(f'관절 가이드 {len(prepared)}건 준비. 기존 후보는 retry로 보관한 뒤 run한다. 게임 적용 없음.')


if __name__ == '__main__':
    main()
