#pragma once
// How the map looks since test350 (author 2026-12-25, specs/2026-12-25-map-look-design.md): every block is drawn with its
// own picture from above (the player's texture pack included), coloured by the biome, lit from the north-west, with a soft
// shadow at the foot of anything taller, and water that shows its bed where it is shallow.
//
// Places saved before test350 have only their colour: they stay as they were until they are walked past again.
//
// No Windows and no files here: the HUD hands in the blocks' pictures (Art) and the saved layers (MapStore.h). The map is
// painted in square pictures of 256 pixels that are kept, so moving it only copies them (tests/map_look.cpp).
#include "BiomeTable.h"
#include "BlockTable.h"
#include "MapStore.h"
#include <array>
#include <emmintrin.h>   // every 64-bit PC has it: the zooms between are smoothed eight colours at a time
#include <functional>
#include <memory>
#include <tuple>
#include <unordered_map>
#include <vector>
namespace MyClientMapLook {
using MyClientMap::Store;
enum class Tint:uint8_t{None,Grass,Leaves,DryLeaves,Water,Birch,Spruce,Lily};
// The blocks whose picture is grey and gets its colour from the biome (or, for two trees and the lily pad, a fixed one).
inline Tint TintOf(std::string_view n){
 for(std::string_view g:{"grass_block","short_grass","tall_grass","fern","large_fern","bush"})if(n==g)return Tint::Grass;
 for(std::string_view l:{"oak_leaves","jungle_leaves","acacia_leaves","dark_oak_leaves","mangrove_leaves","vine"})if(n==l)return Tint::Leaves;
 if(n=="water"||n=="flowing_water"||n=="bubble_column")return Tint::Water;
 if(n=="birch_leaves")return Tint::Birch;
 if(n=="spruce_leaves")return Tint::Spruce;
 if(n=="leaf_litter")return Tint::DryLeaves;
 if(n=="waterlily"||n=="lily_pad")return Tint::Lily;
 return Tint::None;
}
inline uint32_t TintColour(Tint t,uint8_t biome){
 const auto& look=MyClientMap::BiomeLookAt(biome);
 switch(t){
 case Tint::Grass:return look.grass;
 case Tint::Leaves:return look.leaves;
 case Tint::DryLeaves:return look.dryLeaves;
 case Tint::Water:return look.water;
 case Tint::Birch:return 0x80a755;
 case Tint::Spruce:return 0x619961;
 case Tint::Lily:return 0x208030;
 default:return 0xffffff;
 }
}
// A block from above: 16x16, 0xAARRGGBB with the colour not multiplied by the alpha.
struct Art{std::array<uint32_t,256> px{};Tint tint=Tint::None;bool leaves=false;};
inline constexpr int PictureSide=256,MaxZoomLevel=4;   // zoom 1, 2, 4, 8, 16 pixels per block

class Painter {
public:
 using ArtFor=std::function<const Art*(uint16_t)>;   // nullptr: no picture (yet): the plain colour is drawn
 explicit Painter(ArtFor art):art_(std::move(art)){
  for(int i=0;i<1024;++i){const double v=i<=190?i:190+(i-190)*0.42;soft_[i]=uint8_t(std::min(255.0,v));}   // bright blocks keep their detail
 }
 void ArtChanged(){for(auto& c:cells_){c.index.clear();c.pool.clear();}mips_.clear();}
 // One picture: the blocks from (px*256 >> level) on. out: 65536 pixels; `background` where nothing was explored.
 void Paint(Store& colours,Store& land,Store& blocks,int level,int px,int pz,uint32_t background,std::vector<uint32_t>& out){
  const int z=1<<level,n=PictureSide>>level,x0=px*n,z0=pz*n,m=Margin,side=n+2*m;
  out.assign(size_t(PictureSide)*PictureSide,background);
  land_.resize(size_t(side)*side);height_.resize(land_.size());
  for(int j=0;j<side;++j)for(int i=0;i<side;++i){
   const uint32_t c=land.Color(x0+i-m,z0+j-m);land_[size_t(j)*side+i]=c;
   height_[size_t(j)*side+i]=MyClientMap::HasHeight(c)?int16_t(MyClientMap::HeightOf(c)):NoHeight;
  }
  Broad(side);
  for(int j=0;j<n;++j)for(int i=0;i<n;++i){
   const uint32_t colour=colours.Color(x0+i,z0+j);
   if(!(colour&0x80000000u))continue;
   const size_t at=size_t(j+m)*side+i+m;const uint32_t block=blocks.Color(x0+i,z0+j);
   uint32_t* to=out.data()+size_t(j*z)*PictureSide+i*z;
   const uint16_t* picture=nullptr;
   if(MyClientMap::HasBlock(block)&&height_[at]!=NoHeight)
    picture=Cell(level,MyClientMap::TopOf(block),MyClientMap::UnderOf(block),MyClientMap::BiomeOf(land_[at]),MyClientMap::DepthOf(land_[at]));
   if(!picture){
    const uint32_t flat=0xff000000u|(colour&0xffffff);
    for(int y=0;y<z;++y)std::fill_n(to+size_t(y)*PictureSide,z,flat);
    continue;
   }
   Light(picture,z,at,side,to);
  }
 }
private:
 static constexpr int Margin=3;
 static constexpr int16_t NoHeight=-32768;
 struct Cells{std::unordered_map<uint64_t,uint32_t> index;std::vector<uint16_t> pool;};
 struct Mip{std::vector<float> px;std::array<float,3> average{};bool opaque=true;bool ok=false;};   // r, g, b (0..255), a (0..1)
 ArtFor art_;std::array<Cells,MaxZoomLevel+1> cells_;std::unordered_map<uint32_t,Mip> mips_;
 std::array<uint8_t,1024> soft_{};
 std::vector<uint32_t> land_;std::vector<int16_t> height_;std::vector<int16_t> step_,rows_,broad_;

 int Height(size_t at,int offset)const{const int16_t h=height_[at+offset];return h==NoHeight?height_[at]:h;}
 // The broad light over gentle ground: how much it climbs towards the south-east, over 5x5 blocks. Steps of 3 and more
 // (walls, tree tops) do not count, so a house does not light up the grass round it.
 void Broad(int side){
  const size_t total=height_.size();step_.assign(total,0);rows_.assign(total,0);broad_.assign(total,0);
  const auto gentle=[](int d){return d>=-2&&d<=2?std::clamp(d,-1,1):0;};
  for(int j=1;j<side;++j)for(int i=1;i<side;++i){const size_t at=size_t(j)*side+i;if(height_[at]==NoHeight)continue;
   step_[at]=int16_t(gentle(height_[at]-Height(at,-side))+gentle(height_[at]-Height(at,-1)));}
  for(int j=0;j<side;++j)for(int i=2;i<side-2;++i){const size_t at=size_t(j)*side+i;rows_[at]=int16_t(step_[at-2]+step_[at-1]+step_[at]+step_[at+1]+step_[at+2]);}
  for(int j=2;j<side-2;++j)for(int i=0;i<side;++i){const size_t at=size_t(j)*side+i;broad_[at]=int16_t(rows_[at-2*side]+rows_[at-side]+rows_[at]+rows_[at+side]+rows_[at+2*side]);}
 }
 void Light(const uint16_t* picture,int z,size_t at,int side,uint32_t* to)const{
  const int h=height_[at],north=Height(at,-side),west=Height(at,-1);
  const float slope=std::clamp((h-north)*.55f+(h-west)*.45f,-3.f,3.f),broad=std::clamp(broad_[at]*.088f,-1.6f,1.6f);
  const float base=(1+slope*.045f+broad*.10f)*(.94f+.16f*std::clamp((h-63)/45.f,-.3f,1.f));
  const float up=z>=4?std::clamp(north-h,0,3)/3.f*.38f:0,left=z>=4?std::clamp(west-h,0,3)/3.f*.30f:0;
  const bool edge=z>=4&&h>north;
  for(int y=0;y<z;++y){
   float row=base;
   if(up>0)row*=1-up*std::max(0.f,1-(y+.5f)/(z*.62f));
   if(edge&&y==0)row*=1.10f;
   uint32_t* line=to+size_t(y)*PictureSide;
   for(int x=0;x<z;++x,picture+=3){
    float s=row;if(left>0)s*=1-left*std::max(0.f,1-(x+.5f)/(z*.62f));
    const int k=int(s*256);
    const auto c=[&](int v){return uint32_t(soft_[std::min(1023,(v*k)>>8)]);};
    line[x]=0xff000000u|(c(picture[0])<<16)|(c(picture[1])<<8)|c(picture[2]);
   }
  }
 }
 const Mip& MipOf(uint16_t id,int level){
  auto [it,fresh]=mips_.try_emplace(uint32_t(id)<<3|uint32_t(level));Mip& m=it->second;if(!fresh)return m;
  const Art* art=id?art_(id):nullptr;if(!art)return m;
  const int z=1<<level,step=16>>level;m.px.assign(size_t(z)*z*4,0);m.ok=true;double sum[3]{},weight=0;
  for(int y=0;y<z;++y)for(int x=0;x<z;++x){
   float r=0,g=0,b=0,a=0;
   for(int v=0;v<step;++v)for(int u=0;u<step;++u){const uint32_t p=art->px[size_t(y*step+v)*16+x*step+u];const float w=(p>>24)/255.f;
    r+=((p>>16)&255)*w;g+=((p>>8)&255)*w;b+=(p&255)*w;a+=w;}
   float* to=&m.px[(size_t(y)*z+x)*4];if(a>0){to[0]=r/a;to[1]=g/a;to[2]=b/a;}to[3]=a/float(step*step);
   if(to[3]<.99f)m.opaque=false;
   sum[0]+=r;sum[1]+=g;sum[2]+=b;weight+=a;
  }
  if(weight>0)for(int c=0;c<3;++c)m.average[size_t(c)]=float(sum[c]/weight);
  return m;
 }
 // A block's own colours at this size, tinted; what is see-through shows `below` (or, with nothing known there, its own colour, darker).
 bool Layer(uint16_t id,uint8_t biome,int level,std::vector<float>& rgb,bool overBelow){
  const Mip& m=MipOf(id,level);if(!m.ok)return false;
  const Art* art=art_(id);const uint32_t t=TintColour(art->tint,biome);
  const float tint[3]={((t>>16)&255)/255.f,((t>>8)&255)/255.f,(t&255)/255.f};
  const size_t count=m.px.size()/4;if(!overBelow)rgb.assign(count*3,0);
  const float dark=art->leaves?.34f:.6f;
  for(size_t i=0;i<count;++i){const float a=m.px[i*4+3];
   for(size_t c=0;c<3;++c){
    const float own=m.px[i*4+c]*tint[c],behind=overBelow?rgb[i*3+c]:m.average[c]*tint[c]*dark;
    rgb[i*3+c]=own*a+behind*(1-a);
   }}
  return true;
 }
 const uint16_t* Cell(int level,uint16_t top,uint16_t under,uint8_t biome,unsigned depth){
  const Art* art=art_(top);if(!art)return nullptr;
  const bool water=art->tint==Tint::Water;
  depth=water?std::min(depth,15u):0;
  if(!water&&(art->leaves||MipOf(top,level).opaque))under=0;   // nothing shows through: the same picture whatever is below
  if(art->tint==Tint::None&&!under)biome=0;
  auto& cells=cells_[size_t(level)];const size_t size=size_t(3)<<(2*level);
  const uint64_t key=uint64_t(top)|uint64_t(under)<<16|uint64_t(biome)<<32|uint64_t(depth)<<40;
  const auto it=cells.index.find(key);if(it!=cells.index.end())return cells.pool.data()+it->second;
  if(cells.pool.size()>size_t(4)*1024*1024){cells.pool.clear();cells.index.clear();}   // 8 MB at most for each size
  std::vector<float> rgb;const size_t count=size/3;
  if(water){
   std::vector<float> surface;if(!Layer(top,biome,level,surface,false))return nullptr;
   const float d=float(depth)+1,cover=std::min(.95f,.52f+d*.06f),light=1.12f-.028f*std::min(d,14.f);
   const bool bed=under&&Layer(under,biome,level,rgb,false);if(!bed)rgb.assign(count*3,0);
   const float show=bed?cover:1.f;
   for(size_t i=0;i<count*3;++i)rgb[i]=rgb[i]*(1-show)*.8f+surface[i]*light*show;
  } else {
   const bool below=under&&Layer(under,biome,level,rgb,false);
   if(!Layer(top,biome,level,rgb,below))return nullptr;
  }
  const size_t start=cells.pool.size();cells.pool.resize(start+size);
  for(size_t i=0;i<count;++i){
   const float r=rgb[i*3],g=rgb[i*3+1],b=rgb[i*3+2],grey=r*.30f+g*.59f+b*.11f;
   const auto put=[&](size_t c,float v){cells.pool[start+i*3+c]=uint16_t(std::clamp((grey+(v-grey)*1.12f)*1.38f,0.f,600.f));};
   put(0,r);put(1,g);put(2,b);
  }
  cells.index.emplace(key,uint32_t(start));return cells.pool.data()+start;
 }
};

// The pictures of the map that are on screen, kept and painted again only where the map changed. One call paints for up to
// `budget` milliseconds; until its turn comes a place shows what is known of it (the same place from another zoom, or the
// plain colours), and Pending() asks for another call.
class Sheet {
public:
 static constexpr double RepaintMs=400;                 // a place that keeps changing is painted again at most this often
 static constexpr size_t MaxPictures=220;               // 256 KB each
 static constexpr int MinLevel=-2;                      // a quarter of a pixel per block
private:
 struct Picture{std::vector<uint32_t> px;bool real=false,old=true;double paintedAt=-1e18;uint64_t used=0;};
 struct Key{int level,x,z;bool operator<(const Key& o)const{return std::tie(level,x,z)<std::tie(o.level,o.x,o.z);}};
 Store& colours_;Store& land_;Store& blocks_;Painter painter_;uint32_t background_;std::function<double()> clock_;
 std::map<Key,Picture> pictures_;uint64_t opened_=0;uint64_t serial_=0,seen_=0;bool pending_=false;size_t keep_=MaxPictures;
 std::vector<uint32_t> patch_,part_,line_[2],mixed_;std::vector<const uint32_t*> shown_;std::vector<uint32_t> at_;std::vector<std::array<uint16_t,8>> weight_;
 static int FloorDiv(long long a,int b){return int(a>=0?a/b:-((-a+b-1)/b));}
 static int BlocksOf(int level){return level>=0?PictureSide>>level:PictureSide<<-level;}

 // Pictures with a block that changed (or one beside it: its light and shadow come from there too).
 void MarkChanged(){
  const uint64_t now=colours_.Revision()+land_.Revision()+blocks_.Revision();if(now==seen_)return;seen_=now;
  auto pieces=colours_.TakeChanged();for(Store* s:{&land_,&blocks_}){auto more=s->TakeChanged();pieces.insert(more.begin(),more.end());}
  if(pieces.size()>4000){for(auto& [k,p]:pictures_)p.old=true;return;}
  for(const auto& [cx,cz]:pieces)for(int level=MinLevel;level<=MaxZoomLevel;++level){
   const int n=BlocksOf(level),x1=FloorDiv(cx*16ll+18,n),z1=FloorDiv(cz*16ll+18,n);
   for(int z=FloorDiv(cz*16ll-3,n);z<=z1;++z)for(int x=FloorDiv(cx*16ll-3,n);x<=x1;++x)if(auto it=pictures_.find({level,x,z});it!=pictures_.end())it->second.old=true;
  }
 }
 void Paint(const Key& k,std::vector<uint32_t>& out){
  if(k.level>=0){painter_.Paint(colours_,land_,blocks_,k.level,k.x,k.z,background_,out);return;}
  // Less than a pixel per block: the pictures of one pixel per block, averaged.
  const int f=1<<-k.level,side=PictureSide/f;out.resize(size_t(PictureSide)*PictureSide);
  for(int v=0;v<f;++v)for(int u=0;u<f;++u){
   const Key full{0,k.x*f+u,k.z*f+v};const auto known=pictures_.find(full);const std::vector<uint32_t>* from=&part_;
   if(known!=pictures_.end()&&known->second.real&&!known->second.old)from=&known->second.px;
   else painter_.Paint(colours_,land_,blocks_,0,full.x,full.z,background_,part_);
   for(int y=0;y<side;++y)for(int x=0;x<side;++x){
    uint32_t r=0,g=0,b=0;for(int j=0;j<f;++j)for(int i=0;i<f;++i){const uint32_t p=(*from)[size_t(y*f+j)*PictureSide+x*f+i];r+=(p>>16)&255;g+=(p>>8)&255;b+=p&255;}
    out[size_t(v*side+y)*PictureSide+u*side+x]=0xff000000u|r/(f*f)<<16|g/(f*f)<<8|b/(f*f);
   }
  }
 }
 // Until a picture is painted: the same place out of the zooms next to it, else the plain colours.
 void Meanwhile(const Key& k,std::vector<uint32_t>& out){
  constexpr int half=PictureSide/2;out.assign(size_t(PictureSide)*PictureSide,background_);
  const auto wide=pictures_.find({k.level-1,FloorDiv(k.x,2),FloorDiv(k.z,2)});const bool have=wide!=pictures_.end()&&wide->second.real;
  if(have){const int ox=(k.x&1)*half,oz=(k.z&1)*half;for(int y=0;y<PictureSide;++y)for(int x=0;x<PictureSide;++x)out[size_t(y)*PictureSide+x]=wide->second.px[size_t(oz+y/2)*PictureSide+ox+x/2];}
  else if(k.level>=0){
   const int z=1<<k.level,n=PictureSide>>k.level;
   for(int j=0;j<n;++j)for(int i=0;i<n;++i){const uint32_t c=colours_.Color(k.x*n+i,k.z*n+j);if(!(c&0x80000000u))continue;
    for(int y=0;y<z;++y)std::fill_n(out.data()+size_t(j*z+y)*PictureSide+i*z,z,0xff000000u|(c&0xffffff));}
  }
  for(int v=0;v<2;++v)for(int u=0;u<2;++u){const auto finer=pictures_.find({k.level+1,k.x*2+u,k.z*2+v});if(finer==pictures_.end()||!finer->second.real)continue;
   for(int y=0;y<half;++y)for(int x=0;x<half;++x)out[size_t(v*half+y)*PictureSide+u*half+x]=finer->second.px[size_t(y*2)*PictureSide+x*2];}
 }
 // Makes shown_ (columns x rows) the pictures under source pixels [gx, gx+w) x [gz, gz+h) of this level.
 int Gather(int level,long long gx,long long gz,int w,int h,double budget){
  const int x0=FloorDiv(gx,PictureSide),z0=FloorDiv(gz,PictureSide),columns=FloorDiv(gx+w-1,PictureSide)-x0+1,rows=FloorDiv(gz+h-1,PictureSide)-z0+1;
  const double started=clock_();std::vector<std::map<Key,Picture>::iterator> at(size_t(columns)*rows);
  for(int j=0;j<rows;++j)for(int i=0;i<columns;++i){
   const Key key{level,x0+i,z0+j};auto [it,fresh]=pictures_.try_emplace(key);at[size_t(j)*columns+i]=it;it->second.used=serial_;
   if(fresh)Meanwhile(key,it->second.px);
  }
  // The ones never painted first, from the middle of the view outwards.
  std::vector<std::pair<int,size_t>> order;const double now=clock_();
  for(size_t i=0;i<at.size();++i){const auto& p=at[i]->second;if(!p.old)continue;
   if(p.real&&now-p.paintedAt<RepaintMs){pending_=true;continue;}
   const int dx=int(i)%columns*2-columns+1,dz=int(i)/columns*2-rows+1;order.emplace_back(dx*dx+dz*dz+(p.real?1000000:0),i);}
  std::sort(order.begin(),order.end());
  for(const auto& turn:order){const size_t i=turn.second;
   const double t=clock_();if(!(t-started<budget)){pending_=true;break;}
   auto& [key,p]=*at[i];Paint(key,p.px);p.real=true;p.old=false;p.paintedAt=t;
  }
  shown_.resize(at.size());for(size_t i=0;i<at.size();++i)shown_[i]=at[i]->second.px.data();
  return columns;
 }
 // One row of source pixels out of the pictures Gather found.
 void Row(long long gx,int w,int column,int columns,int inRow,int row,uint32_t* to)const{
  int x=int(gx-(long long)column*PictureSide);
  for(int i=0,left=w;left>0&&i<columns;++i){const int n=std::min(left,PictureSide-x);std::copy_n(shown_[size_t(row)*columns+i]+size_t(inRow)*PictureSide+x,n,to);to+=n;left-=n;x=0;}
 }
 // a..b by w/256, two colours at a time.
 static uint32_t Mix(uint32_t a,uint32_t b,uint32_t w){
  const uint32_t rb=(((a&0xff00ffu)*(256-w)+(b&0xff00ffu)*w)>>8)&0xff00ffu,g=((((a>>8)&0xffu)*(256-w)+((b>>8)&0xffu)*w))&0xff00u;
  return 0xff000000u|rb|g;
 }
 // a..b by w/256 for a whole row.
 static void MixRows(const uint32_t* a,const uint32_t* b,uint32_t w,int n,uint32_t* to){
  const __m128i zero=_mm_setzero_si128(),wa=_mm_set1_epi16(short(256-w)),wb=_mm_set1_epi16(short(w));int x=0;
  const auto mix=[&](__m128i p,__m128i q){return _mm_srli_epi16(_mm_add_epi16(_mm_mullo_epi16(p,wa),_mm_mullo_epi16(q,wb)),8);};
  for(;x+4<=n;x+=4){const __m128i p=_mm_loadu_si128(reinterpret_cast<const __m128i*>(a+x)),q=_mm_loadu_si128(reinterpret_cast<const __m128i*>(b+x));
   _mm_storeu_si128(reinterpret_cast<__m128i*>(to+x),_mm_packus_epi16(mix(_mm_unpacklo_epi8(p,zero),_mm_unpacklo_epi8(q,zero)),mix(_mm_unpackhi_epi8(p,zero),_mm_unpackhi_epi8(q,zero))));}
  for(;x<n;++x)to[x]=Mix(a[x],b[x],w);
 }
 // Every pixel out of the two source pixels round it (at_, weight_).
 void Stretch(const uint32_t* from,int width,uint32_t* to)const{
  const __m128i zero=_mm_setzero_si128(),solid=_mm_set1_epi32(int(0xff000000u));const uint32_t* at=at_.data();const auto* weight=weight_.data();
  const auto two=[&](int x){return _mm_mullo_epi16(_mm_unpacklo_epi8(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(from+at[x])),zero),_mm_loadu_si128(reinterpret_cast<const __m128i*>(weight[x].data())));};
  int x=0;
  for(;x+2<=width;x+=2){const __m128i a=two(x),b=two(x+1),sum=_mm_srli_epi16(_mm_add_epi16(_mm_unpacklo_epi64(a,b),_mm_unpackhi_epi64(a,b)),8);
   _mm_storel_epi64(reinterpret_cast<__m128i*>(to+x),_mm_or_si128(_mm_packus_epi16(sum,sum),solid));}
  for(;x<width;++x)to[x]=Mix(from[at[x]],from[at[x]+1],weight[x][4]);
 }
 void Evict(){
  if(pictures_.size()<=keep_)return;
  std::vector<std::pair<uint64_t,Key>> spare;for(const auto& [k,p]:pictures_)if(p.used!=serial_)spare.emplace_back(p.used,k);
  std::sort(spare.begin(),spare.end(),[](const auto& a,const auto& b){return a.first<b.first;});
  for(size_t i=0;i<spare.size()&&pictures_.size()>keep_;++i)pictures_.erase(spare[i].second);
 }
 static bool Sensible(const MyClientMap::View& v){return std::isfinite(v.x)&&std::isfinite(v.z)&&std::isfinite(v.zoom)&&v.zoom>0&&std::abs(v.x)<=30000000&&std::abs(v.z)<=30000000;}
 // The pictures' size nearest to this zoom: they are drawn at 2/3 to 4/3 of their own size.
 static int LevelFor(double zoom){int l=MinLevel;while(l<MaxZoomLevel&&std::ldexp(1.0,l)<zoom*.75-1e-9)++l;return l;}
 void Begin(){if(const uint64_t now=colours_.Opened()+land_.Opened()+blocks_.Opened();now!=opened_){opened_=now;pictures_.clear();}MarkChanged();pending_=false;++serial_;}
public:
 Sheet(Store& colours,Store& land,Store& blocks,Painter::ArtFor art,uint32_t background,std::function<double()> clock)
  :colours_(colours),land_(land),blocks_(blocks),painter_(std::move(art)),background_(background),clock_(std::move(clock)){}
 bool Pending()const{return pending_;}
 size_t Count()const{return pictures_.size();}
 void Keep(size_t pictures){keep_=std::min(pictures,MaxPictures);}
 // New block pictures arrived (or another texture pack): everything is painted again, a little at a time.
 void ArtChanged(){painter_.ArtChanged();for(auto& [k,p]:pictures_){p.old=true;p.paintedAt=-1e18;}}
 // The map with its middle at (view.x, view.z), north up (view.angle is not used). out: width*height pixels.
 void Draw(const MyClientMap::View& view,int width,int height,double budget,std::vector<uint32_t>& out){
  Begin();out.resize(size_t(width)*height);
  if(!Sensible(view)){std::fill(out.begin(),out.end(),background_);return;}
  const int level=LevelFor(view.zoom);const double own=std::ldexp(1.0,level),scale=view.zoom/own;
  if(std::abs(scale-1)<1e-6){
   const long long gx=(long long)std::floor(view.x*own)-width/2,gz=(long long)std::floor(view.z*own)-height/2;
   const int columns=Gather(level,gx,gz,width,height,budget),x0=FloorDiv(gx,PictureSide),z0=FloorDiv(gz,PictureSide);
   for(int y=0;y<height;++y){const int row=FloorDiv(gz+y,PictureSide);Row(gx,width,x0,columns,int(gz+y-(long long)row*PictureSide),row-z0,out.data()+size_t(y)*width);}
  } else {
   const double left=view.x*own+(.5-width/2)/scale-.5,top=view.z*own+(.5-height/2)/scale-.5;
   const long long gx=(long long)std::floor(left),gz=(long long)std::floor(top);const double fx=left-double(gx),fz=top-double(gz);
   const int w=int(std::ceil(fx+(width-1)/scale))+2,h=int(std::ceil(fz+(height-1)/scale))+2;
   const int columns=Gather(level,gx,gz,w,h,budget),x0=FloorDiv(gx,PictureSide),z0=FloorDiv(gz,PictureSide);
   at_.resize(size_t(width));weight_.resize(size_t(width));
   for(int x=0;x<width;++x){const double u=fx+x/scale;const uint16_t right=uint16_t((u-std::floor(u))*256),left256=uint16_t(256-right);at_[size_t(x)]=uint32_t(u);weight_[size_t(x)]={left256,left256,left256,left256,right,right,right,right};}
   line_[0].resize(size_t(w));line_[1].resize(size_t(w));mixed_.resize(size_t(w));
   int have[2]={-1,-1};
   const auto line=[&](int y)->const uint32_t*{const int slot=y&1;if(have[slot]!=y){const int row=FloorDiv(gz+y,PictureSide);Row(gx,w,x0,columns,int(gz+y-(long long)row*PictureSide),row-z0,line_[slot].data());have[slot]=y;}return line_[slot].data();};
   for(int y=0;y<height;++y){
    const double v=fz+y/scale;const int yi=int(v);const uint32_t wy=uint32_t((v-yi)*256);const uint32_t* a=line(yi);const uint32_t* b=line(yi+1);
    MixRows(a,b,wy,w,mixed_.data());
    Stretch(mixed_.data(),width,out.data()+size_t(y)*width);
   }
  }
  Evict();
 }
 // The same, turned by view.angle (the minimap that turns with you), smoothed between pixels; only inside `radius` of the
 // middle (0 = everywhere).
 void DrawTurned(const MyClientMap::View& view,int width,int height,int radius,double budget,std::vector<uint32_t>& out){
  if(view.angle==0){Draw(view,width,height,budget,out);return;}
  const int side=(radius>0?2*radius:int(std::ceil(std::hypot(width,height))))+6;const double c=std::cos(view.angle),s=std::sin(view.angle);
  Draw(view,side,side,budget,patch_);out.assign(size_t(width)*height,background_);
  if(!Sensible(view)||!std::isfinite(view.angle))return;
  const double fx=view.x*view.zoom-std::floor(view.x*view.zoom)+side/2-.5,fz=view.z*view.zoom-std::floor(view.z*view.zoom)+side/2-.5;
  for(int py=0;py<height;++py){const double dy=py-height/2+.5;int x0=0,x1=width;
   if(radius>0){const double r=double(radius)*radius-dy*dy;if(r<=0)continue;const int half=int(std::sqrt(r))+1;x0=std::max(0,width/2-half);x1=std::min(width,width/2+half);}
   for(int px=x0;px<x1;++px){const double dx=px-width/2+.5,x=fx+dx*c-dy*s,y=fz+dx*s+dy*c;
    const int xi=int(x),yi=int(y);if(xi<0||yi<0||xi+1>=side||yi+1>=side)continue;
    const uint32_t wx=uint32_t((x-xi)*256),wy=uint32_t((y-yi)*256);const uint32_t* a=&patch_[size_t(yi)*side+xi];
    out[size_t(py)*width+px]=Mix(Mix(a[0],a[1],wx),Mix(a[side],a[side+1],wx),wy);}
  }
 }
};
}
