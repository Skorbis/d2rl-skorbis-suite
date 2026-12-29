"""The looks of the map icons (chest, super chest, wells, shrines by type): painted, round signs, plain shapes. Drawn by us.
  SK_ELEMENTS = the game's folder data/hd/global/ui/panel/hireling (the shapes of the four resistances), read by gen_shrine_icons.py.
CELLS = (cell name, picture maker): ne_ the default, pa_ painted with stone basins, ro_ round, pl_ plain + chest, super, life, mana, water, s00 (a shrine of unknown type), sNN = Shrines.txt row."""
import os,sys,math
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),'..'))
import numpy as np
from PIL import Image,ImageDraw,ImageFilter,ImageChops
import map_icons2 as M
import gen_shrine_icons as G
from gen_shrine_icons import Shape,bez,drop as gdrop
G.load_elements(os.environ['SK_ELEMENTS'])
N=256; K=3
def noise(n,c,r): return np.asarray(Image.fromarray(r.random((c,c)).astype('float32'),'F').resize((n,n),Image.BICUBIC))
def edge(im,w=5):
    e=im.getchannel('A')
    for _ in range(w//2): e=e.filter(ImageFilter.MaxFilter(3))
    k=Image.new('RGBA',im.size,(8,5,3,255)); k.putalpha(e); k.alpha_composite(im); return k
def painted(im,seed,sat=.78,gl=None):   # worn metal, wood and stone: stains, scratches, light from above, like the boss skull
    r=np.random.default_rng(seed); a=np.asarray(im).astype(float); L=a[...,:3].max(2); h=np.asarray(Image.fromarray(L.astype('uint8')).filter(ImageFilter.GaussianBlur(3))).astype(float)
    gy=np.gradient(h,axis=0); gx=np.gradient(h,axis=1); lit=1-np.clip(gy*.05+gx*.025,-.45,.6)*1.0
    st=.5*noise(N,16,r)+.3*noise(N,44,r)+.2*noise(N,110,r); k=(.45+1.15*st)*lit; s=np.abs(noise(N,30,r)-.5); k*=1-.45*np.exp(-(s/.02)**2)*(noise(N,8,r)>.5)
    k*=(1.18-.5*np.linspace(0,1,N))[:,None]; g=L[...,None]; c=(a[...,:3]-g)*sat+g; bright=L>225; k=np.where(bright,np.maximum(k,.92),k)
    a[...,:3]=np.clip(c*k[...,None],0,255); return Image.fromarray(a.astype('uint8'),'RGBA').filter(ImageFilter.GaussianBlur(.7))
def glyph(kind,col):
    K=3; im=Image.new('L',(N*K,N*K)); d=ImageDraw.Draw(im); q=lambda *p:tuple(v*K for v in p); P=lambda pts,f=255:d.polygon([(x*K,y*K) for x,y in pts],fill=f)
    if kind in('chest','super'):
        d.pieslice(q(50,58,206,190),180,360,fill=255); d.rectangle(q(50,120,206,124),fill=255); d.rectangle(q(50,134,206,196),fill=255); d.rectangle(q(80,56,90,124),fill=0); d.rectangle(q(166,56,176,124),fill=0); d.rectangle(q(80,134,90,196),fill=0); d.rectangle(q(166,134,176,196),fill=0)
        d.rounded_rectangle(q(108,108,148,160),6*K,fill=0); d.rounded_rectangle(q(115,115,141,153),5*K,fill=255); d.ellipse(q(123,122,133,132),fill=0); d.rectangle(q(125,128,131,144),fill=0)
        if kind=='super':
            for i in range(-2,3): t=math.radians(-90+i*27); x,y=128+math.cos(t)*92,122+math.sin(t)*92; x2,y2=128+math.cos(t)*(118 if i%2==0 else 108),122+math.sin(t)*(118 if i%2==0 else 108); d.line((x*K,y*K,x2*K,y2*K),fill=255,width=9*K)
    if kind=='well':   # a bowl on a foot with a drop over it
        P([(128,34),(152,74),(156,92),(146,110),(128,116),(110,110),(100,92),(104,74)]); d.ellipse(q(52,120,204,150),fill=255); d.ellipse(q(68,127,188,143),fill=0); d.pieslice(q(52,84,204,190),0,180,fill=255); d.ellipse(q(68,122,188,143),fill=0); d.rectangle(q(114,184,142,204),fill=255); d.rounded_rectangle(q(84,202,172,218),5*K,fill=255)
    if kind=='shrine':   # an altar with a flame
        P([(128,30),(146,58),(160,84),(156,106),(128,122),(100,106),(96,84),(106,72),(114,82)]); P([(128,74),(140,94),(136,110),(128,114),(120,110),(116,94)],0); P([(76,132),(180,132),(168,152),(88,152)]); d.rectangle(q(102,158,154,196),fill=255); d.rounded_rectangle(q(80,202,176,220),4*K,fill=255)
    m=im.resize((N,N),Image.LANCZOS); o=Image.new('RGBA',(N,N),col+(255,)); o.putalpha(m); return o
def flat(kind,col): return edge(glyph(kind,col),13)
def medal(kind,col):
    K=3; o=Image.new('RGBA',(N*K,N*K)); d=ImageDraw.Draw(o); d.ellipse((10*K,10*K,246*K,246*K),fill=(8,6,5,255)); d.ellipse((16*K,16*K,240*K,240*K),fill=col+(255,)); d.ellipse((28*K,28*K,228*K,228*K),fill=(18,16,14,255)); o=o.resize((N,N),Image.LANCZOS)
    
    if kind: o.alpha_composite(glyph(kind,col).resize((166,166),Image.LANCZOS),(45,43))
    return o
I=dict(M.ICONS)
def canvas(): im=Image.new('L',(N*K,N*K)); return im,ImageDraw.Draw(im)
q=lambda *p:tuple(v*K for v in p)
def drop(d,x,y,s,f=255):   # tip at the top, y = middle of the round part
    r=s*.5; d.ellipse(q(x-r,y-r,x+r,y+r),fill=f); d.polygon([(px*K,py*K) for px,py in((x,y-s*1.25),(x+r*.45,y-s*.72),(x+r*.93,y-r*.36),(x-r*.93,y-r*.36),(x-r*.45,y-s*.72))],fill=f)
def lay(m,col): o=Image.new('RGBA',(N,N),col+(255,)); o.putalpha(m.resize((N,N),Image.LANCZOS)); return o
ST=(200,196,186)
def plain_basin(c):   # round stone basin, coloured water
    m,d=canvas(); d.ellipse(q(30,84,226,152),fill=255); d.rectangle(q(30,118,226,182),fill=255); d.ellipse(q(30,148,226,216),fill=255); d.ellipse(q(48,95,208,141),fill=0)
    d.arc(q(30,116,226,184),0,180,fill=0,width=5*K)
    for x,y0,y1 in((62,144,174),(106,153,184),(150,153,184),(194,144,174),(84,180,211),(128,184,216),(172,180,211)): d.line(q(x,y0,x,y1),fill=0,width=5*K)
    o=lay(m,ST); a,b=canvas(); b.ellipse(q(52,98,204,138),fill=255); o.alpha_composite(lay(a,c)); a,b=canvas(); drop(b,128,66,46); o.alpha_composite(lay(a,c)); return o
def basin(col,seed=11,stone=(104,104,112),dropped=False,gl=True):
    """A ring of worn stones seen from above, coloured water inside. Pixel work: every stone has its own tone, light from above left."""
    n=N*3; r=np.random.default_rng(seed); yy,xx=np.mgrid[0:n,0:n].astype(np.float32)/3
    xx=xx+(noise(n,30,r)-.5)*3; yy=yy+(noise(n,30,r)-.5)*3
    cx,cy=128,112 if not dropped else 122; RX,RY,H=104,40,62; rx,ry=80,27
    rgb=np.zeros((n,n,3),np.float32); al=np.zeros((n,n),np.float32); base=np.array(stone,np.float32)
    e=((xx-cx)/RX)**2+((yy-cy)/RY)**2; low=((xx-cx)/RX)**2+((yy-cy-H)/RY)**2; inn=((xx-cx)/rx)**2+((yy-cy-2)/ry)**2
    body=(np.abs(xx-cx)<=RX)&(yy>cy)&((low<=1)|(yy<cy+H)); top=(e<=1)&(inn>1); hole=inn<=1
    st=.5*noise(n,14,r)+.3*noise(n,40,r)+.2*noise(n,120,r)
    # front wall: three rows of stones that follow the curve
    u=np.arcsin(np.clip((xx-cx)/RX,-1,1)); v=yy-cy-np.sqrt(np.clip(1-((xx-cx)/RX)**2,0,1))*RY   # v = height below the rim
    row=np.floor(v/(H/3)).clip(0,2); fu=u/(math.pi)*9+row*.5+.13*row; iu=np.floor(fu); tone=np.random.default_rng(seed+1).uniform(.68,1.18,(4,40))[row.astype(int),(iu+16).astype(int).clip(0,39)]
    du=np.minimum(fu-iu,1-(fu-iu))*RX*math.pi/9*np.cos(u).clip(.25,1); fv=v/(H/3)-row; dv=np.minimum(fv,1-fv)*H/3; gap=np.minimum(du,dv); joint=np.clip((gap-1.2)/3.0,0,1)
    bev=np.where((fv<.3),1.22,np.where(fv>.75,.72,1.0)); side=.62+.55*np.cos(u+.55); k=tone*bev*side*(.5+1.0*st)*(.22+.78*joint)
    rgb[body]=(base*np.clip(k,0,1.5)[...,None])[body]; al[body]=1
    # rim: stones around the ring, lit from above
    an=np.arctan2((yy-cy)/RY,(xx-cx)/RX); fa=(an/(2*math.pi)+.5)*15; ia=np.floor(fa); t2=np.random.default_rng(seed+2).uniform(.95,1.45,40)[ia.astype(int).clip(0,39)]
    da=np.minimum(fa-ia,1-(fa-ia)); ja=np.clip((da-.03)/.07,0,1); edge_=np.clip((1-e)*9,0,1)*np.clip((inn-1)*7,0,1); k=t2*(.62+.8*st)*(.3+.7*ja)*(.55+.45*edge_)
    rgb[top]=(base*np.clip(k,0,1.75)[...,None])[top]; al[top]=1
    # inside: dark back wall, water below it
    wat=((xx-cx)/(rx-2))**2+((yy-cy-9)/(ry-4))**2; c=np.array(col,np.float32); rgb[hole]=(base*.26*(.5+st[...,None]))[hole]; al[hole]=1
    w=(wat<=1)&hole; wave=.72+.5*noise(n,12,r)-.25*np.clip((yy-cy)/ry,-1,1); wv=c*np.clip(wave,0,1.15)[...,None]; spark=np.clip((noise(n,24,r)-.70)*5,0,1)[...,None]*(1-np.clip(wat,0,1))[...,None]; wv=wv+(255-wv)*spark*.75
    ringw=np.exp(-((np.sqrt(wat)-.55)/.05)**2)[...,None]*.4; wv=wv+(255-wv)*ringw; rgb[w]=wv[w]
    im=Image.fromarray(np.dstack([rgb.clip(0,255),al*255]).astype('uint8'),'RGBA').resize((N,N),Image.LANCZOS)
    if dropped:
        a,d=canvas(); drop(d,128,76,52); m=np.asarray(a.resize((N,N),Image.LANCZOS)).astype(np.float32); Y,X=np.mgrid[0:N,0:N].astype(np.float32)
        sh=np.clip(1.12-.75*np.hypot((X-118)/46,(Y-64)/50),.38,1.1); hi=np.exp(-(((X-117)/6)**2+((Y-74)/10)**2)); o=c*sh[...,None]; o=o+(255-o)*hi[...,None]*.9; dr=Image.fromarray(np.dstack([o.clip(0,255),m]).astype('uint8'),'RGBA'); im.alpha_composite(dr)
    out=edge(im,9)
    if gl:   # the water shines
        g=Image.new('RGBA',(N,N)); ImageDraw.Draw(g).ellipse((44,cy-46,212,cy+34),fill=tuple(col)+(150,)); g=g.filter(ImageFilter.GaussianBlur(15)); g.alpha_composite(out); out=g
    return out
DARK=(112,112,120); Q=3
class Stone:
    """Pieces of worn stone put on top of each other: own tone, light from above left, stains, dark joints."""
    def __init__(s,seed): s.r=np.random.default_rng(seed); s.im=Image.new('RGBA',(N,N)); s.st=.5*noise(N*Q,14,s.r)+.3*noise(N*Q,44,s.r)+.2*noise(N*Q,120,s.r)
    def piece(s,draw,tone=1.,base=DARK,bev=5,joint=True):
        n=N*Q; m=Image.new('L',(n,n)); draw(ImageDraw.Draw(m)); M_=np.asarray(m).astype(np.float32)/255; b=np.asarray(m.filter(ImageFilter.GaussianBlur(bev*Q*.6))).astype(np.float32)/255
        gy=np.gradient(b,axis=0)*bev*Q; gx=np.gradient(b,axis=1)*bev*Q; k=tone*np.clip(1+gy*1.0+gx*.55,.35,1.75)*(.5+1.0*s.st); y=np.linspace(0,1,n)[:,None]; k=k*(1.12-.35*y)
        rgb=np.array(base,np.float32)*np.clip(k,0,1.9)[...,None]; p=Image.fromarray(np.dstack([rgb.clip(0,255),M_*255]).astype('uint8'),'RGBA').resize((N,N),Image.LANCZOS); s.im.alpha_composite(edge(p,3) if joint else p); return s
    def poly(s,P,*a,**k): return s.piece(lambda d:d.polygon([(x*Q,y*Q) for x,y in P],fill=255),*a,**k)
    def box(s,x0,y0,x1,y1,*a,r=3,**k): return s.piece(lambda d:d.rounded_rectangle((x0*Q,y0*Q,x1*Q,y1*Q),r*Q,fill=255),*a,**k)
    def ell(s,x,y,rx,ry,*a,**k): return s.piece(lambda d:d.ellipse(((x-rx)*Q,(y-ry)*Q,(x+rx)*Q,(y+ry)*Q),fill=255),*a,**k)
def shine(im,box,col,r=15,a=170): g=Image.new('RGBA',(N,N)); ImageDraw.Draw(g).ellipse(box,fill=tuple(col)+(a,)); g=g.filter(ImageFilter.GaussianBlur(r)); g.alpha_composite(im); return g
def light(mask,col,hot=.55):   # a shape of light: white in the middle, colour at the edge
    b=np.asarray(mask.filter(ImageFilter.GaussianBlur(9))).astype(np.float32)/255; t=np.clip((b-.55)/.45,0,1)[...,None]*hot; c=np.array(col,np.float32); o=c+(255-c)*t; return Image.fromarray(np.dstack([o.clip(0,255),np.asarray(mask)]).astype('uint8'),'RGBA')
def mask(draw): m=Image.new('L',(N*Q,N*Q)); draw(ImageDraw.Draw(m)); return m.resize((N,N),Image.LANCZOS)
def P_(P): return [(x*Q,y*Q) for x,y in P]
FL=[(128,18),(140,42),(158,58),(162,82),(150,102),(128,110),(106,102),(94,82),(100,62),(110,70),(114,46)]
def altar(c):   # fire in a stone bowl on a pillar
    s=Stone(4); s.poly([(70,236),(84,216),(172,216),(186,236)],.95).box(92,200,164,218,1.1).poly([(104,142),(152,142),(158,200),(98,200)],.9); s.box(90,132,166,146,1.15); s.poly([(62,98),(194,98),(176,122),(154,134),(102,134),(80,122)],1.05); s.ell(128,100,66,13,1.35); s.ell(128,101,52,8,.3)
    f=light(mask(lambda d:d.polygon(P_(FL),fill=255)).filter(ImageFilter.GaussianBlur(1.5)),c,.95); im=s.im; im.alpha_composite(f); return shine(edge(im,7),(66,6,190,120),c)
def heart(s,cx,cy,k,v=255):
    pts=[]
    for i in range(80): t=i/80*2*math.pi; pts.append((cx+k*16*math.sin(t)**3,cy-k*(13*math.cos(t)-5*math.cos(2*t)-2*math.cos(3*t)-math.cos(4*t))))
    return s.poly(pts,v)
def life(): return heart(Shape(),50,47,2.35)
def mana(): s=Shape(); gdrop(s,50,10,90,27); return s
def refill(): s=Shape(); heart(s,31,46,1.5); gdrop(s,71,18,80,18); return s
def portal():
    s=Shape(); s.disc(50,50,28,43); s.disc(50,50,20,35,v=0)
    pts=[]
    for i in range(90): t=i/89; a=t*4.2*math.pi; r=(1-t)*.98; pts.append((50+17*r*math.cos(a),50+31*r*math.sin(a)))
    s.line(pts,4.6); return s
def gem():
    s=Shape(); s.poly([(26,22),(74,22),(92,44),(50,90),(8,44)]); 
    for a,b in (((8,44),(92,44)),((30,44),(50,88)),((70,44),(50,88)),((26,22),(30,44)),((74,22),(70,44)),((30,44),(50,22)),((70,44),(50,22))): s.blade(a,b,2.6,0)
    return s
def fire():   # a ball of fire that throws flames
    s=Shape()
    for k in range(8):
        a=k*45; q=lambda x,y:G.rot([(x,y)],a)[0]; s.poly([q(41,30),q(44,16),q(53,5),q(53,15),q(59,22),q(59,30)])
    s.disc(50,50,25); s.disc(50,50,18,v=0); s.disc(50,50,13); return s
def monster():   # horned head
    s=Shape()
    for k in (-1,1): s.poly([(50+k*x,y) for x,y in bez((12,34),(26,32),(34,22),(30,4))+bez((30,4),(48,18),(48,42),(24,52))])
    s.poly([(24,38),(50,28),(76,38),(78,58),(68,74),(60,92),(50,96),(40,92),(32,74),(22,58)])
    for k in (-1,1): s.poly([(50+k*x,y) for x,y in ((5,60),(22,48),(21,58),(11,65))],0)
    s.poly([(38,78),(62,78),(58,88),(50,83),(42,88)],0); return s
def exploding():   # a flask that bursts
    s=Shape(); pts=[]
    for k in range(24): r=(47,30,40,28)[k%4]; a=math.radians(k*15); pts.append((50+r*math.sin(a),50-r*math.cos(a)))
    s.poly(pts); f=[(43,30),(57,30),(57,42),(68,54),(68,66),(60,74),(40,74),(32,66),(32,54),(43,42)]; s.poly([(50+(x-50)*1.18,52+(y-52)*1.14) for x,y in f],0); s.poly(f); return s
def poison():   # skull over a cloud
    s=Shape(); s.disc(50,34,26,25).poly([(36,50),(64,50),(62,66),(38,66)])
    for k in (-1,1): s.disc(50+k*10.5,36,7,7.5,v=0)
    s.poly([(50,45),(46,53),(54,53)],0)
    for x in (45,50,55): s.blade((x,57),(x,66),1.8,0)
    for x,y,r in ((22,80,13),(40,76,13),(60,77,14),(79,80,13),(50,86,12)): s.disc(x,y,r)
    s.blade((34,68.5),(66,68.5),3,0); return s
T=[(1,'Refilling',refill,None),(2,'Life',life,(238,56,48)),(3,'Mana',mana,(74,130,255)),(13,'Mana recharge',G.MANA[1],(74,130,255)),(6,'Armor',G.armor,(196,206,222)),(7,'Combat',G.combat,(255,120,44)),
 (12,'Skill',G.skill,(255,206,84)),(15,'Experience',G.experience,(255,206,84)),(14,'Stamina',G.stamina,(236,214,110)),
 (8,'Resist fire',G.element('f'),(244,84,50)),(9,'Resist cold',G.element('i'),(140,196,255)),(10,'Resist lightning',G.element('l'),(255,232,90)),(11,'Resist poison',G.element('p'),(96,214,84)),
 (17,'Portal',portal,(84,160,255)),(18,'Gem',gem,(196,110,255)),(20,'Monster',monster,(214,60,60)),(19,'Fire',fire,(255,130,36)),(21,'Exploding',exploding,(255,150,40)),(22,'Poison',poison,(110,210,80))]
def symbol(sh,col,z,two=None):
    m=sh().im.resize((z,z),Image.LANCZOS); a=np.asarray(m).astype(np.float32)/255; b=np.asarray(m.filter(ImageFilter.GaussianBlur(z*.02))).astype(np.float32)/255; gy=np.gradient(b,axis=0)*z*.05; gx=np.gradient(b,axis=1)*z*.05
    r=np.random.default_rng(5); st=.6*noise(z,10,r)+.4*noise(z,30,r); k=np.clip(1+gy+gx*.6,.45,1.7)*(.72+.45*st)*(1.15-.35*np.linspace(0,1,z)[:,None]); c=np.zeros((z,z,3),np.float32)+np.array(col,np.float32)
    if two: c[:,z//2+2:]=np.array(two,np.float32)
    o=c*np.clip(k,0,1)[...,None]; o=o+(255-o)*np.clip(k-1,0,.6)[...,None]; return Image.fromarray(np.dstack([o.clip(0,255),a*255]).astype('uint8'),'RGBA')
# ---- second look: a slim pillar with a pale symbol (st_), and the default (ne_): dark, heavy outline, hard small lights, tight glow ----
def two(c): return ((238,56,48),(74,130,255)) if c is None else (c,None)
PALE=(255,246,186)
def pillar(base=(108,104,112)):   # slim carved pillar on a stepped star foot
    s=Stone(41); P=lambda *a,**k:s.poly(*a,base=base,**k)
    P([(128,250),(66,236),(48,216),(84,206),(172,206),(208,216),(190,236)],tone=.8); P([(128,240),(84,226),(74,208),(98,200),(158,200),(182,208),(172,226)],tone=1.15)
    P([(104,206),(100,188),(110,178),(146,178),(156,188),(152,206)],tone=.95); P([(112,182),(116,150),(140,150),(144,182)],tone=.8); P([(102,156),(108,146),(148,146),(154,156),(148,164),(108,164)],tone=1.25)
    for k in(-1,1): P([(128+k*x,y) for x,y in((3,150),(16,150),(26,140),(28,124),(18,134),(3,138))],tone=1.2 if k<0 else .9)
    return s.im
def d3way(sh,c,z=132):
    c1,c2=two(c); im=edge(pillar(),9); s=Image.new('RGBA',(N,N)); s.alpha_composite(symbol(sh,PALE,z),((N-z)//2,2)); s=edge(s,13)
    g=Image.new('RGBA',(N,N)); e=ImageDraw.Draw(g); 
    if c2: e.ellipse((44,6,128,130),fill=c1+(235,)); e.ellipse((128,6,212,130),fill=c2+(235,))
    else: e.ellipse((52,2,204,136),fill=c1+(240,))
    g=g.filter(ImageFilter.GaussianBlur(17)); g.alpha_composite(im); g.alpha_composite(s); return g
STEEL,WOOD,DWOOD,TRIM,ROCK,BLUEST=(124,132,142),(112,72,42),(74,34,32),(190,164,152),(118,112,118),(104,116,146)
class Art2(Stone):
    """Pieces of steel, wood or rock. grain: 'h' / 'v' = planks; steel gets a hard light on its upper edge."""
    def __init__(s,seed):
        super().__init__(seed); r=s.r; n=N*Q; g=lambda a,b:np.asarray(Image.fromarray(r.random((a,b)).astype('float32'),'F').resize((n,n),Image.BICUBIC)); s.gh=.6*g(70,7)+.4*g(150,14); s.gv=.6*g(7,70)+.4*g(14,150)
    def put(s,draw,base,tone=1.,grain=None,bev=5,out=3,shine_=0.):
        n=N*Q; m=Image.new('L',(n,n)); draw(ImageDraw.Draw(m)); a=np.asarray(m).astype(np.float32)/255; b=np.asarray(m.filter(ImageFilter.GaussianBlur(bev*Q*.55))).astype(np.float32)/255
        gy=np.gradient(b,axis=0)*bev*Q; gx=np.gradient(b,axis=1)*bev*Q; tex=(.35+1.3*(s.gh if grain=='h' else s.gv)) if grain else (.55+.9*s.st); lit=np.clip(1+gy*1.15+gx*.6,.3,1.9); y=np.linspace(0,1,n)[:,None]
        k=tone*lit*tex*(1.15-.4*y); c=np.array(base,np.float32)*np.clip(k,0,2)[...,None]; h=np.clip((gy-.28)*2.2,0,1)[...,None]*shine_; c=c+(255-c)*h
        p=Image.fromarray(np.dstack([c.clip(0,255),a*255]).astype('uint8'),'RGBA').resize((N,N),Image.LANCZOS); s.im.alpha_composite(edge(p,out) if out else p); return s
    def B(s,x0,y0,x1,y1,base,tone=1.,r=2,**k): return s.put(lambda d:d.rounded_rectangle((x0*Q,y0*Q,x1*Q,y1*Q),r*Q,fill=255),base,tone,**k)
    def Y(s,P,base,tone=1.,**k): return s.put(lambda d:d.polygon([(x*Q,y*Q) for x,y in P],fill=255),base,tone,**k)
    def E(s,x,y,rx,ry,base,tone=1.,**k): return s.put(lambda d:d.ellipse(((x-rx)*Q,(y-ry)*Q,(x+rx)*Q,(y+ry)*Q),fill=255),base,tone,**k)
PAD=30
def pad(im): o=Image.new(im.mode,(N+2*PAD,)*2); o.paste(im,(PAD,PAD)); return o
def small(im): return im.resize((N,N),Image.LANCZOS)
def inner(im,k=.94):   # room for the dark edge
    q=im.resize((round(N*k),)*2,Image.LANCZOS); o=Image.new('RGBA',(N,N)); o.alpha_composite(q,((N-q.width)//2,(N-q.height)//2)); return o
def tight(im,mask_im,col,r=11,a=1.5):   # glow that follows the shape, on a bigger canvas
    im,mask_im=pad(im),pad(mask_im)
    e=mask_im.filter(ImageFilter.MaxFilter(15)).filter(ImageFilter.GaussianBlur(r)).point(lambda v:min(235,int(v*a))); g=Image.new('RGBA',im.size,tuple(col)+(255,)); g.putalpha(e); g.alpha_composite(im); return g
def n_well(c):
    A=Art2(14); R=BLUEST; A.Y([(80,96),(176,96),(196,214),(128,238),(60,214)],(20,20,30),out=0)                # dark inside
    X=lambda k,P:[(128+k*x,y) for x,y in P]
    for k,t in((-1,1.15),(1,.8)):
        A.Y(X(k,[(20,92),(44,92),(60,150),(70,196),(44,226),(30,170)]),R,t*.72,bev=7)                                   # inner legs
        A.Y(X(k,[(44,78),(60,84),(76,132),(98,172),(122,196),(112,216),(84,206),(62,168),(46,120)]),R,t*1.1,bev=8,shine_=.25)   # outer legs with roots
        A.Y(X(k,[(98,172),(122,196),(112,216),(96,210)]),R,t*.8,out=1)
    A.Y([(30,206),(60,196),(96,212),(128,222),(160,212),(196,196),(226,206),(186,232),(128,250),(70,232)],R,.95,bev=7,shine_=.2)
    A.Y([(104,150),(128,128),(152,150),(146,164),(128,150),(110,164)],R,.85,out=2); A.Y([(108,190),(128,174),(148,190),(142,200),(128,190),(114,200)],R,.7,out=2)
    A.Y([(64,58),(192,58),(186,96),(166,112),(90,112),(70,96)],ROCK,1.0,bev=9,shine_=.2); A.E(128,58,66,25,ROCK,1.35,bev=6,shine_=.3)
    im=edge(A.im,9); w=mask(lambda d:d.ellipse(P_([(74,38)])[0]+P_([(182,78)])[0],fill=255)); l=light(w,c,.42); r=np.random.default_rng(3); q=np.asarray(l).astype(np.float32); yy,xx=np.mgrid[0:N,0:N]; z=.78+.5*noise(N,14,r); q[...,:3]=np.clip(q[...,:3]*z[...,None],0,255); l=Image.fromarray(q.astype('uint8'),'RGBA')
    im.alpha_composite(l); hi=mask(lambda d:(d.ellipse(P_([(94,46)])[0]+P_([(124,57)])[0],fill=210),d.ellipse(P_([(140,56)])[0]+P_([(156,63)])[0],fill=150))).filter(ImageFilter.GaussianBlur(2)); im.alpha_composite(Image.merge('RGBA',[Image.new('L',(N,N),255)]*3+[hi]))
    lower=mask(lambda d:d.polygon(P_([(70,84),(186,84),(180,116),(76,116)]),fill=110)).filter(ImageFilter.GaussianBlur(9)); t=Image.new('RGBA',(N,N),tuple(c)+(255,)); t.putalpha(ImageChops.darker(lower,im.getchannel('A'))); im.alpha_composite(t)
    top=mask(lambda d:d.ellipse(P_([(72,22)])[0]+P_([(184,78)])[0],fill=255)); return small(tight(im,top,c,14,1.0))
def n_pillar(c):   # tall and slim, carved, flared foot; its tips catch the light of the symbol
    A=Art2(23); R=ROCK; X=lambda k,P:[(128+k*x,y) for x,y in P]
    A.Y([(128,254),(74,244),(54,222),(84,208),(172,208),(202,222),(182,244)],R,.7,bev=6)
    for k,t in((-1,1.2),(1,.85)): A.Y(X(k,[(2,250),(2,210),(24,200),(34,214),(62,222),(40,236)]),R,t,bev=6,out=2,shine_=.2); A.Y(X(k,[(20,206),(34,200),(74,222),(58,234)]),R,t*1.1,bev=5,out=2)
    A.Y([(106,212),(110,182),(146,182),(150,212),(128,222)],R,1.0,bev=7,shine_=.2); A.Y([(100,190),(106,176),(150,176),(156,190),(148,198),(108,198)],R,1.25,bev=5,shine_=.35)
    A.Y([(112,180),(114,150),(142,150),(144,180)],R,.8,bev=6); A.Y([(104,164),(110,152),(146,152),(152,164),(145,172),(111,172)],R,1.2,bev=5,shine_=.35)
    A.B(116,126,140,154,(62,34,36),1.1,r=2,bev=5)
    for k,t in((-1,1.2),(1,.9)): A.Y(X(k,[(8,152),(22,148),(20,130),(26,114),(16,122),(9,134)]),R,t,bev=4,out=2,shine_=.4)
    im=edge(inner(A.im),9); tip=mask(lambda d:[d.ellipse(P_([(128+k*21-9,108)])[0]+P_([(128+k*21+9,130)])[0],fill=190) for k in(-1,1)]).filter(ImageFilter.GaussianBlur(4)); t=Image.new('RGBA',(N,N),tuple(c)+(255,)); t.putalpha(ImageChops.darker(tip,im.getchannel('A'))); im.alpha_composite(t); return im
def n_shrine(sh,c,z=112):
    c1,c2=two(c); m=Image.new('L',(N,N)); m.paste(sh().im.resize((z,z),Image.LANCZOS),((N-z)//2,10)); a=np.asarray(m).astype(np.float32); yy,xx=np.mgrid[0:N,0:N].astype(np.float32)   # bright, a little darker to the lower left
    t=np.clip((xx-128)/z*.9+(66-yy)/z*.5+.5,0,1)[...,None]; o=np.array((255,240,92),np.float32)*(1-t)+np.array((255,255,236),np.float32)*t; s=Image.fromarray(np.dstack([o.clip(0,255),a]).astype('uint8'),'RGBA'); s=edge(s,15)
    im=n_pillar(c1); fat=m.filter(ImageFilter.MaxFilter(15)); none=Image.new('RGBA',(N,N))
    if c2: h=fat.copy(); h.paste(0,(128,0,N,N)); g=tight(none,h,c1,13,1.35); h=fat.copy(); h.paste(0,(0,0,128,N)); g.alpha_composite(tight(none,h,c2,13,1.35))
    else: g=tight(none,fat,c1,13,1.35)
    g.alpha_composite(pad(im)); g.alpha_composite(pad(s)); return small(g)
GOLDM,BRASS,SUN=(206,150,48),(176,128,62),(255,190,50)
def rays(y,x0=84,k_=1.0):
    m=Image.new('L',(N*Q,N*Q)); d=ImageDraw.Draw(m)
    for k in(-1,1):
        for a,l,w in((0,42,10),(-27,35,8),(27,33,8),(-52,26,6),(52,22,5)): c,n=math.cos(math.radians(a)),math.sin(math.radians(a)); x=128+k*x0; d.polygon(P_([(x+k*n*w,y-c*w),(x+k*l*k_*c,y+l*k_*n),(x-k*n*w,y+c*w)]),fill=255)
    return m.resize((N,N),Image.LANCZOS)
def lit(body,lock,y,x0,sup):
    if not sup: o=body; o.alpha_composite(lock); return o
    r=rays(y,x0); o=Image.new('RGBA',(N,N)); o.alpha_composite(edge(light(r,SUN,.5),5)); o.alpha_composite(body); o.alpha_composite(lock); return small(tight(o,ImageChops.lighter(r,mask(lambda d:d.rectangle(P_([(50,y-14)])[0]+P_([(206,y+14)])[0],fill=255))),(255,150,30),10,1.35))
def fit(im,k,dy=0): q=im.resize((round(N*k),)*2,Image.LANCZOS); o=Image.new('RGBA',(N,N)); o.alpha_composite(q,((N-q.width)//2,(N-q.height)//2+dy)); return o
def bar(im,x0,x1,y0,y1): im.alpha_composite(light(mask(lambda d:d.rectangle(P_([(x0,y0)])[0]+P_([(x1,y1)])[0],fill=255)),SUN,1.0))
def square(wood,metal,sup=False,tone=1.):   # straight chest with corner posts
    A=Art2(3); st=dict(shine_=.75); gap=10 if sup else 0; A.B(24,34,232,222,(26,20,17),out=0,r=6); g='h'
    for y0,y1,t in((40,60,1.15),(62,80,.95),(82,98,.7)): A.B(44,y0,212,y1,wood,t*tone,grain=g,out=1)
    for y0,y1,t in((144,160,.95),(162,180,.8),(182,196,.62)): A.B(48,y0,208,y1,wood,t*tone,grain=g,out=1)
    for x in(22,206): A.B(x,28,x+28,110-gap/2,metal,1.05,r=4,**st)
    if sup: bar(A.im,30,226,106,124)
    A.B(18,98-gap,238,122-gap,metal,1.1,r=4,**st)
    if sup: bar(A.im,26,230,113,127)
    for x in(22,206): A.B(x,128,x+28,214,metal,.95,r=4,**st)
    if sup: A.B(18,127,238,141,metal,.95,r=3,**st)
    A.B(18,194,238,224,metal,1.0,r=4,**st); y=141 if sup else 122
    A.Y([(48,y),(76,y),(48,y+32)],metal,.9,**st); A.Y([(208,y),(180,y),(208,y+32)],metal,.9,**st)
    for x,y in((36,44),(220,44),(36,209),(220,209),(80,209),(176,209)): A.E(x,y,5,5,metal,1.35,out=1,bev=3,shine_=.9)
    L=Art2(9); L.Y([(98,84),(158,84),(162,132),(146,166),(128,176),(110,166),(94,132)],metal,1.25,bev=7,**st); L.Y([(110,96),(146,96),(149,130),(138,154),(128,160),(118,154),(107,130)],metal,.62,out=1); L.E(128,120,9,10,(12,9,8),out=0); L.B(124,122,132,146,(12,9,8),out=0,r=1)
    k=.86; return lit(edge(fit(A.im,k),9),fit(edge(L.im,4),k),119 if not sup else 118,88,sup)
def round_lid(wood,metal,sup=False,tone=1.):   # chest with a round lid
    A=Art2(8); st=dict(shine_=.7); X=lambda k,v:128+k*v
    A.Y([(44,116),(48,78),(66,52),(92,42),(164,42),(190,52),(208,78),(212,116)],wood,1.25*tone,grain='v'); A.Y([(40,120),(216,120),(220,212),(36,212)],wood,tone,grain='v')
    for x,w in((78,15),(163,15)): A.Y([(x-4,112),(x,48),(x+w,46),(x+w,112)],metal,1.0,**st); A.B(x-2,132,x+w,206,metal,.78,**st)
    for k in(-1,1): A.Y([(X(k,88),116),(X(k,84),80),(X(k,64),52),(X(k,76),46),(X(k,100),74),(X(k,106),116)],metal,1.05 if k<0 else .85,**st); A.Y([(X(k,76),132),(X(k,94),132),(X(k,98),210),(X(k,78),210)],metal,.85 if k<0 else .7,**st)
    A.B(28,204,228,232,metal if not sup else wood,.9 if not sup else 1.35,r=5,shine_=.4)
    for x in(48,96,140,186): A.B(x,210,x+22,222,metal,1.0,out=1,**st)
    if sup: bar(A.im,34,222,111,132)
    else: A.B(26,108,230,134,metal,1.05,r=4,**st)
    L=Art2(9); c=metal if not sup else (232,214,186); L.Y([(106,94),(150,94),(154,126),(144,156),(128,164),(112,156),(102,126)],c,1.2,bev=7,shine_=.6); L.E(128,116,8,9,(14,10,9),out=0); L.Y([(125,118),(131,118),(135,146),(121,146)],(14,10,9),out=0)
    k=.84; return lit(edge(fit(A.im,k),9),fit(edge(L.im,5),k),122,88,sup)
RW=(104,40,34)
SI,GO,RED,BLU,PUR=(200,196,186),(255,196,54),(235,52,44),(74,130,255),(176,92,255)
def round_symbol(sh,c): return ring_sign(symbol_flat(sh,c,150),c or (200,90,170))
def symbol_flat(sh,c,z):
    m=sh().im.resize((z,z),Image.LANCZOS); o=Image.new('RGBA',(z,z),(c or (238,56,48))+(255,))
    if c is None: o.paste((74,130,255,255),(z//2+2,0,z,z))
    o.putalpha(m); im=Image.new('RGBA',(N,N)); im.alpha_composite(o,((N-z)//2,)*2); return im
def ring_sign(g,c): o=medal(None,c); o.alpha_composite(g); return o
CELLS=[('pa_chest',lambda:edge(painted(I['chest'](),3),3)),('pa_super',lambda:edge(painted(I['super_chest'](),4),3)),('ro_chest',lambda:medal('chest',SI)),('ro_super',lambda:medal('super',GO)),
    ('pl_chest',lambda:flat('chest',SI)),('pl_super',lambda:flat('super',GO))]
CELLS+=[('ne_chest',lambda:square(WOOD,STEEL)),('ne_super',lambda:square(RW,GOLDM,True)),('ne_chest2',lambda:round_lid(WOOD,STEEL)),('ne_super2',lambda:round_lid(RW,GOLDM,True))]
for n,c in(('life',RED),('mana',BLU),('water',PUR)): CELLS+=[('pa_'+n,lambda c=c:basin(c)),('ro_'+n,lambda c=c:medal('well',c)),('pl_'+n,lambda c=c:edge(plain_basin(c),13)),('ne_'+n,lambda c=c:n_well(c))]
def orb(): return Shape().disc(50,50,32)
CELLS+=[('ne_s00',lambda:n_shrine(orb,(255,206,84))),('pa_s00',lambda:d3way(orb,(255,206,84))),('ro_s00',lambda:medal('shrine',(255,206,84))),('pl_s00',lambda:flat('shrine',(255,206,84)))]
for n,_,sh,c in T:
    if n in(2,3): continue   # the Health and Mana Shrine are the red and the blue well
    CELLS+=[('ne_s%02d'%n,lambda sh=sh,c=c:n_shrine(sh,c)),('pa_s%02d'%n,lambda sh=sh,c=c:d3way(sh,c)),('ro_s%02d'%n,lambda sh=sh,c=c:round_symbol(sh,c)),('pl_s%02d'%n,lambda sh=sh,c=c:edge(symbol_flat(sh,c,216),13))]
if __name__=='__main__':   # sheet: python map_looks.py <out.png>
    S=Image.new('RGB',(12*100,-(-len(CELLS)//12)*100),(40,38,34))
    for i,(n,f) in enumerate(CELLS): m=f().resize((96,96),Image.LANCZOS); S.paste(m,(i%12*100+2,i//12*100+2),m)
    S.save(sys.argv[1]); print(len(CELLS))
