"""Skorbis UI Bundle - the sign atlas (map signs, ground labels, monster dots): one sprite, 12 cells a row, 96 px each.
    python gen_signs.py work <out folder> <signs.inc>
SK_FONT = the font file for the mockup sheets, SK_MAPSHOTS = the folder with map pictures for them (both only for the sheets), SK_ELEMENTS: see map_looks.py."""
import sys
W=sys.argv[1]; sys.path.insert(0,W+'/d3')
from jewels8 import *
import medal4 as M4, struct, drop_signs as DS, runes
from medal2 import ST,SG,rgb
CELL,COLS=96,12
E=[]   # (name, picture maker)
def add(n,f): E.append((n,f))
def pot(k,c): return one(c, heal(int(k[2]),'A',c) if k[:2] in('hp','mp') else rej(k=='rvl',c) if k in('rvs','rvl') else vial(k,c) if k in('vps','yps','wms') else scr(1,k,c) if k in('tsc','isc') else book(k,c) if k in('tbk','ibk') else None)
C['hi']=M4.ORG=ORG=DS.ORANGE   # high runes and the signs for any rune / shard / material: the colour of their names
add('any_rune',lambda:one(ORG,M4.stone(ORG))); add('any_shard',lambda:one(ORG,M4.shard(0,ORG))); add('any_material',lambda:one(ORG,M4.essence(ORG)))
add('unique',lambda:one(DS.GOLD,DS.star3())); add('set',lambda:one(DS.GREEN,DS.set3()))
def rune1(r,ring,mark=None): return one(ring,runes.sign(r,mark or ring))   # drawn by hand, see runes.py
def rune_many(r):   # every rune its own colour (chart in medal2.py)
    h,s,v=ST[r]; ring=(250,250,255) if r=='zod' else rgb(h,(s*1.75 if s>.12 else s*1.2),.80 if r in SG else .97); return rune1(r,ring,SG.get(r))
for i,r in enumerate(RUNES): add('r%02d'%(i+1),lambda r=r:rune1(r,DS.ORANGE))   # the colour of the name
for i,(n,f) in enumerate(M4.MAT[0][1]): add('pk%d'%(i+1),f)
org=M4.MAT[1][1]; add('dhn',org[0][1]); add('mbr',org[1][1]); add('bey',lambda:one(C['orange'],eyeball(C['orange'])))
for i,(n,f) in enumerate(M4.MAT[2][1]): add('xa%d'%(i+1),f)
for i,c in enumerate(SC): add('ua%d'%(i+1),lambda i=i,c=c:one(C[c],statue(i,C[c])))
for k,(n,f) in zip(('tes','ceh','bet','fed','toa'),M4.MAT[4][1]): add(k,f)
for n,cs,cc in G:
    for g,k in enumerate(cs.split()): add(k,(lambda g=g,k=k,cc=cc: one(C[cc],skull(g,C[cc])) if cc=='sku' else M4.g1(k,cc,g)))
for n,L in PO:
    for t,k,q in L: add(k,(lambda k=k,q=q:pot(k,q)) if k not in('key',) else (lambda k=k,q=q:M4.p1(k,q)))
have={n for n,_ in E}
for k,q in(('rvs',PUR),('rvl',PUR),('vps',(236,236,220)),('yps',(84,190,170)),('wms',(255,176,56))):
    if k not in have: add(k,lambda k=k,q=q:pot(k,q))
for n,q,b in(('jew_magic',0,0),('jew_rare',1,0),('jew_unique',2,0),('cjw',2,1)): add(n,lambda q=q,b=b:one(JC[q],jewel2(q,JC[q],b)))
add('aqv',lambda:one(ARC,arrow(ARC))); add('cqv',lambda:one(BOC,bolts(BOC)))
def dotpic(r,edge):   # white, tinted by the plugin; the dark edge stays dark
    k=8; n=CELL*k; im=Image.new('RGBA',(n,n)); d=ImageDraw.Draw(im); c=n/2; e=lambda q,f:d.ellipse((c-q*k,c-q*k,c+q*k,c+q*k),fill=f); e(r+edge,(0,0,0,185)); e(r,(255,255,255,255)); return im
add('dot_small',lambda:dotpic(34,12)); add('dot_big',lambda:dotpic(40,6))
def boxed(im,k=.96): s=CELL*4*k/max(im.size); im=im.resize((round(im.width*s),round(im.height*s)),Image.LANCZOS); o=Image.new('RGBA',(CELL*4,)*2); o.alpha_composite(im,((o.width-im.width)//2,(o.height-im.height)//2)); return o
import os; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))   # our own files, not older copies in the work folder
import map_icons2, boss_skull
for n,f in map_icons2.ICONS: add(n,lambda f=boss_skull.boss if n=='boss' else f:boxed(f(),1))
def ringpic():   # white open circle with dark edges, tinted by the plugin
    k=8; n=CELL*k; im=Image.new('RGBA',(n,n)); d=ImageDraw.Draw(im); c=n/2; e=lambda q,f:d.ellipse((c-q*k,c-q*k,c+q*k,c+q*k),fill=f); e(47,(0,0,0,110)); e(43,(255,255,255,255)); e(35,(0,0,0,110)); e(31,(0,0,0,0)); return im
add('ring',ringpic)
for i,r in enumerate(RUNES): add('t%02d'%(i+1),lambda r=r,q=C['lo'] if i<17 else C['mid'] if i<25 else (255,128,28):rune1(r,q))   # by kind: low, middle, high
for i,r in enumerate(RUNES): add('c%02d'%(i+1),lambda r=r:rune_many(r))
for w,q in(('B','b'),('C','n')):   # potions of the second and third look: dots / a number for the strength
    for k,c in(('hp',RED),('mp',BLU)):
        for i in range(1,6): add('%s_%s%d'%(q,k,i),lambda w=w,c=c,i=i:one(c,heal(i,w,c)))
def hole():   # covers the middle of a sign, the plugin puts the game's picture on it (full colour)
    im=Image.new('RGBA',(N,N)); ImageDraw.Draw(im).ellipse((50,50,N-50,N-50),fill=(18,16,14,255)); return im
add('hole',hole)
import map_looks   # chests, wells and shrines in three more looks
for n,f in map_looks.CELLS: add(n,lambda f=f:boxed(f(),1))
import gold; add('gld',gold.sign)
rows=-(-len(E)//COLS); S=Image.new('RGBA',(COLS*CELL,rows*CELL))
for i,(n,f) in enumerate(E):
    m=f().convert('RGBA'); a=np.asarray(m).astype(float); p=a[...,3:]/255; pre=Image.fromarray(np.dstack([a[...,:3]*p,a[...,3:]]).clip(0,255).astype('uint8'),'RGBA').resize((CELL,CELL),Image.LANCZOS)
    b=np.asarray(pre).astype(float); q=b[...,3:]/255; b[...,:3]=np.where(q>0,b[...,:3]/np.maximum(q,.004),0); S.paste(Image.fromarray(b.clip(0,255).astype('uint8'),'RGBA'),(i%COLS*CELL,i//COLS*CELL))
def write(im,path): px=im.tobytes(); open(path,'wb').write(struct.pack('<4sHHIIIIIIII',b'SpA1',31,im.width,im.width,im.height,0,1,0,0,len(px),4)+px)
write(S,sys.argv[2]+'/signs.sprite'); write(S.resize((S.width//2,S.height//2),Image.LANCZOS),sys.argv[2]+'/signs.lowend.sprite')
open(sys.argv[3],'w',newline='\n').write('// Generated by tools/gen_signs.py: the cells of signs.sprite in order (%d a row, %d px).\n'%(COLS,CELL)+''.join('\t"%s",\n'%n for n,_ in E))
v=Image.new('RGB',S.size,(40,38,34)); v.paste(S,(0,0),S); v.save(sys.argv[2]+'/../signs-view.png'); print(len(E),S.size)
