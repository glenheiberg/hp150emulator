// license:BSD-3-Clause
// Original HP-150 physical scanner and repeat behavior; no character translation.
#pragma once
#include <algorithm>
#include <cstdint>
#include <iterator>

struct hp150_keyboard_scan
{
 std::uint8_t keys[128]={},reported[128]={},address=0,repeat_key=0xff;
 std::int64_t repeat_due=0;
 static constexpr std::int64_t repeat_delay=500000; // TRM 3-46, microseconds

 void stop_repeat(){repeat_key=0xff;repeat_due=0;}
 void initialize()
 {
  address=0;stop_repeat();
  std::fill(std::begin(reported),std::end(reported),0);
 }
 void set_key(unsigned key,bool down)
 {
  key&=127;keys[key]=down;
  // Do not enqueue repeats after physical release while its break waits to scan.
  if(!down&&repeat_key==key)stop_repeat();
 }
 // Return a raw make/break byte, or -1. The caller owns OBF and IRQ handshakes.
 int next(std::int64_t now,bool enabled,bool blocked,std::uint32_t interval)
 {
  if(!interval)stop_repeat();
  if(!enabled||blocked)return -1;
  const auto key=address;address=(address+1)&127;
  if(keys[key]!=reported[key]){
   reported[key]=keys[key];
   if(keys[key]&&interval){repeat_key=key;repeat_due=now+repeat_delay;}
   return key|(keys[key]?0:128);
  }
  if(repeat_key==0xff||now<repeat_due)return -1;
  if(!keys[repeat_key]){stop_repeat();return -1;}
  // All physical transitions precede repeats, especially modifier/release edges.
  for(unsigned i=0;i<128;i++)if(keys[i]!=reported[i])return -1;
  // Coalesce a late repeat; never queue a burst after an unread output byte.
  repeat_due=now+interval;
  return repeat_key;
 }
};
