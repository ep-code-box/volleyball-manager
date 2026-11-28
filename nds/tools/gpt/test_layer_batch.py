"""실제 사파리·ChatGPT를 실행하지 않고 큐의 재개·참조·실패 처리를 검증한다."""
import contextlib
import io
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
from types import SimpleNamespace

from PIL import Image, ImageDraw
import layer_batch as batch


class BatchTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.folder = Path(self.tmp.name)/'후보 폴더'
        with contextlib.redirect_stdout(io.StringIO()):
            self.plan = batch.prepare(self.folder, ['side_level'], batch.ROOT/'art/gpt_h1/IDLE0.png')
        self.calls = []

    def tearDown(self):
        self.tmp.cleanup()

    def generate(self, inputs, prompt, destination, log):
        self.calls.append((inputs, prompt))
        image = Image.new('RGBA', (96, 96), (0, 0, 0, 0))
        ImageDraw.Draw(image).rectangle((24, 24, 72, 72), fill='red')
        image.save(destination)
        log.write_text('검사용 결과 저장')
        return 0

    def run_jobs(self, only=None, limit=0, generate=None):
        with contextlib.redirect_stdout(io.StringIO()):
            return batch.run(self.folder, only=only, limit=limit, generate=generate or self.generate)

    def test_plan_covers_existing_frames_new_motions_and_layers(self):
        jobs = self.plan['jobs']
        kinds = batch.Counter(j['kind'] for j in jobs)
        self.assertEqual(kinds['body'], 99)
        self.assertEqual(kinds['cheer'], 6)
        self.assertEqual(kinds['hifive'], 6)
        self.assertEqual(kinds['occlusion'], 111)
        self.assertEqual(kinds['hair'], 16)
        by_id = {j['id']: j for j in jobs}
        hair = by_id['hair/h2/side_level/front_rest']
        self.assertEqual(hair['inputs'][1], {'job': 'reference/head_side_level'})
        self.assertEqual(by_id['body/HIFIVE1']['dependencies'], ['reference/body', 'body/HIFIVE0'])
        self.assertEqual(by_id['occlusion/HIFIVE1']['dependencies'], ['body/HIFIVE1'])
        hooks = json.loads((self.folder/'attachment_hooks.json').read_text())
        self.assertIsNone(hooks['poses']['HIFIVE0']['head_pivot'])
        self.assertFalse(hooks['poses']['HIFIVE0']['occlusion_reviewed'])

    def test_resume_generates_dependencies_once(self):
        self.run_jobs(['body/HIFIVE1'], limit=1)
        self.assertEqual(len(self.calls), 1)
        self.run_jobs(['body/HIFIVE1'])
        self.assertEqual(len(self.calls), 3)
        self.run_jobs(['body/HIFIVE1'])
        self.assertEqual(len(self.calls), 3)
        state = json.loads((self.folder/'state.json').read_text())
        self.assertTrue(all(not r['selected_for_game'] for r in state['jobs'].values()))

    def test_rate_limit_stops_before_downstream_and_can_resume(self):
        def limited(inputs, prompt, dest, log):
            log.write_text('ERR 이미지 생성 한도')
            return 9
        self.assertEqual(self.run_jobs(['body/HIFIVE1'], generate=limited), 9)
        self.assertFalse((self.folder/'candidates/body/HIFIVE0.png').exists())
        self.assertEqual(json.loads((self.folder/'state.json').read_text())['jobs']['reference/body']['state'], 'rate_limited')
        self.run_jobs(['body/HIFIVE1'])
        self.assertEqual(len(self.calls), 3)

    def test_changed_reference_never_silently_reuses_descendants(self):
        self.run_jobs(['body/HIFIVE1'])
        seed = self.folder/'candidates/reference/body.png'
        image = Image.open(seed).copy()
        image.putpixel((0, 0), (255, 255, 255, 255))
        image.save(seed)
        with self.assertRaisesRegex(ValueError, 'stale'):
            self.run_jobs(['body/HIFIVE1'])
        self.assertEqual(len(self.calls), 3)

    def test_untracked_output_is_not_overwritten(self):
        path = self.folder/'candidates/reference/body.png'
        path.parent.mkdir(parents=True)
        path.write_bytes('기존 파일'.encode())
        with self.assertRaisesRegex(ValueError, 'untracked'):
            self.run_jobs(['reference/body'])
        self.assertEqual(path.read_bytes(), '기존 파일'.encode())
        self.assertFalse(self.calls)

    def test_corrupt_image_is_not_promoted_to_candidate(self):
        def corrupt(inputs, prompt, dest, log):
            dest.write_bytes('손상된 결과'.encode())
            return 0
        with self.assertRaises(OSError):
            self.run_jobs(['reference/body'], generate=corrupt)
        self.assertFalse((self.folder/'candidates/reference/body.png').exists())
        state = json.loads((self.folder/'state.json').read_text())
        self.assertEqual(state['jobs']['reference/body']['state'], 'failed')

    def test_retry_archives_existing_images_and_dependent_receipts(self):
        self.run_jobs(['body/HIFIVE1'])
        old = batch.digest(self.folder/'candidates/body/HIFIVE1.png')
        with contextlib.redirect_stdout(io.StringIO()):
            batch.retry(self.folder, 'reference/body', True)
        archived = list((self.folder/'archive').glob('*/candidates/body/HIFIVE1.png'))
        self.assertEqual(len(archived), 1)
        self.assertEqual(batch.digest(archived[0]), old)
        self.assertFalse(json.loads((self.folder/'state.json').read_text())['jobs'])
        self.run_jobs(['body/HIFIVE1'])
        self.assertEqual(len(self.calls), 6)

    def test_review_flags_canvas_without_auto_resize_or_approval(self):
        self.run_jobs(['reference/body'])
        original = batch.digest(self.folder/'candidates/reference/body.png')
        with contextlib.redirect_stdout(io.StringIO()):
            batch.review(self.folder)
        report = json.loads((self.folder/'review/report.json').read_text())
        self.assertTrue(any('캔버스' in note for note in report[0]['review']))
        self.assertFalse(report[0]['selected_for_game'])
        self.assertEqual(batch.digest(self.folder/'candidates/reference/body.png'), original)
        self.assertTrue((self.folder/'review/candidates_001.png').is_file())

    def test_safari_lock_rejects_second_runner(self):
        lock = Path(self.tmp.name)/'브라우저.lock'
        with batch.safari_lock(lock):
            with self.assertRaisesRegex(ValueError, '사파리'):
                with batch.safari_lock(lock):
                    self.fail('동시 실행 허용됨')

    def test_existing_plan_is_preserved(self):
        digest = batch.digest(self.folder/'plan.json')
        with self.assertRaises(ValueError):
            batch.prepare(self.folder, ['side_level'], batch.ROOT/'art/gpt_h1/IDLE0.png')
        self.assertEqual(batch.digest(self.folder/'plan.json'), digest)

    def test_safari_transport_flattens_only_references_and_records_provenance(self):
        source = Path(self.tmp.name)/'투명,참조.png'
        Image.new('RGBA', (96, 96), (0, 0, 0, 0)).save(source)
        attempt = Path(self.tmp.name)/'운송'
        attempt.mkdir()
        destination, log = attempt/'result.png', attempt/'generation.log'

        def process(arguments, **kwargs):
            if arguments[0] == batch.sys.executable:
                self.assertEqual(kwargs['env']['NEWCHAT'], '1')
                for path in arguments[2].split(','):
                    with Image.open(path) as im:
                        self.assertEqual(im.mode, 'RGB')
                        self.assertEqual(im.getpixel((0, 0)), (255, 255, 255))
                self.generate([], '', Path(arguments[-1]), log)
                return SimpleNamespace(returncode=0)
            self.assertEqual(arguments[0], 'osascript')
            return SimpleNamespace(returncode=0, stdout='https://chatgpt.com/c/검사용\n')

        old = batch.digest(source)
        with patch.object(batch.subprocess, 'run', side_effect=process):
            self.assertEqual(batch.safari_generate([source], '검사용 요청', destination, log), 0)
        self.assertEqual(batch.digest(source), old)
        with Image.open(destination) as im:
            self.assertEqual(im.getpixel((0, 0))[3], 0)
        self.assertEqual(json.loads((attempt/'provenance.json').read_text())['conversation_url'],
                         'https://chatgpt.com/c/검사용')


if __name__ == '__main__':
    unittest.main()
