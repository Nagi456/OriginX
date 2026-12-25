#pragma once
// The game's block names, one fixed number each (BlockTable.inc, made by tools/make_map_tables.py). The DLL sends a map
// cell's block as this number and the HUD saves it in the map's files, so a name keeps its number for good.
// 0 = no number: a block of an add-on, or one that is newer than this table (the map shows its plain colour).
#include <cstdint>
#include <iterator>
#include <string_view>
#include <unordered_map>
namespace MyClientMap {
inline constexpr std::string_view kBlockNames[]={
#include "BlockTable.inc"
};
inline constexpr unsigned BlockCount=unsigned(std::size(kBlockNames)),BlockMax=32767;   // 15 bits in a saved cell
static_assert(BlockCount<=BlockMax);
inline std::string_view BlockName(unsigned n){return n>=1 && n<=BlockCount?kBlockNames[n-1]:std::string_view{};}
inline uint16_t BlockIndex(std::string_view id){
 static const std::unordered_map<std::string_view,uint16_t> index=[]{
  std::unordered_map<std::string_view,uint16_t> m;m.reserve(BlockCount*2);
  for(unsigned i=0;i<BlockCount;++i)m.emplace(kBlockNames[i],uint16_t(i+1));
  return m;}();
 if(id.substr(0,10)=="minecraft:")id.remove_prefix(10);
 const auto it=index.find(id);return it==index.end()?uint16_t(0):it->second;
}
}
