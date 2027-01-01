#include "GameDataMirror.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <vector>
#include <cstdint>
using namespace MyClientGameData;

// Synthetic bytes only: no game files or image assets are used by this test.
static void U32(std::vector<uint8_t>& bytes, size_t at, uint32_t value) {
 for (unsigned i=0;i<4;++i) bytes[at+i]=uint8_t(value>>(8*i));
}
static std::vector<uint8_t> Archive() {
 std::vector<uint8_t> bytes(16+2*256+5,0);
 const uint8_t magic[]={0x7d,0x27,0x25,0xb1,0xa0,0x52,0x70,0x26};
 std::memcpy(bytes.data(),magic,8);U32(bytes,8,2);U32(bytes,12,1);
 bytes[16]=5;std::memcpy(bytes.data()+17,"a.png",5);U32(bytes,16+248,0);U32(bytes,16+252,3);
 bytes[272]=6;std::memcpy(bytes.data()+273,"b.json",6);U32(bytes,272+248,3);U32(bytes,272+252,2);
 std::memcpy(bytes.data()+528,"abc{}",5);return bytes;
}
static void ParserTests() {
 std::vector<BrEntry> entries;size_t start=0;
 auto bytes=Archive();
 assert(ParseBrArchive(bytes.data(),bytes.size(),entries,start));
 assert(start==528 && entries.size()==2);
 assert(entries[0].name=="a.png" && entries[0].offset==0 && entries[0].size==3);
 assert(entries[1].name=="b.json" && entries[1].offset==3 && entries[1].size==2);
 assert(std::memcmp(bytes.data()+start+entries[0].offset,"abc",3)==0);
 auto empty=bytes;empty.resize(16);U32(empty,8,0);
 assert(ParseBrArchive(empty.data(),empty.size(),entries,start) && entries.empty() && start==16);
 U32(bytes,272+252,0); // zero-byte entries are valid
 assert(ParseBrArchive(bytes.data(),bytes.size(),entries,start) && entries[1].size==0);
 const auto bad=[&](std::vector<uint8_t> corrupt){
  entries={{"stale",0,1}};start=123;
  assert(!ParseBrArchive(corrupt.data(),corrupt.size(),entries,start));
  assert(entries.empty() && start==0); // never expose a partial archive
 };
 for(size_t n=0;n<16;++n) bad(std::vector<uint8_t>(n,0));
 auto b=Archive();b[0]^=1;bad(b);
 b=Archive();U32(b,12,2);bad(b);
 b=Archive();U32(b,8,3);bad(b);
 b=Archive();U32(b,8,UINT32_MAX);bad(b);
 b=Archive();U32(b,16+248,6);bad(b);
 b=Archive();U32(b,16+252,6);bad(b);
 b=Archive();U32(b,16+248,UINT32_MAX);U32(b,16+252,UINT32_MAX);bad(b);
 b=Archive();b[16]=0;bad(b);
 for(unsigned length:{248u,255u}){b=Archive();b[16]=uint8_t(length);bad(b);}
 for(const char* name:{"a/b.png","a\\b.png","..png","a..png","a:b.png"}){
  b=Archive();b[272]=uint8_t(std::strlen(name));std::memcpy(b.data()+273,name,std::strlen(name));bad(b);
 }
 b=Archive();b[273]=0;bad(b);
 b=Archive();b[273]=0x80;bad(b);
 assert(!ParseBrArchive(nullptr,16,entries,start));
 // Boundary: the last record can end exactly at EOF; one missing payload byte invalidates the whole input.
 b=Archive();b.pop_back();bad(b);
 // Maximum legal name length fits before the offset field.
 b=Archive();b[16]=247;std::memset(b.data()+17,'x',247);
 assert(ParseBrArchive(b.data(),b.size(),entries,start) && entries[0].name.size()==247);
}
// The six pictures and the letters the title screen needs come before everything else: the whole copy takes up to half a
// minute, and until then the home screen had a sharp background and its Replays button other letters (author, 2027-01-01).
static void FirstTests() {
 namespace fs = std::filesystem;
 const fs::path base=fs::temp_directory_path()/"originx_mirror_first",from=base/"game",to=base/"copy";
 fs::remove_all(base);
 const auto put=[](const fs::path& f,const std::string& text){fs::create_directories(f.parent_path());std::ofstream(f,std::ios::binary)<<text;};
 const auto read=[](const fs::path& f){std::ifstream in(f,std::ios::binary);return std::string(std::istreambuf_iterator<char>(in),{});};
 const auto archive=[](const std::vector<std::pair<std::string,std::string>>& files){
  std::vector<uint8_t> b(16+files.size()*256,0);const uint8_t magic[]={0x7d,0x27,0x25,0xb1,0xa0,0x52,0x70,0x26};
  std::memcpy(b.data(),magic,8);U32(b,8,uint32_t(files.size()));U32(b,12,1);
  uint32_t offset=0;std::string body;
  for(size_t i=0;i<files.size();++i){const size_t at=16+i*256;b[at]=uint8_t(files[i].first.size());std::memcpy(b.data()+at+1,files[i].first.data(),files[i].first.size());
   U32(b,at+248,offset);U32(b,at+252,uint32_t(files[i].second.size()));offset+=uint32_t(files[i].second.size());body+=files[i].second;}
  return std::string(b.begin(),b.end())+body;};
 std::vector<std::pair<std::string,std::string>> ui{{"heart.png","heart"}};
 for(int i=0;i<6;++i) ui.push_back({"panorama_"+std::to_string(i)+".png","sky"+std::to_string(i)});
 put(from/"vanilla/__brarchive/textures/ui.brarchive",archive(ui));
 put(from/"vanilla/__brarchive/font.brarchive",archive({{"default8.png","letters"},{"glyph_E0.png","other"}}));
 put(from/"vanilla/textures/ui/panorama_2.png","loose");                       // a loose file wins over the archive
 put(from/"vanilla/textures/items/arrow.png","item");
 put(from/"vanilla_1.26.0/textures/ui/panorama_0.png","newer");
 put(from/"vanilla_bad/__brarchive/font.brarchive","not an archive");
 put(from/"editor/textures/ui/panorama_0.png","editor");
 assert(CopyFirst(from,to)==8);
 assert(read(to/"vanilla/textures/ui/panorama_0.png")=="sky0" && read(to/"vanilla/textures/ui/panorama_5.png")=="sky5");
 assert(read(to/"vanilla/textures/ui/panorama_2.png")=="loose" && read(to/"vanilla/font/default8.png")=="letters");
 assert(read(to/"vanilla_1.26.0/textures/ui/panorama_0.png")=="newer");
 assert(!fs::exists(to/"vanilla/textures/items") && !fs::exists(to/"vanilla/textures/ui/heart.png") && !fs::exists(to/"editor"));   // the rest: the copy after it
 assert(CopyFirst(base/"none",to)==0);
 fs::remove_all(base);
}
int main(){
 assert(Wanted("blocks.json")); assert(Wanted("textures/item_texture.json")); assert(Wanted("textures/terrain_texture.json"));
 assert(Wanted("textures/items/diamond_pickaxe.png")); assert(Wanted("textures/blocks/stone.png")); assert(Wanted("textures/blocks/deepslate/deepslate_top.png"));
 assert(Wanted("textures/items/leather_helmet.tga")); assert(Wanted("textures/ui/empty_armor_slot_helmet.png"));
 // Home Screen's background is made from the title screen's six pictures (test371: they were not copied, so nothing was blurred).
 for(int i=0;i<6;++i){const std::string p="textures/ui/panorama_"+std::to_string(i)+".png";assert(Wanted(p));assert(Priority(p));}
 assert(!Wanted("textures/ui/panorama_overlay.png")); assert(!Wanted("textures/ui/panorama_6.png")); assert(!Wanted("textures/ui/sub/panorama_0.png")); assert(!Wanted("textures/ui/panoramahdr_0.hdr"));
 assert(Wanted("texts/ja_jp.lang")); assert(Wanted("pack_icon.png"));
 assert(!Wanted("textures/ui/hotbar.png")); assert(Wanted("textures/entity/zombie.png")); assert(!Wanted("sounds/x.ogg"));
 assert(!Wanted("textures/blocks/stone.json")); assert(!Wanted("texts/sub/x.lang")); assert(!Wanted("texts/x.txt"));
 // Potion Effects: the game's effect pictures with their frame, and its letters.
 for(const char* path:{"textures/ui/speed_effect.png","textures/ui/hud_mob_effect_background.png","font/default8.png","textures/ui/heart.png","textures/ui/heart_half.png","textures/ui/heart_background.png"}) assert(Wanted(path) && Priority(path));
 assert(!Wanted("textures/ui/hunger_effect_flash_full.png")); assert(!Wanted("font/glyph_e1.png")); assert(!Wanted("textures/ui/heart_flash.png")); assert(!Wanted("textures/ui/sub/speed_effect.png"));
 assert(BrArchiveDir("__brarchive/textures/items.brarchive")=="textures/items");
 assert(BrArchiveDir("__brarchive/textures.brarchive")=="textures");
 assert(BrArchiveDir("__brarchive/textures/entity/chest.brarchive")=="textures/entity/chest");
 for(const char* path:{"textures/items.brarchive","__brarchive/textures.zip","x/__brarchive/textures.brarchive","__brarchive/.brarchive","__brarchive/../escape.brarchive","__brarchive/textures/../escape.brarchive","__brarchive/C:/items.brarchive","__brarchive/textures\\items.brarchive"})
  assert(BrArchiveDir(path).empty());
 assert(Priority("textures/items/arrow.png"));
 assert(Priority("textures/ui/empty_armor_slot_helmet.png"));
 const auto key = MirrorKey(LR"(C:\A\26.51.1)");
 assert(key == "b2d499b37a688a96");
 assert(key == MirrorKey(LR"(c:\a\26.51.1\/)"));
 assert(MirrorKey(L"").empty());
 assert(key != MirrorKey(LR"(C:\A\26.60.5)"));
 assert(Priority("textures/item_texture.json"));
 assert(Priority("textures/terrain_texture.json"));
 assert(Priority("blocks.json"));
 assert(!Priority("textures/entity/x.png"));
 assert(!Priority("texts/en_US.lang"));
 assert(Priority("textures/blocks/stone.png"));
 assert(!Priority("textures/ui/hotbar.png"));
 assert(!Wanted("textures/items/notes.txt")); // priority still requires Wanted
 ParserTests();
 FirstTests();
 // The DLL says which copy belongs to the running game: the two sides can see its folder under different names.
 assert(RunningKey(RunningText(1234,key),1234)==key);
 assert(RunningKey(RunningText(1234,key),1235).empty());                 // another game's, or an earlier run's
 for(const char* text:{"","1234|","1234|b2d499b37a688a9","1234|b2d499b37a688a96x","1234|../../elsewhere00","|b2d499b37a688a96","b2d499b37a688a96"})
  assert(RunningKey(text,1234).empty());
 assert(RunningKey(RunningText(0,key),0).empty());                       // no game
 std::puts("game data mirror ok");}
