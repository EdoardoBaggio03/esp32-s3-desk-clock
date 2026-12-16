---
name: arduino-debugging
description: Use when a sketch misbehaves on real hardware and the fix isn't obvious from reading the code — deciding whether it's a hardware or firmware problem, adding Serial instrumentation without perturbing the timing being measured, decoding an ESP32 crash backtrace or reset reason, reading pio device monitor filter output, or attaching GDB over a Picoprobe/JTAG. Not for logic bugs reproducible off-hardware (superpowers:systematic-debugging) or Arduino-specific code defects known without running anything (arduino-code-review).
---

# Arduino Debugging

Generic debugging assumes you can reproduce the bug anywhere and that
observing it doesn't change it. Neither holds on real hardware: a crash can
be a wiring fault as easily as a firmware bug, and the most natural way to
observe timing — `Serial.print` — is itself blocking and can hide or create
the exact bug you're chasing.

## Board first — read this before applying any check below

Severity, thresholds and several mechanisms in this skill change with the
target. **Detect the board, then load its platform skill, before judging
anything.**

| Target | Platform skill | What it adds |
| --- | --- | --- |
| AVR, classic 8-bit — ATmega328P (Uno, Nano, Pro Mini, bare chip), ATtiny85/84, ATmega32U4, ATmega2560 | `avr-arduino` | which timer a library already claimed, `PROGMEM` read correctness, port-write atomicity, fuses and bootloaders |
| ESP32 (and S2/S3/C3/C6 variants) | `esp32-arduino` | FreeRTOS tasks and core pinning, `IRAM_ATTR`, radio coexistence, NVS/partitions, deep sleep |
| RP2040 / RP2350 (Pico, Pico W, Pico 2, earlephilhower core) | `rp2040-arduino` | the second core, PIO state-machine claims, flash writes freezing both cores, native-USB `Serial` |

All three ship in the **`arduino-platform`** plugin — install it alongside this
one. Load the matching skill's `SKILL.md` **plus the reference files its
pointers name**.

**Detect from**, in order: `platformio.ini` (`board` / `platform` /
`board_build.core`) · source guards (`#if defined(ESP32)`,
`defined(ARDUINO_ARCH_RP2040)`, `defined(__AVR__)`) · chip-only includes and
APIs (`<Preferences.h>`, `<esp_sleep.h>`, `xTaskCreatePinnedToCore`,
`ledcAttach`, `ps_malloc` ⇒ ESP32; `<pico/stdlib.h>`, `<hardware/pio.h>`,
`setup1()`, an `rp2040.` call ⇒ RP2040) · otherwise ask.

A platform skill carries defects this skill cannot see — they map to no row
here and no compiler warns about them. Loading it is part of the work; if the
`arduino-platform` plugin is not installed, say so in the output rather than
silently skipping that whole defect class.

**`avr-arduino` is additive, not a replacement** — the AVR facts stated inline
below stay this skill's severity baseline, and it covers *classic* AVR only
(megaAVR/tinyAVR/AVR-Dx also define `__AVR__` and share almost none of it).

## Scope

| Out of scope | Why | Goes to |
| --- | --- | --- |
| Logic bugs reproducible without hardware | Generic debugging applies fine there | `superpowers:systematic-debugging` |
| Defects visible from reading the code alone (rollover, ISR hygiene, blocking) | Already a static-analysis-shaped problem | `arduino-code-review` |
| Chip-specific fault/reset register decoding beyond the reset-reason/backtrace level — `MCUSR` latching, brownout fuses | Needs per-chip depth | `avr-arduino` (use it on AVR) / `esp32-arduino` (use it on ESP32) / `rp2040-arduino` (use it on RP2040/RP2350) |
| `platformio.ini` monitor/upload configuration itself | Setting it up vs. reading its output | `arduino-toolchain` |

## Step 1 — Bisect hardware versus firmware first

Before touching code, decide which side of the board the bug is on:

- Does it reproduce on a second, known-good board with the same firmware?
  If not, suspect wiring, power, or the specific unit.
- Does it reproduce with a minimal sketch touching only the suspect
  peripheral (one sensor, one pin), stripped of the rest of the
  application? If the minimal sketch is clean, the bug is in an
  interaction, not the peripheral itself.
- Is the symptom correlated with load (motors, radios, relays switching)
  rather than with any particular code path? That's a power/brownout
  signature, not a logic bug — check supply rail voltage under load before
  reading further code.

**Done when** the bug is placed on one side of this line, or both minimal
reproductions have been tried and still implicate firmware.

Firmware confirmed, and the symptom only appears after sustained uptime,
deep recursion, or heavy allocation rather than on a specific input or
code path: that shape is very often a stack/heap collision, not a logic
bug — go to `arduino-memory` before reaching for a debugger in Step 4.

## Step 2 — Instrument without perturbing what you're measuring

`Serial.print()` blocks until the UART buffer accepts the bytes (or forever,
on boards where `Serial` waits for a host connection). Adding it inside a
timing-sensitive path changes the timing, which can hide a race or create a
new one — a heisenbug by construction, not by mystery.

- Log state transitions, not every loop iteration — a `millis()` state
  machine (see `arduino-timing-and-scheduling`) should print on entry to a
  new state, not once per `loop()` pass.
- Never add `Serial.print()` to an ISR as instrumentation. On the AVR core it
  does not deadlock — it busy-waits, polling `UDRE0` with interrupts off — so
  it *appears* to work while silently stealing `millis()` time and changing
  the very timing you are measuring. Set a `volatile` flag or counter and
  print it from `loop()`. (Why an ISR must stay short at all is
  `arduino-timing-and-scheduling`; finding one that doesn't in existing code
  is `arduino-code-review`. Here the point is narrower: don't *introduce* one
  while instrumenting.)
- If timing itself is what's being debugged, log to a fixed-size in-RAM
  ring buffer during the run and dump it once, after the fact, instead of
  printing inline.

**Done when** the instrumentation added cannot itself be the cause of the
symptom being chased.

## Step 3 — Decode a crash

**On AVR there is nothing to decode, and that is the finding.** A classic
ATmega has no panic handler, no backtrace and no exception decoder — a stack
overflow, a wild pointer or a non-terminating loop produces *silence*: the
board simply stops responding, or resets with no message. So on AVR:

- **Distinguish hang from reset — this step needs a running board.** Blink an
  LED from `loop()`; if it stops, you are hung, not resetting. If the sketch
  restarts, the reason is in `MCUSR` (`WDRF`/`BORF`/`EXTRF`/`PORF` — watchdog,
  brownout, external, power-on) — but **reading it from `setup()` returns 0 on
  most boards**, because Optiboot and the C runtime have already cleared it by
  then. Latching it needs an `.init3` handler that runs before them;
  `avr-arduino` has the mechanism. In a read-only or no-hardware review this
  skill cannot run: say so, and hand the suspects below to the static skills
  rather than reporting an inconclusive diagnosis.
- **A silent hang has a small suspect list**: an infinite loop (a counter type
  that cannot reach its bound), `delay()` or a blocking call inside an ISR, or
  a stack/heap collision. The first two are static defects — `arduino-code-review`
  finds them faster than any instrumentation will. The third is `arduino-memory`.
- **Prove it statically before instrumenting.** Compiling with
  `--warnings all` and reading `-Wtype-limits`/`-Wreturn-local-addr` costs one
  command and finds hangs a debugger would take an hour to localize, because
  there is no debugger output to read on this target.

On ESP32, by contrast, a panic prints a backtrace of raw addresses. PlatformIO's
`esp32_exception_decoder` monitor filter (see `arduino-toolchain`) resolves
these to function/file/line automatically; without it, `addr2line -e
firmware.elf <address>` does the same by hand. Alongside the backtrace,
read the **reset reason** — it tells you *why* the reset happened, which the
backtrace alone doesn't always make obvious (a watchdog reset can show a
backtrace that looks like normal code, because it is — the code just took
too long). The reset-reason table and decoding commands are in
`references/crash-diagnosis.md`.

**Done when** both the reset reason and (if a panic) the decoded backtrace
have been read — not just one of the two.

## Step 4 — Attach a real debugger when logging isn't enough

For a bug that needs breakpoints, watch expressions, or single-stepping
across the specific instant it happens, attach GDB over a Picoprobe or JTAG
adapter through OpenOCD. This is the escalation from instrumentation, not
the default — reach for it once Steps 2–3 haven't localized the problem.
Chip-specific OpenOCD configs belong in the matching platform skill;
`references/crash-diagnosis.md` has the generic session shape.

**Done when** the debugger session either identifies the faulting
instruction/state directly, or rules out firmware entirely and redirects
back to Step 1.

## Verification before calling it done

- The hardware-versus-firmware bisection was actually performed, not
  skipped because the firmware explanation seemed more likely.
- Any instrumentation added has been removed or gated behind a debug flag
  before calling the sketch finished — it was a diagnostic, not a feature.
- A crash's reset reason and backtrace (if any) are both accounted for in
  the explanation, not just asserted as "it crashed."
- If Step 4 ran, the debugger session ended in a stated verdict — the faulting
  instruction or state named, or firmware explicitly ruled out — not just
  "attached and looked around".
