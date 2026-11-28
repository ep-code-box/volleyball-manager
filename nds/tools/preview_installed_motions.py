#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""실제 롬의 압축 중간 동작과 손 기준점을 확대해 검토한다."""
from pathlib import Path
import json,re
import numpy as np
from PIL import Image,ImageDraw,ImageFont
from preview_sprite_color import array,unpack
from install_motion_inbetweens import MAPPING
root=Path(__file__).resolve().parents[1];s=(root/'source/sprite_data.c').read_text();h=(root/'source/sprite_data.h').read_text()
names=re.findall(r'^\s+FR_(\w+),',h,re.M);blob=array(s,'SPR_LZ');off=array(s,'SPR_LZ_OFF')
b=re.search(r'const SprFrame SPR_FRAMES\[\] = \{(.*?)\n\};',s,re.S)[1];meta=[list(map(int,re.findall(r'-?\d+',v))) for v in re.findall(r'\{([^{}]+)\}',b)]
b=re.search(r'const uint8_t SPR_RGB\[32\]\[3\] = \{(.*?)\n\};',s,re.S)[1];pal=np.array(list(map(int,re.findall(r'\d+',b))),np.uint8).reshape(32,3)
font=ImageFont.truetype('/System/Library/Fonts/AppleSDGothicNeo.ttc',18);out=root/'gfx/installed_motions';out.mkdir(exist_ok=True)
labels={'dig':'디그·리시브','dive':'다이빙','set':'토스','block':'블로킹','spike':'스파이크'}
for hair in range(4):
 sheet=Image.new('RGB',(512*6,300*5),'#27303b')
 for row,(key,sequence) in enumerate(MAPPING.items()):
  frames=[]
  for col,name in enumerate(sequence):
   i=hair*len(names)+names.index(name);m=meta[i];a=unpack(blob,off[i],m[7],m[8]);q=m[6]/4096*2
   rgba=np.dstack([pal[a&31],((a>>5).astype(float)*255/7).round().astype(np.uint8)])
   im=Image.fromarray(rgba).resize((round(m[7]*q),round(m[8]*q)),Image.Resampling.NEAREST)
   panel=Image.new('RGBA',(512,300),'#bd8b66');left=round(256-m[3]*q);top=round(280-m[9]*q);panel.alpha_composite(im,(left,top));d=ImageDraw.Draw(panel)
   x=left+m[4]*q;y=top+m[5]*q;d.ellipse((x-3,y-3,x+3,y+3),fill='cyan');d.text((8,6),labels[key]+f' {col+1} · 머리{hair}',font=font,fill='black')
   rgb=panel.convert('RGB');sheet.paste(rgb,(col*512,row*300));frames.append(rgb)
  frames[0].save(out/f'h{hair}_{key}.gif',save_all=True,append_images=frames[1:],duration=110,loop=0)
 sheet.save(out/f'h{hair}_all.png')
print('실제 롬 4세트 × 새 동작 30장의 확대 시트·손 기준점·GIF 생성')
