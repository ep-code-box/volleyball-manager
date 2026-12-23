#!/usr/bin/env python3
"""팀 정보(docs/TEAMS.md)와 1~8화 대사(nds/story/ep*.txt)를 사람이 읽는 문서 하나로 묶는다 → docs/STORY_BUNDLE.md
python3 nds/tools/story_md.py   (대본이나 팀 정보를 고친 뒤 다시. 묶은 문서는 손으로 고치지 않는다)"""
import re; from pathlib import Path
R=Path(__file__).resolve().parents[2]
BG=dict(gym='체육관',office='사무실',locker='라커룸',court='경기 코트',night='밤',black='검은 화면'); OPP=dict(hanbit='한빛대학교',hanbit2='한빛대학교 (재대결)',haegang='해강전자',pnk2='핑크스톰 2군',steel='창원 스틸윙즈',grn='수원 그린웨이브',pro='인천 핑크스톰')
def eff(t):
    o=[]
    for e in t:
        w=e.split()
        if not w: continue
        who='모두' if len(w)>1 and w[1]=='all' else w[1] if len(w)>1 else ''
        o.append(f'{who} 자신감 {w[2]}' if w[0]=='conf' else f'{who} {" ".join(w[2:])}' if w[0]=='stat' else f'{who} 피로 {w[2]}' if w[0]=='fatigue' else f'표시 「{" ".join(w[1:])}」' if w[0]=='flag' else f'{who} 영입' if w[0]=='join' else e.strip())
    return ', '.join(o)
def scene(l):
    if l.startswith('talk_'): p=l.split('_'); return f'면담: {p[1]} ({p[2]})'
    return f'장면 `{l}`'+(' (이겼을 때)' if l.endswith('_win') else ' (졌을 때)' if l.endswith('_lose') else '')
out=['# 스토리 묶음: 팀 정보와 1~8화 대사','','> 자동 생성: `python3 nds/tools/story_md.py`. 고칠 때는 원본(`docs/TEAMS.md`, `nds/story/ep1~8.txt`)을 고친다.','> 괄호는 표정, 기울임은 해설. 선택지 뒤의 화살표는 이어지는 장면, 괄호 속은 게임에 주는 효과다.','','# 1부. 팀 정보','']
out+=[('#'+l if l.startswith('#') else l) for l in (R/'docs/TEAMS.md').read_text().splitlines()[1:]]+['','# 2부. 대사']
n=0
for f in sorted((R/'nds/story').glob('ep*.txt'),key=lambda p:int(re.sub(r'\D','',p.stem))):
    L=f.read_text().splitlines(); t=next((l for l in L if l.startswith('@episode')),''); no=re.sub(r'\D','',f.stem); out+=['',f"## {no}화. {t.split('|')[1] if '|' in t else ''}",'']; face={}
    for l in L:
        l=l.strip()
        if not l or l.startswith('#'): continue
        if l[0]=='@':
            c,_,a=l[1:].partition(' '); a=a.strip()
            if c=='label': k=a.split('|'); out+=['',f'### {scene(k[0].strip())}'+(f' · {k[1].strip()}화부터' if len(k)>1 else ''),'']
            elif c=='bg': out+=['',f'**[{BG.get(a.split()[0],a)}]**','']
            elif c=='title': out+=['',f"**《{a.replace('|',' · ')}》**",'']
            elif c in('show','emo'):
                w=a.split(); w=w[1:] if c=='show' else w
                if len(w)>1: face[w[0]]=w[1]
                if c=='emo': out.append(f'- ({w[0]}: {w[1]})')
            elif c=='opp': out.append(f'- 상대: {OPP.get(a,a)}')
            elif c=='choice': out+=['',f'**선택: {a or "무슨 말을 할까"}**','']
            elif c=='do': out.append(f'- (효과: {eff(a.split(";"))})')
            elif c=='goto': out.append(f'- → 장면 `{a}`')
            elif c=='if': k,_,b=a.partition('->'); out.append(f'- 「{k.strip()}」이면 → 장면 `{b.strip()}`')
            elif c=='hub': out.append(f"- 훈련 캠프 {a.split()[0]}주 → 장면 `{a.split('->')[1].strip()}`")
            elif c=='match': k,_,b=a.partition('->'); x=[s.strip() for s in b.split(',')]; out.append(f"- **경기: {OPP.get(k.strip(),k.strip())}** → 이기면 `{x[0]}`, 지면 `{x[-1]}`")
            elif c=='ending': out.append(f"- **엔딩: {a.split('|')[-1]}**")
            continue
        if l[0]=='>':
            p=l[1:].split(' ; '); t,_,to=p[0].partition('->'); e=eff(p[1:]); out.append(f'- {t.strip()}'+(f' → `{to.strip()}`' if to else '')+(f' ({e})' if e else '')); n+=1; continue
        m=re.match(r'^([^:\[\]]*)(?:\[([^\]]+)\])?:\s*(.*)$',l)
        if not m: raise SystemExit(f'{f.name}: 모르는 줄: {l}')
        who,ex,tx=m[1].strip(),m[2],re.sub(r'\{([^}]+)\}',r'(\1) ',m[3]); n+=1
        if not who: out+=['',f'*{tx}*','']; continue
        if ex: face[who]=ex
        out.append(f"- **{who}**"+(f' ({ex})' if ex else '')+f': {tx}')
s=re.sub(r'\n{3,}','\n\n','\n'.join(out))+'\n'; (R/'docs/STORY_BUNDLE.md').write_text(s); print('대사·해설·선택지',n,'줄',len(s.encode())//1024,'KB')
