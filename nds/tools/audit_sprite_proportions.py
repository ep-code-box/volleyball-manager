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
import mkanim
root=Path(__file__).resolve().parents[1]
s=(root/'source/sprite_data.c').read_text();h=(root/'source/sprite_data.h').read_text()
names=re.findall(r'^\s+FR_(\w+),',h,re.M)
blob,offsets=array(s,'SPR_LZ'),array(s,'SPR_LZ_OFF')
palbody=re.search(r'const uint8_t SPR_RGB\[32\]\[3\] = \{(.*?)\n\};',s,re.S)[1]
pal=np.array(list(map(int,re.findall(r'\d+',palbody))),np.uint8).reshape(32,3)
meta_body=re.search(r'const SprFrame SPR_FRAMES\[\] = \{(.*?)\n\};',s,re.S)[1]
metas=[list(map(int,re.findall(r'-?\d+',row))) for row in re.findall(r'\{([^{}]+)\}',meta_body)]
width=int(re.search(r'#define SPR_W (\d+)',h)[1]);height=int(re.search(r'#define SPR_H (\d+)',h)[1])
rows=[];images={}
for hair in range(4):
 metrics=json.loads((root/f'art/gpt_h{hair}/body_size.json').read_text())
 group=[]
 for i,name in enumerate(names):
  rgb=np.asarray(Image.open(root/f'art/gpt_h{hair}/{name}.png').convert('RGB'))
  # 배경과 떨어진 점이나 밝은 손가락 때문에 다른 경계를 재지 않도록 실제 전경을 사용한다.
  mkanim.XLMODE=mkanim.STYLE3=True
  solid=mkanim.biggest_component(~mkanim.bg_mask(rgb))
  yy,xx=np.nonzero(solid)
  packed=unpack(blob,offsets[hair*len(names)+i],*metas[hair*len(names)+i][7:9]);alpha=packed>>5
  y,x=np.nonzero(alpha>=4)
  # 실제 롬에서 차지한 가로·세로 길이로 원화→텍셀 배율을 역산한다.
  scale_x=(x.max()-x.min()+1)/(xx.max()-xx.min()+1)
  scale_y=(y.max()-y.min()+1)/(yy.max()-yy.min()+1)
  aspect_error=float(abs(scale_x/scale_y-1))
  scale=float(np.median([scale_x,scale_y]))
  display_scale=metas[hair*len(names)+i][6]/4096 if len(metas[hair*len(names)+i])>6 else 1.0
  scale*=display_scale
  bones={k:float(v*scale) for k,v in metrics['raw'].get(name,{}).items()}
  meta=metas[hair*len(names)+i]
  row=dict(aspect_error=aspect_error,width=meta[7],height=meta[8],ground=meta[9],hair=hair,pose=name,scale=scale,display_scale=display_scale,body=scale*metrics['size'][name],bones=bones)
  group.append(row)
  images[(hair,name)]=Image.fromarray(np.dstack([pal[packed&31],np.round(alpha.astype(float)*255/7).astype(np.uint8)])).crop((0,0,meta[7],meta[8]))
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
  entry=next(v for v in rows if v['hair']==r['hair'] and v['pose']==name)
  q=entry['display_scale'];im=images[(r['hair'],name)].resize((round(entry['width']*1.5*q),round(entry['height']*1.5*q)),Image.Resampling.NEAREST)
  panel=Image.new('RGBA',(235,224),'#ce8657');panel.alpha_composite(im,((235-im.width)//2,210-round(entry['ground']*1.5*q)))
  sheet.paste(panel.convert('RGB'),(x+15+col*250,y+30))
sheet.save(out/'worst16.png')
print('원화 대비 가로세로 비율 차이 최대',f'{max(r["aspect_error"] for r in rows):.1%}')
print(f'실제 롬 {len(rows)}프레임의 몸통·허벅지·종아리·위팔·머리 측정값 비교')
for r in rows[:20]:
 print(f'머리{r["hair"]} {r["pose"]}: 몸 크기 {r["relative_body"]:.0%}, 부위별', {k:round(v,2) for k,v in r['relative_bones'].items()})
print('주의: 원근·관절 가림·기존 측정 오차가 포함된 검토 후보이며 자동 판정 아님')

# 문제를 제보한 자세는 순위와 무관하게 같은 화면 배율로 나란히 확인한다.
poses=['IDLE0','DIG0','DIG1','DIVE0','DIVE1','BLOCK0','BLOCK1','WALK0']
sheet=Image.new('RGB',(len(poses)*240,4*250),'#202b3b');d=ImageDraw.Draw(sheet)
for hair in range(4):
 for col,name in enumerate(poses):
  r=next(v for v in rows if v['hair']==hair and v['pose']==name)
  q=r['display_scale'];im=images[(hair,name)].resize((round(r['width']*1.5*q),round(r['height']*1.5*q)),Image.Resampling.NEAREST)
  panel=Image.new('RGBA',(235,208),'#ce8657')
  panel.alpha_composite(im,((235-im.width)//2,200-round(r['ground']*1.5*q)))
  x=col*240;y=hair*250
  sheet.paste(panel.convert('RGB'),(x,y+40))
  d.text((x+4,y+2),f'머리{hair} {name} {r["relative_body"]:.0%}',font=font,fill='white')
  parts=r['relative_bones']
  d.text((x+4,y+21),'몸통 %.2f 다리 %.2f 머리 %.2f'%(parts.get('torso',0),parts.get('thigh',0),parts.get('head',0)),font=font,fill='white')
sheet.save(out/'critical_poses.png')
