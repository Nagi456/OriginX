// One world's map was split in two folders: "<world>" and "<world>@127.0.0.1" (the game reports this PC's own
// address for your own world only some of the time). The author (2026-12-05): merge them, and make sure the data is
// safe while rewriting. Every case checks that nothing already saved is lost.
#include "MapStore.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace MyClientMap;
namespace fs = std::filesystem;
static std::string Bytes(const fs::path& p){std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
static void Text(const fs::path& p,const std::string& s){fs::create_directories(p.parent_path());std::ofstream f(p,std::ios::binary);f<<s;}
static Tile Paint(uint32_t rgb,int from,int to){Tile t;for(int z=0;z<TileSize;++z)for(int x=from;x<to;++x)t.cells[z*TileSize+x]=Cell(rgb,0,true);return t;}
static void Save(const fs::path& p,const Tile& t){fs::create_directories(p.parent_path());assert(SaveTile(p,t));}
static Tile Load(const fs::path& p){Tile t;assert(LoadTileAt(p,t)==TileLoad::Loaded);return t;}
static void Age(const fs::path& p,int seconds){fs::last_write_time(p,fs::file_time_type::clock::now()-std::chrono::seconds(seconds));}
// Every file under a folder with its bytes: compared before and after to prove a folder was not touched.
static std::map<std::string,std::string> Snapshot(const fs::path& dir){
 std::map<std::string,std::string> out;if(!fs::exists(dir))return out;
 for(auto& e:fs::recursive_directory_iterator(dir))if(e.is_regular_file())out[fs::relative(e.path(),dir).generic_string()]=Bytes(e.path());
 return out;
}
static const std::string W="My World#Ab3=";   // the identity the game sends (name#levelId)
int main(){
 const auto base=fs::temp_directory_path()/"originx-map-merge-test";
 fs::remove_all(base);
 {// 1. This PC's own address is no server: your own world keeps one folder whatever the game reports.
  assert(WorldKey("W","127.0.0.1")=="W" && WorldKey("W","localhost")=="W" && WorldKey("W","LocalHost")=="W" && WorldKey("W","::1")=="W");
  assert(WorldKey("W","127.4.5.6")=="W" && WorldKey("W","")=="W");
  assert(WorldKey("W","1.2.3.4")=="W@1.2.3.4" && WorldKey("W","127.example.com")=="W@127.example.com" && WorldKey("W","10.0.0.1")=="W@10.0.0.1");
  assert(LegacyWorldKey("W","127.0.0.1")=="W@127.0.0.1" && LegacyWorldKey("W","::1")=="W@__1");
 }
 {// 2. Tiles from the old folder are added; a tile in both keeps every painted cell of both.
  const auto root=base/"basic";const auto main=root/WorldKey(W,""),old=root/LegacyWorldKey(W,"127.0.0.1");
  Save(main/"overworld"/"0_0.bin",Paint(0x111111,0,100));      // left part explored in the main folder
  Save(old/"overworld"/"0_0.bin",Paint(0x222222,100,256));     // the rest in the old one
  Save(old/"overworld"/"-1_3.bin",Paint(0x333333,0,256));      // only in the old folder
  Save(old/"nether"/"5_5.bin",Paint(0x444444,10,20));
  Save(old/"overworld-biomes"/"0_0.bin",Paint(0x000007,0,256));
  Text(old/"overworld"/"9_9.bin.tmp","half written");           // leftovers stay in the backup only
  const auto mainBefore=Snapshot(main),oldBefore=Snapshot(old);
  std::vector<std::string> notes;
  assert(MergeLoopbackFolders(root,W,&notes)==MergeResult::Merged);
  const Tile t=Load(main/"overworld"/"0_0.bin");
  for(int z=0;z<TileSize;++z)for(int x=0;x<TileSize;++x)assert(t.cells[z*TileSize+x]==Cell(x<100?0x111111:0x222222,0,true));
  assert(Load(main/"overworld"/"-1_3.bin").cells==Paint(0x333333,0,256).cells);
  assert(Load(main/"nether"/"5_5.bin").cells==Paint(0x444444,10,20).cells);
  assert(Load(main/"overworld-biomes"/"0_0.bin").cells==Paint(0x000007,0,256).cells);
  assert(!fs::exists(main/"overworld"/"9_9.bin.tmp"));
  // The old folder is kept whole as "<old>.merged", and the main tile it changed is kept there as it was.
  assert(!fs::exists(old));auto kept=old;kept+=".merged";
  auto keptNow=Snapshot(kept);
  for(auto& [path,bytes]:oldBefore)assert(keptNow.at(path)==bytes);
  assert(keptNow.at("_main-before/overworld/0_0.bin")==mainBefore.at("overworld/0_0.bin"));
  assert(!notes.empty());
  // Nothing left to merge: a second call changes nothing.
  const auto after=Snapshot(root);
  assert(MergeLoopbackFolders(root,W,nullptr)==MergeResult::Nothing && Snapshot(root)==after);
 }
 {// 3. A cell painted in both: the newer file's colour.
  const auto root=base/"newer";const auto main=root/WorldKey(W,""),old=root/LegacyWorldKey(W,"127.0.0.1");
  Save(main/"overworld"/"0_0.bin",Paint(0xaaaaaa,0,256));Save(main/"overworld"/"1_0.bin",Paint(0xaaaaaa,0,256));
  Save(old/"overworld"/"0_0.bin",Paint(0xbbbbbb,0,256));Save(old/"overworld"/"1_0.bin",Paint(0xbbbbbb,0,256));
  Age(main/"overworld"/"0_0.bin",100);Age(old/"overworld"/"1_0.bin",100);   // 0_0: old is newer; 1_0: main is newer
  assert(MergeLoopbackFolders(root,W,nullptr)==MergeResult::Merged);
  assert(Load(main/"overworld"/"0_0.bin").cells==Paint(0xbbbbbb,0,256).cells);
  assert(Load(main/"overworld"/"1_0.bin").cells==Paint(0xaaaaaa,0,256).cells);
 }
 {// 4. A tile that cannot be read now (old or main): nothing at all is changed, and it is tried again later.
  for(int which=0;which<2;++which){
   const auto root=base/("unreadable"+std::to_string(which));const auto main=root/WorldKey(W,""),old=root/LegacyWorldKey(W,"127.0.0.1");
   Save(main/"overworld"/"0_0.bin",Paint(0x111111,0,100));Save(old/"overworld"/"0_0.bin",Paint(0x222222,100,256));
   Save(old/"overworld"/"7_7.bin",Paint(0x333333,0,256));
   const auto locked=(which?main:old)/"overworld"/"0_0.bin";
   MergeIo io;io.load=[&](const fs::path& p,Tile& t){return p==locked?TileLoad::Unreadable:LoadTileAt(p,t);};
   const auto before=Snapshot(root);
   assert(MergeLoopbackFolders(root,W,nullptr,io)==MergeResult::Deferred);
   assert(Snapshot(root)==before && fs::exists(old));
   assert(MergeLoopbackFolders(root,W,nullptr)==MergeResult::Merged);   // readable again: merged
   assert(Load(main/"overworld"/"7_7.bin").cells==Paint(0x333333,0,256).cells);
  }
 }
 {// 5. A tile file that is not a tile: the old one is skipped (kept in the backup), a broken main one is kept as .bad.
  const auto root=base/"corrupt";const auto main=root/WorldKey(W,""),old=root/LegacyWorldKey(W,"127.0.0.1");
  Text(old/"overworld"/"0_0.bin","not a tile");Save(old/"overworld"/"1_1.bin",Paint(0x555555,0,256));
  Text(main/"overworld"/"1_1.bin","broken main");
  assert(MergeLoopbackFolders(root,W,nullptr)==MergeResult::Merged);
  assert(!fs::exists(main/"overworld"/"0_0.bin"));
  assert(Load(main/"overworld"/"1_1.bin").cells==Paint(0x555555,0,256).cells);
  assert(Bytes(main/"overworld"/"1_1.bin.bad")=="broken main");
  auto kept=old;kept+=".merged";assert(Bytes(kept/"overworld"/"0_0.bin")=="not a tile");
 }
 {// 6. A write that fails part way: what was written is whole, the rest is untouched, and the next try finishes it.
  const auto root=base/"writefail";const auto main=root/WorldKey(W,""),old=root/LegacyWorldKey(W,"127.0.0.1");
  for(int i=0;i<4;++i){Save(main/"overworld"/(std::to_string(i)+"_0.bin"),Paint(0x111111,0,100));Save(old/"overworld"/(std::to_string(i)+"_0.bin"),Paint(0x222222,100,256));}
  const auto oldBefore=Snapshot(old),mainBefore=Snapshot(main);
  int saves=0;MergeIo io;io.save=[&](const fs::path& p,const Tile& t){return ++saves<=2 && SaveTile(p,t);};
  assert(MergeLoopbackFolders(root,W,nullptr,io)==MergeResult::Deferred);
  auto working=old;working+=".merging";
  auto workNow=Snapshot(working);for(auto& [path,bytes]:oldBefore)assert(workNow.at(path)==bytes);
  for(int i=0;i<4;++i){const Tile t=Load(main/"overworld"/(std::to_string(i)+"_0.bin"));   // each main tile: as before, or merged
   assert(t.cells==Paint(0x111111,0,100).cells || t.cells[200]==Cell(0x222222,0,true));assert(t.cells[50]==Cell(0x111111,0,true));}
  // The player explores more before the next try: a backup already made stays the first original.
  std::set<std::string> backedUp;for(auto& [path,bytes]:Snapshot(working))if(path.rfind("_main-before/",0)==0)backedUp.insert(path);
  assert(!backedUp.empty());
  for(int i=0;i<4;++i){const auto p=main/"overworld"/(std::to_string(i)+"_0.bin");Tile t=Load(p);if(t.cells[200]&0x80000000u)continue;
   for(int z=0;z<TileSize;++z){for(int x=0;x<10;++x)t.cells[z*TileSize+x]=Cell(0x999999,0,true);}
   Save(p,t);}
  assert(MergeLoopbackFolders(root,W,nullptr)==MergeResult::Merged);
  {auto keptNow=Snapshot(fs::path(old)+=".merged");for(auto& path:backedUp)assert(keptNow.at(path)==mainBefore.at(path.substr(13)));}
  for(int i=0;i<4;++i){const Tile t=Load(main/"overworld"/(std::to_string(i)+"_0.bin"));assert(t.cells[50]==Cell(0x111111,0,true) && t.cells[200]==Cell(0x222222,0,true));}
  auto kept=old;kept+=".merged";auto keptNow=Snapshot(kept);
  for(auto& [path,bytes]:oldBefore)assert(keptNow.at(path)==bytes);
 }
 {// 7. A tile that reads back different from what was written: the main tile is put back as it was.
  const auto root=base/"readback";const auto main=root/WorldKey(W,""),old=root/LegacyWorldKey(W,"127.0.0.1");
  Save(main/"overworld"/"0_0.bin",Paint(0x111111,0,100));Save(old/"overworld"/"0_0.bin",Paint(0x222222,100,256));
  const auto mainBefore=Bytes(main/"overworld"/"0_0.bin");
  bool lie=true;MergeIo io;io.save=[&](const fs::path& p,const Tile& t){Tile w=t;if(lie){w.cells[0]^=1;lie=false;}return SaveTile(p,w);};
  assert(MergeLoopbackFolders(root,W,nullptr,io)==MergeResult::Deferred);
  assert(Bytes(main/"overworld"/"0_0.bin")==mainBefore);
  assert(MergeLoopbackFolders(root,W,nullptr)==MergeResult::Merged);
 }
 {// 8. Waypoints: both lists kept without duplicates; one death point (the main folder's); mobs.flag kept if missing.
  const auto root=base/"waypoints";const auto main=root/WorldKey(W,""),old=root/LegacyWorldKey(W,"127.0.0.1");
  Text(main/"waypoints.txt","Home\t3\t1\t64\t2\t0\t1\t0\nDeath\t0\t5\t60\t5\t0\t1\t1\n");
  Text(old/"waypoints.txt","Home\t3\t1\t64\t2\t0\t1\t0\nMine\t1\t-50\t12\t40\t0\t1\t0\nDeath\t0\t9\t9\t9\t1\t1\t1\n");
  Text(old/"mobs.flag","0");
  const auto mainList=Bytes(main/"waypoints.txt");
  assert(MergeLoopbackFolders(root,W,nullptr)==MergeResult::Merged);
  assert(Bytes(main/"waypoints.txt")=="Home\t3\t1\t64\t2\t0\t1\t0\nDeath\t0\t5\t60\t5\t0\t1\t1\nMine\t1\t-50\t12\t40\t0\t1\t0\n");
  assert(Bytes(main/"mobs.flag")=="0");
  auto kept=old;kept+=".merged";assert(Bytes(kept/"_main-before"/"waypoints.txt")==mainList);
  // No main list yet: the old one is taken as it is.
  const auto root2=base/"waypoints2";const auto old2=root2/LegacyWorldKey(W,"127.0.0.1");
  Text(old2/"waypoints.txt","Base\t2\t0\t70\t0\t0\t0\t0\n");Text(root2/WorldKey(W,"")/"mobs.flag","1");Text(old2/"mobs.flag","0");
  assert(MergeLoopbackFolders(root2,W,nullptr)==MergeResult::Merged);
  assert(Bytes(root2/WorldKey(W,"")/"waypoints.txt")=="Base\t2\t0\t70\t0\t0\t0\t0\n" && Bytes(root2/WorldKey(W,"")/"mobs.flag")=="1");
 }
 {// 9. Only this world's own-PC folders: other worlds and real servers are left alone.
  const auto root=base/"others";
  Save(root/LegacyWorldKey(W,"1.2.3.4")/"overworld"/"0_0.bin",Paint(0x1,0,256));
  Save(root/LegacyWorldKey("My World#Zz9=","127.0.0.1")/"overworld"/"0_0.bin",Paint(0x2,0,256));
  Save(root/LegacyWorldKey("My World","127.0.0.1")/"overworld"/"0_0.bin",Paint(0x3,0,256));
  const auto before=Snapshot(root);
  assert(MergeLoopbackFolders(root,W,nullptr)==MergeResult::Nothing && Snapshot(root)==before);
  // localhost and ::1 folders of the same world are merged too, one after the other.
  Save(root/LegacyWorldKey(W,"localhost")/"overworld"/"0_0.bin",Paint(0x4,0,10));
  Save(root/LegacyWorldKey(W,"::1")/"overworld"/"0_0.bin",Paint(0x5,10,20));
  assert(MergeLoopbackFolders(root,W,nullptr)==MergeResult::Merged);
  const Tile t=Load(root/WorldKey(W,"")/"overworld"/"0_0.bin");assert(t.cells[5]==Cell(0x4,0,true) && t.cells[15]==Cell(0x5,0,true));
  // Names the folder rules change (a trailing dot, a device name) still find their old folder.
  Save(root/LegacyWorldKey("Dot.","127.0.0.1")/"overworld"/"0_0.bin",Paint(0x6,0,256));
  Save(root/LegacyWorldKey("CON","127.0.0.1")/"overworld"/"0_0.bin",Paint(0x7,0,256));
  assert(MergeLoopbackFolders(root,"Dot.",nullptr)==MergeResult::Merged && Load(root/WorldKey("Dot.","")/"overworld"/"0_0.bin").cells==Paint(0x6,0,256).cells);
  assert(MergeLoopbackFolders(root,"CON",nullptr)==MergeResult::Merged && Load(root/WorldKey("CON","")/"overworld"/"0_0.bin").cells==Paint(0x7,0,256).cells);
 }
 {// 10. The store merges on its own when a world is opened, whichever address the game reports.
  const auto root=base/"store";const auto old=root/LegacyWorldKey(W,"127.0.0.1");
  Save(old/"overworld"/"3_3.bin",Paint(0x123456,0,256));
  Store s(root);Shared d{};d.at=1;CopyText(d.world,96,W);CopyText(d.server,64,"127.0.0.1");d.dimension=0;
  assert(s.Update(d));assert(s.WorldFolder()==root/WorldKey(W,""));
  assert(s.Color(3*TileSize+5,3*TileSize+5)==Cell(0x123456,0,true));
  assert(!s.TakeNotes().empty() && s.TakeNotes().empty());
  CopyText(d.server,64,"");assert(s.Update(d));assert(s.WorldFolder()==root/WorldKey(W,""));
  // The author's world, as its folders were on their PC: the main folder gets both halves, the old one is kept.
  const std::string J="うおーーーーー！！！！！#FHaIFQNdymY=";
  Save(root/LegacyWorldKey(J,"127.0.0.1")/"overworld"/"0_0.bin",Paint(0x0000aa,128,256));
  Save(root/WorldKey(J,"")/"overworld"/"0_0.bin",Paint(0x00aa00,0,128));
  Store j(root);CopyText(d.world,96,J);CopyText(d.server,64,"");assert(j.Update(d));
  assert(j.Color(5,5)==Cell(0x00aa00,0,true) && j.Color(200,5)==Cell(0x0000aa,0,true));
  assert(fs::exists(root/(LegacyWorldKey(J,"127.0.0.1")+".merged")/"overworld"/"0_0.bin") && !fs::exists(root/LegacyWorldKey(J,"127.0.0.1")));
  std::cout<<"merged folder: "<<(root/(LegacyWorldKey(J,"127.0.0.1")+".merged")).u8string()<<"\n";
 }
 fs::remove_all(base);
 std::cout<<"map_merge ok\n";
}
