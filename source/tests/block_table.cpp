#include "BlockTable.h"
#include "BiomeTable.h"
#include <cassert>
#include <iostream>
#include <set>
#include <string>
using namespace MyClientMap;
int main(){
 // The numbers are in every saved map: a name may be added at the end, never moved. These are the first list's.
 static_assert(BlockCount>=1493 && BlockCount<=BlockMax);
 assert(BlockIndex("minecraft:acacia_button")==1 && BlockIndex("acacia_button")==1);
 assert(BlockName(1)=="acacia_button" && BlockName(1493)=="zombie_head");
 std::set<std::string_view> all;
 for(unsigned n=1;n<=BlockCount;++n){assert(!BlockName(n).empty() && all.insert(BlockName(n)).second);assert(BlockIndex(BlockName(n))==n);}
 assert(BlockIndex("grass_block") && BlockIndex("water") && BlockIndex("short_grass"));
 assert(BlockIndex("minecraft:no_such_block")==0 && BlockIndex("addon:thing")==0 && BlockIndex("")==0);
 assert(BlockName(0).empty() && BlockName(BlockCount+1).empty());
 // Every biome has its colours; the game's own name of the soul sand valley is known (it was "unknown" before).
 static_assert(std::size(kBiomeLook)==std::size(kBiomes));
 assert(BiomeLookAt(BiomeIndex("minecraft:plains")).grass==0x92bc58);
 assert(BiomeIndex("soulsand_valley")!=BiomeUnknown && BiomeIndex("soulsand_valley")>87 && BiomeIndex("legacy_frozen_ocean")==87);
 assert(BiomeLookAt(0).grass==BiomeLookAt(1).grass && BiomeLookAt(BiomeUnknown).water==BiomeLookAt(1).water);   // not read: as plains
 std::cout<<"block table ok\n";
}
