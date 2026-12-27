"""DS 경기용 머리. 생김새는 우리 원본 선수 모델에서 그대로 떠 온다 (ds_headwrap.py → art/model3d/ds_head.npz: 겉면까지의 거리와 색 번호를
방위·높이로 펼친 그림). 얼굴은 다섯 모델이 같고 머리카락만 다르다. 떠 온 것은 밑그림(형태와 눈·코·입·머리선 자리)이고, 머리선·가닥·눈·입·꼬리는 손으로 잡는다.
mkds3d.py 가 부른다. 얼굴을 새로 지어내지 않는다 (2026-12-23 사용자 "우리 모델링 해논거 있자나")"""
import numpy as np; from pathlib import Path; from PIL import Image,ImageDraw,ImageFilter
N=np.load(Path(__file__).resolve().parents[1]/'art/model3d/ds_head.npz')
SIZE={'l':(64,32),'h':(64,32)}
# 색 32개: 0~5 피부(어두운 것부터, 4 가 기준) 6 볼 7~14 머리(어두운 것부터, 10 이 기준) 15 선 16 흰자그늘 17 흰자 18~20 눈동자 21 입속 22 이 23 입술 24 눈썹 25~28 헤어밴드 자리의 머리 29~31 넓은 수건만 덮는 자리 (밴드를 하면 live3d.c 가 그 칸 색만 바꾼다)
COL=[[196,138,130],[222,170,160],[238,202,192],[247,222,214],[252,237,231],[255,246,240],[248,208,196],[26,26,32],[36,36,42],[46,46,51],[64,64,64],[72,72,72],[84,84,83],[92,92,92],[108,108,108],
     [34,22,34],[214,204,214],[250,244,242],[74,42,32],[128,80,52],[200,146,92],[112,36,48],[254,254,250],[200,112,106],[40,40,46],[36,36,42],[51,51,55],[72,72,72],[92,92,92],[36,36,42],[60,60,61],[84,84,83]]; KIND=[1]*7+[2]*8+[0]*9+[2]*8
def rgb(i,skin,hair):      # 색 번호 → 색. 머리는 선수 머리색에 곱하고 밝은 단계는 흰빛을 조금 더한다 (live3d.c 와 같은 식)
    c=np.array(COL[i],float)
    return np.minimum(255,c*np.array(skin,float)/[252,237,231]) if KIND[i]==1 else np.minimum(255,c*np.array(hair,float)/64+max(0,COL[i][0]-64)*.45) if KIND[i]==2 else c
O=np.array([0,1.575,-.022]); GROW,PIV,CHIN=1.26,np.array([0,1.490,-.030]),1.466      # 작은 화면에서 얼굴이 읽히게 원본보다 키운다. 턱이 깃 바로 위에 오게
BA=[0,50,62,78,95,130,180]; BE=[[-61,-61,-57,-52,-47,-47,-47],[-61,-61,-57,-51,-46,-44,-44]]
AZ=[0,26,56,90,132,180]; EL=[-61,-46,-21,5,30,58]      # 격자: 방위와 높이. 턱 밑, 턱, 코, 눈, 머리선, 정수리 둘레
# 꼬리·묶음: 높이, 앞뒤, 옆 반폭, 앞뒤 반폭 (m, 자리는 원본 모델에서 재고 굵기는 작은 화면에서 읽히게 손으로)
TAIL={1:[(1.650,-.098,.016,.014),(1.672,-.150,.040,.024),(1.590,-.196,.044,.028),(1.500,-.200,.026,.018),(1.440,-.192,0,0)],2:[(1.650,-.078,.030,.026),(1.684,-.118,.056,.048),(1.716,-.152,.040,.034),(1.728,-.168,0,0)],
      3:[(1.652,-.100,.016,.014),(1.676,-.150,.040,.022),(1.560,-.186,.050,.030),(1.360,-.176,.056,.034),(1.180,-.205,.040,.028),(1.040,-.260,0,0)],4:[(1.500,-.112,.022,.018),(1.440,-.160,.034,.026),(1.375,-.168,.020,.017),(1.310,-.168,.032,.025),(1.245,-.165,.018,.015),(1.185,-.162,.026,.020),(1.110,-.160,0,0)],
      5:[(1.652,-.096,.014,.012),(1.655,-.128,.036,.020),(1.560,-.150,.036,.020),(1.480,-.150,0,0)],6:[(1.560,-.100,.016,.014),(1.545,-.140,.036,.022),(1.450,-.168,.040,.026),(1.350,-.165,.026,.018),(1.270,-.160,0,0)],7:[(1.650,-.060,.016,.014),(1.665,-.110,.036,.024),(1.570,-.150,.042,.028),(1.470,-.155,.026,.018),(1.400,-.150,0,0)]}
# 머리선: (방위, 높이)를 오른쪽에서 왼쪽으로. 이 선 아래가 피부다. 귀 뒤와 목덜미까지 이어진다
EAR_=[(88,8),(96,2),(99,-13),(104,-28),(112,-44),(117,-61)]
PART=[(0,30),(15,25),(33,18),(53,10),(70,7)]+EAR_; CURT=[(0,25),(18,21),(36,13),(52,4),(63,-7),(69,-18),(73,-5),(79,6)]+EAR_
BOB=[(0,7),(9,12),(18,6),(28,12),(37,6),(47,11),(56,4),(63,-8),(68,-24),(73,-61)]
CROP_=[(68,-3),(74,-16),(80,-14),(88,2),(96,-8),(104,-20),(112,-40),(117,-61)]      # 숏컷: 귀가 드러나고 구레나룻이 짧다
mir=lambda q:[(-a,e) for a,e in q[:0:-1]]+q
SWEPT=[(-57,1),(-48,-6),(-37,7),(-29,1),(-20,13),(-11,8),(-3,19),(6,15),(16,24),(32,23),(48,16)]; FULL=[(0,7),(9,12),(18,6),(28,12),(37,6),(47,11),(56,4)]; neg=lambda q:[(-a,e) for a,e in q[::-1]]; BOBS=[(63,-8),(68,-24),(73,-61)]
LINE_={0:mir(BOB),1:[(-a,e) for a,e in EAR_[::-1]]+[(-78,7),(-71,-2),(-66,-16),(-57,1),(-48,-6),(-37,7),(-29,1),(-20,13),(-11,8),(-3,19),(6,15),(16,24),(32,23),(48,16),(62,8),(74,7)]+EAR_,2:mir(CURT),3:mir(PART),4:mir(CURT),
       5:mir([(0,29),(10,24),(24,16),(40,8),(54,0)]+BOBS),6:neg(BOBS)+SWEPT+[(57,6)]+BOBS,7:mir([(0,27),(5,13),(9,26),(22,22),(36,16),(49,9),(58,-10),(65,-32),(70,-10),(79,6)]+EAR_),8:mir(FULL+[(66,-6),(76,4)]+EAR_),
       9:neg(CROP_)+SWEPT+[(60,8)]+CROP_,10:mir(FULL+[(62,-4)]+CROP_),11:mir(PART[:-1]+CROP_)}
# 머리 모양 열여덟 (blender/hair.py STYLES 순서) → (머리 그림, 묶은 다발). 그림은 앞머리와 묶은 높이가 같으면 함께 쓴다
STYLE=[(0,None),(1,1),(2,2),(3,3),(4,4),(5,None),(6,None),(3,2),(7,2),(8,1),(8,3),(1,3),(9,None),(10,None),(11,None),(5,5),(3,6),(8,7)]
NTEX=len(LINE_); FREE_={0,5,6,9,10,11}; LOW_=(0,5,6,15)      # 묶지 않은 머리 그림, 목덜미까지 내려오는 모양
# 가닥 사이의 어두운 골: 앞머리선에서 묶은 자리로 흐르게 손으로 그은 선
BACK=[[(34,30),(70,40),(120,44),(172,40)],[(84,16),(120,24),(172,28)]]      # 두 줄만: 더 그으면 작은 화면에서 점선으로 깨진다
SIDE=[[(104,-44),(104,20)],[(148,-46),(146,20)]]
DARK={0:[[(18,13),(20,36)],[(56,10),(60,36)]]+SIDE,1:BACK,2:BACK,3:BACK,5:[[(0,30),(0,62)]]+SIDE,6:SIDE,7:BACK,8:BACK,9:[[(120,-20),(118,24)]],10:[[(18,13),(20,36)],[(120,-20),(118,24)]],11:[[(120,-20),(118,24)]],4:[[(34,30),(70,40),(120,34),(172,6)],[(96,10),(135,0),(172,-18)]]}
def big(p): q=PIV+(np.asarray(p,float)-PIV)*GROW; q[1]+=CHIN-PIV[1]; return q
def ua(a): return float(np.interp(a,[-180,-60,60,180],[0,.18,.82,1.]))
def build(st,k,B):
    R=N[f'r{1 if st==17 else st}']; H,W=R.shape; hang=st in LOW_; tail=STYLE[st][1]; hb,tb=B['C_Head'],B['H3']; cols=[-a for a in AZ[:0:-1]]+AZ; out=[]; un=lambda v:v/max(1e-9,np.linalg.norm(v)); up=np.array([0,1.,0])
    def at(a,e):
        x,y=int(np.clip(ua(a)*W,0,W-1)),int(np.clip((90-e)/151*H,0,H-1)); m_=lambda x:float(np.median(R[max(0,y-2):y+3,max(0,x-3):x+4])); r=(m_(x)+m_(W-1-x))/2; b=float(np.interp(abs(a),BA,BE[not hang])); t,f=np.radians(a),np.radians(e if e>=0 else e*b/-61); return big(O+np.array([np.sin(t)*np.cos(f),np.sin(f),np.cos(t)*np.cos(f)])*r)
    V={(a,e):at(a,e) for a in cols for e in EL}; c=big(O)
    top=big(O+[0,float(np.median(R[int(.05*H):int(.09*H)])),0]); nr=lambda p:un((p-c)*[1,1,.9]); uv=lambda a,e:(ua(a)*.996+.002,min(.992,(90-e)/151))
    def tri(p,u,n,b=hb): out.append([(b,p[i],n[i],*u[i]) for i in range(3)])
    for a,b in zip(cols,cols[1:]):
        for e,f in zip(EL,EL[1:]):
            q=[(a,e),(b,e),(b,f),(a,f)]; lit=(e<5 and abs(a+b)/2<112 and not (hang and abs(a+b)/2>70)) or (e==5 and abs(a+b)/2<76)      # 얼굴에는 그늘을 지우지 않는다 (PC 판과 같다)
            for t in ((0,1,2),(0,2,3)): tri([V[q[i]] for i in t],[uv(*q[i]) for i in t],[up if lit else nr(V[q[i]]) for i in t])
        tri([V[(a,58)],V[(b,58)],top],[uv(a,58),uv(b,58),(ua((a+b)/2),.10)],[nr(V[(a,58)]),nr(V[(b,58)]),up])
        m=(a+b)/2; u=(.5,.985) if abs(m)<95 else (.02,.95); tri([V[(b,-61)],V[(a,-61)],big([0,1.500,-.030])],[u]*3,[up if abs(m)<95 else -up]*3)      # 턱과 뒷머리 밑을 막는다
    if tail:
        n0=len(out); rs=TAIL[tail]; C=[big((0,y,z)) for y,z,_,_ in rs]; G=[]; b=hb if tail==2 or tail==5 else tb; m=3 if tail==7 else 4
        for i,(_,_,rx,rz) in enumerate(rs): d=un(C[min(i+1,len(C)-1)]-C[max(i-1,0)]); f=np.cross([1.,0,0],d); G.append([C[i]+(np.array([1.,0,0])*np.cos(t)*rx+f*np.sin(t)*rz)*GROW for t in 2*np.pi*(np.arange(m)+.5)/m])
        for i in range(len(rs)-1):
            for j in range(m):
                q=[(i,j),(i+1,j),(i+1,(j+1)%m),(i,(j+1)%m)]
                for t in ((0,1,2),(0,2,3)):
                    v=[q[x] for x in t]; p=[G[x][y] for x,y in v]; n=np.cross(p[1]-p[0],p[2]-p[0])
                    if np.linalg.norm(n)<1e-9: continue
                    if n@(sum(p)/3-(C[i]+C[i+1])/2)<0: v=v[::-1]; p=p[::-1]
                    tri(p,[(.03+.09*(y%2),.16+.18*x/len(rs)) for x,y in v],[un(q_-C[x]+1e-6) for q_,(x,y) in zip(p,v)],b)
        if tail==7:      # 양갈래: 뒤로 뻗은 다발을 양옆으로 돌려 둘로
            t_=out[n0:]; del out[n0:]; o=np.array([0,0,-.030])
            for q in (-1,1): c_,s_=np.cos(q*1.05),np.sin(q*1.05); M=np.array([[c_,0,s_],[0,1,0],[-s_,0,c_]]); out+=[[(b,o+M@(p-o),M@n,u,v) for b,p,n,u,v in t] for t in t_]
    return out
# ── 눈·눈썹·입: 왼쪽 눈(화면에서 본)을 13번 칸부터 찍고 좌우로 뒤집어 쓴다. L 선 W 흰자 B 눈동자 b 밝은 눈동자 k 눈썹 o 흰자그늘 m 입속 t 이 r 입술
DOT={'L':15,'W':17,'B':18,'b':20,'k':24,'m':21,'t':22,'r':23,'o':16}
EYE={'open':(19,['LLL............','.LLLLLLLLLLL...','...ooBLLBoLLLL.','....ooBbbo.....']),'fierce':(18,['LL.............','.LLLLL.........','...LLLLLLLLL...','....oBLLBoLLLL.','.....oBbbo.....']),
     'wide':(18,['....LLLLLL.....','.LLLLLLLLLLLL..','..ooWBLLBWooL..','....oBLLBo.....','.....BbbB......']),'shut':(20,['....LLLLLL.....','.LLLL....LLLL..']),'soft':(20,['.LLLLLLLLLLL...','L..oBLLBo..LL..','....oBbbo......'])}
BROW={'calm':(16,['...kkkkk.......','........kkkkk..']),'angry':(15,['..kkkk.........','......kkkk.....','..........kkk..']),'up':(14,['....kkkkkkk....','..kk.......kk..']),'sad':(16,['.........kkkk..','...kkkkkk......'])}
MOUTH={'line':(27,['mmmmmm']),'shout':(25,['mmmmmm','tttttt','mmmmmm','.mrrm.','..mm..']),'grit':(26,['mmmmmm','tttttt','mmmmmm']),'oh':(26,['.mm.','mmmm','mmmm','.mm.']),'smile':(26,['mmmmmmmm','.mttttm.','..mmmm..']),'sad':(27,['.mmmm.','m....m'])}
FACES={'focus':('open','calm','line'),'shout':('fierce','angry','shout'),'grit':('fierce','angry','grit'),'oh':('wide','up','oh'),'smile':('shut','up','smile'),'sad':('soft','sad','sad')}
TIE={1:(180,44),2:(180,58),3:(180,46),4:(180,-34),7:(180,58),8:(180,46)}      # 머리카락이 모이는 자리
def paint(st,ex,k):
    """머리카락·피부 자리는 손으로 잡은 머리선(LINE_), 음영은 넓고 부드럽게 크게 그려 줄인다"""
    w,h=SIZE[k]; K=8; W_,H_=w*K,h*K; yy,xx=np.mgrid[0:H_,0:W_]; az=np.interp((xx+.5)/W_,[0,.18,.82,1.],[-180,-60,60,180]); el=90-(yy+.5)/H_*151; A=abs(az); X=lambda a,e:(ua(a)*W_,(90-e)/151*H_); L=LINE_[st]
    ss=lambda a,b,v:np.clip((v-a)/(b-a),0,1)**2*(3-2*np.clip((v-a)/(b-a),0,1)); g=lambda v,w_:np.exp(-(v/w_)**2)
    m=Image.new('L',(W_,H_),0); ImageDraw.Draw(m).polygon([X(*p) for p in L],fill=255); skin=np.asarray(m)>0
    top=np.interp(az,*zip(*[(a,e) for a,e in L if abs(a)<=82 and e>-30]))      # 이 방위의 머리선 높이
    s_=-2.4*ss(9,0,top-el)*(A<82)-1.3*ss(48,80,A)*(A<90)-.8*g(A-31,16)*g(el-3,5)-1.1*g(A-8,4)*g(el+12,9)+1.2*g(A,3.5)*g(el+12,9)-1.7*g(A,8)*g(el+25,2.6)-2.6*ss(-50,-58,el+.10*A)-.9*g(A,12)*g(el+44,3)+.8*g(A-34,14)*g(el+17,6)
    s_=np.where(A>=82,-.8-2.0*g(A-89,6)*g(el+8,8),s_); blush=(((A-39)/12)**2+((el+27)/6.5)**2<1)&(A<60)
    if st not in FREE_: ta,te=TIE[st]; fl=np.degrees(np.arctan2(el-te,(ta-A)*.75+4)); ph=(fl+4*np.sin(A*.05))/26.
    else: ph=(A+7*np.sin(el*.05))/27.
    str_=np.cos(2*np.pi*ph)*.75+np.cos(2*np.pi*ph*2.3+1)*.45; c0=45-7*np.cos(np.radians(A*1.5)); hs=str_*1.15+3.3*g(el-c0-5*np.cos(2*np.pi*A/47),6.5)*np.clip(.35+.9*np.cos(2*np.pi*(A-26)/43),0,1)*(A<150)-1.3*ss(22,-30,el)-.9*g(el-top,5)*(A<75)-.6*ss(70,88,el)
    if st in FREE_: hs-=1.6*ss(-30,-55,el)
    im=Image.new('L',(W_,H_),0); d=ImageDraw.Draw(im)
    for q in DARK[st]:
        for f in (1,-1): d.line([X(f*a,e) for a,e in q],fill=255,width=int(1.5*K),joint='curve')
    hs-=2.0*np.asarray(im.filter(ImageFilter.GaussianBlur(K*.35)))/255.
    def shrink(v,mk): v=np.where(mk,v,0).reshape(h,K,w,K).sum((1,3)); n=mk.reshape(h,K,w,K).sum((1,3)); return v/np.maximum(1,n),n
    sv,sn=shrink(s_,skin); hv,hn=shrink(hs,~skin); bn=(blush&skin).reshape(h,K,w,K).mean((1,3)); sk=sn>=K*K/2; a=np.where(sk,np.clip(np.round(4+sv),0,5),np.clip(np.round(10+hv),7,14)).astype(np.uint8); a[sk&(bn>.5)&(a>=3)]=6
    fw=np.cos(np.radians((np.arange(w)+.5-w/2)/w*360)); ey,ex_=np.mgrid[0:h,0:w]; lat=90-(ey+.5)/h*151; d=lat-(33+7*fw[None])      # 헤어밴드가 지나는 높이: 이마 위에서 뒤통수 아래로 조금 기운다
    hair_=(a>=7)&(a<=14); core=hair_&(abs(d)<4.8); wide=hair_&(abs(d)<9.5)&~core; a[core]=25+np.clip((a[core].astype(int)-7)//2,0,3); a[wide]=29+np.clip((a[wide].astype(int)-7)//3,0,2)
    def put(rows,x,y,flip):
        for i,q in enumerate(rows):
            for j,ch in enumerate(q):
                x_=w-1-(x+j) if flip else x+j
                if ch!='.' and sk[y+i,x_]: a[y+i,x_]=DOT[ch]
    e,b,m=FACES[ex]
    for f in (0,1): put(BROW[b][1],13,BROW[b][0],f); put(EYE[e][1],13,EYE[e][0],f)
    y,r=MOUTH[m]; put(r,32-len(r[0])//2,y,0); return a
