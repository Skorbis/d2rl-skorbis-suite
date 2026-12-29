import sys
W=sys.argv[1]; sys.path.insert(0,W+'/d3')
from medal3 import *
ORG=(255,152,40)
def solid(p,col,box,crop=None,rot=0,bright=False,thr=16,rad=9,keepall=False):   # one colour: the full shape, with its lines cut out
    im=spr(p); im=im.crop(im.getbbox())
    if crop: im=im.crop((0,0,im.width,int(im.height*crop))); im=im.crop(im.getbbox())
    if rot: im=im.rotate(rot,Image.BICUBIC,expand=True); im=im.crop(im.getbbox())
    im=fit(im,box); a=np.asarray(im).astype(float); al=Image.fromarray(a[...,3].astype('uint8')).point(lambda v:255 if v>140 else 0)
    L=Image.fromarray(np.where(a[...,3]>60,a[...,:3].mean(2),a[...,:3][a[...,3]>140].mean()).clip(0,255).astype('uint8')); s=np.asarray(L.filter(ImageFilter.GaussianBlur(1.3))).astype(float); b=np.asarray(L.filter(ImageFilter.GaussianBlur(rad))).astype(float)
    c=(s-b if bright else b-s)>thr; inner=np.asarray(al.filter(ImageFilter.MinFilter(9)))>0
    M=np.where(c&inner,0,np.asarray(al)); M=Image.fromarray(M.astype('uint8')).filter(ImageFilter.GaussianBlur(1.5)).point(lambda v:255 if v>120 else 0)
    l=Image.new('RGBA',im.size); l.paste(col+(255,),(0,0),M); return l
def one(col,layer,dy=0): return center(fbase(col),layer,dy)
def r1(r): i=RUNES.index(r)+1; col=C['lo' if i<18 else 'mid' if i<26 else 'hi']; return one(col,sign(clean(rune_mask(r)),col,(150,158),7))
def g1(code,c,g): 
    if c=='sku': return one(C[c],solid(A[code],C[c],(118,128,128,138,146)[g],thr=13))
    return one(C[c],solid(A[code],C[c],(106,120,122,140,154)[g],bright=True,thr=14,rad=7))
def stone(col):   # a rune stone with one simple mark, for every rune
    im=spr('rune/ber_rune'); im=im.crop(im.getbbox()); al=fit(im,(140,132)).getchannel('A').point(lambda v:255 if v>200 else 0).filter(ImageFilter.MedianFilter(5)); w,h=al.size; d=ImageDraw.Draw(al); c=w/2
    d.line([(c,h*.24),(c,h*.80)],fill=0,width=13); d.line([(c,h*.50),(c-24,h*.30)],fill=0,width=12); d.line([(c,h*.50),(c+24,h*.30)],fill=0,width=12)
    l=Image.new('RGBA',al.size); l.paste(col+(255,),(0,0),al); return l
def ess(col,box=154): return flat(Q+'twisted_essence_of_suffering',col,box,cut=.22)
def draw(col,fill,lines=(),w=11,dots=()):   # clean shape: filled polygon(s) with open lines, 320 px canvas, drawn at double size
    M=Image.new('L',(N*2,N*2)); d=ImageDraw.Draw(M); z=lambda P:[(x*2,y*2) for x,y in P]
    for P in fill: d.polygon(z(P),fill=255)
    for L in lines: d.line(z(L),fill=0,width=w*2,joint='curve')
    for x,y,r in dots:   # four-point sparks
        d.polygon(z([(x,y-r),(x+r*.28,y-r*.28),(x+r,y),(x+r*.28,y+r*.28),(x,y+r),(x-r*.28,y+r*.28),(x-r,y),(x-r*.28,y-r*.28)]),fill=255)
    M=M.resize((N,N),Image.LANCZOS); l=Image.new('RGBA',(N,N)); l.paste(col+(255,),(0,0),M); l.putalpha(M); return l
c_=N/2
def ngon(n,r,o=0,cx=c_,cy=c_): return [(cx+r*math.sin(2*math.pi*i/n+o),cy-r*math.cos(2*math.pi*i/n+o)) for i in range(n)]
def gemshape(g,col):
    if g==0: return draw(col,[[(118,126),(160,112),(158,150),(136,206),(108,190)],[(176,118),(210,136),(204,188),(170,204),(166,160)]],[[(118,126),(134,160),(136,206)],[(210,136),(188,164),(170,204)]],9)
    if g==1: return draw(col,[[(130,106),(184,100),(216,142),(206,196),(158,220),(110,190),(104,140)]],[[(130,106),(150,146),(104,140)],[(150,146),(190,150),(216,142)],[(190,150),(158,220)],[(150,146),(158,220)]],9)
    if g==2: return draw(col,[[(112,94),(208,94),(222,108),(222,212),(208,226),(112,226),(98,212),(98,108)]],[[(130,126),(190,126),(190,194),(130,194),(130,126),(190,126)],[(130,126),(104,100)],[(190,126),(216,100)],[(190,194),(216,220)],[(130,194),(104,220)]],9)
    if g==3:
        o=ngon(40,74); i8=ngon(8,36,math.pi/8); o8=ngon(8,78,math.pi/8); m=ngon(8,78,0); L=[i8+i8[:2]]
        for k in range(8): L+= [[i8[k],o8[k]]]
        return draw(col,[o],L,9)
    P=[(160,78),(196,112),(222,160),(212,204),(160,246),(108,204),(98,160),(124,112)]
    return draw(col,[P],[[(160,78),(134,150),(160,246)],[(160,78),(186,150),(160,246)],[(98,160),(134,150),(186,150),(222,160)],[(124,112),(134,150)],[(196,112),(186,150)]],9)
def essence(col): return draw(col,[[(78,222),(112,196),(140,168),(160,150),(182,170),(208,196),(242,222),(200,234),(120,234)]],[[(118,214),(150,196),(166,178)],[(166,220),(196,206)]],8,[(160,108,26),(112,132,18),(212,126,20)])
def shard(i,col):
    P=[[(86,120),(140,84),(196,130),(236,222),(150,214),(100,170)],[(196,76),(208,214),(168,238),(116,226),(136,150)],[(104,110),(204,92),(234,140),(216,214),(140,228),(90,180)],[(164,74),(204,142),(200,214),(156,242),(116,200),(124,130)],[(92,84),(160,104),(232,214),(196,236),(132,190)]][i]
    cx=sum(x for x,y in P)/len(P); cy=sum(y for x,y in P)/len(P); st=ngon(5,38,.15*i,cx,cy)
    return draw(col,[P],[[st[0],st[2],st[4],st[1],st[3],st[0],st[2]]],8)
def set1(col=(40,222,54)):
    a=[]
    for i in range(6):
        t=math.radians(30+60*i); ux,uy=math.sin(t),-math.cos(t); q=lambda r,w:(c_+ux*r-uy*w,c_+uy*r+ux*w); a.append([q(6,-6),q(88,-23),q(88,23),q(6,6)])
    return draw(col,a)
def g1(code,c,g): return one(C[c],solid(A[code],C[c],(118,128,128,138,146)[g],thr=13)) if c=='sku' else one(C[c],gemshape(g,C[c]))
def ess(col,box=0): return essence(col)
def p1(k,c,box=(152,160)): return one(c,solid(A[k],c,box,thr=30,rad=14))
MAT=[('Keys',[(n,(lambda c=c:one(C[c],solid('key/mephisto_key',C[c],180,rot=-22,thr=22)))) for n,c in [('Terror','red'),('Hate','blue'),('Destruction','orange')]]),
('Organs',[('Horn',lambda:one(C['red'],solid(B+'horn',C['red'],148,thr=20))),('Brain',lambda:one(C['blue'],solid(B+'brain',C['blue'],148,thr=12))),('Eye',lambda:one(C['orange'],solid(B+'eye',C['orange'],146,thr=22,rad=14)))]),
('Shards',[('Act %d'%(i+1),(lambda i=i,c=c:one(C[c],shard(i,C[c])))) for i,(p,c) in enumerate([('mote_of_anguish','indigo'),('mote_of_pain','teal'),('mote_of_hatred','yellow'),('mote_of_terror','red'),('mote_of_destruction','green')])]),
('Statues',[('Act %d'%(i+1),(lambda p=p,c=c:one(C[c],solid(S_+p,C[c],(156,164),crop=.62,thr=15)))) for i,(p,c) in enumerate([('talics_anguish','indigo'),('korlics_pain','teal'),('madawcs_ire','yellow'),('bulkathos_nightmare','red'),('worusks_end','green')])]),
('Essences',[(n,(lambda c=c:one(C[c],ess(C[c])))) for n,c in [('Suffering','blue'),('Hatred','yellow'),('Terror','red'),('Destruction','green')]]+[('Token',lambda:one(C['silver'],solid(Q+'token_of_absolution',C['silver'],130,thr=60)))])]
EXTRA=[]
def sheet1():
    c=104; ic_=84; Wd=40+11*c+40+5*c+150+20; S=Image.new('RGB',(1890,1130),(20,17,14)); d=ImageDraw.Draw(S)
    def P(m,x,y,t=None,fs=18):
        q=small(m,ic_); S.paste(q,(x,y),q)
        if t: d.text((x+ic_//2,y+ic_+1),t,font=F(fs),fill=INK,anchor='mt')
    d.text((40,20),'Runes',font=H(30),fill=HD)
    for i,r in enumerate(RUNES): P(r1(r),40+i%11*c,62+i//11*116,r.capitalize())
    x0=1240; d.text((x0,20),'Gems',font=H(30),fill=HD)
    for r,(n,cs,cc) in enumerate(G):
        for g,k in enumerate(cs.split()): P(g1(k,cc,g),x0+100+g*c,62+r*92)
        d.text((x0,62+r*92+ic_//2),n,font=F(20),fill=INK,anchor='lm')
    y=430
    def row(items,x,y,n): 
        d.text((x,y),n,font=H(28),fill=HD)
        for i,(t,f) in enumerate(items): P(f(),x+i*c,y+38,t,17)
    row([('Unique',lambda:one(C['uni'],star(C['uni']))),('Set',lambda:one((40,222,54),set1()))],40,y,'Items'); row(MAT[0][1],40+2*c+50,y,'Keys'); row(MAT[1][1],40+5*c+100,y,'Organs'); row([('Any rune',lambda:one(ORG,stone(ORG))),('Material',lambda:one(ORG,ess(ORG)))],40+8*c+150,y,'Generic')
    y=610; row(MAT[2][1],40,y,'Shards'); row(MAT[3][1],40+5*c+90,y,'Statues')
    y=790; row(MAT[4][1],40,y,'Essences'); row([('Normal',lambda:p1('rvs',PUR)),('Full',lambda:p1('rvl',PUR)),('Stamina',lambda:p1('vps',(236,236,220))),('Antidote',lambda:p1('yps',(84,190,170))),('Thawing',lambda:p1('wms',(255,176,56)))],40+5*c+90,y,'Rejuvenation and others'); row([(t,(lambda k=k,q=q:p1(k,q))) for t,k,q in PO[4][1]],x0+100,y,'Scrolls and books')
    y=970
    for j,(n,L) in enumerate(PO[:2]): row([(t,(lambda k=k,q=q:p1(k,q))) for t,k,q in L],40+j*(5*c+90),y,n+' potions')
    for it,xx,yy,nn in EXTRA: row(it,xx,yy,nn)
    S.save(OUT+'drops-one-colour-all-signs.png'); S.save(W+'/n1.png')
IT2=[('Ber Rune',OR,lambda:r1('ber')),('Ist Rune',OR,lambda:r1('ist')),('Shael Rune',OR,lambda:r1('shael')),('Shako',UG,lambda:one(C['uni'],star(C['uni']))),('Tal Rasha\'s Lidless Eye',SG_,lambda:one((40,222,54),set1())),('Perfect Ruby',WH,lambda:g1('gpr','rub',4)),('Flawless Amethyst',WH,lambda:g1('gzv','ame',3)),('Key of Hate',OR,MAT[0][1][1][1]),('Super Healing Potion',WH,lambda:p1('hp5',RED)),('Scroll of Town Portal',WH,lambda:p1('tsc',(84,140,255)))]
def sizes():
    g=Image.open(fs[4]).convert('RGB').crop((240,820,820,1080)).resize((900,680),Image.LANCZOS).filter(ImageFilter.GaussianBlur(1.2)); g=Image.eval(g,lambda v:int(v*.8)).crop((0,0,560,640))
    S=Image.new('RGB',(30*4+560*3,70+640+30),(20,17,14)); d0=ImageDraw.Draw(S); f=H(25)
    for n,(t,s) in enumerate([('100 %',44),('130 %',57),('160 %',70)]):
        a=g.copy().convert('RGBA')
        for i,(nm,col,m) in enumerate(IT2):
            x,y=30+(i%2)*36,22+i*62; w=int(ImageDraw.Draw(a).textlength(nm,font=f)); iw=round(s*.80)+6; b=Image.new('RGBA',a.size); ImageDraw.Draw(b).rectangle((x,y+4,x+iw+w+18,y+40),fill=(0,0,0,170)); a=Image.alpha_composite(a,b); ImageDraw.Draw(a).text((x+9+iw,y+22),nm,font=f,fill=col,anchor='lm'); a.alpha_composite(small(m(),s),(x+4+round(s*.4)-s//2,y+22-s//2))
        x0=30+n*590; d0.text((x0,20),t,font=H(30),fill=HD); S.paste(a.convert('RGB'),(x0,70))
    S.save(OUT+'drops-ground-labels-sizes.png'); S.save(W+'/n2.png')
def gmap():
    sm=Image.open(fs[4]).convert('RGB').crop((2110,40,2560,560)); S=Image.new('RGB',(1530,1060),(20,17,14)); d=ImageDraw.Draw(S)
    gr=center(base(ORG,ORG),stone(ORG)); gm=center(base(ORG),ess(ORG)); U=center(base(C['uni']),star(C['uni'])); T=setm()
    a1=[(gr,165,195,40),(U,312,318,38),(T,205,392,38),(gr,385,280,40),(gm,262,140,38),(gm,395,390,38)]; a2=[(rune('ber'),165,195,42),(U,312,318,38),(T,205,392,38),(rune('ist'),385,280,38),(get('Keys','Hate',False),262,140,38),(get('Essences','Suffering',False),395,390,38)]
    for n,(t,L) in enumerate([('Generic (default)',a1),('Specific (option)',a2)]):
        a=sm.convert('RGBA'); x0=30+n*750; d.text((x0,20),t,font=H(30),fill=HD)
        for m,x,y,s in L: q=small(m,s); a.alpha_composite(q,(x-s//2,y-s//2))
        S.paste(a.convert('RGB').resize((720,832),Image.LANCZOS),(x0,70))
        for i,(m,tt) in enumerate([(L[0][0],'Rune'),(L[4][0],'Material'),(U,'Unique'),(T,'Set')] if n==0 else [(L[0][0],'Ber'),(L[3][0],'Ist'),(L[4][0],'Key'),(L[5][0],'Essence'),(U,'Unique'),(T,'Set')]): q=small(m,88); S.paste(q,(x0+i*116,925),q); d.text((x0+i*116+44,1015),tt,font=F(21),fill=INK,anchor='mt')
    S.save(OUT+'drops-map-generic.png'); S.save(W+'/n3.png')
if __name__=="__main__": sheet1(); sizes(); gmap()
