---
name: avr-arduino
description: Use when Arduino code targets a classic 8-bit AVR (ATmega328P on a Uno, Nano, Pro Mini or bare chip; ATtiny85/84; ATmega32U4; ATmega2560) and a chip-specific question has come up that arduino-core's per-target rows defer, such as picking a timer and prescaler or writing TCCRn/OCRn/TIMSKn by hand, a timer already claimed by millis()/tone()/Servo/analogWrite, PROGMEM and the pgm_read_* that must match it, direct PORTx/DDRx/PINx manipulation, ATOMIC_BLOCK over a torn multi-byte read, fitting a sketch into 2 KB of SRAM, or fuses, clock source, bootloaders and burning one with ISP. Also for the bench symptoms these cause, since AVR reports none of them, so a board that reboots at random, prints garbage, freezes after minutes, or broke when one more Serial.println was added. Reach for it from arduino-code-review, arduino-memory, arduino-timing-and-scheduling, arduino-toolchain or arduino-debugging whenever their AVR row says the depth lives in a platform skill.
---

# AVR Arduino — classic 8-bit

The AVR half of `arduino-core`'s per-target rows. AVR is also the resource-class
**baseline** those skills reason from, so unlike the other platform skills this
one is purely additive: the core skills' inline AVR facts stand, and this skill
supplies the register-, address-space- and fuse-level layer underneath them.

## Scope

| Stays in the core skill | Owned there |
| --- | --- |
| Whether a defect is worth reporting, and at what severity | `arduino-code-review` |
| `millis()` rollover, blocking `loop()`, ISR hygiene *as rules* | `arduino-timing-and-scheduling` |
| Choosing a mechanism — state machine, scheduler, hardware timer | `arduino-timing-and-scheduling` |
| Buffer safety, `int` width, actuator state | `arduino-code-review` |
| The flash/RAM budget itself — free region, size report, `.map` | `arduino-memory` |
| Hardware-vs-firmware bisection, instrumenting without perturbing | `arduino-debugging` |
| `.ino` preprocessor, macros, file organisation | `arduino-sketch-structure` |
| `platformio.ini` / `arduino-cli` configuration | `arduino-toolchain` |

What this skill adds is the AVR *fact* those rules need on this silicon: which
address space a byte lives in, which timer a library already took, what the
compiler emits for a port write, and which fuse decides whether the board can
still be programmed. Register names and defaults below are ATmega328P unless a
row says otherwise; confirm against the part's datasheet and the installed core
before relying on a bit position.

**Explain the mechanism, don't just name it.** These parts are where most people
learn embedded C++, so every answer here says *what* is wrong, *why* it compiles
and runs and still fails, and *how* to fix it — `arduino-code-review`'s learning
block, whether or not a review was asked for. "Use `pgm_read_byte`" teaches
nothing; "flash and RAM are separate address spaces, so a plain `[]` on a
`PROGMEM` array reads that address in the *wrong* memory" stops it recurring.

**On AVR there is no trap.** No MMU, no fault handler, no panic, no exception —
every defect below returns a plausible wrong answer and the sketch keeps
running. Reading `PROGMEM` without `pgm_read_byte` returns whatever byte sits at
that address in SRAM. A stack that grows into the heap overwrites a global.
A 16-bit read torn by an ISR yields a value that never existed. An enabled
interrupt with no handler jumps to address 0 and the sketch simply restarts.
Nothing logs and nothing halts, so **the bench symptom is the only signal you
get** — which is why it is worth reading backwards from:

| What the board does | Usually means | Section |
| --- | --- | --- |
| Worked fine, then one more `Serial.println("…")` or a new array made it reboot, freeze or print nonsense | SRAM exhausted — every unwrapped literal is copied into RAM at startup, and the stack landed in the heap | `PROGMEM`, and `arduino-memory` for the budget |
| Prints garbage characters, or numbers that were never in the table | a `PROGMEM` array read without `pgm_read_*` | `PROGMEM` |
| Runs a few minutes, then strings truncate, the display blanks, or it locks up | heap fragmented by `String` in `loop()` | `char[]` is the AVR string type |
| Every `delay()` and timeout is off by a fixed factor of 8, 64 or 1024 | Timer0's prescaler was changed, taking `millis()` with it | Timers |
| A PWM pin, `tone()` or a servo silently stopped working after unrelated code was added | two things claimed the same timer | Timers |
| One reading in a thousand is wildly wrong; the rest are fine | a multi-byte variable shared with an ISR, read without `ATOMIC_BLOCK` | `ATOMIC_BLOCK` |
| Reboots at random with no pattern | an interrupt enabled with no `ISR()` behind it — the vector jumps to address 0 | `references/timers-and-ports.md` |
| Resets whenever a motor, relay or radio switches | brownout, not firmware | Fuses, and `arduino-debugging` Step 1 |
| Runs 16× slow, every baud rate wrong, on a fresh bare chip | `CKDIV8` still programmed — the chip is at 1 MHz | Fuses |
| `avrdude` reports signature `0x000000`, or stopped talking to the board entirely | a clock or `RSTDISBL`/`SPIEN` fuse mistake | Fuses |

A symptom in that table is a starting point, not a verdict — confirm the
mechanism in the source before reporting it.

## Which part is this — pin it before quoting any number

**The ATmega328P is this skill's default.** It is the chip in a Uno, a Nano, a
Pro Mini, and every bare-chip-on-a-breadboard build, and unqualified numbers
below are its. The other three are close relatives; the ATtiny is where the
numbers change most, and it is exactly the part people move a working Uno
sketch onto and are then surprised by.

| Part (board) | SRAM | Flash (usable) | EEPROM | Timers |
| --- | --- | --- | --- | --- |
| **ATmega328P** (Uno, Nano, Pro Mini, bare chip) | 2048 B | 32 KB (32256 B w/ Optiboot) | 1024 B | 0, 2 (8-bit) · 1 (16-bit) |
| **ATtiny85** (Digispark, bare chip) | **512 B** | 8 KB | 512 B | 0, 1 (8-bit) |
| ATtiny84 | 512 B | 8 KB | 512 B | 0 (8-bit) · 1 (16-bit) |
| ATmega32U4 (Leonardo, Micro) | 2560 B | 32 KB (28672 B) | 1024 B | 0, 1, 3 · 4 (10-bit) |
| ATmega2560 (Mega) | 8192 B | 256 KB (253952 B) | 4096 B | 0, 2 (8-bit) · 1, 3, 4, 5 (16-bit) |

**On an ATtiny, assume nothing carries over from the Uno.** A quarter of the
SRAM, so `PROGMEM` stops being an optimisation and becomes the only way the
sketch fits. **No hardware UART** — `Serial` is `SoftwareSerial`, which disables
interrupts for the whole duration of a byte and will wreck any timing the sketch
depends on. It ships at **1 MHz** — 8 MHz internal RC with `CKDIV8` programmed —
until the fuses are burned, so `F_CPU` is a question here, not a default.
Usually no bootloader at all — it is programmed over ISP from another Arduino. And
`analogReference(INTERNAL)` is 1.1 V here but selectable to 2.56 V, unlike the
328P. Say which ATtiny and at what clock before quoting a duration.

### Not this skill: modern AVR

**Modern AVR** — megaAVR 0-series (ATmega4809 on the Nano Every), tinyAVR
1/2-series (ATtiny1614 and friends on megaTinyCore), AVR-DA/DB (DxCore) — is
still 8-bit and still defines `__AVR__`, but shares almost none of the
peripherals below. Tell them apart by the register names: `TCCR1A`, `TIMSK1`,
`PORTB` and ISP programming mean **classic**; `TCA0.SINGLE.CTRLA`, `TCB0`,
`VPORTA.OUT`, `PORTA.DIRSET`, `CCP`, or UPDI programming mean **modern**. In
`platformio.ini`, `board = uno`/`nanoatmega328`/`attiny85` under `platform =
atmelavr` is classic; `nano_every`, `megatinycore` or `DxCore` is modern.

There the timers are TCA/TCB/TCD, ports have dedicated atomic `OUTSET`/`OUTCLR`
registers so the read-modify-write hazard below does not exist, and fuses are
memory-mapped and written over UPDI with no `RSTDISBL` one-way door. `PROGMEM`,
`ATOMIC_BLOCK` and the SRAM arithmetic still apply; the rest does not. If the
target is modern AVR, say so and say that these register-level facts don't
transfer — translating them produces confident, wrong advice.

## Flash is a second address space — `PROGMEM` and the read that must match it

AVR is Harvard: `LPM` reads flash, `LD` reads SRAM, and **the same numeric
address is valid in both**. A pointer carries no tag saying which one it means,
so the correctness of every `PROGMEM` access lives entirely in the read.

```cpp
const char kMsg[] PROGMEM = "sensor fault";
const uint16_t kTable[] PROGMEM = { 100, 220, 480 };

Serial.print((__FlashStringHelper *)kMsg);     // ok
uint16_t v = pgm_read_word(&kTable[i]);        // ok
uint16_t bad = kTable[i];                      // compiles; reads SRAM
```

`bad` is the byte at SRAM address `&kTable[i]` — on a 328P that is a register,
an I/O port, or an unrelated global, depending where the linker put the table.
It compiles without a warning, prints a number, and is never the number you
wanted. This is the archetypal *no trap*.

- **Every literal that is not wrapped costs its length in SRAM**, because the
  AVR linker puts `.rodata` inside the copied-to-RAM `.data` segment. `F("...")`
  covers a `Print` call site, `const ... PROGMEM` a named object, `PSTR("...")`
  a format or comparison string — `arduino-memory` owns the copy mechanism and
  the byte budget.
- **A table of pointers needs two reads.** `const char* const kNames[] PROGMEM`
  holds *pointers* in flash pointing *into* flash: first `pgm_read_word(&kNames[i])`
  to fetch the pointer, then `strcpy_P`/`snprintf_P` to fetch the characters.
  One read gets you a pointer value used as a RAM address.
- **The `_P` family is the flash-side of the string library** — `strcpy_P`,
  `strncpy_P`, `strcmp_P`, `strstr_P`, `strlen_P`, `memcpy_P`, `snprintf_P`,
  `sprintf_P`. Mixing them up is silent: `strcmp(buf, PSTR("on"))` compares
  against SRAM and effectively never matches.

`arduino-memory` decides *whether* a table needs to move to flash and what that
buys in bytes; this section decides whether the code that reads it is correct.

## Timers — three clocks, and the Arduino core already spent them

Reprogramming a timer is the most common way an AVR sketch breaks something it
never mentions. Establish ownership before writing a single `TCCRn` bit:

| Timer (328P) | Claimed by | Breaking it costs |
| --- | --- | --- |
| Timer0 (8-bit) | `millis()`, `micros()`, `delay()`, `analogWrite(5)`, `analogWrite(6)` | **the entire time base** — every deadline in the sketch, silently rescaled |
| Timer1 (16-bit) | `analogWrite(9)`, `analogWrite(10)`, `Servo` (any attached servo) | PWM on 9/10; `Servo` and a hand-written Timer1 ISR cannot coexist |
| Timer2 (8-bit) | `analogWrite(3)`, `analogWrite(11)`, `tone()` | PWM on 3/11 while a tone sounds |

`millis()` runs off the Timer0 overflow interrupt with the prescaler at 64:
16 MHz ÷ 64 ÷ 256 = 976.5625 Hz, so one overflow is 1.024 ms and the core
carries a fractional correction to keep `millis()` honest. **Changing Timer0's
prescaler rescales `millis()`, `micros()` and `delay()` by exactly that
factor** — set it to 8 and every timeout in the sketch becomes 8× short, with
no symptom other than wrong behaviour. `micros()` also inherits the prescaler
as its resolution: 4 µs on a 16 MHz part, not 1 µs.

**Prefer Timer1 or Timer2 for anything hand-written**, and on a Mega prefer
timers 3–5, which nothing in the core claims. Then pick the prescaler from the
target frequency rather than by trying values:

```
OCRnA = F_CPU / (prescaler * target_hz) - 1        // CTC mode
```

with `OCR1A` ≤ 65535 (16-bit) or ≤ 255 (8-bit). The smallest prescaler that
keeps `OCRnA` in range gives the finest resolution. Prescaler tables, waveform
mode bits, and worked CTC/fast-PWM/phase-correct configurations are in
`references/timers-and-ports.md`.

One silicon fact bites outside timer configuration too: **16-bit registers are
accessed through one shared TEMP byte.** `TCNT1`, `OCR1A` and `ICR1` all funnel
their high byte through the same hardware register, so an ISR that touches any
16-bit timer register between the two halves of a main-code access corrupts it.
Wrap 16-bit timer access in `ATOMIC_BLOCK` when both contexts touch the
peripheral.

`arduino-timing-and-scheduling` decides *whether* the job wants a hardware
timer at all, and owns how the resulting ISR must be written. This section
decides which timer and which prescaler.

## Direct port manipulation — fast, and not always atomic

`digitalWrite()` is ~50 cycles: two `PROGMEM` lookups, a check that disables
PWM if the pin was last driven by `analogWrite`, and an SREG save around the
port write. `PORTB |= _BV(PB5)` is one 2-cycle instruction — roughly 25× faster,
which is why bit-banged protocols and tight ISRs reach for it.

```cpp
DDRB  |= _BV(PB5);      // pinMode(13, OUTPUT)
PORTB |= _BV(PB5);      // digitalWrite(13, HIGH)
PORTB &= ~_BV(PB5);     // digitalWrite(13, LOW)
PINB   = _BV(PB5);      // toggle — writing 1 to PINx flips PORTx
bool s  = PIND & _BV(PD2);   // digitalRead(2)
```

Four ways this goes wrong, none of which the compiler mentions:

- **`_BV(n)` takes a bit index, never an Arduino pin number.** `PORTB |= _BV(13)`
  shifts a byte by 13. Pin 13 is `PB5`; the mapping is board-specific and lives
  in the core's `pins_arduino.h`.
- **`PINx` reads the pad, `PORTx` reads the output latch.** Sampling an input
  by reading `PORTx` returns the pull-up setting, not the signal. There is also
  a one-cycle synchroniser delay before a pin you just drove reads back — insert
  a `_NOP()` if you must read it immediately.
- **`|=` and `&=` are read-modify-write.** With a constant bit on a 328P the
  compiler collapses them to one atomic instruction, so `PORTB |= _BV(PB5)` is
  safe. With a *computed* mask it becomes load-modify-store, and an ISR landing
  in the middle loses its own write — wrap those in `ATOMIC_BLOCK`.
- **A direct port write does not release a PWM pin.** `digitalWrite()` calls
  `turnOffPWM()`; `PORTx |=` does not. A pin that saw `analogWrite()` earlier is
  still connected to its timer's compare output, so the port write changes the
  latch and nothing on the pad. Call `digitalWrite()` once, or clear the
  `COMnx` bits, before switching that pin to direct control.

Pull-ups still go through `DDRx`/`PORTx` in that order: `DDRx` bit clear plus
`PORTx` bit set is `INPUT_PULLUP`. Setting `PORTx` first on a pin about to
become an output drives it briefly through the pull-up instead of the driver.

**Reach for this where the speed is the point** — inside an ISR, in a bit-banged
protocol, or in a loop that has to toggle faster than ~200 kHz — and keep
`digitalWrite()` everywhere else. It is portable, it is readable, it releases
PWM pins for you, and 3 µs is free in a sketch that spends milliseconds in
`loop()`. Converting a whole sketch to port writes to "make it faster" trades
every one of those safeguards for time it was not short of.

## `ATOMIC_BLOCK` — what `volatile` cannot do at 8 bits

`volatile` stops the compiler caching a variable in a register. It does not
make an access atomic, and on an 8-bit core **anything wider than one byte is
several instructions**: a `uint32_t` is four loads, and an ISR landing between
them yields a mix of the old and new value — a number that was never stored.
`uint16_t`, `uint32_t`, `float`, and any struct or array all tear. A single
`uint8_t` or `bool` does not.

```cpp
#include <util/atomic.h>

volatile uint32_t pulses;              // written by ISR(INT0_vect)

uint32_t snapshot;
ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {    // saves SREG, cli, restores on exit
  snapshot = pulses;
  pulses = 0;                          // test-and-clear together
}
```

- **`ATOMIC_RESTORESTATE` is the default choice.** It saves and restores `SREG`,
  so it nests correctly and is safe inside an ISR. `ATOMIC_FORCEON` unconditionally
  runs `sei()` on exit — correct only when you know interrupts were enabled, and
  a silent bug inside any outer critical section.
- **It survives an early exit.** The macro uses a `__cleanup__` attribute, so
  `break`, `continue` and `return` out of the block still restore `SREG`. A
  hand-rolled `cli()` … `sei()` pair does not.
- **`noInterrupts()`/`interrupts()` do not nest.** They are bare `cli()`/`sei()`,
  so an inner pair re-enables interrupts in the middle of an outer critical
  section. `ATOMIC_BLOCK` exists to make that impossible; prefer it everywhere.
- **Read-modify-write needs the guard on the main side too.** `count++` in
  `loop()` against an ISR that also writes `count` is load-add-store even at
  8 bits. Guarding only the read is half a fix.
- **The guard belongs outside the ISR, not inside it.** Interrupts are already
  disabled during an `ISR()` unless it was declared `ISR_NOBLOCK`; what needs
  protecting is the `loop()`-side access.
- `NONATOMIC_BLOCK(NONATOMIC_RESTORESTATE)` is the inverse, for briefly
  re-enabling interrupts inside a long critical section.

`millis()` itself is already safe to call from `loop()` — the core reads its
32-bit counter under its own `SREG` guard. Your own counters are not.

## `char[]` is the AVR string type

2048 bytes is the whole SRAM budget, and `Serial`'s two 64-byte ring buffers
claim 128 of them before your code declares anything. Build strings in fixed
buffers you sized yourself:

```cpp
char line[48];
snprintf_P(line, sizeof line, PSTR("t=%d rh=%d"), tempC, humidity);
```

`snprintf_P` keeps the format string in flash. **`%f` is not linked in on the
Arduino AVR core** — it prints `?` — so floats go through
`dtostrf(value, width, precision, buf)`. `strlcpy`/`strlcat` are available from
avr-libc and truncate safely where `strncpy` leaves a buffer unterminated.

**`String` in `loop()` is a countdown on AVR, and this is why.** A `String` is
6 bytes of object plus a heap block with a 2-byte header, and every `+=` that
outgrows its capacity allocates a bigger block, copies, and frees the old one —
leaving a hole. avr-libc's allocator coalesces only *adjacent* free chunks and
never returns memory to the system, so those holes accumulate: after a few
minutes of churn the free list is plenty of total bytes in pieces too small to
use. That is why the sketch runs fine on the bench and dies in hour three, and
why a `freeRam()` reading that still looks healthy is not reassurance.

`__malloc_margin` (128 B) then makes the failure quiet: the allocator refuses to
grow the heap within 128 bytes of the stack pointer and returns `NULL`, which
`String` does not report — your text just comes out truncated or empty, with no
error anywhere. *No trap*, again.

Plenty of tutorials use `String` because they were written for a 32-bit board,
where it is a style preference. On 2 KB it is the sketch's remaining uptime, so
translate those examples to `char[]` rather than copying them.

The same argument covers `new`, `std::vector`, `std::function` and any library
that allocates per iteration. `arduino-memory` owns the arithmetic that turns
this into a number; `arduino-code-review` owns the severity.

## Fuses and the bootloader — the settings a re-flash cannot fix

Fuses live outside flash and survive every upload. **A programmed fuse bit reads
0 and means the feature is enabled** — the inversion is the source of most fuse
mistakes. Uno defaults are `lfuse 0xFF`, `hfuse 0xDE`, `efuse 0xFD`.

Four decide whether the board still works, and two of them are one-way doors:

| Fuse | Wrong value does |
| --- | --- |
| `CKSEL`/`SUT` (lfuse) | selects a clock source that is not on the board — the chip never starts, and ISP reports a signature of `0x000000` |
| `CKDIV8` (lfuse bit 7) | programmed ⇒ clock ÷ 8. A factory ATmega328P runs at 1 MHz, so a 16 MHz sketch runs 16× slow with every baud rate wrong, and it looks like a broken crystal |
| `RSTDISBL` (hfuse bit 7) | turns RESET into a GPIO ⇒ **ISP is gone, permanently** short of a high-voltage programmer |
| `SPIEN` (hfuse bit 5) | unprogrammed ⇒ **ISP is gone**, same terms |

`BOOTRST` + `BOOTSZ` decide whether reset enters the bootloader and how much
flash it reserves — they must match the bootloader actually burned, or the board
boots into empty flash. `EESAVE` preserves EEPROM across a chip erase.
`BODLEVEL` (efuse) sets the brownout threshold; a board that resets under motor
or radio load and reports nothing is the case `arduino-debugging`'s Step 1 sends
here, and 2.7 V is the Uno default.

**A watchdog reset can leave a classic AVR in a reset loop.** On ATmega328P the
watchdog reset does *not* clear `WDE`, so the WDT comes back enabled with its
minimum 16 ms timeout. A bootloader that does not clear `MCUSR` and call
`wdt_disable()` early — the old ATmegaBOOT loaders, and the stk500v2 loader on
some Mega boards — is re-reset before it finishes, and the board appears bricked
and un-flashable. Optiboot handles it; a sketch calling `wdt_enable()` on
anything else needs the `.init3` guard in the reference file.

`MCUSR` (`WDRF`, `BORF`, `EXTRF`, `PORF`) is the only reset-reason evidence
classic AVR offers, and the C runtime clears it before `setup()` — so "why did
it reboot" is answerable only if the sketch latched it first. That is the same
`.init3` function, and it is what `arduino-debugging` needs to distinguish a
watchdog from a brownout here.

Fuse bit maps per part, per-symptom recovery including the clock-injection
trick, `avrdude`/`arduino-cli burn-bootloader` invocations, bootloader sizes,
the watchdog guard and the ISP-upload path that reclaims the bootloader's flash
are all in `references/fuses-and-bootloaders.md`.

## Two-site checks — none of these are visible at one line

Every defect below needs **two places held at once**, which is why reading the
source top to bottom finds none of them. Run each as a search, and record its
answer even when the answer is "clean":

| Hold this | Against this | The defect it exposes |
| --- | --- | --- |
| every `PROGMEM` / `PSTR` object | every read of it | a plain `[]`, `strcmp` or `strcpy` reading SRAM at a flash address |
| every `const char* const … PROGMEM` table | the code that consumes an element | one read where two are needed — a flash pointer used as a RAM address |
| every `TCCRn`/`TIMSKn`/`OCRn`/`prescaler` write | the timer-ownership table above | `millis()` rescaled, or PWM/`tone()`/`Servo` silently dead |
| every variable written in an ISR | every read of it in `loop()` wider than one byte | a torn multi-byte read with no `ATOMIC_BLOCK` |
| every `count++`-shaped statement in `loop()` | the ISR that writes the same variable | an unguarded read-modify-write losing the ISR's update |
| every `PORTx`/`DDRx` `\|=` or `&=` with a computed (non-constant) mask | the ISRs that touch the same port | a non-atomic read-modify-write losing the ISR's write |
| every direct `PORTx` write | any `analogWrite()` earlier on that pin | the timer still owns the pad; the port write does nothing |
| every enabled interrupt bit (`TIMSKn`, `PCICR`, `EIMSK`) | the matching `ISR(..._vect)` | no handler ⇒ `__bad_interrupt` ⇒ jump to 0, read as a spontaneous reboot |
| every `noInterrupts()` | the `interrupts()` that ends it, and anything nested between | an inner pair re-enabling interrupts inside an outer critical section |
| every string literal in the source | its `F()` / `PSTR()` wrapper | its own length copied into SRAM at startup |
| every `EEPROM.read/write/put/get` address | the part's EEPROM size | an address past 1024 (328P) / 512 (ATtiny85) wrapping onto live data |
| the part in `platformio.ini` / the FQBN | every number quoted in the finding | ATtiny85 has 512 B of SRAM and no hardware UART |

**Numbers to check the moment their symbol appears:** `delayMicroseconds()`
against the 16383 ceiling · `_BV(n)`/`1 << n` against 7, and against the pin-vs-bit
confusion · `attachInterrupt()`'s first argument against `digitalPinToInterrupt(pin)`
(a 328P has exactly two external interrupts, pins 2 and 3) ·
`analogReference(INTERNAL)` against the part — **1.1 V on the 328P, 2.56 V on the
32U4** · `OCRnA` against 255 for an 8-bit timer · `analogRead()` against the
104 µs it costs at the default /128 ADC prescaler.

### The build config is an input, not background

| Key | Absent or unset means | What it breaks |
| --- | --- | --- |
| `board` / FQBN | the part is a guess | every SRAM, flash, EEPROM and timer number above |
| `board_build.f_cpu` | 16 MHz assumed | every prescaler, `OCRnA` and baud-rate calculation |

## The two reference files — grep for the trigger, don't judge it

Both files carry material that decides whether ordinary-looking code is
correct. Decide by **searching the source and build config for the symbols
below**, not by forming an impression of what the sketch is about:

| Read this | Whenever the source contains |
| --- | --- |
| `references/timers-and-ports.md` | `TCCR`, `TIMSK`, `OCR`, `TCNT`, `ICR`, `ISR(`, `_vect`, `PCICR`, `PCMSK`, `EIMSK`, `sei(`, `cli(`, `PORT`, `DDR`, `PIN[A-L]`, `_BV`, `analogWrite`, `tone(`, `Servo`, `ADCSRA`, `ADMUX` |
| `references/fuses-and-bootloaders.md` | `avrdude`, `burn-bootloader`, `upload_protocol`, `fuse`, `bootloader`, `wdt_`, `MCUSR`, `WDTCSR`, `F_CPU`, `optiboot`, `usbasp`, `isp` |

One `grep -nE 'TCCR|TIMSK|OCR[0-9]|ISR\(|_vect|PORT[A-L]|DDR[A-L]|_BV|PROGMEM|pgm_read|wdt_|MCUSR'`
over the sketch answers most rows. A hit means read the file — a single
`TCCR2B` write is the same timer-ownership problem as a whole hand-written
driver.

## Verification before calling it done

- The family is **classic** AVR, established from the board/FQBN or a
  peripheral name — not assumed from `__AVR__`, which modern AVR also defines.
- The **part** is named, and every SRAM, flash, EEPROM, timer and reference-voltage
  number quoted is that part's, not the 328P's by default.
- **Every `PROGMEM` object has been traced to its reads**, and each read uses a
  matching `pgm_read_*` / `_P` function — including the second read a pointer
  table needs.
- **Every timer touched has been checked against the ownership table**, and the
  cost of taking it (`millis()`, `analogWrite` pins, `tone()`, `Servo`) is
  stated rather than assumed absent.
- **Every row of the two-site table has been run and answered**, including the
  rows that came back clean. An unrun row is not a clean row.
- Every ISR-shared variable wider than one byte is read under `ATOMIC_BLOCK`,
  and every read-modify-write of one is guarded on the `loop()` side too.
- Every port read-modify-write has been classified as `SBI`/`CBI`-eligible or
  not, using the port's I/O address and whether the mask is constant.
- The build config table has been read, with each key either present with a
  stated value or noted as absent.
- **Every point made carries its mechanism**, not just its rule — the reader
  should be able to predict the next instance of it without this skill open.
  A bare "use `pgm_read_byte`" or "don't use `String`" has not done the job.
- Any fuse change is stated together with what it costs if wrong, and whether
  ISP still recovers it.
- Register names and bit positions were checked against the part's datasheet or
  the installed core's headers, not recalled.
