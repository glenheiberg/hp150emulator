// license:BSD-3-Clause
// HP-150 single-height contiguous-row-table scanline geometry.
#pragma once
#include <algorithm>
#include <cstdint>

struct hp150_row_span
{
 int y,first,last;
};

inline bool hp150_scroll_active(const std::uint8_t *r)
{
 // PB/SS=0 selects smooth scroll (SMC datasheet; original ROM uses RB=01).
 return !(r[0x0b]&0x40) && r[0x11]<r[0x12] && r[0x11]<=r[7]
        && ((r[0x17]>>1)&0x3f)>0 && !(r[0x17]&0x80);
}

inline hp150_row_span hp150_scroll_span(const std::uint8_t *r,unsigned row)
{
 const int height=(r[8]&31)+1;
 hp150_row_span span{6+int(row)*height,0,height};
 if(!hp150_scroll_active(r))return span;
 const int start=r[0x11],end=r[0x12];
 const int offset=std::min<int>((r[0x17]>>1)&0x3f,height);
 if(int(row)>=start && int(row)<=end){
  span.y-=offset;
  if(int(row)==start)span.first=offset;
  if(int(row)==end)span.last=offset;
 }else if(int(row)>end){
  // The partial incoming row consumes an additional table entry. Subsequent
  // rows (including softkeys) retain their raster positions, not table indices.
  span.y-=height;
 }
 return span;
}
