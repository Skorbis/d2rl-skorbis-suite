"""The skull of our Monster HUD: read from the frame art, cut out and coloured (gen_monster_frames.py, boss_skull.py)."""
import os, struct
import numpy as np
from PIL import Image, ImageFilter
P=os.path.join(os.path.dirname(os.path.abspath(__file__)),'../d2rmm/hd/global/ui/panel/skorbis/monsterframe_')
def hud(n):
    d=open(P+n+'.sprite','rb').read(); w,h=struct.unpack('<II',d[8:16]); im=Image.frombytes('RGBA',(w,h),d[40:40+w*h*4]); return im
def hud_skull(col,size):   # the skull of our Monster HUD, cut out of the frame, in a colour
    im=hud('unique_skull').resize((240,320),Image.LANCZOS); a=np.asarray(im).astype(float); L=a[...,:3].max(2)
    m=Image.fromarray(((L>62)*255).astype('uint8')).filter(ImageFilter.MaxFilter(15)).filter(ImageFilter.MinFilter(15)); m=np.asarray(m)>0
    y,x=np.mgrid[0:320,0:240]; m&=(((x-120)/101)**2+((y-118)/112)**2<1)|((abs(x-120)<62)&(y>150)&(y<302)); eyes=(y>130)&(y<236)&(abs(x-120)<92); m|=eyes&(((x-120)/98)**2+((y-140)/118)**2<1)
    M=Image.fromarray((m*255).astype('uint8')).filter(ImageFilter.GaussianBlur(2)); t_=(L/215)[...,None]; c=np.array(col,float); o=c*np.clip(t_*1.05,0,1)+(255-c)*np.clip(t_-.72,0,1)*1.3
    s=Image.fromarray(np.dstack([o.clip(0,255),np.asarray(M)]).astype('uint8'),'RGBA'); b=Image.new('RGBA',(300,380)); b.paste(s,(30,30)); e=b.getchannel('A')
    for _ in range(3): e=e.filter(ImageFilter.MaxFilter(9))
    k=Image.new('RGBA',b.size,(12,6,4,255)); k.putalpha(e); k.alpha_composite(b); z=size*1.18/320; return k.resize((round(300*z),round(380*z)),Image.LANCZOS)
