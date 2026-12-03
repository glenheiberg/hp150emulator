// license:BSD-3-Clause
#include "../mame/hp150_scroll.h"
#include <cassert>
#include <iostream>
int main()
{
 std::uint8_t r[64]={};r[7]=26;r[8]=13;r[0x0b]=1;
 unsigned cases=0;
 for(unsigned start=0;start<27;start++)for(unsigned end=start+1;end<=27;end++)
 for(unsigned offset=1;offset<=14;offset++){
  r[17]=start;r[18]=end;r[23]=offset*2;
  assert(hp150_scroll_active(r));
  int source[378];for(auto &v:source)v=-1;
  for(unsigned row=0;row<28;row++){
   const auto span=hp150_scroll_span(r,row);
   for(int sy=span.first;sy<span.last;sy++){
    const int y=span.y+sy-6;
    if(y<0||y>=378)continue;
    assert(source[y]==-1); // no two rows can paint one destination scanline
    source[y]=row*14+sy;
   }
  }
  for(int y=0;y<378;y++){
   int expected=y;
   if(y>=int(start*14)&&y<int(end*14))expected+=offset;
   else if(y>=int(end*14))expected+=14;
   assert(source[y]==expected); // no missing line; stationary area preserved
  }
  cases++;
 }
 r[17]=0;r[18]=24;r[23]=0;assert(!hp150_scroll_active(r));
 r[23]=4;r[11]=0x41;assert(!hp150_scroll_active(r));
 r[11]=1;r[17]=255;r[18]=255;assert(!hp150_scroll_active(r));
 r[17]=0;r[18]=24;r[23]=0x84;assert(!hp150_scroll_active(r));
 for(unsigned row=0;row<27;row++){
  auto s=hp150_scroll_span(r,row);assert(s.y==6+int(row)*14&&s.first==0&&s.last==14);
 }
 std::cout<<"PASS: "<<cases<<" scroll windows/offsets; no gaps, overlaps or stationary-row displacement; disabled cases unchanged\n";
}
