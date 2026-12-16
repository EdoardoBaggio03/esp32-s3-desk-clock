---
name: arduino-timing-and-scheduling
description: Use when implementing or assessing timing, scheduling and interrupt behavior in an Arduino sketch or library — replacing delay() with a millis()/micros() state machine, debouncing a button or encoder (including one that is also an interrupt source), writing an ISR safely, running several periodic behaviors out of one loop(), costing out blocking that has no delay() in it, reaching for a hardware timer interrupt, or deciding whether a cooperative scheduler is enough versus graduating to a FreeRTOS task on ESP32. Owns the mechanism choice on every target, AVR included. Not for severity-rated defect reports on existing code (arduino-code-review) or chip-specific timer registers, prescalers and RTOS internals (avr-arduino / esp32-arduino / rp2040-arduino platform skills).
---

# Arduino Timing and Scheduling

`loop()` runs forever and is called back-to-back by the Arduino runtime — anything
that blocks inside it blocks everything else sharing that same `loop()`. Every
mechanism below exists to keep `loop()` non-blocking while still getting timing
right. This is the discipline behind "works on the bench, dies in the field": a
`delay()` or a busy-wait is invisible in a single-behavior demo and fatal the
moment a second behavior has to share the same `loop()`.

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
| Producing a severity-rated defect report on existing code | This skill judges whether the *mechanism chosen fits the behavior*; that skill judges whether the *code as written is correct* | `arduino-code-review` |
| Chip-specific timer registers and prescaler selection, `RMT`/`LEDC`/PIO precision timing | Needs per-chip register depth this skill doesn't carry — **load that skill and apply it; this row defers the material, it does not discard it** | `avr-arduino` (use it on AVR) / `esp32-arduino` (use it on ESP32) / `rp2040-arduino` (use it on RP2040/RP2350) |
| Business logic — whether a threshold, control law or algorithm is *right* | Not decidable without guessing intent | Not delegated — not judged |
| FreeRTOS depth beyond "should this become a task" — priorities, stack sizing, queues/semaphores | Its own topic once past the decision point | `esp32-arduino` |
| Flash/RAM budgeting of timer or scheduler state | Different resource axis | `arduino-memory` |
| Hardware-level debounce (RC filtering, Schmitt trigger) | Hardware, not firmware | Not covered by this skill set — the firmware debounce below is |

**Writing an ISR by hand stays here** — `ISR(TIMER1_COMPA_vect)`,
`attachInterrupt()`, the flag-and-return discipline, and the atomic guards are
all this skill's. What routes away is *register-level configuration*:
prescaler bits, compare/capture modes, `TCCRnA`/`TIMSKn` values. If you are
writing C++ that runs when the interrupt fires, you are in scope; if you are
setting bits to decide *when* it fires, that is the platform skill —
`avr-arduino` on AVR.

**AVR is still this skill's baseline.** 8-bit AVR facts that change a *timing
decision* are stated inline here: `millis()`/`micros()` are backed by the
timer0 overflow interrupt, `int`/`unsigned int` are 16-bit,
`delayMicroseconds()` wraps above 16383, and `EEPROM.write` busy-waits ~3.4 ms
per byte. What `avr-arduino` adds underneath is which timer a library already
claimed, the prescaler arithmetic, `ATOMIC_BLOCK` mechanics, and the vector
names — load it once a timer register or an ISR-shared variable appears.

Applying this skill to existing code is fine and expected — the decision
framework and the verification list below both work as an assessment. What
routes to `arduino-code-review` is the *default* report format: its
severity/confidence learning blocks are that skill's shape, not this one's.
**If the caller explicitly asks for severities, give them** — attach them to
this skill's mechanism-fit findings and say that's what you did. Never
withhold a finding, or refuse a requested format, on the strength of a
boundary that exists to route work between skills rather than to limit what
the user can ask for.

**Stating a miss usefully.** When a loop period misses the target below by an
order of magnitude, "over target" is not the finding. Name which behaviors are
now *unsatisfiable*: a button press shorter than one loop period is invisible,
a serial protocol without framing loses bytes once the period exceeds the RX
buffer's fill time (64 B ÷ baud), and any gate whose interval is finer than
the period simply cannot fire at its requested rate.

## Decision framework: which mechanism for which job

| Situation | Mechanism | Reach for it when |
| --- | --- | --- |
| One on/off deadline | Rollover-safe comparison | A single "has X ms passed" check |
| Behavior has ordered phases | `millis()` state machine | e.g. idle → running → cooldown |
| A digital input flickers on transition | Debounce state machine | Button, switch, or encoder reading |
| 3+ independent periodic behaviors | Cooperative scheduler (task table) | The hand-written if/else chain in `loop()` is starting to tangle |
| A timed output pulse — one shot, minimum on-time | `millis()` state machine | Any actuator held on for a duration: pump, solenoid, buzzer, relay. Two phases (`Idle → Active`) still needs the state machine, not a `delay()` |
| Timing must survive `loop()` jitter | Hardware timer interrupt | Sub-ms precision, sample-rate clocking, software PWM |
| A behavior needs real blocking or preemption | FreeRTOS task (ESP32) | See "When to graduate" below |

Every row still obeys rollover-safe comparison underneath — `now - start >=
interval` on the unsigned type `millis()`/`micros()` return, never `now >
deadline` (the mechanism is named and explained in `arduino-code-review`'s
Rollover check; this skill applies it, it doesn't re-derive it).

**The storage type is half the rule, and the half that fails sooner.** Every
variable holding a `millis()`/`micros()` value is `unsigned long`/`uint32_t`.
The subtraction identity depends on it:

- `long` / signed — the assignment is signed overflow past 2^31 ms, so the
  deadline dies **permanently at ~24.9 days**, half the rollover period, and
  never recovers.
- `unsigned int` / `uint16_t` on AVR — truncates to the low 16 bits and wraps
  every **65.5 seconds**.

**Sample the clock once per pass.** Open each `loop()` (and each scheduler
callback) with `unsigned long now = millis();` and use `now` throughout. This
is a rule, not the templates' house style: three `millis()` calls in one block
produce three different instants, so a gate test, the timestamp it stores, and
the record it writes disagree — and the disagreement grows with loop period.

**Re-anchoring vs. fixed rate.** `lastRun = now` re-anchors to actual execution
time, so every interval absorbs the loop period and the behavior drifts slow —
a 2000 ms gate evaluated once per 1.08 s pass fires every ~2.16 s. Use it when
"at least N ms apart" is what you mean. Use `lastRun += interval` when the
average *rate* must hold (sampling, logging, anything later divided by a
count); guard it with a catch-up clamp so a long stall doesn't burst.

## Writing the ISR this framework hands work to

The "Hardware timer interrupt" row — and any `attachInterrupt()` — puts code
in a context with different rules. These are the rules for *writing* one;
`arduino-code-review` audits existing ones against the same mechanisms.

**An ISR sets state and returns.** Nothing else. Specifically, never call from
an ISR:

- **`delay()`** — it is built on `micros()`, which reads a counter incremented
  by the timer0 overflow interrupt. That interrupt cannot fire while your ISR
  holds the core, and `micros()` compensates for at most one pending overflow,
  so elapsed time stops advancing and `delay()` **never returns**. This is the
  single most common way a sketch dies on the first button press. If the intent
  was debouncing, see the composed pattern in `references/patterns.md`.
- **`Serial.print()` / any blocking I/O.** On the AVR core this does not
  deadlock — `HardwareSerial::write` notices interrupts are off and polls
  `UDRE0` by hand — it *busy-waits*. 24 characters at 115200 baud is ~2.1 ms
  with interrupts disabled, and every timer0 overflow missed in that window is
  time `millis()` permanently loses. An ISR that fires often makes the whole
  time base run slow, which corrupts every deadline in the sketch.
- **`malloc` / `String` / `new`** — the allocator is not reentrant and `loop()`
  may be inside it.
- **I2C/SPI transactions**, which are themselves interrupt- or poll-driven.

**Shared state needs both `volatile` and atomicity — they fix different bugs.**
`volatile` stops the compiler caching the variable in a register across
`loop()`; it does *not* make a multi-byte access atomic. On an 8-bit core a
`uint32_t` read is four loads, and an ISR landing between them yields a value
that never existed. Guard multi-byte reads with `ATOMIC_BLOCK` (see below).

**Test-and-clear a flag atomically.** `if (flag) { work(); flag = false; }`
drops every edge that arrives while `work()` runs. Snapshot and clear together,
then act on the snapshot.

**Arm interrupts last in `setup()`.** An `attachInterrupt()` placed before the
state its handler touches is initialized will fire during the rest of `setup()`.

## What blocks without looking like it

`delay()` is greppable; these are not. Inventory a loop's cost by *call*, not
by keyword. The second-largest source of blocking in a typical `loop()` is
routinely something with no `delay()` anywhere near it.

| Call | Cost on AVR @16 MHz | Note |
| --- | --- | --- |
| `EEPROM.write` / `EEPROM.update` (on change) | **~3.4 ms per byte** | Busy-waits on `EEPE`. A 23-byte save is ~78 ms |
| `analogRead()` | ~104 µs | 13 ADC clocks at the default /128 prescaler |
| `Serial.print` once the 64-byte TX ring is full | to wire speed | ~87 µs per byte at 115200 |
| `Wire` transaction | 0.1–1 ms+ | Bus speed × bytes, plus clock stretching |
| Display redraw (`display()`, `lcd.print`) | 1–50 ms | Full-framebuffer pushes are the usual worst offender |
| `sqrt`/`sin`/float division | 5–50 µs each | Software-emulated; no FPU |
| `sprintf`/`snprintf` with `%f` | ~1 ms | Pulls in `vfprintf` + `dtoa_prf` (~2 KB flash) |
| `sprintf` with `%lu`/`%d` only | ~0.3 ms | Still drags in `vfprintf` |
| `String` `+=` chain with `String(float)` conversions | ~1–2 ms | Each `+=` may `realloc`+copy+free; `String(float)` goes through `dtoa_prf` |

**Before costing a loop, check that it terminates — with the compiler, not by
eye.** A duration is only meaningful if the loop ends, and this check is
reliably missed by inspection. When a toolchain is available, run it first:

```bash
arduino-cli compile --fqbn <fqbn> --warnings all <sketch> 2>&1 | grep -i "always true\|always false"
```

Any `-Wtype-limits: comparison is always true` on a loop condition means that
loop **never exits** — cost nothing for it and report a hang. `always false`
on an `if` means a branch that can never run. Only after this passes may you
assign durations.

The reason to mechanise it: on AVR `int` is 16-bit, so
`for (int i = 0; i < 40000; i++)` cannot terminate, yet it reads as an ordinary
bounded loop and gets costed at "~4.2 s of blocking" — presenting a permanent
hang as a delay, which is worse than missing it. The width mechanism itself is
`arduino-code-review`'s Int-width row; here it is a precondition, not a finding.

**Target loop period.** On a non-RTOS core there is no watchdog to name a
threshold, so use responsiveness: the loop must run often enough that the
fastest behavior sharing it still meets its own deadline. Practical defaults —
**under 10 ms** for anything polling a button or a serial protocol without
framing, **under 50 ms** for sensor/actuator control. Past ~100 ms, any input
not backed by an interrupt or a hardware buffer is being sampled, not read.
(The 5 s figure elsewhere in this skill is the ESP32 Task Watchdog; it does not
exist on AVR.)

## When to graduate to a FreeRTOS task (ESP32)

The Arduino-ESP32 core already runs `loop()` as a FreeRTOS task named
`loopTask`. Calling `xTaskCreate()` adds a sibling task — it is not a new
architecture, just one more task alongside the one that's already there. That
makes the decision cheap to act on once any of these is true:

- A behavior genuinely needs to block (waiting on a queue/semaphore, a slow
  but necessary blocking library call) without stalling every other behavior
  in the same `loop()`.
- Two behaviors need different priorities or timing guarantees that
  cooperative interleaving can't promise either one.
- A cooperative callback's worst-case runtime is creeping toward the Task
  Watchdog Timer's threshold (5s by default) and can't be shortened further.
- The task table itself has become the bug: one slot's slow iteration is
  silently delaying every slot after it.

If watchdog resets are already happening rather than just anticipated,
confirm it's actually `ESP_RST_TASK_WDT` via `arduino-debugging`'s
reset-reason diagnosis before redesigning around it — the same symptom can
also be a brownout or a panic.

None of these true: a cooperative `millis()` scheduler stays simplest, and it
is also the only option on cores without FreeRTOS under `loop()` — AVR
outright, and the default single-core Arduino loop model on RP2040 (whose
earlephilhower core offers `setup1()`/`loop1()` on the second core instead;
covered in the `rp2040-arduino` platform skill, not here).

## Patterns

Each mechanism above has a minimal, adapt-in-place template in
`references/patterns.md`: rollover-safe single deadline, `millis()` state
machine, debounce, cooperative scheduler task table, hardware timer ISR, and
the FreeRTOS task skeleton for the graduation point. Translate names and
durations; keep the structure — unsigned subtraction, `volatile` on
ISR-shared state, one non-blocking callback per scheduler slot.

## Verification before calling it done

- Every loop on the hot path provably **terminates**, checked *before* any cost
  was assigned — an infinite loop must never be reported as a duration. Where a
  toolchain exists, this was checked by compiling with `--warnings all` and
  grepping for `always true`, not by reading the loop.
- No `delay()` or busy-wait remains in `loop()`'s hot path (a startup-only
  `delay()` inside `setup()` is fine). Costed by call, not by keyword — the
  invisible-blocking table above has been applied to every call in the loop,
  and the resulting period compared against the target.
- Every deadline check is `now - start >= interval` on the unsigned type
  `millis()`/`micros()` returns — never an absolute-timestamp comparison.
- Every variable holding a `millis()`/`micros()` value is `unsigned long` /
  `uint32_t` — not `long`, not `unsigned int`.
- The clock is sampled once per pass into a local `now`.
- Every variable written in an ISR and read in `loop()` (or the reverse) is
  `volatile`, and multi-byte reads are guarded with `ATOMIC_BLOCK`.
- No ISR calls `delay()`, `Serial`, `malloc`/`String`, or a bus transaction;
  every ISR sets state and returns.
- Flags shared with an ISR are test-and-cleared atomically, not tested and
  then cleared after the work runs.
- Interrupts are armed at the *end* of `setup()`, after the state their
  handlers touch is initialized.
- Every cooperative scheduler callback returns without blocking — one slow
  slot delays every slot that runs after it.
- Any new FreeRTOS task has an explicit, reasoned stack size — not a
  default copied without thought — and its watchdog/priority interaction
  with the rest of the sketch has been considered, not left implicit.

**Done when** every behavior identified for the sketch maps to a row in the
decision framework and passes every check above. Hand off to
`arduino-code-review` before committing — it catches what this skill's own
construction missed.
