#include "MapChannel.h"
#include <cassert>
#include <iostream>
using namespace MyClientMap;
int main(){
 Shared s{};s.magic=Magic;s.version=Version;s.size=sizeof(s);s.pid=42;assert(Valid(s,42));assert(!Valid(s,43));
 auto valid=s;s.magic=0;assert(!Valid(s,42));s=valid;s.version=9;assert(!Valid(s,42));s=valid;s.size=1;assert(!Valid(s,42));s=valid;
 s.mobCount=129;assert(!Valid(s,42));s.mobCount=0;
 assert(Cell(0x123456,9,true)==0x89123456);assert(Cell(0xffffff,999,false)==0x7fffffff);
 s.cells[20*Window+10]=Cell(0x123456,0,true);s.heights[20*Window+10]=70;
 Shift(s,3,-2);assert(s.cells[22*Window+7]==Cell(0x123456,0,true) && s.heights[22*Window+7]==70);assert(!s.cells[20*Window+10]);
 Shift(s,128,0);for(auto c:s.cells)assert(!c);
 char text[4];CopyText(text,sizeof(text),"abcdef");assert(std::string(text)=="abc");CopyText(text,0,"x");
 assert(AutoMobs(1,false) && AutoMobs(2,true) && !AutoMobs(2,false) && !AutoMobs(0,false));
 assert(ConnectionLocality(false,false,-1,"")==0);
 assert(ConnectionLocality(true,false,-1,"")==0);
 assert(ConnectionLocality(true,true,0,"")==1);
 assert(ConnectionLocality(true,true,1,"127.0.0.1")==1);
 assert(ConnectionLocality(true,true,1,"example.org")==2);
 assert(ConnectionLocality(true,true,0,"example.org")!=1);
 // Cave mode: in when the roof is 6+ above the eyes, out again only when it is 2 or less (no flicker in between).
 assert(!CaveNext(false,70,65.0) && CaveNext(false,71,65.0) && CaveNext(true,68,65.0) && !CaveNext(true,67,65.0));
 assert(!CaveNext(true,-64,65.0));   // no block above at all: open sky
 s=valid;s.cave=2;assert(!Valid(s,42));s.cave=1;assert(Valid(s,42));
 static_assert(Version==4 && offsetof(Shared,cave)==100592 && offsetof(Shared,biomes)==100600 && offsetof(Shared,blocks)==116984 &&
               offsetof(Shared,under)==149752 && sizeof(Shared)==182520);
 s=valid;s.biomes[20*Window+10]=7;Shift(s,3,-2);assert(s.biomes[22*Window+7]==7 && !s.biomes[20*Window+10]);
 s=valid;s.blocks[20*Window+10]=700;s.under[20*Window+10]=12;Shift(s,3,-2);
 assert(s.blocks[22*Window+7]==700 && s.under[22*Window+7]==12 && !s.blocks[20*Window+10] && !s.under[20*Window+10]);
 // 2026-12-09 author decision (Hive's rules deny minimaps): no maps at all on The Hive, by its address or by the
 // tab list's own Hive check.
 assert(HiddenOnServer("geo.hivebedrock.network",false) && HiddenOnServer("nethernet.playhive.com:19132",false));
 assert(HiddenOnServer("",true) && HiddenOnServer("1.2.3.4",true));
 assert(!HiddenOnServer("",false) && !HiddenOnServer("127.0.0.1",false) && !HiddenOnServer("play.cubecraft.net",false));
 assert(!HiddenOnServer("nothivebedrock.network",false));
 std::cout<<"map channel ok\n";
}
