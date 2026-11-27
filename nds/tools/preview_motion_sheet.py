#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""GPT 동작 시트의 셀 경계·팔다리와 재생 순서를 검토한다. 게임 데이터는 바꾸지 않는다."""
from pathlib import Path
import argparse,json
import numpy as np
from scipy import ndimage
from PIL import Image,ImageDraw,ImageFont


def preview(path,cols=3,rows=2):
    path=Path(path);source=Image.open(path).convert('RGBA')
    white=Image.new('RGBA',source.size,'white');white.alpha_composite(source);source=white.convert('RGB')
    font=ImageFont.truetype('/System/Library/Fonts/AppleSDGothicNeo.ttc',16)
    panels=[];report=[];cells=[]
    global_ink=np.asarray(source).min(2)<205
    global_labels,_=ndimage.label(global_ink,np.ones((3,3)))
    global_boxes=ndimage.find_objects(global_labels)
    for i in range(cols*rows):
        x=i%cols;y=i//cols
        cell=source.crop((x*source.width//cols,y*source.height//rows,(x+1)*source.width//cols,(y+1)*source.height//rows))
        rgb=np.asarray(cell);ink=rgb.min(2)<205
        labels,n=ndimage.label(ink,np.ones((3,3)));sizes=np.bincount(labels.ravel());sizes[0]=0
        if not n or sizes.max()<100:raise ValueError(f'{i+1}번 칸에서 인물을 찾지 못함')
        # 외곽선·피부·천이 이어진 가장 큰 덩어리로 불필요한 점을 제외한다.
        ys,xs=np.nonzero(labels==sizes.argmax())
        origin_x=x*source.width//cols;origin_y=y*source.height//rows
        label=int(global_labels[origin_y+ys[0],origin_x+xs[0]])
        gy,gx=global_boxes[label-1]
        crossed=bool(gx.start<origin_x or gx.stop>origin_x+cell.width or gy.start<origin_y or gy.stop>origin_y+cell.height)
        edge=bool(gx.start<3 or gy.start<3 or gx.stop>=source.width-3 or gy.stop>=source.height-3)
        # 인쇄되지 않은 격자선을 넘어간 손끝도 같은 인물의 연결 성분으로 찾아 포함한다.
        left=min(origin_x,max(0,gx.start-8));top=min(origin_y,max(0,gy.start-8))
        right=max(origin_x+cell.width,min(source.width,gx.stop+8));bottom=max(origin_y+cell.height,min(source.height,gy.stop+8))
        cell=source.crop((left,top,right,bottom))
        report.append(dict(frame=i+1,box=[int(gx.start),int(gy.start),int(gx.stop),int(gy.stop)],crosses_grid=crossed,edge_candidate=edge))
        cells.append(cell)
    # 칸마다 확대율을 바꾸지 않는다. 자세 자체의 크기 변화가 있으면 그대로 드러나야 한다.
    scale=min(290/max(c.width for c in cells),310/max(c.height for c in cells))
    for i,cell in enumerate(cells):
        size=(round(cell.width*scale),round(cell.height*scale));im=cell.resize(size,Image.Resampling.LANCZOS)
        panel=Image.new('RGB',(320,350),'white');panel.paste(im,((320-im.width)//2,30));d=ImageDraw.Draw(panel)
        d.text((8,5),f'프레임 {i+1}'+(' · 가장자리 확인' if report[i]['edge_candidate'] else ''),font=font,fill='black');panels.append(panel)
        cell.save(path.parent/f'{path.stem}_frame_{i+1:02d}.png')
    strip=Image.new('RGB',(320*len(panels),350),'white')
    for i,panel in enumerate(panels):strip.paste(panel,(i*320,0))
    strip.save(path.with_name(path.stem+'_strip.png'))
    panels[0].save(path.with_suffix('.gif'),save_all=True,append_images=panels[1:],duration=130,loop=0)
    path.with_name(path.stem+'_qa.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n')
    print(path.name,'프레임',len(cells),'경계 확인 후보',sum(r['edge_candidate'] for r in report))

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('path',type=Path);parser.add_argument('--cols',type=int,default=3);parser.add_argument('--rows',type=int,default=2);a=parser.parse_args();preview(a.path,a.cols,a.rows)
