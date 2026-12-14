# EmuTOS for the rosco_m68k revision 1.x

Runs EmuTOS with the EmuCON shell on a rosco_m68k r1.x: MC68010, 1MB RAM,
serial console at 9600 8N1 and SD card, both on the MC68901 MFP, and a Xosera
video card if there is one. (Revision 2
boards have a DUART instead: use the `rosco_v2` target.)

**Status:** boots to the shell and runs programs on a real r1.23 board (68010, 1MB) with the
Pi Pico SD emulator, with the console on a Xosera v0.27. Writing files has only been tested in
the simulator.

## Building

    docker build -t emutos-rosco-build rosco/docker    # once
    rosco/dk make clean                                # when changing target
    rosco/dk make rosco_r1                             # makes ROSCODE1.BIN

## Running

Put the file in the root of the SD card, either as `ROSCODE1.BIN`, so that it
boots automatically, or as `EMUTOS.BIN`, to start it from the SD card menu.
The card must be FAT16 (EmuTOS can't read FAT32), with or without a partition
table. Type `help` at the `C:\>` prompt for the commands.

## Writing programs

`rosco/examples` has a C program; `rosco/dk make -C rosco/examples` builds it.
Name programs `.TOS`, or `.TTP` if they take arguments, and run them by typing
the name without the extension. Programs use GEMDOS, BIOS and XBIOS calls (or
the C library), not the rosco firmware's TRAPs, which are gone once EmuTOS runs.

## Simulator

`make -C rosco/sim` builds `r1sim`, using the Musashi CPU core from a
rosco_m68k checkout next to this directory (or set `MUSASHI`).

    cd rosco/sim
    ./mkcard.sh build/card.img ../examples/hello.ttp
    build/r1sim ../../ROSCODE1.BIN build/card.img -e 'C:\>' -s 'ls\r' -e 'C:\>'

It stops with an error on accesses which would hang an r1, which has no bus
error timeout.

## Memory map

| Address             | Use                                         |
|---------------------|---------------------------------------------|
| `0x000000-0x009B50` | Vectors, system variables, EmuTOS data      |
| `0x009B50-0x0D4000` | Free for programs (about 809 KB)            |
| `0x0D4000-0x0DC000` | Screen memory (unused with serial console)  |
| `0x0DC000-0x100000` | EmuTOS code                                 |

## Using the Pi Pico SD emulator

- The emulator is read only, so programs run but can't save: writes fail with
  "Read-only file system" / error -13. Use a real SD card to write files.
- It answers only the commands the rosco firmware uses. `bios/sd.c` works around
  that. `r1sim -p` simulates such a card.
- Upload with `curl -F file=@NAME.BIN http://PICO/image/upload` (8.3 names).
  Emulator firmware from before 2026-12-13 corrupts files larger than one
  network packet.
- To verify an upload, press RETURN at the SD menu and use `crc NAME.BIN`: it
  prints a standard CRC-32, read back through the rosco. `boot` there restarts
  the board so that it sees new files.

## Xosera video

If a Xosera card with v0.27 gateware is fitted, EmuTOS uses it for output
(106x30 characters at 848x480), in the video mode set by the rosco firmware.
Input still comes from the serial console. Without the card, or with gateware
that has a different register layout, output goes to the serial console.

- Driver: `bios/xosera_v027.c`. Newer gateware renumbered the registers;
  `bios/xosera.c` is for that, and isn't used here.
- Define `CONF_XOSERA_SERIAL_MIRROR` to 1 to get the output on both.
- `rosco/examples/vt52test.c` exercises the console.
- `r1sim -x screen` simulates the card; `rosco/sim/showscreen.py screen [png]`
  shows the result.
