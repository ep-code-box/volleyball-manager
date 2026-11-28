#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""실제 압축 데이터의 공 들고 걷기 32장과 공 중심을 같은 배율로 검토한다."""
from pathlib import Path
import re
import numpy as np
from PIL import Image,ImageDraw,ImageFont
from preview_sprite_color import array,unpack
root=Path(__file__).resolve().parents[1]
s=(root/'source/sprite_data.c').read_text();h=(root/'source/sprite_data.h').read_text()
names=re.findall(r'^\s+FR_(\w+),',h,re.M);data=array(s,'SPR_LZ');offsets=array(s,'SPR_LZ_OFF')
b=re.search(r'const SprFrame SPR_FRAMES\[\] = \{(.*?)\n\};',s,re.S)[1]
metas=[list(map(int,re.findall(r'-?\d+',m))) for m in re.findall(r'\{([^{}]+)\}',b)]
b=re.search(r'const uint8_t SPR_RGB\[32\]\[3\] = \{(.*?)\n\};',s,re.S)[1]
pal=np.array(list(map(int,re.findall(r'\d+',b))),np.uint8).reshape(32,3)
out=root/'gfx/carry_walk';out.mkdir(exist_ok=True)
font=ImageFont.truetype('/System/Library/Fonts/AppleSDGothicNeo.ttc',16)
for hair in range(4):
    sheet=Image.new('RGB',(8*260,300),'#bd8b66');frames=[]
    for k in range(8):
        i=hair*len(names)+names.index(f'CARRY{k}');m=metas[i]
        packed=unpack(data,offsets[i],m[7],m[8]);q=m[6]/4096*2
        rgba=np.dstack([pal[packed&31],np.round((packed>>5)*255.0/7).astype(np.uint8)])
        im=Image.fromarray(rgba).resize((round(m[7]*q),round(m[8]*q)),Image.Resampling.NEAREST)
        panel=Image.new('RGBA',(260,300),'#bd8b66');left=round(110-m[3]*q);top=round(280-m[9]*q)
        panel.alpha_composite(im,(left,top));d=ImageDraw.Draw(panel)
        x=left+m[4]*q;y=top+m[5]*q;r=0.17/(2.25/88)*2
        d.ellipse((x-r,y-r,x+r,y+r),fill='#ffe034',outline='#5365bc',width=2)
        d.text((8,6),f'머리{hair} · 공 들고 걷기 {k+1}',font=font,fill='black')
        rgb=panel.convert('RGB');sheet.paste(rgb,(k*260,0));frames.append(rgb)
    sheet.save(out/f'h{hair}_all.png')
    frames[0].save(out/f'h{hair}.gif',save_all=True,append_images=frames[1:],duration=100,loop=0)
print('공 들고 걷기 실제 데이터 32장·공 받침·움직임 검토 자료 생성')
