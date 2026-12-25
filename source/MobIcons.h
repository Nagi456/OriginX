#pragma once
// The mobs' faces on the minimap (test350, approved 2026-12-25): put together from the boxes of the game's own models
// (MobIconTable.inc) and the mob's texture, out of the player's active texture packs first. A mob that is not in the table, or
// whose texture is missing, is a dot. No Windows here (tests/mob_icons.cpp).
#include "ItemIcons.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <vector>
namespace MyClientMobIcons {
struct MobBox{float x,y,w,h,u,v,uw,vh;};   // where it is drawn, from the icon's top left; what it shows (uw, vh < 0: mirrored)
struct MobLook{unsigned type;const char* texture;int sheetW,sheetH;bool solid;float w,h;int first,count;};
#include "MobIconTable.inc"
inline constexpr int Side=18;   // the longer side in pixels, without the outline
inline const MobLook* LookOf(uint32_t type){
 const auto it=std::lower_bound(std::begin(kMobLooks),std::end(kMobLooks),type&255u,[](const MobLook& l,unsigned t){return l.type<t;});
 return it!=std::end(kMobLooks)&&it->type==(type&255u)?&*it:nullptr;
}
// px: 0 = the map shows through, OutlineMark = the outline (coloured when drawn), else 0xffRRGGBB.
inline constexpr uint32_t OutlineMark=1;
struct Icon{int w=0,h=0;std::vector<uint32_t> px;};
// `sheet`: the mob's texture, not premultiplied, of any size (HD packs). Boxes are far to near.
inline Icon Compose(const MobLook& look,const ItemIcons::Image& sheet,int side=Side){
 Icon icon;if(sheet.w<=0||sheet.h<=0||sheet.bgra.size()<size_t(sheet.w)*sheet.h||look.w<=0||look.h<=0)return icon;
 const float scale=side/std::max(look.w,look.h),texel=float(sheet.w)/look.sheetW;
 const int w=std::max(1,int(std::lround(look.w*scale))),h=std::max(1,int(std::lround(look.h*scale)));constexpr int N=6;
 icon.w=w+2;icon.h=h+2;icon.px.assign(size_t(icon.w)*icon.h,0);bool any=false;
 for(int y=0;y<h;++y)for(int x=0;x<w;++x){
  uint32_t r=0,g=0,b=0,hit=0;
  for(int j=0;j<N;++j)for(int i=0;i<N;++i){
   const float px=(x+(i+.5f)/N)*look.w/w,py=(y+(j+.5f)/N)*look.h/h;
   for(int k=look.count-1;k>=0;--k){const MobBox& box=kMobBoxes[look.first+k];
    if(px<box.x||px>=box.x+box.w||py<box.y||py>=box.y+box.h)continue;
    const int u=int(std::floor((box.u+(px-box.x)/box.w*box.uw)*texel)),v=int(std::floor((box.v+(py-box.y)/box.h*box.vh)*texel));
    if(u<0||v<0||u>=sheet.w||v>=sheet.h)continue;
    const uint32_t p=sheet.bgra[size_t(v)*sheet.w+u];
    if(!look.solid&&!(p>>24))continue;   // any other alpha is how much it glows or how it is coloured, not see-through
    r+=(p>>16)&255;g+=(p>>8)&255;b+=p&255;++hit;break;}
  }
  if(hit*255<110*N*N)continue;
  icon.px[size_t(y+1)*icon.w+x+1]=0xff000000u|r/hit<<16|g/hit<<8|b/hit;any=true;
 }
 if(!any)return Icon{};
 for(int y=0;y<icon.h;++y)for(int x=0;x<icon.w;++x){auto& p=icon.px[size_t(y)*icon.w+x];if(p)continue;
  for(int j=std::max(0,y-1);j<=std::min(icon.h-1,y+1)&&!p;++j)for(int i=std::max(0,x-1);i<=std::min(icon.w-1,x+1);++i)
   if(icon.px[size_t(j)*icon.w+i]>>24){p=OutlineMark;break;}}
 return icon;
}
}
