# HP-150 emulator: installation and operating manual

Documentation baseline: core emulator through commit `25b8d3f` (speaker support),
reviewed 3 December 2026.

This guide installs the project's native MAME emulator for the **original 1983
HP-150**, using a **64-bit Linux Mint 22.x desktop**. It covers a clean source
build, original firmware, boot media, normal operation, persistent storage,
keyboard, touch, graphics, sound, serial connections, backups and troubleshooting.

The maintained emulator was developed and exercised on Linux Mint 22.2. The
instructions below have been checked against the current scripts and pinned MAME
source; a fresh Mint installation/package-install cycle has not been performed
as part of writing this manual. Historical research notes sometimes describe
older behavior. For installation, use this file and the current launchers.

## Contents

1. [What is implemented](#1-what-is-implemented)
2. [Prepare Linux Mint and install packaged MAME](#2-prepare-linux-mint-and-install-packaged-mame)
3. [Obtain the project](#3-obtain-the-project)
4. [Required project files](#4-required-project-files)
5. [Build the custom MAME and disk tools](#5-build-the-custom-mame-and-disk-tools)
6. [Obtain and verify the ROMs](#6-obtain-and-verify-the-roms)
7. [Prepare the operating-system media](#7-prepare-the-operating-system-media)
8. [Boot from floppy](#8-boot-from-floppy)
9. [Boot from hard disk](#9-boot-from-hard-disk)
10. [Keyboard and touchscreen](#10-keyboard-and-touchscreen)
11. [Display, scrolling, speed and sound](#11-display-scrolling-speed-and-sound)
12. [Persistent disks and file transfer](#12-persistent-disks-and-file-transfer)
13. [Add and initialize disks](#13-add-and-initialize-disks)
14. [Serial ports](#14-serial-ports)

## 1. What is implemented

This is a custom MAME machine named `hp150`, built into an executable named
`hp150lab`. The original 8088 system firmware and original drive-controller
firmware execute inside MAME.

The current machine provides:

- An 8 MHz 8088 and 640 KiB RAM: 256 KiB onboard plus 384 KiB expansion.
- Original firmware POST and native HP-150 DOS boot.
- HP9122C floppy-drive emulation, with persistent MFI media.
- An HP9134D hard-disk variant derived from MAME's HP9133 controller, with
  persistent CHD storage and original HP9134 firmware.
- Original character-ROM text, line-drawing characters, inverse/half-bright
  video mixing, graphics, a firmware-controlled cursor and smooth text scrolling.
- A 4:3 physical display view, combining the text and 512 × 390 graphics planes.
- Physical keyboard make/break input, editing keys, modifiers and key repeat.
- Mouse-driven infrared-touchscreen emulation and controller POST responses.
- Two serial channels with standard MAME RS232 endpoints.
- The internal bell and keyclick command interface, connected to a MAME speaker.

Important remaining limits:

- The keyboard/touchscreen MCU ROM is missing. Its host interface uses high-level
  emulation (HLE), rather than executing the original 8041 instruction stream.
- Repeat starts after the documented 500 ms. The recurring rate defaults to an
  explicitly approximate 20/s and is configurable.
- Bell duration/endpoints follow the manual; intermediate periods, click pulse,
  acoustic timbre and some overlap policies remain HLE approximations.
- Some physical key positions, special video-controller modes and exact hardware
  timing remain incomplete. Printer functionality is not provided.
- RS422 is represented at the logical serial-data level, not electrically.


## 2. Prepare Linux Mint and install packaged MAME

### 2.1 Open a terminal

Confirm the operating system and available memory/disk space:

```bash
cat /etc/os-release
uname -m
free -h
df -h "$HOME"
```

These build instructions target x86-64 (`x86_64`). Allow several gigabytes for
source, intermediate build files and tools; 10–15 GiB free is a practical
starting allowance rather than a measured minimum. A source build can take a
long time. Use one build job on a memory-constrained host.

Mint 22 uses the Ubuntu 24.04 package base. See the
[Mint release information](https://www.linuxmint.com/rel_wilma_whatsnew.php).

### 2.2 Install the distribution's MAME packages

```bash
sudo apt update
sudo apt install mame mame-tools
apt-cache policy mame mame-tools
```

Inspect the packaged emulator, normally installed under `/usr/games`:

```bash
/usr/games/mame -help
```

**This package alone does not install our custom HP-150 driver.** The project's
supported route is to build the pinned MAME 0.289 source with our driver and
patches. The packaged emulator can coexist with that build. Normal project
launchers use `build/hp150lab`, not `/usr/games/mame`.

### 2.3 Install the source-build and operating tools

```bash
sudo apt install \
  git build-essential python3 pkg-config curl ca-certificates unzip patch \
  libsdl2-dev libsdl2-ttf-dev libfontconfig-dev libasound2-dev \
  mtools
```

The custom build disables the Qt debugger, OpenGL and several optional audio
providers, so the full upstream desktop build's Qt/PulseAudio development
packages are not required by this build profile. SDL supplies the desktop
window and audio backend. MAME's bundled third-party libraries supply other
build components.

Check the important tools:

```bash
g++ --version
make --version
python3 --version
pkg-config --modversion sdl2 SDL2_ttf fontconfig
mcopy -V
```

Python 3's standard library is sufficient for the normal launch, conversion and
hard-disk file-transfer scripts. Do not use `sudo pip install` for this setup.

Optional packages for the documented developer tests are introduced in section 16.

## 3. Obtain the project

The private source repository is `https://github.com/glenheiberg/hp150emulator`.

```bash
mkdir -p "$HOME/projects"
git clone https://github.com/glenheiberg/hp150emulator.git "$HOME/projects/hp150"
cd "$HOME/projects/hp150"
export HP150_PROJECT="$PWD"
mkdir -p build originals/roms local/disks
```

For an existing checkout, instead run:

```bash
cd /path/to/your/hp150-checkout
export HP150_PROJECT="$PWD"
mkdir -p build originals/roms local/disks
```

Keep this terminal open while following the build steps, so the task-specific
variables remain defined. Every launcher also finds its project root relative
to its own script; it does not require the original developer's home directory.

Do not run the emulator or its build as root. `sudo` is needed only for package
installation in this guide.

## 4. Required project files

### 4.1 Files supplied by the Git repository

The core source/build/runtime-support set is:

```text
emulator_readme.md
.gitignore
.gitattributes
mame/
  hp150.cpp
  hp150_alpha.h
  hp150_video.h
  hp150_scroll.h
  hp150_keyboard.h
  hp150_sound.h
  hp150_touch.h
  patches/
    hp9134-drive.patch
    i8291a-dma-input.patch
    i8291a-matched-address-bank.patch
    mm58167-counter.patch
fixtures/
  cmos-release-d.bin
  README.md
tools/
  build_mame_lab.sh
  build_floptool.sh
  build_chdman.sh
  launch_hp150.sh
  launch_hp150_hard.sh
  prepare_roms.py
  convert_floppies.py
  prepare_hard_disk.py
  hp150_disk.py
  fat_hpi.py
```

The headers are all required: `hp150.cpp` is not a standalone drop-in file.
The build script copies the driver and headers into a separate upstream source
tree and applies every patch in `mame/patches/`.

Patch purposes:

| Patch | Purpose |
| --- | --- |
| `hp9134-drive.patch` | Adds the HP9134 drive type and its ROM set |
| `i8291a-dma-input.patch` | Corrects IEEE-488 controller input/DMA handling |
| `i8291a-matched-address-bank.patch` | Corrects matched-address bank handling |
| `mm58167-counter.patch` | Corrects RTC counter behavior needed by the firmware |

`fixtures/cmos-release-d.bin` is 256 bytes of battery-backed configuration
produced by the original firmware. The launchers seed a missing configuration
from it; they do not replace an existing one. See `fixtures/README.md` for its
provenance. Keep this file with the project when moving it.

### 4.2 Files users obtain separately

Obtain:

- The six HP-150 system/character ROM images listed in section 6.
- The ROM image(s) for the selected drive profile.
- `originals/32SYSMAS.TD0` for the standard floppy launcher, and/or
  `originals/150loaded.hpi` for the standard hard-disk launcher.

### 4.3 Files generated locally

```text
build/
  hp150lab             custom emulator
  floptool             floppy image converter
  chdman               hard-disk image utility
local/
  roms/hp150/          normalized, verified runtime ROM copies
  disks/               writable MFI/CHD images
  cfg/                 floppy-profile key/UI settings
  nvram/hp150/          floppy-profile battery-backed configuration
  hard/cfg/            hard-disk-profile key/UI settings
  hard/nvram/hp150/     hard-disk-profile battery-backed configuration
backups/               disk-tool and manual backups
runs/                  optional test output
```

The build scripts do not bundle a MAME binary into Git. Rebuild it on the target
host. A normal Mint build uses system runtime libraries; the development
machine's private `build/lib/` directory is not a required Git artifact.

## 5. Build the custom MAME and disk tools

### 5.1 Fetch the supported upstream version

Use **MAME 0.289**, Git tag **`mame0289`**. Do not substitute a current moving
branch or the distro source package without separately porting/testing the patches.

```bash
mkdir -p "$HOME/src"
git clone --depth 1 --branch mame0289 \
  https://github.com/mamedev/mame.git "$HOME/src/mame-hp150-0289"
export HP150_MAME_SOURCE="$HOME/src/mame-hp150-0289"
git -C "$HP150_MAME_SOURCE" describe --tags --exact-match
```

Expected tag: `mame0289`. This directory must be a separate upstream MAME tree,
not the emulator project's checkout.

### 5.2 Build the HP-150 executable

```bash
cd "$HP150_PROJECT"
export HP150_BUILD_JOBS=1
bash tools/build_mame_lab.sh "$HP150_MAME_SOURCE" \
  ARCHOPTS=-U_FORTIFY_SOURCE LDFLAGS=-Wl,--no-keep-memory
```

The explicit fortify option follows upstream's Ubuntu build caveat. The linker
option reduces retained linker memory. The one-job setting limits concurrent
compiler memory use, including when building the disk tools below. It does not
make the emulator run single-threaded or alter emulated CPU speed.

The script adds `hp150` to MAME's machine list, installs all seven driver files,
applies the four core patches, and builds an SDL subset named `hp150lab`.
The inclusion of `hp9k_3xx.cpp` in its source list supplies the IEEE-488 device
set used by this build; it does not mean the emulated machine is an HP 9000.

On success, **install the result in the project's runtime location**:

```bash
mkdir -p build
install -m 755 "$HP150_MAME_SOURCE/hp150lab" build/hp150lab
build/hp150lab -help
build/hp150lab -listfull hp150
ldd build/hp150lab
```

`-listfull` should identify the custom HP-150 machine. `ldd` should not report
missing libraries. Do not replace `/usr/games/mame` with this executable.

### 5.3 Build matching floppy and hard-disk tools

Keep the same terminal/build variables and run these **sequentially**:

```bash
bash tools/build_floptool.sh "$HP150_MAME_SOURCE" \
  ARCHOPTS=-U_FORTIFY_SOURCE LDFLAGS=-Wl,--no-keep-memory
bash tools/build_chdman.sh "$HP150_MAME_SOURCE" \
  ARCHOPTS=-U_FORTIFY_SOURCE LDFLAGS=-Wl,--no-keep-memory
ls -lh build/hp150lab build/floptool build/chdman
```

These scripts install `build/floptool` and `build/chdman` themselves. Both use
the prepared MAME tree. The launch/conversion tools look at those exact paths,
so merely installing `mame-tools` under `/usr/bin` does not satisfy them.

Keep the source tree for later rebuilds. You do not need it to launch an already
built emulator. The scripts recognize patches already applied to the same tree;
a patch mismatch is a reason to check the source version, not to ignore errors.

Build reference: [official MAME compilation instructions](https://docs.mamedev.org/initialsetup/compilingmame.html).

## 6. Obtain and verify the ROMs

### 6.1 HP-150 release-D host ROM set

Place these unpacked files directly in `originals/roms/`. Linux filenames are
case-sensitive. Lowercase names shown here are the final names expected by MAME.

| File | Bytes | Role |
| --- | ---: | --- |
| `1818-3325_2343_u65_cn82262n.bin` | 32768 | U65 system ROM |
| `1818-3324_2343_u64_cn82263n.bin` | 32768 | U64 system ROM |
| `1818-3437_2419_u63_cn82280n.bin` | 32768 | U63 release-D ROM |
| `1818-3436_2419_u62_cn82279n.bin` | 32768 | U62 release-D ROM |
| `1818-3435_2419_u61_cn82278n.bin` | 32768 | U61 release-D ROM |
| `1818-3328_u513_cn62544n_char.bin` | 16384 | U513 character generator |

The U513 image is required for text and line graphics. A system BIOS collection
without the character ROM is incomplete for this emulator. HP-150 II ROMs are
not substitutes. The expected hashes are encoded in `tools/prepare_roms.py` and
the MAME driver. Known public archival starting points include the
[Bitsavers HP-150 collection](https://www.bitsavers.org/pdf/hp/hp150/); archive
availability may change, so verify the actual files rather than trusting names.

After copying your six source files, verify and prepare MAME's runtime directory:

```bash
python3 tools/prepare_roms.py \
  --source originals/roms \
  --destination local/roms/hp150
```

This checks SHA-256, prints one result per socket, normalizes filenames to
lowercase and refuses to replace differing runtime files. Keep only the intended
ROM revision per socket in the source directory: the script locates files by
socket substring, not by a revision-selection menu.

The default source is this checkout's `originals/roms/`. The commands and
maintained launchers pass the source explicitly for clarity.

### 6.2 HP9122C drive ROM: floppy profile

Required:

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| `09122-15515.bin` | 16384 | `643502eaedd6463dae8f22ccc43d3e5346c4acd5a4c9d599549648f9ea3cc2b6` |

The known archive is
[Bitsavers hp9122c.zip](https://www.bitsavers.org/bits/HP/HP_9000/firmware/hp9122c.zip).
Example download and extraction:

```bash
curl -L --fail \
  https://www.bitsavers.org/bits/HP/HP_9000/firmware/hp9122c.zip \
  -o originals/roms/hp9122c.zip
unzip -l originals/roms/hp9122c.zip
unzip -n originals/roms/hp9122c.zip -d originals/roms
sha256sum originals/roms/09122-15515.bin
```

If the archive uses a nested directory, move its actual ROM into the location
shown above after checking it. A ZIP file alone is not the unpacked ROM expected
by the launcher. A 403/network failure is not a valid ROM download; obtain the
archive through another browser/archival source and compare the hash.

### 6.3 HP9134D drive ROMs: hard-disk profile

Required:

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| `09133-89106_9134.bin` | 16384 | `5c1655986e0dd0223ad4bffe7076d273c24404bd0a3517a2ba9718b841bb6dbd` |
| `09133-89206_9134.bin` | 16384 | `202871e0029a9022a9d6992db62d7c7b022a113c8872be3345bcf206024b4ca2` |

The project recorded these archival locations:

```bash
curl -L --fail \
  https://bitsavers.trailing-edge.com/bits/HP/disc_firmware/09133-89106_9134.bin \
  -o originals/roms/09133-89106_9134.bin
curl -L --fail \
  https://bitsavers.trailing-edge.com/bits/HP/disc_firmware/09133-89206_9134.bin \
  -o originals/roms/09133-89206_9134.bin
sha256sum originals/roms/09133-89106_9134.bin originals/roms/09133-89206_9134.bin
```

These are **9134** ROMs despite the `09133-` part-number prefix. The companion
`09133-89110_9133.bin` and `09133-89210_9133.bin` pair is not required for the
standard `hp9134` hard-disk profile. Provenance is in
hard-sources.json (private development reference).

### 6.4 Audit a selected profile

The launchers populate `local/roms/hp150/`. To audit before launching, first copy
the selected drive ROMs there:

```bash
cp originals/roms/09122-15515.bin local/roms/hp150/
build/hp150lab hp150 -drive hp9122c -rompath "$PWD/local/roms" -verifyroms
```

For hard disk:

```bash
cp originals/roms/09133-89106_9134.bin originals/roms/09133-89206_9134.bin local/roms/hp150/
build/hp150lab hp150 -drive hp9134 -rompath "$PWD/local/roms" -verifyroms
```

Only run the audit for a profile whose ROMs you supplied. A ROM-path root contains
the `hp150/` subdirectory; do not point it at an unrelated system MAME ROM folder.

## 7. Prepare the operating-system media

### 7.1 Floppy source

The standard floppy launcher expects exactly:

```text
originals/32SYSMAS.TD0
```

This is the HP-150 DOS 3.20 system-master Teledisk image used in the verified boot
path. 

The known archive is:

[HP Museum HP150 DOS3.2 boot disk](https://www.hpmuseum.net/display_item.php?sw=73)

A generic IBM DOS floppy is not compatible. The last character in `.TD0`
is the digit zero. Other supplied archives sometimes use `.TDO`; the converter
accepts both extensions, but the standard launcher still expects the name above.

Copy your source image into place, for example:

```bash
cp "$HOME/Downloads/32SYSMAS.TD0" originals/32SYSMAS.TD0
sha256sum originals/32SYSMAS.TD0
```

The launcher creates `local/disks/system32.td0` once, converts it to
`local/disks/system32.mfi` once, then reuses the MFI. Original Teledisk media is
retained. Do not rename a TD0 to MFI: conversion changes the actual format.

### 7.2 Hard-disk source

The standard hard-disk launcher expects exactly:

```text
originals/150loaded.hpi
```
The known source is:

[HP Museum HP150 hard disk image](https://www.hpmuseum.net/display_item.php?sw=575)

Its known original size/hash are:

```text
9,928,704 bytes
SHA-256 4f1524a7d725355435430bbffedc80b32056a4ab4d8acede326beeda48654879
```

After obtaining that image:

```bash
cp "$HOME/Downloads/150loaded.hpi" originals/150loaded.hpi
sha256sum originals/150loaded.hpi
python3 tools/prepare_hard_disk.py
```

This creates `local/disks/150loaded.chd`, adding the physical drive's service
areas, copying the logical sectors unchanged, and verifying a full CHD extraction
round trip. The physical geometry is 612 cylinders, 4 heads, 32 sectors/track,
256 bytes/sector. Logical user data starts at physical byte 32768.

Do not use `chdman createhd` directly on the HPI as if it were an IBM partitioned
raw disk. Do not convert it to MFI: MFI is a floppy-track format. The verified
hard-disk preparation wrapper is essential to this drive/firmware combination.

Existing CHDs are preserved. **Keep the original HPI even after conversion**:
`prepare_hard_disk.py` reads and validates it before checking whether an existing
working CHD can be reused. Thus the current standard launcher still needs it.
The wrapper is tailored to this HP-150 FAT12/HPDrive image family, not arbitrary
files with an `.hpi` extension. A Git-only release without a separately supplied
boot image must use the floppy route or document an independently tested disk.

## 8. Boot from floppy

From the project root:

```bash
bash tools/launch_hp150.sh
```

The launcher checks/prepares ROMs, preserves existing working media and CMOS,
and starts the custom emulator in an SDL software-rendered window.

Wait for POST and disk boot. A cold POST tests all 640 KiB and takes longer than
a 256 KiB machine. The image's startup files decide
whether DOS starts PAM or goes directly to the command prompt.

The tested system reports HP-150 MS-DOS 3.20. Drive letters are determined by HP
DOS configuration; the standard two-floppy profile ordinarily uses A: and B:.

## 9. Boot from hard disk

From the project root:

```bash
bash tools/launch_hp150_hard.sh
```

This selects `-drive hp9134`, mounts the persistent CHD and uses separate
`local/hard/` key/configuration and CMOS files. The standard hard profile does
not attach a separate floppy drive. In the verified configuration the hard disk
is **A:**, not the IBM-PC convention of C:.

Try these guest commands:

```text
VER
DIR
CHKDSK
```

Run plain `CHKDSK` for inspection; `/F` requests filesystem repairs and is not
needed for the initial check. The CHD's AUTOEXEC/startup configuration determines
whether PAM starts automatically. 

To use a copied working disk, while MAME is closed:

```bash
cp --reflink=auto local/disks/150loaded.chd local/disks/second.chd
bash tools/launch_hp150_hard.sh -hard "$PWD/local/disks/second.chd"
```

The launcher still prepares/checks its default source image before forwarding
extra options. An alternate `-hard` is not a way to remove that prerequisite.

### Normal shutdown

Finish guest writes, close applications and wait for disk activity to finish.
Close MAME normally with its window close control, or switch to MAME's UI mode
with **Scroll Lock** and use its exit controls. Do not habitually kill the process
or close the Linux host while it is writing an image. Exit/flush the emulator
before copying, replacing or backing up a mounted disk.

## 10. Keyboard and touchscreen

### 10.1 Default keyboard bindings

| Host PC key | HP-150 function |
| --- | --- |
| Letters, digits, punctuation, Return, Space | Corresponding physical switches |
| Backspace, arrows, Tab | Corresponding HP keys |
| Delete / Insert | Delete Char / Insert Char |
| Home | Home |
| Page Up / Page Down | Prev / Next |
| End | Select |
| Escape | ESC / DEL |
| Left Ctrl | HP CTRL |
| Left / right Shift | Left / right Shift |
| Caps Lock | Caps |
| Left / right Alt | Left / right Extend Char |
| F1–F8 | The eight HP softkeys; read the displayed labels |
| F9 | Menu |
| F10 | System / User |
| F11 | Reset / Break |
| F12 | Ctrl+Shift+Reset shortcut: HP hard-reset NMI |
| Numeric keypad digits | Corresponding HP numeric-pad switches |

Clear Line, Clear Display, Insert Line and Delete Line are exposed but have no
initial PC binding. Additional physical positions remain unmapped. See the
complete keyboard research (private development reference) for coverage.

An HP Extend key is not inherently identical to PC Alt; applications assign its
meaning. A particular saved profile may map Left Extend Char to Right Ctrl.
That is a local user override, not the source default above.

### 10.2 MAME UI versus the emulated keyboard

For computer systems, **Scroll Lock** toggles MAME's UI keyboard mode. Enable UI
mode before using **Tab** for MAME menus; disable it again when typing into the
HP machine. In HP input mode, Tab, Escape and function keys should reach the guest.

To remap a key, use **Input Settings → Input Assignments (this system)** in MAME.
The exact menu title may vary with MAME's UI. Save separate changes for the floppy
and hard profiles if you use both, since their configuration directories differ.
Do not turn on natural-keyboard translation to replace the physical input path.

Linux desktop shortcuts can consume combinations before MAME receives them.
For example, Alt+F4 may close the window. Remap an HP Extend key to an unused host
key such as Right Ctrl if required, and resolve desktop shortcut conflicts in
Linux settings. This emulator does not globally capture or disable host shortcuts.

### 10.3 Key repeat

Hold a letter, Backspace or arrow key. Repeat begins after 500 ms of emulated
time. The original firmware can suppress repeat for keys that should not repeat.
In MAME Machine Configuration, **Keyboard repeat interval (HLE approximation)**
selects 10/s, 20/s (default), approximately 30/s, or Disabled.

The rate is based on emulated time, not the Linux keyboard-repeat setting. A
machine running below real time will also repeat more slowly in wall time.

### 10.4 Mouse touch

Left-click **inside the emulated screen** to touch. Hold/drag to move the finger;
release to lift it. Touch coordinates are interpreted through the displayed
screen view, including after resizing. PAM and touch softkeys have been tested.

The launchers intentionally use `-nomouse -nolightgun`: the touch implementation
uses MAME layout pointer callbacks, not relative mouse axes. Do not remove those
options merely because the emulated touchscreen uses the host pointer.

## 11. Display, scrolling, speed and sound

### 11.1 Display geometry

The emulator renders the original character ROM and graphics memory with a
physical 4:3 CRT view. Its internal text/graphics sampling resolutions differ;
a wide raw bitmap does not imply a physically widescreen CRT. Use the default
Standard view rather than forcing square pixels on the composite framebuffer.
The hard-disk launcher explicitly chooses **Screen 0 Standard**.

The normal software-rendered display is green. This is part of the driver;
external CRT shaders, glow effects or replacement fonts are unnecessary.

### 11.2 Smooth scrolling

From COMMAND.COM, press **F10** to display system softkeys, then **F4** (modes),
then **F5** (SMOOTH SCROLL). The star in its label indicates the selected mode.
The ROM advances scrolling in two-scanline steps and keeps the softkey strip fixed.

Both launchers use:

```text
-noautoframeskip -frameskip 0 -waitvsync
```

This preserves every generated scroll step and requests synchronized SDL
presentation. Host display/compositor behavior still affects observed smoothness.
The cursor and scroll timing remain controlled by the original firmware.

### 11.3 Speed options

The normal target is real-time emulation. To make the intended speed explicit:

```bash
bash tools/launch_hp150_hard.sh -speed 1
```

For an accelerated session, where the host has enough performance:

```bash
bash tools/launch_hp150_hard.sh -nowaitvsync -nothrottle
```

Acceleration also speeds up firmware blink/repeat/sound timing relative to wall
time. It is not the preferred setting for evaluating original sound or scrolling.
If a slow host needs frame skipping, it can be overridden explicitly:

```bash
bash tools/launch_hp150_hard.sh -nowaitvsync -autoframeskip
```

That trades display smoothness for performance. 

### 11.4 Speaker and keyclick

The internal speaker supports POST, DOS BEL, sixteen bell commands, immediate
stop and keyclick. Sound runs through MAME's normal audio output/mixer.

To change keyclick in the original firmware UI:

1. Press **F10**, then **F8** (config keys).
2. Press **F1** (global config).
3. The first field is **Click**; **F2** (Next Choice) toggles On/Off.
4. Press **F1** (Save Config) to apply/save and return.

The Bell command remains available when keyclick is off. Global MAME volume can
be changed through its UI. For an explicitly silent session:

```bash
bash tools/launch_hp150_hard.sh -sound none
```

To choose the SDL backend explicitly:

```bash
bash tools/launch_hp150_hard.sh -sound sdl
```

Original speaker acoustics are not claimed to be exact. 

## 12. Persistent disks and file transfer

### 12.1 Why MFI/CHD matter

The pinned MAME TD0 handler can load Teledisk media but cannot save changes back
in that format. A file may appear in DIR and TYPE during a session yet disappear
on restart if the disk is still mounted as TD0. The maintained floppy launcher
uses writable **MFI** precisely to avoid this problem.

The native hard disk uses writable **CHD**. Neither working image is recreated
on every launch. Originals remain unchanged. CMOS and key/UI settings also persist
under `local/`; they are independent of the DOS files on the disk.

Test persistence from DOS with a new filename:

```text
ECHO TEST > PERSIST.TXT
TYPE PERSIST.TXT
DIR PERSIST.TXT
```

Exit MAME normally, restart the same profile/image and run `TYPE PERSIST.TXT`
again. Use a different filename if that file already exists.

### 12.2 Convert another Teledisk image

```bash
python3 tools/convert_floppies.py originals/EXAMPLE.TD0 --output-dir local/disks
```

This creates `local/disks/example.mfi` if it does not already exist. The output
name is the lowercase source stem plus `.mfi`. The underlying 0.289 command is:

```bash
build/floptool flopconvert td0 mfi originals/EXAMPLE.TD0 local/disks/example.mfi
```

Use the wrapper for normal work: it identifies the output and refuses to replace
an existing working image. Do not rely on older examples calling this command
`floptool convert`.

### 12.3 Copy Linux files into the hard disk

**Close MAME first.** The file-transfer utility edits the project's HP9134D CHD
layout. It is not a general PC hard-disk tool or a mounted-network share.

```bash
python3 tools/hp150_disk.py ls /
python3 tools/hp150_disk.py mkdir /TRANSFER
printf 'Hello from Linux\r\n' > /tmp/HELLO.TXT
python3 tools/hp150_disk.py put /tmp/HELLO.TXT --to /TRANSFER
python3 tools/hp150_disk.py ls /TRANSFER
```

After booting the hard profile, enter in DOS:

```text
TYPE A:\TRANSFER\HELLO.TXT
```

Additional examples:

```bash
python3 tools/hp150_disk.py put "$HOME/Downloads/ONE.TXT" "$HOME/Downloads/TWO.BMP" --to /TRANSFER
python3 tools/hp150_disk.py put /tmp/HELLO.TXT --to /TRANSFER --replace
python3 tools/hp150_disk.py --image local/disks/second.chd ls /
```

Host paths can contain spaces when quoted. Guest filenames must fit DOS 8.3
naming. Destination paths use `/` and omit `A:`. Use `--replace` deliberately.

Each update saves a complete dated CHD backup in `backups/disk-tool/`, stages the
change, verifies contents/FAT integrity and checks CHD extraction before replacing
the working file. The utility also checks for an open image, but closing MAME is
still the required operating procedure. No `mount`, root filesystem driver or
`sudo` is needed. The current utility does not provide an export/get command.

## 13. Add and initialize disks

### 13.1 Attach another formatted floppy

With the standard system disk in the first HP9122C drive:

```bash
bash tools/launch_hp150.sh -flop2 "$PWD/local/disks/example.mfi"
```

In the usual configuration it becomes B:. Confirm the guest configuration before
formatting or writing. In MAME's File Manager you can eject/change floppy media;
wait for guest disk operations to finish first.

The hard-disk profile selects a single HP9134 drive device. It does not acquire
an independent HP9122C merely by appending `-flop2` to its launcher. Use the floppy
profile for the two-floppy examples in this section.

### 13.2 Create an unformatted floppy

```bash
mkdir -p local/disks
python3 tools/hp150_disk.py new-floppy local/disks/blank.mfi
build/floptool identify local/disks/blank.mfi
bash tools/launch_hp150.sh -flop2 "$PWD/local/disks/blank.mfi"
```

The helper creates an 80-cylinder, double-sided, unformatted 3.5-inch DD MFI and
refuses to overwrite an existing file. In HP DOS run:

```text
FORMAT
```

Use HP's interactive drive list to select the **second floppy**, then select
**Start Format**. **Start Clear** is for an already formatted filesystem. For
a data disk leave **Copy System** disabled. Formatting erases the selected disk;
confirm the drive before starting. Afterwards test `DIR B:` and a small write.

Blank MFI creation/identification is verified. 

### 13.3 Additional hard disks

The immediately usable route is to copy an initialized CHD while MAME is closed
and select the copy, as shown in section 9.

A raw blank mechanism can also be created:

```bash
python3 tools/hp150_disk.py new-hard local/disks/blank-hard.chd
```

This creates a zero-filled HP9134D geometry, **not a bootable DOS disk**. It still
needs low-level initialization, HP service tables and DOS formatting. A complete
guest-only initialization procedure for such a blank hard disk is not yet
verified. Do not substitute it for `prepare_hard_disk.py` in the working boot path.

## 14. Serial ports

Port 1 and Port 2 use a shared µPD7201 controller and appear as MAME slots
`serial1` and `serial2`. They are disconnected by default.

Attach an emulated terminal to Port 1:

```bash
bash tools/launch_hp150_hard.sh -serial1 terminal
```

Attach loopbacks:

```bash
bash tools/launch_hp150_hard.sh -serial1 loopback -serial2 loopback
```

A host pseudo-terminal connection can be requested with:

```bash
bash tools/launch_hp150_hard.sh -serial1 null_modem -bitb /dev/pty
```

Inspect MAME's terminal output for the allocated PTY. Endpoint baud/framing
settings are in MAME Machine Configuration; match them to the HP settings.
Null-modem defaults are normally 9600 baud, 8 bits, no parity, one stop bit.
With two null-modem endpoints the image options are `-bitb1` and `-bitb2`.

Loopback and emulated null-modem transfers are tested. The Linux `/dev/pty`
attachment workflow and externally supplied serial clocks remain unverified.
HP DOS's mapping of physical ports to COM names is configured by HP utilities.
Port 1's RS422 transmit/receive path is logically
shared with RS232; differential signalling/noise is not simulated.

