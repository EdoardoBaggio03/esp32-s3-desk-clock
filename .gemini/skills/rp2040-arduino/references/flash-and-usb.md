# Flash layout, filesystems and the USB stack

Read when the sketch persists anything, or when `Serial`, uploading or the
board's USB identity is part of the question. Verified against arduino-pico
5.6.1 and PlatformIO's `platform-raspberrypi` builder.

## Where a byte lands

Flash is carved from the top down, and the sketch gets what is left:

```
0x10000000  ┌──────────────┐
            │   sketch     │  maximum_sketch_size = flash - fs - 4096
            ├──────────────┤  _FS_start
            │  LittleFS    │  board_build.filesystem_size
            ├──────────────┤  _FS_end / _EEPROM_start
            │ EEPROM 4 KB  │  always reserved, whether used or not
  top       └──────────────┘
```

- **`board_build.filesystem_size` defaults to `0MB`.** A PlatformIO project that
  calls `LittleFS.begin()` without setting it gets `false` back from a config
  that looks complete. In the Arduino IDE the equivalent is Tools → Flash Size,
  whose default is also "no FS".
- **Changing the filesystem size moves `_FS_start`**, so an existing filesystem
  is not where the new build looks for it. Treat a size change as a reformat.
- The 4 KB EEPROM sector is reserved unconditionally — it is not free flash even
  in a sketch that never includes `EEPROM.h`.

Build and upload a filesystem image from `data/` with `pio run -t buildfs` and
`pio run -t uploadfs` (the bundled `mklittlefs` builds it). A plain sketch
upload leaves the filesystem alone unless the layout moved.

## EEPROM emulation — one sector, no wear levelling

```cpp
EEPROM.begin(512);        // RAM shadow, 1..4096 bytes
EEPROM.put(0, settings);
EEPROM.commit();          // erase + program the whole 4 KB sector
```

- Reads and writes hit a **RAM shadow**; nothing touches flash until `commit()`.
- **`EEPROM.write()` already compares before dirtying.** Unlike AVR, there is no
  `update()`-versus-`write()` distinction to make here: writing an unchanged
  byte does not mark the shadow dirty, and `commit()` on a clean shadow returns
  immediately. The defect on this chip is not `write()` versus `update()`, it is
  **calling `commit()` per byte instead of per batch**.
- Every real commit erases and reprograms the same 4 KB sector — the endurance
  budget (order 100k erases, per the flash part, not the MCU) is spent on one
  sector with no wear levelling. A commit in `loop()` is a countdown.
- `commit()` freezes core 1 and disables interrupts for the erase — see the XIP
  section of `SKILL.md`.

## LittleFS

`LittleFS` is wear-levelled across its whole region, so it is the right home for
anything written repeatedly; the emulated EEPROM is for a handful of settings.
The Arduino-facing API is the standard `FS` one (`open`, `mkdir`, `remove`,
`LittleFS.info(fs_info)`); the block size is 4096.

Constraints that come from the chip rather than the library:

- **Never write from an ISR or a timer callback** — the write path disables
  interrupts and idles the other core, and it is not reentrant.
- **Never write from both cores.** Pick an owner, and have the other core send
  it work through `rp2040.fifo`.
- A write is tens to hundreds of milliseconds of frozen core 1. If a watchdog is
  armed with a short timeout, the write can outlive it and reboot the board
  mid-commit.

`FatFS`/`SDFS` (SD cards) and `FatFSUSB` (exposing internal flash as a USB mass
storage device) exist in the core's library set when the filesystem needs to be
readable off-board.

## OTA

`PicoOTA` writes a new image into the OTA region and reboots into it; on Pico W,
`ArduinoOTA` drives it over WiFi. The OTA region has to be reserved in the build
alongside the filesystem, so it competes with the same flash the sketch and
LittleFS want. Enabling it after the fact shrinks `maximum_sketch_size`.

## USB stacks

| Stack | Selected by | Use when |
| --- | --- | --- |
| Pico SDK CDC (default) | nothing to set | plain `Serial` and upload-reset |
| Adafruit TinyUSB | `-DUSE_TINYUSB` (IDE: Tools → USB Stack) | HID, MIDI, MSC, composite devices |
| None | `-DNO_USB` | the pins/power matter more than the port |

- Under Adafruit TinyUSB the core calls `yield()` once per `loop()` to service
  the USB task, so a `loop()` that blocks stalls enumeration and CDC output.
  This raises the cost of a blocking `loop()` from "sluggish" to "the port
  disappears".
- With `-DNO_USB` there is no 1200-baud reset path, so uploading means holding
  BOOTSEL. Say so when recommending it.
- The Pico W's WiFi (CYW43) shares nothing with USB, but its driver runs on
  core 0 by default — a `loop1()` doing heavy work does not help it.

## Upload and debug paths

| Path | How | Notes |
| --- | --- | --- |
| UF2 | hold BOOTSEL, drag the `.uf2` to the mass-storage volume | always works, needs a hand on the board |
| `picotool` | host toggles 1200 baud + DTR, board reboots to BOOTSEL | the default; fails if `NO_USB`, if the sketch never lets USB enumerate, or if `loop()` blocks the TinyUSB task |
| SWD | `debug_tool = cmsis-dap` (Picoprobe v2), `picoprobe`, `raspberrypi-swd`, `jlink` | the only path that survives a wedged sketch, and the one `arduino-debugging`'s GDB section assumes |

A sketch that crashes or blocks before USB enumerates cannot be re-flashed over
USB — the recovery is BOOTSEL or SWD, not another upload attempt. When a board
"stopped accepting uploads" after a specific change, that change is the
suspect.

Because the CDC port is provided by the sketch, **it disappears on every reset
and reappears as the board re-enumerates**. `pio device monitor` drops each
time; a hardware UART on `Serial1` does not, which makes it the better probe
when the bug is in early startup.
