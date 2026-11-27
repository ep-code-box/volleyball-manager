#!/usr/bin/env python3
"""원화의 관절 측정값과 실제 롬 프레임을 함께 비교하는 비율 검토 자료 생성기.
측정 누락·원근·가림이 있으므로 이상 후보를 표시하며 자동 합격 판정은 하지 않는다.
"""
from pathlib import Path
import json,re
import numpy as np
from scipy import ndimage
from PIL import Image,ImageDraw,ImageFont
from preview_sprite_color import array,unpack
root=Path(__file__).resolve().parents[1]
s=(root/'source/sprite_data.c').read_text();h=(root/'source/sprite_data.h').read_text()
names=re.findall(r'^\s+FR_(\w+),',h,re.M)
blob,offsets=array(s,'SPR_LZ'),array(s,'SPR_LZ_OFF')
palbody=re.search(r'const uint8_t SPR_RGB\[32\]\[3\] = \{(.*?)\n\};',s,re.S)[1]
pal=np.array(list(map(int,re.findall(r'\d+',palbody))),np.uint8).reshape(32,3)
rows=[];images={}
for hair in range(4):
 metrics=json.loads((root/f'art/gpt_h{hair}/body_size.json').read_text())
 group=[]
 for i,name in enumerate(names):
  rgb=np.asarray(Image.open(root/f'art/gpt_h{hair}/{name}.png').convert('RGB'))
  solid=rgb.min(2)<200
  labels,n=ndimage.label(solid,np.ones((3,3)))
  sizes=np.bincount(labels.ravel());sizes[0]=0
  yy,xx=np.nonzero(labels==sizes.argmax())
  packed=unpack(blob,offsets[hair*len(names)+i]);alpha=packed>>5
  y,x=np.nonzero(alpha>=4)
  # 실제 롬에서 차지한 가로·세로 길이로 원화→텍셀 배율을 역산한다.
  scale=float(np.median([(x.max()-x.min()+1)/(xx.max()-xx.min()+1),(y.max()-y.min()+1)/(yy.max()-yy.min()+1)]))
  bones={k:float(v*scale) for k,v in metrics['raw'].get(name,{}).items()}
  row=dict(hair=hair,pose=name,scale=scale,body=scale*metrics['size'][name],bones=bones)
  group.append(row)
  images[(hair,name)]=Image.fromarray(np.dstack([pal[packed&31],np.round(alpha.astype(float)*255/7).astype(np.uint8)]))
 idle=next(r for r in group if r['pose']=='IDLE0')
 for r in group:
  r['relative_body']=r['body']/idle['body']
  r['relative_bones']={k:v/idle['bones'][k] for k,v in r['bones'].items() if k in idle['bones'] and idle['bones'][k]>0}
 rows.extend(group)
rows.sort(key=lambda r:abs(r['relative_body']-1),reverse=True)
out=root/'gfx/proportion_audit';out.mkdir(exist_ok=True)
(out/'measurements.json').write_text(json.dumps(rows,ensure_ascii=False,indent=2)+'\n')
font=ImageFont.truetype('/System/Library/Fonts/AppleSDGothicNeo.ttc',16)
sheet=Image.new('RGB',(1120,8*260),'#202b3b');d=ImageDraw.Draw(sheet)
for j,r in enumerate(rows[:16]):
 x=(j%2)*560;y=(j//2)*260
 d.text((x+8,y+6),f'머리{r["hair"]} {r["pose"]} 몸 크기 추정 {r["relative_body"]:.0%}',font=font,fill='white')
 for col,name in enumerate(['IDLE0',r['pose']]):
  im=images[(r['hair'],name)].resize((192,224),Image.Resampling.NEAREST)
  panel=Image.new('RGBA',im.size,'#ce8657');panel.alpha_composite(im)
  sheet.paste(panel.convert('RGB'),(x+15+col*250,y+30))
sheet.save(out/'worst16.png')
print('실제 롬 280프레임의 몸통·허벅지·종아리·위팔·머리 측정값 비교')
for r in rows[:20]:
 print(f'머리{r["hair"]} {r["pose"]}: 몸 크기 {r["relative_body"]:.0%}, 부위별', {k:round(v,2) for k,v in r['relative_bones'].items()})
print('주의: 원근·관절 가림·기존 측정 오차가 포함된 검토 후보이며 자동 판정 아님')
