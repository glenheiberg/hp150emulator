// license:BSD-3-Clause
// Documented original HP-150 8041 bell interface, with explicit HLE acoustics.
#pragma once
#include <algorithm>
#include <cstdint>

struct hp150_speaker_control
{
 bool keyclick=false,level=false;
 std::uint8_t mode=0; // 0 idle, 1 bell, 2 click
 std::int64_t deadline=0,next_edge=0;
 std::uint32_t half_period=0;
 static constexpr std::int64_t bell_duration=100000; // TRM: approximately 100ms
 static constexpr std::int64_t click_duration=1000; // HLE approximation, not ROM data
 static constexpr std::uint32_t bell_half_period(unsigned n)
 {
  // Linear PERIOD interpolation between TRM's approximate 290 and 1700 Hz.
  // Intermediate timer reloads are unknown without the 8041 ROM/measurements.
  return 1724-((1430*(n&15)+7)/15);
 }
 void stop(){mode=0;level=false;deadline=next_edge=0;half_period=0;}
 void reset(){stop();keyclick=false;}
 void click(std::int64_t now)
 {
  if(!keyclick||mode==1)return; // One transducer; do not replace a bell with a click.
  mode=2;level=true;deadline=now+click_duration;next_edge=0;half_period=0;
 }
 bool command(std::uint8_t cmd,std::int64_t now)
 {
  if(cmd>=0x30&&cmd<=0x3f){
   mode=1;level=true;half_period=bell_half_period(cmd&15);
   deadline=now+bell_duration;next_edge=now+half_period;return true;
  }
  switch(cmd){
  case 0x08:stop();return true;
  case 0x22:keyclick=false;return true;
  case 0x23:keyclick=true;return true;
  case 0x40:click(now);return true;
  default:return false;
  }
 }
 std::int64_t due() const{return mode==1?std::min(deadline,next_edge):deadline;}
 void advance(std::int64_t now)
 {
  if(!mode)return;
  if(now>=deadline){stop();return;}
  if(mode==1)while(next_edge<=now){level=!level;next_edge+=half_period;}
 }
};
