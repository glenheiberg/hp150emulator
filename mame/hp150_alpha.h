// license:BSD-3-Clause
// copyright-holders:HP-150 emulation project
#pragma once
#include <cstdint>

// Pixel-equivalent decoding of U513 plus Figure A-8's line-draw/copy-bit
// and half-dot circuits. This does not model individual TTL clock edges.
constexpr bool hp150_alpha_ink(std::uint8_t dots, unsigned bank, unsigned half_dot)
{
 if(bank==2){
  // Line draw: D7..D0 are eight active-low dots, followed by a copy of D0.
  const unsigned column=half_dot/2;
  const unsigned bit=column<8 ? 7-column : 0;
  return !((dots>>bit)&1);
 }
 // Other banks: seven dots D6..D0, blank cell margins, D7 half-dot delay.
 const int dot=int(half_dot)-2-(dots>>7);
 return dot>=0&&dot<14&&!((dots>>(6-dot/2))&1);
}
