// The map drawn with the blocks' own pictures (MapLook.h, test350).
#include "MapLook.h"
#include <cassert>
#include <iostream>
#include <memory>
using namespace MyClientMap;
using namespace MyClientMapLook;
namespace fs=std::filesystem;
static int Sum(uint32_t p){return int((p>>16)&255)+int((p>>8)&255)+int(p&255);}
static Art Plain(uint32_t argb,Tint tint=Tint::None){Art a;a.px.fill(argb);a.tint=tint;return a;}
struct World {
 fs::path root;Store colours,land,blocks;std::unique_ptr<Shared> s=std::make_unique<Shared>();
 explicit World(const char* name):root(fs::temp_directory_path()/name),colours((fs::remove_all(root),root)),land(root,Store::Land),blocks(root,Store::Blocks){
  s->at=1;s->originX=0;s->originZ=-1;CopyText(s->world,96,"World");
  for(int i=0;i<Window*Window;++i){s->cells[i]=Cell(0x808080,0,true);s->heights[i]=70;s->biomes[i]=1;s->blocks[i]=BlockIndex("stone");s->under[i]=BlockIndex("dirt");}
 }
 int At(int x,int z){return (z+1)*Window+x;}
 void Set(int x,int z,const char* top,const char* under,int height=70,unsigned depth=0,uint8_t biome=1){const int i=At(x,z);s->blocks[i]=BlockIndex(top);assert(s->blocks[i]);s->under[i]=BlockIndex(under);s->heights[i]=int16_t(height);s->cells[i]=Cell(0x808080,depth,true);s->biomes[i]=biome;}
 void Send(){++s->at;assert(colours.Update(*s)&&land.Update(*s)&&blocks.Update(*s));}
 ~World(){std::error_code ec;colours.Flush();land.Flush();blocks.Flush();fs::remove_all(root,ec);}
};
int main(){
 std::map<std::string,Art,std::less<>> art;
 art["stone"]=Plain(0xff7d7d7d);art["dirt"]=Plain(0xff866043);art["grass_block"]=Plain(0xff969696,TintOf("grass_block"));art["sand"]=Plain(0xffdbcfa3);
 art["water"]=Plain(0xffb0b0b0,TintOf("water"));Art flower=Plain(0x00000000);for(int y=6;y<10;++y)for(int x=6;x<10;++x)flower.px[size_t(y)*16+x]=0xffff0000;art["poppy"]=flower;
 int asked=0;double clock=1000;
 const auto artFor=[&](uint16_t id)->const Art*{++asked;auto it=art.find(BlockName(id));return it==art.end()?nullptr:&it->second;};
 World w("originx-map-look");
 w.Set(20,20,"grass_block","dirt",70,0,1);w.Set(22,20,"grass_block","dirt",70,0,BiomeIndex("desert"));
 w.Set(30,20,"poppy","grass_block");
 w.Set(40,20,"water","sand",62,0);w.Set(44,20,"water","sand",62,15);w.Set(48,20,"water","stone",62,15);
 for(int x=60;x<64;++x)for(int z=20;z<24;++z)w.Set(x,z,"stone","dirt",76);   // a house on flat ground
 w.Set(80,20,"beacon","dirt");                                                    // its picture never arrives
 w.Send();
 Sheet sheet(w.colours,w.land,w.blocks,artFor,0xff101016,[&]{return clock;});
 View v;v.x=32;v.z=32;v.zoom=8;std::vector<uint32_t> out;
 const auto look=[&](View view,int width=512,int height=512){sheet.Draw(view,width,height,1e9,out);return [&,view,width,height](int x,int z,int px=4,int py=4){
   const double zoom=view.zoom;return out[size_t(int((z-view.z)*zoom)+height/2+py)*width+size_t(int((x-view.x)*zoom)+width/2+px)];};};
 {
  const auto at=look(v);assert(!sheet.Pending());
  // Grass takes the colour of its biome: green on the plains, yellowish in the desert.
  const uint32_t plains=at(20,20),desert=at(22,20);assert(plains!=desert);
  assert(((plains>>8)&255)>((plains>>16)&255) && ((desert>>16)&255)>=((desert>>8)&255));
  // A flower: red in the middle of its block, the grass it stands on round it.
  assert(((at(30,20,3,3)>>16)&255)>200 && ((at(30,20,3,3)>>8)&255)<90);assert(at(30,20,0,0)==at(20,20,0,0));
  // Shallow water shows its sand (paler and warmer), deep water does not care what is under it much.
  const uint32_t shallow=at(40,20),deep=at(44,20),deepStone=at(48,20);
  assert(((shallow>>16)&255)>((deep>>16)&255)+20 && std::abs(Sum(deep)-Sum(deepStone))<20 && Sum(shallow)>Sum(deep));
 }
 {
  View h=v;h.x=62;const auto at=look(h);
  // The foot of the house, on its south and east sides, is in a soft shadow; one block further on it is not.
  assert(Sum(at(61,24,4,0))<Sum(at(61,26,4,4))-30 && Sum(at(61,24,4,0))<Sum(at(61,24,4,7)));
  assert(Sum(at(64,21,0,4))<Sum(at(64,21,7,4)));
  // ... and the ground on its lit side does not glow.
  assert(std::abs(Sum(at(61,18,4,4))-Sum(at(61,30,4,4)))<8);
 }
 {
  // No picture for this block: its plain colour, exactly as before.
  View b=v;b.x=80;b.z=20;const auto at=look(b);assert(at(80,20)==(0xff000000u|(w.colours.Color(80,20)&0xffffff)));
 }
 {
  // A map saved before test350: only its colours. Drawn as it was, whatever block pictures there are.
  Store oldColours(w.root),none(w.root/"none",Store::Land),noBlocks(w.root/"none",Store::Blocks);w.colours.Flush();assert(oldColours.Update(*w.s));
  auto away=std::make_unique<Shared>();away->at=1;CopyText(away->world,96,"World");assert(none.Update(*away)&&noBlocks.Update(*away));
  Sheet old(oldColours,none,noBlocks,artFor,0xff101016,[&]{return clock;});std::vector<uint32_t> before,now;View o=v;o.x=33.5;o.zoom=4;
  RenderFlat(oldColours,o,300,200,0xff101016,before);old.Draw(o,300,200,1e9,now);assert(before==now);
 }
 {
  // Moving the map by one pixel shifts the same picture by one pixel, and nothing is painted again for it.
  View a=v,b=v;b.x+=1.0/8;std::vector<uint32_t> p,q;sheet.Draw(a,200,120,1e9,p);const int before=asked;sheet.Draw(b,200,120,1e9,q);assert(asked==before);
  for(int y=0;y<120;++y)for(int x=0;x+1<200;++x)assert(p[size_t(y)*200+x+1]==q[size_t(y)*200+x]);
 }
 {
  // Out of time: the plain colours, and it asks to be called again; then the real pictures.
  Sheet slow(w.colours,w.land,w.blocks,artFor,0xff101016,[&]{return clock;});std::vector<uint32_t> p,q;
  slow.Draw(v,64,64,0,p);assert(slow.Pending());
  std::vector<uint32_t> flat;RenderFlat(w.colours,v,64,64,0xff101016,flat);assert(p==flat);
  slow.Draw(v,64,64,5,q);assert(!slow.Pending() && q!=flat);
  // A block changed: painted again, but a place that keeps changing at most every 400 ms.
  const uint32_t before=q[32*64+32];w.Set(32,32,"sand","dirt");w.Send();
  slow.Draw(v,64,64,5,q);assert(slow.Pending() && q[32*64+32]==before);
  clock+=500;slow.Draw(v,64,64,5,q);assert(!slow.Pending() && q[36*64+36]!=before);
  // A change far away does not paint this place again.
  const int asks=asked;w.Set(120,100,"sand","dirt");w.Send();clock+=500;slow.Draw(v,64,64,5,q);assert(asked==asks && !slow.Pending());
  // Another texture pack: at once.
  art["sand"]=Plain(0xff0000ff);slow.ArtChanged();slow.Draw(v,64,64,5,q);assert((q[36*64+36]&255)>200 && !slow.Pending());
 }
 {
  // Turned a quarter: what was east of the middle is now up or down, not left or right (the minimap that turns with you).
  View t=v;t.angle=3.141592653589793/2;std::vector<uint32_t> p,q;sheet.Draw(v,101,101,1e9,p);sheet.DrawTurned(t,101,101,0,1e9,q);
  const auto close=[&](uint32_t a,uint32_t b){return std::abs(Sum(a)-Sum(b))<60;};int same=0,all=0;
  for(int d=-40;d<=40;d+=4){++all;const auto at=t.Project(v.x+d/8.0,v.z);const int x=50+int(std::lround(at.first)),y=50+int(std::lround(at.second));if(x>1&&y>1&&x<99&&y<99&&close(q[size_t(y)*101+x],p[50*101+50+d]))++same;}
  assert(same>=all-3);
 }
 {
  // The steps between: a zoom of 6 shows the same places as 8, only smaller; the wheel goes down to a quarter of a pixel.
  View m=v;m.zoom=6;std::vector<uint32_t> p,q;sheet.Draw(m,301,301,1e9,p);sheet.Draw(v,301,301,1e9,q);int same=0,all=0;
  for(int z=-18;z<18;z+=2)for(int x=-18;x<18;x+=2){++all;const auto at=[&](const View& w,const std::vector<uint32_t>& o){const auto t=w.Project(v.x+x+.5,v.z+z+.5);return o[size_t(150+int(std::floor(t.second)))*301+150+int(std::floor(t.first))];};if(std::abs(Sum(at(m,p))-Sum(at(v,q)))<70)++same;}
  assert(same>all*9/10);
  View f=v;f.zoom=.25;sheet.Draw(f,200,200,1e9,p);assert(!sheet.Pending() && Sum(p[100*200+100])>150 && p[0]==0xff101016 && p[100*200+100+30]==0xff101016);
  for(double z=.25;z<17;z*=1.25){f.zoom=z;sheet.Draw(f,333,77,1e9,p);assert(p.size()==333u*77 && !sheet.Pending());for(auto c:p)assert((c>>24)==255);}
 }
 {
  // Zooming: until the new pictures are painted the old ones are shown bigger or smaller, not a black screen.
  Sheet zoomed(w.colours,w.land,w.blocks,artFor,0xff101016,[&]{return clock;});std::vector<uint32_t> p,q;View n=v;zoomed.Draw(n,100,100,1e9,p);
  n.zoom=16;zoomed.Draw(n,100,100,0,q);assert(zoomed.Pending());for(auto c:q)assert(c!=0xff101016);
  n.zoom=4;zoomed.Draw(n,60,60,0,q);assert(zoomed.Pending());for(auto c:q)assert(c!=0xff101016);
  n.zoom=.5;zoomed.Draw(n,60,60,0,q);assert(zoomed.Pending() && q.size()==3600);
 }
 // Outside the world and not explored: the background; numbers that are not numbers do not crash.
 View far=v;far.x=5000;sheet.Draw(far,50,50,1e9,out);for(auto p:out)assert(p==0xff101016);
 far.x=std::nan("");sheet.Draw(far,50,50,1e9,out);far.x=1e12;sheet.Draw(far,50,50,1e9,out);
 far.x=-29999990;far.zoom=16;sheet.Draw(far,50,50,1e9,out);
 // Many places looked at: the kept pictures stay bounded.
 for(int i=0;i<40;++i){View m=v;m.x=i*200;m.zoom=8;sheet.Draw(m,1000,600,1e9,out);}assert(sheet.Count()<=Sheet::MaxPictures);
 sheet.Keep(20);sheet.Draw(v,100,100,1e9,out);assert(sheet.Count()<=20);
 // "Clear this world's map": gone from the picture too.
 assert(w.colours.ClearWorld() && w.land.ClearWorld() && w.blocks.ClearWorld());sheet.Draw(v,100,100,1e9,out);for(auto p:out)assert(p==0xff101016);
 std::cout<<"map look ok\n";
}
