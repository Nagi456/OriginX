#pragma once
#ifdef _WIN32
#include <windows.h>
#endif
#include <array>
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
namespace MyClientMap {
constexpr int TileSize=256;
constexpr uint32_t TileMagic=0x504d584f, TileVersion=1;
constexpr uint32_t Rgb(unsigned r,unsigned g,unsigned b) {return (r<<16)|(g<<8)|b;}
inline uint32_t Shade(uint32_t rgb,int height,int north,unsigned water) {
 unsigned factor=height>north?255:height<north?180:220;
 if(water) factor=factor*(255-std::min(water,16u)*8)/255;
 return Rgb(((rgb>>16)&255)*factor/255,((rgb>>8)&255)*factor/255,(rgb&255)*factor/255);
}
inline int TileOf(int v) {return v/TileSize-(v%TileSize<0);}
inline int InTile(int v) {int r=v%TileSize;return r<0?r+TileSize:r;}
// This PC's own address (127.x.x.x, localhost, ::1). The game reports it for your own world only some of the time.
inline bool LoopbackServer(std::string_view s) {
 std::string l(s);for(char& c:l)if(c>='A'&&c<='Z')c=char(c+32);
 if(l=="localhost"||l=="::1"||l=="[::1]")return true;
 if(l.size()<=4||l.compare(0,4,"127.")!=0)return false;
 for(char c:l)if(!((c>='0'&&c<='9')||c=='.'))return false;
 return true;
}
// A name made safe as a Windows folder name.
inline std::string SafeFolderName(std::string name) {
 for(char& c:name) if(static_cast<unsigned char>(c)<=32 || std::string_view("<>:\"/\\|?*").find(c)!=std::string_view::npos)c='_';
 for(size_t i=0;i<name.size() && name[i]=='.';++i)name[i]='_';
 if(name.size()>120) {size_t n=120;while(n && (static_cast<unsigned char>(name[n])&0xc0)==0x80)--n;name.resize(n);}
 while(!name.empty() && name.back()=='.')name.back()='_' ;
 if(name.empty())return "unnamed";
 // Windows refuses CON, PRN, AUX, NUL, COM1-9 and LPT1-9 as a name stem, in any case and with any extension.
 std::string stem=name.substr(0,name.find('.'));for(char& c:stem)if(c>='a'&&c<='z')c=char(c-32);
 const bool device=stem=="CON"||stem=="PRN"||stem=="AUX"||stem=="NUL"||
  (stem.size()==4&&(stem.compare(0,3,"COM")==0||stem.compare(0,3,"LPT")==0)&&stem[3]>='1'&&stem[3]<='9');
 return device?"_"+name:name;
}
// A world's map folder: its name, and the server's address unless it is this PC (2026-12-05: one world was split
// into "<world>" and "<world>@127.0.0.1"; MapMerge.h brings such folders back together).
inline std::string WorldKey(std::string name,std::string_view server) {
 if(!server.empty() && !LoopbackServer(server)) name+="@"+std::string(server);
 return SafeFolderName(std::move(name));
}
// The folder name before 2026-12-05, when this PC's own address was kept too.
inline std::string LegacyWorldKey(std::string name,std::string_view server) {
 if(!server.empty()) name+="@"+std::string(server);
 return SafeFolderName(std::move(name));
}
// A tile file that is not a tile is kept beside it as .bad (then .bad2 ...), never deleted.
inline bool MoveTileAside(const std::filesystem::path& from){
 for(int n=0;n<100;++n){
  auto to=from;to+=n?".bad"+std::to_string(n+1):std::string(".bad");std::error_code ec;
  if(std::filesystem::exists(to,ec)||ec)continue;
  std::filesystem::rename(from,to,ec);return !ec;
 }
 return false;
}
// The game's save-folder id (minecraftWorlds\<id>): letters, digits, + = - _ only, so it is safe as a path part.
inline bool ValidLevelId(std::string_view id) {
 if(id.empty()||id.size()>64)return false;
 for(char c:id)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='+'||c=='='||c=='-'||c=='_'))return false;
 return true;
}
// Same-named worlds on this PC keep separate maps: the save-folder id follows the name (the id is kept whole).
inline std::string WorldIdentity(std::string_view name,std::string_view id,size_t capacity) {
 std::string tail=ValidLevelId(id)?"#"+std::string(id):std::string();
 if(capacity<=tail.size()+1)return std::string(name.substr(0,capacity?capacity-1:0));
 size_t n=std::min(name.size(),capacity-1-tail.size());
 while(n && n<name.size() && (static_cast<unsigned char>(name[n])&0xc0)==0x80)--n;
 return std::string(name.substr(0,n))+tail;
}
// Map colours (Java's map palette) for blocks whose game map colour is empty because the biome tints them.
inline uint32_t FallbackColor(std::string_view name) {
 auto has=[&](std::string_view part){return name.find(part)!=std::string_view::npos;};
 if(has("grass_block")||name=="minecraft:grass"||has("grass_path")) return has("path")?Rgb(151,109,77):Rgb(127,178,56);
 if(has("water")) return Rgb(64,64,255);
 if(has("leaves")||has("vine")||has("waterlily")||has("lily_pad")||has("tallgrass")||has("short_grass")||has("fern")) return Rgb(0,124,0);
 if(has("snow")) return Rgb(255,255,255);
 if(has("_log")||has("_wood")||has("_stem")||has("hyphae")||has("planks")) return Rgb(143,119,72);
 if(has("cactus")||has("sugar_cane")||has("reeds")||has("bamboo")||has("azalea")||has("moss")) return Rgb(0,124,0);
 return 0;
}
// The first block at or below y that has a map colour (glass, lanterns and other blocks with none are looked through,
// as the game's own map does), within `steps` blocks and above minY; else FirstColouredNone. colourAt(y) -> rgb (0: none).
inline constexpr int FirstColouredNone=-0x7fffffff;
template<class ColourAt> int FirstColoured(int y,int minY,int steps,ColourAt colourAt) {
 for(int down=0;down<steps && y>minY;++down,--y) if(colourAt(y)) return y;
 return FirstColouredNone;
}
inline std::string DimensionName(int n) {return n==0?"overworld":n==1?"nether":n==2?"end":"dim"+std::to_string(n);}
// The folder a dimension's map is saved in: the overworld's caves apart, so they never draw over the surface map.
inline std::string StoreFolderName(int n,bool cave) {return DimensionName(n)+(cave && n==0?"-cave":"");}
struct Tile {std::array<uint32_t,TileSize*TileSize> cells{};};
inline void Write32(std::ostream& s,uint32_t v){for(int i=0;i<4;++i)s.put(static_cast<char>(v>>(8*i)));}
inline uint32_t Read32(std::istream& s){uint32_t v=0;for(int i=0;i<4;++i)v|=uint32_t(static_cast<unsigned char>(s.get()))<<(8*i);return v;}
// Loaded: `out` holds the file. Missing: no file (a tile never explored). Corrupt: a file that is not a tile of this
// format (wrong size, magic or version). Unreadable: the file is there but could not be read now (locked by another
// program, a read error): the caller must not write over it.
enum class TileLoad {Loaded,Missing,Corrupt,Unreadable};
inline TileLoad LoadTileAt(const std::filesystem::path& path,Tile& out) {
 constexpr size_t bytes=8+4*size_t(TileSize)*TileSize;
 std::error_code ec;const bool there=std::filesystem::exists(path,ec);
 if(ec)return TileLoad::Unreadable;
 if(!there)return TileLoad::Missing;
 const auto size=std::filesystem::file_size(path,ec);
 if(ec)return TileLoad::Unreadable;
 if(size!=bytes)return TileLoad::Corrupt;
 std::ifstream f(path,std::ios::binary);if(!f)return TileLoad::Unreadable;
 std::string data(bytes,'\0');f.read(data.data(),std::streamsize(bytes));if(!f || f.gcount()!=std::streamsize(bytes))return TileLoad::Unreadable;
 // Little-endian 32-bit values, the same layout Write32 produces one byte at a time.
 const auto at=[&](size_t i){const auto* b=reinterpret_cast<const unsigned char*>(data.data())+i*4;return uint32_t(b[0])|uint32_t(b[1])<<8|uint32_t(b[2])<<16|uint32_t(b[3])<<24;};
 if(at(0)!=TileMagic || at(1)!=TileVersion)return TileLoad::Corrupt;
 for(size_t i=0;i<out.cells.size();++i)out.cells[i]=at(i+2);
 return TileLoad::Loaded;
}
inline bool LoadTile(const std::filesystem::path& path,Tile& out) {Tile tmp;if(LoadTileAt(path,tmp)!=TileLoad::Loaded)return false;out=tmp;return true;}
inline bool SaveTile(const std::filesystem::path& path,const Tile& tile) {
 // One buffer, one write (before: one put() per byte, ~1M calls per tile on the HUD thread). Same bytes as Write32.
 std::string data;data.reserve(8+4*tile.cells.size());
 const auto put=[&](uint32_t v){for(int i=0;i<4;++i)data.push_back(static_cast<char>(v>>(8*i)));};
 put(TileMagic);put(TileVersion);for(auto c:tile.cells)put(c);
 auto tmp=path;tmp+=".tmp";{std::ofstream f(tmp,std::ios::binary|std::ios::trunc);if(!f)return false;f.write(data.data(),std::streamsize(data.size()));f.flush();if(!f)return false;}
#ifdef _WIN32
 // MoveFileExW atomically replaces an existing tile without deleting the old one first.
 return MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
 std::error_code ec;std::filesystem::rename(tmp,path,ec);return !ec;
#endif
}
}
