"""The modules' pictures in the menu (the author chose Minecraft's look, 2026-12-27), on a 32 x 32 grid.

GAME: the game's own pictures, [item, x, y, size], read from the player's Minecraft while it runs (their texture packs
too), so none of the game's art is in this repository. ART: our own pixels, drawn over them. A module has one of the two
or both. tools/make_module_pictures.py turns this into ModulePictures.h.
"""
import math
W=H=32
K=(13,17,31,255); WHITE=(240,245,255,255); GREY=(170,182,206,255); DARK=(58,68,98,255); BLUE=(96,176,255,255); DEEP=(38,92,190,255)
RED=(238,72,76,255); DRED=(158,34,50,255); YELLOW=(255,212,72,255); ORANGE=(255,152,56,255); GREEN=(92,216,112,255); DGREEN=(38,140,72,255); SKIN=(238,186,146,255); SKIN2=(208,150,112,255); HAIR=(52,40,44,255)
FONT={'0':"01110 10001 10011 10101 11001 10001 01110",'1':"00100 01100 00100 00100 00100 00100 01110",'2':"01110 10001 00001 00110 01000 10001 11111",'3':"01110 10001 00001 00110 00001 10001 01110",'4':"00011 00101 01001 10001 11111 00001 00001",'5':"11111 10000 11110 00001 00001 10001 01110",'6':"00110 01000 10000 11110 10001 10001 01110",'7':"11111 10001 00001 00010 00100 00100 00100",'8':"01110 10001 10001 01110 10001 10001 01110",'9':"01110 10001 10001 01111 00001 00010 01100",
'W':"10001 10001 10001 10101 10101 11011 10001",'A':"01110 10001 10001 11111 10001 10001 10001",'S':"01111 10000 10000 01110 00001 00001 11110",'D':"11110 10001 10001 10001 10001 10001 11110",'F':"11111 10000 10000 11110 10000 10000 10000",'P':"11110 10001 10001 11110 10000 10000 10000",'x':"00000 00000 10001 01010 00100 01010 10001",'N':"10001 11001 10101 10011 10001 10001 10001",'i':"010 000 010 010 010 010 010",'c':"0000 0000 0111 1000 1000 1000 0111",'k':"1000 1000 1001 1010 1100 1010 1001",'/':"00001 00001 00010 00100 01000 10000 10000",'X':"10001 01010 00100 00100 01010 10001 10001"}
class P:
    def __init__(s): s.p={}
    def set(s,x,y,c):
        if 0<=x<W and 0<=y<H: s.p[(x,y)]=c
    def rect(s,x0,y0,x1,y1,c):
        for y in range(y0,y1+1):
            for x in range(x0,x1+1): s.set(x,y,c)
        return s
    def frame(s,x0,y0,x1,y1,c,t=1): return s.rect(x0,y0,x1,y0+t-1,c).rect(x0,y1-t+1,x1,y1,c).rect(x0,y0,x0+t-1,y1,c).rect(x1-t+1,y0,x1,y1,c)
    def text(s,t,x,y,c,shadow=None,k=1,gap=1):
        for ch in t:
            rows=FONT[ch].split()
            for pas in ((1,shadow),(0,c)) if shadow else ((0,c),):
                for j,r in enumerate(rows):
                    for i,b in enumerate(r):
                        if b=='1': s.rect(x+i*k+pas[0]*k,y+j*k+pas[0]*k,x+i*k+pas[0]*k+k-1,y+j*k+pas[0]*k+k-1,pas[1])
            x+=(len(rows[0])+gap)*k
        return s
    def rows(s,x,y,art,pal,k=1):
        for j,r in enumerate(art):
            for i,ch in enumerate(r):
                if ch in pal: s.rect(x+i*k,y+j*k,x+i*k+k-1,y+j*k+k-1,pal[ch])
        return s
    def shape(s,f,c):
        for y in range(H):
            for x in range(W):
                if f(x+.5,y+.5): s.set(x,y,c(x,y) if callable(c) else c)
        return s
    def line(s,x0,y0,x1,y1,c,t=1.0):
        d=math.hypot(x1-x0,y1-y0) or 1
        def near(x,y):
            u=max(0,min(1,((x-x0)*(x1-x0)+(y-y0)*(y1-y0))/d/d)); return math.hypot(x-x0-u*(x1-x0),y-y0-u*(y1-y0))<=t
        return s.shape(near,c)
    def rim(s,c=K,diag=True):   # a dark edge around what is drawn, so it stands out on any background
        q=dict(s.p)
        for (x,y) in list(s.p):
            for dx in (-1,0,1):
                for dy in (-1,0,1):
                    if (dx or dy) and (diag or not(dx and dy)) and (x+dx,y+dy) not in s.p and 0<=x+dx<W and 0<=y+dy<H: q[(x+dx,y+dy)]=c
        s.p=q; return s
    def over(s,o): s.p.update(o.p); return s
def key(p,x,y,w,h,face,low,top=WHITE):   # a keyboard key seen from the front
    p.rect(x+1,y,x+w-2,y+h-1,K).rect(x,y+1,x+w-1,y+h-2,K); p.rect(x+1,y+1,x+w-2,y+h-5,face).rect(x+1,y+h-4,x+w-2,y+h-2,low).rect(x+2,y+1,x+w-3,y+1,top); return p
FACE=(226,232,244,255); LOW=(140,152,180,255)
def person(x=8,y=0):   # OriginX's own figure: blue hoodie, dark trousers, white shoes
    p=P(); h2=(74,58,60,255); B=(64,140,236,255); B2=(44,104,196,255); T=(56,62,86,255); T2=(44,50,72,255)
    p.rect(x+4,y,x+11,y+7,SKIN).rect(x+4,y,x+11,y+1,HAIR).rect(x+4,y+2,x+4,y+4,HAIR).rect(x+11,y+2,x+11,y+4,HAIR).rect(x+6,y+2,x+7,y+2,HAIR).set(x+9,y+2,HAIR)
    for i in (5,6): p.set(x+i,y,h2)
    p.set(x+5,y+4,WHITE); p.set(x+6,y+4,DEEP); p.set(x+9,y+4,DEEP); p.set(x+10,y+4,WHITE); p.rect(x+7,y+6,x+8,y+6,SKIN2)
    p.rect(x+4,y+8,x+11,y+19,B).rect(x+7,y+8,x+8,y+19,B2).rect(x+5,y+8,x+10,y+8,WHITE).rect(x+5,y+15,x+6,y+17,B2).rect(x+9,y+15,x+10,y+17,B2)
    for a in (0,12): p.rect(x+a,y+8,x+a+3,y+16,B).rect(x+a,y+17,x+a+3,y+19,SKIN).rect(x+a+(0 if a==0 else 3),y+8,x+a+(0 if a==0 else 3),y+16,B2)
    p.rect(x+4,y+20,x+7,y+31,T).rect(x+8,y+20,x+11,y+31,T2).rect(x+4,y+29,x+7,y+31,WHITE).rect(x+8,y+29,x+11,y+31,GREY); return p
def head(x,y,k=1):
    q=person(0,0); p=P()
    for (a,b),c in q.p.items():
        if b<8: p.rect(x+(a-4)*k,y+b*k,x+(a-4)*k+k-1,y+b*k+k-1,c)
    return p
def mouse(x,y,left,body=FACE,low=LOW):
    p=P(); rows=["...aaaaaaaa...","..aaaaaaaaaa..",".aaaaaaaaaaaa.",".aaaaaaaaaaaa.","aaaaaaaaaaaaaa","aaaaaaaaaaaaaa","aaaaaaaaaaaaaa","aaaaaaaaaaaaaa","aaaaaaaaaaaaaa","aaaaaaaaaaaaaa","aaaaaaaaaaaaaa","aaaaaaaaaaaaaa","aaaaaaaaaaaaaa","aaaaaaaaaaaaaa","aaaaaaaaaaaaaa","aaaaaaaaaaaaaa","aaaaaaaaaaaaaa",".aaaaaaaaaaaa.",".aaaaaaaaaaaa.","..bbbbbbbbbb..","...bbbbbbbb..."]
    p.rows(x,y,rows,{'a':body,'b':low})
    for (a,b) in list(p.p):
        if a<x+6 and b<y+9: p.p[(a,b)]=left
        if a in (x+12,x+13) and b>y+9: p.p[(a,b)]=low
    p.rect(x,y+9,x+13,y+9,K).rect(x+6,y,x+7,y+9,K).rect(x+6,y+3,x+7,y+6,BLUE); return p.rim()
def iso(cx,cy,w,h,top,left,right,edge=None):   # a box seen like the game's inventory blocks
    p=P(); q=w/2
    def f(x,y):
        dx=(x-cx)/w; dy=(y-cy)/q
        if abs(dx)+abs(dy)<=1: return top
        if -1<=dx<0 and abs(dx)+dy<=1+h/q and dy>0: return left
        if 0<=dx<=1 and abs(dx)+dy<=1+h/q and dy>0: return right
    for y in range(H):
        for x in range(W):
            c=f(x+.5,y+.5)
            if c: p.set(x,y,c(x,y) if callable(c) else c)
    return p
def tone(a,b,n=5):   # two shades in a fixed scatter
    return lambda x,y: a if (x*7+y*13+(x*y)%5)%n else b
ART={}; GAME={}   # GAME: [picture, x, y, size, alpha, under/over our pixels]
def count(t): 
    w=sum(len(FONT[c].split()[0])+1 for c in t); return P().text(t,32-w-0,23,WHITE,(44,48,66,255))
# --- HUD
p=P(); key(p,11,1,10,15,BLUE,DEEP,(176,220,255,255)); [key(p,x,17,10,15,FACE,LOW) for x in (0,11,22)]
p.text('W',14,4,WHITE).text('A',3,20,K).text('S',14,20,K).text('D',25,20,K); ART['Keystrokes']=p
p=mouse(11,8,BLUE); 
for a in ((3,12,7,13),(5,4,9,8),(13,1,13,5)): p.over(P().line(*a,YELLOW,.9))
ART['CPS']=p
GAME['Armor']=[['diamond_chestplate',0,0,32]]
GAME['Arrows']=[['arrow',0,-2,32]]; ART['Arrows']=count('64')
def gauge():
    p=P()
    for y in range(H):
        for x in range(W):
            X,Y=x+.5,y+.5; r=math.hypot(X-16,Y-17); a=math.degrees(math.atan2(17-Y,16-X)); a=a+360 if a<-90 else a
            if 9.6<=r<=14.6 and -12<=a<=192: p.set(x,y,RED if a<48 else ORANGE if a<88 else YELLOW if a<120 else GREEN)
    p.rim(); p.over(P().line(16,17,23,10,WHITE,1.3).rim()); p.over(P().shape(lambda x,y:math.hypot(x-16,y-17)<=2.6,WHITE).rim()); return p
p=gauge(); q=P().text('FPS',8,23,WHITE).rim(); ART['FPS']=p.over(q)
GAME['Resources']=[['iron_ingot',0,0,16],['gold_ingot',16,0,16],['diamond',0,16,16],['emerald',16,16,16]]
p=P(); [p.over(P().rect(2+i*7,26-5-i*6,7+i*7,28,GREEN).rect(6+i*7,26-5-i*6,7+i*7,28,DGREEN).rect(2+i*7,26-5-i*6,7+i*7,26-5-i*6,(190,255,196,255))) for i in range(4)]; ART['Ping']=p.rim()
def panel(x0,y0,x1,y1,c=(30,38,66,255),e=(120,138,184,255)): return P().rect(x0+1,y0,x1-1,y1,e).rect(x0,y0+1,x1,y1-1,e).rect(x0+1,y0+1,x1-1,y1-1,c)
p=panel(1,2,30,29); [p.rect(5,6+i*6,8,9+i*6,c).rect(11,7+i*6,11+l,8+i*6,WHITE) for i,(c,l) in enumerate(((GREEN,14),(BLUE,10),(YELLOW,15),(RED,8)))]; ART['FeatureList']=p.rim()
p=panel(0,1,31,30)
for i,l in enumerate((9,7,10)):
    y=3+i*9; p.over(head(3,y,1)); p.rect(13,y+3,13+l,y+4,WHITE); [p.rect(25+j*2,y+6-j*2,25+j*2,y+7,GREEN) for j in range(3)]
ART['TabList']=p.rim()
GAME['DayTimer']=[['clock',0,0,32]]
GAME['Coordinates']=[['compass',0,0,32]]
p=key(P(),1,3,30,27,FACE,LOW); p.text('F3',5,8,K,k=2); ART['DebugMenu']=p
GAME['BlockDetails']=[['diamond_ore',0,0,32]]
def badge(ch,c): 
    p=P().shape(lambda x,y:math.hypot(x-24.5,y-24.5)<=6.7,c).rim(); return p
p=badge('i',(60,140,240,255)); p.rect(24,20,25,21,WHITE).rect(24,23,25,28,WHITE); ART['BlockDetails']=p
heart=[".hh...hh.","hwwh.hrrh","hwrrhrrrh","hrrrrrrrh","hrrrrrrdh",".hrrrrdh.","..hrrdh..","...hdh...","....h...."]
p=P()
for i,c in enumerate(((238,72,76,255),(214,50,62,255),(170,36,52,255))):
    g=P(); L=7-i*1; 
    for (x,y,dx,dy) in ((i,i,1,1),(31-i,i,-1,1),(i,31-i,1,-1),(31-i,31-i,-1,-1)):
        for t in range(9-i): g.set(x+dx*t,y,c); g.set(x,y+dy*t,c)
    p.over(g)
p.rows(7,7,heart,{'h':K,'r':RED,'w':(255,196,196,255),'d':DRED},2); ART['HealthWarning']=p
p=P().shape(lambda x,y:math.hypot(x-16,y-18.5)<=12.4,BLUE).shape(lambda x,y:math.hypot(x-16,y-18.5)<=9.6,WHITE).rect(13,1,18,3,GREY).rect(15,4,16,6,GREY).line(25.5,7.5,27,6,GREY,1.4); p.rim()
for a in range(12): x,y=16+8*math.cos(a*math.pi/6),18.5+8*math.sin(a*math.pi/6); p.set(int(x),int(y),DARK)
p.over(P().line(16,18.5,16,12.5,K,.9)).over(P().line(16,18.5,20.5,21,RED,.9)); ART['Timer']=p
GAME['ItemCounter']=[['cobblestone',1,-2,30]]; ART['ItemCounter']=count('64')
def swatch(x,y,n,kind):
    p=P(); 
    pal={'grass':((104,176,72,255),(84,152,58,255),(128,200,92,255)),'brick':((176,92,74,255),(214,196,180,255),(150,72,58,255)),'gem':((92,214,214,255),(60,170,184,255),(196,250,244,255))}[kind]
    for j in range(n):
        for i in range(n):
            u,v=i//2,j//2
            if kind=='brick': c=pal[1] if (j%6)>=5 or ((i+(j//6%2)*5)%10)==9 else (pal[0] if (u*3+v)%5 else pal[2])
            elif kind=='gem': c=pal[2] if (u-v)%6==0 else pal[1] if (u+v)%4==0 else pal[0]
            else: c=pal[(u*5+v*7+u*v)%3]
            p.set(x+i,y+j,c)
    return p.rim()
p=swatch(12,1,18,'gem'); p.over(swatch(7,7,18,'brick')); p.over(swatch(1,13,18,'grass')); ART['Textures']=p
p=panel(0,6,31,25); p.over(swatch(4,10,12,'grass')); p.rect(19,11,28,12,WHITE).rect(19,15,26,16,GREY).rect(19,19,24,20,GREY); ART['PackDisplay']=p.rim()
GAME['Minimap']=[['filled_map',0,0,32]]; 
p=P().rows(12,10,["....a....","...aaa...","...aaa...","..aaaaa..","..aaaaa..",".aaa.aaa.",".aa...aa."],{'a':WHITE},1).rim(); ART['Minimap']=p
GAME['Combo']=[['diamond_sword',0,0,32]]; ART['Combo']=P().text('x5',20,22,YELLOW,(92,62,8,255))
ART['PaperDoll']=person()
p=panel(1,1,30,30,(24,30,54,255))
for j in range(3):
    for i in range(3): p.rect(3+i*9,3+j*9,10+i*9,10+j*9,(62,74,112,255)).rect(3+i*9,3+j*9,10+i*9,3+j*9,(40,48,78,255)).rect(3+i*9,3+j*9,3+i*9,10+j*9,(40,48,78,255))
gem=["..aa..",".abba.","aabbca","aabcca",".accd.","..dd.."]
p.rows(4,4,gem,{'a':(120,240,236,255),'b':(220,255,252,255),'c':(72,200,206,255),'d':(36,140,160,255)}).rows(13,4,["..gb..",".rrrr.","rwrrrr","rrrrrd","rrrrdd",".rrdd."],{'g':GREEN,'b':(120,80,40,255),'r':RED,'w':(255,190,190,255),'d':DRED}).rows(22,13,["gggggg","gGggGg","bbgbbb","bBbbbb","bbbbBb","bbBbbb"],{'g':(112,190,80,255),'G':(80,150,56,255),'b':(140,98,68,255),'B':(112,76,52,255)}).rows(4,22,["....yy","...yyo","..yyo.",".yyo..","yyo...","yo...."],{'y':YELLOW,'o':ORANGE})
ART['InventoryHud']=p.rim()
GAME['PotionEffects']=[['potion_bottle_regeneration',0,0,32]]
p=P(); p.rect(4,3,27,22,(232,238,250,255)).rect(2,5,29,20,(232,238,250,255)).rect(3,4,28,21,(232,238,250,255)); p.rect(7,22,12,24,(232,238,250,255)).rect(7,25,10,26,(232,238,250,255)).rect(7,27,8,28,(232,238,250,255)); p.rim(); p.rect(6,8,12,9,ORANGE).rect(14,8,25,9,DARK).rect(6,12,22,13,DARK).rect(6,16,18,17,DARK); ART['JavaChat']=p
skull=["..aaaaaaaa..",".abbbbbbbba.","abbbbbbbbbba","abbbbbbbbbca","abkkbbbkkbca","abkkkbkkkbca","abkkkbkkkbca","abbkbbbkbcca","abbbbkbbbcca",".accbbbbcca.","..abkbkbka..","..abbbbbca..","...aaaaaa..."]
p=P().rows(0,1,skull,{'a':K,'b':(236,238,244,255),'c':(176,182,200,255),'k':(26,30,48,255)},2)
pin=P().shape(lambda x,y:math.hypot(x-25,y-19.5)<=5.4 or (y>19.5 and abs(x-25)<=(30.5-y)*.5),RED).rim().shape(lambda x,y:math.hypot(x-25,y-19.5)<=2.2,WHITE); ART['DeathCoords']=p.over(pin)
# --- seeing
GAME['BlockOutline']=[['grass_block',1,1,30]]
def wire(c,t=1.0):
    p=P(); A=(16,1.2); B=(29.6,8); C=(16,14.9); D=(2.4,8); h=15.6
    for a,b in ((A,B),(B,C),(C,D),(D,A),((B[0],B[1]),(B[0],B[1]+h)),((C[0],C[1]),(C[0],C[1]+h)),((D[0],D[1]),(D[0],D[1]+h)),((D[0],D[1]+h),(C[0],C[1]+h)),((C[0],C[1]+h),(B[0],B[1]+h))): p.line(*a,*b,c,t)
    return p
ART['BlockOutline']=wire(WHITE,1.0)
GAME['Zoom']=[['spyglass',0,0,32]]
GAME['Fullbright']=[['lantern',0,2,32]]; p=P()
for a in ((4,16,1,16),(27,16,30,16),(7,8,4,5),(24,8,27,5),(7,24,4,27),(24,24,27,27)): p.line(*[v+.5 for v in a],YELLOW,.95)
ART['Fullbright']=p
GAME['Nametag']=[['name_tag',0,0,32]]
p=head(8,14,2).rim(); pl=P().rect(3,1,28,11,(20,24,42,255)).text('Nick',5,3,WHITE); ART['Nick']=p.over(pl.rim((96,176,255,255)))
def ground():
    g=iso(16,17.5,14.6,5.5,tone((104,176,72,255),(84,152,58,255),4),tone((134,96,67,255),(112,78,54,255),4),tone((104,74,52,255),(86,60,42,255),4)); return g
p=ground(); Y=YELLOW
A=(16,10.4); B=(30.2,17.5); C=(16,24.6); D=(1.8,17.5)
for q in (A,B,C,D): p.line(q[0],q[1],q[0],q[1]-9,Y,.8)
for z in (0,9): [p.line(a[0],a[1]-z,b[0],b[1]-z,Y,.8) for a,b in ((A,B),(B,C),(C,D),(D,A))]
ART['ChunkBorder']=p
p=P()   # a small figure in its box: the red line at its eyes, the blue one the way it looks
p.rect(12,4,19,5,HAIR).rect(12,6,19,10,SKIN).rect(12,6,12,8,HAIR).rect(19,6,19,8,HAIR)
p.rect(12,11,19,19,(64,140,236,255)).rect(9,11,11,16,(44,104,196,255)).rect(20,11,22,16,(44,104,196,255)).rect(9,17,11,19,SKIN2).rect(20,17,22,19,SKIN2)
p.rect(12,20,15,26,(52,58,84,255)).rect(16,20,19,26,(40,45,68,255)).rect(12,27,15,28,WHITE).rect(16,27,19,28,WHITE)
p.frame(5,1,26,30,WHITE,2).rect(7,8,24,9,RED)
for i in range(4): p.rect(16+4*i,7-2*i if i else 7,19+4*i,8-2*i if i else 8,(120,200,255,255))
ART['Hitbox']=p
GAME['Lite']=[['feather',0,0,32]]; ART['Lite']=P().rows(19,17,["....aa....","...aaaa...","..aaaaaa..",".aaaaaaaa.","aaaaaaaaaa","...aaaa...","...aaaa...","...aaaa...","...aaaa...","...aaaa..."],{'a':GREEN}).rim()
GAME['HitEffect']=[['iron_sword',0,0,32]]; p=P()
star=["...a...","...a...","..aba..","aabbbaa","..aba..","...a...","...a..."]
p.rows(1,2,star,{'a':YELLOW,'b':WHITE}).rows(11,0,["..a..",".aba.","abbba",".aba.","..a.."],{'a':ORANGE,'b':WHITE}).rows(23,17,star,{'a':(120,210,255,255),'b':WHITE}).rows(18,25,["..a..",".aba.","abbba",".aba.","..a.."],{'a':(120,210,255,255),'b':WHITE}); ART['HitEffect']=p.rim()
def screen(x,y,w,h,sky,gr,e): return P().rect(x,y,x+w-1,y+h-1,e).rect(x+1,y+1,x+w-2,y+h-2,sky).rect(x+1,y+h-1-h//3,x+w-2,y+h-2,gr)
p=screen(10,2,21,15,(58,92,150,255),(56,96,62,255),(110,130,170,255)).rim(); p.over(screen(5,7,21,15,(74,126,196,255),(74,128,72,255),(160,180,214,255)).rim()); p.over(screen(0,12,21,15,(108,184,255,255),(104,176,72,255),WHITE).rim()); p.over(P().text('x2',21,24,GREEN).rim()); ART['FrameGen']=p
GAME['BlockAnimation']=[['grass_block',4,3,24]]; p=P()
for x,y,c in ((1,3,'g'),(27,1,'b'),(0,17,'b'),(28,14,'g'),(3,27,'b'),(25,27,'b'),(14,28,'g')): p.rect(x,y,x+2,y+2,(112,190,80,255) if c=='g' else (150,106,74,255))
ART['BlockAnimation']=p.rim()
p=P()
for y,x0,a in ((8,9,1),(11,3,0),(14,7,1),(17,1,0),(20,6,1),(23,3,0),(26,10,1)):
    p.rect(x0,y-1,20,y,[WHITE,(150,206,255,255)][a])
def ball(x,y): return math.hypot(x-21,y-16.5)<=9.6
p.shape(ball,lambda x,y:(190,226,255,255) if math.hypot(x-17.5,y-12.5)<=3 else (56,120,220,255) if math.hypot(x-19,y-14)>8.2 else BLUE); ART['MotionBlur']=p.rim()
p=P().rect(3,6,28,25,WHITE); p.rect(5,8,26,23,(108,184,255,255)); 
p.shape(lambda x,y:5<=x<27 and 8<=y<24 and y>19-3.2*math.exp(-((x-10)/3.5)**2)-5*math.exp(-((x-20)/4)**2),(104,176,72,255)); p.rim()
ar=P().line(1.5,16,30.5,16,YELLOW,1.2)
for s in (1,-1): ar.line(16+s*14.5,16,16+s*10.5,12,YELLOW,1.2).line(16+s*14.5,16,16+s*10.5,20,YELLOW,1.2)
ART['FovChanger']=p.over(ar.rim())
def cloud(x,y): return (math.hypot(x-10,y-18)<=6.5 or math.hypot(x-17,y-13)<=8 or math.hypot(x-24,y-18.5)<=6 or (18<=y<=24.5 and 6<=x<=27))
cols=[(255,132,190,255),(178,132,255,255),(96,176,255,255),(92,226,200,255)]
p=P().shape(cloud,lambda x,y:cols[min(3,max(0,(x-3)//7))]); p.shape(lambda x,y:cloud(x,y) and not cloud(x,y-1.6),(255,255,255,255)); p.rim(); ART['FogColor']=p
GAME['Freelook']=[['ender_eye',4,4,24]]; p=P()
tri=["...aa","..aaa",".aaaa","aaaaa","aaaaa",".aaaa","..aaa","...aa"]
p.rows(0,12,tri,{'a':WHITE}).rows(27,12,[r[::-1] for r in tri],{'a':WHITE}); q=["...aa...","..aaaa..",".aaaaaa.","aaaaaaaa"]
p.rows(12,0,q,{'a':WHITE}).rows(12,28,q[::-1],{'a':WHITE}); ART['Freelook']=p.rim()
p=P(); an=math.radians(-16); ca,sa=math.cos(an),math.sin(an)
def tilt(x,y):
    X,Yy=x-16,y-16; return X*ca-Yy*sa, X*sa+Yy*ca
for y in range(H):
    for x in range(W):
        u,v=tilt(x+.5,y+.5)
        if abs(u)<=14 and abs(v)<=9.6: p.set(x,y,WHITE if abs(u)>12.2 or abs(v)>7.8 else (108,184,255,255) if v<1-1.8*math.sin(u/3.2) else (104,176,72,255) if v<4-1.8*math.sin(u/3.2) else (134,96,67,255))
ART['CameraTilt']=p.rim()
p=P().rect(2,4,29,27,(24,50,116,255)).rect(3,5,28,26,(40,98,204,255)); 
for i in range(6,28,5): p.rect(i,5,i,26,(66,126,228,255))
for j in range(9,26,5): p.rect(3,j,28,j,(66,126,228,255))
p.line(7,15.5,16,7.5,WHITE,.8).line(16,7.5,25,15.5,WHITE,.8).frame(9,15,22,23,WHITE).frame(14,18,17,23,WHITE).rim(); ART['Schematic']=p
p=P().rect(1,1,30,30,(226,246,255,255)).rect(3,3,28,28,(150,206,238,210)); 
for a in ((6,12,12,6),(6,17,17,6),(19,26,26,19)): p.line(*[v+.5 for v in a],(240,252,255,255),.95)
ART['ConnectedGlass']=p.rim()
# Home Screen: the title screen itself, small: a dark window with the mark, a blue Play and two more buttons
NIGHT=(24,32,64,255); NIGHT2=(36,48,92,255)
p=P().rect(1,3,30,28,K).rect(2,4,29,27,NIGHT).shape(lambda x,y:2<=x<30 and 20<y<28 and y>27-2.6*math.sin(x/4.2)-1.4,NIGHT2)
p.line(12,12.5,19.5,6,BLUE,1.1).line(12.5,6.8,19.5,12.2,(64,120,255,255),1.1).rect(15,8,16,10,WHITE)
p.rect(7,15,24,18,BLUE).rect(7,18,24,18,DEEP).rect(7,15,24,15,(176,220,255,255)).rect(14,16,17,17,WHITE)
p.rect(7,20,24,22,(74,90,140,255)).rect(7,24,24,26,(74,90,140,255)); ART['HomeScreen']=p
# --- keys and help
FO=(236,240,248,255)
GAME['AutoJump']=GAME['AutoSneak']=GAME['AutoSprint']=[['iron_boots',-3,3,32]]
arrow=["....aa....","...aaaa...","..aaaaaa..",".aaaaaaaa.","aaaaaaaaaa","...aaaa...","...aaaa...","...aaaa...","...aaaa...","...aaaa...","...aaaa..."]
ART['AutoJump']=P().rows(21,1,arrow,{'a':GREEN}).rim(); ART['AutoSneak']=P().rows(21,1,arrow[::-1],{'a':ORANGE}).rim()
chev=["aa....","aaa...",".aaa..","..aaa.","...aaa","...aaa","..aaa.",".aaa..","aaa...","aa...."]; ART['AutoSprint']=P().rows(18,1,chev,{'a':BLUE}).rows(25,1,chev,{'a':BLUE}).rim()
GAME['FastInventory']=[['chest',0,1,30]]; bolt=["....aaaa","...aaaa.","..aaaa..",".aaaaaa.","aaaaaa..","..aaaa..","..aaa...",".aaa....",".aa.....","aa......","a......."]; ART['FastInventory']=P().rows(20,13,bolt,{'a':YELLOW}).rim(); 
GAME['LeftHand']=[['iron_sword',5,-5,32]]
p=P(); a0=math.radians(-45); ux,uy=math.cos(a0),math.sin(a0)
for y in range(H):
    for x in range(W):
        u=(x+.5-0)*ux+(y+.5-32)*uy; v=-(x+.5-0)*uy+(y+.5-32)*ux
        if -5.4<=v<=5.4 and u<=16.5: p.set(x,y,((64,140,236,255) if v<1.6 else (44,104,196,255)) if u<9 else WHITE if u<10.5 else (SKIN if v<1.6 else SKIN2))
ART['LeftHand']=p.rim()
GAME['CommandHotkeys']=[['command_block',0,0,30]]; p=key(P(),15,15,17,17,FACE,LOW); p.line(21.2,26,25.6,18.2,K,1.1); ART['CommandHotkeys']=p
p=mouse(4,6,GREY); q=P().shape(lambda x,y:math.hypot(x-23,y-22)<=8.3,RED).shape(lambda x,y:math.hypot(x-23,y-22)<=8.3 and 20.2<=y<=23.8 and 17.6<=x<=28.4,WHITE).rim(); ART['CpsLimiter']=p.over(q)
p=key(P(),1,3,30,27,BLUE,DEEP,(176,220,255,255)); [p.rect(8,8+i*5,23,9+i*5,WHITE) for i in range(3)]; ART['MenuOpen']=p
# --- the rest
GAME['HiveUtils']=[['honeycomb',0,0,32]]
GAME['ShulkerPreview']=[['undyed_shulker_box',0,0,32]]
A8=["..aa..",".aaaa.","aa..aa","aa..aa","aaaaaa","aa..aa","aa..aa"]
HIRAGANA=["...a.....",".aaaaaa..","...a.....","...aaaa..","..aa.a.a.",".a.a.a..a","a..aa...a","a..a...a.",".aa..aa.."]
p=P().rect(1,1,17,17,FACE).rect(1,16,17,17,LOW).rows(4,2,A8,{'a':K},2).rim(); p.over(P().rect(13,13,30,30,(60,140,240,255)).rect(13,29,30,30,DEEP).rows(13,12,HIRAGANA,{'a':WHITE},2).rim()); ART['GameLanguage']=p
grey=(198,198,206,255)
p=P().rect(1,2,30,29,grey).rect(1,2,30,2,WHITE).rect(1,2,1,29,WHITE).rect(1,29,30,29,(96,98,112,255)).rect(30,2,30,29,(96,98,112,255))
for j in range(3):
    for i in range(3): p.rect(4+i*9,5+j*8,10+i*9,11+j*8,(139,139,148,255)).rect(4+i*9,5+j*8,10+i*9,5+j*8,(70,72,84,255)).rect(4+i*9,5+j*8,4+i*9,11+j*8,(70,72,84,255))
def dark(c): 
    m={grey:(38,48,86,255),WHITE:(108,184,255,255),(96,98,112,255):(20,26,50,255),(139,139,148,255):(70,96,160,255),(70,72,84,255):(24,30,58,255)}; return m.get(c,c)
for (x,y),c in list(p.p.items()):
    if x+y>31: p.p[(x,y)]=dark(c)
p.over(P().line(30.5,1.5,2.5,29.5,WHITE,.6)); ART['CustomInventory']=p.rim()
p=P().rect(1,4,30,27,(30,38,66,255)).frame(1,4,30,27,WHITE,2).rim(); p.shape(lambda x,y:11.5<=x<=21.5 and abs(y-13.5)<=(21.5-x)*.62,WHITE); p.rect(5,22,26,23,DARK).rect(5,22,15,23,RED).rect(15,21,16,24,WHITE); ART['Replay']=p
