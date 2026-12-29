# Mockup 2: gold minions / uniques, orange skull = super unique, horned skull with red glow = boss.  python monster_dots2.py work
import os,sys
W=sys.argv[1]; sys.path.insert(0,W+'/d3')
import io,contextlib
from signs6 import *
from medal5 import on as _on, stone as _st
import glob,random
R=os.environ.get('SK_MAPSHOTS','')+'/'; fs=sorted(glob.glob(R+'*.jpg')); bg=Image.open(fs[4]).convert('RGB').crop((2110,40,2560,560))
PALE=(214,214,208); GOLD=(226,184,84); BLUE=(72,130,255); ORA=(255,138,30); BONE=(236,222,196); K_=8
def dot(col,r,edge=1.0,a=255):
    n=int((r+edge+2)*2)*K_; im=Image.new('RGBA',(n,n)); d=ImageDraw.Draw(im); c=n/2
    e=lambda q,f:d.ellipse((c-q*K_,c-q*K_,c+q*K_,c+q*K_),fill=f); e(r+edge,(0,0,0,185)); e(r,col+(a,)); return im.resize((n//K_,n//K_),Image.LANCZOS)
def skull_icon(col,size,horns=False,glow=None):
    p=Pen()
    if horns:
        for s in(-1,1): p.poly([(160+s*40,112),(160+s*78,104),(160+s*104,70),(160+s*106,30),(160+s*132,74),(160+s*122,122),(160+s*84,152),(160+s*48,150)])
    p.ell(160,138,66,62); p.poly([(102,150),(218,150),(206,196),(188,206),(188,232),(132,232),(132,206),(114,196)])
    if horns: p.poly([(134,226),(186,226),(160,262)])
    for s in(-1,1): p.poly([(160+s*12,150),(160+s*46,134),(160+s*48,162),(160+s*28,174)],0) if horns else p.ell(160+s*27,152,18,19,0)
    p.poly([(160,170),(149,194),(171,194)],0)
    for x in(148,160,172): p.line([(x,208),(x,232)],5)
    l=p.out(col); n=l.width; q=int(n*.18); o=Image.new('RGBA',(n+2*q,n+2*q)); o.paste(l,(q,q)); a=o.getchannel('A')
    b=Image.new('RGBA',o.size)
    if glow:
        for r,k in((46,1.5),(20,1.4)): g=a.filter(ImageFilter.MaxFilter(9)).filter(ImageFilter.GaussianBlur(r*n/640)).point(lambda v,k=k:min(255,int(v*k))); t=Image.new('RGBA',o.size,glow+(255,)); t.putalpha(g); b.alpha_composite(t)
    e=a
    for _ in range(3): e=e.filter(ImageFilter.MaxFilter(9))
    t=Image.new('RGBA',o.size,(12,6,4,255)); t.putalpha(e); b.alpha_composite(t); b.alpha_composite(o); s=size/(n*.62); return b.resize((round(b.width*s),)*2,Image.LANCZOS)
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),'../../../ui-bundle/tools'))   # the skull of the Monster HUD
from hudskull import hud_skull
SZ=dict(A=(1.7,2.2,5.2,5.6,17,25),B=(2.6,3.2,6.6,7.2,21,31))
def icons(k): z=SZ[k]; return [(dot(PALE,z[0],.8,235),'Normal'),(dot(GOLD,z[1]),'Minion'),(dot(BLUE,z[2]),'Champion'),(dot(GOLD,z[3]),'Unique'),(hud_skull(ORA,z[4]),'Super unique'),(skull_icon(BONE,z[5],True,(235,24,12)),'Boss')]
if __name__=='__main__':
    random.seed(7); G=lambda x,y,n,s:[(x+random.gauss(0,s),y+random.gauss(0,s*.7)) for _ in range(n)]
    norm=G(150,250,9,17)+G(330,190,7,14)+G(110,360,6,13); mins=G(305,395,5,13)+G(385,335,5,12)
    def draw(k,names):
        a=bg.convert('RGBA'); I=[m for m,_ in icons(k)]; put=lambda m,x,y:a.alpha_composite(m,(int(x-m.width/2),int(y-m.height/2)))
        for x,y in norm: put(I[0],x,y)
        for x,y in mins: put(I[1],x,y)
        for x,y in((148,232),(166,250),(140,262)): put(I[2],x,y)
        put(I[3],305,392); put(I[4],385,332); put(I[5],352,180)
        d=ImageDraw.Draw(a)
        if names:
            for x,y,t in((385,313,'Coldcrow'),(352,154,'Diablo')): d.text((x,y),t,font=H(17),fill=(255,190,110),anchor='mm',stroke_width=2,stroke_fill=(0,0,0))
        return a.convert('RGB')
    S=Image.new('RGB',(1530,1130),(20,17,14)); d=ImageDraw.Draw(S)
    for n,(k,t) in enumerate((('B','B  Default, with names'),('A','A  Small, without names'))):
        x0=30+n*750; d.text((x0,20),t,font=H(30),fill=HD); S.paste(draw(k,n==0).resize((720,832),Image.LANCZOS),(x0,70))
        for i,(m,tt) in enumerate(icons(k)): q=m.resize((m.width*3,m.height*3),Image.LANCZOS); X=x0+62+i*120; S.paste(q,(X-q.width//2,975-q.height//2),q); d.text((X,1040),tt,font=F(20),fill=INK,anchor='mt')
    S.save(OUT+'monster-dots-on-map-2.png')
