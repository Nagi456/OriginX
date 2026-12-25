#include "BiomeTable.h"
#include <cassert>
#include <iostream>
#include <set>
#include <string>
using namespace MyClientMap;
int main(){
 const uint8_t plains=BiomeIndex("plains");
 assert(plains>0 && plains<BiomeUnknown && BiomeIndex("minecraft:plains")==plains);
 assert(BiomeIndex("no_such_biome")==BiomeUnknown && BiomeIndex("")==BiomeUnknown);
 assert(BiomeName(BiomeIndex("roofed_forest"))==L"Dark Forest" && BiomeName(BiomeIndex("hell"))==L"Nether Wastes");
 assert(BiomeName(BiomeUnknown)==L"Unknown biome" && BiomeName(0).empty());
 std::set<std::string> ids;std::set<uint32_t> colors;
 for(const auto& b:kBiomes){assert(ids.insert(b.id).second);colors.insert(b.rgb);assert(b.rgb && b.rgb<=0xffffff);}
 assert(std::size(kBiomes)<BiomeUnknown && colors.size()>=std::size(kBiomes)/2);
 assert(BiomeColor(plains)==kBiomes[plains-1].rgb && BiomeColor(0)==0);
 std::cout<<"biome table ok\n";
}
