#pragma once
// The blocks' pictures for the map (MapLook.h): which texture a block shows from above, out of the player's active texture
// packs and the game's own files, made 16x16; and the mobs' faces (MobIcons.h). The files are read on another thread, so
// walking into new places never waits.
#include "MapLook.h"
#include "MobIcons.h"
#include "SlotIcons.h"
namespace MyClientMapLook {
// "" = this block has no picture the map can use: it is drawn in its plain colour, as before test350.
inline std::string TopTexture(const SlotIcons::PackData& pack,const std::string& id){
 using namespace SlotIcons;
 if(id=="bed"||EndsWith(id,"skull")||EndsWith(id,"_head")||EndsWith(id,"banner"))return {};   // their pictures there are planks: the game draws them itself
 std::string name=id=="flowing_water"||id=="bubble_column"?"water":id=="flowing_lava"?"lava":StartsWith(id,"hard_")?id.substr(5):id;
 const Json* block=pack.blocks.Get(name);
 static const std::pair<const char*,const char*> renamed[]={{"grass_block","grass"},{"sea_lantern","seaLantern"},{"iron_chain","chain"},{"trip_wire","tripWire"},{"lily_pad","waterlily"},{"sugar_cane","reeds"}};
 if(!block)for(const auto& [now,old]:renamed)if(name==now)block=pack.blocks.Get(old);
 const Json* textures=block?block->Get("textures"):nullptr;
 if(!textures)return {};
 static const char* const crops[]={"wheat","carrots","potatoes","beetroot","nether_wart","cocoa","torchflower_crop"};
 const bool grown=std::any_of(std::begin(crops),std::end(crops),[&](const char* c){return name==c;});
 const auto path=[&](const Json* key)->std::string{
  const Json* entry=key&&key->type==Json::String?pack.terrainTextures.Get(key->text):nullptr;const Json* list=entry?entry->Get("textures"):nullptr;
  if(grown&&list&&list->type==Json::Array&&!list->items.empty())return FirstPath(&list->items.back());
  return FirstPath(list);
 };
 if(textures->type==Json::String)return path(textures);
 // Plants are crossed pictures: what they look like is on their sides.
 static const char* const plant[]={"side","south","north","up"};static const char* const cube[]={"up","side","south","north"};
 for(const char* face:FlatBlock(name)||Contains(name,"campfire")?plant:cube)
  if(std::string found=path(textures->Get(face));!found.empty())return found;
 return {};
}
// `image`: not premultiplied. Bigger pictures (HD packs) are averaged, smaller ones repeated.
inline Art MakeArt(const ItemIcons::Image& image,std::string_view id){
 Art art;art.tint=TintOf(id);art.leaves=id.find("leaves")!=std::string_view::npos;
 if(image.w<=0||image.h<=0||image.bgra.size()<size_t(image.w)*image.h)return art;
 const bool solid=art.tint==Tint::Water;
 for(int y=0;y<16;++y)for(int x=0;x<16;++x){
  const int x0=x*image.w/16,x1=std::max(x0+1,(x+1)*image.w/16),y0=y*image.h/16,y1=std::max(y0+1,(y+1)*image.h/16);
  uint64_t r=0,g=0,b=0,a=0,n=0;
  for(int v=y0;v<y1;++v)for(int u=x0;u<x1;++u){const uint32_t p=image.bgra[size_t(v)*image.w+u],w=solid?255:p>>24;
   r+=uint64_t((p>>16)&255)*w;g+=uint64_t((p>>8)&255)*w;b+=uint64_t(p&255)*w;a+=w;++n;}
  if(a)art.px[size_t(y)*16+x]=uint32_t((a+n/2)/n)<<24|uint32_t((r+a/2)/a)<<16|uint32_t((g+a/2)/a)<<8|uint32_t((b+a/2)/a);
 }
 return art;
}
#ifdef _WIN32
// The blocks' pictures and the mobs' faces, read and made on one thread of their own. What is not there yet is nullptr (a
// plain colour, a dot) and comes with Collect.
class Pictures {
 struct Job{std::shared_ptr<const SlotIcons::Place> place;uint16_t block=0;unsigned mob=0;};
 struct Made{bool found=false;Art art;MyClientMobIcons::Icon icon;};
 struct Block{bool asked=false,made=false,found=false;Art art;};
 struct Mob{bool made=false;MyClientMobIcons::Icon icon;};
 std::vector<Block> blocks_;std::map<unsigned,Mob> mobs_;size_t waiting_=0;bool fresh_=false;double freshAt_=0;
 std::shared_ptr<const SlotIcons::Place> place_;std::unique_ptr<BackgroundMaker<Job,Made>> maker_;
 void Ask(const std::string& key,Job job){
  if(!maker_)maker_=std::make_unique<BackgroundMaker<Job,Made>>([reader=std::make_shared<SlotIcons::Reader>()](const Job& j){
   Made made;
   if(j.mob){
    if(const auto* look=MyClientMobIcons::LookOf(j.mob))made.icon=MyClientMobIcons::Compose(*look,reader->Sheet(j.place,look->texture));
   } else {
    const std::string name(MyClientMap::BlockName(j.block));
    if(const auto* image=reader->Find(j.place,[&](const SlotIcons::PackData& pack){return TopTexture(pack,name);})){made.art=MakeArt(*image,name);made.found=true;}
   }
   return made;});
  const bool first=job.mob!=0;maker_->Ask(key,std::move(job),first);
 }
public:
 Pictures():blocks_(size_t(MyClientMap::BlockCount)+1){}
 // The game folder, the active packs, or their files changed: everything is read again. True = the map must be painted again.
 bool At(const std::wstring& gameDir,const std::vector<std::filesystem::path>& packs,bool again){
  if(gameDir.empty())return false;
  if(!again&&place_&&place_->gameDir==gameDir&&place_->packs==packs)return false;
  place_=std::make_shared<const SlotIcons::Place>(SlotIcons::Place{gameDir,packs});if(maker_)maker_->Forget();
  blocks_.assign(blocks_.size(),Block{});mobs_.clear();waiting_=0;fresh_=false;return true;
 }
 const Art* Get(uint16_t id){
  if(!place_||!id||id>=blocks_.size())return nullptr;
  Block& b=blocks_[id];if(b.made)return b.found?&b.art:nullptr;
  if(!b.asked){b.asked=true;++waiting_;Ask(std::to_string(id),Job{place_,id,0});}
  return nullptr;
 }
 const MyClientMobIcons::Icon* Face(unsigned type){
  type&=255;if(!place_||!MyClientMobIcons::LookOf(type))return nullptr;
  const auto [it,fresh]=mobs_.try_emplace(type);
  if(fresh)Ask("mob"+std::to_string(type),Job{place_,0,type});
  return it->second.made&&it->second.icon.w?&it->second.icon:nullptr;
 }
 // Takes what was read. True when the ground should be painted again: all the blocks asked for are there, or it takes long.
 bool Collect(double nowMs){
  if(maker_)for(auto& [key,made]:maker_->Take()){
   if(key.rfind("mob",0)==0){Mob& m=mobs_[unsigned(std::stoul(key.substr(3)))];m.made=true;m.icon=std::move(made.icon);continue;}
   Block& b=blocks_[size_t(std::stoul(key))];if(!b.asked||b.made)continue;
   b.made=true;b.found=made.found;b.art=made.art;if(waiting_)--waiting_;
   if(made.found&&!fresh_){fresh_=true;freshAt_=nowMs;}
  }
  if(!fresh_||(waiting_&&nowMs-freshAt_<500))return false;
  fresh_=false;return true;
 }
};
#endif
}
