#!/usr/bin/env python3
"""DS 경기 선수 실시간 3D 재료: python3 nds/tools/mkds3d.py [미리보기.png]
DS 전용 몸(ds_body.py)·머리(ds_head.py) + 동작(assets/player3d/motion.bin) + 팀 무늬(art/kits.json) + 표정
→ nds/nitrofs_3d/live3d.bin, nds/source/live3d_data.h"""
import json,struct,io,sys,numpy as np
from pathlib import Path; from PIL import Image
R=Path(__file__).resolve().parents[2]; N=R/'nds'; L=N/'art/model3d/low'; KITS=json.load(open(N/'art/kits.json')); EXPR=['focus','shout','grit','oh','smile','sad']
# ── 원래 모델: 뼈와 그림
d=(R/'assets/player3d/model_0.bin').read_bytes(); n=struct.unpack('<I',d[12:16])[0]; G=json.loads(d[20:20+n]); B=d[28+n:]
def acc(i):
    a=G['accessors'][i]; v=G['bufferViews'][a['bufferView']]; o=v.get('byteOffset',0)+a.get('byteOffset',0); c={'VEC2':2,'VEC3':3,'VEC4':4,'SCALAR':1,'MAT4':16}[a['type']]; return np.frombuffer(B,{5126:'<f4',5125:'<u4',5123:'<u2',5121:'u1'}[a['componentType']],a['count']*c,o).reshape(-1,c)
def tex(key):
    m=next(m for m in G['materials'] if key in m['name']); im=G['images'][G['textures'][m['pbrMetallicRoughness']['baseColorTexture']['index']]['source']]; v=G['bufferViews'][im['bufferView']]; o=v.get('byteOffset',0); return np.asarray(Image.open(io.BytesIO(B[o:o+v['byteLength']])).convert('RGBA')).astype(np.float32)/255
def qm(q): x,y,z,w=np.moveaxis(np.asarray(q,float),-1,0); return np.stack([1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w),2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w),2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)],-1).reshape(*x.shape,3,3)
def mq(M):      # 회전 행렬 → 사원수 (x,y,z,w)
    M=M.reshape(-1,3,3); o=np.zeros((len(M),4))
    for i,m in enumerate(M):
        t=np.trace(m); K=np.array([[m[0,0]-m[1,1]-m[2,2],0,0,0],[m[0,1]+m[1,0],m[1,1]-m[0,0]-m[2,2],0,0],[m[0,2]+m[2,0],m[1,2]+m[2,1],m[2,2]-m[0,0]-m[1,1],0],[m[2,1]-m[1,2],m[0,2]-m[2,0],m[1,0]-m[0,1],t]])/3; w,v=np.linalg.eigh(K); o[i]=v[:,-1]
    return o
par={c:i for i,x in enumerate(G['nodes']) for c in x.get('children',[])}; ix={x.get('name'):i for i,x in enumerate(G['nodes'])}
def rest(i):
    x=G['nodes'][i]; M=np.eye(4); M[:3,:3]=qm(x.get('rotation',[0,0,0,1])); M[:3,3]=x.get('translation',[0,0,0]); return (rest(par[i]) if i in par else np.eye(4))@M
BN=['C_Hips','C_Spine','C_UpperChest','C_Neck','C_Head','L_UpperArm','L_LowerArm','L_Hand','R_UpperArm','R_LowerArm','R_Hand','L_UpperLeg','L_LowerLeg','L_Foot','R_UpperLeg','R_LowerLeg','R_Foot','H1','H2','H3']
PAR=[-1,0,1,2,3,2,5,6,2,8,9,0,11,12,0,14,15,4,17,18]; FULL=['J_Bip_'+b for b in BN[:17]]+['J_Sec_Hair1_01','J_Sec_Hair1_02','J_Sec_Hair1_03']; NB=len(BN)
def bone(g):
    if 'Sec_Hair' in g: return 16+int(g[-1]) if g.startswith('J_Sec_Hair') and g[-1] in '123' else 4
    s=g.replace('J_Bip_',''); side=s[0]; k=s[2:]
    if k in ('Chest',): return 1
    if k=='Shoulder': return 2
    if k=='ToeBase': return BN.index(side+'_Foot')
    if s in BN: return BN.index(s)
    if any(t in k for t in ('Index','Middle','Ring','Little','Thumb')): return BN.index(side+'_Hand')
    return None
RP=np.array([rest(ix[f])[:3,3] for f in FULL])
# 관절 고리 (시안): 이웃한 두 뼈를 반씩 섞은 행렬 열 개를 20~29번 자리에 둔다. 하이라이트 주인공(mkhero.py PAIR)과 같은 순서
PAIR=[('C_Hips','L_UpperLeg'),('C_Hips','R_UpperLeg'),('L_UpperLeg','L_LowerLeg'),('R_UpperLeg','R_LowerLeg'),('C_UpperChest','L_UpperArm'),('C_UpperChest','R_UpperArm'),('L_UpperArm','L_LowerArm'),('R_UpperArm','R_LowerArm'),('C_Hips','C_Spine'),('C_Spine','C_UpperChest')]
SLOT={b:i for i,b in enumerate(BN)}; SLOT.update({a+'+'+b:NB+i for i,(a,b) in enumerate(PAIR)}); SETS=[{i} for i in range(NB)]+[{BN.index(a),BN.index(b)} for a,b in PAIR]      # 자리 → 그 자리가 따르는 뼈들
def mixed(M,P):
    """자리마다 (행렬, 옮김): 꼭짓점 = 행렬 @ 선 자세 자리 + 옮김. live3d.c 의 skeleton·load_bones 와 같은 식이고 섞은 자리는 두 뼈의 평균이다"""
    A=list(M); o=[P[i]-M[i]@RP[i] for i in range(NB)]
    for a,b in PAIR: i,j=BN.index(a),BN.index(b); A.append((A[i]+A[j])/2); o.append((o[i]+o[j])/2)
    return A,o
# ── 동작: 뼈마다 '선 자세에서 얼마나 돌았나'(전체 회전)와 골반 자리
m=(R/'assets/player3d/motion.bin').read_bytes(); nc,nb=struct.unpack_from('<2I',m); o=8; MB=[]; CL=[]
for i in range(nb): MB.append(m[o:o+32].split(b'\0')[0].decode()); o+=32
for c in range(nc):
    lp,nk=struct.unpack_from('<2I',m,o+16); o+=24; CL.append((lp,np.frombuffer(m,'<f4',nk*(4+nb*4),o).reshape(nk,-1))); o+=nk*(4+nb*4)*4
order=[]; 
def walk(i): order.append(i); [walk(c) for c in G['nodes'][i].get('children',[])]
for r in G['scenes'][0]['nodes']: walk(r)
RQ=[rest(ix[f])[:3,:3] for f in FULL]; KEY=[]; clips=[]
for lp,a in CL:
    nk=len(a); GR={}; 
    for i in order:
        nm=G['nodes'][i].get('name'); q=a[:,4+MB.index(nm)*4:8+MB.index(nm)*4] if nm in MB else np.tile(G['nodes'][i].get('rotation',[0,0,0,1]),(nk,1)); M=qm(q); GR[i]=GR[par[i]]@M if i in par else M
    Q=np.stack([mq(GR[ix[f]]@RQ[k].T) for k,f in enumerate(FULL)],1)
    for k in range(1,nk): s=(Q[k]*Q[k-1]).sum(-1)<0; Q[k][s]*=-1
    if lp:
        s=(Q[-1]*Q[0]).sum(-1)<0
    hp=ix[FULL[0]]; pm=rest(par[hp]); pos=a[:,1:4]@pm[:3,:3].T+pm[:3,3]; clips.append((len(KEY),nk,lp)); KEY+=[(a[k,0],pos[k],Q[k]) for k in range(nk)]
# 묶은 머리 다발: 원본은 여섯 마디가 따로 휘는데 DS 는 첫 마디 하나만 쓴다. 그대로 옮기면 등을 뚫으므로 늘어지는 방향을 새로 정한다 (PC 는 마디를 다 쓰므로 그대로 둔다)
sys.path.insert(0,str(Path(__file__).parent)); import ds_tail
def pose_of(k):
    M=qm(k[2]); P=np.zeros((NB,3)); P[0]=k[1]
    for i in range(1,NB): P[i]=P[PAR[i]]+M[PAR[i]]@(RP[i]-RP[PAR[i]])
    return M,P
KEY=ds_tail.hang(clips,KEY,BN,RP,pose_of)
# ── 모델
LODS='l'       # 경기에서는 모두 같은 보통 모델 (좋은 모델은 컷신과 하이라이트 주인공에만: mkcut3d.py·mkhero.py)
# ── 옷 무늬 (scripts/players3d.gd 의 motif·shorts 와 같은 식)
band=lambda v,a,b:(v>=a)&(v<b)
def motif(pat,u,v):      # 0 바탕 1 둘째 2 셋째
    rear=u>.5; x=(u-np.where(rear,.75,.25))*2048; y=v*1600; ax=abs(x); z=np.zeros(u.shape,int)
    if pat==1: q=y-1020+ax*.85; z[band(q,-110,90)]=1; z[band(q,130,190)]=2
    if pat==2: q=y+x*.8; z[band(q,860,910)|band(q,1010,1110)|(q>=1210)]=1; z[band(q,1150,1180)]=2
    if pat==3: w=y+np.sin(x/512*6.2832)*70; z[band(w,960,1130)]=1; z[w>=1140]=2
    if pat==4: q=y-ax*.62; z[(q<200)|(band(q,262,356)&(ax>100))|(band(q,420,490)&(ax>200))]=1; z[band(q,204,232)]=2
    if pat==5: z[band(y,700,830)|band(y,960,1090)|band(y,1220,1350)]=1
    if pat==6: z[np.where(rear,-x,x)>0]=1
    if pat==7:
        r=np.hypot(x+380,y-1760); k=abs((np.arctan2(1760-y,x+380)/.42)%1-.5)*2; z[(k>.55)&band(r,550,1120)]=1; z[r<550]=2
    if pat==8:      # 밑단에서 솟는 물결 가닥, 앞 어깨와 등 허리에 붙인 파스 한 장씩
        c=x/512*6.2832; hem=y+np.sin(c+.6)*75; z[hem>=1290]=1
        for a,b,w in ((1110,1.0,95),(900,1.7,60)): f=y+np.sin(c+b)*70; z[band(f,a,a+w)]=1
        for b,cx,cy,w,h,a in ((0,250,400,165,105,.5),(1,0,1090,300,112,0)):
            dx,dy=x-cx,y-cy; p,q=dx*np.cos(a)+dy*np.sin(a),dy*np.cos(a)-dx*np.sin(a); z[(rear==bool(b))&(np.hypot(np.maximum(abs(p)-w+34,0),np.maximum(abs(q)-h+34,0))<34)]=2
    return z
def shorts(pat,P_):      # P_: 선 자세의 몸 위 자리(m)
    px,h,s=P_[:,0],P_[:,1]-.90,P_[:,2]+.012; z=np.zeros(len(px),int); out=abs(px)>=.075
    if pat==1: w=.045-h*.42; z[out&(abs(s)<w+.007)]=2; z[out&(abs(s)<w)]=1
    if pat==2: q=s+h*.8; z[out&(band(q,-.030,.012)|band(q,.026,.042))]=1; z[out&band(q,.052,.059)]=2
    if pat==3: w=h+np.sin(np.arctan2(px,s-.012)*6)*.010; z[band(w,.030,.050)]=1; z[w<.030]=2
    if pat==4: z[band(s,-.028,.028)]=2; z[band(s,-.020,.020)]=1
    if pat==5: z[band(h,.004,.022)|band(h,.034,.052)]=1
    if pat==6: z[px<0]=1
    if pat==7: k=abs((np.arctan2(s,h+.03)/.40+.5)%1-.5)*2; z[out&(k<.54)&(abs(s)<.05)]=1
    if pat==8: w=h+np.sin(np.arctan2(px,s-.012)*4)*.016; z[band(w,-.012,.010)|band(w,.028,.044)]=1; z[w<-.040]=1
    return z
# 몸 색: 0 피부 1 피부그늘 2 바탕 3 바탕그늘 4 둘째 5 셋째 6 옆판 7 흰천 8 흰천그늘 9 보호대 10 반바지 11 띠1 12 띠2
# 경기용 작은 모델의 무늬: 화면의 한 점이 그림 두 줄이라, 네 줄(160)보다 가는 줄은 점박이로 깨진다. 같은 도안을 굵고 적은 줄로 다시 그린다 (PC·컷신은 위의 motif·shorts 그대로)
def motif_ds(pat,u,v):
    rear=u>.5; x=(u-np.where(rear,.75,.25))*2048; y=v*1600; ax=abs(x); z=np.zeros(u.shape,int)
    if pat==1: q=y-1020+ax*.85; z[band(q,-150,70)]=1; z[band(q,70,200)]=2
    if pat==2: q=y+x*.8; z[q>=1150]=1; z[band(q,1000,1150)]=2
    if pat==3: w=y+np.sin(x/512*6.2832)*60; z[band(w,930,1130)]=1; z[w>=1130]=2
    if pat==4: q=y-ax*.62; z[q<230]=1; z[band(q,230,370)]=2
    if pat==5: z[band(y,640,810)|band(y,980,1150)|(y>=1320)]=1
    if pat==6: z[np.where(rear,-x,x)>0]=1
    if pat==7:
        r=np.hypot(x+380,y-1760); k=abs((np.arctan2(1760-y,x+380)/.62+.25)%1-.5)*2; z[(k>.5)&band(r,500,1120)]=1; z[r<500]=2
    if pat==8:
        c=x/512*6.2832; f=y+np.sin(c+.6)*60; z[(f>=1230)|band(f,880,1050)]=1
        for b,cx,cy,w,h in ((0,250,400,190,120),(1,0,620,300,120)): z[(rear==bool(b))&(abs(x-cx)<w)&(abs(y-cy)<h)]=2
    return z
def shorts_ds(pat,P_):
    px,h,s=P_[:,0],P_[:,1]-.90,P_[:,2]+.012; z=np.zeros(len(px),int); out=abs(px)>=.075
    if pat==1: z[out&(abs(s)<.048-h*.42)]=1
    if pat==2: z[out&band(s+h*.8,-.030,.030)]=1
    if pat==3: z[band(h,.022,.050)]=1; z[h<.022]=2
    if pat==4: z[band(s,-.024,.024)]=1
    if pat==5: z[band(h,.018,.046)]=1
    if pat==6: z[px<0]=1
    if pat==7: z[out&(abs(s)<.026)]=1
    if pat==8: z[h<.014]=1
    return z
TB={'cloth':tex('CLOTH_01'),'skin':tex('Body_00_SKIN'),'shoe':tex('Shoes')}
sys.path.insert(0,str(N/'tools')); import ds_body; TB_=(ds_body.TW,ds_body.TH_)      # 몸 그림 폭·높이
def srctri():      # 원본 몸·옷·신발의 삼각형 (굵기를 재는 데만 쓴다)
    o=[]
    for me in G['meshes']:
        for p in me['primitives']:
            if any(k in G['materials'][p['material']]['name'] for k in ('Body_00','CLOTH')): o.append(acc(p['attributes']['POSITION'])[acc(p['indices']).ravel()].reshape(-1,3,3).astype(float))
    return np.concatenate(o)
import ds_head
TH=ds_head.SIZE; STY=len(ds_head.STYLE)
_t=[ds_body.paint(k['pat'],motif_ds,shorts_ds) for k in KITS]; BT={l:_t for l in LODS}; HT={l:[[ds_head.paint(s,e,l) for e in EXPR] for s in range(ds_head.NTEX)] for l in LODS}      # 머리 그림은 모양 열여덟이 열두 벌을 나눠 쓴다 (ds_head.STYLE)
_s=srctri(); BODY={k:ds_body.build(_s,k=='h',SLOT) for k in LODS}
MESH=[('body_'+k,BODY[k]) for k in LODS]+[(f'head{q}_{k}',ds_head.build(q,k,{b:i for i,b in enumerate(BN)})) for q in range(STY) for k in LODS]
def corner(c,size):      # 꼭짓점 하나를 3D 칩에 보낼 정수로: (뼈, 자리, 법선, 그림 자리)
    b,p,q,u,v=c; nn=[max(-512,min(511,int(round(x*511))))&1023 for x in q/max(1e-9,np.linalg.norm(q))]; P=[int(round(x*4096))&65535 for x in p]; su,sv=[int(round(x*z_*16))&65535 for x,z_ in zip((u,v),size)]
    return (b,P[0]|P[1]<<16,P[2],nn[0]|nn[1]<<10|nn[2]<<20,su|sv<<16)
def cost(vs,st):      # 3D 칩 박자(GBATEK 표): 행렬 갈기 36, 법선 9, 그림 자리 1, 꼭짓점 9. 뼈와 법선이 앞과 같으면 다시 보내지 않는다
    n=0; b,q=st
    for v in vs:
        if v[0]!=b: n+=37; b=v[0]; q=None
        if v[3]!=q: n+=10; q=v[3]
        n+=12
    return n,(b,q)
def quads(Q,T,rel=False):
    """이웃한 두 삼각형을 사각형 하나로. DS 는 사각형도 면 하나로 세므로 한도(2048)를 거의 절반만 쓴다.
    같은 뼈에 붙고(관절에서 꼬이지 않게) 거의 평평하고 볼록한 것만 묶는다. rel: 뼈 하나와 그 뼈를 반 섞은 자리 사이(꺾임이 절반뿐이다)도 묶는다.
    돌려주는 것: 반시계 네 꼭짓점들, 남은 삼각형 번호"""
    E={}; C=[]
    P_=[[np.array(c[1],float) for c in t] for t in T]; nrm=[]
    for q in P_: f=np.cross(q[1]-q[0],q[2]-q[0]); nrm.append(f/max(1e-12,np.linalg.norm(f)))
    for i,t in enumerate(Q):
        for k in range(3): E[(t[k],t[(k+1)%3])]=(i,k)
    for (u,v),(i,k) in E.items():
        if (v,u) not in E: continue
        j,l=E[(v,u)]
        sl={c[0] for c in Q[i]+Q[j]}
        if j<=i or (len(sl)>1 and not (rel and len(sl)==2 and SETS[min(sl)]&SETS[max(sl)])) or nrm[i]@nrm[j]<.86: continue
        c4=[(i,k),(j,(l+2)%3),(i,(k+1)%3),(i,(k+2)%3)]; pt=[P_[x][y] for x,y in c4]; m=nrm[i]+nrm[j]      # u, 건너편, v, 이쪽 꼭짓점
        if min(np.cross(pt[(x+1)%4]-pt[x],pt[(x+2)%4]-pt[(x+1)%4])@m for x in range(4))<=1e-9: continue
        C.append((-(nrm[i]@nrm[j]),i,j,[Q[x][y] for x,y in c4]))
    used=set(); out=[]
    for _,i,j,q in sorted(C,key=lambda c:c[:3]):
        if i in used or j in used: continue
        used|={i,j}; out.append(q)
    return out,[i for i in range(len(Q)) if i not in used]
def strips(T,size,rel=False):
    """이어진 띠로 묶는다: [(종류 2 삼각형 띠 / 3 사각형 띠, 꼭짓점들)]. 띠 안에서는 면마다 새 꼭짓점만 더 보내면 된다 (꼭짓점 한도 6144 와 처리 시간을 아낀다).
    박자당 면이 가장 많은 띠부터 욕심껏 고른다"""
    K_=[(tuple(corner(c,size) for c in t),t) for t in T]; K_=[(q,t) for q,t in K_ if len({v[:3] for v in q})==3]; Q=[q for q,_ in K_]; F4,rest_=quads(Q,[t for _,t in K_],rel); out=[]; st=(None,None)
    E4={}
    for i,q in enumerate(F4):
        for k in range(4): E4.setdefault((q[k],q[(k+1)%4]),[]).append((i,k))
    free=set(range(len(F4)))
    while free:
        best=None
        for i in free:
            for k in range(4):
                q=F4[i]; vs=[q[k],q[(k+1)%4],q[(k+3)%4],q[(k+2)%4]]; use=[i]; c,s_=cost(vs,st); c+=2
                if best is None or c<best[0]: best=(c,list(vs),list(use),s_)
                while 1:
                    n=[x for x in E4.get((vs[-2],vs[-1]),[]) if x[0] in free and x[0] not in use]
                    if not n: break
                    j,l=n[0]; w=F4[j]; add=[w[(l+3)%4],w[(l+2)%4]]; d,s_=cost(add,s_); c+=d; vs+=add; use.append(j)
                    if c/len(use)<best[0]: best=(c/len(use),list(vs),list(use),s_)
        out.append((3,best[1])); free-=set(best[2]); st=best[3]
    left=set(rest_); E={}
    for i in rest_:
        t=Q[i]
        for r in range(3): E.setdefault((t[r],t[(r+1)%3]),[]).append((i,t[(r+2)%3]))
    while left:
        best=None
        for i in left:
            for r in range(3):
                t=Q[i]; vs=[t[r],t[(r+1)%3],t[(r+2)%3]]; use=[i]; c,s_=cost(vs,st); c+=2; k=(c/1,-1)
                if best is None or c<best[0]: best=(c,list(vs),list(use),s_)
                while 1:
                    a,b=vs[-2],vs[-1]; e=(b,a) if len(use)&1 else (a,b); n=[(j,x) for j,x in E.get(e,[]) if j in left and j not in use]
                    if not n: break
                    j,x=min(n,key=lambda q:cost([q[1]],s_)[0]); d,s_=cost([x],s_); c+=d; vs.append(x); use.append(j)
                    if c/len(use)<best[0]: best=(c/len(use),list(vs),list(use),s_)
        out.append((2,best[1])); left-=set(best[2]); st=best[3]
    return out
def dlist(T,size,tail=False,rel=False):
    """DS 그림 명령 묶음. 값이 없는 명령으로 묶음을 끝내면 안 되므로(GBATEK) END 는 넣지 않는다. tail: 투영·위치 행렬을 원래대로 돌려놓는 것까지 묶음에 넣어 CPU 가 기다리지 않게 한다"""
    cmds=[]; b=q=None
    faces=0
    for kind,vs in strips(T,size,rel):
        faces+=len(vs)//2-1 if kind==3 else len(vs)-2; cmds.append((0x40,[kind if kind==3 or len(vs)>3 else 0]))
        for v in vs:
            if v[0]!=b: cmds.append((0x14,[v[0]])); b=v[0]; q=None
            if v[3]!=q: cmds.append((0x21,[v[3]])); q=v[3]
            cmds+=[(0x22,[v[4]]),(0x23,[v[1],v[2]])]
    if tail:
        cmds+=[(0x10,[0]),(0x12,[1]),(0x10,[2]),(0x15,[]),(0x20,[0x7FFF])]
        while len(cmds)%4==0: cmds.append((0x20,[0x7FFF]))      # IDENTITY(값 없음)가 묶음 끝에 오지 않게
        k=next(i for i,c in enumerate(cmds) if c[0]==0x15)
        if k%4==3: cmds.insert(k,(0x20,[0x7FFF]))
    w=[]
    for i in range(0,len(cmds),4): g=cmds[i:i+4]; assert g[-1][1]; w.append(sum(c<<8*j for j,(c,_) in enumerate(g))); w+=[x for _,a in g for x in a]
    n=lambda k:sum(c==k for c,_ in cmds); print(f'  삼각형 {len(T)} → 면 {faces} 띠 {n(0x40)} 꼭짓점 {n(0x23)} 법선 {n(0x21)} 행렬 {n(0x14)} 칩 박자 {n(0x14)*36+n(0x21)*9+n(0x22)+n(0x23)*9+n(0x40)}')
    return struct.pack(f'<{len(w)+1}I',len(w),*w)
def pack8(t): return t.astype(np.uint8).tobytes()      # 한 점 1바이트 (256색 형식이지만 32색만 써서 선수마다 색표를 겹쳐 둔다)
cy,sy,cp,sp=np.cos(.2618),np.sin(.2618),np.cos(.13963),np.sin(.13963); LOOK=np.array([cy*cp,-sp,-sy*cp]); RI=np.cross(LOOK,[0,1,0]); RI/=np.linalg.norm(RI); UP=np.cross(RI,LOOK); CAM=np.stack([RI,UP,-LOOK]); SUN=np.array([-.6,.65,-.5]); SUN/=np.linalg.norm(SUN)
def write():
    blob=bytearray(); secs=[]
    def add(b):
        while len(blob)%4: blob.append(0)
        secs.append((len(blob),len(b))); blob.extend(b)
    add(b''.join(struct.pack('<2HI',f,k,l) for f,k,l in clips))
    add(b''.join(struct.pack('<h3h',int(round((t if clips_loop(i) else t)*(16384 if clips_loop(i) else 4096))),*[int(round(x*4096)) for x in p])+np.round(q*16384).clip(-32767,32767).astype('<i2').tobytes() for i,(t,p,q) in enumerate(KEY)))
    add(np.round(np.array([RP[i]-(RP[PAR[i]] if PAR[i]>=0 else 0) for i in range(NB)])*4096).astype('<i2').tobytes()+np.round(RP*4096).astype('<i2').tobytes())
    for i,(_,t) in enumerate(MESH): add(dlist(t,TH['l'] if i else TB_,tail=i<1,rel=i<1))
    add(b''.join(pack8(t) for l in LODS for t in BT[l])); add(b''.join(pack8(t) for l in LODS for q in HT[l] for t in q))
    def front(c,j,ms):      # 카메라를 보는 면과, 그 면들이 차지하는 꼭짓점 (DS 한도 2048·6144)
        A_,o_=mixed(*pose(c,KEY[clips[c][0]+j][0])); nf=nv=0; I16=lambda x:(x&65535)-((x&32768)<<1)
        for m in ms:
            for kind,vs in STR[m]:
                X=[CAM@(A_[v[0]]@(np.array([I16(v[1]),I16(v[1]>>16),I16(v[2])])/4096)+o_[v[0]]) for v in vs]; on=False; cr=lambda a,b,c_:(b[0]-a[0])*(c_[1]-a[1])-(c_[0]-a[0])*(b[1]-a[1])
                if kind==3:
                    for k in range(0,len(vs)-2,2): a,b,d_,c_=X[k:k+4]; see=cr(a,b,c_)+cr(a,c_,d_)>0; nf+=see; nv+=(2 if on else 4) if see else 0; on=see
                    continue
                for k in range(len(vs)-2): a,b,c_=X[k:k+3]; see=(cr(a,b,c_)>0)!=bool(k&1); nf+=see; nv+=(1 if on else 3) if see else 0; on=see
        return nf,nv
    big=max(range(STY),key=lambda q:len(MESH[1+q][1]))+1; STR={m:strips(MESH[m][1],TH['l'] if m else TB_,rel=m==0) for m in (0,big)}      # 머리는 면이 가장 많은 모양으로 잰다
    FR=np.max([front(c,clips[c][1]//2,(0,big)) for c in range(0,len(clips),2)],0); print('앞면·꼭짓점',FR)
    h=struct.pack('<II',0x3344534C,len(secs))+b''.join(struct.pack('<II',a+8+8*len(secs),b) for a,b in secs); (N/'nitrofs_3d/live3d.bin').write_bytes(h+bytes(blob))
    kc=lambda k:'{'+', '.join('{%d,%d,%d}'%(c>>16,c>>8&255,c&255) for c in (int(x,16) for x in k))+'}'
    H=['// 자동 생성: tools/mkds3d.py','#pragma once','#include <stdint.h>',f'#define L3_BONES {NB}',f'#define L3_KEYS {len(KEY)}',f'#define L3_CLIPS {len(clips)}',f'#define L3_KITS {len(KITS)}',f'#define L3_EXPR {len(EXPR)}',f'#define L3_STYLES {STY}',f'#define L3_HEADS {ds_head.NTEX}   // 머리 그림 벌 수',f'#define L3_FRONT {FR[0]}   // 한 명이 쓰는 면',f'#define L3_VERT {FR[1]}    // 한 명이 쓰는 꼭짓점',f'#define L3_PAIRS {len(PAIR)}   // 두 뼈를 반씩 섞는 행렬: L3_BONES 번 자리부터','static const uint8_t L3_PAIR[L3_PAIRS][2] = {'+', '.join('{%d,%d}'%(BN.index(a),BN.index(b)) for a,b in PAIR)+'};','#define L3_SEC_BODY 3','#define L3_SEC_HEAD 4',f'#define L3_BODY_COLS {len(ds_body.PAL)}',f'#define L3_ZONE0 {ds_body.ZONE0}   // 장비 구역의 첫 색 번호, 구역마다 {ds_body.ZLV}단계',f'#define L3_SEC_TEX {3+len(MESH)}',f'#define L3_BODY_BYTES {TB_[0]*TB_[1]}',f'#define L3_HEAD_BYTES {TH["l"][0]*TH["l"][1]}',
       *[f'#define L3_{n}_FMT ({int(np.log2(z[0]))-3}u << 20 | {int(np.log2(z[1]))-3}u << 23 | 4u << 26)' for n,z in (('BODY',TB_),('HEAD',TH['l']))],
       *['#define L3_L%s %.5ff'%(a,b) for a,b in zip('XYZ',-(CAM@SUN)*.98)],'#define L3_CAMI {'+', '.join('{'+', '.join(str(int(round(x*4096))) for x in r)+'}' for r in CAM)+'}   // 1/4096','#define L3_CAM {'+', '.join('{'+', '.join('%.6ff'%x for x in r)+'}' for r in CAM)+'}',f'#define L3_HEAD_COLS {len(ds_head.COL)}',f'#define L3_BANGS {ds_head.BANGS}   // 밴드 밑 앞머리의 첫 색 번호','#define L3_HEAD_PAL {'+', '.join('{%d,%d,%d,%d}'%(k,*c) for k,c in zip(ds_head.KIND,ds_head.COL))+'}   // 종류(1 피부색 2 머리색)·색','#define L3_BODY_PAL {'+', '.join('{%d,%d,%d,%d,%d}'%(v[0],*((v[1:4]) if v[0]>=8 else [int(round(x*128)) for x in v[1:4]]),0 if v[0]>=8 else v[4]) for v in ds_body.PAL)+'}   // 재질(0 피부 1~7 팀색 8·9 그대로)·곱(1/128) 또는 색·더하기',
       f'static const uint8_t L3_HEAD_OF[L3_STYLES] = {{{",".join(str(a) for a,_ in ds_head.STYLE)}}};      // 머리 모양 → 머리 그림',
       '// 장비 [종류][구역][단계] → 그 자리에 쓸 몸 색 번호 (mkds3d.py wear)',*[f'static const uint8_t {n}[{len(T)}][{len(T[0])}][{ds_body.ZLV}] = {{'+','.join('{'+','.join('{'+','.join(str(ds_body.FIRST[int(m)][0]+l) for l in LVL[int(m)])+'}' for m in q)+'}' for q in T)+'};' for n,T in (('L3_LEG',LEGM),('L3_ARM',ARMM))],
       'static const int8_t L3_PAR[L3_BONES] = {'+','.join(map(str,PAR))+'};','// 팀 옷: 팀 줄임말, 바탕·둘째·셋째·옆판·반바지·띠1·띠2 (앞은 선수, 뒤는 리베로)','typedef struct { char sn[4]; uint8_t c[2][7][3]; } L3Kit;',
       'static const L3Kit L3_KIT[L3_KITS] = {']+['    {"%s", {%s, %s}},'%(k['sn'],kc(k['main']),kc(k['libero'])) for k in KITS]+['};']
    (N/'source/live3d_data.h').write_text('\n'.join(H)+'\n'); print('live3d.bin',len(h)+len(blob),[b for _,b in secs],'동작 열쇠',len(KEY),'면',[(a,len(t)) for a,t in MESH])
def clips_loop(i): return next(l for f,k,l in clips if f<=i<f+k)
# ── 미리보기: DS 와 같은 식으로 그린다
def pose(c,t):
    f,k,l=clips[c]; ts=[KEY[f+i][0] for i in range(k)]; j=max(0,min(k-2,int(np.searchsorted(ts,t))-1)); a,b=KEY[f+j],KEY[f+j+1]; u=np.clip((t-a[0])/max(1e-6,b[0]-a[0]),0,1); q=a[2]*(1-u)+b[2]*np.where((a[2]*b[2]).sum(-1)<0,-1,1)[:,None]*u; q/=np.linalg.norm(q,axis=1)[:,None]; M=qm(q); P=np.zeros((NB,3)); P[0]=a[1]*(1-u)+b[1]*u
    for i in range(1,NB): P[i]=P[PAR[i]]+M[PAR[i]]@(RP[i]-RP[PAR[i]])
    return M,P
HAIRC=[(64,54,88),(120,72,40),(196,150,84),(40,28,26),(92,52,36)]      # 미리보기 머리색
# 장비: 구역마다 입는 천 (live3d_data.h 로 나가서 live3d.c 도 이 표를 쓴다. 줄 순서는 look.h 의 LEG_·ARM_, 칸 순서는 ds_body.LEGZ·ARMZ). 0 맨살 1 팀 색 2 팀 둘째 색 8 흰 천 9 검정
LEGM=['00000000','01999990','00008110','00008188','99900000']; ARMM=['0800','0000','9999','8888','0001']; LVL={0:(0,1,2,3,4),1:(0,1,2,3,4),2:(0,0,1,2,3),8:(0,1,1,2,3),9:(0,0,1,1,2)}
def wear(b,h,kit,leg,arm,band):
    for z,m in enumerate(LEGM[leg]+ARMM[arm]):
        for l in range(ds_body.ZLV): b[ds_body.ZONE0+z*ds_body.ZLV+l]=b[ds_body.FIRST[int(m)][0]+LVL[int(m)][l]]
    if band:
        for i in range(ds_head.BANGS,len(ds_head.COL)): h[i]=h[3 if i<ds_head.BANGS+8 else 1]      # 앞머리를 밴드 안으로 넣어 이마가 드러난다
        c=np.array(kit[0] if band==2 else (54,52,66) if band==3 else (250,248,246),float); K=(.74,.86,.95,1.)
        for i in range(4): h[25+i]=c*K[i]
        if band==1:
            for i in range(3): h[29+i]=c*(.80,.92,1.)[i]
    return b,h
def draw(img,zb,cx,cy_,ppm,c,t,st,ex,kit,lib,turn=0,lod=0,look=(0,0,0)):
    A_,o_=mixed(*pose(c,t)); K=KITS[kit]['libero' if lib else 'main']; K=[np.array([int(x,16)>>16,int(x,16)>>8&255,int(x,16)&255]) for x in K]; kk=K
    BP,HPP=wear([ds_body.rgb(i,(250,222,206),kk) for i in range(len(ds_body.PAL))],[ds_head.rgb(i,(250,222,206),HAIRC[(st*3+kit)%len(HAIRC)]) for i in range(len(ds_head.COL))],kk,*look); RY=np.array([[np.cos(turn),0,np.sin(turn)],[0,1,0],[-np.sin(turn),0,np.cos(turn)]]); C=CAM@RY
    for nm,T,tx,pal in (('b',MESH[0][1],BT['l'][kit],BP),('h',MESH[1+st][1],HT['l'][ds_head.STYLE[st][0]][ex],HPP)):
        for tr in T:
            X=[C@(A_[b]@p+o_[b]) for b,p,_,_,_ in tr]; nn=[(C@A_[b]@(q/max(1e-9,np.linalg.norm(q))))@(CAM@SUN) for b,_,q,_,_ in tr]; S=[(cx+x[0]*ppm,cy_-x[1]*ppm,x[2]) for x in X]; ar=(S[1][0]-S[0][0])*(S[2][1]-S[0][1])-(S[2][0]-S[0][0])*(S[1][1]-S[0][1])
            if ar>=0: continue
            x0,x1=int(max(0,min(s[0] for s in S))),int(min(img.shape[1]-1,max(s[0] for s in S)+1)); y0,y1=int(max(0,min(s[1] for s in S))),int(min(img.shape[0]-1,max(s[1] for s in S)+1))
            if x1<x0 or y1<y0: continue
            yy,xx=np.mgrid[y0:y1+1,x0:x1+1]+.5; a=((S[1][0]-xx)*(S[2][1]-yy)-(S[2][0]-xx)*(S[1][1]-yy))/ar; b=((S[2][0]-xx)*(S[0][1]-yy)-(S[0][0]-xx)*(S[2][1]-yy))/ar; g=1-a-b; zz=a*S[0][2]+b*S[1][2]+g*S[2][2]; ok=(a>=0)&(b>=0)&(g>=0)&(zz>zb[y0:y1+1,x0:x1+1])
            if not ok.any(): continue
            u=a*tr[0][3]+b*tr[1][3]+g*tr[2][3]; v=a*tr[0][4]+b*tr[1][4]+g*tr[2][4]; l=a*nn[0]+b*nn[1]+g*nn[2]; id_=tx[(v[ok]*tx.shape[0]).astype(int)%tx.shape[0],(u[ok]*tx.shape[1]).astype(int)%tx.shape[1]]; col=np.array(pal)[id_]*np.where((l[ok]>.13)[:,None],1,[.90,.80,.83]); sub=img[y0:y1+1,x0:x1+1]; sub[ok]=col; zb[y0:y1+1,x0:x1+1][ok]=zz[ok]
if __name__=='__main__':
    write()
    if len(sys.argv)>1:
        def sheet(lod):      # 위: 가까이 본 얼굴 여섯 표정(앞·옆), 아래: 경기 동작
            im=np.zeros((900,1680,3))+[70,96,170]
            def one(x,y,ppm,c,t,st,e,kit,tn):
                z2=np.full(im.shape[:2],-99.); draw(im,z2,x,y,ppm,c,t,st,e,kit,0,tn,lod); on=z2>-90; ed=np.zeros_like(on)
                for q in ((0,1),(0,-1),(1,0),(-1,0)): ed|=on&~np.roll(on,q,(0,1))
                im[ed]=[56,40,64]
            for i in range(0): one(70+i*140,940 if 0 else int(150+1.36*440),440,31,.3,[3,0,1,2,4,3][i%6],i%6,i%7,-.9 if i<6 else 0)
            im[250:]=[70,96,170]
            Y=[(31,.3,0,0),(0,0,1,0),(12,0,2,0),(14,0,3,0),(34,.1,4,0),(36,.1,5,0),(5,0,0,0)]
            for i,(c,t,e,tn) in enumerate(Y): one(120+i*240,600,130,c,t,i%5,e,i,tn)
            for i,(c,t,e,tn) in enumerate(Y): one(60+i*110,860,60,c,t,i%5,e,i,tn)
            for i,(c,t,e,tn) in enumerate(Y): one(860+i*70,860,34,c,t,i%5,e,i,tn)
            return Image.fromarray(im.clip(0,255).astype('uint8'))
        sheet(0).save(sys.argv[1])
        im=np.zeros((1080,1720,3))+[86,118,190]; P=[(31,.3),(0,0),(12,0),(14,0),(34,.1),(36,.1)]
        def man(x,y,ppm,c,t,st,kit,tn,look):
            z=np.full(im.shape[:2],-99.); draw(im,z,x,y,ppm,c,t,st,0,kit,0,tn,0,look); on=z>-90; ed=np.zeros_like(on)
            for q in ((0,1),(0,-1),(1,0),(-1,0)): ed|=on&~np.roll(on,q,(0,1))
            im[ed]=[56,40,64]
        for i in range(STY): man(50+i*95,int(150+1.0*220),220,31,.3,i,i%8,-.75,(0,0,0)); im[290:]=[86,118,190]
        for i in range(STY): man(50+i*95,int(440+1.0*220),220,31,.3,i,i%8,1.1,(0,0,i%5)); im[580:]=[86,118,190]
        for i in range(STY): man(50+i*95,840,130,31,.3,i,i%8,-.6,(i%5,(i*3+i//5)%5,(0,1,0,2,0,3,4)[i%7]))
        for i in range(STY): man(60+i*92,1000,38,*P[i%6],i,i%8,0,(0,0,0)); man(60+i*92,1070,38,*P[i%6],i,i%8,0,(i%5,(i*3+i//5)%5,(0,1,0,2,0,3,4)[i%7]))
        Image.fromarray(im.clip(0,255).astype('uint8')).save(sys.argv[1].replace('.png','_look.png'))
