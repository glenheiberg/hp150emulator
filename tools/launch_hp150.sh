#!/usr/bin/env bash
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
binary=${HP150_MAME:-$root/build/hp150lab}
if [[ ! -x "$binary" ]]; then
  echo "Build hp150lab first; see research/mame-bring-up.md" >&2
  exit 1
fi
# MAME resolves loose ROMs inside a machine-named directory.
python3 "$root/tools/prepare_roms.py" --source "$root/originals/roms" \
  --destination "$root/local/roms/hp150" >/dev/null
cp -- "$root/originals/roms/09122-15515.bin" "$root/local/roms/hp150/09122-15515.bin"
mkdir -p -- "$root/local/disks" "$root/local/nvram" "$root/local/cfg"
if [[ ! -e "$root/local/disks/system32.td0" ]]; then
  cp -- "$root/originals/32SYSMAS.TD0" "$root/local/disks/system32.td0"
fi
if [[ ! -e "$root/local/nvram/hp150/cmos" ]]; then
  mkdir -p -- "$root/local/nvram/hp150"
  cp -- "$root/fixtures/cmos-release-d.bin" "$root/local/nvram/hp150/cmos"
fi
# Convert once; an existing MFI is a working disk and must never be replaced.
if [[ ! -e "$root/local/disks/system32.mfi" ]]; then
  python3 "$root/tools/convert_floppies.py" "$root/local/disks/system32.td0" \
    --output-dir "$root/local/disks"
fi

export LD_LIBRARY_PATH="$root/build/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
cd -- "$root/local"
exec "$binary" hp150 -rompath "$root/local/roms" \
  -flop1 "$root/local/disks/system32.mfi" -video soft -window -noautoframeskip -frameskip 0 -waitvsync -nomouse -nolightgun \
  -nvram_directory "$root/local/nvram" -cfg_directory "$root/local/cfg" \
  -skip_gameinfo -snapview native "$@"
