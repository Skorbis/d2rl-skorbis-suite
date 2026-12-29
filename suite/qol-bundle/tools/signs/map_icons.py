"""Map icons drawn by us: chest, super chest, well, shrine, boss skull with ram horns.  python map_icons.py <out.png>"""
import math,sys
from PIL import Image,ImageDraw,ImageFilter,ImageChops
N,K=256,4
class Art:
    def __init__(s): s.im=Image.new('RGBA',(N*K,N*K)); s.d=ImageDraw.Draw(s.im)
    z=staticmethod(lambda P:[(x*K,y*K) for x,y in P])
    def poly(s,P,c): s.d.polygon(s.z(P),fill=c+(255,))
    def line(s,P,c,w): s.d.line(s.z(P),fill=c+(255,),width=round(w*K),joint='curve')
    def ell(s,x,y,rx,ry,c): s.d.ellipse(((x-rx)*K,(y-ry)*K,(x+rx)*K,(y+ry)*K),fill=c+(255,))
    def box(s,a,b,c_,d_,c,r=0): s.d.rounded_rectangle((a*K,b*K,c_*K,d_*K),r*K,fill=c+(255,))
    def shade(s,top,bot,y0=0,y1=N):   # light from above on everything drawn so far
        g=Image.new('L',(1,N*K)); [g.putpixel((0,y),int(255*max(0,min(1,(y/K-y0)/(y1-y0))))) for y in range(N*K)]; g=g.resize(s.im.size); a=s.im.getchannel('A')
        for c,m in((top,g.point(lambda v:255-v)),(bot,g)):
            o=Image.new('RGBA',s.im.size,c[:3]+(255,)); o.putalpha(ImageChops.multiply(m.point(lambda v:v*c[3]//255),a)); s.im.alpha_composite(o)
        s.d=ImageDraw.Draw(s.im)
    def out(s,edge=5,glow=None,r=10,k=1.6,fit=1.0,fill=False):
        if fit!=1:   # room for the glow
            q=s.im.resize((round(N*K*fit),)*2,Image.LANCZOS); s.im=Image.new('RGBA',s.im.size); s.im.alpha_composite(q,((N*K-q.width)//2,(N*K-q.height)//2))
        a=s.im.getchannel('A').resize((N,N),Image.LANCZOS); b=Image.new('RGBA',(N,N))
        e=a
        for _ in range(edge): e=e.filter(ImageFilter.MaxFilter(3))
        if fill:   # no glow or map in the holes
            h=e.point(lambda v:255 if v>100 else 0); ImageDraw.floodfill(h,(0,0),128); e=ImageChops.lighter(e,h.point(lambda v:255 if v==0 else 0).filter(ImageFilter.MaxFilter(3)))
        if glow:
            for rr,kk in((r*1.7,k*.8),(r*.7,k)): t=Image.new('RGBA',(N,N),glow+(255,)); t.putalpha(e.filter(ImageFilter.GaussianBlur(rr)).point(lambda v,kk=kk:min(255,int(v*kk)))); b.alpha_composite(t)
        t=Image.new('RGBA',(N,N),(10,7,5,255)); t.putalpha(e); b.alpha_composite(t); b.alpha_composite(s.im.resize((N,N),Image.LANCZOS)); return b
def chest(rich=False):
    A=Art(); wood=(116,84,62) if not rich else (92,38,34); dark=tuple(int(v*.62) for v in wood); band=(150,142,136) if not rich else (226,150,56); bd=tuple(int(v*.6) for v in band)
    A.poly([(48,104),(60,66),(196,66),(208,104)],wood); A.box(44,104,212,196,wood,4)                     # lid, body
    for x in(80,128,176): A.line([(x+(128-x)*.12,68),(x,102)],dark,3); A.line([(x,112),(x,194)],dark,3)
    A.poly([(56,72),(62,58),(194,58),(200,72)],band); A.box(38,98,218,114,band,3); A.box(40,188,216,202,band,3); A.line([(40,113),(216,113)],bd,3)
    for x in(38,202): A.box(x,100,x+16,202,band,3)
    if rich:
        for x in(74,166): A.box(x,60,x+16,200,band,2)
        for x,s in((40,-1),(216,1)): A.poly([(x,66),(x+s*16,46),(x+s*8,90)],band)
    A.box(112,92,144,136,band if not rich else (255,206,96),5); A.ell(128,110,6,6,(20,14,10)); A.poly([(125,112),(131,112),(134,128),(122,128)],(20,14,10))
    A.shade((255,236,205,58),(0,0,0,120),50,205); return A.out(5,(255,140,30) if rich else None,9,1.25)
def super_chest():   # dark red-brown, pale trims, golden light out of the gap below the lid
    A=Art(); wood=(66,30,30); deep=(42,18,20); mid=(98,56,50); trim=(196,168,160); gold=(246,176,30); hot=(255,226,120)
    A.poly([(52,112),(56,66),(68,56),(188,56),(200,66),(204,112)],wood); A.box(74,64,120,90,deep,3); A.box(136,64,182,90,deep,3)      # lid
    for x in(78,120,136,178): A.line([(x,60),(x,90)],trim,5)
    A.line([(66,92),(190,92)],trim,6); A.box(44,68,64,100,mid,4); A.box(192,68,212,100,mid,4)
    A.poly([(56,112),(200,112),(206,180),(50,180)],wood); A.box(78,126,104,172,deep,2); A.box(112,130,144,172,deep,2); A.box(152,126,178,172,deep,2)   # body
    for x in(62,194): A.line([(x,112),(x,176)],trim,6)
    for x in(76,108,148,180): A.line([(x,134),(x,172)],(158,128,126),5)
    A.line([(66,176),(190,176)],trim,6); A.poly([(38,172),(56,164),(56,182),(44,186)],trim); A.poly([(218,172),(200,164),(200,182),(212,186)],trim)
    A.box(46,182,210,208,mid,5); A.box(84,188,106,196,trim,2); A.box(112,187,144,197,trim,2); A.box(150,188,172,196,trim,2); A.line([(54,205),(202,205)],(130,84,70),3)
    A.shade((255,230,215,34),(0,0,0,84),50,215)
    A.poly([(54,96),(202,96),(198,126),(58,126)],(150,84,20)); A.box(50,100,206,118,gold,4); A.box(58,105,198,112,hot,3)              # the light
    A.box(110,92,146,136,(226,216,206),9); A.ell(128,126,21,16,(226,216,206)); A.ell(128,108,7,8,(110,52,16)); A.ell(128,126,7,6,(60,26,14))   # lock
    base=A.out(5); L=Art()
    for s in(-1,1):
        for a,q,w in((0,56,7),(-32,42,5),(32,42,5)):
            c,n=math.cos(math.radians(a)),math.sin(math.radians(a)); x0,y0=128+s*74,109+n*16; L.poly([(x0,y0-w),(x0+s*q*c,y0+q*n),(x0,y0+w)],gold)
    ray=L.im.resize((N,N),Image.LANCZOS); o=Image.new('RGBA',(N,N)); g=Image.new('RGBA',(N,N)); g.alpha_composite(ray); ImageDraw.Draw(g).rectangle((44,96,212,122),fill=gold+(255,))
    g=g.filter(ImageFilter.GaussianBlur(9)); o.alpha_composite(g); o.alpha_composite(ray); o.alpha_composite(base); return o
def well():
    A=Art(); st=(112,128,156); hi=(158,174,198); lo=(66,78,102)
    A.poly([(74,214),(92,120),(164,120),(182,214)],st)                                              # foot
    for s in(-1,1): A.poly([(128+s*46,128),(128+s*66,150),(128+s*92,208),(128+s*70,218),(128+s*52,176)],hi); A.poly([(128+s*22,130),(128+s*34,132),(128+s*42,216),(128+s*18,216)],lo)
    A.box(52,206,204,222,lo,4); A.ell(128,112,66,26,hi); A.ell(128,110,56,20,lo); A.shade((255,255,255,40),(0,0,0,110),80,225)
    A.ell(128,108,50,17,(236,178,24)); A.ell(128,104,40,12,(255,226,70)); A.ell(128,96,24,16,(255,240,130)); b=A.out(5)
    g=Image.new('RGBA',(N,N)); ImageDraw.Draw(g).ellipse((76,66,180,136),fill=(255,214,60,210)); o=Image.new('RGBA',(N,N)); o.alpha_composite(b); o.alpha_composite(g.filter(ImageFilter.GaussianBlur(16))); return o
def shrine():
    A=Art(); st=(128,118,126); hi=(172,160,164); lo=(78,70,80)
    A.box(66,212,190,230,lo,4); A.poly([(80,212),(96,190),(160,190),(176,212)],st); A.poly([(106,190),(116,118),(140,118),(150,190)],hi); A.line([(128,124),(128,188)],lo,6)
    A.poly([(84,118),(172,118),(152,98),(104,98)],st); A.box(78,112,178,122,hi,3)
    for s in(-1,1): A.poly([(128+s*38,112),(128+s*56,84),(128+s*48,70),(128+s*62,88),(128+s*52,116)],hi)
    A.shade((255,255,255,36),(0,0,0,120),70,232)
    A.poly([(128,30),(146,62),(150,84),(128,100),(106,84),(110,62)],(226,44,30)); A.poly([(128,48),(138,70),(138,84),(128,94),(118,84),(118,70)],(255,170,60)); b=A.out(5)
    g=Image.new('RGBA',(N,N)); ImageDraw.Draw(g).ellipse((92,26,164,108),fill=(255,60,30,190)); o=g.filter(ImageFilter.GaussianBlur(15)); o.alpha_composite(b); return o
def boss():
    A=Art(); bone=(196,180,138); lo=(120,102,70); horn=(74,58,48); hd=(40,30,25); hh=(118,96,78)
    for s in(-1,1):   # ram horns: out, down, and curled in
        P=[]; n=46
        for i in range(n+1):
            t=i/n; a=math.radians(-118+t*370); r=50*(1-t*.62); P.append((128+s*(70+math.cos(a)*r*1.02),92+math.sin(a)*r*1.05,21*(1-t)**.75+3))
        for x,y,w in P: A.ell(x,y,w,w,horn)
        for i in range(2,n-3,4):
            x,y,w=P[i]; x2,y2,_=P[i+1]; dx,dy=x2-x,y2-y; L=math.hypot(dx,dy) or 1; nx,ny=-dy/L,dx/L; A.line([(x+nx*w*.86,y+ny*w*.86),(x-nx*w*.86,y-ny*w*.86)],hd,3.4)
            A.ell(x-w*.25,y-w*.35,w*.26,w*.26,hh)
    A.ell(128,104,50,48,bone); A.poly([(80,112),(176,112),(170,152),(156,166),(152,204),(128,220),(104,204),(100,166),(86,152)],bone)
    A.poly([(100,166),(112,178),(114,206),(104,202)],lo); A.poly([(156,166),(144,178),(142,206),(152,202)],lo); A.line([(128,60),(124,84),(130,98)],lo,4); A.line([(100,84),(110,96)],lo,3); A.line([(158,82),(148,96)],lo,3)
    A.poly([(84,108),(124,126),(118,136),(86,122)],lo); A.poly([(172,108),(132,126),(138,136),(170,122)],lo)
    for s in(-1,1): A.poly([(128+s*10,130),(128+s*42,116),(128+s*44,138),(128+s*28,150),(128+s*12,146)],(24,8,6))
    A.poly([(128,146),(118,168),(138,168)],(24,8,6))
    for x in(112,120,128,136,144): A.line([(x,182),(x,200)],(30,16,10),3.2)
    A.line([(108,190),(148,190)],(30,16,10),3.4); A.shade((255,244,214,46),(0,0,0,96),56,222)
    for s in(-1,1): A.ell(128+s*27,134,8,6,(255,54,24)); A.ell(128+s*27,133,3.6,3,(255,214,120))
    return A.out(4,(255,28,10),11,1.7,.80,True)
ICONS=[('chest',lambda:chest()),('super_chest',super_chest),('well',well),('shrine',shrine),('boss',boss)]
if __name__=='__main__':
    S=Image.new('RGB',(1300,360),(44,36,30))
    for i,(n,f) in enumerate(ICONS): m=f(); S.paste(m,(i*256,0),m); q=m.resize((34,34) if n!='boss' else (46,46),Image.LANCZOS); S.paste(q,(i*256+108,285),q)
    S.save(sys.argv[1])
