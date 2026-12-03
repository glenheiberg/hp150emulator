# Third-party notices and licence boundaries

## MAME

The build fetches MAME 0.289 separately. The full upstream source and compiled
MAME binaries are not included in this source-only release. Upstream copyright,
per-file notices, `COPYING`, and `docs/legal/` remain with that source tree.
MAME's combined build has its own GPL terms; this project's licensing decision
cannot replace them. See https://www.mamedev.org/legal.html and
https://github.com/mamedev/mame/tree/mame0289/docs/legal .

Included patches modify these upstream BSD-3-Clause-marked files:

| Upstream file | Existing upstream attribution |
| --- | --- |
| `src/devices/machine/i8291a.cpp` | Sven Schnelle |
| `src/devices/bus/ieee488/hp9133.cpp` | Sven Schnelle |
| `src/devices/machine/mm58167.cpp` | R. Belmont |

The upstream headers are retained when patches are applied. The MAME source
contains additional code/authors/licences used by the resulting emulator;
these three entries do not replace the complete upstream notices.

## Firmware and other materials

HP ROMs, DOS, disk images, commercial applications, manual scans and firmware
instruction disassemblies are excluded.

Names, checksums and archive references identify required inputs, not a grant
of redistribution rights. HP and MAME trademarks remain with their owners.

`fixtures/cmos-release-d.bin` is an explicitly reviewed 256-byte generated
configuration fixture, not an instruction ROM or software image. Its fixed
hash and provenance are documented in `fixtures/README.md`.


