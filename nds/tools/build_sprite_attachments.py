#!/usr/bin/env python3
"""검토한 분리 원화를 공통 몸체·부착 부품으로 변환한다. 기본 출력은 게임 밖의 검토 폴더다."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import shutil
import tempfile

import numpy as np
from PIL import Image
from scipy import ndimage

import lz10
import mksprite
from mksprite_color import palette_groups

ROOT = Path(__file__).resolve().parents[1]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def source_image(folder, spec):
    path = (folder/spec['image']).resolve()
    if not path.is_relative_to(folder.resolve()) or digest(path) != spec['sha256']:
        raise ValueError(f'원본 경로 또는 해시 불일치: {spec["image"]}')
    return np.array(Image.open(path).convert('RGBA'))


def body_alpha(rgba):
    if rgba[..., 3].min() < 255:
        return rgba[..., 3].astype(float)/255
    white = rgba[..., :3].min(2) > 244
    seed = np.zeros(white.shape, bool)
    seed[[0, -1], :] = white[[0, -1], :]
    seed[:, [0, -1]] = white[:, [0, -1]]
    if np.mean(np.r_[white[0], white[-1], white[:, 0], white[:, -1]]) < .95:
        raise ValueError('흰 배경·투명 원화가 아님. 전경 분리 수동 검토 필요')
    return (~ndimage.binary_propagation(seed, mask=white)).astype(float)


def bounds(alpha):
    y, x = np.nonzero(alpha > .01)
    if not len(x):
        raise ValueError('비어 있는 부품 또는 몸체')
    return [int(x.min()), int(y.min()), int(x.max()+1), int(y.max()+1)]


def resize_premultiplied(rgb, alpha, size):
    a = np.clip(np.asarray(Image.fromarray(alpha.astype('float32')).resize(size, Image.Resampling.LANCZOS)), 0, 1)
    color = np.stack([np.asarray(Image.fromarray((rgb[..., k]*alpha).astype('float32')).resize(size, Image.Resampling.LANCZOS)) for k in range(3)], 2)
    return np.clip(color/np.maximum(a[..., None], 1e-5), 0, 255).astype('uint8'), np.round(a*7).astype('uint8')


def finite_points(value, count=2):
    if len(value) != count or not all(isinstance(x, (int, float)) and math.isfinite(x) for x in value):
        raise ValueError('측정 좌표 오류')
    return value


def part(folder, spec, base_scale):
    if spec.get('qa_passed') is not True:
        raise ValueError('머리 부품 검토 미완료')
    raw = source_image(folder, spec)
    if not np.any(raw[..., 3] < 255):
        raise ValueError(f'머리 부품에 투명 배경이 없음: {spec["image"]}')
    alpha = raw[..., 3]/255
    x0, y0, x1, y1 = bounds(alpha)
    factor = float(spec['reference_scale'])*base_scale
    if not math.isfinite(factor) or factor <= 0:
        raise ValueError('머리 부품 배율 오류')
    width, height = max(1, round((x1-x0)*factor)), max(1, round((y1-y0)*factor))
    if width > 256 or height > 256:
        raise ValueError('머리 부품 저장 영역 초과')
    rgb, a = resize_premultiplied(raw[y0:y1, x0:x1, :3], alpha[y0:y1, x0:x1], (width, height))
    pivot = finite_points(spec['pivot'])
    # 정수 텍셀 반올림 후 피벗에도 실제 가로·세로 변환을 반영한다.
    return dict(rgb=rgb, alpha=a, pivot=[(pivot[0]-x0)*width/(x1-x0), (pivot[1]-y0)*height/(y1-y0)],
                reference_scale=float(spec['reference_scale']), raw_box=[x0,y0,x1,y1], raw_pivot=pivot,
                sway=float(spec.get('sway', 0)), velocity=int(spec.get('velocity_sign', 0)))


def pack(rgb, alpha, palette):
    difference = rgb.astype('int32')[..., None, :]-palette[None, None, 1:].astype('int32')
    index = ((difference*difference).sum(3).argmin(2)+1).astype('uint8')
    result = (alpha<<5)|index
    result[alpha == 0] = 0
    return result.tobytes()


def compile_manifest(manifest, folder, output):
    if manifest.get('version') != 1 or not manifest['poses'] or not manifest['hair']:
        raise ValueError('부착 변환 명세 오류')
    names = [p['name'] for p in manifest['poses']]
    if len(names)>65535 or len(set(names)) != len(names) or any(not re.fullmatch('[A-Z0-9_]+', n) for n in names):
        raise ValueError('중복되거나 잘못된 자세 이름')
    if names[0] != 'IDLE0':
        raise ValueError('첫 자세는 공통 대기 IDLE0이어야 함')
    views = manifest['views']
    styles = manifest['style_count']
    if not 0 < styles <= 256 or not 0 < len(views) <= 256 or len(set(views)) != len(views):
        raise ValueError('머리 모양·고개 방향 목록 오류')
    reference = manifest['poses'][0]
    raw = source_image(folder, reference['body'])
    ref_box = bounds(body_alpha(raw))
    base_scale = 101/(ref_box[3]-ref_box[1])
    reference_bones = float(reference['bone_length'])
    if not math.isfinite(reference_bones) or reference_bones <= 0:
        raise ValueError('기준 뼈 길이 오류')
    hair = {}
    all_parts = []
    for spec in manifest['hair']:
        key = (spec['style'], spec['view'])
        if key in hair or key[0] not in range(styles) or key[1] not in views or not spec['back']:
            raise ValueError('머리 부품 분류·흔들림 목록 오류')
        front = part(folder, spec['front'], base_scale)
        back = [part(folder, p, base_scale) for p in spec['back']]
        if len(back) > 65535 or any(abs(p['sway']) > 1 or p['velocity'] not in (-1,0,1) for p in back):
            raise ValueError('머리 흔들림 범위 오류')
        hair[key] = (front, back)
        all_parts.extend([front]+back)
    if set(hair) != {(s, v) for s in range(styles) for v in views}:
        raise ValueError('머리 모양 × 고개 방향 부품 누락')
    rendered = []
    for pose in manifest['poses']:
        if pose.get('qa_passed') is not True:
            raise ValueError(f'원화·관절·가림 검토 미완료: {pose["name"]}')
        raw = source_image(folder, pose['body'])
        alpha = body_alpha(raw)
        box = bounds(alpha)
        mask = source_image(folder, pose['occlusion'])
        if mask.shape != raw.shape or np.any(mask[..., 3] != 255) or np.any(mask[..., :3].max(2)-mask[..., :3].min(2) > 8):
            raise ValueError(f'원화와 가림 마스크 크기·흑백·불투명 조건 불일치: {pose["name"]}')
        head = pose['head']
        if head['view'] not in views:
            raise ValueError('고개 방향 누락')
        hx, hy = finite_points(head['pivot'])
        root_x, root_y = finite_points(pose['root'])
        hand_x, hand_y = finite_points(pose['hand'])
        angle, head_scale, bone_length = float(head['angle_deg']), float(head['scale']), float(pose['bone_length'])
        if not all(math.isfinite(x) for x in (angle,head_scale,bone_length)) or head_scale<=0 or bone_length<=0:
            raise ValueError('머리 배율·뼈 길이·고개 각도 오류')
        theta = math.radians(angle)
        co, si = math.cos(theta), math.sin(theta)
        union = list(map(float, box))
        for style in range(styles):
            front, back = hair[(style, head['view'])]
            for piece in [front]+back:
                x0,y0,x1,y1 = piece['raw_box']
                px,py = piece['raw_pivot']
                factor = piece['reference_scale']*head_scale
                for x,y in ((x0,y0),(x1,y0),(x0,y1),(x1,y1)):
                    dx,dy = (x-px)*factor,(y-py)*factor
                    x,y = hx+dx*co-dy*si,hy+dx*si+dy*co
                    union[0]=min(union[0],x);union[1]=min(union[1],y);union[2]=max(union[2],x);union[3]=max(union[3],y)
        x0,y0=math.floor(union[0]),math.floor(union[1]);x1,y1=math.ceil(union[2]),math.ceil(union[3])
        target_scale=base_scale*reference_bones/bone_length
        scale=min(target_scale,152/(x1-x0),120/(y1-y0))
        # 캔버스 바깥 여백을 포함해 몸체·마스크를 같은 좌표 변환으로 옮긴다.
        canvas=Image.fromarray(raw).crop((x0,y0,x1,y1))
        a_canvas=Image.fromarray(alpha.astype('float32')).crop((x0,y0,x1,y1))
        size=(max(1,round((x1-x0)*scale)),max(1,round((y1-y0)*scale)))
        rgb,a=resize_premultiplied(np.array(canvas)[...,:3],np.array(a_canvas),size)
        width=(size[0]+11)//4*4;height=size[1]+8
        if width>160 or height>128:
            raise ValueError('조립 캔버스 크기 초과')
        color=np.zeros((height,width,3),'uint8');opacity=np.zeros((height,width),'uint8')
        color[4:4+size[1],4:4+size[0]]=rgb;opacity[4:4+size[1],4:4+size[0]]=a
        raw_mask=np.array(Image.fromarray(mask[...,0]).crop((x0,y0,x1,y1)).resize(size,Image.Resampling.NEAREST))>=128
        runs=[]
        for y,row in enumerate(raw_mask):
            padded=np.r_[False,row,False].astype('int8');starts=np.where(np.diff(padded)==1)[0];ends=np.where(np.diff(padded)==-1)[0]
            runs.extend((int(x+4),y+4,int(end-x)) for x,end in zip(starts,ends))
        scale_x=size[0]/(x1-x0);scale_y=size[1]/(y1-y0)
        ground=round(4+(root_y-y0)*scale_y)
        if not 0<ground<height:
            raise ValueError('측정한 바닥선이 저장 영역 밖에 있음')
        if not 0 < round(scale/base_scale*head_scale*4096) <= 65535 or abs(angle) > 3600:
            raise ValueError('머리 부착 배율·회전 저장 범위 초과')
        rendered.append(dict(name=pose['name'],rgb=color,alpha=opacity,runs=runs,w=width,h=height,ground=ground,
            meta=[round(4+(hx-x0)*scale_x),round(4+(hy-y0)*scale_y),round(angle),round(4+(root_x-x0)*scale_x),round(4+(hand_x-x0)*scale_x),round(4+(hand_y-y0)*scale_y)],
            mount=[round((4+(hx-x0)*scale_x)*256),round((4+(hy-y0)*scale_y)*256),round(angle*256),round(scale/base_scale*head_scale*4096),views.index(head['view'])],
            restore=round(target_scale/scale*4096)))
    samples=np.concatenate([p['rgb'][p['alpha']>=4] for p in rendered+all_parts])
    if len(samples)>2000000:samples=samples[::math.ceil(len(samples)/2000000)]
    quant=Image.fromarray(samples.reshape(1,-1,3)).quantize(colors=31,method=Image.Quantize.MEDIANCUT)
    palette=np.array(quant.getpalette(),'uint8').reshape(-1,3)[:31]
    palette=((palette.astype('uint16')>>3)*255//31).astype('uint8');palette=np.vstack([np.zeros((1,3),'uint8'),palette])
    data=[]
    for p in rendered:
        z=bytearray(lz10.compress(pack(p['rgb'],p['alpha'],palette)));z.extend(bytes((-len(z))%4));data.append(bytes(z))
    output.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory() as temporary:
        temp=Path(temporary);(temp/'source').mkdir();old_root=mksprite.ROOT
        try:
            mksprite.ROOT=str(temp)
            mksprite.write_out([dict(table=[(p['name'],0,0,*p['meta']) for p in rendered],lz=data,
                raw_n=sum(p['w']*p['h'] for p in rendered),stand_h=101,hair=bytes(512),art='attachment_body',
                palette=palette.tolist(),groups=palette_groups(palette).tolist(),width=160,height=128,
                geometry=[(p['w'],p['h'],p['ground']) for p in rendered],scales=[p['restore'] for p in rendered],builtin_hair=False)])
        finally:mksprite.ROOT=old_root
        lines=['// 자동 생성: tools/build_sprite_attachments.py','#include "sprite_attachments.h"']
        for i,p in enumerate(all_parts):
            p['symbol']=f'part_{i}';blob=pack(p['rgb'],p['alpha'],palette)
            lines.append(f'static const uint8_t part_{i}[] = {{'+','.join(map(str,blob))+'};')
        def piece(p):
            h,w=p['alpha'].shape
            return '{{'+f'{p["symbol"]},sizeof({p["symbol"]}),{w},{h},{w}'+'},'+f'{round(p["pivot"][0]*256)},{round(p["pivot"][1]*256)}'+'}'
        for s in range(styles):
            for vi,v in enumerate(views):
                _,back=hair[s,v];rows=['{'+piece(p)+f',{round(p["sway"]*4096)},{p["velocity"]}'+'}' for p in back]
                lines.append(f'static const SpriteHairVariant back_{s}_{vi}[] = {{'+','.join(rows)+'};')
        rows=[]
        for i,p in enumerate(rendered):
            symbol='NULL'
            if p['runs']:
                symbol=f'mask_{i}';lines.append(f'static const SpriteMaskRun {symbol}[] = {{'+','.join('{'+','.join(map(str,r))+'}' for r in p['runs'])+'};')
            rows.append('{'+','.join(map(str,p['mount']))+f',{symbol},{len(p["runs"])}'+'}')
        lines.append('static const SpriteHairMount mounts[] = {'+','.join(rows)+'};')
        rows=['{'+piece(hair[s,v][0])+f',back_{s}_{vi},{len(hair[s,v][1])}'+'}' for s in range(styles) for vi,v in enumerate(views)]
        lines.append('static const SpriteHairView hair[] = {'+','.join(rows)+'};')
        lines.append(f'const SpriteAttachmentSet SPR_ATTACHMENTS = {{true,{len(rendered)},{styles},{len(views)},mounts,hair}};')
        (temp/'source/sprite_attachment_data.c').write_text('\n'.join(lines)+'\n')
        motion_lines=['// 자동 생성: tools/build_sprite_attachments.py','#include "sprite_motion.h"']
        clips=[]
        if manifest.get('motion_detail_sha256'):
            detail_path=folder/'motion_detail.json'
            if digest(detail_path)!=manifest['motion_detail_sha256']:
                raise ValueError('동작 시간 계획의 해시 불일치')
            detail=json.loads(detail_path.read_text())
            indices={name:i for i,name in enumerate(names)}
            for track in detail['tracks']:
                if track['kind']!='body':continue
                if not re.fullmatch('[a-z0-9_]+',track['id']):raise ValueError('동작 이름 오류')
                nodes=track['frames'];last=-math.inf;keys=[]
                for node in nodes:
                    name=Path(node['job']).name
                    if name not in indices or not math.isfinite(node['time']) or node['time']<=last:
                        raise ValueError('동작 프레임 누락 또는 키 시간 역전')
                    last=node['time'];keys.append('{'+f'{node["time"]:.7f}f,{indices[name]}'+'}')
                if not keys:raise ValueError('빈 동작 시간 표')
                distance=track.get('distance_per_cycle') or 0
                if track['loop'] and (not math.isfinite(distance) or distance<=0):
                    raise ValueError('보행 주기의 이동 거리 누락')
                symbol=f'motion_{len(clips)}'
                motion_lines.append(f'static const SpriteMotionKey {symbol}[] = {{'+','.join(keys)+'};')
                clips.append('{'+f'"{track["id"]}",{symbol},{len(keys)},{str(track["loop"]).lower()},{distance:.7f}f'+'}')
        motion_lines.append('const SpriteMotionClip SPR_MOTIONS[] = {'+(','.join(clips) if clips else '{0}')+'};')
        motion_lines.append(f'const unsigned SPR_MOTION_COUNT = {len(clips)};')
        (temp/'source/sprite_motion_data.c').write_text('\n'.join(motion_lines)+'\n')
        for file in (temp/'source').iterdir():shutil.copyfile(file,output/file.name)
    (output/'build_report.json').write_text(json.dumps({'poses':len(rendered),'styles':styles,'views':views,'source_manifest_sha256':hashlib.sha256(json.dumps(manifest,sort_keys=True).encode()).hexdigest(),'note':'원본 좌표와 뼈 길이를 반영한 변환. 게임 적용 여부는 별도 기록.'},ensure_ascii=False,indent=2)+'\n')
    return len(rendered)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('manifest',type=Path,nargs='?')
    parser.add_argument('--empty',action='store_true')
    parser.add_argument('--out',type=Path,default=ROOT/'gfx/attachment_build')
    parser.add_argument('--install',action='store_true')
    args=parser.parse_args()
    protected=[ROOT/'source']+[ROOT/f'art/gpt_h{i}' for i in range(4)]
    if any(args.out.resolve().is_relative_to(path.resolve()) for path in protected):
        raise SystemExit('게임 입력에 직접 출력하지 않는다. 검토 출력 후 --install을 사용한다.')
    if args.empty:
        if args.install or args.manifest:
            raise SystemExit('빈 데이터는 검토 출력만 만들 수 있음')
        args.out.mkdir(parents=True,exist_ok=True)
        (args.out/'sprite_attachment_data.c').write_text('// 자동 생성: tools/build_sprite_attachments.py. 승인된 분리 원화가 아직 연결되지 않은 상태.\n#include \"sprite_attachments.h\"\nconst SpriteAttachmentSet SPR_ATTACHMENTS = {0};\n')
        return
    if not args.manifest:
        raise SystemExit('변환 명세 경로가 필요함')
    manifest=json.loads(args.manifest.read_text())
    folder=(args.manifest.parent/manifest['source_folder']).resolve()
    if args.out.resolve().is_relative_to((ROOT/'source').resolve()):
        raise SystemExit('게임 소스에 직접 출력하지 않는다. 검토 출력 후 --install을 사용한다.')
    if args.install and manifest.get('selected_for_game') is not True:
        raise SystemExit('게임에 적용할 사용자 선택 원화가 아님')
    if args.install:
        plan_path=folder/'plan.json'
        if not manifest.get('plan_sha256') or digest(plan_path)!=manifest['plan_sha256'] or not manifest.get('motion_detail_sha256'):
            raise SystemExit('전체 제작 계획·동작 시간에 연결된 선택 명세가 필요함')
        plan=json.loads(plan_path.read_text())
        required={j['pose'] for j in plan['jobs'] if j['kind'] in ('body','cheer','hifive','inbetween')}
        if manifest['style_count']!=4 or manifest['views']!=plan['views']:
            raise SystemExit('전체 머리 모양·고개 방향과 선택 명세가 다름')
        if {p['name'] for p in manifest['poses']}!=required:
            raise SystemExit('전체 몸체 자세가 선택 명세에 포함되지 않음')
        by_pose={j['pose']:j for j in plan['jobs'] if j['kind'] in ('body','cheer','hifive','inbetween')}
        expected_order=[j['pose'] for j in plan['jobs'] if j['kind'] in ('body','cheer','hifive','inbetween')]
        if [p['name'] for p in manifest['poses']]!=expected_order:
            raise SystemExit('선택 자세 순서가 제작 계획과 다름')
        for pose in manifest['poses']:
            if pose['body']['image']!=by_pose[pose['name']]['output'] or pose['occlusion']['image']!='candidates/occlusion/'+pose['name']+'.png':
                raise SystemExit('자세 이름과 몸체·마스크 원본 대응 불일치')
        required_hair={j['output'] for j in plan['jobs'] if j['kind'] in ('hair','hair_between')}
        chosen_hair={part['image'] for group in manifest['hair'] for part in [group['front']]+group['back']}
        if required_hair!=chosen_hair:
            raise SystemExit('전체 머리 부품이 선택 명세에 포함되지 않음')
    count=compile_manifest(manifest,folder,args.out)
    if args.install:
        for name in ('sprite_data.h','sprite_data.c','sprite_attachment_data.c','sprite_motion_data.c'):
            shutil.copyfile(args.out/name,ROOT/'source'/name)
    print(f'공통 몸체 {count}자세·머리 부품 변환: {args.out}. '+('게임 소스에 반영함' if args.install else '검토 출력만 저장함'))


if __name__=='__main__':main()
