#!/usr/bin/env bash
set -euo pipefail
# Separate HP9134D boot profile. Existing floppy settings and disks are retained.
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
binary=${HP150_MAME:-$root/build/hp150lab}
python3 "$root/tools/prepare_roms.py" --source "$root/originals/roms" \
  --destination "$root/local/roms/hp150" >/dev/null
python3 "$root/tools/prepare_hard_disk.py"
mkdir -p -- "$root/local/hard/nvram/hp150" "$root/local/hard/cfg"
if [[ ! -e "$root/local/hard/nvram/hp150/cmos" ]]; then
  cp -- "$root/fixtures/cmos-release-d.bin" "$root/local/hard/nvram/hp150/cmos"
fi
for name in 09133-89106_9134.bin 09133-89206_9134.bin; do
  cp -- "$root/originals/roms/$name" "$root/local/roms/hp150/$name"
done
export LD_LIBRARY_PATH="$root/build/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
cd -- "$root/local/hard"
exec "$binary" hp150 -drive hp9134 -hard "$root/local/disks/150loaded.chd" \
  -rompath "$root/local/roms" -video soft -window -noautoframeskip -frameskip 0 -waitvsync -nomouse -nolightgun -view "Screen 0 Standard" \
  -nvram_directory "$root/local/hard/nvram" -cfg_directory "$root/local/hard/cfg" \
  -skip_gameinfo -snapview native "$@"
