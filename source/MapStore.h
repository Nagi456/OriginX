#pragma once
#include "MapData.h"
#include "MapChannel.h"
#include "MapView.h"
#include "MapMerge.h"
#include <chrono>
#include <cmath>
#include <functional>
#include <climits>
#include <map>
#include <vector>
#include <set>
namespace MyClientMap {
// A cell of the "<dimension>-biomes" layer: the biome's number, and since test350 the block's height and the water's depth
// above it (0 in older files: not known). A cell of the "-blocks" layer: the top block and the one under it (BlockTable.h).
inline constexpr int HeightZero=4096;
inline uint32_t LandCell(uint8_t biome,int height,unsigned depth){return 0x80000000u|(std::min(depth,127u)<<24)|(uint32_t(std::clamp(height+HeightZero,1,65535))<<8)|biome;}
inline uint8_t BiomeOf(uint32_t cell){return (cell&0x80000000u)?uint8_t(cell&255):uint8_t(0);}
inline bool HasHeight(uint32_t cell){return (cell&0x80000000u) && ((cell>>8)&0xffff);}
inline int HeightOf(uint32_t cell){return int((cell>>8)&0xffff)-HeightZero;}
inline unsigned DepthOf(uint32_t cell){return (cell>>24)&127;}
inline uint32_t BlockCell(uint16_t top,uint16_t under){return 0x80000000u|(uint32_t(under&0x7fff)<<15)|(top&0x7fffu);}
inline uint16_t TopOf(uint32_t cell){return uint16_t(cell&0x7fff);}
inline uint16_t UnderOf(uint32_t cell){return uint16_t((cell>>15)&0x7fff);}
inline bool HasBlock(uint32_t cell){return (cell&0x80000000u) && TopOf(cell);}
// HUD-owned cache. Only visible/read tiles are loaded; clean tiles are evicted.
// Saved tiles are the author's explored map (2026-11-28: "never lose it"): a tile file is written only from a tile
// that was read from it in full, or that had no file. A file that is there but cannot be read now is left alone and
// read again later; one that is not a tile at all is kept beside it as .bad before a new tile starts.
class Store {
 struct Cached {Tile tile;bool dirty=false;uint64_t used=0;bool unreadable=false;uint64_t retryAt=0;};
 std::filesystem::path root_,folder_,worldFolder_;int layer_=0;
 std::map<std::pair<int,int>,Cached> tiles_;
 std::set<std::pair<int,int>> missing_;   // drawn and found without a file: not kept in tiles_ (no empty 256 KiB tile)
 uint64_t serial_=0,revision_=1;
 std::set<std::pair<int,int>> changed_;   // 16-block pieces written since TakeChanged
 uint64_t opened_=0;
 const Tile* colorTile_=nullptr;bool colorValid_=false;int colorTx_=0,colorTz_=0;
 std::function<TileLoad(const std::filesystem::path&,Tile&)> loader_;
 static uint64_t NowMs(){return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
 std::filesystem::path Path(int x,int z)const {return folder_/(std::to_string(x)+"_"+std::to_string(z)+".bin");}
 std::vector<std::string> notes_;   // what a merge of this world's old folders did (MapMerge.h), for the log
 void Fill(int x,int z,Cached& c){
  Tile t;const auto path=Path(x,z);const TileLoad r=loader_?loader_(path,t):LoadTileAt(path,t);
  c.unreadable=false;
  if(r==TileLoad::Loaded)c.tile=t;
  else if(r==TileLoad::Missing || (r==TileLoad::Corrupt && MoveTileAside(path)))c.tile={};
  else {c.tile={};c.unreadable=true;c.retryAt=NowMs()+5000;}
 }
 Cached& Get(int x,int z){
  auto key=std::make_pair(x,z);auto [it,inserted]=tiles_.try_emplace(key);
  if(inserted){missing_.erase(key);Fill(x,z,it->second);}
  else if(it->second.unreadable && NowMs()>=it->second.retryAt)Fill(x,z,it->second);
  it->second.used=++serial_;return it->second;
 }
 // For drawing: the tile, or nullptr when it has no file (remembered) or cannot be read now.
 const Tile* Peek(int x,int z){
  auto key=std::make_pair(x,z);
  if(tiles_.find(key)==tiles_.end()){
   if(missing_.count(key))return nullptr;
   std::error_code ec;if(!std::filesystem::exists(Path(x,z),ec) && !ec){if(missing_.size()>200000)missing_.clear();missing_.insert(key);return nullptr;}
  }
  auto& c=Get(x,z);return c.unreadable?nullptr:&c.tile;
 }
public:
 // Which layer it keeps: the colours ("<dimension>"), the land ("-biomes": biome, height, water) or the blocks ("-blocks").
 enum Layer {Colours,Land,Blocks};
 explicit Store(std::filesystem::path root,int layer=Colours):root_(std::move(root)),layer_(layer){}
 ~Store(){Flush();}
 const std::filesystem::path& Folder()const{return folder_;}
 const std::filesystem::path& WorldFolder()const{return worldFolder_;}
 // Moves whenever what Color() returns may have changed (a cell written, another world or dimension, a cleared world).
 uint64_t Revision()const{return revision_;}
 // The 16x16 pieces (ChunkCoord) written since the last call: only the pictures of those are painted again (MapLook.h).
 std::set<std::pair<int,int>> TakeChanged(){std::set<std::pair<int,int>> out;out.swap(changed_);return out;}
 // Moves when another world or dimension was opened, or this world was cleared: nothing drawn from it before is right.
 uint64_t Opened()const{return opened_;}
 size_t CachedTiles()const{return tiles_.size();}
 void SetLoaderForTest(std::function<TileLoad(const std::filesystem::path&,Tile&)> loader){loader_=std::move(loader);}
 // Lines for the map log, taken once.
 std::vector<std::string> TakeNotes(){return std::move(notes_);}
 void RetryUnreadableForTest(){for(auto& [key,v]:tiles_)v.retryAt=0;}
 bool Flush(){if(folder_.empty() || std::none_of(tiles_.begin(),tiles_.end(),[](auto const& entry){return entry.second.dirty;}))return true;std::error_code ec;std::filesystem::create_directories(folder_,ec);if(ec)return false;bool ok=true;for(auto& [key,v]:tiles_)if(v.dirty && !v.unreadable){if(SaveTile(Path(key.first,key.second),v.tile))v.dirty=false;else ok=false;}return ok;}
 void Trim(){colorValid_=false;while(tiles_.size()>256){auto oldest=tiles_.end();for(auto it=tiles_.begin();it!=tiles_.end();++it)if(!it->second.dirty && (oldest==tiles_.end()||it->second.used<oldest->second.used))oldest=it;if(oldest==tiles_.end())break;tiles_.erase(oldest);}}
 bool Update(const Shared& s){
  if(!s.at)return true;
  const std::string identity(s.world,strnlen(s.world,96));
  auto world=root_/WorldKey(identity,std::string(s.server,strnlen(s.server,64)));
  auto folder=world/(StoreFolderName(s.dimension,s.cave!=0)+(layer_==Land?"-biomes":layer_==Blocks?"-blocks":""));
  if(folder!=folder_){if(!Flush())return false;
   // Another world opened: first bring back its old "<world>@127.0.0.1" folder (before any of its tiles is read).
   if(world!=worldFolder_)MergeLoopbackFolders(root_,identity,&notes_);
   tiles_.clear();missing_.clear();changed_.clear();++opened_;colorValid_=false;folder_=folder;worldFolder_=world;++revision_;}
  // North edge has no neighbour: wait until a later window covers both cells.
  bool changed=false;std::pair<int,int> lastPiece{INT_MIN,INT_MIN};Cached* tile=nullptr;int tileX=0,tileZ=0;   // the last tile looked up (map nodes do not move)
  for(int z=1;z<Window;++z)for(int x=0;x<Window;++x){int i=z*Window+x;auto c=s.cells[i];if(!(c&0x80000000u))continue;
   int north=(s.cells[i-Window]&0x80000000u)?s.heights[i-Window]:s.heights[i];
   uint32_t shaded=layer_==Land?LandCell(s.biomes[i],s.heights[i],(c>>24)&127):layer_==Blocks?BlockCell(s.blocks[i],s.under[i])
                   :Cell(Shade(c&0xffffff,s.heights[i],north,(c>>24)&127),0,true);
   int wx=s.originX+x,wz=s.originZ+z;
   if(!tile||TileOf(wx)!=tileX||TileOf(wz)!=tileZ){tileX=TileOf(wx);tileZ=TileOf(wz);tile=&Get(tileX,tileZ);}
   auto& v=*tile;
   if(v.unreadable)continue;   // its file is there but unreadable now: never write over it
   auto& dest=v.tile.cells[InTile(wz)*TileSize+InTile(wx)];
   if(layer_==Land && !s.biomes[i])shaded|=BiomeOf(dest);   // the biome could not be read this time: keep the one known
   if(dest!=shaded){dest=shaded;v.dirty=true;changed=true;if(const std::pair<int,int> piece{ChunkCoord(wx),ChunkCoord(wz)};piece!=lastPiece)changed_.insert(lastPiece=piece);}}
  if(changed)++revision_;
  Trim();return true;
 }
 uint32_t Color(int x,int z){if(folder_.empty())return 0;int tx=TileOf(x),tz=TileOf(z);if(!colorValid_||tx!=colorTx_||tz!=colorTz_){colorTile_=Peek(tx,tz);colorTx_=tx;colorTz_=tz;colorValid_=true;}return colorTile_?colorTile_->cells[InTile(z)*TileSize+InTile(x)]:0;}
 bool ClearWorld(){if(worldFolder_.empty()||worldFolder_.parent_path()!=root_)return false;std::error_code ec;std::filesystem::remove_all(worldFolder_,ec);if(ec)return false;tiles_.clear();missing_.clear();changed_.clear();++opened_;colorValid_=false;++revision_;return true;}
};
// The world map's picture (angle 0): the same pixels as asking every pixel's block (MapHud's per-pixel loop), with one
// lookup per block run of a row instead of one per pixel.
inline void RenderFlat(Store& store,const View& v,int w,int h,uint32_t background,std::vector<uint32_t>& out){
 out.assign(size_t(w)*h,background);
 const auto color=[&](int bx,int bz){auto cell=store.Color(bx,bz);return (cell&0x80000000u)?0xff000000u|(cell&0xffffff):background;};
 const auto inside=[](double a){return !(a < -30000000 || a>30000000);};
 if(v.angle!=0){
  for(int py=0;py<h;++py)for(int px=0;px<w;++px){const auto at=v.Unproject(px-w/2,py-h/2);
   if(inside(at.first)&&inside(at.second))out[size_t(py)*w+px]=color(int(std::floor(at.first)),int(std::floor(at.second)));}
  return;
 }
 std::vector<int> column(w);std::vector<char> columnIn(w);
 for(int px=0;px<w;++px){const double a=v.Unproject(px-w/2,0).first;columnIn[px]=inside(a);column[px]=columnIn[px]?int(std::floor(a)):0;}
 int previousZ=0,previousRow=-1;   // a row of the same blocks as the one above (zoom above 1) is copied
 for(int py=0;py<h;++py){
  const double b=v.Unproject(0,py-h/2).second;if(!inside(b))continue;const int bz=int(std::floor(b));
  uint32_t* row=out.data()+size_t(py)*w;
  if(previousRow>=0&&bz==previousZ){std::copy_n(out.data()+size_t(previousRow)*w,w,row);previousRow=py;continue;}
  previousZ=bz;previousRow=py;int last=0;bool have=false;uint32_t value=background;
  for(int px=0;px<w;++px){if(!columnIn[px])continue;if(!have||column[px]!=last){last=column[px];have=true;value=color(last,bz);}row[px]=value;}
 }
}
}
