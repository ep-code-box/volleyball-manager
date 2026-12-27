#!/usr/bin/env python3
"""원본 선수 모델(assets/player3d/model_0.bin + hair_0~17.bin)의 머리 겉면을 방위·높이 그림으로 펼친다 → nds/art/model3d/ds_head.npz
python3 nds/tools/ds_headwrap.py   (원본 모델을 바꿨을 때만. 그다음 mkds3d.py)
얼굴은 모두 같고 머리카락만 다르다. 눈·눈썹·입은 표정마다 ds_head.py 가 작은 화면용으로 다시 찍으므로 여기서는 지운다"""
import struct,json,io,numpy as np; from pathlib import Path; from PIL import Image
import sys; sys.path.insert(0,str(Path(__file__).parent)); import mk3d_pc; from ds_head import LOW_,STYLE
R=Path(__file__).resolve().parents[2]; O=np.array([0,1.575,-.022]); W,H=512,256
BA=[0,50,62,78,95,130,180]; BE=[[-61,-61,-57,-52,-47,-47,-47],[-61,-61,-57,-51,-46,-44,-44]]      # 방위마다 머리가 끝나는 아래 각도 (단발 / 나머지)
def load(k):
    d=(R/'assets/player3d/model_0.bin').read_bytes(); n=struct.unpack('<I',d[12:16])[0]; G=json.loads(d[20:20+n]); B=d[28+n:]; T={}
    def acc(i): a=G['accessors'][i]; v=G['bufferViews'][a['bufferView']]; o=v.get('byteOffset',0)+a.get('byteOffset',0); c={'VEC2':2,'VEC3':3,'VEC4':4,'SCALAR':1}[a['type']]; return np.frombuffer(B,{5126:'<f4',5125:'<u4',5123:'<u2',5121:'u1'}[a['componentType']],a['count']*c,o).reshape(-1,c)
    def image(m):
        i=G['textures'][m['pbrMetallicRoughness']['baseColorTexture']['index']]['source']
        if i not in T: v=G['bufferViews'][G['images'][i]['bufferView']]; o=v.get('byteOffset',0); T[i]=np.asarray(Image.open(io.BytesIO(B[o:o+v['byteLength']])).convert('RGBA')).astype(np.float32)
        return T[i]
    for nm,P in mk3d_pc.read_hair(R/f'assets/player3d/hair_{k}.bin').items(): yield nm,P['pos'].astype(float)[P['idx']],P['uv'].astype(float)[P['idx']],image(next(m for m in G['materials'] if m['name']==nm))
    for me in G['meshes']:
        if me['name']=='Hair': continue
        for p in me['primitives']:
            m=G['materials'][p['material']]; nm=m['name']
            if 'Body_00' in nm or 'CLOTH' in nm or 'Shoes' in nm: continue
            ix=acc(p['indices']).ravel().reshape(-1,3)
            yield nm,acc(p['attributes']['POSITION']).astype(float)[ix],acc(p['attributes']['TEXCOORD_0'])[ix].astype(float),image(m)
def split(k):      # 머리만: 꼬리와 올림 묶음은 ds_head.py 가 따로 단다
    far=.145 if k in LOW_ or k==13 else .128; o=[]
    for nm,V,UV,T in load(k):
        r=np.linalg.norm(V-O,axis=2).max(1); m=r<(far if 'Hair_00' in nm or 'HairBack' in nm or ('Bangs' in nm and (k in LOW_ or k==13)) else .2)
        if 'NeckFace' in nm: m&=V[...,1].mean(1)>1.47
        if m.any(): o.append((nm,V[m],UV[m],T))
    return o
def unroll(k,hd):
    C=np.zeros((H,W,3)); Z=np.zeros((H,W)); K=np.zeros((H,W),int)
    for nm,V,UV,T in hd:
        d=V-O; r=np.linalg.norm(d,axis=2); a=np.degrees(np.arctan2(d[...,0],d[...,2])); e=np.degrees(np.arcsin(d[...,1]/r)); a=np.where((np.ptp(a,axis=1)>180)[:,None]&(a<0),a+360,a); b=np.interp(abs((a+180)%360-180),BA,BE[k not in LOW_]); e=np.where(e<0,e*-61/b,e); th,tw=T.shape[:2]; kind=1 if 'HAIR' in nm else 2 if 'Eye' in nm or 'Mouth' in nm else 0
        for sh in (0,-360):
            X=np.stack([np.interp(a+sh,[-540,-180,-60,60,180,540],[-1.08,0,.18,.82,1.,2.08])*W,(90-e)/151*H],-1); ar=(X[:,1,0]-X[:,0,0])*(X[:,2,1]-X[:,0,1])-(X[:,2,0]-X[:,0,0])*(X[:,1,1]-X[:,0,1])
            for i in np.nonzero(abs(ar)>1e-9)[0]:
                x=X[i]; x0,y0=np.maximum(np.floor(x.min(0)).astype(int),0); x1=min(W-1,int(np.ceil(x[:,0].max()))); y1=min(H-1,int(np.ceil(x[:,1].max())))
                if x1<x0 or y1<y0: continue
                yy,xx=np.mgrid[y0:y1+1,x0:x1+1]+.5; p=((x[1,0]-xx)*(x[2,1]-yy)-(x[2,0]-xx)*(x[1,1]-yy))/ar[i]; q=((x[2,0]-xx)*(x[0,1]-yy)-(x[0,0]-xx)*(x[2,1]-yy))/ar[i]; g=1-p-q; z=p*r[i,0]+q*r[i,1]+g*r[i,2]; ok=(p>=0)&(q>=0)&(g>=0)&(z>Z[y0:y1+1,x0:x1+1])
                if not ok.any(): continue
                u=p*UV[i,0,0]+q*UV[i,1,0]+g*UV[i,2,0]; w=p*UV[i,0,1]+q*UV[i,1,1]+g*UV[i,2,1]; c=T[(w*th).astype(int)%th,(u*tw).astype(int)%tw]; ok&=c[...,3]>127; C[y0:y1+1,x0:x1+1][ok]=c[...,:3][ok]; Z[y0:y1+1,x0:x1+1][ok]=z[ok]; K[y0:y1+1,x0:x1+1][ok]=kind
    while (Z==0).any():
        for sh in ((-1,0),(1,0),(0,1),(0,-1)): Zr=np.roll(Z,sh,(0,1)); m=(Z==0)&(Zr>0); C[m]=np.roll(C,sh,(0,1))[m]; K[m]=np.roll(K,sh,(0,1))[m]; Z[m]=Zr[m]
    # 색 번호: 0 피부 1 피부그늘 2 머리 3 머리밝음 4 머리그늘
    L=C.mean(2); I=np.where(K==1,np.where(L>84,3,np.where(L<54,4,2)),0); I[(K!=1)&(C[...,0]-C[...,1]>40)&(L>150)]=1; t=int(H*.06); I[:t]=2; Z[:t]=np.median(Z[t:t+6]); return I.astype(np.uint8),Z.astype(np.float32)
if __name__=='__main__':
    D={}
    for k in range(len(STYLE)): D[f'i{k}'],D[f'r{k}']=unroll(k,split(k)); print(k,np.bincount(D[f'i{k}'].ravel()))
    np.savez_compressed(R/'nds/art/model3d/ds_head.npz',**D)
