#!/usr/bin/env python3
"""조립 시험 PNG로 로컬 프레임 검토 화면을 만든다. 원화·게임 데이터는 고치지 않는다."""
import argparse
import json
from pathlib import Path

from layer_batch import ROOT


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--recipe', type=Path, default=ROOT/'art/attachment_hifive_20261128.json')
    parser.add_argument('--report', type=Path, default=ROOT/'art/attachment_trial_20261128/hifive_review.json')
    args = parser.parse_args()
    recipe = json.loads(args.recipe.read_text())
    report = json.loads(args.report.read_text())
    by_file = {f['file']: f for f in report['frames']}
    output = ROOT/recipe['preview_folder']
    composition = json.loads((output/'measured_trial.json').read_text())
    rendered = {f['source']: f for f in composition['frames']}
    frames = []
    for i, frame in enumerate(recipe['frames']):
        for name in (f'frame_{i}.png', f'head_{i}.png'):
            if not (output/name).exists():
                raise SystemExit(f'먼저 조립 미리보기를 만들어야 함: {name}')
        row = by_file.get(frame['file'], {})
        if rendered.get(frame['file'], {}).get('source_sha256') != recipe['source_sha256'][frame['file']]:
            raise SystemExit(f'조립 미리보기가 현재 원본과 다름: {frame["file"]}')
        if row.get('sha256') != recipe['source_sha256'][frame['file']]:
            raise SystemExit(f'검토 보고서가 현재 원본과 다름: {frame["file"]}')
        frames.append(dict(frame, image=f'frame_{i}.png', head=f'head_{i}.png',
                           status=row.get('status', '미확정 후보'), issue=row.get('issue'),
                           elbow=row.get('elbow_degrees'), duration=recipe['normal_durations_ms'][i]))
    data = json.dumps(frames, ensure_ascii=False).replace('<', '\\u003c')
    page = '''<!doctype html>
<html lang="ko"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>하이파이브 후보 검토</title>
<style>
*{box-sizing:border-box}body{margin:0;background:#eef0f4;color:#18202d;font:16px -apple-system,sans-serif}
main{max-width:1100px;margin:auto;padding:24px}h1{font-size:25px}p{line-height:1.6}.notice{background:#fff0d8;padding:14px;border-radius:8px}
.controls{display:flex;gap:10px;align-items:center;flex-wrap:wrap;margin:18px 0}button,select{font:inherit;padding:9px;border:1px solid #abb5c5;border-radius:6px;background:white;cursor:pointer}
button:focus-visible,input:focus-visible{outline:3px solid #2370df}input[type=range]{width:100%;margin:15px 0}
.viewer{display:grid;grid-template-columns:1fr 1fr;gap:16px}.card{background:white;border-radius:10px;padding:16px;overflow:hidden}.card img{max-width:100%;display:block;margin:auto}#body{width:480px}#head{width:100%}.detail{min-height:100px}
.frames{display:flex;gap:6px;flex-wrap:wrap}.frames button.active{border:3px solid #2370df}.bad{color:#b62121}.pair{max-width:500px}
@media(max-width:650px){.viewer{grid-template-columns:1fr}main{padding:12px}}
</style><main>
<h1>하이파이브 전체 후보 검토</h1>
<p class="notice">게임 미적용 원화의 조립 시험입니다. 아래 문제 표시와 함께 확인해 주세요. 팔 가림·다른 고개 각도·키가 다른 두 선수·네트·실기 화면은 검증 전입니다.</p>
<div class="controls"><button id="play">재생</button><button id="prev">이전</button><button id="next">다음</button>
<label>속도 <select id="speed"><option value="1">원래 시간</option><option value="4" selected>4배 느리게</option></select></label>
<label><input type="checkbox" id="loop">끝난 뒤 처음부터 반복</label></div>
<div class="frames" id="frames"></div><input id="scrub" type="range" min="0" step="1" aria-label="프레임 선택">
<div class="viewer"><section class="card"><img id="body" alt="현재 프레임 전신"></section>
<section class="card"><h2 id="label"></h2><p id="detail" class="detail"></p><img id="head" alt="동일 머리 부품 부착 확대"></section></div>
<section class="card" style="margin-top:16px"><h2>두 선수 손 접촉 위치 시험</h2><p>같은 키의 두 선수를 고정 위치에 놓고 좌우 반전한 조립 시험입니다. 이동과 키 차이는 반영하지 않았습니다.</p><img class="pair" src="pair_contact.png" alt="두 선수 손바닥 접촉 조립 시험"></section>
<p><a href="comparison.png">전체 프레임 비교표</a> · <a href="head_comparison.png">머리 확대 비교표</a> · <a href="reach_slow.gif">느린 동작 GIF</a> · <a href="pair_slow.gif">두 선수 조립 GIF</a></p>
</main><script>
const frames=__DATA__;let index=0,timer=null,playing=false;
const byId=id=>document.getElementById(id),scrub=byId('scrub');scrub.max=frames.length-1;
function stop(){playing=false;clearTimeout(timer);byId('play').textContent='재생'}
function show(i){index=Math.max(0,Math.min(frames.length-1,i));let f=frames[index];
 byId('body').src=f.image;byId('head').src=f.head;byId('label').textContent=f.label;
 byId('detail').textContent=f.status+' · '+Math.round(f.time*1000)+'밀리초 · 팔꿈치 추정 '+f.elbow+'도'+(f.issue?' — '+f.issue:' · 손 속도와 체형은 추가 확인 필요');
 byId('detail').className='detail'+(f.issue?' bad':'');scrub.value=index;
 document.querySelectorAll('#frames button').forEach((b,j)=>b.classList.toggle('active',j===index));}
function tick(){if(!playing)return;timer=setTimeout(()=>{if(index===frames.length-1){if(byId('loop').checked)show(0);else{stop();return}}else show(index+1);tick()},frames[index].duration*Number(byId('speed').value))}
frames.forEach((f,i)=>{let b=document.createElement('button');b.textContent=String(i+1).padStart(2,'0')+(f.issue?' !':'');b.className=f.issue?'bad':'';b.onclick=()=>{stop();show(i)};byId('frames').append(b)});
byId('play').onclick=()=>{if(playing){stop();return}if(index===frames.length-1)show(0);playing=true;byId('play').textContent='일시정지';tick()};
byId('prev').onclick=()=>{stop();show(index-1)};byId('next').onclick=()=>{stop();show(index+1)};scrub.oninput=()=>{stop();show(Number(scrub.value))};
byId('speed').onchange=()=>{if(playing){clearTimeout(timer);tick()}};document.addEventListener('keydown',e=>{if(['ArrowLeft','ArrowRight'].includes(e.key)&&e.target.tagName!=='INPUT'){stop();show(index+(e.key==='ArrowRight'?1:-1));e.preventDefault()}});show(0);
</script></html>'''.replace('__DATA__', data)
    (output/'index.html').write_text(page)
    print(f'로컬 검토 화면 저장: {output/"index.html"}')


if __name__ == '__main__':
    main()
