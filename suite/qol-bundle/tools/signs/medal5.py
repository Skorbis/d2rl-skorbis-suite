import sys
W=sys.argv[1]; sys.path.insert(0,W+'/d3')
from medal4 import *
def bold(l,k=5): 
    a=Image.new('L',(l.width+12,l.height+12)); a.paste(l.getchannel('A'),(6,6)); a=a.filter(ImageFilter.MaxFilter(k)); c=l.getpixel(max(((x,y) for x in range(0,l.width,3) for y in range(0,l.height,3)),key=lambda p:l.getpixel(p)[3]))[:3]; o=Image.new('RGBA',a.size); o.paste(c+(255,),(0,0),a); return o
def on(col,l,glow=False): return center(base(col,col if glow else None),l)
key=lambda c:on(C[c],bold(solid('key/mephisto_key',C[c],188,rot=-22,thr=30)))
horn=on(C['red'],solid(B+'horn',C['red'],152,thr=26)); brain=on(C['blue'],solid(B+'brain',C['blue'],152,thr=14)); eye=on(C['orange'],solid(B+'eye',C['orange'],150,thr=22,rad=14))
sh=lambda i,c:on(C[c],shard(i,C[c])); es=lambda c:on(C[c],essence(C[c])); stat=on(C['yellow'],solid(S_+'madawcs_ire',C['yellow'],(160,166),crop=.62,thr=22))
U=on(C['uni'],star(C['uni'])); T=on((40,222,54),set1()); gr=on(ORG,stone(ORG),True); gm=on(ORG,essence(ORG)); gs=on(ORG,shard(0,ORG))
sm=Image.open(fs[4]).convert('RGB').crop((2110,40,2560,560)); S=Image.new('RGB',(1530,1200),(20,17,14)); d=ImageDraw.Draw(S)
Pt=dict(r1=(165,195),u=(312,318),t=(205,392),r2=(385,250),k=(262,140),s1=(395,330),e=(330,425),o=(110,300),s2=(300,205),st=(400,425))
g=[(gr,'r1',42),(gr,'r2',42),(U,'u',38),(T,'t',38),(gm,'k',38),(gm,'e',38),(gm,'o',38),(gs,'s1',38),(gs,'s2',38),(gm,'st',38)]
x=[(rune('ber'),'r1',42),(rune('ist'),'r2',38),(U,'u',38),(T,'t',38),(key('blue'),'k',38),(es('blue'),'e',38),(horn,'o',38),(sh(1,'teal'),'s1',38),(sh(4,'green'),'s2',38),(stat,'st',38)]
leg=[[(gr,'Rune'),(gs,'Shard'),(gm,'Material'),(U,'Unique'),(T,'Set')],[(rune('ber'),'High rune'),(rune('ist'),'Rune'),(sh(4,'green'),'Shard'),(key('red'),'Key'),(key('blue'),'Key'),(key('orange'),'Key'),(horn,'Horn'),(brain,'Brain'),(eye,'Eye'),(es('blue'),'Essence'),(stat,'Statue'),(U,'Unique')]]
for n,(t,L) in enumerate([('Generic (default)',g),('Specific (option)',x)]):
    a=sm.convert('RGBA'); x0=30+n*750; d.text((x0,20),t,font=H(30),fill=HD)
    for m,k,s in L: q=small(m,s); X,Y=Pt[k]; a.alpha_composite(q,(X-s//2,Y-s//2))
    S.paste(a.convert('RGB').resize((720,832),Image.LANCZOS),(x0,70))
    for i,(m,tt) in enumerate(leg[n]): q=small(m,92); X,Y=x0+i%6*118,922+i//6*132; S.paste(q,(X,Y),q); d.text((X+46,Y+93),tt,font=F(21),fill=INK,anchor='mt')
S.save(OUT+'drops-map-generic-2.png'); S.save(W+'/n4.png')
