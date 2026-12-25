// The map's saved layers besides its colours: biome + height + water depth, and the blocks (test350).
#include "MapStore.h"
#include <cassert>
#include <iostream>
#include <memory>
using namespace MyClientMap;
namespace fs=std::filesystem;
int main(){
 const auto root=fs::temp_directory_path()/"originx-map-layers";std::error_code ec;fs::remove_all(root,ec);
 auto s=std::make_unique<Shared>();s->at=1;s->originX=-20;s->originZ=300;CopyText(s->world,96,"World");
 const int i=5*Window+7;const int wx=-20+7,wz=305;
 s->cells[i]=Cell(0x7fb238,4,true);s->heights[i]=-61;s->biomes[i]=3;s->blocks[i]=700;s->under[i]=12;
 const int j=6*Window+7;s->cells[j]=Cell(0x7fb238,0,true);s->heights[j]=319;s->biomes[j]=0;s->blocks[j]=0;   // an add-on's block, biome not read
 {Store land(root,Store::Land),blocks(root,Store::Blocks);
  assert(land.Update(*s)&&blocks.Update(*s));
  const uint32_t c=land.Color(wx,wz);
  assert(BiomeOf(c)==3 && HasHeight(c) && HeightOf(c)==-61 && DepthOf(c)==4);
  const uint32_t b=blocks.Color(wx,wz);assert(HasBlock(b) && TopOf(b)==700 && UnderOf(b)==12);
  assert(HeightOf(land.Color(wx,wz+1))==319 && BiomeOf(land.Color(wx,wz+1))==0 && HasHeight(land.Color(wx,wz+1)));
  assert(!HasBlock(blocks.Color(wx,wz+1)) && !HasBlock(blocks.Color(wx+1,wz)));
  // A biome that was read stays when a later look could not read it; the height is the new one.
  s->biomes[i]=0;s->heights[i]=70;assert(land.Update(*s));
  assert(BiomeOf(land.Color(wx,wz))==3 && HeightOf(land.Color(wx,wz))==70);
  // A block that became an add-on's: the old picture must not stay.
  s->blocks[i]=0;s->under[i]=0;assert(blocks.Update(*s));assert(!HasBlock(blocks.Color(wx,wz)) && (blocks.Color(wx,wz)&0x80000000u));
  s->blocks[i]=1493;s->under[i]=32767;assert(blocks.Update(*s));
  // Which 16-block pieces changed: only that one is told, once, and an unchanged look tells nothing.
  blocks.TakeChanged();assert(blocks.Update(*s) && blocks.TakeChanged().empty());
  s->under[i]=5;assert(blocks.Update(*s));
  const auto changed=blocks.TakeChanged();assert(changed.size()==1 && *changed.begin()==std::make_pair(ChunkCoord(wx),ChunkCoord(wz)) && blocks.TakeChanged().empty());
 }
 // Saved and read back; the layers are in folders of their own.
 Store land(root,Store::Land),blocks(root,Store::Blocks),colours(root);auto empty=std::make_unique<Shared>();
 empty->at=1;CopyText(empty->world,96,"World");assert(land.Update(*empty)&&blocks.Update(*empty)&&colours.Update(*empty));
 assert(TopOf(blocks.Color(wx,wz))==1493 && UnderOf(blocks.Color(wx,wz))==5 && HeightOf(land.Color(wx,wz))==70 && BiomeOf(land.Color(wx,wz))==3);
 assert(land.Folder().filename()=="overworld-biomes" && blocks.Folder().filename()=="overworld-blocks" && colours.Folder().filename()=="overworld");
 // A biome file from before test350 has no height: the map keeps drawing that place in its plain colours.
 const uint32_t before=Cell(12,0,true);assert(BiomeOf(before)==12 && !HasHeight(before));
 fs::remove_all(root,ec);std::cout<<"map layers ok\n";
}
