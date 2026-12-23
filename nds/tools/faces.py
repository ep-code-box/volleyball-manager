"""표정 그림: 모델의 눈 판(1536x1200)과 얼굴 그림(2048x2048)의 입 자리를 같은 색·같은 선으로 다시 그린다"""
import sys,numpy as np; from PIL import Image,ImageDraw
T=sys.argv[1]+'/'; S=2; E0=Image.open(T+'eye0.png').convert('RGBA'); F0=Image.open(T+'skin0.png').convert('RGBA')
SK=(252,237,231,255); LID=(30,22,34,255); BR=(54,38,50,255); W=(254,254,250,255)
def bez(p,n=60):
    t=np.linspace(0,1,n)[:,None]; p=[np.array(q,float) for q in p]
    return (1-t)**3*p[0]+3*(1-t)**2*t*p[1]+3*(1-t)*t*t*p[2]+t**3*p[3]
def stroke(d,p,wd,col):              # wd = (처음, 가운데, 끝) 굵기
    q=bez(p); t=np.linspace(0,1,len(q)); w=np.interp(t,(0,.55,1),wd)/2; g=np.gradient(q,axis=0); n=np.stack([-g[:,1],g[:,0]],1)/np.maximum(np.hypot(*g.T),1e-6)[:,None]
    P=np.concatenate([q+n*w[:,None],(q-n*w[:,None])[::-1]])*S; d.polygon([tuple(x) for x in P],fill=col)
    for k in (0,-1): r=w[k]*S; x,y=q[k]*S; d.ellipse((x-r,y-r,x+r,y+r),fill=col)
def eye(brow,bw,lid,lw,low=None,iris=None,crease=True):
    im=Image.new('RGBA',(1536*S,1200*S),SK[:3]+(0,)); d=ImageDraw.Draw(im); im.paste(SK,(0,0),E0.getchannel('A').point(lambda v:255 if v>127 else 0).resize(im.size))
    if low:
        m=Image.new('L',im.size,0); a=bez(lid)[:48]; b=bez([lid[0],*low,tuple(a[-1])]); poly=[tuple(x*S) for x in np.concatenate([a,b[::-1]])]; ImageDraw.Draw(m).polygon(poly,fill=255)
        q=Image.new('RGBA',im.size,W); e=ImageDraw.Draw(q); cx,cy,r=iris; el=lambda k,dx,dy,c,ky=1.12:e.ellipse([(cx+dx-r*k)*S,(cy+dy-r*k*ky)*S,(cx+dx+r*k)*S,(cy+dy+r*k*ky)*S],fill=c)
        el(1,0,0,(62,38,46,255)); el(.86,0,0,(150,104,74,255)); el(.65,0,r*.36,(190,138,92,255),.85); el(.38,0,-r*.06,(48,32,38,255),1.4); el(.17,-r*.3,-r*.4,W,1)
        im.paste(q,(0,0),m); sh=Image.new('L',im.size,0); e=ImageDraw.Draw(sh); up=bez(lid)[:48]; e.polygon([tuple(x*S) for x in np.concatenate([up,(up+[0,62])[::-1]])],fill=44); sh=Image.fromarray(np.minimum(np.asarray(sh),np.asarray(m))); im.paste((60,30,60,255),(0,0),sh); d=ImageDraw.Draw(im)
        stroke(d,[tuple(b[14]),tuple(b[24]),tuple(b[34]),tuple(b[44])],(3,12,3),(190,146,136,255))
    stroke(d,lid,lw,LID); stroke(d,brow,bw,BR); return im.resize((1536,1200),Image.LANCZOS)
def mouth(kind):
    im=F0.copy(); d0=ImageDraw.Draw(im); d0.rectangle((820,1530,1226,1640),fill=SK); im=im.resize((2048,2048)); L=Image.new('RGBA',(700*S,460*S),SK); d=ImageDraw.Draw(L); X=lambda P:[((x+350)*S,(y+130)*S) for x,y in P]; line=(84,36,44,255); red=(120,38,50,255); tongue=(222,118,118,255)
    def shape(P,teeth=0,tg=0):
        m=Image.new('L',L.size,0); ImageDraw.Draw(m).polygon(X(P),fill=255); q=Image.new('RGBA',L.size,red); e=ImageDraw.Draw(q); ys=[p[1] for p in P]; t,b=min(ys),max(ys)
        if tg: e.ellipse([*X([(-tg,b-(b-t)*.38)])[0],*X([(tg,b+60)])[0]],fill=tongue)
        if teeth: e.rectangle([*X([(-300,t-5)])[0],*X([(300,t+teeth)])[0]],fill=W)
        L.paste(q,(0,0),m); d.line(X([*P,P[0],P[1]]),fill=line,width=8*S,joint='curve')
    cur=lambda *p:[tuple(x) for x in bez(p,30)]
    if kind=='shout': shape(cur((-128,-6),(-70,-34),(70,-34),(128,-6))+cur((128,-6),(122,60),(104,128),(62,148))+cur((62,148),(30,156),(-30,156),(-62,148))+cur((-62,148),(-104,128),(-122,60),(-128,-6)),30,60)
    if kind=='grit':
        P=cur((-140,-4),(-60,-26),(60,-26),(140,-4))+cur((140,-4),(134,26),(100,50),(60,52))+cur((60,52),(20,54),(-20,54),(-60,52))+cur((-60,52),(-100,50),(-134,26),(-140,-4)); m=Image.new('L',L.size,0); ImageDraw.Draw(m).polygon(X(P),fill=255); L.paste(W,(0,0),m); d.line(X([(-128,16),(128,16)]),fill=line,width=6*S); d.line(X([*P,P[0],P[1]]),fill=line,width=9*S,joint='curve')
    if kind=='oh': shape(cur((-52,40),(-50,-22),(50,-22),(52,40))+cur((52,40),(48,104),(-48,104),(-52,40)),0,30)
    if kind=='smile': shape(cur((-158,-28),(-70,4),(70,4),(158,-28))+cur((158,-28),(128,56),(70,100),(0,102))+cur((0,102),(-70,100),(-128,56),(-158,-28)),32,58)
    if kind=='sad': stroke(d,[(222,160),(300,122),(400,122),(478,160)],(5,13,5),line); stroke(d,[(300,222),(330,232),(370,232),(400,222)],(4,14,4),(236,196,188,255))
    m=Image.new('L',(700,460),0); ImageDraw.Draw(m).rounded_rectangle((90,60,610,350),60,fill=255); im.paste(L.resize((700,460),Image.LANCZOS),(1024-350,1551-130),m); return im
LIDN=[(90,758),(420,650),(900,690),(1325,470)]; LOWN=[(330,1010),(760,990)]
V={'focus':(E0,F0),
 'shout':(eye([(88,590),(420,430),(820,270),(1190,250)],(34,74,12),[(90,770),(420,610),(900,650),(1325,450)],(22,72,8),LOWN,(545,810,185)),mouth('shout')),
 'grit':(eye([(88,640),(420,480),(820,330),(1190,300)],(34,74,12),[(90,800),(420,720),(900,740),(1325,540)],(22,76,8),[(330,960),(760,950)],(545,830,178)),mouth('grit')),
 'oh':(eye([(130,350),(420,190),(820,130),(1160,240)],(30,58,12),[(100,740),(380,430),(860,430),(1300,560)],(20,62,8),[(330,1060),(760,1050)],(560,755,168)),mouth('oh')),
 'smile':(eye([(130,400),(420,240),(820,200),(1160,320)],(30,58,12),[(110,860),(400,560),(860,540),(1270,800)],(24,74,20)),mouth('smile')),
 'sad':(eye([(100,330),(420,300),(820,360),(1170,480)],(34,62,12),[(90,740),(420,690),(900,700),(1300,690)],(20,66,8),[(330,990),(760,970)],(545,850,180)),mouth('sad'))}
for k,(e,f) in V.items(): e.save(T+f'e_{k}.png'); f.save(T+f'f_{k}.png')
o=Image.new('RGB',(6*400,800),(90,140,200))
for i,(e,f) in enumerate(V.values()): q=e.resize((400,312)); o.paste(q,(i*400,20),q); o.paste(f.crop((674,1300,1374,1900)).resize((400,343)).convert('RGB'),(i*400,400))
o.save(T+'faces.png')
