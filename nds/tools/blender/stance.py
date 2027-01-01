# 대기 자세 만들기: python3 nds/tools/blender/stance.py → poses/s_idle·s_idle2·s_idle3·s_wait·s_net·netwait (기준: docs/VOLLEYBALL_RESEARCH.md 5-4 — 아무도 완전히 멈추지 않는다. 한쪽 다리에 무게, 고개·어깨가 계속 움직인다. 후위는 발을 넓게 벌리고 잘게 옮긴다)
import json,math
from pathlib import Path
P=O=str(Path(__file__).resolve().parent/'poses')+'/'
S=lambda p,h=1,a=0: math.sin(math.tau*(h*p+a)); up=lambda p,h=1,a=0: max(0,S(p,h,a))
def write(name,T,f,N=24,base=None):
    j=json.load(open(P+(base or name)+'.json')); fr=T; n=round(2.25*N); j.update(track=True,clasp=False); j['from']=fr
    j['keys']=[dict(t=round(i*T/N,4),name=f'{name}{i}',lN=[0,0,90,5],lF=[0,0,90,5],**f((i/N)%1)) for i in range(n+1)]; json.dump(j,open(O+name+'.json','w'),ensure_ascii=False)
# 서 있기 1: 한쪽 다리에 기대고 한 손은 허리에. 고개로 코트를 훑고 숨을 쉰다
write('s_idle',3.6,lambda p:dict(pel=[-3+S(p)*1.5,10+S(p)*4],che=[4+S(p,2)*1.8,-6+S(p,1,.1)*7],head=[2+S(p,2,.2)*2.5,14*S(p,1,.3)],aN=[-42+S(p,2)*2,64+S(p,2)*2,40,34,0,18],aF=[6+S(p,1,.2)*7,22+S(p,1,.12)*12,13,2,0,6*S(p,2)],grip=[18],feet=[-.03,.12,.19,-.15],hip=[-.05+.012*S(p),.055+.02*S(p),.975+.006*S(p,2)],up=[0,.012*up(p,1,.4)],roll=[7+2*S(p),-6-2*S(p,1,.1)]))
# 서 있기 2: 정면에 집중하며 기다리기. 골반부터 살짝 숙이고 등은 자연스럽게 둥글게, 눈은 정면에 고정, 좌우로 은근히 무게만 옮긴다
# (사용자 "꼭 에바가 아니더라도 자연스럽게 정면을 집중하는 자세"). a = 팔을 늘어뜨림, b = 두 손을 허벅지에 얹음
W=lambda p,a=0: S(p,2,a)      # 3.6초에 두 번 오간다
def focus(arm,pel,che,head,hz,hx,sw,outs):
    return lambda p:dict(pel=[pel+W(p)*1.2,6+W(p,-.05)*3],che=[che+W(p,-.08)*1.6,-4-W(p,-.05)*3],head=[head-W(p,-.08)*1.4,-2],aN=[arm[0]+W(p,-.16)*sw,arm[1]+W(p,-.22)*sw*1.4,outs,arm[2],0,0],aF=[arm[0]+1+W(p,-.18)*sw,arm[1]+1+W(p,-.24)*sw*1.4,outs,arm[2],0,0],grip=[20],feet=[-.05,.22,.08,-.23],hip=[hx+.015*W(p),.045*W(p),hz-.004*abs(W(p))],up=[0,0],roll=[3*W(p),-2.5*W(p,-.05)])
write('s_idle2',3.6,focus((3,9,3),20,38,-6,.93,-.045,2.6,10),base='s_idle')
write('s_idle3',3.6,focus((8,-10,2),32,44,-10,.89,-.10,.3,24),base='s_idle')
# 후위 대기: 옆으로 넓고 낮게, 두 손은 무릎 앞에 벌리고, 발을 번갈아 떼며 좌우로 무게를 싣는다 (먼 발이 앞에 있으면 옆 카메라에서 앞뒤로 벌린 것처럼 보인다)
write('s_wait',1.5,lambda p:dict(pel=[42+S(p,2)*2,7*S(p)],che=[42+S(p,2,.1)*3,-6*S(p,1,.05)],head=[-10+S(p,2,.2)*2,5*S(p,1,.3)],aN=[14+S(p)*7,54+S(p,1,-.1)*9,34,-4,0,-8],aF=[16-S(p)*7,56-S(p,1,-.1)*9,34,-4,0,-8],grip=[20],feet=[.05-.02*S(p),.38,-.05+.02*S(p),-.38],hip=[-.15,.13*S(p),.715+.010*S(p,2,.25)],up=[.07*up(p,1,.5),.07*up(p,1,0)],roll=[5*S(p),-4*S(p)]))
# 네트 앞 대기: 무릎을 감아 두고 팔꿈치를 굽혀 늘어뜨린 채 발끝으로 자리를 고른다
write('s_net',1.8,lambda p:dict(pel=[17+S(p,2)*1.5,6+5*S(p)],che=[17+S(p,2,.1)*2.5,-6*S(p)],head=[-9+S(p,2,.2)*2,8*S(p,1,.3)],aN=[-22+S(p)*7,56+S(p,1,-.1)*9,24,2,0,-4],aF=[-20-S(p)*7,56-S(p,1,-.1)*9,24,2,0,-4],grip=[18],feet=[-.10,.20,.13,-.20],hip=[-.06,.055*S(p),.87+.02*S(p,2,.25)],up=[.045*up(p,1,.5),.045*up(p,1,0)],roll=[4*S(p),-3*S(p)]))
# 상대가 때리기 직전: 두 손을 얼굴 옆에 벽처럼 펴고 깊이 감았다 튕긴다
write('netwait',1.0,lambda p:dict(pel=[20+S(p)*3,2],che=[14+S(p,1,.1)*3,0],head=[-15+S(p)*2,0],aN=[42+S(p)*5,158+S(p,1,.1)*4,34,-10,0,-10],aF=[46+S(p)*5,160+S(p,1,.1)*4,34,-10,0,-10],grip=[4],feet=[-.07,.23,.09,-.23],hip=[-.09,.02*S(p),.79+.035*S(p,1,.25)],up=[.03*up(p,1,.25),.03*up(p,1,.25)],roll=[0,0]))
