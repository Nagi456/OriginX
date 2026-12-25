"""The mobs' faces on the minimap: MobIconTable.inc, made from the game's own models (MobIcons.h, test350).

    python3 tools/make_mob_icons.py <bedrock-samples>      (run in source/)

Each icon is the front (or side, or top) of a few boxes of the mob's model, far to near: where each box is drawn and which part
of the mob's texture it shows. The table holds numbers only; the pictures are read from the player's own game and texture packs.
`m(...)` below is the choice for each mob: its number in the game, its entity file, the bones shown and from where. A mob the
table lacks is a dot on the map. Approved look: docs/superpowers/specs/2026-12-25-map-look-design.md.
"""
import glob,json,os,re,sys
from PIL import Image

R=os.path.join(sys.argv[1],'resource_pack','')
def load(p):
    s=open(p,encoding='utf-8-sig').read()
    out=[];i=0;q=False
    while i<len(s):
        c=s[i]
        if q:
            out.append(c)
            if c=='\\': out.append(s[i+1]); i+=1
            elif c=='"': q=False
        elif c=='"': q=True; out.append(c)
        elif s.startswith('//',i):
            while i<len(s) and s[i]!='\n': i+=1
            continue
        elif s.startswith('/*',i): i=s.index('*/',i)+2; continue
        else: out.append(c)
        i+=1
    return json.loads(re.sub(r',\s*([}\]])',r'\1',''.join(out)),strict=False)
GEO={}
def geos():
    for p in glob.glob(R+'models/**/*.json',recursive=True):
        try: j=load(p)
        except Exception as e: print('bad',p,e); continue
        if 'minecraft:geometry' in j:
            for g in j['minecraft:geometry']:
                d=g['description']; GEO[d['identifier']]={'w':d.get('texture_width',64),'h':d.get('texture_height',64),'bones':g.get('bones',[]),'parent':None,'file':os.path.basename(p)}
        for k,g in j.items():
            if k.startswith('geometry.') and isinstance(g,dict):
                n,_,par=k.partition(':'); GEO.setdefault(n,{'w':g.get('texturewidth'),'h':g.get('textureheight'),'bones':g.get('bones',[]),'parent':par or None,'file':os.path.basename(p)})
geos()
def bones(name):
    g=GEO.get(name)
    if not g: return None
    if g['parent']:
        b,w,h=bones(g['parent']) or ({},64,32)
        b={k:dict(v) for k,v in b.items()}
    else: b,w,h={},64,32
    for x in g['bones']:
        n=x['name'].lower(); o=b.setdefault(n,{}); o.update(x)
    return b,g['w'] or w,g['h'] or h
def entities():
    E={}
    for p in glob.glob(R+'entity/*.json'):
        d=load(p)['minecraft:client_entity']['description']
        E[d['identifier'].split(':')[1]]=dict(d,file=os.path.basename(p))
    return E

def faces(geo,names,view='north',skip=()):
    b,w,h=bones(geo); out=[]
    for n in names:
        for i,c in enumerate(b[n].get('cubes',[])):
            if (n,i) in skip: continue
            o,s,uv=c['origin'],c['size'],c.get('uv',[0,0]); inf=c.get('inflate',b[n].get('inflate',0)) or 0; m=c.get('mirror',b[n].get('mirror',False))
            x,y,z=o; sx,sy,sz=s
            if isinstance(uv,dict):
                f=uv.get(view)
                if not f: continue
                u,v=f['uv']; uw,vh=f.get('uv_size',[sx,sy])
            else:
                u,v=uv; fx,fy,fz=int(sx),int(sy),int(sz)
                if view=='north': u,v,uw,vh=u+fz,v+fz,fx,fy
                elif view=='east': u,v,uw,vh=u,v+fz,fz,fy          # the body's right side
                elif view=='west': u,v,uw,vh=u+fz+fx,v+fz,fz,fy
                elif view=='up': u,v,uw,vh=u+fz,v,fx,fz
            if view=='north': dx,dy,dw,dh,depth=x,-(y+sy),sx,sy,z-inf
            elif view in('east','west'): dx,dy,dw,dh,depth=(z if view=='west' else -(z+sz)),-(y+sy),sz,sy,(-(x+sx)-inf if view=='west' else x-inf)
            elif view=='up': dx,dy,dw,dh,depth=x,-(z+sz),sx,sz,-(y+sy)-inf
            if m: u,uw=u+uw,-uw
            out.append([depth,dx-inf,dy-inf,dw+2*inf,dh+2*inf,u,v,uw,vh])
    out.sort(key=lambda f:-f[0]); return out,w,h

# type number -> (entity, texture key or path, geometry key or name, bones, view, crop(x0,y0,x1,y1 units from the top left) , solid, enemy)
P={}
def m(n,e,bones,view='north',tex=None,geo=None,crop=None,solid=False,enemy=False,skip=(),also=(),right=0,mid=0): P[n]=dict(right=right,mid=mid,e=e,bones=bones.split(),view=view,tex=tex,geo=geo,crop=crop,solid=solid,enemy=enemy,skip=skip,also=also)
m(10,'chicken','head comb beak'); m(11,'cow','head'); m(12,'pig','head'); m(13,'sheep','head',geo='geometry.sheep',solid=True,also=(('geometry.sheep.sheared','head'),)); m(14,'wolf','head')
m(15,'villager','head nose'); m(16,'mooshroom','head'); m(17,'squid','body'); m(18,'rabbit','head earright earleft nose'); m(19,'bat','head rightear leftear')
m(20,'iron_golem','head'); m(21,'snow_golem','head'); m(22,'ocelot','head',tex='wild'); m(23,'horse','head muzzle earl mane neck','east',crop=(0,0,14,11)); m(28,'polar_bear','head')
m(29,'llama','head',crop=(0,0,8,11)); m(30,'parrot','head head2 beak1 beak2 feather body','east',tex='red_blue',crop=(0,0,9,9)); m(31,'dolphin','head nose body back_fin','east',right=15)
m(24,'donkey','head umouth ear1 ear2 neck','east',crop=(0,0,12,11)); m(25,'mule','head umouth muleearl neck','east',crop=(0,0,14,13)); m(26,'skeleton_horse','head muzzle earl mane neck','east',crop=(0,0,14,11)); m(27,'zombie_horse','head muzzle earl mane neck','east',tex='textures/entity/horse2/horse_zombie',geo='geometry.horse.v3',crop=(0,0,14,11))
Z=dict(enemy=True)
m(32,'zombie','head',**Z); m(33,'creeper','head',**Z); m(34,'skeleton','head',**Z); m(35,'spider','head',solid=True,**Z); m(36,'zombie_pigman','head hat',**Z); m(37,'slime','cube eye0 eye1 mouth',**Z); m(38,'enderman','head',solid=True,**Z)
m(39,'silverfish','bodypart_0 bodypart_1 bodypart_2 bodypart_3 bodypart_4 bodypart_5 bodypart_6','up',**Z); m(40,'cave_spider','head',solid=True,**Z); m(41,'ghast','body',**Z); m(42,'magma_cube',' '.join(f'bodycube_{i}' for i in range(8)),solid=True,**Z); m(43,'blaze','head',solid=True,**Z)
m(44,'zombie_villager','head',**Z); m(45,'witch','head nose hat hat2',**Z); m(46,'stray','head',**Z); m(47,'husk','head',**Z); m(48,'wither_skeleton','head',**Z); m(49,'guardian','head eye',**Z); m(50,'elder_guardian','head eye',tex='elder',**Z); m(51,'npc','head nose')
m(52,'wither','head1',**Z); m(53,'ender_dragon','head jaw',**Z); m(54,'shulker','head',**Z); m(55,'endermite','section_0 section_1 section_2 section_3','up',**Z); m(57,'vindicator','head nose',**Z); m(58,'phantom','head',solid=True,**Z); m(59,'ravager','head horns mouth',**Z)
m(74,'turtle','head'); m(75,'cat','head',tex='tabby'); m(104,'evocation_illager','head nose',**Z); m(105,'vex','head',**Z); m(108,'pufferfish','body'); m(109,'salmon','head body_front body_back tailfin dorsal_front dorsal_back','east',right=11); m(110,'drowned','head hat',**Z); m(111,'tropicalfish','body tailfin','east'); m(112,'cod','head body tailfin','east')
m(113,'panda','head'); m(114,'pillager','head nose',**Z); m(115,'villager_v2','head nose'); m(116,'zombie_villager_v2','head',**Z); m(118,'wandering_trader','head helmet nose'); m(121,'fox','head'); m(122,'bee','body'); m(123,'piglin','head leftear rightear',**Z); m(124,'hoglin','head right_ear left_ear','up',**Z)
m(125,'strider','body',crop=(0,0,16,14)); m(126,'zoglin','head right_ear left_ear','up',**Z); m(127,'piglin_brute','head leftear rightear',**Z); m(128,'goat','head right_horn left_horn'); m(129,'glow_squid','body',solid=True); m(130,'axolotl','head left_gills right_gills top_gills',tex='lucy'); m(131,'warden','head right_tendril left_tendril',mid=24,**Z); m(132,'frog','head right_eye left_eye'); m(133,'tadpole','body tail','east'); m(134,'allay','look_at')
m(157,'trader_llama','head',crop=(0,0,8,11)); m(138,'camel','head left_ear right_ear',crop=(0,0,12,13)); m(139,'sniffer','head left_ear right_ear nose lower_beak'); m(140,'breeze','head',**Z); m(142,'armadillo','head right_ear left_ear'); m(144,'bogged','head mushrooms',**Z); m(146,'creaking','head',**Z); m(147,'happy_ghast','body',tex='happy_ghast'); m(148,'copper_golem','head'); m(149,'nautilus','head body mouth_top inner_mouth mouth_bottom','west')
m(150,'zombie_nautilus','head body mouth_top inner_mouth mouth_bottom','west',**Z); m(151,'parched','head',**Z); m(152,'camel_husk','head left_ear right_ear',crop=(0,0,12,13),**Z); m(153,'sulfur_cube','sulfur_cube'); m(155,'frostbite','head hat',**Z)


def picture(p):
    for e in ('.png','.tga'):
        if os.path.exists(R+p+e): return Image.open(R+p+e).convert('RGBA')
    raise SystemExit('no texture '+p)

def drawn(F,im,w,solid,k=4):
    """Which part of the boxes has any picture at all, in model units (left, top, right, bottom)."""
    s=im.width/w; x0=min(f[1] for f in F); y0=min(f[2] for f in F); x1=max(f[1]+f[3] for f in F); y1=max(f[2]+f[4] for f in F)
    W,H=round((x1-x0)*k),round((y1-y0)*k); hit=[]
    for y in range(H):
        for x in range(W):
            px,py=x0+(x+.5)/k,y0+(y+.5)/k
            for _,dx,dy,dw,dh,u,v,uw,vh in F:
                if dx<=px<dx+dw and dy<=py<dy+dh and (solid or im.getpixel((min(im.width-1,int((u+(px-dx)/dw*uw)*s)),min(im.height-1,int((v+(py-dy)/dh*vh)*s))))[3]): hit.append((x,y)); break
    return x0,y0,[(x/k,y/k) for x,y in hit],1/k

def main():
    E=entities(); rows,rects=[],[]
    for n in sorted(P):
        p=P[n]; e=E.get(p['e']) or sys.exit(f"no entity {p['e']}"); t,g=e['textures'],e['geometry']
        T=p['tex'] or 'default'; T=t.get(T) or (T if '/' in T else next(iter(t.values())))
        G=p['geo'] or 'default'; G=g.get(G) or (G if G.startswith('geometry') else next(iter(g.values())))
        B=bones(G)[0]; F,W,H=faces(G,[x for x in p['bones'] if B.get(x,{}).get('cubes')],p['view'],p['skip'])
        for g2,b2 in p['also']: F+=faces(g2,b2.split(),p['view'])[0]
        F=[f for f in F if f[7] and f[8] and f[3]>0 and f[4]>0]; F.sort(key=lambda f:-f[0])
        x0,y0,hit,step=drawn(F,picture(T),W,p['solid'])
        right=max(x for x,_ in hit)+step; full=max(f[1]+f[3] for f in F)-x0
        if p['crop']: hit=[(x,y) for x,y in hit if x<p['crop'][2] and y<p['crop'][3]]
        if p['right']: hit=[(x,y) for x,y in hit if x>=full-p['right']]
        if p['mid'] and full>p['mid']: hit=[(x,y) for x,y in hit if (full-p['mid'])/2<=x<(full+p['mid'])/2]
        l,o=min(x for x,_ in hit),min(y for _,y in hit); r,b=max(x for x,_ in hit)+step,max(y for _,y in hit)+step
        q=lambda v: f'{round(v,3):g}'
        F=[f for f in F if f[1]-x0<r and f[1]+f[3]-x0>l and f[2]-y0<b and f[2]+f[4]-y0>o]
        rows.append(f'{{{n},"{T}",{int(W)},{int(H)},{"true" if p["solid"] else "false"},{q(r-l)},{q(b-o)},{len(rects)},{len(F)}}},   // {p["e"]}')
        rects+=['{'+','.join(q(v) for v in (f[1]-x0-l,f[2]-y0-o,f[3],f[4],f[5],f[6],f[7],f[8]))+'},' for f in F]
    with open('MobIconTable.inc','w',newline='\n') as f:
        f.write('// Made by tools/make_mob_icons.py from the game\'s models. Do not edit.\ninline constexpr MobBox kMobBoxes[]={\n')
        for i in range(0,len(rects),4): f.write(''.join(rects[i:i+4])+'\n')
        f.write('};\ninline constexpr MobLook kMobLooks[]={\n'+'\n'.join(rows)+'\n};\n')
    print(len(rows),'mobs,',len(rects),'boxes')
main()
