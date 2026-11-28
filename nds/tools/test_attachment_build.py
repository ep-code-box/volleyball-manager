"""검토 변환과 실제 C 부착 캐시를 임시 픽셀 자료로 검사한다. 게임 원화는 사용·교체하지 않는다."""
import contextlib
import hashlib
import io
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

import numpy as np
from PIL import Image,ImageDraw

import build_sprite_attachments as build
import lz10
import mksprite
from preview_sprite_color import array,unpack


class AttachmentBuildTests(unittest.TestCase):
    def fixture(self, root):
        folder=root/'inputs';folder.mkdir()
        body=Image.new('RGBA',(100,100),'white');ImageDraw.Draw(body).rectangle((45,20,55,80),fill=(230,30,40,255));body.save(folder/'body.png')
        Image.new('RGB',(100,100),'black').save(folder/'mask.png')
        hair=Image.new('RGBA',(12,12),(0,0,0,0));ImageDraw.Draw(hair).rectangle((1,1,10,10),fill=(50,40,70,255));hair.save(folder/'hair.png')
        def spec(name):return dict(image=name,sha256=hashlib.sha256((folder/name).read_bytes()).hexdigest())
        piece=dict(spec('hair.png'),pivot=[6,6],reference_scale=1,qa_passed=True)
        manifest=dict(version=1,views=['side_level'],style_count=1,poses=[dict(name='IDLE0',body=spec('body.png'),occlusion=spec('mask.png'),
            bone_length=60,qa_passed=True,head=dict(pivot=[50,25],angle_deg=0,scale=1,view='side_level'),root=[50,80],hand=[50,40])],
            hair=[dict(style=0,view='side_level',front=piece,back=[dict(piece,sway=-1,velocity_sign=-1),dict(piece,sway=1,velocity_sign=1)])])
        return folder,manifest

    def test_exported_bald_body_is_composed_and_cached_by_real_runtime(self):
        with tempfile.TemporaryDirectory() as temporary:
            root=Path(temporary);folder,manifest=self.fixture(root);out=root/'output'
            with contextlib.redirect_stdout(io.StringIO()):build.compile_manifest(manifest,folder,out)
            self.assertIn('#define SPR_BUILTIN_HAIR 0',(out/'sprite_data.h').read_text())
            for name in ('sprite_layers.c','sprite_layers.h','sprite_attachments.c','sprite_attachments.h'):
                shutil.copyfile(build.ROOT/'source'/name,out/name)
            source=(out/'sprite_data.c').read_text();metas=re.search(r'const SprFrame SPR_FRAMES\[\] = \{(.*?)\n\};',source,re.S)[1]
            row=list(map(int,re.findall(r'-?\d+',re.search(r'\{([^{}]+)\}',metas)[1])))
            raw=unpack(array(source,'SPR_LZ'),0,row[7],row[8]).tobytes()
            fixture='static const uint8_t body[] = {'+','.join(map(str,raw))+'};\n'
            (out/'test.c').write_text('''#include <assert.h>
#include <string.h>
#include "sprite_attachments.h"
'''+fixture+'''
int main(void) {
 assert(sprite_attachments_active());
 int a=sprite_attachments_key(0,0,-1,-1),b=sprite_attachments_key(0,0,1,1);
 assert(a!=b);const uint8_t *first=sprite_attachments_frame(0,a,body,&SPR_FRAMES[0]);
 assert(first!=body);assert(memcmp(first,body,sizeof(body))!=0);assert(sprite_attachment_composes==1);
 assert(sprite_attachments_frame(0,a,body,&SPR_FRAMES[0])==first);assert(sprite_attachment_composes==1);
 assert(sprite_attachments_frame(0,b,body,&SPR_FRAMES[0])!=body);assert(sprite_attachment_composes==2);
 sprite_attachments_reset();assert(sprite_attachments_frame(0,a,body,&SPR_FRAMES[0])!=body);
 assert(sprite_attachment_errors==0);return 0;
}
''')
            files=['test.c','sprite_layers.c','sprite_attachments.c','sprite_data.c','sprite_attachment_data.c']
            binary=out/'test'
            subprocess.run(['cc','-std=gnu11','-g','-fsanitize=address,undefined','-I',str(out),*[str(out/f) for f in files],'-lm','-o',str(binary)],check=True,capture_output=True)
            subprocess.run([str(binary)],check=True,capture_output=True)
            manifest['poses'][0]['qa_passed']=False
            before=(out/'sprite_data.c').read_bytes()
            with self.assertRaisesRegex(ValueError,'검토 미완료'):build.compile_manifest(manifest,folder,out)
            self.assertEqual((out/'sprite_data.c').read_bytes(),before)

    def test_more_than_256_poses_keep_direction_indices(self):
        with tempfile.TemporaryDirectory() as temporary:
            root=Path(temporary);(root/'source').mkdir();old=mksprite.ROOT
            names=['IDLE0']+[f'TEST{i:03d}' for i in range(1,300)];blob=lz10.compress(bytes([0xe1]*16))
            try:
                mksprite.ROOT=str(root)
                with contextlib.redirect_stdout(io.StringIO()):
                    mksprite.write_out([dict(table=[(n,0,0,1,1,0,2,1,1) for n in names],lz=[blob]*300,
                        raw_n=4800,stand_h=101,hair=bytes(512),art='test',width=160,height=128,geometry=[(4,4,2)]*300,builtin_hair=False)])
            finally:mksprite.ROOT=old
            h=(root/'source/sprite_data.h').read_text();c=(root/'source/sprite_data.c').read_text()
            self.assertIn('extern const uint16_t SPR_DIR[][4]',h)
            self.assertIn('{299, 299, 299, 299}',c)


if __name__=='__main__':unittest.main()
