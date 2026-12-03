#!/usr/bin/env bash
set -euo pipefail
source_tree=${1:?Usage: build_chdman.sh /path/to/prepared-mame-0.289-source [make-options...]}
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
# The prepared lab's generated tool projects share the already-built libraries.
make -C "$source_tree" \
  TOOLS=1 REGENIE=1 SUBTARGET=hp150lab \
  SOURCES=src/mame/hp/hp9k_3xx.cpp,src/mame/hp/hp150.cpp \
  OSD=sdl NO_X11=1 NO_USE_XINPUT=1 NO_OPENGL=1 USE_QTDEBUG=0 \
  NO_USE_MIDI=1 NO_USE_PORTAUDIO=1 NO_USE_PULSEAUDIO=1 NO_USE_PIPEWIRE=1 \
  OPTIMIZE=1 SYMBOLS=0 NOWERROR=1 "${@:2}" \
  build/projects/sdl/mamehp150lab/gmake-linux/Makefile
make -C "$source_tree/build/projects/sdl/mamehp150lab/gmake-linux" \
  -f chdman.make config=release64 -j"${HP150_BUILD_JOBS:-2}"
cp -- "$source_tree/chdman" "$root/build/chdman.next"
mv -- "$root/build/chdman.next" "$root/build/chdman"
