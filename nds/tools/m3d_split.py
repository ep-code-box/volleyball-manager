#!/usr/bin/env python3
"""m3d_data.c/h 를 DS 용으로 가볍게: 경기 선수는 실시간 3D(live3d.c)라 DS 에는 손·발 자리 표 한 벌만 넣고, 그림 목록과 나머지 머리 세트는 PC 판에만 둔다. mk3d.py 가 끝에 부른다"""
import re; from pathlib import Path
S=Path(__file__).resolve().parents[1]/'source'
def split():
    p=S/'m3d_data.h'; h=p.read_text()
    if '실시간 3D' in h: return
    n=int(re.search(r'#define M3D_N (\d+)',h)[1]); m=re.search(r'#define M3D_SETS.*\n',h)[0]; p.write_text(h.replace(m,'#ifdef SPIKE_HOST\n'+m+'#else\n#define M3D_SETS 1   // DS 는 실시간 3D\n#endif\n'))
    p=S/'m3d_data.c'; L=p.read_text().split('\n'); f=lambda t:next(k for k,l in enumerate(L) if l.startswith(t)); i,j=f('const uint32_t M3D_OFF[]'),f('const SprFrame M3D_FRAMES[]'); assert j==i+2
    e=next(k for k in range(j,len(L)) if L[k]=='};'); p.write_text('\n'.join(L[:i]+['#ifdef SPIKE_HOST']+L[i:j]+['#endif']+L[j:j+1+n]+['#ifdef SPIKE_HOST']+L[j+1+n:e]+['#endif']+L[e:]))
if __name__=='__main__': split()
