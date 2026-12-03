# HP-150 emulator: quick installation on Linux Mint 22

For a fresh **64-bit Linux Mint 22.x desktop**. Open Terminal with **Ctrl+Alt+T**
and follow the steps in order, using the same terminal throughout.

This builds our custom **MAME 0.289** emulator. Installing the distribution's
MAME package alone does not provide our HP-150 driver. For explanations and
troubleshooting, see [the full manual](emulator_readme.md).

## 1. Install dependencies

```bash
sudo apt update
sudo apt install \
  mame mame-tools git build-essential python3 pkg-config curl \
  ca-certificates unzip patch libsdl2-dev libsdl2-ttf-dev \
  libfontconfig-dev libasound2-dev mtools
```

Allow roughly 10–15 GiB free for the source/build. Compilation can take a long
time; the commands below use one build job to limit RAM consumption.

## 2. Download the project and MAME source

This repository is private. Authenticate with a GitHub account that has access
before cloning.

```bash
mkdir -p "$HOME/projects" "$HOME/src"
git clone https://github.com/glenheiberg/hp150emulator.git "$HOME/projects/hp150"
cd "$HOME/projects/hp150"
export HP150_PROJECT="$PWD"

git clone --depth 1 --branch mame0289 \
  https://github.com/mamedev/mame.git "$HOME/src/mame-hp150-0289"
export HP150_MAME_SOURCE="$HOME/src/mame-hp150-0289"
export HP150_BUILD_JOBS=1
mkdir -p build originals/roms local/disks
```

Use tag **mame0289**, not the latest MAME branch. If the project was supplied
as a folder instead, enter that folder, set `HP150_PROJECT` to its absolute
path, and continue with the MAME-source download.

## 3. Build and install the emulator and disk tools

```bash
cd "$HP150_PROJECT"
bash tools/build_mame_lab.sh "$HP150_MAME_SOURCE" \
  ARCHOPTS=-U_FORTIFY_SOURCE LDFLAGS=-Wl,--no-keep-memory
install -m 755 "$HP150_MAME_SOURCE/hp150lab" build/hp150lab

bash tools/build_floptool.sh "$HP150_MAME_SOURCE" \
  ARCHOPTS=-U_FORTIFY_SOURCE LDFLAGS=-Wl,--no-keep-memory
bash tools/build_chdman.sh "$HP150_MAME_SOURCE" \
  ARCHOPTS=-U_FORTIFY_SOURCE LDFLAGS=-Wl,--no-keep-memory

build/hp150lab -listfull hp150
```

Run the build commands sequentially and stop if one fails. The last command
should list the HP-150. Build and run as your normal user, not with `sudo`.

## 4. Add the original ROMs

ROMs and DOS disk images are **not supplied by a Git clone**. Obtain them
separately. Use the original HP-150 release-D set, not HP-150 II firmware.

Put these six unpacked files in `originals/roms/`:

```text
1818-3325_2343_u65_cn82262n.bin
1818-3324_2343_u64_cn82263n.bin
1818-3437_2419_u63_cn82280n.bin
1818-3436_2419_u62_cn82279n.bin
1818-3435_2419_u61_cn82278n.bin
1818-3328_u513_cn62544n_char.bin
```

Also add the drive ROMs for your chosen boot method:

| Boot method | Files required in `originals/roms/` |
| --- | --- |
| Floppy | `09122-15515.bin` |
| Hard disk | `09133-89106_9134.bin` and `09133-89206_9134.bin` |

The [full manual's ROM section](emulator_readme.md#6-obtain-and-verify-the-roms)
provides archival links, file sizes and drive-ROM hashes. Match filenames exactly;
extract ZIP archives rather than copying only the ZIP into the ROM directory.

Verify and prepare the six system/character ROMs:

```bash
python3 tools/prepare_roms.py \
  --source originals/roms \
  --destination local/roms/hp150
```

This checks their hashes. Keep `fixtures/cmos-release-d.bin`, supplied by the
project, in place: the launchers use it to initialize a new CMOS configuration.

## 5. Choose a boot method

You only need the media and drive ROMs for the method you choose.

### Option A: boot from floppy

Copy the **HP-150 DOS 3.20 system-master** Teledisk image to:

```text
originals/32SYSMAS.TD0
```

For example, if it is in Downloads:

```bash
cp "$HOME/Downloads/32SYSMAS.TD0" originals/32SYSMAS.TD0
bash tools/launch_hp150.sh
```

The launcher converts it once to writable `local/disks/system32.mfi` and reuses
that working disk. Do not substitute a generic IBM-PC DOS image.

### Option B: boot from hard disk

Copy the project's original HPDrive-format image to:

```text
originals/150loaded.hpi
```

For example:

```bash
cp "$HOME/Downloads/150loaded.hpi" originals/150loaded.hpi
python3 tools/prepare_hard_disk.py
bash tools/launch_hp150_hard.sh
```

The known source HPI is **9,928,704 bytes**; its SHA-256 is
`4f1524a7d725355435430bbffedc80b32056a4ab4d8acede326beeda48654879`.
The preparation script creates and verifies writable `local/disks/150loaded.chd`.
Keep the original HPI afterwards: the standard launcher still checks it.
Do not rename an HPI to CHD or convert it as a generic PC hard disk.

## 6. Start using the HP-150

Wait for POST and boot. Testing 640 KiB RAM takes time. Depending on the disk's
startup files, you will reach PAM or DOS. In PAM, select **MSDOS COMMANDS** and
press **F1** to start it.

At the HP-150's DOS prompt, try:

```text
VER
DIR
```

With the hard-disk profile, also try `CHKDSK`. Its hard disk is normally **A:**.

| Host control | Function |
| --- | --- |
| F1–F8 | HP softkeys: follow the labels on screen |
| F10 | System / User softkeys |
| F12 | HP hard reset; use only when needed |
| Backspace, arrows, Return | Normal HP keyboard functions |
| Left-click inside the screen | Touch the HP screen; release to lift |
| Scroll Lock | Toggle MAME UI keyboard mode |
| Tab, with MAME UI enabled | Open MAME settings |

Disable MAME UI mode again when typing into the guest. Left/right Alt default
to HP Extend Char keys. Linux shortcuts such as Alt+F4 may still close the window.

For smooth scrolling: **F10 → F4 → F5**. For keyclick: **F10 → F8 → F1**, use
**F2** to change **Click**, then **F1** to save. Bell/click acoustics remain
approximate; the underlying firmware controls their use.

## 7. Keep your disk changes

Finish disk activity and close MAME normally. Restart using the same launcher:

```bash
cd "$HOME/projects/hp150"
bash tools/launch_hp150_hard.sh
# Or: bash tools/launch_hp150.sh
```

Working disks and configuration persist under `local/`. Do not delete that
folder or reconvert over your working disks. Back it up with MAME closed.

To copy a Linux file into the hard disk, **close MAME first**, then:

```bash
python3 tools/hp150_disk.py mkdir /TRANSFER
printf 'Hello from Linux\r\n' > /tmp/HELLO.TXT
python3 tools/hp150_disk.py put /tmp/HELLO.TXT --to /TRANSFER
```

After restarting, enter `TYPE A:\TRANSFER\HELLO.TXT` in DOS. Each disk-tool
update makes a backup under `backups/disk-tool/`.


