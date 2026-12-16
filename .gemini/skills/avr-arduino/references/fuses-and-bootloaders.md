# Fuses, bootloaders and the watchdog — classic AVR

The settings that live outside flash and survive every upload. ATmega328P
unless a row says otherwise; **read the part's own fuse map before writing
anything**, because bit positions differ across the family and a wrong write
can be unrecoverable over ISP.

## Reading before writing — always

```bash
avrdude -c usbasp -p m328p -U lfuse:r:-:h -U hfuse:r:-:h -U efuse:r:-:h
```

Record the three values, change one bit, write back the whole byte. Fuse writes
are byte-wide: there is no read-modify-write in the programmer, so an omitted
byte is not "left alone" if you pass it a value.

What Arduino believes the values should be, for any board:

```bash
grep -E '^uno\.bootloader' \
  "$(arduino-cli config get directories.data)"/packages/arduino/hardware/avr/*/boards.txt
```

## Polarity — the source of most fuse mistakes

**A programmed bit reads 0 and means the feature is on.** `SPIEN = 0` means ISP
is *enabled*. `RSTDISBL = 1` means reset is *not* disabled. Reading a fuse byte
as if 1 meant "on" inverts every conclusion.

## `lfuse` — clock source

| Bit | Name | Meaning |
| --- | --- | --- |
| 7 | `CKDIV8` | programmed ⇒ system clock ÷ 8 |
| 6 | `CKOUT` | programmed ⇒ clock output on PB0 |
| 5:4 | `SUT1:0` | startup time |
| 3:0 | `CKSEL3:0` | clock source |

| `CKSEL` | Source |
| --- | --- |
| `0000` | external clock on XTAL1 |
| `0010` | internal 8 MHz RC (factory default) |
| `0011` | internal 128 kHz |
| `01xx` | low-frequency crystal (32.768 kHz) |
| `1xxx` | low-power crystal / resonator, ≥ 0.4 MHz |

- **Uno / Nano: `0xFF`** — 16 MHz crystal, slow rising power, `CKDIV8` off.
- **Factory ATmega328P: `0x62`** — internal 8 MHz with `CKDIV8` programmed, so
  the part runs at **1 MHz**. A sketch built for `F_CPU = 16000000` on that chip
  runs 16× slow and every baud rate is 16× off. It looks like a broken crystal.
- **`F_CPU` must match the fuses.** Nothing checks this. `board_build.f_cpu =
  8000000L` in `platformio.ini`, or a core variant with the right value.
- **The internal RC is specified to ±10 %** and asynchronous UART framing
  tolerates roughly ±2 % total, so a bare ATmega or ATtiny on internal clock
  gives `Serial` errors that look like wiring — worst at 115200, often fine at
  9600. Drop the baud rate, or fit a crystal.

## `hfuse` — programming interfaces and the boot section

| Bit | Name | Programmed (0) means |
| --- | --- | --- |
| 7 | `RSTDISBL` | RESET becomes a GPIO — **ISP is gone** |
| 6 | `DWEN` | debugWIRE enabled on RESET — **ISP stops working** until the debugger disables it |
| 5 | `SPIEN` | ISP enabled (this is the *normal* state) |
| 4 | `WDTON` | watchdog always on, cannot be disabled in software |
| 3 | `EESAVE` | EEPROM preserved across a chip erase |
| 2:1 | `BOOTSZ1:0` | boot section size |
| 0 | `BOOTRST` | reset vector points at the boot section |

| `BOOTSZ` | Boot section |
| --- | --- |
| `11` | 256 words — 512 B (Optiboot) |
| `10` | 512 words — 1024 B |
| `01` | 1024 words — 2048 B (ATmegaBOOT) |
| `00` | 2048 words — 4096 B |

Uno `0xDE`: reset works, debugWIRE off, ISP on, watchdog software-controlled,
EEPROM erased with the chip, 512 B boot section, reset into the bootloader.

**`BOOTRST` and `BOOTSZ` must match the bootloader actually burned.** `BOOTRST`
programmed with no bootloader present boots into erased flash and does nothing;
a `BOOTSZ` smaller than the bootloader truncates it.

## `efuse` — brownout

Bits 2:0, `BODLEVEL`: `111` disabled · `110` 1.8 V · `101` 2.7 V · `100` 4.3 V.
Uno ships `0xFD` (2.7 V); some tools report `0x05` because the unused high bits
read back as 0.

A board that resets when a motor, relay or radio switches — and reports nothing
— is a brownout. That is where `arduino-debugging`'s Step 1 lands, and classic
AVR has no `ESP_RST_BROWNOUT` equivalent: the only evidence is `BORF` in
`MCUSR`, and only if something latched it (see below). Disabling BOD to stop
the resets converts a clean reset into silent EEPROM and SRAM corruption; fix
the supply.

## Recovering a board

| Symptom | Cause | Fix |
| --- | --- | --- |
| ISP reports `device signature = 0x000000` after a fuse write | `CKSEL` names a clock that is not on the board | inject a clock into XTAL1 — a second Arduino running `tone(9, 1000000)` or an 8 MHz square wave — then reprogram over ISP |
| ISP stopped working right after enabling a debugger | `DWEN` programmed | disable debugWIRE from the debug session (`avr-gdb` / Atmel-ICE), which restores ISP |
| ISP stopped working, RESET is now an output pin | `RSTDISBL` programmed | **not recoverable with ordinary tools** — needs a high-voltage programmer. In practice: fit a new chip |
| ISP stopped working, nothing else changed | `SPIEN` unprogrammed | same |

`RSTDISBL` on an ATtiny is the tempting one — it buys back PB5 as GPIO on a
part with six pins — and it ends ISP programming permanently. Decide before,
not after.

## Burning a bootloader and uploading over ISP

```bash
# arduino-cli — fuses and bootloader together, values taken from boards.txt
arduino-cli burn-bootloader --fqbn arduino:avr:uno --programmer usbasp

# upload the sketch over the programmer instead of the bootloader
arduino-cli upload --fqbn arduino:avr:uno --programmer usbasp <sketch>
```

```ini
; platformio.ini
[env:uno_isp]
platform         = atmelavr
board            = uno
framework        = arduino
upload_protocol  = usbasp
upload_flags     = -Pusb
board_fuses.lfuse = 0xFF
board_fuses.hfuse = 0xDE
board_fuses.efuse = 0xFD
```

`pio run -t fuses` writes the fuses; `pio run -t bootloader` writes fuses and
bootloader. Common `upload_protocol` values: `usbasp`, `stk500v1` (an Arduino
running ArduinoISP — add `upload_speed = 19200`), `avrisp2`, `usbtiny`,
`atmelice_isp`.

**Uploading over ISP erases the bootloader** and hands back its flash — 512 B on
an Uno, 4096 B on a Leonardo, 8192 B on a Mega. The board then has no
auto-reset upload path; keep the programmer attached.

| Board | Bootloader | Flash it takes |
| --- | --- | --- |
| Uno, recent Nano | Optiboot | 512 B |
| Duemilanove, old Nano | ATmegaBOOT | 2048 B |
| Leonardo, Micro (32U4) | Caterina | 4096 B |
| Mega 2560 | stk500v2 | 8192 B |

**Auto-reset** is DTR through a 100 nF capacitor to RESET. A bare ATmega on a
breadboard, or a clone missing the cap, needs a manual reset timed to the
upload. On the 32U4 boards there is no such circuit: opening the port at
**1200 baud and dropping DTR** is what jumps to the bootloader, which is why a
host tool that probes serial ports can reset a Leonardo.

## The watchdog, and the reset loop it causes

`<avr/wdt.h>`: `wdt_enable(WDTO_2S)`, `wdt_reset()`, `wdt_disable()`. Timeouts
run `WDTO_15MS` … `WDTO_8S`. Changing `WDE` or the prescaler needs a timed
sequence — write `WDCE|WDE` and then the new value within four cycles — which
is exactly what those macros do. Hand-written `WDTCSR` writes that skip it are
ignored.

**On classic AVR a watchdog reset does not clear `WDE`.** The chip comes back
with the watchdog still enabled at its *minimum* timeout, so anything slow at
startup gets reset again. Optiboot clears `MCUSR` and calls `wdt_disable()`;
the older ATmegaBOOT loaders and the Mega's stk500v2 do not — and a board with
one of those, running a sketch that calls `wdt_enable()`, ends up in a reset
loop that also refuses to accept a new upload. It reads as a bricked board.

Clear it before `main()` runs, and keep the reason:

```cpp
#include <avr/wdt.h>

uint8_t mcusr_mirror __attribute__((section(".noinit")));

void disableWdtEarly() __attribute__((naked, used, section(".init3")));
void disableWdtEarly() {
  mcusr_mirror = MCUSR;   // WDRF | BORF | EXTRF | PORF
  MCUSR = 0;
  wdt_disable();
}
```

`.init3` runs before `.data` is copied and before `__do_clear_bss`, which is why
the mirror must be in `.noinit` — a normal global would be zeroed after the
handler stored it.

`MCUSR` is the only reset-reason evidence classic AVR offers: `WDRF` watchdog,
`BORF` brownout, `EXTRF` external reset pin, `PORF` power-on. Without the mirror
above it is cleared by the runtime and the reason is gone by the time `setup()`
could print it.

## Modern AVR — none of the above applies

On megaAVR 0-series, tinyAVR 1/2-series and AVR-Dx, fuses are memory-mapped
(`FUSE.SYSCFG0`, `FUSE.OSCCFG`, `FUSE.BODCFG`) and written over **UPDI**, which
shares the reset pad — so there is no `RSTDISBL` one-way door and no ISP to
lose. `SYSCFG0`'s `RSTPINCFG` chooses between UPDI, reset and GPIO on that pad,
and a wrong value there is the equivalent trap, recoverable only with a
12 V UPDI pulse. Clock selection is `OSCCFG` plus the runtime `CLKCTRL`
registers rather than `CKSEL`/`CKDIV8`. Bootloaders are Optiboot_x / Optiboot_dx
where they exist at all. Use the core's own documentation (MegaCoreX,
megaTinyCore, DxCore) — nothing in this file transfers.
