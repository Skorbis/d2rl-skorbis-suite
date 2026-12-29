import sys,os,glob,math
import numpy as np
from PIL import Image,ImageDraw,ImageFont,ImageFilter,ImageChops
W=sys.argv[1]; sys.path.insert(0,W+'/d3'); import glyph; from glyph import spr,rune_mask,RUNES
OUT=W+'/../../'
N=320   # medallions are drawn at 320 px and made smaller
C=dict(lo=(214,200,170),mid=(240,186,70),hi=(255,128,28), ame=(178,92,240),top=(255,206,60),sap=(80,140,255),eme=(50,215,90),rub=(240,50,60),dia=(235,240,250),sku=(205,196,176),
 red=(236,58,48),blue=(82,142,255),orange=(255,152,48),indigo=(142,112,255),teal=(60,205,200),yellow=(240,205,80),green=(110,205,60),silver=(215,220,228),uni=(214,176,96),set=(40,220,50))
def clean(m):   # drop dust: small blobs, and blobs that sit in the lowest part of the stone
    s=m.resize((m.width//4,m.height//4),Image.LANCZOS).point(lambda v:255 if v>110 else 0); a=np.asarray(s)>0; seen=np.zeros_like(a); keep=np.zeros_like(a); h,w=a.shape
    for y,x in zip(*np.nonzero(a)):
        if seen[y,x]: continue
        st=[(y,x)]; seen[y,x]=1; pts=[]
        while st:
            p=st.pop(); pts.append(p)
            for q in ((p[0]+1,p[1]),(p[0]-1,p[1]),(p[0],p[1]+1),(p[0],p[1]-1)):
                if 0<=q[0]<h and 0<=q[1]<w and a[q] and not seen[q]: seen[q]=1; st.append(q)
        ys=[p[0] for p in pts]
        if len(pts)>w*h*.0035 and min(ys)<h*.83:
            for p in pts: keep[p]=1
    k=Image.fromarray((keep*255).astype('uint8')).filter(ImageFilter.MaxFilter(3)).resize(m.size,Image.BILINEAR).point(lambda v:255 if v>90 else 0)
    m=ImageChops.multiply(m,k); return m.crop(m.getbbox())
def base(ring,glow=None):
    im=Image.new('RGBA',(N,N)); d=ImageDraw.Draw(im); c=N/2
    if glow:
        g=Image.new('L',(N,N)); ImageDraw.Draw(g).ellipse((22,22,N-22,N-22),fill=255); g=g.filter(ImageFilter.GaussianBlur(13)).point(lambda v:v*170//255); im.paste(glow+(255,),(0,0),g); im.putalpha(g); d=ImageDraw.Draw(im)
    d.ellipse((24,24,N-24,N-24),fill=(8,7,6,255)); d.ellipse((34,34,N-34,N-34),fill=ring+(255,)); d.ellipse((52,52,N-52,N-52),fill=(18,16,14,255)); return im
def fit(im,box):
    s=box/max(im.size) if not isinstance(box,tuple) else min(box[0]/im.width,box[1]/im.height); return im.resize((max(1,round(im.width*s)),max(1,round(im.height*s))),Image.LANCZOS)
def center(b,layer,dy=0): b.alpha_composite(layer,((N-layer.width)//2,(N-layer.height)//2+dy)); return b
def sign(mask,col,box,thick=5):
    m=fit(mask,box); o=Image.new('L',(m.width+20,m.height+20)); o.paste(m,(10,10)); o=o.filter(ImageFilter.MaxFilter(thick)); l=Image.new('RGBA',o.size); l.paste(col+(255,),(0,0),o); return l
def tint(p,col,box,crop=None,rot=0,keep=False,lift=1.0):
    im=spr(p); im=im.crop(im.getbbox())
    if crop: im=im.crop((0,0,im.width,int(im.height*crop))); im=im.crop(im.getbbox())
    if rot: im=im.rotate(rot,Image.BICUBIC,expand=True); im=im.crop(im.getbbox())
    im=fit(im,box); a=np.asarray(im).astype(float); L=a[...,:3].mean(2); al=a[...,3]; v=L[al>150]; lo,hi=np.percentile(v,8),np.percentile(v,93)
    t=((L-lo)/(hi-lo+1)).clip(0,1); f=(.38+.72*t)*lift
    if not keep: a[...,:3]=np.minimum(255,np.array(col)[None,None]*f[...,None]+np.maximum(0,f-1)[...,None]*255)
    return Image.fromarray(a.clip(0,255).astype('uint8'),'RGBA')
def star(col,R=88,q=.44,n=5):
    im=Image.new('RGBA',(N,N)); c=N/2; ImageDraw.Draw(im).polygon([(c+(R if i%2==0 else R*q)*math.sin(math.pi*i/n),c+4-(R if i%2==0 else R*q)*math.cos(math.pi*i/n)) for i in range(2*n)],fill=col+(255,)); return im
GOLD=(214,170,84)
def rune(r,gold=False):
    i=RUNES.index(r)+1; k='lo' if i<18 else 'mid' if i<26 else 'hi'; col=C[k]; return center(base(GOLD if gold else col,C['hi'] if k=='hi' else None),sign(clean(rune_mask(r)),col,(150,158)))
def item(p,c,box,gold=False,**k): return center(base(GOLD if gold else C[c]),tint(p,C[c],box,**k))
S_='shard/'; B='body_part/'; Q='quest/'
SETS=[('Items',[('Unique',lambda g:center(base(GOLD if g else C['uni']),star(C['uni']))),('Set',lambda g:center(base(GOLD if g else C['set']),star(C['set'],92,.36,4)))]),
('Gems',[(n,lambda g,p=p,c=c:item(p,c,(142,150),g)) for n,p,c in [('Amethyst','gem/perfect_amethyst','ame'),('Topaz','gem/perfect_topaz','top'),('Sapphire','gem/perfect_saphire','sap'),('Emerald','gem/perfect_emerald','eme'),('Ruby','gem/perfect_ruby','rub'),('Diamond','gem/perfect_diamond','dia'),('Skull','gem/perfect_skull','sku')]]),
('Keys',[(n,lambda g,c=c:item('key/mephisto_key',c,176,g,rot=-22,lift=1.15)) for n,c in [('Terror','red'),('Hate','blue'),('Destruction','orange')]]),
('Organs',[(n,lambda g,p=p,c=c:item(p,c,146,g,lift=1.1)) for n,p,c in [('Horn',B+'horn','red'),('Brain',B+'brain','blue'),('Eye',B+'eye','orange')]]),
('Shards',[(n,lambda g,p=p,c=c:item(p,c,(150,150),g,lift=1.1)) for n,p,c in [('Act 1',S_+'mote_of_anguish','indigo'),('Act 2',S_+'mote_of_pain','teal'),('Act 3',S_+'mote_of_hatred','yellow'),('Act 4',S_+'mote_of_terror','red'),('Act 5',S_+'mote_of_destruction','green')]]),
('Statues',[(n,lambda g,p=p,c=c:item(p,c,(150,164),g,crop=.62,lift=1.2)) for n,p,c in [('Act 1',S_+'talics_anguish','indigo'),('Act 2',S_+'korlics_pain','teal'),('Act 3',S_+'madawcs_ire','yellow'),('Act 4',S_+'bulkathos_nightmare','red'),('Act 5',S_+'worusks_end','green')]]),
('Essences',[(n,lambda g,p=p,c=c:item(Q+p,c,154,g,lift=1.15)) for n,p,c in [('Suffering','twisted_essence_of_suffering','blue'),('Hatred','charged_essense_of_hatred','yellow'),('Terror','burning_essence_of_terror','red'),('Destruction','festering_essence_of_destruction','green'),('Token','token_of_absolution','silver')]])]
ex=os.environ.get('SK_FONT','exocetblizzardot-medium.otf')
H=lambda s:ImageFont.truetype(ex,s); F=lambda s:ImageFont.truetype('C:/Windows/Fonts/segoeui.ttf',s); INK=(230,220,203); HD=(199,179,119)
def small(im,s): return im.resize((s,s),Image.LANCZOS)
def sheet():
    cell,ic=118,92; Wd=60+11*cell+20; rows=3*138+70; Hh=30+60+rows+4*190+20; S=Image.new('RGB',(Wd,Hh),(20,17,14)); d=ImageDraw.Draw(S)
    d.text((40,24),'Runes',font=H(34),fill=HD); y=80
    for i,r in enumerate(RUNES):
        x=40+i%11*cell; yy=y+i//11*138; m=small(rune(r),ic); S.paste(m,(x+13,yy),m); d.text((x+cell//2,yy+ic+2),r.capitalize(),font=F(21),fill=INK,anchor='mt')
    y+=3*138+14
    def group(k,x,y):
        n,L=SETS[k]; d.text((x,y),n,font=H(30),fill=HD)
        for i,(t,f) in enumerate(L): m=small(f(False),ic); S.paste(m,(x+i*cell,y+44),m); d.text((x+i*cell+ic//2,y+44+ic+2),t,font=F(20),fill=INK,anchor='mt')
    group(0,53,y); group(1,53+3*cell,y); y+=190; group(2,53,y); group(3,53+5*cell,y); y+=190; group(4,53,y); group(5,53+6*cell-20,y); y+=190; group(6,53,y)
    S=S.crop((0,0,Wd,y+190)); S.save(OUT+'drops-medallions-1-all-signs.png'); S.save(W+'/m1.png'); print(S.size)
R=os.environ.get('SK_MAPSHOTS','')+'/'; fs=sorted(glob.glob(R+'*.jpg'))
def get(n,t,g): return dict(SETS)[n] and [f for a,f in dict(SETS)[n] if a==t][0](g)
def maps():
    sm=Image.open(fs[4]).convert('RGB').crop((2110,40,2560,560)); bg=Image.open(fs[13]).convert('RGB').crop((930,300,1830,900))
    P=[(lambda g:rune('ber',g),165,195,42),(lambda g:rune('ist',g),90,330,36),(lambda g:rune('tal',g),385,395,36),(lambda g:get('Items','Unique',g),312,318,36),(lambda g:get('Items','Set',g),205,392,36),(lambda g:get('Gems','Ruby',g),335,200,36),(lambda g:get('Gems','Amethyst',g),130,262,36),(lambda g:get('Keys','Hate',g),262,432,36),(lambda g:get('Essences','Suffering',g),395,262,36),(lambda g:get('Shards','Act 5',g),255,150,36)]
    PB=[(330,170),(90,250),(760,420),(560,300),(330,470),(700,150),(150,430),(470,545),(820,270),(480,90)]
    k=1.6; w1=round(450*k); h1=round(520*k); S=Image.new('RGB',(w1*2+90,70+h1+30+600*w1//900+30),(20,17,14)); d=ImageDraw.Draw(S)
    for n,(g,t) in enumerate([(False,'1   Ring in the item colour'),(True,'2   Gold ring')]):
        x=30+n*(w1+30); d.text((x,20),t,font=H(32),fill=HD); a=sm.copy().convert('RGBA'); b=bg.copy().convert('RGBA')
        for (f,px,py,s),(bx,by) in zip(P,PB):
            m=f(g); q=small(m,s); a.alpha_composite(q,(px-s//2,py-s//2)); b.alpha_composite(q,(bx-s//2,by-s//2))
        S.paste(a.convert('RGB').resize((w1,h1),Image.LANCZOS),(x,70)); S.paste(b.convert('RGB').resize((w1,600*w1//900),Image.LANCZOS),(x,70+h1+30))
        a.convert('RGB').save(W+f'/real{n}.png')
    S.save(OUT+'drops-medallions-2-on-the-map.png'); S.save(W+'/m2.png'); print(S.size)
if __name__=="__main__": sheet(); maps()
