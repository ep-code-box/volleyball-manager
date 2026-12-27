"""DS 전용 몸 모델: 몸통·팔·다리를 고리로 쌓는다. 가슴과 허리 굵기는 원본 모델(assets/player3d/model_0.bin)에서 광선으로 재고,
팔·다리·신발의 굴곡은 기준 원화(art/ref/style_ok_sheet.png 가운데 선수)의 폭을 줄마다 재서 옮긴 숫자다. 면은 굵기가 꺾이는 자리에만 쓰고,
옷 무늬·주름·밑단 그늘·보호대·양말·신발 줄은 그림으로 그린다. mkds3d.py 가 부른다"""
import numpy as np
TW,TH_,ROWS=64,128,52      # 그림 크기, 몸통이 쓰는 줄 수. 한 점이 1.2cm: 화면의 한 점보다 촘촘하면 무늬가 점박이로 깨진다
PX={'leg':(1,16),'arm':(18,12),'shoe':(31,14),'skin':(46,6)}; L0=53      # 아래쪽 칸: 부위 → (왼쪽 끝, 폭), 첫 줄. 둘레는 반만 그려 앞뒤로 접어 쓴다
Y0,Y1=.880,1.480
# 어깨 위: 높이 → (옆 반폭, 앞, 뒤, 앞뒤 가운데). 어깨끝에서 목으로 비스듬히 올라간다
TOP={1.408:(.100,.052,.052,-.024),1.444:(.076,.042,.046,-.026),1.472:(.044,.038,.040,-.029)}
class Src:
    def __init__(s,tri): s.a=tri[:,0]; s.e1=tri[:,1]-s.a; s.e2=tri[:,2]-s.a
    def far(s,o,d,lim):      # 안에서 밖으로 쏜 광선이 lim 안에서 맨 나중에 만나는 겉면
        h=np.cross(d,s.e2); a=(s.e1*h).sum(1); ok=abs(a)>1e-12; f=np.where(ok,1/np.where(ok,a,1),0); q=o-s.a; u=f*(q*h).sum(1); c=np.cross(q,s.e1); v=f*(c@d); t=f*(s.e2*c).sum(1); m=ok&(u>=-1e-6)&(v>=-1e-6)&(u+v<=1+1e-6)&(t>1e-4)&(t<lim); return t[m].max() if m.any() else None
def ring(src,o,A,B,n,lim,phase,grow,cut=None):
    """o 둘레의 고리: A·B 평면에서 n 방향. cut(방향) → 그 방향의 한계"""
    P=[]
    for i in range(n):
        th=2*np.pi*(i+phase)/n; d=A*np.cos(th)+B*np.sin(th); L=min(lim,cut(d) if cut else 9); r=src.far(o,d,L); P.append((d,r,L))
    good=[r for _,r,_ in P if r]; r0=np.median(good) if good else .03; k=1+(1/np.cos(np.pi/n)-1)*.55      # 꺾인 만큼 부풀려 원본 부피를 지킨다
    return [o+d*((min(r,L) if r else min(r0,L))*k+grow) for d,r,L in P]
def tube(rings,bones,uv,cap=None):
    """고리 사이를 면으로. uv(고리, 칸) → 그림 자리. cap = 끝점 (자리, 그림 자리)"""
    n=len(rings[0]); V=np.array(rings); T=[]
    for i in range(len(rings)-1):
        for j in range(n): a,b,c,d=(i,j),(i,(j+1)%n),(i+1,(j+1)%n),(i+1,j); T+=[(a,b,c),(a,c,d)]
    if cap is not None: i=len(rings)-1; T+=[((i,j),(i,(j+1)%n),(i,-1)) for j in range(n)]
    pos=lambda k: V[k[0]][k[1]] if k[1]>=0 else cap[0]
    N={}
    for t in T:
        f=np.cross(pos(t[1])-pos(t[0]),pos(t[2])-pos(t[0]))
        for k in t: N[k]=N.get(k,0)+f
    return [[(bones[k[0]],pos(k),N[k]/max(1e-9,np.linalg.norm(N[k])),*(uv(*k) if k[1]>=0 else cap[1])) for k in t] for t in T]
def outward(T):      # 겉이 바깥을 보는지 부피 부호로 확인
    v=sum(np.dot(t[0][1],np.cross(t[1][1],t[2][1])) for t in T); return T if v>0 else [[t[0],t[2],t[1]] for t in T]
# 팔다리 숫자 (m). 다리: 높이, 옆 반폭, 앞, 뒤, 앞뒤 가운데, 뼈
LEG={'h':[(.990,.080,.076,.104,0,'UpperLeg'),(.866,.089,.084,.106,0,'UpperLeg'),(.646,.058,.055,.052,-.012,'UpperLeg'),(.468,.045,.040,.045,-.028,'LowerLeg'),(.350,.051,.036,.056,-.040,'LowerLeg'),(.180,.028,.026,.034,-.042,'LowerLeg'),(.080,.030,.030,.036,-.040,'Foot')],
     'l':[(.990,.080,.076,.100,0,'UpperLeg'),(.866,.088,.082,.104,0,'UpperLeg'),(.646,.058,.055,.052,-.012,'UpperLeg'),(.468,.046,.040,.046,-.028,'LowerLeg'),(.345,.051,.036,.056,-.040,'LowerLeg'),(.080,.028,.028,.034,-.040,'Foot')]}
# 팔: 몸 가운데에서 거리, 위아래 반, 앞뒤 반, 높이, 앞뒤 가운데, 뼈. 손목에서 가늘고 손바닥에서 납작하게 퍼진다
ARM={'h':[(.142,.040,.042,1.398,-.024,'UpperArm'),(.331,.034,.036,1.402,-.026,'LowerArm'),(.420,.033,.037,1.402,-.028,'LowerArm'),(.552,.0145,.0195,1.402,-.022,'Hand')],
     'l':[(.140,.042,.044,1.398,-.024,'UpperArm'),(.350,.035,.038,1.402,-.027,'LowerArm'),(.552,.0135,.0185,1.402,-.022,'Hand')]}
# 손: 몸 가운데에서 거리, 두께 반, 폭 반. 손목 → 손바닥 → 손가락 끝(뭉툭하게). 그림 HAND 칸에 손가락 사이 골을 그린다
HANDS=[(.545,.015,.021),(.612,.014,.043),(.704,.008,.033)]; HU,HV=(46,16),(L0+12,22)
# 신발: 앞뒤 자리, 옆 반폭, 윗면, 밑면
SHOE={'h':[(-.088,.029,.082,.004),(-.012,.036,.094,.0),(.072,.043,.050,.0)],'l':[(-.086,.031,.086,.0),(.062,.042,.054,.0)]}
LY,AX=(.080,.990),(.060,.700)      # 그림 줄이 맡는 길이: 다리 높이, 팔 길이
def lv(y): return (L0+.5+(LY[1]-y)/(LY[1]-LY[0])*71)/TH_
def av(x): return (L0+.5+(x-AX[0])/(AX[1]-AX[0])*47)/TH_
def fold(part,th): x,w=PX[part]; th=th%(2*np.pi); return (x+.5+min(th,2*np.pi-th)/np.pi*(w-1))/TW
SKIN=((PX['skin'][0]+3)/TW,(L0+3)/TH_)
def fat(n): return 1+(1/np.cos(np.pi/n)-1)*.6      # 각진 만큼 부풀려 부피를 지킨다
def build(tri,hi,B):
    """B: 뼈 이름 → 번호"""
    k='h' if hi else 'l'; src=Src(tri); X,Y,Z=np.eye(3); g=.004 if hi else .0065; out=[]; n=8 if hi else 6
    def trunk(rs,bn,vy):      # 위에서 본 고리 n각 통. 한 바퀴 그림을 쓴다
        T=[]; V=np.array(rs); N=np.zeros_like(V)
        for i in range(len(rs)-1):
            for j in range(n):
                for t in (((i,j),(i,j+1),(i+1,j+1)),((i,j),(i+1,j+1),(i+1,j))):
                    T.append(t); f=np.cross(V[t[1][0]][t[1][1]%n]-V[t[0][0]][t[0][1]%n],V[t[2][0]][t[2][1]%n]-V[t[0][0]][t[0][1]%n])
                    for a,b in t: N[a][b%n]+=f
        N/=np.linalg.norm(N,axis=2)[...,None]; out.extend(outward([[(bn[a],V[a][b%n],N[a][b%n],b/n,(Y1-vy[a])/(Y1-Y0)*ROWS/TH_) for a,b in t] for t in T]))
    def body(y,sx=1.,sz=1.,add=0.):
        if y in TOP: w,f,b,c=TOP[y]; w*=1 if hi else 1.06; return [np.array([w*np.sin(t),y,c+(f if np.cos(t)>0 else b)*np.cos(t)]) for t in 2*np.pi*np.arange(n)/n]
        o=np.array([0,y,-.004 if y<1.3 else -.012]); cut=(lambda d:.142/max(.2,abs(d[0]))) if y>1.33 else None; return [o+(p-o)*[sx,1,sz]+add*(p-o)/np.linalg.norm(p-o) for p in ring(src,o,Z,X,n,.19,.0,g,cut)]
    # 반바지 허리와 상의는 따로: 상의 밑단이 반바지 위로 살짝 떠서 그 자리에 층이 생긴다
    trunk([body(.922,.80,.80),body(1.030,.97,.97)],[B['C_Hips']]*2,(.885,.985))
    ys=[.982,1.125,1.290,1.408,1.444,1.472] if hi else [.982,1.150,1.350,1.468]
    if not hi: TOP[1.468]=(.052,.040,.044,-.028)
    trunk([body(y,*((1.0,1.0,.010) if y<1. else (.95,.96,.0) if y<1.2 else (1.,1.,0.))) for y in ys],[B['C_Hips'] if y<1.03 else B['C_Spine'] if y<1.16 else B['C_UpperChest'] for y in ys],[max(y,1.002) for y in ys])
    q=[ring(src,np.array([0,y,z]),Z,X,5 if hi else 3,.075,.5,g*.5) for y,z in ((1.450,-.024),(1.505,-.026))]; out+=outward(tube(q,[B['C_UpperChest'],B['C_Neck']],lambda i,j:SKIN))
    for s,L in ((1,'L_'),(-1,'R_')):
        m=5 if hi else 4; ph=0 if hi else .5; th=2*np.pi*(np.arange(m)+ph)/m; c=fat(m)
        R=[[np.array([s*(.074+w*c*np.sin(t)),y,zc+(f if np.cos(t)>0 else b)*c*np.cos(t)]) for t in th] for y,w,f,b,zc,_ in LEG[k]]
        for r in R:      # 안쪽은 몸 가운데를 넘지 않는다
            for p in r: p[0]=s*max(.002,s*p[0])
        out+=outward(tube(R,[B[L+q[5]] for q in LEG[k]],lambda i,j:(fold('leg',th[j]),lv(LEG[k][i][0]))))
        # 신발: 위가 0도
        m=4; ts=2*np.pi*(np.arange(m)+.5)/m; R=[[np.array([s*(.076+w*1.25*np.sin(t)),(tp+bt)/2+(tp-bt)/2*np.sign(np.cos(t)),z]) for t in ts] for z,w,tp,bt in SHOE[k]]
        sv=lambda z:(L0+.5+(z+.09)/.225*17)/TH_; out+=outward(tube(R,[B[L+'Foot']]*len(R),lambda i,j:(fold('shoe',ts[j]),sv(SHOE[k][i][0])),(np.array([.080*s,.018,.130]),((PX['shoe'][0]+6)/TW,sv(.130)))))
        # 팔: 선 자세는 팔을 옆으로 벌렸다. 어깨 끝은 둥글게 막는다 (열어 두면 팔을 내렸을 때 뿔처럼 솟는다)
        m=4 if hi else 3; ta=2*np.pi*(np.arange(m)+(.5 if hi else 0))/m; c=fat(m); mk=lambda x,h,d,yc,zc:[np.array([x*s,yc+h*c*np.cos(t),zc+d*c*np.sin(t)]) for t in ta]
        A=ARM[k]; x,h,d,yc,zc,_=A[0]; R=[mk(.088,h*.80,d*.90,1.400,-.024)]+[mk(*q[:5]) for q in A]; bn=[B[L+'UpperArm']]+[B[L+q[5]] for q in A]; xs=[.088]+[q[0] for q in A]
        out+=outward(tube(R,bn,lambda i,j:(fold('arm',ta[j]),av(xs[i]))))
        hz=-.018; hb=B[L+'Hand']; hu=lambda z:(HU[0]+.5+(z-hz+.043)/.086*(HU[1]-1))/TW; hv=lambda x:(HV[0]+.5+(x-.545)/.159*(HV[1]-1))/TH_
        Q=[[np.array([x*s,1.402+a*h,hz+b*w]) for a,b in ((1,-1),(1,1),(-1,1),(-1,-1))] for x,h,w in HANDS]; H_=[]
        for i in range(2):
            for j in range(4):
                a,b_,c_,d_=Q[i][j],Q[i][(j+1)%4],Q[i+1][(j+1)%4],Q[i+1][j]; H_+=[(a,b_,c_),(a,c_,d_)]
        H_+=[(Q[2][0],Q[2][1],Q[2][2]),(Q[2][0],Q[2][2],Q[2][3])]
        tb=[np.array([.572*s,1.410,hz+.026]),np.array([.572*s,1.392,hz+.026]),np.array([.622*s,1.401,hz+.036])]; tt=np.array([.648*s,1.394,hz+.076]); H_+=[(tb[0],tb[1],tt),(tb[1],tb[2],tt),(tb[2],tb[0],tt)]      # 엄지
        ctr=np.array([.62*s,1.402,hz])
        for k_,t in enumerate(H_):
            c0=ctr if k_<18 else (tb[0]+tb[1]+tb[2])/3; n_=np.cross(t[1]-t[0],t[2]-t[0]); t=t if n_@(sum(t)/3-c0)>0 else (t[0],t[2],t[1]); out.append([(hb,p,(lambda v:v/np.linalg.norm(v))((p-c0)*[.5,1.6,1]),min(.99,hu(min(p[2],hz+.043))),hv(abs(p[0]))) for p in t])
        pole=np.array([.068*s,1.404,-.024]); o1=np.array([.100*s,1.400,-.024])
        for i in range(m): t=[(bn[0],q,np.array(nq,float),*SKIN) for q,nq in ((R[0][i],R[0][i]-o1),(R[0][(i+1)%m],R[0][(i+1)%m]-o1),(pole,(-s,0,0)))]; f=np.cross(t[1][1]-t[0][1],t[2][1]-t[0][1]); out.append(t if f[0]*s<0 else [t[0],t[2],t[1]])
    return out
# 색 32개: 재질마다 어두운 것부터 밝은 것까지 몇 단계. (재질, 단계들, 기준 단계). 단계 = (빨강 곱, 초록 곱, 파랑 곱, 더하기). 그늘은 조금 붉거나 푸르게
_D3,_D2,_D1,_B,_L=(.60,.56,.68,0),(.75,.72,.80,0),(.88,.86,.90,0),(1,1,1,0),(1.10,1.10,1.10,14)
RAMP=[(0,[(.80,.62,.60,0),(.89,.77,.75,0),(.955,.895,.875,0),_B,(1.01,1.04,1.06,5)],3),(1,[_D3,_D2,_D1,_B,_L],3),(2,[_D2,_D1,_B,_L],2),(3,[_D2,_B],1),(4,[_D2,_B],1),(5,[_D2,_D1,_B,_L],2),(6,[_B],0),(7,[_B],0),
      (8,[(186,186,206),(214,213,224),(240,238,238),(255,255,255)],2),(9,[(17,17,25),(31,31,40),(50,50,66),(80,80,102)],1)]      # 재질: 0 피부 1 바탕 2 둘째 3 셋째 4 옆판·깃 5 반바지 6 띠1 7 띠2 8 흰 천 9 보호대
PAL=[]; FIRST={}
for _m,_l,_b in RAMP: FIRST[_m]=(len(PAL),len(_l),_b); PAL+=[(_m,*v) for v in _l]
assert len(PAL)==32
# 장비 구역 (2026-12-27): 팔다리의 맨살을 열두 토막으로 나누어 토막마다 색 번호를 따로 준다. 선수마다 색표만 바꾸면 보호대·슬리브·양말·토시가 되므로
# 그림을 더 올리지 않는다. 어느 장비가 어느 토막에 무슨 천을 입히는지는 source/live3d.c 의 LEG_·ARM_ 표
LEGZ=[(.720,.866),(.690,.720),(.646,.690),(.430,.468),(.405,.430),(.350,.385),(.190,.405),(.158,.190)]; ARMZ=[(.210,.284),(.284,.384),(.384,.485),(.485,.545)]; ZONE0=len(PAL); ZLV=5      # 높이, 몸 가운데에서 거리
for _i in range(12): FIRST[10+_i]=(ZONE0+_i*ZLV,ZLV,3); PAL+=[(0,*v) for v in RAMP[0][1]]
NM=len(FIRST)
def zones(v,L,k0,c,free):      # 토막에 재질 번호를 매긴다 (나중 것이 이긴다: 줄무늬는 넓은 토막 위에)
    for i in sorted(range(len(L)),key=lambda i:L[i][0]-L[i][1]): c[free&(v>L[i][0])&(v<=L[i][1])]=k0+i
def rgb(i,skin,kit):      # 색 번호 → 색 (mkds3d.py 의 미리보기와 live3d.c 가 같은 식)
    v=PAL[i]; c=np.array(v[1:4],float)
    if v[0]>=8: return c
    return np.minimum(255,np.array(skin if v[0]==0 else kit[v[0]-1],float)*c+v[4])
def paint(pat,motif,shorts):
    """위: 몸통을 한 바퀴 편 그림 (가로 = 앞 가운데에서 한 바퀴, 세로 = 목에서 밑단). 아래: 다리·팔·신발 칸.
    재질 그림 M 과 음영 S(단계, 0 이 기준)를 크게 따로 그린 뒤 줄이면서 색 단계로 바꾼다. 음영은 넓고 부드럽게: 가는 선은 작은 화면에서 점으로 깨진다"""
    K=8; ss=lambda a,b,v:np.clip((v-a)/(b-a),0,1)**2*(3-2*np.clip((v-a)/(b-a),0,1)); g=lambda v,w:np.exp(-(v/w)**2)
    def crease(d,w,k=1.): return k*(-1.9*g(d,w)+1.1*g(d-w*2.1,w*1.2))      # 주름: 어두운 골 바로 위에 밝은 등
    M=np.zeros((TH_*K,TW*K),int); S=np.zeros((TH_*K,TW*K)); v,u=np.mgrid[0:ROWS*K,0:TW*K]; th=(u+.5)/(TW*K)*2*np.pi; y=Y1-(v+.5)/(ROWS*K)*(Y1-Y0); a=np.where(th>np.pi,th-2*np.pi,th); fr=abs(a)<np.pi/2      # a: 앞이 0, 왼쪽(+x)이 +
    side=np.where(fr,a,np.sign(a)*np.pi-a)/(np.pi/2); b=abs(side)      # -1(오른 옆)~1(왼 옆), 앞뒤 모두 옆에서 이어진다
    U=np.where(fr,.25+side*.25,.75+(1 if pat in (2,7) else -1)*side*.25); U=np.where(fr,np.clip(U,0,.4999),np.clip(U,.5001,1)); V=np.clip((1.455-y)/.455,0,1)*.955
    I=motif(pat,U.ravel(),V.ravel()).reshape(U.shape)+1
    P=np.stack([np.sin(a)*.155,y,np.cos(a)*.115-.012],-1); q=y<1.0; I[q]=np.array([5,6,7])[shorts(pat,P[q])]
    neck=np.where(fr,1.398+.110*b,1.456); I[(y<=neck)&(y>neck-.014)&(y>1.3)]=4; I[y>neck]=0
    T=1.0*g(b-.42,.34)*g(y-1.315,.055)*fr-1.7*g(y-(1.222+.020*b),.020)*ss(.95,.55,b)*fr-1.0*g(side,.13)*g(y-1.285,.045)*fr      # 가슴 위의 빛, 아래의 그늘, 가운데 골
    T+=~fr*(.9*g(b-.48,.26)*g(y-1.335,.055)-1.2*g(side,.13)*ss(1.04,1.12,y)*ss(1.40,1.33,y))      # 어깨뼈와 등골
    T+=-1.5*ss(.66,1.,b)*ss(1.06,1.16,y)*ss(1.42,1.34,y)+.9*ss(1.405,1.44,y)*ss(.15,.5,b)      # 겨드랑이 밑, 어깨 위의 빛
    w=ss(1.20,1.15,y); T+=w*(crease(y-(1.128+.050*side+.018*np.sin(side*4)),.0125)*ss(-.95,-.3,side)+crease(y-(1.066-.052*side),.0125)*ss(.95,.2,side)*.9)      # 허리에서 당겨진 주름 둘
    T+=-1.3*ss(1.022,1.004,y); T=np.where(q,-2.1*ss(.955,.985,y)+.8*g(b-.5,.25)-.9*g(side,.09),T); T=np.where(I==0,-1.6*ss(.030,.0,y-neck)*fr-.9*~fr,T); M[:ROWS*K]=I; S[:ROWS*K]=T
    yy,xx=np.mgrid[ROWS*K:TH_*K,0:TW*K]; row=(yy+.5)/K-L0-.5; X_=(xx+.5)/K; Q=np.zeros(row.shape,int); R=np.zeros(row.shape)
    def zone(p): x,w=PX[p]; return (X_>=x-1)&(X_<x+w+1),np.clip((X_-x-.5)/(w-1),0,1)*180      # 그 부위 칸인가, 접은 각도(0 앞·위 … 180 뒤·아래)
    m,t=zone('leg'); h=LY[1]-row/71*(LY[1]-LY[0]); c=np.zeros(row.shape,int); pad=(h<=.646)&(h>.468); pant=h>.866; sock=h<.158; c[pant]=5; c[pant&(abs(t-90)<11)]=6; c[pant&(h<.880)]=6; c[pad]=9; c[sock]=8; zones(h,LEGZ,10,c,c==0)
    k=np.where(pant,.9*g(t-45,34)-1.1*ss(115,165,t)+crease(h-(.915+.0005*(t-60)),.012,.8)*ss(110,60,t),0.); k=np.where(pad,1.6*g(t-22,34)*g(h-.590,.035)+.8*g(t-22,30)*g(h-.515,.020)-1.0*g(h-.548,.012)*ss(80,40,t)+.7*g(h-.632,.008)-1.0*ss(.482,.468,h),k)
    sk=~(pant|pad|sock); k=np.where(sk,1.1*g(t-34,30)*(g(h-.745,.060)+g(h-.345,.090))-1.5*ss(105,168,t)-2.2*ss(.828,.866,h)*(1-.5*ss(120,60,t))-1.2*ss(.672,.646,h)-2.4*ss(.430,.468,h)*(h<.47)-.8*g(t-150,30)*g(h-.375,.06),k); k=np.where(sock,-1.3*ss(100,160,t)-1.4*g(h-.146,.007)+.6*g(t-40,30),k); Q[m]=c[m]; R[m]=k[m]
    m,t=zone('arm'); x=AX[0]+row/47*(AX[1]-AX[0]); c=np.zeros(row.shape,int); zones(x,ARMZ,18,c,c==0); k=1.0*g(t,52)-2.0*ss(98,158,t)-.9*g(x-.090,.030)-1.3*ss(.412,.384,x)*(x>.384)-.7*g(x-.270,.014)+.6*g(x-.180,.04)*g(t-60,40)-.9*ss(.60,.66,x)*ss(60,110,t); Q[m]=c[m]; R[m]=k[m]
    m,t=zone('shoe'); z=row/17*.225-.09; c=np.full(row.shape,8); c[(t>42)&(t<112)&(abs(z-.004)<.013)]=1; k=.9*g(t-20,40)-2.2*ss(128,150,t)-1.1*g(z-.082,.010)*ss(120,70,t)-1.0*(g(z-.030,.006)+g(z-.050,.006))*ss(60,25,t)-.8*ss(-.05,-.09,z); mm=m&(row<19); Q[mm]=c[mm]; R[mm]=k[mm]
    m=(X_>=HU[0]-1)&(X_<HU[0]+HU[1]+1)&(row>=11)&(row<36); hx=np.clip((X_-HU[0]-.5)/(HU[1]-1),0,1); hy=np.clip((row-12)/(HV[1]-1),0,1)      # 손: hx 0 새끼 쪽 … 1 엄지 쪽, hy 0 손목 … 1 손끝
    k=.4*g(hy-.42,.16)-1.0*ss(.12,.0,hy)-.6*ss(.12,.0,hx)
    for q_,y0 in ((.27,.60),(.50,.55),(.73,.58)): k=k-3.6*g(hx-q_,.040)*ss(y0,y0+.10,hy)      # 손가락 사이
    k=k-1.1*g(hy-.50,.035)*(hx>.1)+.8*g(hy-.93,.06); Q[m]=0; R[m]=k[m]
    M[ROWS*K:]=Q; S[ROWS*K:]=R; M=M.reshape(TH_,K,TW,K).transpose(0,2,1,3).reshape(TH_,TW,-1); S=S.reshape(TH_,K,TW,K).transpose(0,2,1,3).reshape(TH_,TW,-1); n=np.array([(M==j).sum(2)*(1.25 if j in (4,6) else 1) for j in range(NM)]); j=n.argmax(0); mk=M==j[...,None]; sh=(S*mk).sum(2)/np.maximum(1,mk.sum(2))
    F=np.array([FIRST[i] for i in range(NM)]); f=F[j]; return (f[...,0]+np.clip(np.round(f[...,2]+sh),0,f[...,1]-1)).astype(np.uint8)
