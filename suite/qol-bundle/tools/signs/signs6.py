import sys
W=sys.argv[1]; sys.path.insert(0,W+'/d3')
from potion import *
import potion, medal4 as M4
def shrink(l,k,dy=0):
    w=round(N*k); o=Image.new('RGBA',(N,N)); o.alpha_composite(l.resize((w,w),Image.LANCZOS),((N-w)//2,(N-w)//2+dy)); return o
def eyeball(col):
    p=Pen(); p.ell(160,160,78,78); x,y=143,164      # the ball looks to the left, like the organ in the game
    p.ell(x,y,47,47,0); p.ell(x,y,37,37); p.ell(x,y,19,19,0); p.ell(x+15,y-15,8,8,0); p.ell(x-7,y-6,6,6); return shrink(p.out(col),.80)
def skull(g,col):
    p=Pen()
    if g==0:      # only the lower half, broken edge
        p.ell(160,150,64,64); p.box(130,190,190,222,6); p.poly([(80,60),(240,60),(240,140),(214,120),(196,146),(176,118),(156,144),(134,116),(116,142),(96,122),(80,142)],0)
        ey=166
    else:
        cy=142 if g<3 else 132; R=(62,64,66,68)[g-1]; p.ell(160,cy,R,R*.95); p.box(128,cy+34,192,cy+72,8); ey=cy+12
    for x in(136,184): p.ell(x,ey,16,17,0)
    p.poly([(160,ey+16),(151,ey+36),(169,ey+36)],0)
    if g==0:
        for x in(148,160,172): p.line([(x,206),(x,224)],5)
    if g==1: p.line([(176,78),(164,98),(182,112),(168,128)],9); p.line([(182,112),(200,118)],7); p.poly([(128,196),(160,196),(150,220),(120,220)],0)      # big crack, half the teeth gone
    if g==1:
        for x in(172,183): p.line([(x,198),(x,216)],5)
    if g==2:
        for x in(145,160,175): p.line([(x,196),(x,216)],5)
    if g>=3:     # with lower jaw
        for x in(143,154,166,177): p.line([(x,188),(x,206)],5)
        p.poly([(108,176),(122,188),(126,212),(194,212),(198,188),(212,176),(206,226),(188,246),(132,246),(114,226)]); p.line([(124,211),(196,211)],7)
        for x in(143,154,166,177): p.line([(x,212),(x,226)],5)
    if g==4:     # the gem on the forehead, with rays
        p.poly([(160,68),(186,95),(160,124),(134,95)],0); p.poly([(160,80),(174,95),(160,111),(146,95)])
        for x0,y0,x1,y1 in((100,84,82,68),(220,84,238,68),(126,62,118,42),(194,62,202,42),(160,54,160,32)): p.line([(x0,y0),(x1,y1)],12,255)
    return shrink(p.out(col),.80,6) if g==4 else p.out(col)
def rot(P,a,cx=160,cy=160): c,s=math.cos(math.radians(a)),math.sin(math.radians(a)); return [(cx+(x-cx)*c-(y-cy)*s,cy+(x-cx)*s+(y-cy)*c) for x,y in P]
FN=lambda s:ImageFont.truetype('C:/Windows/Fonts/ariblk.ttf',s*K2)
def mark(p,kind,cx,cy,k=1):
    if kind=='tsc': p.ell(cx,cy,20*k,29*k,0); p.ell(cx,cy,10*k,18*k)
    else: p.d.text((cx*K2,(cy+1)*K2),'?',font=FN(int(62*k)),fill=0,anchor='mm')
def scr(way,kind,col):
    p=Pen()
    if way==1:   # rolled up and tied, like the item in the game
        a=38; p.poly(rot([(70,130),(250,130),(250,190),(70,190)],a)); 
        e=Pen(); e.ell(250,160,17,30); q=e.m.rotate(-a,Image.BICUBIC,center=(160*K2,160*K2)); p.m.paste(255,(0,0),q)
        e=Pen(); e.ell(250,160,10,21); e.ell(250,160,4,11,0); q=e.m.rotate(-a,Image.BICUBIC,center=(160*K2,160*K2)); p.m.paste(0,(0,0),q)
        p.line(rot([(138,126),(138,194)],a),8); p.line(rot([(182,126),(182,194)],a),8)
        return shrink(p.out(col),.86)
    if way==2:   # open sheet with curled ends
        p.poly([(112,92),(214,92),(214,214),(112,214)]); p.box(98,76,226,104,14); p.ell(212,90,14,14); p.ell(212,90,6,6,0); p.line([(114,106),(214,106)],6)
        p.box(94,212,222,240,14); p.ell(108,226,14,14); p.ell(108,226,6,6,0); p.line([(112,210),(212,210)],6); mark(p,kind,163,158); return p.out(col)
    P=[(112,88),(126,80),(140,90),(156,80),(172,90),(188,80),(208,90),(212,140),(206,186),(214,232),(196,240),(180,230),(164,240),(146,230),(130,240),(110,230),(116,180),(108,130)]   # 3: torn parchment
    p.poly(P); mark(p,kind,161,142,1); 
    for y,x1 in((192,192),(210,178)): p.line([(130,y),(x1,y)],7)
    return p.out(col)
TPC,IDC=(84,140,255),(236,70,60)
ARC,BOC=(208,214,224),(208,214,224); JC=[(110,130,255),(255,240,90),(214,176,96)]
def arrow(col):    # one long arrow with feathers
    p=Pen(); a=-45; z=lambda P: rot(P,a)
    p.poly(z([(92,155),(214,155),(214,165),(92,165)])); p.poly(z([(246,160),(204,138),(214,160),(204,182)]))
    for x in(74,92,110): p.poly(z([(x,136),(x+14,136),(x+30,160),(x+14,184),(x,184),(x+16,160)]))
    return p.out(col)
def bolts(col):    # three short thick bolts
    p=Pen()
    for dx,dy in((-42,14),(0,-6),(42,14)):
        x,y=160+dx,160+dy; p.box(x-7,y-34,x+7,y+48,2); p.poly([(x,y-66),(x+17,y-28),(x,y-36),(x-17,y-28)]); p.poly([(x-7,y+22),(x-18,y+38),(x-18,y+60),(x-7,y+48)]); p.poly([(x+7,y+22),(x+18,y+38),(x+18,y+60),(x+7,y+48)])
    return p.out(col)
def jewel(q,col):  # oval stone in a setting with four claws; the unique one has a star
    p=Pen()
    for dx,dy in((-1,-1),(1,-1),(-1,1),(1,1)): p.line([(160+dx*30,160+dy*38),(160+dx*62,160+dy*66)],17,255); p.ell(160+dx*62,160+dy*66,10,10)
    O=lambda k:[(160+x*k,160+y*k) for x,y in((-24,-70),(24,-70),(52,-36),(52,36),(24,70),(-24,70),(-52,36),(-52,-36))]
    p.poly(O(1.14),0); p.poly(O(1))
    if q==2: p.poly([(160+(40 if i%2==0 else 17)*math.sin(math.pi*i/5),162-(40 if i%2==0 else 17)*math.cos(math.pi*i/5)) for i in range(10)],0)
    else:
        I=O(.52); p.line(I+I[:2],8)
        for i in(0,1,2,3,4,5,6,7): p.line([I[i],O(1)[i]],7)
    return p.out(col)
def show():
    S=Image.new('RGB',(1500,900),(20,17,14)); d=ImageDraw.Draw(S); f=H(25)
    def P(m,x,y,t=None): q=small(m,112); S.paste(q,(x,y),q); (d.text((x+56,y+116),t,font=F(22),fill=INK,anchor='mt') if t else None)
    def lab(x,y,t,l,c): w=int(d.textlength(t,font=f)); d.rectangle((x,y+4,x+w+70,y+40),fill=(5,5,5)); d.text((x+60,y+22),t,font=f,fill=WH if t[0]!='B' else OR,anchor='lm'); q=small(one(c,l),57); S.paste(q,(x-2,y-6),q)
    d.text((40,20),'Skulls',font=H(32),fill=HD)
    for g,t in enumerate(['Chipped','Flawed','Normal','Flawless','Perfect']): P(on(C['sku'],skull(g,C['sku']),g==4),40+g*138,66,t)
    d.text((800,20),'Eye',font=H(32),fill=HD); P(on(C['orange'],eyeball(C['orange'])),800,66,'Baal\'s Eye')
    d.text((40,250),'Scrolls',font=H(32),fill=HD)
    for w,t in((1,'1   Rolled up'),(2,'2   Open'),(3,'3   Parchment')):
        x=40+(w-1)*480; d.text((x,300),t,font=F(26),fill=INK)
        for j,(k,c,n) in enumerate((('tsc',TPC,'Town Portal'),('isc',IDC,'Identify'))): P(on(c,scr(w,k,c)),x+j*138,340,n)
    d.text((40,530),'In the labels, real size (130 %)',font=H(32),fill=HD)
    for g,t in enumerate(['Chipped Skull','Flawed Skull','Skull','Flawless Skull','Perfect Skull']): lab(40,586+g*54,t,skull(g,C['sku']),C['sku'])
    for w in(1,2,3): lab(480,586+(w-1)*104,'Scroll of Town Portal',scr(w,'tsc',TPC),TPC); lab(480,636+(w-1)*104,'Scroll of Identify',scr(w,'isc',IDC),IDC)
    lab(960,586,'Baal\'s Eye',eyeball(C['orange']),C['orange'])
    S.save(OUT+'drops-skulls-scrolls-eye.png'); S.save(W+'/v1.png')
if __name__=='__main__':
    show(); OLD=M4.p1; g0=M4.g1
    def new(k,c,box=None):
        l=heal(int(k[2]),'A',c) if k[:2] in('hp','mp') else rej(k=='rvl',c) if k in('rvs','rvl') else vial(k,c) if k in('vps','yps','wms') else scr(1,k,c) if k in('tsc','isc') else book(k,c) if k in('tbk','ibk') else None
        return one(c,l) if l else OLD(k,c)
    M4.p1=new; M4.g1=lambda code,c,g: one(C[c],skull(g,C[c])) if c=='sku' else g0(code,c,g)
    M4.MAT[1][1][2]=('Eye',lambda:one(C['orange'],eyeball(C['orange']))); M4.EXTRA=[([('Magic',lambda:one(JC[0],jewel(0,JC[0]))),('Rare',lambda:one(JC[1],jewel(1,JC[1]))),('Unique',lambda:one(JC[2],jewel(2,JC[2])))],1340,970,'Jewels'),([('Arrows',lambda:one(ARC,arrow(ARC))),('Bolts',lambda:one(BOC,bolts(BOC)))],1680,970,'Ammo')]; M4.sheet1()
