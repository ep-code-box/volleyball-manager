"""관절 가이드가 바뀐 원본을 거부하고 재실행 시 요청문을 중복하지 않는지 확인한다."""
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from PIL import Image

import layer_batch as batch
import prepare_joint_guides as guides


class GuideTests(unittest.TestCase):
    def test_repeated_preparation_and_changed_source(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            source = folder/'candidates/body/start.png'
            source.parent.mkdir(parents=True)
            Image.new('RGB', (100, 100), 'white').save(source)
            prompt = folder/'prompts/middle.txt'
            prompt.parent.mkdir()
            prompt.write_text('기본 요청')
            plan = {'jobs': [dict(id='body/start', output='candidates/body/start.png'),
                dict(id='inbetween/middle', output='candidates/middle.png', prompt='prompts/middle.txt',
                     inputs=[{'job': 'body/start'}], references=[])]}
            recipe = folder/'recipe.json'
            recipe.write_text(json.dumps({'guides': [{'job': 'inbetween/middle', 'source_job': 'body/start',
                'source_sha256': batch.digest(source), 'points': {'5': [20, 20], '6': [40, 40], '7': [70, 30]},
                'instruction': '팔만 수정한다.'}]}))
            original_lock = batch.safari_lock
            with patch.object(guides, 'load', return_value=(folder, plan, {})), \
                 patch.object(guides, 'safari_lock', side_effect=lambda: original_lock(folder/'test.lock')), \
                 patch('sys.argv', ['prepare_joint_guides', '--out', str(folder), '--recipe', str(recipe)]):
                guides.main()
                first = prompt.read_text()
                guides.main()
                self.assertEqual(prompt.read_text(), first)
                self.assertEqual(len(plan['jobs'][1]['inputs']), 2)
                self.assertEqual(first.count('정밀 수정 지시:'), 1)
                image = Image.open(source).copy()
                image.putpixel((0, 0), (0, 0, 0))
                image.save(source)
                before = (folder/'plan.json').read_bytes()
                with self.assertRaisesRegex(ValueError, '기준 원본이 바뀜'):
                    guides.main()
                self.assertEqual((folder/'plan.json').read_bytes(), before)
                self.assertEqual(prompt.read_text(), first)


if __name__ == '__main__':
    unittest.main()
