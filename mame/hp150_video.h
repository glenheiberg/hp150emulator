// license:BSD-3-Clause
// HP-150 final video mixer, TRM Figure A-8 (U510/U615/U715/U712).
#pragma once
#include <cstdint>

// Called inside an enabled alpha cell. Graphics has already been gated by
// GREN; alpha ink includes the decoded glyph and underline. The final mux
// selects B or /B, where B is the combined graphics/alpha/underline stream.
// NHBL selects full or half brightness for that entire combined stream.
// Alpha-off pixels bypass this stage and retain their graphics-only output.
constexpr std::uint8_t hp150_video_level(bool graphics, bool alpha,
                                       bool inverse, bool half_bright)
{
 const bool dot=(graphics||alpha)!=inverse;
 return dot ? (half_bright ? 1 : 2) : 0;
}
