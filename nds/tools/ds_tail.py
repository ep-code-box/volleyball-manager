"""묶은 머리 다발이 매달리는 방향을 동작 열쇠마다 미리 정한다 (mkds3d.py 가 부른다. DS 하이라이트 주인공도 같은 뼈를 쓴다).
다발은 아래로 늘어지되 등·뒤통수·바닥을 뚫지 않고, 앞 장면의 방향에서 조금 늦게 따라온다"""
import numpy as np
import ds_head
_k=np.arange(600)+.5; _p=np.arccos(1-2*_k/600); _t=np.pi*(1+5**.5)*_k; DIR=np.stack([np.sin(_p)*np.cos(_t),np.cos(_p),np.sin(_p)*np.sin(_t)],1)      # 살펴볼 방향
def _line(k):      # 다발 가운데 줄을 촘촘히
    c=np.array([ds_head.big((0,y,z)) for y,z,_,_ in ds_head.TAIL[k]])[1:]; return np.concatenate([a+(b-a)*np.linspace(0,1,2,endpoint=False)[:,None]+(b-a)*.25 for a,b in zip(c,c[1:])])
LAG=.10      # 따라오는 데 걸리는 시간 (초)
def hang(clips,KEY,BN,RP,pose):
    """KEY 의 머리 끝마디 셋(H1~H3) 회전을 바꾼 새 KEY. pose(M,P) 는 mkds3d.pose 와 같은 뼈 계산"""
    ix={b:i for i,b in enumerate(BN)}; H=[ix['H1'],ix['H2'],ix['H3']]; pts=np.concatenate([_line(k) for k in (1,3,4,6)])-RP[ix['H3']]
    B=[(ix['C_Hips'],(.90,.99)),(ix['C_Spine'],(1.05,1.14)),(ix['C_UpperChest'],(1.22,1.31,1.38))]; hc=np.array([0,1.60,-.02]); out=list(KEY)
    def basis(d,back):
        z=back-(back@d.T)[...,None]*d if d.ndim==1 else back[None]-(d@back)[:,None]*d; z=z/np.maximum(1e-6,np.linalg.norm(z,axis=-1,keepdims=True)); x=np.cross(d,z); return np.stack([x,-d,-z],-1)      # 선 자세의 옆·위·앞이 가는 곳
    for f,n,loop in clips:
        prev=None; T=[KEY[f+i][0] for i in range(n)]; res={}
        for i in list(range(n))*(2 if loop else 1):
            M,P=pose(KEY[f+i]); o=P[ix['C_Head']]+M[ix['C_Head']]@(RP[ix['H1']]-RP[ix['C_Head']]); back=-(M[ix['C_UpperChest']][:,2]+M[ix['C_Head']][:,2])/2; R=basis(DIR,back); X=o+np.einsum('dij,pj->dpi',R,pts); push=X[...,1].min(1)<.02; deep=np.maximum(0,.02-X[...,1].min(1))
            C=np.array([M[b]@(np.array([x,y,-.004])-RP[b])+P[b] for b,ys in B for y in ys for x in (-.05,.05)]+[M[ix['C_Head']]@(ds_head.big(hc)-RP[ix['C_Head']])+P[ix['C_Head']]])
            d2=(X**2).sum(2)[...,None]+(C**2).sum(1)-2*X@C.T; deep=np.maximum(deep,.145-np.sqrt(np.maximum(0,d2.min((1,2)))))
            hd=-M[ix['C_Head']][:,1]; want=np.array([0,-1.,0])*.75+hd*.25; want/=np.linalg.norm(want)
            j=np.argmin(6*np.maximum(0,deep)*10+((DIR-want)**2).sum(1)); g=DIR[j]
            if prev is not None:      # 늦게 따라오되 뚫지 않는 방향으로
                dt=max(0,T[i]-T[i-1]) if i else (T[-1]-T[-2] if loop else 0); a=1-np.exp(-dt/LAG); w=prev+(g-prev)*a; w/=max(1e-6,np.linalg.norm(w)); j=np.argmin(60*np.maximum(0,deep)+((DIR-w)**2).sum(1)); g=w if ((DIR[j]-w)**2).sum()<.02 else DIR[j]
            prev=g; res[i]=basis(g,back)
        for i in range(n): t,p,q=out[f+i]; q=q.copy(); q[H]=_quat(res[i]); out[f+i]=(t,p,q)
        for i in range(1,n):
            q,r=out[f+i][2],out[f+i-1][2]; s=(q[H]*r[H]).sum(-1)<0; q[np.array(H)[s]]*=-1
    return out
def _quat(m):
    t=np.trace(m); K=np.array([[m[0,0]-m[1,1]-m[2,2],0,0,0],[m[0,1]+m[1,0],m[1,1]-m[0,0]-m[2,2],0,0],[m[0,2]+m[2,0],m[1,2]+m[2,1],m[2,2]-m[0,0]-m[1,1],0],[m[2,1]-m[1,2],m[0,2]-m[2,0],m[1,0]-m[0,1],t]])/3; return np.linalg.eigh(K)[1][:,-1]
