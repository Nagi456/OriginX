#pragma once
#ifdef _WIN32
#include <windows.h>
#endif
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <array>
#include <string>
#include <string_view>
#include <type_traits>
#include <algorithm>
#include "PartyData.h"
namespace MyClientMap {
constexpr uint32_t Magic=0x4d434d50,Version=4;   // 2: cave/wantCave at the end (cave mode); 3: biomes (BiomeTable.h numbers, 2026-12); 4: blocks/under (BlockTable.h numbers)
constexpr int Window=128,MaxMobs=128;
struct Mob {float x,z;uint32_t type;uint8_t enemy,player;uint16_t pad;};
struct Shared {
 uint32_t magic,version,size,pid;uint64_t at,hudAt;
 int32_t originX,originZ,dimension;uint32_t locality;
 float x,y,z,yaw;uint32_t wantMap,wantMobs,mobCount,realm;
 char world[96],server[64];Mob mobs[MaxMobs];
 uint32_t cells[Window*Window];int16_t heights[Window*Window];
 uint32_t cave,wantCave;   // cave: these cells are the cave under the player (DLL); wantCave: the HUD allows it
 uint8_t biomes[Window*Window];   // each cell's biome (BiomeTable.h), 0 = not read
 uint16_t blocks[Window*Window];  // each cell's top block (BlockTable.h), 0 = no number
 uint16_t under[Window*Window];   // what is under it: the bed of water, the ground a plant stands on
};
static_assert(sizeof(Mob)==16 && sizeof(Shared)==182520);
static_assert(std::is_trivially_copyable<Shared>::value);
static_assert(offsetof(Shared,mobs)==240 && offsetof(Shared,cells)==2288 && offsetof(Shared,heights)==67824 && offsetof(Shared,cave)==100592 && offsetof(Shared,biomes)==100600 && offsetof(Shared,blocks)==116984 && offsetof(Shared,under)==149752);
inline bool Valid(const Shared& s,uint32_t pid) {return s.magic==Magic && s.version==Version && s.size==sizeof(s) && s.pid==pid && s.mobCount<=MaxMobs && s.locality<=2 && s.realm<=1 && s.cave<=1;}
// Cave mode: the top solid block above the player (roofY) against the eye height. In at 6+ blocks above the eyes,
// out again only at 2 or less, so standing under a tree or a ledge does not flip it back and forth.
inline bool CaveNext(bool cave,int roofY,double eyeY) {const double d=roofY-eyeY;return cave?d>2:d>=6;}
inline bool Fresh(uint64_t at,uint64_t now) {return at && at<=now && now-at<=3000;}
inline uint32_t ConnectionLocality(bool canRead,bool hasConnection,int type,std::string_view host) {
 if(!canRead || !hasConnection)return 0;
 const bool loopback=host=="127.0.0.1" || host=="localhost" || host=="::1";
 if(loopback || (type==0 && host.empty()))return 1;
 return host.empty()?0u:2u;
}
inline bool AutoMobs(uint32_t locality,bool realm) {return locality==1 || realm;}
// No minimap, world map or waypoints at all on The Hive (2026-12-09 author decision: Hive's rules deny minimaps).
// `server`: the map's server address; `tabHive`: the tab list's own Hive check. Either one is enough.
inline bool HiddenOnServer(std::string_view server,bool tabHive) {return tabHive || MyClientParty::HiveDomain(server);}
inline uint32_t Cell(uint32_t rgb,unsigned depth,bool read) {return (rgb&0xffffff)|(std::min(depth,127u)<<24)|(read?0x80000000u:0);}
inline void CopyText(char* out,size_t size,std::string_view text) {if(!size)return;size_t n=std::min(size-1,text.size());while(n<text.size() && n && (static_cast<unsigned char>(text[n])&0xc0)==0x80)--n;std::memcpy(out,text.data(),n);out[n]=0;}
// One layer moved by (dx, dz); what comes in from outside is 0. One layer at a time: the game's stack is not ours to fill.
template<class T> inline void ShiftLayer(T* layer,int dx,int dz) {
 std::array<T,size_t(Window)*Window> moved{};
 if(dx>-Window && dx<Window && dz>-Window && dz<Window)
  for(int z=0;z<Window;++z)for(int x=0;x<Window;++x){int sx=x+dx,sz=z+dz;if(sx>=0 && sx<Window && sz>=0 && sz<Window)moved[size_t(z)*Window+x]=layer[size_t(sz)*Window+sx];}
 std::copy(moved.begin(),moved.end(),layer);
}
inline void Shift(Shared& s,int dx,int dz) {
 if(!dx && !dz)return;
 ShiftLayer(s.cells,dx,dz);ShiftLayer(s.heights,dx,dz);ShiftLayer(s.biomes,dx,dz);ShiftLayer(s.blocks,dx,dz);ShiftLayer(s.under,dx,dz);
}
#ifdef _WIN32
class Channel {
 HANDLE mapping_=nullptr,mutex_=nullptr;Shared* data_=nullptr;
public:
 Channel()=default;Channel(const Channel&)=delete;Channel& operator=(const Channel&)=delete;
 ~Channel(){Close();}Shared* Data(){return data_;}
 void Close(){if(data_)UnmapViewOfFile(data_);if(mapping_)CloseHandle(mapping_);if(mutex_)CloseHandle(mutex_);data_=nullptr;mapping_=mutex_=nullptr;}
 bool Lock(){if(!mutex_)return false;DWORD r=WaitForSingleObject(mutex_,0);if(r==WAIT_ABANDONED){if(data_)data_->at=0;ReleaseMutex(mutex_);return false;}return r==WAIT_OBJECT_0;}
 void Unlock(){ReleaseMutex(mutex_);}
 bool Open(DWORD pid,bool producer){Close();auto name=std::wstring(L"Local\\MyClient.Map.v4.")+std::to_wstring(pid);
 mutex_=producer?CreateMutexW(nullptr,FALSE,(name+L".Lock").c_str()):OpenMutexW(SYNCHRONIZE|MUTEX_MODIFY_STATE,FALSE,(name+L".Lock").c_str());
 if(!mutex_)return false;
 mapping_=producer?CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Shared),name.c_str()):OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name.c_str());
 if(mapping_)data_=static_cast<Shared*>(MapViewOfFile(mapping_,FILE_MAP_ALL_ACCESS,0,0,sizeof(Shared)));
 if(!data_){Close();return false;}if(producer){if(!Lock()){Close();return false;}*data_={};data_->magic=Magic;data_->version=Version;data_->size=sizeof(Shared);data_->pid=pid;Unlock();}return true;}
};
#endif
}
