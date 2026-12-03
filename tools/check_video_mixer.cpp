// license:BSD-3-Clause
// Exhaustive final-mixer check against Figure A-8's dual S153 wiring.
#include "../mame/hp150_video.h"
#include <cassert>
#include <iostream>

int main()
{
 unsigned cases=0;
 for(unsigned graphics=0;graphics<2;graphics++)
 for(unsigned alpha=0;alpha<2;alpha++)
 for(unsigned inverse=0;inverse<2;inverse++)
 for(unsigned hb=0;hb<2;hb++){
  // U615 B combines DOTS, active-low CHARL and active-low NUL.
  const bool dots=graphics;
  const bool charl=!alpha;
  const bool nul=true; // Underline, when present, enters the alpha input.
  const bool b=!(!dots&&charl&&nul);
  const bool inputs[4]={!b,b,!dots,dots};
  const unsigned aoffl=0,ninvl=!inverse;
  const bool selected=inputs[(aoffl<<1)|ninvl];
  // NHBL gates the half-bright mux and its inverse gates the full-bright mux.
  const bool nhbl=!hb;
  const bool half_output=!nhbl&&selected;
  const bool full_output=nhbl&&selected;
  const unsigned expected=full_output?2:half_output?1:0;
  assert(hp150_video_level(graphics,alpha,inverse,hb)==expected);
  ++cases;
 }
 assert(hp150_video_level(true,false,true,false)==0); // graph over inverse space
 assert(hp150_video_level(false,false,true,false)==2); // inverse background
 assert(hp150_video_level(true,false,false,true)==1); // dim graphics in HB cell
 std::cout<<"PASS: "<<cases<<" final-mixer truth-table cases\n";
}
