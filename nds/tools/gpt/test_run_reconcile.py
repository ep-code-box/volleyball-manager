"""달리기 교정 시 다른 동작과 기존 후보를 보존하고 새 순서만 교체하는지 검사한다."""
import contextlib
import copy
import io
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from PIL import Image
import layer_batch as batch
import motion_detail
from reconcile_run_motion import reconcile


class RunReconcileTests(unittest.TestCase):
    def test_old_order_is_archived_and_corrected_once(self):
        with tempfile.TemporaryDirectory() as temporary:
            folder=Path(temporary)/'queue'
            original=motion_detail.base_tracks
            def old_tracks(root,plan):
                tracks=original(root,plan)
                run=next(t for t in tracks if t['id']=='run')
                run['nodes']=[dict(time=round(i*.66/6,6),job=f'body/RUN{i%6}') for i in range(7)]
                run['distance_per_cycle']=None
                return tracks
            lock=batch.safari_lock
            with patch.object(batch,'safari_lock',side_effect=lambda:lock(Path(temporary)/'lock')):
                with patch.object(motion_detail,'base_tracks',side_effect=old_tracks),contextlib.redirect_stdout(io.StringIO()):
                    batch.prepare(folder,['side_level'],batch.ROOT/'art/gpt_h1/IDLE0.png',inbetweens=2)
                before=json.loads((folder/'plan.json').read_text());detail=json.loads((folder/'motion_detail.json').read_text())
                old=next(t for t in detail['tracks'] if t['id']=='run')
                key=next(f['job'] for f in old['frames'] if f['generated']);job=next(j for j in before['jobs'] if j['id']==key)
                path=folder/job['output'];path.parent.mkdir(parents=True,exist_ok=True);Image.new('RGB',(96,96),'red').save(path)
                batch.atomic_json(folder/'state.json',{'jobs':{key:{'state':'candidate','output_sha256':batch.digest(path)}}})
                with contextlib.redirect_stdout(io.StringIO()):reconcile(folder)
                after=json.loads((folder/'plan.json').read_text());newdetail=json.loads((folder/'motion_detail.json').read_text())
                batch.load(folder)
                self.assertEqual(len(before['jobs']),len(after['jobs']))
                self.assertFalse(path.exists())
                self.assertTrue(list((folder/'archive').glob('run_order_*/'+job['output'])))
                new=next(t for t in newdetail['tracks'] if t['id']=='run')
                self.assertEqual([n['job'] for n in new['nodes']],['body/RUN0','body/RUN4','body/RUN1','body/RUN2','body/RUN5','body/RUN3','body/RUN0'])
                self.assertEqual(new['distance_per_cycle'],2.28)
                for track in detail['tracks']:
                    if track['id']!='run':self.assertEqual(track,next(t for t in newdetail['tracks'] if t['id']==track['id']))
                first=batch.digest(folder/'plan.json')
                with contextlib.redirect_stdout(io.StringIO()):reconcile(folder)
                self.assertEqual(first,batch.digest(folder/'plan.json'))


if __name__=='__main__':unittest.main()
