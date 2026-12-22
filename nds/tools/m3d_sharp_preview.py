"""승인 전 선명도 비교본만 만든다. 게임용 데이터와 롬은 쓰지 않는다.

python3 nds/tools/m3d_sharp_preview.py 렌더모음폴더 출력폴더
"""
import json
import sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont
import mk3d
from sprite_sharp import sharpen
from sprite_ds_clean import clean, POOLS


def converted(folder, clip, index, mode='sharp'):
    files = sorted((folder / clip).glob('f*.png'))
    meta = json.loads((folder / clip / 'meta.json').read_text())
    image = Image.open(files[index]).convert('RGBA')
    reg = mk3d.regions(np.asarray(image), meta[index][4])
    k = mk3d.K
    while True:
        rgb, alpha = mk3d.shrink(image, k)
        a7 = np.round(alpha / 255 * 7).astype(np.uint8)
        ys, xs = np.where(a7 > 0)
        x0, x1, y0, y1 = xs.min(), xs.max()+1, ys.min(), ys.max()+1
        w, h = (x1-x0+3)//4*4, y1-y0
        if w <= mk3d.W and h <= mk3d.H and w*h <= mk3d.BYTES:
            break
        k *= 0.97
    x1 = min(x0+w, a7.shape[1]); x0 = x1-w
    # 본 변환기와 같은 부위 선택·팔레트 제한으로 비교한다.
    coverage = np.stack([np.asarray(Image.fromarray((reg == i).astype(np.float32)).resize((rgb.shape[1], rgb.shape[0]), Image.Resampling.BOX)) for i in range(5)])
    coverage[3] *= 0.62
    parts = coverage.argmax(0)
    before = mk3d.quant(rgb, reg, (rgb.shape[1], rgb.shape[0]))
    if mode == 'clean':
        yy, xx = np.indices(alpha.shape)
        marks = meta[index][4]
        protected = np.zeros(alpha.shape, bool)
        for name, radius in [('head', 8), ('R_Hand', 5), ('L_Hand', 5)]:
            px, py = marks[name]
            protected |= (xx-px*k)**2 + (yy-py*k)**2 <= radius**2
        after, clean_alpha = clean(rgb, alpha, parts, mk3d.RGB, protected)
        for part, pool in enumerate(POOLS):
            assert np.isin(after[parts == part], pool).all()
    else:
        clean_rgb, clean_alpha = sharpen(rgb, alpha, parts)
        after = mk3d.quant(clean_rgb, reg, (rgb.shape[1], rgb.shape[0]))
    assert np.array_equal(a7 > 0, clean_alpha > 0)
    # 선택되는 부위와 색 번호 풀이 그대로이므로 선수색 교체도 보존된다.
    palette = mk3d.RGB.astype(np.uint8)
    images = []
    for color, a in [(before, a7), (after, clean_alpha)]:
        rgba = np.dstack([palette[color], np.round(a.astype(float)*255/7).astype(np.uint8)])
        images.append(Image.fromarray(rgba, 'RGBA').crop((x0,y0,x1,y1)))
    return images


def main():
    folder, out = Path(sys.argv[1]), Path(sys.argv[2]); out.mkdir(parents=True, exist_ok=True)
    mode = 'clean' if '--clean' in sys.argv else 'sharp'
    label_after = 'DS 크기용 명암 정리' if mode == 'clean' else '선명 처리 후보'
    font = ImageFont.truetype('/System/Library/Fonts/AppleSDGothicNeo.ttc', 20)
    rows = [('단발·걷기','bob','k_walk'), ('짧은 묶음·토스','short','f_set_high'), ('똥머리·블로킹','bun','r_block'), ('긴 묶음·수비','long','f_dig'), ('땋은 머리·조깅','braid','k_jog')]
    sheet = Image.new('RGB',(980, len(rows)*290+52),'#c4bab0'); draw=ImageDraw.Draw(sheet)
    draw.text((140,12),'현재',font=font,fill='#222222'); draw.text((560,12),label_after,font=font,fill='#222222')
    for row,(label,hair,clip) in enumerate(rows):
        base=folder/f'hs_{hair}'; files=sorted((base/clip).glob('f*.png'))
        a,b=converted(base,clip,len(files)//2,mode)
        draw.text((12,58+row*290),label,font=font,fill='#222222')
        for col,im in enumerate([a,b]):
            # 같은 그림을 실제 저장 크기와 가장 가까운 점 보간 2배로 같이 보여 준다.
            x=145+col*420; y=82+row*290
            sheet.paste(im,(x,y+245-im.height),im)
            large=im.resize((im.width*2,im.height*2),Image.Resampling.NEAREST)
            sheet.paste(large,(x+130,y+245-large.height),large)
    sheet.save(out/'선명도_비교.png')
    walk=folder/'hs_bob'; frames=[]
    for i in range(len(list((walk/'k_walk').glob('f*.png')))):
        a,b=converted(walk,'k_walk',i,mode)
        frame=Image.new('RGB',(460,300),'#c4bab0');d=ImageDraw.Draw(frame)
        d.text((65,8),'현재',font=font,fill='#222222');d.text((245,8),'명암 정리' if mode == 'clean' else '선명 처리',font=font,fill='#222222')
        for col,im in enumerate([a,b]):
            im=im.resize((im.width*2,im.height*2),Image.Resampling.NEAREST)
            frame.paste(im,(col*230+(230-im.width)//2,290-im.height),im)
        frames.append(frame)
    frames[0].save(out/'걷기_선명도_비교.gif',save_all=True,append_images=frames[1:],duration=50,loop=0)
    print('정지 비교·걷기 비교 저장. 게임 데이터 변경 없음.')


if __name__ == '__main__':
    main()
