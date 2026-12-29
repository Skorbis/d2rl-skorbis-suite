import sys
W=sys.argv[1]; sys.path.insert(0,W+'/d3')
from signs6 import *
def spark(p,x,y,r,f=255): p.poly([(x,y-r),(x+r*.27,y-r*.27),(x+r,y),(x+r*.27,y+r*.27),(x,y+r),(x-r*.27,y+r*.27),(x-r,y),(x-r*.27,y-r*.27)],f)
def jw(way,q,col,big=False):   # q: 0 magic, 1 rare, 2 unique
    p=Pen(); k=1.0 if big else .93; X=lambda x:160+(x)*k; Y=lambda y:160+(y)*k; T=lambda P:[(X(a),Y(b)) for a,b in P]
    def heart(x,y,r):   # middle: unique = star, else a spark
        if q==2: p.poly([(X(x)+(r*k if i%2==0 else r*.43*k)*math.sin(math.pi*i/5),Y(y)-(r*k if i%2==0 else r*.43*k)*math.cos(math.pi*i/5)) for i in range(10)],0)
        else: spark(p,X(x),Y(y),r*k,0)
    if way=='A':      # eye-shaped cut with a spark
        n=30; U=[(-74+148*i/n,-52*math.sin(math.pi*i/n)) for i in range(n+1)]; p.poly(T(U+[(x,-y) for x,y in U[::-1]])); heart(0,0,38 if q==2 else 40)
        for s in(-1,1): p.line(T([(s*42,-32),(s*52,0),(s*42,32)]),7)
        if big: [p.line(T([(a*60*.62,-58),(a*60*.9,-80)]),10,255) or p.line(T([(a*60*.62,58),(a*60*.9,80)]),10,255) for a in(-1,1)]; p.poly(T([(0,-88),(12,-72),(0,-58),(-12,-72)])); p.poly(T([(0,88),(12,72),(0,58),(-12,72)]))
    if way=='B':      # round stone in a toothed setting
        m=12; p.poly([(160+(78 if i%2==0 else 62)*k*math.sin(math.pi*i/m),160-(78 if i%2==0 else 62)*k*math.cos(math.pi*i/m)) for i in range(2*m)]); p.ell(160,160,54*k,54*k,0); p.ell(160,160,45*k,45*k); heart(0,0,32)
        if big: p.poly(T([(-34,-58),(-44,-96),(-18,-78),(0,-102),(18,-78),(44,-96),(34,-58)]),0); p.poly(T([(-28,-62),(-34,-86),(-14,-72),(0,-90),(14,-72),(34,-86),(28,-62)]))
    if way=='C':      # hanging drop
        p.ell(160,Y(-70),12*k,12*k); p.ell(160,Y(-70),5*k,5*k,0); p.poly(T([(0,-58),(20,-34),(50,8),(52,36),(34,66),(0,78),(-34,66),(-52,36),(-50,8),(-20,-34)])); heart(0,26,32)
        p.line(T([(-34,-8),(34,-8)]),7)
        if big:
            for s in(-1,1): p.poly(T([(s*62,-26),(s*82,-4),(s*76,40),(s*60,58),(s*66,14)]))
    return p.out(col)
def statue(i,col):
    p=Pen(); W_=lambda P,w:p.line(P,w,255)
    p.box(112,216,208,234,3); p.box(124,203,196,213,2)                                    # pedestal
    p.ell(160,108,17,19); p.poly([(136,132),(184,132),(177,172),(143,172)])               # head, body
    p.poly([(143,175),(158,175),(156,203),(138,203)]); p.poly([(162,175),(177,175),(182,203),(164,203)])   # legs
    J=lambda P:[W_(P,13)]+[p.ell(x,y,6.5,6.5) for x,y in P]
    if i==0: J([(140,138),(116,120),(112,96)]); W_([(112,104),(112,60)],9); W_([(100,92),(124,92)],8); J([(180,138),(196,152)]); p.ell(202,164,25,32,0); p.ell(202,164,20,27); p.ell(202,164,6,8,0)       # sword + shield
    if i==1: J([(140,138),(120,150)]); J([(180,138),(200,120)]); W_([(104,176),(222,82)],9); p.poly([(206,66),(238,78),(236,108),(218,100),(212,84)]); p.poly([(150,90),(170,90),(160,72)])        # long pole axe
    if i==2:                                                                                # two axes up
        for s in(-1,1): J([(160+s*20,138),(160+s*44,116),(160+s*46,92)]); W_([(160+s*46,112),(160+s*46,64)],8); p.poly([(160+s*42,60),(160+s*72,54),(160+s*76,92),(160+s*42,84)])
    if i==3: J([(140,138),(124,158),(146,164)]); J([(180,138),(198,158),(176,164)]); W_([(108,150),(214,170)],9); p.box(86,128,116,170,4); p.poly([(142,100),(132,78),(150,90)]); p.poly([(178,100),(188,78),(170,90)])   # hammer, horned helm
    if i==4: J([(140,138),(124,160)]); J([(180,138),(200,116),(202,92)]); W_([(203,120),(203,56)],8); p.poly([(203,52),(176,46),(170,90),(203,80)]); p.poly([(203,52),(230,46),(236,90),(203,80)]); p.poly([(143,104),(124,84),(146,92)]); p.poly([(177,104),(192,90),(174,92)])   # double axe up, winged helm
    return shrink(p.out(col),.84,6)
SC=['indigo','teal','yellow','red','green']
def jewel2(q,col,crown=False):   # like the game: cut stone in a round setting with four bars
    p=Pen(); p.ell(160,160,80,80); p.ell(160,160,66,66,0)
    for a in(0,90,180,270):
        z=lambda P:rot(P,a); p.poly(z([(148,70),(172,70),(170,104),(150,104)]))
        p.line(z([(136,74),(136,98)]),6); p.line(z([(184,74),(184,98)]),6)
    G=[(160,96),(188,122),(206,156),(196,190),(160,226),(124,190),(114,156),(132,122)]; c=lambda k:[(160+(x-160)*k,160+(y-160)*k) for x,y in G]
    p.poly(c(1.17),0); p.poly(G)
    if crown: p.poly([(126,140),(145,156),(160,130),(175,156),(194,140),(188,184),(132,184)],0); p.line([(134,176),(186,176)],5,255)
    elif q==2: p.poly([(160+(34 if i%2==0 else 14.5)*math.sin(math.pi*i/5),162-(34 if i%2==0 else 14.5)*math.cos(math.pi*i/5)) for i in range(10)],0)
    else:
        for L in([(160,96),(138,146),(160,226)],[(160,96),(182,146),(160,226)],[(114,156),(138,146),(182,146),(206,156)]): p.line(L,7)
    return p.out(col)
def bust(kind,col):   # stone bust of an ancient: 0 hood, 1 bald, 2 horns
    p=Pen(); p.poly([(86,226),(94,192),(124,174),(144,168),(176,168),(196,174),(226,192),(234,226),(206,240),(114,240)])
    p.poly([(140,150),(180,150),(184,182),(160,196),(136,182)]); p.ell(160,124,33,40)
    if kind==0: p.poly([(160,62),(196,84),(208,130),(204,178),(182,186),(188,140),(178,108),(160,98),(142,108),(132,140),(138,186),(116,178),(112,130),(124,84)]); p.ell(160,128,24,31,0); p.ell(160,132,15,22)
    else:
        for x in(147,173): p.ell(x,120,6,5,0)
        p.line([(160,124),(160,138)],5); p.line([(149,149),(171,149)],6)
    if kind==2:
        for d_ in(-1,1): p.poly([(160+d_*28,104),(160+d_*62,100),(160+d_*76,76),(160+d_*70,56),(160+d_*88,78),(160+d_*82,112),(160+d_*56,126),(160+d_*32,124)])
        p.line([(127,104),(193,104)],7); p.line([(160,84),(160,104)],6)
    p.line([(122,192),(160,214),(198,192)],7); return shrink(p.out(col),.86) if kind==2 else p.out(col)
if __name__=='__main__':
    S=Image.new('RGB',(1360,500),(20,17,14)); d=ImageDraw.Draw(S)
    def P_(m,x,y,t): q=small(m,112); S.paste(q,(x,y),q); d.text((x+56,y+116),t,font=F(21),fill=INK,anchor='mt')
    d.text((40,18),'Jewels',font=H(32),fill=HD); d.text((600,18),'In the labels, real size',font=H(28),fill=HD); f=H(25)
    for i,n in enumerate(('Magic','Rare','Unique')): P_(on(JC[i],jewel2(i,JC[i])),40+i*140,66,n)
    d.text((40,250),'Colossal jewels',font=H(32),fill=HD)
    for i,n in enumerate(('Magic','Rare','Unique')): P_(on(JC[i],jewel2(i,JC[i],True),True),40+i*140,298,n)
    for i in range(6):
        q_=i%3; t='Colossal Jewel' if i>2 else 'Jewel'; c=JC[q_]; x,y=600+i//3*260,84+q_*62; w=int(d.textlength(t,font=f)); d.rectangle((x,y+4,x+w+70,y+40),fill=(5,5,5)); d.text((x+60,y+22),t,font=f,fill=c,anchor='lm'); q=small(one(c,jewel2(q_,c,i>2)),57); S.paste(q,(x-2,y-6),q)
    S.save(OUT+'drops-jewels-2.png'); S.save(W+'/x3.png')
    OLD=M4.p1; g0=M4.g1
    def new(k,c,box=None):
        l=heal(int(k[2]),'A',c) if k[:2] in('hp','mp') else rej(k=='rvl',c) if k in('rvs','rvl') else vial(k,c) if k in('vps','yps','wms') else scr(1,k,c) if k in('tsc','isc') else book(k,c) if k in('tbk','ibk') else None
        return one(c,l) if l else OLD(k,c)
    M4.p1=new; M4.g1=lambda code,c,g: one(C[c],skull(g,C[c])) if c=='sku' else g0(code,c,g); M4.MAT[1][1][2]=('Eye',lambda:one(C['orange'],eyeball(C['orange'])))
    M4.MAT[3]=('Statues',[('Act %d'%(i+1),(lambda i=i,c=c:one(C[c],statue(i,C[c])))) for i,c in enumerate(SC)])
    M4.EXTRA=[([(n,(lambda q=q,b=b:one(JC[q],jewel2(q,JC[q],b)))) for n,q,b in(('Magic',0,0),('Rare',1,0),('Unique',2,0),('Colossal',2,1))],1240,970,'Jewels'),([('Arrows',lambda:one(ARC,arrow(ARC))),('Bolts',lambda:one(BOC,bolts(BOC)))],1690,970,'Ammo')]; M4.sheet1()
