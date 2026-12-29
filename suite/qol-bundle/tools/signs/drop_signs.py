"""The signs for uniques (star) and sets (six-armed star) with light and shadow, drawn here. Models: the map icons of Diablo III.
Colours = the game's own text colours (_profilehd.json): FontColorGoldYellow, FontColorGreen, FontColorOrange (runes)."""
import math
from PIL import Image,ImageDraw
N=320; K=4; GOLD=(199,179,119); GREEN=(0,252,0); ORANGE=(255,168,0)
def shade(c,f): return tuple(round(v*f) if f<=1 else round(v+(255-v)*(f-1)) for v in c)+(255,)
def canvas(): return Image.new('RGBA',(N*K,N*K))
def done(im): return im.resize((N,N),Image.LANCZOS)
def light(nx,ny): return (-nx*.45-ny*.89)            # light from the top, a little from the left: -1 .. 1
def facet(d,col,pts,nx,ny,lo=.62,hi=1.50): f=(light(nx,ny)+1)/2; d.polygon(pts,fill=shade(col,lo+(hi-lo)*f))
def star3(col=GOLD,R=104,q=.54):
    im=canvas(); d=ImageDraw.Draw(im); c=N*K/2; cy=c+5*K
    P=lambda r,i:(c+r*K*math.sin(math.pi*i/5),cy-r*K*math.cos(math.pi*i/5))
    rim=[P(R if i%2==0 else R*q,i) for i in range(10)]; d.polygon(rim,fill=shade(col,.36))
    r=R-10
    for i in range(10):                               # each arm: two sides that meet on a ridge
        a,b=P(r if i%2==0 else r*q,i),P(r*q if i%2==0 else r,i+1)
        t=math.pi*(i+.5)/5; s=1 if i%2==0 else -1; t2=t+s*.95
        facet(d,col,[(c,cy),a,b],math.sin(t2),-math.cos(t2))
    return done(im)
def set3(col=GREEN,R=98):
    im=canvas(); d=ImageDraw.Draw(im); c=N*K/2
    def arm(i): t=math.radians(30+60*i); ux,uy=math.sin(t),-math.cos(t); return (lambda r,w:(c+(ux*r-uy*w)*K,c+(uy*r+ux*w)*K)),ux,uy
    for i in range(6): q,_,_=arm(i); d.polygon([q(0,-13),q(R-6,-33),q(R,-26),q(R,26),q(R-6,33),q(0,13)],fill=shade(col,.34))
    for i in range(6):
        q,ux,uy=arm(i); e=R-10
        facet(d,col,[q(4,-8),q(e,-25),q(e-14,-11),q(8,0)],uy,-ux,.55,1.5); facet(d,col,[q(4,8),q(e,25),q(e-14,11),q(8,0)],-uy,ux,.55,1.5)
        facet(d,col,[q(e,-25),q(e,25),q(e-14,11),q(e-14,-11)],ux,uy,.55,1.5); d.polygon([q(4,0),q(e-14,-11),q(e-14,11)],fill=shade(col,.93))
    d.ellipse((c-11*K,c-11*K,c+11*K,c+11*K),fill=shade(col,.93))
    return done(im)
