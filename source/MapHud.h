#pragma once
// Included by MyClient.cpp after the HUD drawing helpers. Game data stays in MapChannel;
// this file owns only the HUD's cache, image crops and pixels.
#include "GameDataMirror.h"
#include "MapStore.h"
#include "MapView.h"
#include "BiomeTable.h"
#include "MapBlocks.h"
#include "MapSlime.h"
namespace MinimapHud {
inline MyClientMap::Store& Maps(){static MyClientMap::Store store(MyClientGameData::MirrorBase().parent_path()/L"maps");return store;}
// Map stage 3: each block's biome number, saved beside the map ("<dimension>-biomes").
// Since test350 with the block's height and the water's depth (MapStore.h).
inline MyClientMap::Store& Biomes(){static MyClientMap::Store store(MyClientGameData::MirrorBase().parent_path()/L"maps",MyClientMap::Store::Land);return store;}
// test350: the top block and the one under it ("<dimension>-blocks"): the map is drawn with the blocks' own pictures (MapLook.h).
inline MyClientMap::Store& Blocks(){static MyClientMap::Store store(MyClientGameData::MirrorBase().parent_path()/L"maps",MyClientMap::Store::Blocks);return store;}
inline double NowMs(){LARGE_INTEGER t{},f{};QueryPerformanceCounter(&t);QueryPerformanceFrequency(&f);return double(t.QuadPart)*1000.0/double(f.QuadPart);}
inline MyClientMapLook::Pictures& Art(){static MyClientMapLook::Pictures pictures;return pictures;}
inline constexpr uint32_t Unexplored=0xff101016u;
inline MyClientMapLook::Sheet& Ground(){static MyClientMapLook::Sheet sheet(Maps(),Biomes(),Blocks(),[](uint16_t id){return Art().Get(id);},Unexplored,NowMs);return sheet;}
inline MyClientMap::Shared snapshot{};
inline MyClientMapFaces::Shared playerFaces{};   // other players' faces (MapFaces.h); Mob.pad names a slot
inline bool haveFaces=false;
inline bool ready=false,open=false,dragging=false;
inline bool hive=false;   // on The Hive: no minimap, world map or waypoints (MyClientMap::HiddenOnServer)
inline MyClientMap::View worldView{};
inline POINT drag{},cursor{};
inline uint64_t lastAt=0,lastFlush=0;
inline std::filesystem::path lastFolder;
inline uint64_t textureRevision=0;
inline std::wstring textureFolder;
inline bool saveFailed=false;
inline bool FlushAll(){const bool a=Maps().Flush(),b=Biomes().Flush(),c=Blocks().Flush();return a&&b&&c;}
inline void TrimAll(){Maps().Trim();Biomes().Trim();Blocks().Trim();}
inline void Tick(bool enabled,bool mobs,bool cave){
 if(enabled){
  textureFolder=MinecraftDataProvider::GameTextureDirectory();
  const auto revision=MinecraftDataProvider::GameTextureRevision();
  const bool again=revision!=textureRevision;
  textureRevision=revision;
  if(Art().At(textureFolder,ActiveTexturePacks(),again) || Art().Collect(NowMs()))Ground().ArtChanged();
 }
 MinecraftDataProvider::SetMapWanted(enabled,mobs,cave);
 ready=enabled && MinecraftDataProvider::GetMap(snapshot);
 {MyClientTabList::Shared tab{};const bool tabHive=MinecraftDataProvider::GetTabList(tab) && tab.hive!=0;
  hive=enabled && MyClientMap::HiddenOnServer(ready?std::string_view(snapshot.server,strnlen(snapshot.server,sizeof(snapshot.server))):std::string_view(),tabHive);}
 if(hive){ready=false;open=false;}   // nothing drawn, opened or saved while on The Hive (earlier maps still flush below)
 haveFaces=ready && mobs && MinecraftDataProvider::GetMapFaces(playerFaces);
 if(ready && snapshot.at!=lastAt){
  saveFailed=!Maps().Update(snapshot) || !Biomes().Update(snapshot) || !Blocks().Update(snapshot);
  if(saveFailed){ready=false;return;}
  lastAt=snapshot.at;
  if(lastFolder!=Maps().Folder()){lastFolder=Maps().Folder();worldView.x=snapshot.x;worldView.z=snapshot.z;open=false;}
 }
 if(GetTickCount64()-lastFlush>=3000){saveFailed=!FlushAll();TrimAll();lastFlush=GetTickCount64();}
}
inline void Blit(HDC dc,int x,int y,int w,int h,const std::vector<uint32_t>& pixels){
 BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=w;bi.bmiHeader.biHeight=-h;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
 SetDIBitsToDevice(dc,x,y,w,h,0,0,0,h,pixels.data(),&bi,DIB_RGB_COLORS);
}
inline void Arrow(HDC dc,int x,int y,double angle,int size=12){
 POINT points[4];double c=std::cos(angle),s=std::sin(angle);int px[4]={0,-7,0,7},py[4]={-12,8,4,8};
 for(int i=0;i<4;++i)points[i]={LONG(x+(px[i]*c-py[i]*s)*size/12),LONG(y+(px[i]*s+py[i]*c)*size/12)};
 auto pen=CreatePen(PS_SOLID,2,RGB(12,12,16));auto brush=CreateSolidBrush(RGB(255,255,255));auto oldPen=SelectObject(dc,pen),oldBrush=SelectObject(dc,brush);Polygon(dc,points,4);SelectObject(dc,oldPen);SelectObject(dc,oldBrush);DeleteObject(pen);DeleteObject(brush);
}
// The world map's picture, drawn again only when the view, the size, the world or the explored map changes (map data at
// most every 250 ms, places still being painted sooner). Before (2026-11-28 author: "the world map lags"), every mouse move redrew the whole screen
// pixel by pixel.
struct WorldPicture{std::vector<uint32_t> pixels;int w=0,h=0;MyClientMap::View view{};uint64_t revision=0,at=0;std::filesystem::path folder;bool biomes=false,slime=false,pending=false;};
inline WorldPicture world;
// The chunk grid over the world map: a line on every 16th block, when chunks are big enough to see (MapView.h).
inline void ChunkGrid(HDC dc,int width,int height,const MyClientMap::View& view){
 double x0=1e18,x1=-1e18,z0=1e18,z1=-1e18;
 for(int i=0;i<4;++i){auto w=view.Unproject((i&1?width:-width)/2.0,(i&2?height:-height)/2.0);x0=std::min(x0,w.first);x1=std::max(x1,w.first);z0=std::min(z0,w.second);z1=std::max(z1,w.second);}
 auto pen=CreatePen(PS_SOLID,1,RGB(92,124,168));auto old=SelectObject(dc,pen);
 const int cx=width/2,cy=height/2;
 const auto line=[&](double ax,double az,double bx,double bz){auto a=view.Project(ax,az),b=view.Project(bx,bz);MoveToEx(dc,cx+int(std::lround(a.first)),cy+int(std::lround(a.second)),nullptr);LineTo(dc,cx+int(std::lround(b.first)),cy+int(std::lround(b.second)));};
 for(int x:MyClientMap::ChunkLines(x0,x1,view.zoom))line(x,z0,x,z1);
 for(int z:MyClientMap::ChunkLines(z0,z1,view.zoom))line(x0,z,x1,z);
 SelectObject(dc,old);DeleteObject(pen);
}
// The Biomes view: each explored block's biome colour over a little of the map (70/30), the map alone where no biome was read.
inline void TintBiomes(const MyClientMap::View& view,int width,int height,std::vector<uint32_t>& pixels){
 std::vector<uint32_t> ids;MyClientMap::RenderFlat(Biomes(),view,width,height,0,ids);
 for(size_t i=0;i<pixels.size() && i<ids.size();++i){if(!(ids[i]&255))continue;
  const uint32_t b=MyClientMap::BiomeColor(uint8_t(ids[i]&255)),m=pixels[i];
  auto mix=[&](int s){return ((((b>>s)&255)*7+((m>>s)&255)*3)/10)<<s;};
  pixels[i]=0xff000000u|mix(16)|mix(8)|mix(0);}
}
// The biome under a map position: its number (BiomeTable.h), 0 = not read there.
inline uint8_t BiomeAtBlock(int x,int z){return MyClientMap::BiomeOf(Biomes().Color(x,z));}
inline void DrawWorld(HDC dc,int width,int height,const MyClientMap::View& view,bool chunks=false,bool biomes=false,bool slime=false){
 slime=slime&&snapshot.dimension==0;
 width=std::clamp(width,1,8192);height=std::clamp(height,1,8192);
 const uint64_t now=GetTickCount64();
 const bool moved=world.w!=width||world.h!=height||world.view.x!=view.x||world.view.z!=view.z||world.view.zoom!=view.zoom||
                  world.view.angle!=view.angle||world.folder!=Maps().Folder()||world.biomes!=biomes||world.slime!=slime;
 const uint64_t revision=Maps().Revision()+Biomes().Revision()+Blocks().Revision();
 if(moved||world.pending||(world.revision!=revision&&now-world.at>=250)){
  Ground().Keep(MyClientMapLook::Sheet::MaxPictures);
  Ground().Draw(view,width,height,9,world.pixels);world.pending=Ground().Pending();
  if(biomes)TintBiomes(view,width,height,world.pixels);
  if(slime)MyClientMap::TintSlime(view,width,height,world.pixels);
  world.biomes=biomes;world.slime=slime;world.w=width;world.h=height;world.view=view;world.revision=revision;world.at=now;world.folder=Maps().Folder();
  TrimAll();
 }
 Blit(dc,0,0,width,height,world.pixels);
 if(chunks)ChunkGrid(dc,width,height,view);
 auto player=view.Project(snapshot.x,snapshot.z);const int cx=width/2,cy=height/2;
 if(ready && std::abs(player.first)<cx-14 && std::abs(player.second)<cy-14)Arrow(dc,cx+int(player.first),cy+int(player.second),snapshot.yaw*3.141592653589793/180+3.141592653589793-view.angle);
}
// The mouse pointer, drawn by the HUD: while the world map is open the game keeps the mouse and Windows' own pointer
// stays hidden (2026-11-28 author: "my cursor disappears on the world map"). Tip at (x, y).
inline void Pointer(HDC dc,int x,int y){
 static const POINT shape[]={{0,0},{0,17},{4,13},{7,20},{10,19},{7,12},{12,12}};
 POINT points[std::size(shape)];for(size_t i=0;i<std::size(shape);++i)points[i]={x+LONG(std::lround(shape[i].x*1.3)),y+LONG(std::lround(shape[i].y*1.3))};
 auto pen=CreatePen(PS_SOLID,1,RGB(0,0,0));auto brush=CreateSolidBrush(RGB(255,255,255));auto oldPen=SelectObject(dc,pen),oldBrush=SelectObject(dc,brush);
 Polygon(dc,points,int(std::size(points)));SelectObject(dc,oldPen);SelectObject(dc,oldBrush);DeleteObject(pen);DeleteObject(brush);
}
inline void Draw(HDC dc,int x,int y,int width,int height,MyClientMap::View view,bool circle,bool mobs,bool border,COLORREF borderColor,bool slime=false){
 width=std::clamp(width,1,8192);height=std::clamp(height,1,8192);
 const int cx=width/2,cy=height/2,radius=std::min(cx,cy)-3;
 static std::vector<uint32_t> pixels;
 if(!open)Ground().Keep(40);   // the world map's pictures are let go once it is closed
 Ground().DrawTurned(view,width,height,circle?radius+1:0,4,pixels);
 if(slime&&snapshot.dimension==0)MyClientMap::TintSlime(view,width,height,pixels);
 if(circle)for(int py=0;py<height;++py)for(int px=0;px<width;++px){
  const double dx=px-cx,dy=py-cy;
  if(!MyClientMap::InCircle(dx,dy,radius))pixels[size_t(py)*width+px]=MyClientMap::InCircle(dx,dy,radius+3)?0xff565662:0xffff00ff;
 }
 if(circle && mobs && MyClientMap::AutoMobs(snapshot.locality,snapshot.realm!=0))for(unsigned i=0;i<snapshot.mobCount && i<MyClientMap::MaxMobs;++i){
  auto const& mob=snapshot.mobs[i];auto at=view.Project(mob.x,mob.z);if(!std::isfinite(at.first)||!std::isfinite(at.second))continue;
  if(!MyClientMap::InCircle(at.first,at.second,radius-9))continue;
  const int mx=cx+int(at.first),my=cy+int(at.second);
  // Another player with a face from their skin: the face 13x13 in a white 1 px outline (author 2026-11-29).
  if(const uint32_t* skinFace=mob.player && haveFaces?MyClientMapFaces::FaceFor(playerFaces,mob.pad):nullptr){
   for(int sy=-7;sy<=7;++sy)for(int sx=-7;sx<=7;++sx){
    int px=mx+sx,py=my+sy;if(px<0||py<0||px>=width||py>=height)continue;
    uint32_t value=0xffffffffu;
    if(std::abs(sx)<7 && std::abs(sy)<7){
     value=skinFace[((sy+6)*MyClientMapFaces::Side/13)*MyClientMapFaces::Side+(sx+6)*MyClientMapFaces::Side/13];
     const uint32_t alpha=value>>24;   // see-through face pixels: the map under them
     auto& under=pixels[size_t(py)*width+px];
     uint32_t mixed=0xff000000u;
     for(int c=0;c<24;c+=8)mixed|=((((value>>c)&0xff)*alpha+((under>>c)&0xff)*(255-alpha))/255)<<c;
     value=mixed;
    }
    pixels[size_t(py)*width+px]=value;
   }
   continue;
  }
  // The mob's own face (MobIcons.h) with a thin dark outline; a hostile one's in the border colour, when that is on.
  if(const auto* icon=mob.player?nullptr:Art().Face(mob.type)){
   const uint32_t outline=mob.enemy&&border?0xff000000u|MyClientMap::Rgb(GetRValue(borderColor),GetGValue(borderColor),GetBValue(borderColor)):0xff101218u;
   for(int sy=0;sy<icon->h;++sy)for(int sx=0;sx<icon->w;++sx){
    const uint32_t value=icon->px[size_t(sy)*icon->w+sx];const int px=mx-icon->w/2+sx,py=my-icon->h/2+sy;
    if(!value||px<0||py<0||px>=width||py>=height||!MyClientMap::InCircle(px-cx,py-cy,radius))continue;
    pixels[size_t(py)*width+px]=value==MyClientMobIcons::OutlineMark?outline:value;
   }
   continue;
  }
  const uint32_t dot=mob.player?0xffffffffu:mob.enemy?0xffff4040u:0xff55dd77u;
  for(int sy=-3;sy<=3;++sy)for(int sx=-3;sx<=3;++sx){
   const int px=mx+sx,py=my+sy;if(sx*sx+sy*sy>9||px<0||py<0||px>=width||py>=height)continue;
   pixels[size_t(py)*width+px]=dot;
  }
 }
 Blit(dc,x,y,width,height,pixels);
 auto player=view.Project(snapshot.x,snapshot.z);
 if(ready && std::abs(player.first)<cx-14 && std::abs(player.second)<cy-14)Arrow(dc,x+cx+int(player.first),y+cy+int(player.second),snapshot.yaw*3.141592653589793/180+3.141592653589793-view.angle);
 if(circle){auto north=view.Project(view.x,view.z-100);double angle=std::atan2(north.second,north.first);int nx=x+cx+int(std::cos(angle)*(radius-12)),ny=y+cy+int(std::sin(angle)*(radius-12));
  if(HudMinecraftLook()){const float unit=2*minimapHud.scale;GameText(dc,nx-GameTextWidth(dc,L"N",unit)/2,ny-int(3.5f*unit),L"N",RGB(255,255,255),unit);}
  else DrawTextCentered(dc,nx-8,ny-8,16,16,L"N",RGB(255,255,255),14);}
 TrimAll();
}
}
