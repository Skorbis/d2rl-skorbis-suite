import sys
W=sys.argv[1]; sys.path.insert(0,W+'/d3')
from medal5 import *
K2=3
class Pen:   # one-colour mask at 3x
    def __init__(s): s.m=Image.new('L',(N*K2,N*K2)); s.d=ImageDraw.Draw(s.m)
    def z(s,b): return [v*K2 for v in b]
    def ell(s,cx,cy,rx,ry,f=255): s.d.ellipse(s.z((cx-rx,cy-ry,cx+rx,cy+ry)),fill=f)
    def box(s,x0,y0,x1,y1,r=0,f=255): s.d.rounded_rectangle(s.z((x0,y0,x1,y1)),r*K2,fill=f)
    def poly(s,P,f=255): s.d.polygon([(x*K2,y*K2) for x,y in P],fill=f)
    def line(s,P,w,f=0): s.d.line([(x*K2,y*K2) for x,y in P],fill=f,width=int(w*K2),joint='curve')
    def out(s,col): m=s.m.resize((N,N),Image.LANCZOS); l=Image.new('RGBA',(N,N),col+(255,)); l.putalpha(m); return l
def bottle(shape,cx,cy,a,b,level,neck=(18,24),t=9,bands=0,pen=None):
    """glass outline + liquid. shape 'round' (a=radius) or 'box' (a=half width, b=half height); level 0..1; cork on top"""
    p=pen or Pen(); nw,nh=neck; top=cy-(a if shape=='round' else b); S=lambda g,f: p.ell(cx,cy,a-g,a-g,f) if shape=='round' else p.box(cx-a+g,cy-b+g,cx+a-g,cy+b-g,max(2,(16 if a>30 else a)-g*.6),f)
    p.box(cx-nw,top-nh,cx+nw,top+14,3); S(0,255)                                        # outside
    S(t,0); p.box(cx-nw+t,top-nh+2,cx+nw-t,top+16,0,0) if nw>t+2 else None               # inside empty
    full=Pen(); pr=p; q=Pen(); (q.ell(cx,cy,a-t-6,a-t-6) if shape=='round' else q.box(cx-a+t+6,cy-b+t+6,cx+a-t-6,cy+b-t-6,max(2,9 if a>30 else a-t-6)))
    hh=(a if shape=='round' else b)-t-6; y=cy+hh-2*hh*level; q.box(0,0,N,y,0,0); p.m.paste(255,(0,0),q.m)
    p.box(cx-nw-6,top-nh-15,cx+nw+6,top-nh-2,4)                                           # cork
    for i in range(bands): yy=cy-b*.42+i*b*.62; p.line([(cx-a,yy),(cx+a,yy)],9)
    return p
def heal(i,way,col):
    if way=='A':
        if i==1: return bottle('box',160,178,23,48,.42,(13,13),8).out(col)
        if i==2: return bottle('round',160,184,43,0,.50,(14,20),8).out(col)
        if i==3: return bottle('round',160,180,54,0,.62,(16,20),9).out(col)
        if i==4: return bottle('box',160,176,50,58,.80,(20,18),9,1).out(col)
        return bottle('box',160,174,66,68,1,(26,16),9,2).out(col)
    if way=='B':   # same flask, one more dot for every size
        p=bottle('round',160,146,48,0,.2*i,(16,18),9)
        for k in range(i):
            an=math.radians(180+(k-(i-1)/2)*21); p.ell(160+92*math.sin(an),150-84*math.cos(an),10.5,10.5)
        return p.out(col)
    p=bottle('round',160,178,64,0,1,(19,20),9); p.ell(160,178,64,64); f=ImageFont.truetype('C:/Windows/Fonts/ariblk.ttf',88*K2); p.d.text((160*K2,176*K2),str(i),font=f,fill=0,anchor='mm'); return p.out(col)
def rej(full,col):
    p=bottle('round',160,180,62 if full else 46,0,1 if full else .5,(20,20) if full else (16,18),9); 
    return p.out(col)
def vial(kind,col):
    p=bottle('box',160,176,27,60,1,(16,10),8); p.box(140,122,180,229,12)
    if kind=='vps': p.poly([(168,134),(145,180),(159,180),(151,216),(176,168),(161,168)],0)          # bolt
    if kind=='yps': p.box(154,146,166,206,0,0); p.box(142,164,178,176,0,0)                            # cross
    if kind=='wms': p.poly([(160,138),(176,172),(174,196),(160,208),(146,196),(144,172)],0); p.ell(160,190,7,10)   # flame / warm drop
    return p.out(col)
def book(kind,col):
    p=Pen(); p.poly([(104,96),(206,84),(222,214),(120,230)]); p.line([(124,94),(139,227)],8); p.line([(139,212),(222,199)],7)
    cx,cy=182,146
    if kind=='tbk': p.ell(cx,cy,22,30,0); p.ell(cx,cy,11,18)
    else: p.d.text(((cx)*K2,(cy+2)*K2),'?',font=ImageFont.truetype('C:/Windows/Fonts/ariblk.ttf',58*K2),fill=0,anchor='mm')
    return p.out(col)
def scroll(kind,col):
    p=Pen(); p.box(112,100,208,220,8); p.box(96,84,224,112,14); p.box(96,208,224,236,14); p.line([(112,115),(208,115)],6); p.line([(112,205),(208,205)],6)
    if kind=='tsc': p.ell(160,160,24,34,0); p.ell(160,160,13,22)
    else: p.d.text((160*K2,161*K2),'?',font=ImageFont.truetype('C:/Windows/Fonts/ariblk.ttf',74*K2),fill=0,anchor='mm')
    return p.out(col)
def eye2(col):
    p=Pen(); P=[(78+164*k/40,160-54*math.sin(math.pi*k/40)) for k in range(41)]; p.poly(P+[(x,320-y) for x,y in P[::-1]]); p.ell(160,160,42,42,0); p.ell(160,160,32,32); p.ell(160,160,9,27,0); return p.out(col)
def sheet2():
    S=Image.new('RGB',(1500,1010),(20,17,14)); d=ImageDraw.Draw(S); nm=['Minor','Light','Normal','Greater','Super']
    for r,(w,t) in enumerate([('A','A   Bigger and fuller'),('B','B   Dots'),('C','C   Number')]):
        y=20+r*215; d.text((40,y),t,font=H(32),fill=HD)
        for j,c in enumerate((RED,BLU)):
            for i in range(1,6): m=small(on(c,heal(i,w,c)),112); X=40+j*735+(i-1)*138; S.paste(m,(X,y+46),m); d.text((X+56,y+162),nm[i-1],font=F(22),fill=INK,anchor='mt')
    y=670; d.text((40,y),'In the labels, real size (130 %)',font=H(32),fill=HD); f=H(25)
    for k,w in enumerate('ABC'):
        for i in range(1,6):
            X,Y=40+k*490,y+56+(i-1)*52; t=['Minor Healing Potion','Light Healing Potion','Healing Potion','Greater Healing Potion','Super Healing Potion'][i-1]; tw=int(d.textlength(t,font=f)); d.rectangle((X,Y+4,X+tw+70,Y+40),fill=(5,5,5)); d.text((X+60,Y+22),t,font=f,fill=WH,anchor='lm'); m=small(one(RED,heal(i,w,RED)),57); S.paste(m,(X-2,Y+22-28),m)
    S.save(OUT+'drops-potions-new.png'); S.save(W+'/q1.png')
if __name__=='__main__':
    sheet2()
    import medal4 as M4
    def new(k,c,box=None):
        if k[:2] in('hp','mp'): l=heal(int(k[2]),'A',c)
        elif k in('rvs','rvl'): l=rej(k=='rvl',c)
        elif k in('vps','yps','wms'): l=vial(k,c)
        elif k in('tsc','isc'): l=scroll(k,c)
        elif k in('tbk','ibk'): l=book(k,c)
        else: return OLD(k,c)
        return one(c,l)
    OLD=M4.p1; M4.p1=new; M4.MAT[1][1][2]=('Eye',lambda:one(C['orange'],eye2(C['orange']))); M4.sheet1()
    S=Image.new('RGB',(1300,170),(20,17,14)); d=ImageDraw.Draw(S)
    for i,(t,c,l) in enumerate([('Rejuv',PUR,rej(0,PUR)),('Full Rejuv',PUR,rej(1,PUR)),('Stamina',(236,236,220),vial('vps',(236,236,220))),('Antidote',(84,190,170),vial('yps',(84,190,170))),('Thawing',(255,176,56),vial('wms',(255,176,56))),('TP',(84,140,255),scroll('tsc',(84,140,255))),('ID',(236,70,60),scroll('isc',(236,70,60))),('TP book',(84,140,255),book('tbk',(84,140,255))),('ID book',(236,70,60),book('ibk',(236,70,60))),('Eye',C['orange'],eye2(C['orange']))]): m=small(on(c,l),112); S.paste(m,(10+i*128,8),m); d.text((66+i*128,126),t,font=F(22),fill=INK,anchor='mt')
    S.save(W+'/q2.png')
