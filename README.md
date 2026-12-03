# HP-150 emulator

A source-only MAME extension for the **original 1983 Hewlett-Packard HP-150 Touchscreen PC**.
It runs the original 8088 firmware and HP-specific MS-DOS through emulated HP-IB
drive controllers. 


## A note on development

This project was entirely vibe-coded using OpenAI Codex.

The source code was generated through an iterative, human-directed development process involving technical research, analysis of original HP 150 ROMs and software, reverse engineering, debugging and extensive functional testing.

The human contribution consists of defining the objectives, providing technical and historical context, investigating hardware behaviour, validating the implementation and directing the development process.

Beyond its primary objective of preserving and emulating the HP 150, this project serves as an experiment in what modern AI-assisted software development can achieve in the highly specialised field of vintage computer emulation.

The project's success should ultimately be judged by the accuracy of its emulation and its compatibility with original HP 150 software.

## Why?

Because no HP-150 emulator has existed until now (that I could find; 03/12/2026)

## Screenshots
![Personal Application Manager](screenshots/P.A.M.png)
![Windows Loading Screen](<screenshots/Windows Loading screen.png>)

**Start here:** [Concise Mint installation](emulator_install.md).
For detailed procedures, see the [installation and operating manual](emulator_readme.md).

## Current capabilities

| Area | Implemented behavior |
| --- | --- |
| CPU/RAM | 8 MHz 8088; 640 KiB RAM (256 KiB base plus 384 KiB expansion) |
| Boot | Original firmware POST and native HP-150 DOS boot; tested with HP DOS 3.20 |
| Floppy | HP9122C controller/firmware; writable MFI working images |
| Hard disk | HP9134D variant using the HP9133 controller model; native ROMs and writable CHD |
| Text | Original character ROM, connected line drawing, attributes and blinking cursor |
| Graphics | 512 × 390 monochrome graphics, alpha/graphics mixing and a physical 4:3 screen view |
| Scrolling | Firmware-controlled smooth scrolling, including partial windows and fixed softkeys |
| Keyboard | Physical make/break reports, editing/navigation keys, modifiers and repeat |
| Touchscreen | Host left-click/drag/release mapped to the infrared touch interface |
| Serial | Two µPD7201 channels with MAME RS232 endpoints |
| Sound | Internal bell command range, immediate stop and configurable keyclick |

The firmware and drive firmware execute unmodified. The missing keyboard/touch
8041 ROM is represented by a documented high-level emulation (HLE) interface.

## Limitations

This remains an incomplete hardware emulation, not a claim of cycle-perfect
hardware equivalence or compatibility with every HP-150 application.

- Some physical keys, video-controller modes, exact MCU timings and printer
  functions are incomplete or absent.
- Keyboard repeat starts after the documented 500 ms; its recurring rate is configurable
  and defaults to an approximate 20/s.
- Bell duration and endpoint frequencies follow HP documentation; intermediate
  pitch spacing, click waveform, acoustic response and overlap policies are HLE
  approximations until controller firmware or hardware measurements are available.
- Serial electrical characteristics are not simulated. Port 1's RS422 path is
  represented logically; external clocks and host PTY workflows have limited
  verification compared with loopback tests.
- Creation of blank media is supported, but complete guest formatting/low-level
  initialization of newly created blank disks is not yet a verified end-to-end
  workflow. Use the documented converted boot media for the proven startup path.
- Calendar defaults and host presentation behavior have practical limits.


## Firmware and boot media: supplied separately

**No HP ROMs, operating-system disks, commercial applications, firmware dumps or
manual scans are distributed in this repository.** Users must obtain the required
materials separately with appropriate permission. 

The detailed manual includes exact drive-ROM hashes, known archive references,
source-image identity and preparation requirements. Merely cloning/building the
source is insufficient to boot without the separately supplied inputs.


## Source layout

- `mame/`: HP-150 driver, helper headers and four upstream device patches.
- `tools/`: build, launch, ROM validation, storage helpers and standalone tests.
- `fixtures/`: documented CMOS settings, the sole included binary fixture.
- `screenshots/`: screenshots of HP-150 applications running inside MAME.
- `emulator_install.md`: short Mint 22 installation sequence.
- `emulator_readme.md`: detailed operating manual.
- `PUBLICATION_REVIEW.md`: release selection and history-audit summary.
- `THIRD_PARTY_NOTICES.md`: upstream attribution and licence boundaries.

## Verification

The development work verified POST/DOS boot, persistent disk writes, keyboard
navigation/repeat, mouse touch, video mixing, smooth-scroll raster output and
recorded bell/keyclick output. 

## Licensing
The [MIT License](LICENSE), Copyright (c) 2026 Glen Heiberg, applies only to the original distribution-site, documentation, and project-authored files committed in this repository. It does not license downloadable ROM or disk images.

## More

The [full manual](emulator_readme.md) covers controls, additional disks, serial
endpoints, and backups.
