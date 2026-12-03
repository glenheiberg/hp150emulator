// license:BSD-3-Clause
// HP-150 infrared beam geometry, TRM 3-41..3-43. No application hit testing.
#pragma once
#include <algorithm>
#include <cstdint>

namespace hp150_touch {
// Return midpoint (doubled beam rank), -1 for clear, -2 for invalid pattern.
inline int midpoint(uint32_t mask, unsigned beams)
{
 if(mask >> beams)return -2;
 if(!mask)return -1;
 unsigned first=0,last=beams-1;
 while(!(mask&(1U<<first)))++first;
 while(!(mask&(1U<<last)))--last;
 const uint32_t group=((1U<<(last-first+1))-1)<<first;
 return mask==group ? int(first+last) : -2;
}
inline uint32_t beams_for(unsigned midpoint)
{
 return (midpoint&1 ? 3U : 1U)<<(midpoint/2);
}
inline bool pointer_beams(float x,float y,uint32_t &columns,uint32_t &rows)
{
 columns=rows=0;
 if(!(x>=0 && x<1 && y>=0 && y<1))return false;
 const int col=std::clamp(int((x*1536-51)/18),0,79);
 const int row=std::clamp(int((y*390-6)/14),0,26);
 columns=beams_for(unsigned(col/2+1));
 rows=beams_for(unsigned(row));
 return true;
}
}
