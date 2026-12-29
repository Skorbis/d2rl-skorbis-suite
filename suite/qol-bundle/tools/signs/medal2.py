import sys,json,math,colorsys
W=sys.argv[1]; sys.path.insert(0,W+'/d3')
from medal import *
A=json.load(open(W+'/assets.json')); ST=json.load(open(W+'/stone.json'))
def rgb(h,s,v): return tuple(round(c*255) for c in colorsys.hsv_to_rgb(h/360,min(1,s),min(1,v)))
def setsign(col=(40,222,54)):
    n=N*2; im=Image.new('RGBA',(n,n)); d=ImageDraw.Draw(im); c=n/2; lite=tuple(min(255,int(v+(255-v)*.38)) for v in col); dark=tuple(int(v*.72) for v in col)
    for i in range(6):
        a=math.radians(30+60*i); ux,uy=math.sin(a),-math.cos(a); px,py=-uy,ux
        q=lambda r,w:(c+ux*r+px*w,c+uy*r+py*w)
        d.polygon([q(20,-13),q(176,-46),q(176,46),q(20,13)],fill=col); d.polygon([q(20,-13),q(176,-46),q(176,0),q(20,0)],fill=lite if i in(0,4,5) else dark if i in (2,) else col)
    d.ellipse((c-30,c-30,c+30,c+30),fill=col); return im.resize((N,N),Image.LANCZOS)
def setm(): return center(base((40,222,54)),setsign())
# signs of the lower runes have their own colour on the chart; from Mal on the sign is only the dark stone, so it takes the ring's colour
SG=dict(el=(112,176,84),eld=(240,200,98),tir=(84,130,232),nef=(128,92,246),eth=(84,134,232),ith=(150,96,246),tal=(104,168,84),ral=(214,92,66),ort=(238,232,82),thul=(120,168,214),amn=(214,146,100),sol=(232,216,116),shael=(238,104,228),dol=(224,78,126),hel=(104,214,214),io=(240,104,70),lum=(84,118,246),ko=(84,226,124),fal=(232,72,72),lem=(248,182,76),pul=(204,96,214),um=(248,206,96))
def chart(r):
    h,s,v=ST[r]; 
    if r=='zod': ring=(250,250,255)
    else: ring=rgb(h,(s*1.75 if s>.12 else s*1.2),.80 if r in SG else .97)
    i=RUNES.index(r)+1; return center(base(ring,ring if i>=26 else None),sign(clean(rune_mask(r)),SG.get(r,ring),(150,158)))
G=[('Amethyst','gcv gfv gsv gzv gpv','ame'),('Topaz','gcy gfy gsy gly gpy','top'),('Sapphire','gcb gfb gsb glb gpb','sap'),('Emerald','gcg gfg gsg glg gpg','eme'),('Ruby','gcr gfr gsr glr gpr','rub'),('Diamond','gcw gfw gsw glw gpw','dia'),('Skull','skc skf sku skl skz','sku')]
def gem(code,c,g):   # the better the gem, the brighter the ring; perfect ones glow
    col=C[c]; k=(.50,.62,.75,.9,1)[g]; bx=(112,122,122,140,150)[g]
    return center(base(tuple(int(v*k) for v in col),col if g==4 else None),tint(A[code],col,bx,lift=1.12))
RED,BLU,PUR=(232,48,44),(76,120,255),(196,84,240)
def pot(code,ring,box=(150,156)): return center(base(ring),tint(A[code],ring,box,keep=True))
PO=[('Healing',[(str(i),'hp%d'%i,RED) for i in range(1,6)]),('Mana',[(str(i),'mp%d'%i,BLU) for i in range(1,6)]),('Rejuvenation',[('Normal','rvs',PUR),('Full','rvl',PUR)]),('Other potions',[('Stamina','vps',(236,236,220)),('Antidote','yps',(84,190,170)),('Thawing','wms',(255,176,56))]),('Scrolls and books',[('Town Portal','tsc',(84,140,255)),('Identify','isc',(236,70,60)),('TP book','tbk',(84,140,255)),('ID book','ibk',(236,70,60)),('Key','key',(214,176,96))])]
ic,cell=92,122
def put(S,d,m,x,y,t,fs=20):
    m=small(m,ic); S.paste(m,(x,y),m); d.text((x+ic//2,y+ic+2),t,font=F(fs),fill=INK,anchor='mt')
def s3():
    S=Image.new('RGB',(1390,1010),(20,17,14)); d=ImageDraw.Draw(S)
    d.text((40,22),'Gems',font=H(34),fill=HD)
    for g,t in enumerate(['Chipped','Flawed','Normal','Flawless','Perfect']): d.text((200+g*cell+ic//2,40),t,font=F(20),fill=INK,anchor='mt')
    for r,(n,cs,c) in enumerate(G):
        y=74+r*102; d.text((40,y+ic//2),n,font=F(24),fill=INK,anchor='lm')
        for g,k in enumerate(cs.split()): m=small(gem(k,c,g),ic); S.paste(m,(200+g*cell,y),m)
    x0=860; d.text((x0,22),'Set item',font=H(34),fill=HD); m=setm().resize((150,150),Image.LANCZOS); S.paste(m,(x0-6,64),m)
    d.text((x0+230,22),'Unique',font=H(34),fill=HD); m=center(base(C['uni']),star(C['uni'])).resize((150,150),Image.LANCZOS); S.paste(m,(x0+224,64),m)
    y=240
    for n,L in PO[2:]:
        d.text((x0,y),n,font=H(28),fill=HD)
        for i,(t,k,c) in enumerate(L): put(S,d,pot(k,c),x0+i*100-4,y+38,t,18)
        y+=186
    y=812
    for j,(n,L) in enumerate(PO[:2]):
        x=40+j*660; d.text((x,y),n+' potions',font=H(28),fill=HD)
        for i,(t,k,c) in enumerate(L): put(S,d,pot(k,c),x+i*118,y+42,t)
    S.save(OUT+'drops-medallions-3-gems-potions-scrolls-sets.png'); S.save(W+'/m3.png'); print(S.size)
def s4():
    S=Image.new('RGB',(1378,960),(20,17,14)); d=ImageDraw.Draw(S)
    for k,(t,f) in enumerate([('Runes in three steps',rune),('Runes in the colours of the chart',chart)]):
        y0=24+k*468; d.text((40,y0),t,font=H(32),fill=HD)
        for i,r in enumerate(RUNES): put(S,d,f(r),40+i%11*118+13,y0+50+i//11*136,r.capitalize(),21)
    S.save(OUT+'drops-medallions-4-rune-colours.png'); S.save(W+'/m4.png'); print(S.size)
def s5():
    sm=Image.open(fs[4]).convert('RGB').crop((2110,40,2560,560)); k=1.6; w,h=720,832
    S=Image.new('RGB',(w*2+90,h+100),(20,17,14)); d=ImageDraw.Draw(S)
    rs=[('ber',165,195,42),('ist',90,330,36),('tal',385,395,36),('zod',395,330,42),('vex',130,262,42)]
    ot=[(lambda:center(base(C['uni']),star(C['uni'])),312,318),(setm,205,392),(lambda:gem('gpr','rub',4),335,200),(lambda:gem('gcb','sap',0),255,150),(lambda:pot('rvl',PUR),262,432),(lambda:pot('tsc',(84,140,255)),395,255),(lambda:pot('hp5',RED),150,440),(lambda:get('Keys','Terror',False),330,420)]
    for n,(t,f) in enumerate([('Runes in three steps',rune),('Runes in chart colours',chart)]):
        a=sm.copy().convert('RGBA'); d.text((30+n*(w+30),20),t,font=H(30),fill=HD)
        for r,x,y,s in rs: a.alpha_composite(small(f(r),s),(x-s//2,y-s//2))
        for g,x,y in ot: a.alpha_composite(small(g(),36),(x-18,y-18))
        S.paste(a.convert('RGB').resize((w,h),Image.LANCZOS),(30+n*(w+30),70))
    S.save(OUT+'drops-medallions-5-on-the-map.png'); S.save(W+'/m5.png'); print(S.size)
if __name__=="__main__": s3(); s4(); s5()
