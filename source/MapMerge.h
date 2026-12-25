#pragma once
// Brings a world's map back into one folder (2026-12-05). Until then the folder name had the server's address in it,
// and for your own world the game reports this PC's address (127.0.0.1) only some of the time, so one world was saved
// in "<world>" and in "<world>@127.0.0.1". The author: "make sure the data is safe while rewriting". So:
// - Every tile is read before anything is written. One that cannot be read now (locked by another program) stops the
//   whole merge with nothing changed; it is tried again the next time the world is opened.
// - The old folder is renamed "<old>.merging" (one atomic rename), merged, then renamed "<old>.merged". It is never
//   deleted, and nothing in it is changed. A main tile (or waypoints.txt) that is about to be replaced is first copied
//   to "<old>.merging\_main-before\" and the copy is read back.
// - Each written tile is written whole (SaveTile: a .tmp file, then an atomic replace) and read back; if it reads back
//   different, the main tile is put back as it was and the merge stops.
// - A merge stopped half way is finished the next time: the ".merging" folder is picked up again, and merging the
//   same tiles twice gives the same result (a merged main tile is newer than the old one, so it wins its own cells).
// Tested by tests/map_merge.cpp.
#include "MapData.h"
#include "Waypoints.h"
#include <chrono>
#include <functional>
#include <memory>
#include <iterator>
#include <vector>
namespace MyClientMap {
struct MergeIo {   // tests replace these to make a read or a write fail
 std::function<TileLoad(const std::filesystem::path&,Tile&)> load;
 std::function<bool(const std::filesystem::path&,const Tile&)> save;
};
enum class MergeResult {Nothing,Merged,Deferred};
namespace MergeDetail {
namespace fs=std::filesystem;
inline std::string ReadText(const fs::path& p,bool& ok){std::ifstream f(p,std::ios::binary);ok=bool(f);if(!ok)return {};std::string s{std::istreambuf_iterator<char>(f),{}};ok=!f.bad();return s;}
inline bool WriteText(const fs::path& p,const std::string& text){
 auto tmp=p;tmp+=".tmp";{std::ofstream f(tmp,std::ios::binary|std::ios::trunc);if(!f)return false;f<<text;f.flush();if(!f)return false;}
#ifdef _WIN32
 if(!MoveFileExW(tmp.c_str(),p.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return false;
#else
 std::error_code ec;fs::rename(tmp,p,ec);if(ec)return false;
#endif
 bool ok=false;return ReadText(p,ok)==text && ok;
}
// Copies a file and reads the copy back; an existing copy is kept (it is the first original).
inline bool Backup(const fs::path& from,const fs::path& to){
 std::error_code ec;if(fs::exists(to,ec))return true;if(ec)return false;
 fs::create_directories(to.parent_path(),ec);if(ec)return false;
 auto tmp=to;tmp+=".tmp";fs::copy_file(from,tmp,fs::copy_options::overwrite_existing,ec);if(ec)return false;
 bool a=false,b=false;if(ReadText(from,a)!=ReadText(tmp,b)||!a||!b)return false;
 fs::rename(tmp,to,ec);return !ec;
}
inline bool Newer(const fs::path& a,const fs::path& b){std::error_code e1,e2;auto ta=fs::last_write_time(a,e1),tb=fs::last_write_time(b,e2);return !e1&&!e2&&ta>tb;}
struct Pair {fs::path from,to,backup;};
// The tiles of an old folder: <old>\<dimension>\<x>_<z>.bin (leftover .tmp and .bad files stay where they are).
inline bool Tiles(const fs::path& work,const fs::path& main,std::vector<Pair>& out){
 std::error_code ec;
 for(fs::directory_iterator d(work,ec),end;!ec&&d!=end;d.increment(ec)){
  if(!d->is_directory(ec)||ec||d->path().filename()=="_main-before")continue;
  std::error_code fe;
  for(fs::directory_iterator f(d->path(),fe),fend;!fe&&f!=fend;f.increment(fe)){
   if(!f->is_regular_file(fe)||fe||f->path().extension()!=".bin")continue;
   const auto dim=d->path().filename(),name=f->path().filename();
   out.push_back({f->path(),main/dim/name,work/"_main-before"/dim/name});
  }
  if(fe)return false;
 }
 return !ec;
}
// out = main, with the old tile's painted cells where main has none (or every one when the old file is newer).
inline void Combine(const Tile& main,const Tile& old,bool oldNewer,Tile& out){
 out=main;
 for(size_t i=0;i<out.cells.size();++i){const bool m=main.cells[i]&0x80000000u,o=old.cells[i]&0x80000000u;if(o&&(!m||oldNewer))out.cells[i]=old.cells[i];}
}
inline bool Same(const MyClientWaypoints::Waypoint& a,const MyClientWaypoints::Waypoint& b){return a.name==b.name&&a.x==b.x&&a.y==b.y&&a.z==b.z&&a.dim==b.dim&&a.death==b.death;}
// One old folder into the main one. Deferred: nothing lost, try again later (notes say why).
inline MergeResult MergeOne(const fs::path& found,const fs::path& main,const MergeIo& io,std::vector<std::string>& notes){
 const auto load=[&](const fs::path& p,Tile& t){return io.load?io.load(p,t):LoadTileAt(p,t);};
 const auto save=[&](const fs::path& p,const Tile& t){return io.save?io.save(p,t):SaveTile(p,t);};
 // Folder names are made the same way the store makes them (root / a narrow string), never re-encoded here.
 const bool resumed=found.extension()==".merging";
 const fs::path oldPath=resumed?found.parent_path()/found.stem():found;const std::string oldName=oldPath.filename().u8string();
 const auto defer=[&](const std::string& why){notes.push_back("Map merge: "+oldName+" not merged yet ("+why+"); it is tried again next time");return MergeResult::Deferred;};
 // 1. Read everything first, change nothing.
 // A tile is 256 KiB: kept on the heap (the HUD thread's stack is 1 MiB).
 auto oldTile=std::make_unique<Tile>(),cur=std::make_unique<Tile>(),merged=std::make_unique<Tile>(),back=std::make_unique<Tile>();
 std::vector<Pair> tiles;if(!Tiles(found,main,tiles))return defer("its folder could not be listed");
 for(auto& p:tiles){Tile& t=*back;
  const auto r=load(p.from,t);if(r==TileLoad::Unreadable||r==TileLoad::Missing)return defer(p.from.filename().u8string()+" could not be read now");
  if(load(p.to,t)==TileLoad::Unreadable)return defer("the main "+p.to.filename().u8string()+" could not be read now");
 }
 bool ok=true;std::error_code ec;
 const bool oldWaypoints=fs::exists(found/"waypoints.txt",ec);std::string oldList;if(oldWaypoints){oldList=ReadText(found/"waypoints.txt",ok);if(!ok)return defer("waypoints.txt could not be read now");}
 const bool mainWaypoints=fs::exists(main/"waypoints.txt",ec);std::string mainList;if(mainWaypoints){mainList=ReadText(main/"waypoints.txt",ok);if(!ok)return defer("the main waypoints.txt could not be read now");}
 // 2. Mark it as being merged (one atomic rename of the folder).
 fs::path work=found;
 if(!resumed){work=oldPath;work+=".merging";if(fs::exists(work,ec)||ec)return defer(work.filename().u8string()+" is already there");
  fs::rename(found,work,ec);if(ec)return defer("it could not be renamed (a file in it is open)");
  for(auto& p:tiles){p.from=work/p.from.parent_path().filename()/p.from.filename();p.backup=work/"_main-before"/p.backup.parent_path().filename()/p.backup.filename();}}
 // 3. Each tile: combine, keep the main one first, write, read back.
 int added=0,combined=0,skipped=0;
 for(auto& p:tiles){
  Tile& old=*oldTile;const auto r=load(p.from,old);
  if(r==TileLoad::Corrupt){++skipped;notes.push_back("Map merge: "+p.from.filename().u8string()+" in "+oldName+" is not a tile; it is kept in the backup only");continue;}
  if(r!=TileLoad::Loaded)return defer(p.from.filename().u8string()+" could not be read now");
  auto had=load(p.to,*cur);
  if(had==TileLoad::Unreadable)return defer("the main "+p.to.filename().u8string()+" could not be read now");
  if(had==TileLoad::Corrupt){if(!MoveTileAside(p.to))return defer("a broken main "+p.to.filename().u8string()+" could not be kept aside");had=TileLoad::Missing;}
  if(had==TileLoad::Loaded)Combine(*cur,old,Newer(p.from,p.to),*merged);else *merged=old;
  if(had==TileLoad::Loaded&&merged->cells==cur->cells)continue;
  if(had==TileLoad::Loaded&&!Backup(p.to,p.backup))return defer("the main "+p.to.filename().u8string()+" could not be backed up");
  fs::create_directories(p.to.parent_path(),ec);
  const bool written=save(p.to,*merged)&&load(p.to,*back)==TileLoad::Loaded&&back->cells==merged->cells;
  if(!written){
   // Put the main tile back as it was (from memory; the backup copy is on disk too).
   if(had==TileLoad::Loaded)save(p.to,*cur);else fs::remove(p.to,ec);
   return defer(p.to.filename().u8string()+" could not be written");
  }
  ++(had==TileLoad::Loaded?combined:added);
 }
 // 4. Waypoints: the main list, then the old one's that it does not have (one death point: the main one's).
 if(oldWaypoints){
  if(!mainWaypoints){fs::create_directories(main,ec);if(!WriteText(main/"waypoints.txt",oldList))return defer("waypoints.txt could not be written");}
  else{
   auto list=MyClientWaypoints::Parse(mainList,nullptr);const size_t before=list.size();
   const bool death=std::any_of(list.begin(),list.end(),[](auto const& w){return w.death;});
   int full=0;
   for(auto const& w:MyClientWaypoints::Parse(oldList,nullptr)){
    if((w.death&&death)||std::any_of(list.begin(),list.end(),[&](auto const& m){return Same(m,w);}))continue;
    if(!MyClientWaypoints::Add(list,w))++full;
   }
   if(full)notes.push_back("Map merge: "+std::to_string(full)+" waypoint(s) of "+oldName+" did not fit (100 at most); they are kept in the backup");
   if(list.size()!=before){
    if(!Backup(main/"waypoints.txt",work/"_main-before"/"waypoints.txt"))return defer("waypoints.txt could not be backed up");
    if(!WriteText(main/"waypoints.txt",MyClientWaypoints::Serialize(list))){WriteText(main/"waypoints.txt",mainList);return defer("waypoints.txt could not be written");}
   }
  }
 }
 if(fs::exists(work/"mobs.flag",ec)&&!fs::exists(main/"mobs.flag",ec)){fs::create_directories(main,ec);fs::copy_file(work/"mobs.flag",main/"mobs.flag",ec);}
 // 5. Done: kept as "<old>.merged" (never deleted).
 fs::path kept;for(int n=0;n<100;++n){kept=oldPath;kept+=n?".merged"+std::to_string(n+1):std::string(".merged");if(!fs::exists(kept,ec))break;}
 fs::rename(work,kept,ec);
 notes.push_back("Map merge: "+oldName+" -> "+main.filename().u8string()+": "+std::to_string(added)+" tile(s) added, "+std::to_string(combined)+" combined, "+
                 std::to_string(skipped)+" not a tile; the old folder is kept as "+(ec?work:kept).filename().u8string());
 return MergeResult::Merged;
}
}
// Merges every "<world>@<this PC>" folder (and one left ".merging") of this world into its main folder.
// identity: the world as the game sends it (MapChannel Shared::world).
inline MergeResult MergeLoopbackFolders(const std::filesystem::path& root,const std::string& identity,std::vector<std::string>* notes,const MergeIo& io={}){
 namespace fs=std::filesystem;
 const auto main=root/WorldKey(identity,"");   // the same path Store::Update opens
 std::vector<fs::path> found;std::error_code ec;
 for(const char* server:{"127.0.0.1","localhost","::1"}){
  const auto name=LegacyWorldKey(identity,server);
  for(const auto& candidate:{root/name,root/(name+".merging")})if(candidate!=main&&fs::is_directory(candidate,ec))found.push_back(candidate);
 }
 std::vector<std::string> local;auto& out=notes?*notes:local;
 MergeResult result=MergeResult::Nothing;
 for(auto const& f:found){const auto r=MergeDetail::MergeOne(f,main,io,out);if(r==MergeResult::Deferred)result=r;else if(result==MergeResult::Nothing)result=r;}
 return result;
}
}
