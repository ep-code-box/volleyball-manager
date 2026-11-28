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
        # 운송 대역 검사는 실제 생성 중인 사파리 잠금과 분리한다.
        original_lock = batch.safari_lock
        self.lock_patch = patch.object(batch, 'safari_lock',
            side_effect=lambda path=None: original_lock(path or Path(self.tmp.name)/'검사용.lock'))
        self.lock_patch.start()
        with contextlib.redirect_stdout(io.StringIO()):
            self.plan = batch.prepare(self.folder, ['side_level'], batch.ROOT/'art/gpt_h1/IDLE0.png', inbetweens=0)
        self.calls = []

    def tearDown(self):
        self.lock_patch.stop()
        self.tmp.cleanup()

    def generate(self, inputs, prompt, destination, log):
        self.calls.append((inputs, prompt))
        image = Image.new('RGBA', (96, 96), (0, 0, 0, 0))
        ImageDraw.Draw(image).rectangle((24, 24, 72, 72), fill=(len(self.calls)*29 % 255, 40, 100, 255))
        image.save(destination)
        log.write_text('검사용 결과 저장')
        return 0

    def run_jobs(self, only=None, limit=0, generate=None):
        with contextlib.redirect_stdout(io.StringIO()):
            return batch.run(self.folder, only=only, limit=limit, generate=generate or self.generate)

    def test_disabled_generation_keeps_existing_state_and_never_calls_driver(self):
        self.run_jobs(['reference/body'])
        before=(self.folder/'state.json').read_bytes()
        (self.folder/'generation_policy.json').write_text(json.dumps({'generation_enabled':False}))
        self.calls.clear()
        self.assertEqual(self.run_jobs(['body/HIFIVE1']),75)
        self.assertFalse(self.calls)
        self.assertEqual((self.folder/'state.json').read_bytes(),before)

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
        self.assertIn('순백 불투명 배경', (self.folder/by_id['reference/body']['prompt']).read_text())
        self.assertIn('이 부품에는 뒤 묶음이 없다', (self.folder/hair['prompt']).read_text())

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

    def test_rest_and_idle_reuse_common_body_without_new_image_request(self):
        self.run_jobs(['body/HIFIVE5', 'body/IDLE0'])
        self.assertEqual(len(self.calls), 1)
        original = batch.digest(self.folder/'candidates/reference/body.png')
        state = json.loads((self.folder/'state.json').read_text())
        for name in ['HIFIVE5', 'IDLE0']:
            self.assertEqual(batch.digest(self.folder/f'candidates/body/{name}.png'), original)
            self.assertEqual(state['jobs']['body/'+name]['producer'], {'kind': 'reuse', 'source_job': 'reference/body'})
            self.assertIsNone(state['jobs']['body/'+name]['driver_sha256'])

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


class MotionTests(unittest.TestCase):
    tearDown = BatchTests.tearDown
    generate = BatchTests.generate
    run_jobs = BatchTests.run_jobs

    def setUp(self):
        BatchTests.setUp(self)
        with contextlib.redirect_stdout(io.StringIO()):
            self.plan = batch.add_motion(self.folder, 2)
        self.detail = json.loads((self.folder/'motion_detail.json').read_text())

    def test_contacts_and_loops_preserve_original_anchors(self):
        for track in self.detail['tracks']:
            self.assertEqual(track['frames'][0]['job'], track['nodes'][0]['job'])
            self.assertEqual(track['frames'][-1]['job'], track['nodes'][-1]['job'])
            times = [f['time'] for f in track['frames']]
            self.assertTrue(all(a < b for a, b in zip(times, times[1:])))
            for i, frame in enumerate(track['frames']):
                if frame['generated']:
                    self.assertGreaterEqual(frame['time']-track['frames'][i-1]['time'], 1/60-1e-6)
                    self.assertGreaterEqual(track['frames'][i+1]['time']-frame['time'], 1/60-1e-6)
            for c in track['contacts']:
                frame = next(f for f in reversed(track['frames']) if f['time'] <= c['time'])
                self.assertEqual(frame['job'], c['job'])
                for f in track['frames']:
                    if f['generated']:
                        self.assertFalse(c['time']+c['hold'][0] <= f['time'] <= c['time']+c['hold'][1])
            if track['loop']:
                self.assertEqual(track['frames'][0]['job'], track['frames'][-1]['job'])
        by_track = {t['id']: t for t in self.detail['tracks']}
        self.assertEqual(by_track['set']['contacts'][0]['job'], 'body/SET1')
        self.assertEqual(by_track['spike']['contacts'][0]['job'], 'body/HIT')
        self.assertEqual(by_track['hifive']['contacts'][0]['job'], 'body/HIFIVE3')

    def test_intermediate_has_both_endpoint_images_and_shared_body(self):
        job = next(j for j in self.plan['jobs'] if j['kind'] == 'inbetween')
        self.assertEqual(job['inputs'][1], {'job': 'reference/body'})
        self.assertEqual(job['inputs'][2], {'job': job['dependencies'][1]})
        self.assertEqual(job['inputs'][3], {'job': job['dependencies'][2]})
        text = (self.folder/job['prompt']).read_text()
        self.assertIn('반투명으로 겹치', text)
        self.assertIn('지지발', text)
        masks = [j for j in self.plan['jobs'] if j['kind'] == 'occlusion' and j['dependencies'] == [job['id']]]
        self.assertEqual(len(masks), 1)

    def test_transition_and_hair_tracks_and_scoped_dependencies(self):
        ids = {t['id'] for t in self.detail['tracks']}
        self.assertTrue({'walk_defense', 'defense_walk', 'carry_bounce', 'hifive_idle'} <= ids)
        self.assertTrue(any(name.startswith('hair_h2_') for name in ids))
        selected = batch.track_selection(self.folder, ['hifive'])
        jobs = batch.selected_jobs(self.plan, 'all', selected)
        self.assertTrue(any(j['kind'] == 'inbetween' for j in jobs))
        self.assertFalse(any(j['kind'] in ('hair', 'hair_between') for j in jobs))
        self.assertIn('body/HIFIVE3', {j['id'] for j in jobs})
        self.assertNotIn('body/RUN0', {j['id'] for j in jobs})

    def test_upgrade_preserves_existing_candidates_and_is_idempotent(self):
        self.run_jobs(['reference/body'])
        old = batch.digest(self.folder/'candidates/reference/body.png')
        count = len(self.plan['jobs'])
        with contextlib.redirect_stdout(io.StringIO()):
            again = batch.add_motion(self.folder, 2)
        self.assertEqual(len(again['jobs']), count)
        self.assertEqual(batch.digest(self.folder/'candidates/reference/body.png'), old)
        with self.assertRaises(ValueError):
            batch.add_motion(self.folder, 3)

    def test_motion_review_does_not_hide_missing_inbetweens(self):
        self.run_jobs(['body/HIFIVE5'])
        with contextlib.redirect_stdout(io.StringIO()):
            batch.motion_review(self.folder, ['hifive'])
        report = json.loads((self.folder/'review/motion/report.json').read_text())
        self.assertTrue(report[0]['missing'])
        self.assertNotIn('gif', report[0])

    def test_completed_motion_gif_uses_timing_and_marks_unmeasured_root(self):
        selected = batch.track_selection(self.folder, ['hifive_idle'])
        self.run_jobs(selected)
        with contextlib.redirect_stdout(io.StringIO()):
            batch.motion_review(self.folder, ['hifive_idle'])
        row = json.loads((self.folder/'review/motion/report.json').read_text())[0]
        self.assertFalse(row['missing'])
        self.assertTrue((self.folder/row['gif']).is_file())
        self.assertTrue(any('미측정' in note for note in row['review']))
        from PIL import ImageSequence
        with Image.open(self.folder/row['gif']) as gif:
            self.assertNotIn('loop', gif.info)
            duration = sum(frame.info['duration'] for frame in ImageSequence.Iterator(gif))
        self.assertAlmostEqual(duration/1000, .24+.15, delta=.02)
        detail = next(t for t in self.detail['tracks'] if t['id'] == 'hifive_idle')
        with contextlib.redirect_stdout(io.StringIO()):
            batch.retry(self.folder, detail['frames'][1]['job'], False)
            batch.motion_review(self.folder, ['hifive_idle'])
        self.assertFalse((self.folder/row['gif']).exists())

    def test_walk_gif_closes_once_without_duplicate_terminal_hold(self):
        chosen = batch.track_selection(self.folder, ['walk'])
        self.run_jobs(chosen)
        with contextlib.redirect_stdout(io.StringIO()):
            batch.motion_review(self.folder, ['walk'])
        row = json.loads((self.folder/'review/motion/report.json').read_text())[0]
        track = next(t for t in self.detail['tracks'] if t['id'] == 'walk')
        with Image.open(self.folder/row['gif']) as gif:
            self.assertEqual(gif.info['loop'], 0)
            self.assertEqual(gif.n_frames, len(track['frames'])-1)
            from PIL import ImageSequence
            self.assertEqual(sum(frame.info['duration'] for frame in ImageSequence.Iterator(gif)), 1080)

    def test_mismatched_canvas_is_not_warped_into_motion_preview(self):
        chosen = batch.track_selection(self.folder, ['walk_idle'])
        def different_sizes(inputs, prompt, destination, log):
            result = self.generate(inputs, prompt, destination, log)
            with Image.open(destination) as im:
                im.resize((96+len(self.calls), 96)).save(destination)
            return result
        self.run_jobs(chosen, generate=different_sizes)
        with contextlib.redirect_stdout(io.StringIO()):
            batch.motion_review(self.folder, ['walk_idle'])
        row = json.loads((self.folder/'review/motion/report.json').read_text())[0]
        self.assertNotIn('gif', row)
        self.assertTrue(any('캔버스' in note for note in row['review']))

    def test_new_prepare_includes_motion_plan_by_default(self):
        folder = Path(self.tmp.name)/'보강 기본값'
        with contextlib.redirect_stdout(io.StringIO()):
            plan = batch.prepare(folder, ['side_level'], batch.ROOT/'art/gpt_h1/IDLE0.png')
        self.assertEqual(plan['motion_detail']['samples_per_interval'], 2)
        self.assertTrue(any(j['kind'] == 'inbetween' for j in plan['jobs']))

    def test_partial_motion_requests_only_that_interval_and_labels_preview(self):
        selected = batch.track_selection(self.folder, ['hifive'], segment=0)
        actual = batch.selected_jobs(self.plan, 'all', selected)
        self.assertNotIn('body/HIFIVE2', {j['id'] for j in actual})
        self.run_jobs(selected)
        with contextlib.redirect_stdout(io.StringIO()):
            batch.motion_review(self.folder, ['hifive'], segment=0)
        row = json.loads((self.folder/'review/motion/report.json').read_text())[0]
        self.assertEqual(row['track'], 'hifive_segment_0')
        self.assertIn('전체 동작이 아니다', row['timing'])
        self.assertFalse(row['missing'])
        self.assertTrue((self.folder/row['gif']).exists())
        with self.assertRaises(ValueError):
            batch.track_selection(self.folder, ['walk', 'hifive'], segment=0)
        with self.assertRaises(ValueError):
            batch.track_selection(self.folder, ['hifive'], segment=99)

    def test_identical_rest_endpoints_have_no_extra_inbetween_requests(self):
        track = next(t for t in self.detail['tracks'] if t['id'] == 'hifive_idle')
        self.assertFalse(any(f['generated'] for f in track['frames']))

    def test_legacy_identical_endpoints_copy_without_new_generation(self):
        plan = json.loads((self.folder/'plan.json').read_text())
        job = dict(next(j for j in plan['jobs'] if j['kind'] == 'inbetween'))
        job.update(id='inbetween/legacy_rest', output='candidates/inbetween/legacy_rest.png',
                   prompt='prompts/legacy_rest.txt', dependencies=['reference/body', 'body/HIFIVE5', 'body/IDLE0'],
                   inputs=[{'file': str(batch.ROOT/'art/ref/style_ok_sheet.png')},
                           {'job': 'reference/body'}, {'job': 'body/HIFIVE5'}, {'job': 'body/IDLE0'}])
        (self.folder/'prompts/legacy_rest.txt').write_text('같은 대기 자세 사이')
        plan['jobs'].append(job)
        batch.atomic_json(self.folder/'plan.json', plan)
        self.run_jobs(['inbetween/legacy_rest'])
        self.assertEqual(len(self.calls), 1)
        self.assertEqual(batch.digest(self.folder/job['output']), batch.digest(self.folder/'candidates/reference/body.png'))


if __name__ == '__main__':
    unittest.main()
