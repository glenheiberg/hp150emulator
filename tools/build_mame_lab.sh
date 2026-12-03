#!/usr/bin/env bash
set -euo pipefail
# Use a separate MAME source tree. Does not modify system installations.
source_tree=${1:?Usage: build_mame_lab.sh /path/to/mame-0.289-source}
script_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
cp -- "$script_dir/../mame/hp150.cpp" "$script_dir/../mame/hp150_alpha.h" "$script_dir/../mame/hp150_touch.h" "$script_dir/../mame/hp150_video.h" "$script_dir/../mame/hp150_scroll.h" "$script_dir/../mame/hp150_keyboard.h" "$script_dir/../mame/hp150_sound.h" "$source_tree/src/mame/hp/"
python3 - "$source_tree/src/mame/mame.lst" <<'PYLIST'
from pathlib import Path
import sys
p=Path(sys.argv[1]);s=p.read_text()
if not any(line.strip()=="hp150" for line in s.splitlines()):
    p.write_text(s+"\n@source:hp/hp150.cpp\nhp150\n")
PYLIST
for patch_file in "$script_dir"/../mame/patches/*.patch; do
 if patch --dry-run --forward --silent -d "$source_tree" -p1 < "$patch_file"; then
  patch --forward -d "$source_tree" -p1 < "$patch_file"
 elif patch --dry-run --reverse --silent -d "$source_tree" -p1 < "$patch_file"; then
  : # already applied
 else
  echo "Patch does not match this MAME source tree: $patch_file" >&2
  exit 2
 fi
done
make -C "$source_tree" -j"${HP150_BUILD_JOBS:-1}" \
  REGENIE=1 SUBTARGET=hp150lab SOURCES=src/mame/hp/hp9k_3xx.cpp,src/mame/hp/hp150.cpp \
  OSD=sdl NO_X11=1 NO_USE_XINPUT=1 NO_OPENGL=1 USE_QTDEBUG=0 \
  NO_USE_MIDI=1 NO_USE_PORTAUDIO=1 NO_USE_PULSEAUDIO=1 NO_USE_PIPEWIRE=1 \
  OPTIMIZE=1 SYMBOLS=0 NOWERROR=1 "${@:2}"
