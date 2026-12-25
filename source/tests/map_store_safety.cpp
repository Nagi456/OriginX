// The world map's saved tiles (2026-11-28 author: "the map is already in use, never lose its data").
#include "MapStore.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>
using namespace MyClientMap;
static std::string Bytes(const std::filesystem::path& p){std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
// The tile file exactly as the first version wrote it, byte by byte (Write32 per value).
static std::string Reference(const Tile& t){std::ostringstream s(std::ios::binary);Write32(s,TileMagic);Write32(s,TileVersion);for(auto c:t.cells)Write32(s,c);return s.str();}
static Shared Snapshot(uint32_t rgb){Shared d{};d.at=1;CopyText(d.world,96,"World");d.dimension=0;
 for(int i=0;i<Window*Window;++i){d.cells[i]=Cell(rgb,0,true);d.heights[i]=64;}return d;}
int main(){
 const auto root=std::filesystem::temp_directory_path()/"originx-map-safety-test";
 std::filesystem::remove_all(root);std::filesystem::create_directories(root);
 {// 1. The file format is unchanged: SaveTile writes the reference bytes, LoadTile reads them back.
  Tile t;std::mt19937 r(7);for(auto& c:t.cells)c=r();
  const auto path=root/"0_0.bin";assert(SaveTile(path,t));assert(Bytes(path)==Reference(t));
  Tile back;assert(LoadTile(path,back) && back.cells==t.cells);
  {std::ofstream f(root/"ref.bin",std::ios::binary);f<<Reference(t);}Tile ref;assert(LoadTile(root/"ref.bin",ref) && ref.cells==t.cells);
  assert(LoadTileAt(root/"nothing.bin",back)==TileLoad::Missing);
  assert(LoadTileAt(path,back)==TileLoad::Loaded);
 }
 {// 2. A tile file that exists but cannot be read as a tile is never overwritten: it is kept as .bad, then a new one starts.
  Store s(root/"maps");Shared d=Snapshot(0x336699);assert(s.Update(d));assert(s.Flush());
  const auto tile=s.Folder()/"0_0.bin";assert(std::filesystem::exists(tile));
  std::filesystem::resize_file(tile,1000);const std::string broken=Bytes(tile);
  Store again(root/"maps");Shared e=Snapshot(0x996633);assert(again.Update(e));assert(again.Flush());
  auto bad=tile;bad+=".bad";assert(std::filesystem::exists(bad) && Bytes(bad)==broken);
  Tile now;assert(LoadTile(tile,now));
 }
 {// 3. A tile that loaded nothing because the file could not be opened right now (locked) is left alone: no write.
  Store s(root/"locked");Shared d=Snapshot(0x445566);assert(s.Update(d));assert(s.Flush());
  const auto tile=s.Folder()/"0_0.bin";const std::string before=Bytes(tile);
  Store again(root/"locked");again.SetLoaderForTest([](const std::filesystem::path&,Tile&){return TileLoad::Unreadable;});
  Shared e=Snapshot(0x778899);assert(again.Update(e));assert(again.Flush());
  assert(Bytes(tile)==before);                       // the saved tile is untouched
  assert(again.Color(5,5)==0);                       // and nothing from it is shown as if it were empty ground
  again.SetLoaderForTest(nullptr);again.RetryUnreadableForTest();
  assert(again.Update(e));assert(again.Flush());Tile now;assert(LoadTile(tile,now));
  assert(now.cells[5*TileSize+5]!=0);                // readable again: the new cells go in on top of the old file
 }
 {// 4. Drawing reads never-explored tiles without keeping them (no 256 KiB empty tile per unexplored area).
  Store s(root/"empty");Shared d=Snapshot(0x123456);assert(s.Update(d));
  const auto before=s.CachedTiles();for(int t=1;t<40;++t)(void)s.Color(t*TileSize,t*TileSize);
  assert(s.CachedTiles()==before);
  // ...and a tile drawn as missing that Update later creates is drawn from then on.
  assert(s.Color(10*TileSize,10*TileSize)==0);
  Shared far=Snapshot(0x654321);far.originX=10*TileSize;far.originZ=10*TileSize;assert(s.Update(far));
  assert(s.Color(10*TileSize+3,10*TileSize+3)!=0);
 }
 {// 5. The revision moves when a cell changes, not when the same snapshot comes again.
  Store s(root/"rev");Shared d=Snapshot(0x224466);const auto r0=s.Revision();assert(s.Update(d));
  const auto r1=s.Revision();assert(r1!=r0);assert(s.Update(d));assert(s.Revision()==r1);
 }
 {// 6. The world map's fast drawing gives the same pixels as asking each pixel's block.
  Store s(root/"draw");Shared d{};d.at=1;CopyText(d.world,96,"World");std::mt19937 r(3);
  for(int i=0;i<Window*Window;++i){d.cells[i]=Cell(r()&0xffffff,0,(r()&3)!=0);d.heights[i]=60+int(r()%8);}
  d.originX=-70;d.originZ=-40;assert(s.Update(d));
  for(View v:{View{0,0,2,0},View{-10.3,7.7,0.25,0},View{3.5,-2.25,16,0},View{-63,-12,1.25,0},View{20,30,3.7,0}}){
   const int w=173,h=91;std::vector<uint32_t> fast;RenderFlat(s,v,w,h,0xff101016u,fast);assert(fast.size()==size_t(w)*h);
   for(int py=0;py<h;++py)for(int px=0;px<w;++px){
    const auto at=v.Unproject(px-w/2,py-h/2);uint32_t want=0xff101016u;
    auto cell=s.Color(int(std::floor(at.first)),int(std::floor(at.second)));if(cell&0x80000000u)want=0xff000000u|(cell&0xffffff);
    assert(fast[size_t(py)*w+px]==want);
   }
  }
 }
 std::filesystem::remove_all(root);
 std::cout<<"map store safety ok\n";
}
