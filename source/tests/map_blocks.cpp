// Which picture a block has on the map, and the 16x16 made of it (MapBlocks.h, test350).
#include "../MapBlocks.h"
#include <cassert>
#include <iostream>
using namespace MyClientMapLook;
int main(){
 SlotIcons::PackData pack;
 pack.terrainTextures=SlotIcons::ParseJson(R"({"grass_top":{"textures":["textures/blocks/grass_top","textures/blocks/x"]},"grass_carried_top":{"textures":"textures/blocks/grass_carried"},
  "still_water_grey":{"textures":"textures/blocks/water_still_grey"},"flowing_water_grey":{"textures":"textures/blocks/water_flow_grey"},"log_top":{"textures":"textures/blocks/log_oak_top"},"log_side":{"textures":"textures/blocks/log_oak"},
  "wheat":{"textures":["textures/blocks/wheat_stage_0","textures/blocks/wheat_stage_1","textures/blocks/wheat_stage_7"]},"sunflower_additional":{"textures":"textures/blocks/double_plant_grass_top"},"tall_grass_top":{"textures":"textures/blocks/up"},
  "seaLantern":{"textures":"textures/blocks/sea_lantern"},"glass_red":{"textures":"textures/blocks/glass_red"},"waterlily":{"textures":[{"path":"textures/blocks/waterlily","tint_color":"#208030"}]},
  "dirt":{"textures":["textures/blocks/dirt","textures/blocks/coarse_dirt"]},"bubble":{"textures":"textures/blocks/bubble"}, "bed_bottom":{"textures":"textures/blocks/planks_oak"},"fire":{"textures":"textures/blocks/campfire"},"loglit":{"textures":"textures/blocks/campfire_log_lit"}})");
 pack.blocks=SlotIcons::ParseJson(R"({"grass":{"textures":{"up":"grass_top","side":"log_side"},"carried_textures":{"up":"grass_carried_top"}},"water":{"textures":{"down":"still_water_grey","side":"flowing_water_grey","up":"still_water_grey"}},
  "oak_log":{"textures":{"up":"log_top","side":"log_side"}},"wheat":{"textures":"wheat"},"tall_grass":{"textures":{"up":"tall_grass_top","side":"sunflower_additional"}},"seaLantern":{"textures":"seaLantern"},"red_stained_glass":{"textures":"glass_red"},
  "waterlily":{"textures":"waterlily","carried_textures":"x"},"dirt":{"textures":"dirt"},"bubble_column":{"textures":{"up":"bubble"}},"bed":{"textures":"bed_bottom"},"campfire":{"textures":{"up":"fire","side":"loglit"}},"side_only":{"textures":{"side":"dirt"}},"odd":{"textures":"no_such_key"}})");
 const auto top=[&](const char* id){return TopTexture(pack,id);};
 assert(top("grass_block")=="textures/blocks/grass_top");          // the grey one the biome colours, not the inventory's green one
 assert(top("water")=="textures/blocks/water_still_grey" && top("flowing_water")==top("water") && top("bubble_column")==top("water"));
 assert(top("oak_log")=="textures/blocks/log_oak_top" && top("dirt")=="textures/blocks/dirt");
 assert(top("wheat")=="textures/blocks/wheat_stage_7");            // grown: which stage it is is not known
 assert(top("tall_grass")=="textures/blocks/double_plant_grass_top");   // plants: seen from the side, as in the inventory
 assert(top("sea_lantern")=="textures/blocks/sea_lantern" && top("hard_red_stained_glass")=="textures/blocks/glass_red");
 assert(top("waterlily")=="textures/blocks/waterlily" && top("side_only")=="textures/blocks/dirt" && top("campfire")=="textures/blocks/campfire_log_lit");
 assert(top("bed").empty() && top("odd").empty() && top("not_a_block").empty() && top("").empty());   // drawn in the plain colour, as before
 // 16x16 out of any size, the colour weighed by how solid each pixel is.
 ItemIcons::Image big;big.w=big.h=64;big.bgra.assign(64*64,0xff204060u);for(int y=0;y<4;++y)for(int x=0;x<4;++x)big.bgra[size_t(y)*64+x]=x<2?0xffff0000u:0x000000ffu;
 Art a=MakeArt(big,"dirt");assert(a.px[1]==0xff204060u && (a.px[0]>>24)>=127 && (a.px[0]>>24)<=128 && (a.px[0]&0xffffff)==0xff0000 && a.tint==Tint::None && !a.leaves);
 ItemIcons::Image small;small.w=small.h=8;small.bgra.assign(64,0x80112233u);small.bgra[9]=0xffffffffu;
 a=MakeArt(small,"oak_leaves");assert(a.px[2*16+2]==0xffffffffu && a.px[3*16+3]==0xffffffffu && a.px[4*16+4]==0x80112233u && a.leaves && a.tint==Tint::Leaves);
 a=MakeArt(small,"water");assert((a.px[0]>>24)==255 && (a.px[0]&0xffffff)==0x112233);   // water's own see-through is the map's business
 ItemIcons::Image strip;strip.w=16;strip.h=48;strip.bgra.assign(16*48,0xff000000u);std::fill(strip.bgra.begin(),strip.bgra.begin()+256,0xffabcdefu);assert(MakeArt(SlotIcons::FirstFrame(strip),"lava").px[255]==0xffabcdefu);
 assert(MakeArt(ItemIcons::Image{},"dirt").px[0]==0);
 std::cout<<"map blocks ok\n";
}
