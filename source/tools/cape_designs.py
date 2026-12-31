"""Draws the four capes every member may wear (Eclipse, Aurora, Royal, Crimson; author 2026-12-31) and writes their atlases,
originx_<name>_2048x1024.png, into the given folder. All drawn here, no game art.
Atlas = the classic 64x32 cape picture x32: the side seen from behind is x 32..352, y 32..544; the edges and the inside
are the same cloth, darker.
usage: python tools/cape_designs.py <out dir>
"""
import sys
from pathlib import Path
import numpy as np, math
from PIL import Image, ImageDraw, ImageFilter
W,H=640,1024
def hx(s): s=s.lstrip('#'); return np.array([int(s[i:i+2],16) for i in (0,2,4)],float)
Y,X=np.mgrid[0:H,0:W].astype(float)
rng=np.random.default_rng(5)
def noise(sc,seed,oct=5):
    r=np.random.default_rng(seed); out=np.zeros((H,W)); a=1
    for o in range(oct):
        n=max(2,int(sc*2**o)); g=r.random((int(n*1.6)+2,n+2)).astype(np.float32)
        out+=a*np.asarray(Image.fromarray(g).resize((W,H),Image.BICUBIC)); a*=.5
    out-=out.min(); return out/out.max()
def ramp(v,stops):
    v=np.clip(v,0,1); p=[s[0] for s in stops]; c=np.array([hx(s[1]) for s in stops])
    return np.stack([np.interp(v,p,c[:,k]) for k in range(3)],-1)
def save(a): return Image.fromarray(np.clip(a,0,255).astype('uint8'))

def eclipse():
    cx,cy,R=W/2,H*.40,176; d=np.hypot(X-cx,Y-cy); th=np.arctan2(Y-cy,X-cx)
    a=ramp(Y/H,[(0,'#05060c'),(.55,'#0a0d1c'),(1,'#131a35')])
    ray=.55+.45*np.sin(th*9+noise(3,1)*5)*np.sin(th*4-1)
    glow=np.exp(-np.clip(d-R,0,None)/95)*(.55+.6*ray)+np.exp(-np.abs(d-R)/9)*1.25
    glow*=.75+.45*np.cos(th+math.pi/3.2)
    col=ramp(np.clip(glow/1.6,0,1),[(0,'#000000'),(.35,'#3a4fd6'),(.7,'#9fc4ff'),(1,'#ffffff')])
    a=a+col*np.clip(glow,0,1.3)[...,None]
    dx,dy=X-(cx+R*math.cos(-math.pi/3.2)),Y-(cy+R*math.sin(-math.pi/3.2)); q=np.hypot(dx,dy)
    fl=np.exp(-q/26)*1.6+np.exp(-np.abs(dy)/2.6-np.abs(dx)/85)+np.exp(-np.abs(dx)/2.6-np.abs(dy)/60)*.8
    m=np.clip((R-2-d)/3,0,1)[...,None]; a=a*(1-m)+hx('#04050a')*m
    a=a+fl[...,None]*np.array([235,242,255])
    for _ in range(150):
        x,y=rng.integers(0,W),rng.integers(0,H)
        if math.hypot(x-cx,y-cy)>R+50: a[y:y+2,x:x+2]+=rng.uniform(40,190)
    return save(a)
def aurora():
    a=ramp(Y/H,[(0,'#050a1a'),(.5,'#0a1c36'),(1,'#123a52')])
    for k,(c1,base,amp,ln) in enumerate([('#29f0a4',.52,60,330),('#37b7ff',.40,75,300),('#a259ff',.60,50,250)]):
        w=base*H+amp*np.sin(X/W*4.2+k*2.1)+amp*.5*np.sin(X/W*10+k)
        up=w-Y; body=np.where(up>0,np.exp(-up/ln),np.exp(up/16))
        st=.45+.75*np.asarray(Image.fromarray(np.random.default_rng(20+k).random((1,46)).astype(np.float32)).resize((W,1),Image.BICUBIC))
        a=a+hx(c1)*(body*st*.72)[...,None]
    for _ in range(130): x,y=rng.integers(0,W),rng.integers(0,int(H*.6)); a[y:y+2,x:x+2]+=rng.uniform(40,200)
    for base,amp,seed,c,rim in [(770,150,31,'#0d2840',26),(860,110,37,'#081a2c',14),(945,60,41,'#040c18',6)]:
        r=np.random.default_rng(seed); y=np.zeros(W); a0=amp
        for o in range(6):   # peaks upon peaks
            n=3*2**o+2; y+=a0*np.interp(np.arange(W),np.linspace(-20,W+20,n),r.random(n)); a0*=.46
        top=(base-(y-y.mean()))[None,:]; m=Y>top
        a[m]=(hx(c)+rim*np.exp(-(Y-top)/60)[...,None]*np.array([.3,1.1,1.2]))[m]
    return save(a)

GOLD=[(0,'#6b4212'),(.35,'#c98f2c'),(.55,'#ffe9a6'),(.75,'#d9a23c'),(1,'#7d5118')]
def gold(mask,base):   # raised thread: light from the upper left
    m=np.asarray(mask,float)/255; b=np.asarray(mask.filter(ImageFilter.GaussianBlur(5)),float)/255
    gy,gx=np.gradient(b); sh=np.clip(.52-(gx+gy)*9,0,1); g=ramp(sh*.75+.25*((X+Y*1.3)%14/14),GOLD)
    dr=np.asarray(mask.filter(ImageFilter.GaussianBlur(9)),float)/255; base=base*(1-.55*np.roll(np.roll(dr,9,0),6,1))[...,None]
    return base*(1-m[...,None])+g*m[...,None]
def cloth(c1,c2,seed):
    a=ramp(Y/H,[(0,c1),(1,c2)]); weave=((X.astype(int)//3+Y.astype(int)//3)%2)*3.0; f=noise(3,seed,3); return a+weave[...,None]+((f-.5)*14)[...,None]
class M:
    def __init__(s): s.im=Image.new('L',(W*2,H*2),0); s.d=ImageDraw.Draw(s.im)
    def poly(s,p,v=255,both=True):
        for f in ((0,1) if both else (0,)): s.d.polygon([((W-x if f else x)*2,y*2) for x,y in p],fill=v)
    def line(s,p,w,v=255,both=True):
        for f in ((0,1) if both else (0,)):
            q=[((W-x if f else x)*2,y*2) for x,y in p]; s.d.line(q,fill=v,width=int(w*2),joint='curve')
            for x,y in (q[0],q[-1]): s.d.ellipse((x-w,y-w,x+w,y+w),fill=v)
    def out(s): return s.im.resize((W,H),Image.LANCZOS)
def bez(a,b,c,d,n=30): return [tuple((1-t)**3*a[i]+3*(1-t)**2*t*b[i]+3*(1-t)*t*t*c[i]+t**3*d[i] for i in (0,1)) for t in np.linspace(0,1,n)]
def frame(m):
    for o,w in ((26,9),(46,3)): m.line([(o,o),(W-o,o),(W-o,H-o),(o,H-o),(o,o)],w,both=False)
    for y in (46,H-46):
        s=1 if y<H/2 else -1; m.poly([(46,y),(130,y),(46,y+84*s)]); m.poly([(62,y+12*s),(100,y+12*s),(62,y+50*s)],0)
def wings(m,cx,cy,n=7):
    for i in range(n):
        t=i/(n-1); L=250-95*t; an=math.radians(-62+82*t); x0,y0=cx-26-6*i,cy-40+22*i
        x1,y1=x0-L*math.cos(an),y0+L*math.sin(an); nx,ny=math.sin(an),math.cos(an); w=19-3*t
        up=bez((x0,y0),(x0-L*.3*math.cos(an)-nx*w,y0+L*.3*math.sin(an)-ny*w),(x0-L*.8*math.cos(an)-nx*w,y0+L*.8*math.sin(an)-ny*w),(x1,y1))
        dn=bez((x1,y1),(x0-L*.7*math.cos(an)+nx*w,y0+L*.7*math.sin(an)+ny*w),(x0-L*.3*math.cos(an)+nx*w,y0+L*.3*math.sin(an)+ny*w),(x0,y0))
        m.poly(up+dn); m.line([(x0,y0),(x0-L*.8*math.cos(an),y0+L*.8*math.sin(an))],1.6,0)
def royal():
    a=cloth('#0d0e13','#15161f',2); m=M(); frame(m); cx,cy=W/2,470; wings(m,cx,cy)
    m.poly([(cx-24,cy-90),(cx-24,cy+230),(cx,cy+300),(cx,cy-90)],0); m.poly([(cx-15,cy-84),(cx-15,cy+222),(cx,cy+276),(cx,cy-84)]); m.line([(cx,cy-60),(cx,cy+210)],2.2,0,False)
    m.poly([(cx-92,cy-116),(cx-70,cy-98),(cx,cy-92),(cx,cy-120),(cx-66,cy-124)]); m.poly([(cx-10,cy-120),(cx-10,cy-196),(cx,cy-196),(cx,cy-120)])
    m.d.ellipse(((cx-19)*2,(cy-228)*2,(cx+19)*2,(cy-190)*2),fill=255); m.d.ellipse(((cx-8)*2,(cy-217)*2,(cx+8)*2,(cy-201)*2),fill=0)
    for y in (cy+345,): m.poly([(cx-16,y),(cx,y-24),(cx,y+24)]); m.line(bez((cx-34,y),(cx-80,y-34),(cx-130,y+30),(cx-178,y-8)),4)
    return save(gold(m.out(),a))
def crimson():
    a=cloth('#5d0a14','#2a050b',4); m=M(); frame(m); cx,cy=W/2,455
    for i in range(24):   # a sun
        an=math.radians(i*15); r0,r1=132,212 if i%2==0 else 176; w=math.radians(4.6)
        m.poly([(cx+r0*math.cos(an-w),cy+r0*math.sin(an-w)),(cx+r1*math.cos(an),cy+r1*math.sin(an)),(cx+r0*math.cos(an+w),cy+r0*math.sin(an+w))],both=False)
    for r,w in ((122,9),(104,3)): m.d.ellipse(((cx-r)*2,(cy-r)*2,(cx+r)*2,(cy+r)*2),outline=255,width=w*2)
    m.poly(bez((cx,cy-86),(cx-10,cy-20),(cx-20,cy-10),(cx-86,cy))+bez((cx-86,cy),(cx-20,cy+10),(cx-10,cy+20),(cx,cy+86)))
    for y,s in ((cy+300,1),(cy-300,-1)): m.line(bez((cx-14,y),(cx-70,y-46*s),(cx-120,y+46*s),(cx-190,y)),5); m.poly([(cx-13,y),(cx,y-20),(cx,y+20)])
    return save(gold(m.out(),a))


def atlas(art):
    k = 32
    face = art.resize((10 * k, 16 * k), Image.LANCZOS)
    f = np.asarray(face, float)
    out = np.zeros((1024, 2048, 4))
    def put(x, y, part):
        h, w = part.shape[:2]
        out[y * k:y * k + h, x * k:x * k + w, :3] = part
        out[y * k:y * k + h, x * k:x * k + w, 3] = 255
    edge = lambda strip: np.repeat(strip, k, 1)
    put(1, 1, f)
    put(0, 1, edge(f[:, 2:3]) * .75)
    put(11, 1, edge(f[:, -3:-2]) * .75)
    put(1, 0, np.repeat(f[2:3], k, 0) * .8)
    put(11, 0, np.repeat(f[-3:-2], k, 0) * .6)
    # inside: the cloth's own colours from top to bottom, no picture
    rows = np.median(f, 1, keepdims=True)
    y = np.arange(16 * k); smooth = np.stack([np.polyval(np.polyfit(y, rows[:, 0, c], 2), y) for c in range(3)], -1)[:, None]
    put(12, 1, np.repeat(smooth, 10 * k, 1) * .7)
    return Image.fromarray(np.clip(out, 0, 255).astype('uint8'), 'RGBA')


if __name__ == '__main__':
    where = Path(sys.argv[1])
    for name, draw in (('eclipse', eclipse), ('aurora', aurora), ('royal', royal), ('crimson', crimson)):
        rng = np.random.default_rng(5)
        atlas(draw()).save(where / f'originx_{name}_2048x1024.png', optimize=True)
