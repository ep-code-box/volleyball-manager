"""최종 게임 데이터의 무결성을 검사하고 머리마다 68프레임 확대 시트를 만든다.

python3 nds/tools/m3d_review.py 출력폴더
"""
import json
from pathlib import Path
import re
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage
import lz10

ROOT = Path(__file__).resolve().parents[1]


def review(out):
    out.mkdir(parents=True, exist_ok=True)
    source = (ROOT/'source/m3d_data.c').read_text()
    header = (ROOT/'source/m3d_data.h').read_text()
    sprites = (ROOT/'source/sprite_data.c').read_text()
    packed = (ROOT/'nitrofs_3d/m3d_lz.bin').read_bytes()
    def array(name):
        return np.array(list(map(int,re.findall(r'-?\d+',re.search(r'\b'+name+r'\[\][^=]*=\s*\{(.*?)\};',source,re.S)[1]))))
    offsets, lengths, times = array('M3D_OFF'), array('M3D_LEN'), array('M3D_T')
    frames = array('M3D_FRAMES').reshape(-1,10)
    clips = array('M3D_CLIP').reshape(-1,2)
    n = int(re.search(r'#define M3D_N (\d+)',header)[1])
    sets = int(re.search(r'#define M3D_SETS (\d+)',header)[1])
    assert len(frames)==len(offsets)==len(lengths)==n*sets
    rgb = np.array(list(map(int,re.findall(r'\d+',re.search(r'SPR_RGB\[32\]\[3\] = \{(.*?)\};',sprites,re.S)[1]))),np.uint8).reshape(32,3)
    contacts = [int(first+np.argmin(abs(times[first:first+count]))) for first,count in clips]
    selected = list(dict.fromkeys(contacts))
    extra = [int(i) for i in np.linspace(0,n-1,max(1,68-len(selected)))]
    for i in extra+[int(i) for i in np.linspace(0,n-1,160)]:
        if len(selected)>=68: break
        if i not in selected: selected.append(i)
    selected.sort()
    font = ImageFont.truetype('/System/Library/Fonts/AppleSDGothicNeo.ttc',12)
    issues = []
    for k in range(sets):
        sheet = Image.new('RGB',(8*164,9*148),'#baaea2'); draw=ImageDraw.Draw(sheet)
        for i in range(n):
            index=k*n+i; frame=frames[index]; w,h=int(frame[7]),int(frame[8])
            assert 0<w<=160 and w%4==0 and 0<h<=128 and w*h<=9632
            assert 0<=offsets[index] and offsets[index]+lengths[index]<=len(packed)
            cell=np.frombuffer(lz10.decompress(packed[offsets[index]:offsets[index]+lengths[index]]),np.uint8).reshape(h,w)
            alpha=cell>>5; label,count=ndimage.label(alpha>0,np.ones((3,3))); sizes=np.bincount(label.ravel())
            tiny=(alpha>0)&(sizes[label]<=2)
            yy,xx=np.indices(cell.shape); tiny&=(xx-frame[4])**2+(yy-frame[5])**2>36
            if tiny.any(): issues.append(dict(머리=k,프레임=i,점수=int(tiny.sum())))
            if i in selected:
                q=selected.index(i); x=q%8*164; y=q//8*148
                a=np.round(alpha.astype(float)*255/7).astype(np.uint8)
                image=Image.fromarray(np.dstack([rgb[cell&31],a]),'RGBA')
                sheet.paste(image,(x+(164-w)//2,y+145-h),image)
                draw.text((x+3,y+2),str(i),font=font,fill='#222222')
        sheet.resize((sheet.width*2,sheet.height*2),Image.Resampling.NEAREST).save(out/f'확대68_머리{k}.png')
    report=dict(머리=sets,머리당프레임=n,전체프레임=len(frames),압축바이트=len(packed),분리된작은조각=issues)
    (out/'검사결과.json').write_text(json.dumps(report,ensure_ascii=False,indent=2))
    print(f'데이터 무결성 통과: {sets}벌·{len(frames)}장, 작은 분리 조각 발견 프레임 {len(issues)}개. 확대 시트의 눈 검수는 별도입니다.')


if __name__ == '__main__':
    review(Path(sys.argv[1]))
