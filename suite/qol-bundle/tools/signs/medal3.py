import sys
W=sys.argv[1]; sys.path.insert(0,W+'/d3')
from medal2 import *
def flat(p,col,box,crop=None,rot=0,cut=.36):   # one colour only: the bright parts of the picture, dark lines stay open
    im=spr(p); im=im.crop(im.getbbox())
    if crop: im=im.crop((0,0,im.width,int(im.height*crop))); im=im.crop(im.getbbox())
    if rot: im=im.rotate(rot,Image.BICUBIC,expand=True); im=im.crop(im.getbbox())
    im=fit(im,box); a=np.asarray(im).astype(float); al=a[...,3]; L=np.asarray(Image.fromarray(a[...,:3].max(2).clip(0,255).astype('uint8')).filter(ImageFilter.GaussianBlur(1.5))).astype(float)
    v=L[al>150]; t=(L-np.percentile(v,5))/(np.percentile(v,95)-np.percentile(v,5)+1); m=((t>cut)&(al>120)); M=Image.fromarray((m*255).astype('uint8')).filter(ImageFilter.GaussianBlur(1.6)).point(lambda x:255 if x>115 else 0)
    l=Image.new('RGBA',im.size); l.paste(col+(255,),(0,0),M); return l
def fbase(col): 
    im=Image.new('RGBA',(N*2,N*2)); d=ImageDraw.Draw(im); d.ellipse((66,66,N*2-66,N*2-66),outline=col+(255,),width=26); return im.resize((N,N),Image.LANCZOS)
WH=(240,240,240); OR=(255,168,0); UG=(199,179,119); SG_=(0,252,0); BL=(110,110,255)
def fr(r): col=chart(r).getpixel((N//2,43))[:3]; return center(fbase(col),sign(clean(rune_mask(r)),SG.get(r,col),(150,158),7))
S1=S_
IT=[('Ber Rune',OR,lambda:chart('ber'),lambda:fr('ber')),('Ist Rune',OR,lambda:chart('ist'),lambda:fr('ist')),('Shael Rune',OR,lambda:chart('shael'),lambda:fr('shael')),
('Harlequin Crest',UG,lambda:center(base(C['uni']),star(C['uni'])),lambda:center(fbase(C['uni']),star(C['uni']))),
('Tal Rasha\'s Lidless Eye',SG_,setm,lambda:center(fbase((40,222,54)),setsign())),
('Perfect Ruby',WH,lambda:gem('gpr','rub',4),lambda:center(fbase(C['rub']),flat(A['gpr'],C['rub'],150))),('Flawless Amethyst',WH,lambda:gem('gzv','ame',3),lambda:center(fbase(C['ame']),flat(A['gzv'],C['ame'],140))),('Flawed Skull',WH,lambda:gem('skf','sku',1),lambda:center(fbase(C['sku']),flat(A['skf'],C['sku'],140))),
('Key of Hate',OR,lambda:get('Keys','Hate',False),lambda:center(fbase(C['blue']),flat('key/mephisto_key',C['blue'],176,rot=-22,cut=.2))),
('Twisted Essence of Suffering',OR,lambda:get('Essences','Suffering',False),lambda:center(fbase(C['blue']),flat(Q+'twisted_essence_of_suffering',C['blue'],154,cut=.25))),
('Northern Worldstone Shard',OR,lambda:get('Shards','Act 5',False),lambda:center(fbase(C['green']),flat(S1+'mote_of_destruction',C['green'],150))),
('Super Healing Potion',WH,lambda:pot('hp5',RED),lambda:center(fbase(RED),flat(A['hp5'],RED,(150,156),cut=.3))),('Super Mana Potion',WH,lambda:pot('mp5',BLU),lambda:center(fbase(BLU),flat(A['mp5'],BLU,(150,156),cut=.3))),('Full Rejuvenation Potion',WH,lambda:pot('rvl',PUR),lambda:center(fbase(PUR),flat(A['rvl'],PUR,(150,156),cut=.3))),
('Scroll of Town Portal',WH,lambda:pot('tsc',(84,140,255)),lambda:center(fbase((84,140,255)),flat(A['tsc'],(84,140,255),150,cut=.3))),('Scroll of Identify',WH,lambda:pot('isc',(236,70,60)),lambda:center(fbase((236,70,60)),flat(A['isc'],(236,70,60),150,cut=.3))),
('Grand Charm',BL,None,None),('Monarch',(140,140,140),None,None)]
POS=[(70,40),(470,28),(330,92),(60,150),(420,158),(40,232),(480,226),(300,290),(60,330),(330,372),(30,420),(480,438),(120,482),(420,506),(40,548),(500,566),(350,612),(120,612)]
def labels():
    bg=Image.open(fs[4]).convert('RGB').crop((330,900,1130,1240)).resize((900,382)); g=Image.open(fs[4]).convert('RGB').crop((240,820,820,1080)).resize((900,680),Image.LANCZOS).filter(ImageFilter.GaussianBlur(1.2))
    g=Image.eval(g,lambda v:int(v*.8)); Wd=30*3+900*2; S=Image.new('RGB',(Wd,70+680+30),(20,17,14)); d0=ImageDraw.Draw(S)
    for n,t in enumerate(['1   Full colour medallions','2   One-colour signs, part of the text']):
        a=g.copy().convert('RGBA'); f=H(25)
        for (nm,col,A1,A2),(x,y) in zip(IT,POS):
            m=(A1,A2)[n]; w=int(ImageDraw.Draw(a).textlength(nm,font=f)); iw=40 if m else 0; b=Image.new('RGBA',a.size); ImageDraw.Draw(b).rectangle((x,y+4,x+iw+w+18,y+40),fill=(0,0,0,170)); a=Image.alpha_composite(a,b)
            ImageDraw.Draw(a).text((x+9+iw,y+22),nm,font=f,fill=col,anchor='lm')
            if m: s=42 if n==0 else 44; a.alpha_composite(small(m(),s),(x+2,y+22-s//2))
        x0=30+n*930; d0.text((x0,20),t,font=H(30),fill=HD); S.paste(a.convert('RGB'),(x0,70))
    S.save(OUT+'drops-ground-labels.png'); S.save(W+'/m6.png'); print(S.size)
def imap():
    sm=Image.open(fs[4]).convert('RGB').crop((2110,40,2560,560)); bg=Image.open(fs[13]).convert('RGB').crop((930,300,1830,900)); S=Image.new('RGB',(30*3+720+960,70+832+30),(20,17,14)); d=ImageDraw.Draw(S); d.text((30,20),'Only the important drops on the map',font=H(30),fill=HD)
    L=[(chart('ber'),165,195,42,330,170),(center(base(C['uni']),star(C['uni'])),312,318,36,560,300),(setm(),205,392,36,330,470),(chart('ist'),385,280,38,760,420),(get('Keys','Hate',False),262,140,36,700,130)]
    a=sm.convert('RGBA'); b=bg.convert('RGBA')
    for m,x,y,s,u,v in L: q=small(m,s); a.alpha_composite(q,(x-s//2,y-s//2)); b.alpha_composite(q,(u-s//2,v-s//2))
    S.paste(a.convert('RGB').resize((720,832),Image.LANCZOS),(30,70)); S.paste(b.convert('RGB').resize((960,640),Image.LANCZOS),(780,70)); f=F(24)
    for i,(m,t) in enumerate(zip([x[0] for x in L],['High rune','Unique','Set item','Good rune','Key, organ, shard'])): q=small(m,92); x=790+i*192; S.paste(q,(x+20,750),q); d.text((x+66,848),t,font=f,fill=INK,anchor='mt')
    S.save(OUT+'drops-map-important-only.png'); S.save(W+'/m7.png'); print(S.size)
if __name__=="__main__": labels(); imap()
