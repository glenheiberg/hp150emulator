// license:BSD-3-Clause
#include "../mame/hp150_sound.h"
#include <cassert>
#include <iostream>
int main(){
 hp150_speaker_control s;assert(!s.mode&&!s.keyclick&&!s.level);
 s.click(0);assert(!s.mode);s.command(0x40,0);assert(!s.mode);
 for(unsigned n=0;n<16;n++){
  assert(s.command(0x30+n,1000));assert(s.mode==1&&s.level&&s.deadline==101000);
  const auto h=s.half_period;assert(h==hp150_speaker_control::bell_half_period(n));
  if(n)assert(h<hp150_speaker_control::bell_half_period(n-1));
  s.advance(1000+h-1);assert(s.level);s.advance(1000+h);assert(!s.level);
  s.command(0x23,1000+h);s.click(1000+h);assert(s.mode==1);
  s.advance(101000);assert(!s.mode&&!s.level);
 }
 s.command(0x23,0);s.command(0x40,10);assert(s.mode==2&&s.level);
 s.advance(1009);assert(s.mode==2);s.advance(1010);assert(!s.mode&&!s.level);
 s.command(0x22,2000);s.click(2001);assert(!s.mode);
 s.command(0x30,3000);s.command(0x08,4000);assert(!s.mode&&!s.level);
 s.command(0x3f,5000);assert(s.mode==1&&s.deadline==105000);
 s.command(0x31,6000);assert(s.deadline==106000&&s.next_edge==6000+s.half_period);
 const auto due=s.due();s.command(0x22,6010);assert(s.due()==due&&s.mode==1);
 auto restored=s;for(int now=6020;now<120000;now+=10){s.advance(now);restored.advance(now);assert(s.mode==restored.mode&&s.level==restored.level&&s.due()==restored.due());}
 s.command(0x23,0);s.command(0x30,0);s.reset();assert(!s.mode&&!s.level&&!s.keyclick&&!s.due());
 assert(!s.command(0x26,0));assert(!s.command(0x24,0));assert(!s.command(0x10,0));
 std::cout<<"PASS: 16 pitches, duration/edges, stop/restart, retrigger, keyclick gating, bell priority, reset and state continuation\n";
}
