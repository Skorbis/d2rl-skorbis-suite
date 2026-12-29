"""The boss sign: the skull of our Monster HUD with ram horns painted by us in the look of that skull, red glow."""
import math
import numpy as np
from PIL import Image,ImageDraw,ImageFilter,ImageChops
from hudskull import hud_skull
N,K=256,3
BONE=(226,204,150)
def no_block(s):   # the skull without the black around it: everything dark that touches the outside goes
    a=np.asarray(s).astype(float); d=Image.fromarray((((a[...,:3].max(2)<58)|(a[...,3]<128))*255).astype('uint8')); f=Image.new('L',(d.width+2,d.height+2),255); f.paste(d,(1,1)); ImageDraw.floodfill(f,(0,0),100)
    o=f.crop((1,1,d.width+1,d.height+1)).point(lambda v:0 if v==100 else 255).filter(ImageFilter.MinFilter(9)).filter(ImageFilter.MaxFilter(15)).filter(ImageFilter.GaussianBlur(1.2)); s=s.copy(); s.putalpha(ImageChops.darker(o,s.getchannel('A'))); return s
def bez(P,t):
    while len(P)>1: P=[(a[0]+(b[0]-a[0])*t,a[1]+(b[1]-a[1])*t) for a,b in zip(P,P[1:])]
    return P[0]
def noise(n,cells,rng): return np.asarray(Image.fromarray(rng.random((cells,cells)).astype('float32'),'F').resize((n,n),Image.BICUBIC))
def horn(P,seed):   # P = middle line (x, y, half width). Uneven ribs, stains, scratches, hard light from above
    n=N*K; rng=np.random.default_rng(seed); yy,xx=np.mgrid[0:n,0:n].astype(np.float32)/K; best=np.full((n,n),9.,np.float32); side=np.zeros((n,n),np.float32); along=np.zeros((n,n),np.float32); s=0
    wx=xx+(noise(n,26,rng)-.5)*3.2; wy=yy+(noise(n,26,rng)-.5)*3.2   # nothing is quite straight
    for (x,y,w),(x2,y2,_) in zip(P,P[1:]):
        dx,dy=x2-x,y2-y; L=math.hypot(dx,dy) or 1; a=(wx-x)*dx/L+(wy-y)*dy/L; c=(-(wx-x)*dy+(wy-y)*dx)/L; r=np.hypot(wx-x,wy-y)/w; m=r<best
        best=np.where(m,r,best); side=np.where(m,((wx-x)*.35-(wy-y)*.94)/w,side); along=np.where(m,s+a-(1-np.clip(c/w,-1,1)**2)*w*.5,along); s+=L
    along=along+(noise(n,14,rng)-.5)*5
    ribs=[]; at=2.
    while at<s+20: ribs.append((at,rng.uniform(.45,1),rng.uniform(1.0,2.1))); at+=rng.uniform(6.5,13)
    light=.42+.62*side
    for p,deep,wide in ribs: light=light*(1-.80*deep*np.exp(-((along-p)/wide)**2))+.34*deep*np.exp(-((along-p-wide*2.1)/(wide*1.1))**2)*np.clip(.55+side,0,1.2)
    stain=.55*noise(n,18,rng)+.30*noise(n,46,rng)+.15*noise(n,110,rng); light=light*(.42+1.15*stain)
    scratch=np.abs(noise(n,34,rng)-.5); light=light*(1-.55*np.exp(-(scratch/.018)**2)*(noise(n,9,rng)>.52))
    light=light*np.clip(1.25-np.clip(best,0,1)**4,.2,1)*(1.0-.25*np.clip(along/s,0,1))
    t=np.clip(light,0,1.05)[...,None]; c=np.array(BONE,float); rgb=c*np.array((.93,.86,.80))*np.clip(t*1.02,0,1)+(255-c)*np.clip(t-.72,0,1)*1.3
    return Image.fromarray(np.dstack([rgb.clip(0,255),np.clip((1-best)*14+.5,0,1)*255]).astype('uint8'),'RGBA').filter(ImageFilter.GaussianBlur(.9))
def boss():
    n=N*K; im=Image.new('RGBA',(n,n))
    for s in(-1,1):   # two different horns, not a mirror
        q=lambda x,y:(128+s*(x-9),y+17)   # low on the sides of the head
        main=[(*bez([q(20,98),q(30,52),q(76,52),q(56,116)],i/40),13+4*math.sin(i/40*math.pi)) for i in range(41)]
        hook=[(*bez([q(56,116),q(62,142),q(92,144),q(92,94)],i/40),13*(1-i/40)**.75+.9) for i in range(41)]
        im.alpha_composite(horn(main+hook[1:],5 if s<0 else 23))
    s=no_block(hud_skull(BONE,600)); s=s.crop(s.getbbox()); f=122*K/s.height; s=s.resize((round(s.width*f),round(s.height*f)),Image.LANCZOS); at=((n-s.width)//2,84*K)
    sh=Image.new('L',(n,n)); sh.paste(s.getchannel('A'),at); sh=sh.filter(ImageFilter.GaussianBlur(5*K)).point(lambda v:min(215,int(v*1.1))); d=Image.new('RGBA',(n,n),(8,5,3,255)); d.putalpha(ImageChops.darker(sh,im.getchannel('A'))); im.alpha_composite(d); im.alpha_composite(s,at)   # the skull's shadow on the horns
    e=im.getchannel('A').resize((N,N),Image.LANCZOS)
    for _ in range(3): e=e.filter(ImageFilter.MaxFilter(3))
    b=Image.new('RGBA',(N,N))
    for r,kk in((16,1.6),(6,2.0)): t=Image.new('RGBA',(N,N),(255,30,12,255)); t.putalpha(e.filter(ImageFilter.GaussianBlur(r)).point(lambda v,kk=kk:min(255,int(v*kk)))); b.alpha_composite(t)
    t=Image.new('RGBA',(N,N),(10,7,5,255)); t.putalpha(e); b.alpha_composite(t); b.alpha_composite(im.resize((N,N),Image.LANCZOS)); return b
