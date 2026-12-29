import struct,sys
import numpy as np
from PIL import Image,ImageFilter
W=sys.argv[1] if len(sys.argv)>1 else '.'
art=W+'/casc/data/hd/global/ui/items/misc/'
RUNES='el eld tir nef eth ith tal ral ort thul amn sol shael dol hel io lum ko fal lem pul um mal ist gul vex ohm lo sur ber jah cham zod'.split()
def spr(p):
    d=open(art+p+'.sprite','rb').read(); w,h=struct.unpack('<II',d[8:16]); n=struct.unpack('<I',d[32:36])[0]
    return Image.frombytes('RGBA',(w,h),d[40:40+n])
def rune_mask(name,S=8):
    im=spr('rune/%s_rune'%name); im=im.crop(im.getbbox()); im=im.resize((im.width*S,im.height*S),Image.BICUBIC)
    a=np.asarray(im).astype(float); L=a[...,:3].mean(2); A=a[...,3]>200
    inner=np.asarray(Image.fromarray((A*255).astype('uint8')).resize((im.width//4,im.height//4)).filter(ImageFilter.MinFilter(17)).filter(ImageFilter.MinFilter(5)).resize(im.size,Image.BILINEAR))>127
    Lm=Image.fromarray(np.where(A,L,140).clip(0,255).astype('uint8')); loc=np.asarray(Lm.filter(ImageFilter.GaussianBlur(9*S))).astype(float)
    sm=np.asarray(Lm.filter(ImageFilter.GaussianBlur(.55*S))).astype(float)
    m=((loc-sm)>26)&inner
    return Image.fromarray((m*255).astype('uint8')).filter(ImageFilter.GaussianBlur(S*.35)).point(lambda v:255 if v>115 else 0)
if __name__=='__main__':
    S=Image.new('RGB',(11*200,3*200+0+300),(20,17,14))
    for i,r in enumerate(RUNES):
        im=spr('rune/%s_rune'%r); x,y=i%11*200,i//11*200; S.paste(im.resize((98,98)),(x,y+50),im.resize((98,98))); m=rune_mask(r); m.thumbnail((98,98),Image.LANCZOS); S.paste((230,180,80),(x+100,y+50),m)
    for i,p in enumerate(['shard/mote_of_anguish','shard/mote_of_pain','shard/mote_of_hatred','shard/mote_of_terror','shard/mote_of_destruction','shard/talics_anguish','shard/korlics_pain','shard/madawcs_ire','shard/bulkathos_nightmare','shard/worusks_end','body_part/fang','body_part/horn','body_part/eye','body_part/brain','gem/perfect_skull','key/mephisto_key','quest/token_of_absolution','gem/perfect_topaz','gem/perfect_emerald']):
        im=spr(p); im.thumbnail((110,200)); S.paste(im,(i*114,640),im)
    S.save(W+'/glyphs.png')
