"""Skorbis QoL Bundle - the sign for gold on the ground (Label Signs): our ring with two piles of coins.
    python gold.py <mod folder>/hd/global/ui/panel/skorbisqol     puts it into the finished signs.sprite + signs.lowend.sprite, last cell"""
import struct,sys
from PIL import Image,ImageDraw
GOLD=(255,200,60); SIDE=(176,122,22); DARK=(18,16,14); CELL,COLS,INDEX=96,12,311
def sign(k=8):
    im=Image.new('RGBA',(CELL*k,)*2); d=ImageDraw.Draw(im); c=CELL*k/2
    d.ellipse([c-38*k]*2+[c+38*k]*2,fill=GOLD+(255,)); d.ellipse([c-33.5*k]*2+[c+33.5*k]*2,fill=(0,0,0,0))
    def coin(x,y,rx=12.5,ry=5.2,h=5.6):
        X,Y,RX,RY,H=[v*k for v in(x,y,rx,ry,h)]; e=1.1*k
        d.ellipse((X-RX-e,Y-RY+H-e,X+RX+e,Y+RY+H+e),fill=DARK+(255,)); d.ellipse((X-RX,Y-RY+H,X+RX,Y+RY+H),fill=SIDE+(255,)); d.rectangle((X-RX,Y,X+RX,Y+H),fill=SIDE+(255,))
        d.ellipse((X-RX-e*.6,Y-RY-e*.6,X+RX+e*.6,Y+RY+e*.6),fill=DARK+(255,)); d.ellipse((X-RX,Y-RY,X+RX,Y+RY),fill=GOLD+(255,))
    for i in range(4): coin(37.5,60-i*7)
    for i in range(2): coin(60.5,61.5-i*7)
    return im
if __name__=='__main__':
    for name,cell in(('signs.sprite',CELL),('signs.lowend.sprite',CELL//2)):
        path=sys.argv[1]+'/'+name; b=open(path,'rb').read(); w,h=struct.unpack('<II',b[8:16]); assert len(b)==40+w*h*4 and w==COLS*cell and h==26*cell
        im=Image.frombytes('RGBA',(w,h),b[40:]); at=(INDEX%COLS*cell,INDEX//COLS*cell)
        im.paste(sign().resize((cell,cell),Image.LANCZOS),at); open(path,'wb').write(b[:40]+im.tobytes()); print(path,at)
