#!/usr/bin/env python3
"""현재 롬의 똥머리 99자세를 같은 표시 배율로 검토한다. 원화·게임 데이터는 바꾸지 않는다."""
from pathlib import Path
import re,sys,json
import numpy as np
from PIL import Image,ImageDraw,ImageFont
from preview_sprite_color import array,unpack
root=Path(__file__).resolve().parents[1];s=(root/'source/sprite_data.c').read_text();names=re.findall(r'^\s+FR_(\w+),',(root/'source/sprite_data.h').read_text(),re.M)
b=re.search(r'const SprFrame SPR_FRAMES\[\] = \{(.*?)\n\};',s,re.S)[1];meta=[list(map(int,re.findall(r'-?\d+',v))) for v in re.findall(r'\{([^{}]+)\}',b)];b=re.search(r'const uint8_t SPR_RGB\[32\]\[3\] = \{(.*?)\n\};',s,re.S)[1];pal=np.array(list(map(int,re.findall(r'\d+',b))),np.uint8).reshape(32,3);blob=array(s,'SPR_LZ');off=array(s,'SPR_LZ_OFF')
groups=[['IDLE0','IDLE1','READY0','READY1','BOUNCE','LAND'],['DIG0','DIG_MID1','DIG_MID2','DIG1','DIG_FOLLOW','DIG_RECOVER'],['DIVE0','DIVE_PUSH','DIVE_FLIGHT','DIVE1','DIVE_LAND','DIVE2'],['SET0','SET_RAISE','SET_CATCH','SET1','SET_FOLLOW','SET_RECOVER'],['BLOCKREADY','BLOCK_CROUCH','BLOCK0','BLOCK1','BLOCK_FALL','BLOCK_LAND'],['BACKSWING','SPIKE_ELBOW','SPIKE_ACCEL','HIT','FOLLOW','SPIKE_LAND'],[f'RUN{i}' for i in range(6)],[f'SIDE{i}' for i in range(4)]+['APPR0','APPR1'],[f'WALK{i}' for i in range(8)],[f'CARRY{i}' for i in range(8)]]
order=[]
for group in groups:
 for n in group:
  if n in names and n not in order:order.append(n)
order += [n for n in names if n not in order];out=root/'gfx/bun_all_poses';out.mkdir(parents=True,exist_ok=True);font=ImageFont.truetype('/System/Library/Fonts/AppleSDGothicNeo.ttc',20)
for start in range(0,len(order),24):
 page=Image.new('RGB',(1920,1280),'#dad7cf');d=ImageDraw.Draw(page)
 for local,n in enumerate(order[start:start+24]):
  i=2*len(names)+names.index(n);m=meta[i];p=unpack(blob,off[i],m[7],m[8]);q=m[6]/4096*2;im=Image.fromarray(np.dstack([pal[p&31],np.round((p>>5).astype(float)*255/7).astype(np.uint8)]));im=im.resize((round(m[7]*q),round(m[8]*q)),Image.Resampling.NEAREST);x=local%6*320;y=local//6*320;left=x+(320-im.width)//2;top=round(y+286-m[9]*q);assert left>=x and left+im.width<=x+320;assert top>=y+35 and top+im.height<=y+320,(n,top-y,im.height);page.paste(im,(left,top),im);d.text((x+10,y+8),n,font=font,fill='black');d.line((x,y+287,x+319,y+287),fill='#999999')
 page.save(out/f'page_{start//24+1}.png')
(out/'order.json').write_text(json.dumps(order,ensure_ascii=False,indent=2)+'\n');print('똥머리 전체',len(order),'장, 같은 표시 배율 2배, 페이지', (len(order)+23)//24)
