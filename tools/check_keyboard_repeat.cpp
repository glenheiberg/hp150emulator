// license:BSD-3-Clause
// Tests the actual scanner/repeat state machine used by the MAME driver.
#include "../mame/hp150_keyboard.h"
#include <cassert>
#include <iostream>
#include <random>
#include <vector>

int edge(hp150_keyboard_scan &s,unsigned key,bool down,std::int64_t &time,unsigned interval=50000)
{
 s.set_key(key,down);
 for(unsigned i=0;i<128;i++,time+=200){
  const int value=s.next(time,true,false,interval);
  if(value>=0){assert(value==int(key|(down?0:128)));time+=200;return value;}
 }
 assert(false);return -1;
}
int main()
{
 unsigned scenarios=0;
 for(unsigned interval:{100000U,50000U,33333U}){
  hp150_keyboard_scan s;std::int64_t now=0;
  edge(s,0x53,true,now,interval);const auto first=now-200;
  for(;now<first+500000;now+=200)assert(s.next(now,true,false,interval)==-1);
  assert(s.next(now,true,false,interval)==0x53);const auto repeated=now;
  for(now+=200;now<repeated+interval;now+=200)assert(s.next(now,true,false,interval)==-1);
  assert(s.next(now,true,false,interval)==0x53);++scenarios;
 }
 {hp150_keyboard_scan s;std::int64_t t=0;edge(s,0x53,true,t);s.set_key(0x53,false);
  for(;t<1000000;t+=200){int v=s.next(t,true,false,50000);assert(v==-1||v==0xd3);}++scenarios;}
 {hp150_keyboard_scan s;std::int64_t t=0;edge(s,0x53,true,t);s.stop_repeat();
  for(;t<1000000;t+=200)assert(s.next(t,true,false,50000)==-1);
  edge(s,0x53,false,t);edge(s,0x53,true,t);assert(s.repeat_key==0x53);++scenarios;}
 {hp150_keyboard_scan s;std::int64_t t=0;edge(s,0x53,true,t);edge(s,0x77,true,t);
  edge(s,0x53,false,t);assert(s.repeat_key==0x77);edge(s,0x77,false,t);assert(s.repeat_key==0xff);++scenarios;}
 {hp150_keyboard_scan s;std::int64_t t=0;edge(s,0x53,true,t);const auto original=s.repeat_due;
  s.set_key(0x53,true);assert(s.repeat_due==original); // duplicate host keydown cannot rearm
  for(t=500000;t<2000000;t+=200)assert(s.next(t,true,true,50000)==-1);
  assert(s.next(t,true,false,50000)==0x53);assert(s.next(t+200,true,false,50000)==-1);++scenarios;}
 {hp150_keyboard_scan s;std::int64_t t=0;edge(s,0x53,true,t);
  for(t=500000;t<1000000;t+=200)assert(s.next(t,false,false,50000)==-1);
  s.initialize();assert(s.repeat_key==0xff);edge(s,0x53,true,t);assert(s.repeat_due==t-200+500000);++scenarios;}
 {hp150_keyboard_scan s;std::int64_t t=0;edge(s,0x53,true,t);s.set_key(0x41,true);
  for(t=1000000;;t+=200){int v=s.next(t,true,false,50000);if(v>=0){assert(v==0x41);break;}}
  assert(s.repeat_key==0x41);++scenarios;}
 {hp150_keyboard_scan s;std::int64_t t=0;edge(s,0x53,true,t);
  assert(s.next(1000000,true,false,0)==-1);assert(s.repeat_key==0xff);++scenarios;}
 {hp150_keyboard_scan s;std::int64_t t=0;edge(s,0x53,true,t);edge(s,0x77,true,t);
  edge(s,0x77,false,t); // Older A stays held; releasing B must not resume A.
  for(;t<2000000;t+=200)assert(s.next(t,true,false,50000)==-1);++scenarios;}
 {hp150_keyboard_scan s;std::int64_t t=0;edge(s,0x53,true,t);edge(s,0x77,true,t);
  s.set_key(0x53,false);t=1000000;
  for(;;t+=200){int v=s.next(t,true,false,50000);if(v>=0){assert(v==0xd3);break;}}
  assert(s.next(t+200,true,false,50000)==0x77);++scenarios;}
 {hp150_keyboard_scan s;std::int64_t t=0;edge(s,0x53,true,t);auto restored=s;
  for(unsigned i=0;i<10000;i++,t+=200){
   if(i==2500){s.set_key(0x77,true);restored.set_key(0x77,true);}
   if(i==6500){s.set_key(0x53,false);restored.set_key(0x53,false);}
   assert(s.next(t,true,i%7==0,50000)==restored.next(t,true,i%7==0,50000));
  }++scenarios;}
 // 200,000 deterministic mixed transitions/backpressure ticks must retain the
 // previous scanner's exact report order with repeat disabled.
 std::mt19937 random(0x1508041);hp150_keyboard_scan s;unsigned address=0;
 bool physical[128]={},reported[128]={};unsigned reports=0;
 for(unsigned tick=0;tick<200000;tick++){
  if(random()%11==0){unsigned k=random()%128;physical[k]=!physical[k];s.set_key(k,physical[k]);}
  bool enabled=random()%19!=0,blocked=random()%7==0;int expected=-1;
  if(enabled&&!blocked){unsigned k=address;address=(address+1)&127;
   if(physical[k]!=reported[k]){reported[k]=physical[k];expected=k|(physical[k]?0:128);}}
  assert(s.next(std::int64_t(tick)*200,enabled,blocked,0)==expected);
  if(expected>=0)++reports;
 }
 std::cout<<"PASS: "<<scenarios<<" repeat scenarios, 200000 baseline-equivalence ticks, "<<reports<<" physical reports\n";
}
