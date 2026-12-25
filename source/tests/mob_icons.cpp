// The minimap's mob icons (MobIcons.h, test350).
#include "../MobIcons.h"
#include <cassert>
#include <iostream>
#include <set>
#include <string>
using namespace MyClientMobIcons;
int main(){
 // The table: one look for each type, in order, every box inside its sheet and inside or over the icon.
 unsigned before=0;std::set<int> used;
 for(const auto& l:kMobLooks){assert(l.type>before&&l.type<256);before=l.type;assert(l.count>0&&l.first>=0&&l.first+l.count<=int(std::size(kMobBoxes)));
  assert(std::string(l.texture).rfind("textures/entity/",0)==0&&l.w>0&&l.h>0&&l.w<=80&&l.h<=80);
  for(int i=0;i<l.count;++i){const auto& b=kMobBoxes[l.first+i];used.insert(l.first+i);assert(b.w>0&&b.h>0&&b.uw!=0&&b.vh!=0);
   assert(b.x<l.w&&b.x+b.w>0&&b.y<l.h&&b.y+b.h>0);assert(std::min(b.u,b.u+b.uw)>=0&&std::max(b.u,b.u+b.uw)<=l.sheetW);}}
 assert(used.size()==std::size(kMobBoxes));
 // The author's two: a sheep and an enderman are there, and those that were only dots or had another mob's number.
 for(unsigned t:{13u,38u,23u,46u,115u,75u,122u,44u,116u,157u,153u})assert(LookOf(t));
 assert(std::string(LookOf(23)->texture).find("horse")!=std::string::npos&&std::string(LookOf(46)->texture).find("stray")!=std::string::npos);
 assert(LookOf(199456)==LookOf(32));   // the game's number carries the family above the low 8 bits
 assert(!LookOf(0)&&!LookOf(63)&&!LookOf(255));
 // A creeper's face out of a sheet twice the size, with a hole in it.
 const MobLook& creeper=*LookOf(33);assert(creeper.w==8&&creeper.h==8&&creeper.count==1);
 ItemIcons::Image sheet;sheet.w=128;sheet.h=64;sheet.bgra.assign(128*64,0xffff00ffu);
 for(int y=16;y<32;++y)for(int x=16;x<32;++x)sheet.bgra[size_t(y)*128+x]=x<24?0xff20c020u:0xff104010u;
 Icon icon=Compose(creeper,sheet);assert(icon.w==20&&icon.h==20&&icon.px[10*20+5]==0xff20c020u&&icon.px[10*20+15]==0xff104010u);
 for(int i=0;i<20;++i)assert(icon.px[size_t(i)]==OutlineMark&&icon.px[size_t(i)*20]==OutlineMark&&icon.px[size_t(i)*20+19]==OutlineMark);
 for(int y=16;y<24;++y)for(int x=16;x<24;++x)sheet.bgra[size_t(y)*128+x]=0;   // the top left quarter
 icon=Compose(creeper,sheet);assert(icon.px[0]==0&&icon.px[4*20+4]==0&&icon.px[9*20+5]==OutlineMark&&icon.px[14*20+5]==0xff20c020u);
 // A texture whose alpha says how much it glows: drawn, not see-through. (Enderman: even alpha 0.)
 for(auto& p:sheet.bgra)p=0x0300ff00u;assert(Compose(creeper,sheet).px[10*20+10]==0xff00ff00u);
 for(auto& p:sheet.bgra)p=0x00c040f0u;assert(Compose(creeper,sheet).w==0&&Compose(*LookOf(38),sheet).px[10*20+10]==0xffc040f0u);
 // Not square: its shape is kept (a horse's head from the side, a silverfish from above).
 for(auto& p:sheet.bgra)p=0xff808080u;
 for(unsigned t:{23u,39u,109u}){const auto& l=*LookOf(t);const Icon i=Compose(l,sheet);assert(std::max(i.w,i.h)==20&&std::abs(float(i.w-2)/float(i.h-2)-l.w/l.h)<.12f);}
 // Broken input.
 assert(Compose(creeper,ItemIcons::Image{}).px.empty());sheet.h=4;sheet.bgra.resize(128*4);Compose(creeper,sheet);
 std::cout<<"mob icons ok\n";
}
