#!/usr/bin/env python3
"""버전을 한 번에 바꾼다: python3 nds/tools/setver.py 0.5.0 dev   (공개할 때는 둘째 값 없이)
기준은 nds/source/version.h 하나다. 맥·윈도우·안드로이드 앱 정보(export_presets.cfg)와 DS 롬 이름표(nds/Makefile)를 여기에 맞춘다. 값 없이 부르면 어긋난 곳이 없는지 본다"""
import re,sys; from pathlib import Path
R=Path(__file__).resolve().parents[2]; V=R/'nds/source/version.h'; X=R/'export_presets.cfg'; M=R/'nds/Makefile'
if len(sys.argv)>1:
    n=sys.argv[1]; dev=len(sys.argv)>2; assert re.fullmatch(r'\d+\.\d+\.\d+',n)
    V.write_text(f'// 게임 버전의 기준. 손으로 고치지 말고 python3 nds/tools/setver.py 로 바꾼다. 번호의 뜻은 docs/ROADMAP.md\n#pragma once\n#define GAME_VERSION "{n}"\n#define GAME_VERSION_TEXT "v{n}{" 개발판" if dev else ""}"\n')
    s=X.read_text(); code=sum(int(x)*k for x,k in zip(n.split('.'),(1000000,1000,1))); s=re.sub(r'(?m)^version/code=\d+$',f'version/code={code}',s); s=re.sub(r'((?:short_version|application/version|version/name)=")[\d.]+"',rf'\g<1>{n}"',s); s=re.sub(r'((?:file_version|product_version)=")[\d.]+"',rf'\g<1>{n}.0"',s); X.write_text(s)
    s=M.read_text(); s=re.sub(r'(GAME_SUBTITLE\s*:= Volleyball Manager).*',rf'\1 v{n}{" dev" if dev else ""}',s); M.write_text(s)
n=re.search(r'GAME_VERSION "([\d.]+)"',V.read_text())[1]; a=set(re.findall(r'(?:short_version|application/version|version/name)="([\d.]+)"',X.read_text())); b=set(re.findall(r'(?:file_version|product_version)="([\d.]+)"',X.read_text())); ok=a=={n} and b=={n+'.0'} and f'v{n}' in M.read_text()
print(re.search(r'TEXT "(.*)"',V.read_text())[1],'모두 같음' if ok else f'어긋남: {a} {b}'); sys.exit(not ok)
