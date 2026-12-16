---
name: rp2040-arduino
description: Use when Arduino code targets an RP2040 or RP2350 (Pico, Pico W, Pico 2) on the earlephilhower arduino-pico core and a chip-specific question has come up that arduino-core's per-target rows defer — setup1()/loop1() and what the second core shares, claiming PIO state machines including the ones tone()/Servo claim for you, a flash write freezing both cores, LittleFS or EEPROM sizing that defaults to nothing, native-USB Serial discarding output with no host attached, hardware alarms versus millis(), the reset reason after a mystery reboot, or code written for Arduino's official Mbed core that will not build here. Reach for it from arduino-code-review, arduino-memory, arduino-timing-and-scheduling, arduino-toolchain or arduino-debugging whenever their RP2040 column says the depth lives in a platform skill.
---

# RP2040 Arduino — the earlephilhower core

The RP2040 half of `arduino-core`'s per-target rows. Every section here answers
a question a core skill raised and deferred; none of them re-decides anything
the core skill already settled.

## Scope

| Stays in the core skill | Owned there |
| --- | --- |
| Whether a defect is worth reporting, and at what severity | `arduino-code-review` |
| `millis()` rollover, blocking `loop()`, ISR hygiene *as rules* | `arduino-timing-and-scheduling` |
| Buffer safety, `int` width, actuator state | `arduino-code-review` |
| Heap/flash budgeting method, reading a size report | `arduino-memory` |
| Hardware-vs-firmware bisection, instrumenting without perturbing | `arduino-debugging` |
| `.ino` preprocessor, macros, file organisation | `arduino-sketch-structure` |
| `platformio.ini` / `arduino-cli` configuration | `arduino-toolchain` |

What this skill adds is the RP2040 *fact* those rules need on this chip: which
core the code runs on, what a flash write does to the other one, which
peripherals are already claimed, where a byte lands. Facts below are read from
**arduino-pico 5.6.1** (`framework-arduinopico 1.50601.0`); confirm against the
installed core before relying on a signature.

Report what you find the way `arduino-code-review` does — name the mechanism and
why it fails, not just the rule.

**The RP2040 failure signature is the silent no-op.** Where an ESP32 panics with
a backtrace, this chip returns having done nothing: an exhausted PIO makes
`tone()` a no-op, an unconfigured filesystem makes `LittleFS.begin()` return
false, a detached USB host makes `Serial.print` discard the bytes, an
out-of-range watchdog silently shortens itself. Nothing crashes, nothing logs,
and the sketch keeps running. Expect to find these by reading, not by testing.

## Which core is this — the guard that decides whether the skill applies

Two Arduino cores build for the same silicon, and **both define
`ARDUINO_ARCH_RP2040`**. Establish which one before applying anything below:

| Evidence | Verdict |
| --- | --- |
| `board_build.core = earlephilhower` in `platformio.ini` | this core |
| `#if defined(ARDUINO_ARCH_MBED)` guards, `mbed.h`, `rtos::Thread`, `mbed::Ticker` | official Mbed core |
| `setup1()`/`loop1()`, an `rp2040.` call, `SerialPIO`, `<hardware/pio.h>` | this core |
| PlatformIO with no `board_build.core` | Mbed core — it is the platform's default |

On the Mbed core none of this skill's APIs exist: there is no `rp2040` object,
no `setup1()`, no bundled LittleFS or `EEPROM`, and the second core is not used
by the sketch at all — concurrency there is mbed RTOS threads on core 0. Say
which core you concluded and why; if it is Mbed, say that this skill's facts do
not transfer rather than translating them.

**`ARDUINO_ARCH_RP2040` is also defined on RP2350 builds** (Pico 2) — the macro
comes from the core's architecture name, not the chip. Use `PICO_RP2040` /
`PICO_RP2350` for anything where the silicon differs: PIO block count, PWM
slices, DMA channels, watchdog ceiling, brownout reporting, and the RISC-V
build option.

## Two cores, one heap — `setup1()` / `loop1()`

`setup1()` and `loop1()` are weak symbols. Defining either one makes the core
launch core 1, and four consequences follow that no core skill can see:

- **Core 1 starts *before* `setup()` runs.** `main()` calls
  `multicore_launch_core1()` and only then calls `setup()`, so `setup1()` races
  the initialisation in `setup()`. Anything core 1 touches that core 0 sets up
  must be sequenced explicitly — a FIFO handshake, not an assumption.
- **Starting core 1 halves core 0's stack.** Alone, core 0's stack spans both
  scratch banks: 8 KB. With core 1 running, core 0 gets SCRATCH_Y (4 KB) and
  core 1 gets SCRATCH_X (4 KB). Declaring `bool core1_separate_stack = true;`
  moves core 1 onto an 8 KB heap allocation and gives core 0 its 8 KB back.
  Measure with `rp2040.getFreeStack()`; `-fstack-protector` in `build_flags`
  turns an overflow into a `*** stack smashing detected ***` panic instead of
  silent corruption. This is the RP2040 answer to `arduino-memory`'s stack
  headroom question — there is no single free region to subtract.
- **One heap, two cores.** Allocation is safe from both — the core wraps
  `malloc` in `noInterrupts()` and newlib takes a cross-core recursive mutex —
  but that safety has a price on both ends. The *fragmentation* is shared, so
  `String` churn in `loop1()` costs `loop()` its contiguous space; and an
  allocation can now **block waiting on the other core**, which is one more
  reason `new`/`String` do not belong in an ISR here.
- **`attachInterrupt()` binds the GPIO handler to the calling core.** Called in
  `setup1()`, the ISR fires on core 1. This is a deliberate choice, not a
  detail — an ISR and the `loop()` that consumes its flag should be on the
  same core, or the flag needs the same guard as any cross-core state.

**Shared state between cores needs a real guard, not `volatile`.** The two
cores run *simultaneously*; `volatile` prevents caching but does not make a
read-modify-write atomic:

```cpp
auto_init_mutex(_sampleMutex);        // file scope, initialised before main()

void addSample(int sample) {
  CoreMutex m(&_sampleMutex);         // RAII, releases at scope end
  sharedTotal += sample;
}
```

Better still, move the value instead of sharing it — the inter-core FIFO is
built for exactly that: `rp2040.fifo.push(v)` / `pop()` block,
`push_nb()` / `pop_nb(&v)` don't, `available()` reports depth (8 words each
way on RP2040). A blocking `push()` with nothing draining the other side is a
deadlock, and it will read as "core 1 hung".

`rp2040.restartCore1()` exists but restarts into globals and a heap that are
not in their power-on state; a full `rp2040.reboot()` is usually what's meant.

## XIP — a flash write stops the world

Code executes in place from external QSPI flash. While that flash is being
erased or programmed the XIP cache is off and **any instruction fetched from
flash faults**. Both bundled writers deal with this the same brutal way:

```cpp
noInterrupts();                 // LittleFS.cpp and EEPROM.cpp both do this
rp2040.idleOtherCore();         // core 1 spins in a RAM-resident loop
flash_range_erase(...);
flash_range_program(...);
rp2040.resumeOtherCore();
interrupts();
```

So every filesystem or `EEPROM.commit()` write **freezes core 1 completely and
blocks every interrupt on core 0** for the duration — a 4 KB sector erase is
tens of milliseconds, and a multi-sector commit is easily over 100 ms. The PIO
and DMA hardware keep running; the CPUs that service them do not. A core-1 loop
draining a PIO FIFO stops draining it, and the FIFO overruns in silence.

Consequences worth stating in a review:

- A `millis()` deadline anywhere in the sketch slips by the write duration.
  This is `arduino-timing-and-scheduling`'s blocking row, on this chip, with a number.
- Edge interrupts that arrive during the window are lost, not queued.
- Writing flash from an ISR, or from core 1 while core 0 also writes, is a
  deadlock or a corrupt sector.
- Your own `flash_range_program()` needs the whole protocol above, plus
  `__not_in_flash_func(fn)()` — the RP2040's `IRAM_ATTR` — on every function
  that must execute inside the window.

The fix is scheduling, not locking: batch writes, do them at a known-idle
moment, and never on the path that owes something a deadline.

## PIO — claim it, budget it, and check the claim

RP2040 has **2 PIO blocks × 4 state machines × 32 instruction slots**; RP2350
has 3 blocks. That budget is shared with libraries that never mention it:

| Claims a state machine | Notes |
| --- | --- |
| `tone()` | one per concurrently-sounding pin |
| `Servo` | one per attached servo |
| `SerialPIO` / `SoftwareSerial` | one for TX, one for RX |
| `I2S`, `SoftwareSPI`, most NeoPixel drivers | one each |

Four servos plus a `tone()` plus a soft UART is seven state machines before
your own program asks for one.

**Before reporting, write the tally.** Count every claim in the sketch and sum
it against the budget — `Servo` instances, `tone()` pins, `SerialPIO` ports
(two each, TX and RX), `I2S`, `SoftwareSPI`, and every explicit `pio_claim_*`.
State the number: *"7 of 8 state machines claimed"*. A review of RP2040 code
that never produced that number has not checked the constraint most likely to
be broken.

**Exhaustion is a silent no-op.** `PIOProgram::prepare()` returns `false`, and
the callers give up quietly: `tone()` returns, `Servo::attach()` returns `-1`
(routinely unchecked), `SerialPIO::begin()` returns with no port. There is no
panic and no message unless the build has core-level debug output enabled. A
peripheral that "just doesn't work" on a busy RP2040 sketch is this, and no
compiler diagnostic exists for it.

Claiming directly from the SDK is the better habit in a sketch, because the
`required` argument turns the same condition into an immediate panic:

```cpp
bool ok = pio_claim_free_sm_and_add_program_for_gpio_range(
            &uart_tx_program, &pio, &sm, &offset, TX_PIN, 1, true);
hard_assert(ok);
```

**One `PIO`/`sm`/`offset` triple per program.** Reusing one set of variables
across two claims overwrites the first program's offset — and possibly its PIO
block — so the following `*_program_init()` configures a state machine at the
wrong address. It compiles, it loads, and the peripheral emits garbage. This is
the most common hand-written-PIO defect and it looks like a baud-rate problem.

Assembly, clock dividers, DMA pairing and the timer hardware are in
`references/pio-and-timers.md`.

## Two-site checks — none of these are visible at one line

Every defect below needs **two places held at once**, which is why reading the
source top to bottom finds none of them. Run each as a search, and record its
answer even when the answer is "clean":

| Hold this | Against this | The defect it exposes |
| --- | --- | --- |
| every `pio_claim_*` / `PIOProgram::prepare` call | the `*_program_init()` that consumes its `offset` and `PIO` | one `offset`/`pio` variable reused across two claims — the second silently overwrites the first |
| every global that `setup1()`/`loop1()` reads | the line in `setup()` that writes it | core 1 launches first, so the value may still be zero |
| every global written in `loop1()`/`setup1()` | every read of it in `loop()`/`setup()` | cross-core read-modify-write with no `CoreMutex` and no FIFO |
| every large local in `setup1()`/`loop1()` | core 1's 4 KB scratch stack | one frame swallowing the stack, while the heap still looks healthy |
| every pin passed to `analogWrite()` | every `digitalWrite()`/`pinMode()` on that same pin | the PWM slice and the GPIO function fighting over the pad |
| the function containing each `attachInterrupt()` | the core that consumes the flag it sets | the handler runs on whichever core registered it |
| every `flash_range_erase`/`flash_range_program` | the `noInterrupts()` + `rp2040.idleOtherCore()` that must bracket it | an unbracketed flash write hard-faults the other core |
| every `pio_sm_get_blocking`/`put_blocking` | the `pio_sm_is_*_fifo_*` guard that should precede it | a core blocked forever whenever the peripheral is idle |
| `platformio.ini` | the source that depends on it | see the next table |

**Numbers to check the moment their symbol appears:** `wdt_begin(ms)` against
the 8388 ms ceiling · `analogRead()` against the **10-bit** default ·
`analogWrite()` values against the current `analogWriteRange()` ·
`BROWNOUT_RESET` against the chip (RP2040 never returns it) · `EEPROM.begin(n)`
against the 4096-byte cap.

### The build config is an input, not background

| Key in `platformio.ini` | Absent or unset means | What it breaks |
| --- | --- | --- |
| `board_build.filesystem_size` | **`0MB` — no filesystem exists at all** | every `LittleFS` call, silently, at runtime only |
| `board_build.core` | the Mbed core, not this one | the whole skill — re-read the guard above |
| `board` | — | which chip's numbers apply: RP2040 or RP2350 |
| `-fstack-protector` in `build_flags` | a core-1 stack overflow corrupts silently instead of panicking | every stack finding above |

## Timers, PWM and ADC — what the Arduino API maps to here

- **One 64-bit microsecond timer with 4 alarms** (two timers on RP2350).
  `add_repeating_timer_ms/us()` callbacks run in IRQ context, on the core that
  created them, executing from flash — see XIP above.
- **`analogWriteFreq()` and `analogWriteRange()` are global, not per-pin.**
  Unlike ESP32 3.x's per-pin LEDC, changing either re-initialises every PWM
  slice the sketch uses. Defaults are 1 kHz and a range of 255, so
  `analogWrite(pin, 255)` is full scale only until the range changes — after
  `analogWriteRange(1023)` that same call is 25 % duty. At frequency extremes
  the core also doubles or halves its internal scale to hit the target, so the
  duty resolution you actually get is not always the range you asked for.
- **`analogRead()` defaults to 10-bit** on 12-bit hardware —
  `analogReadResolution(12)` to get the other two bits. Note this is the
  opposite default from ESP32.

## USB — `Serial` is a CDC endpoint, not a UART

The core calls `Serial.begin(115200)` before `setup()` so upload-and-reset
always works. What differs from a hardware UART:

- **No host attached means the output is discarded.** `SerialUSB::write()`
  returns 0 when the CDC link is down. With a host attached but not reading, it
  retries for up to one second and then gives up. Serial instrumentation
  therefore has *different timing with a terminal open than without* — the
  perturbation `arduino-debugging` warns about is measurable here.
- **`while (!Serial);` hangs forever on a headless board.** `operator bool()`
  is CDC-connected state. Use `if (!Serial)` or a bounded wait.
- **1200 baud with DTR dropped reboots into BOOTSEL.** That is how the IDE and
  PlatformIO upload; it also means any host tool that probes serial ports at
  1200 baud will reset the board. `rp2040.rebootToBootloader()` does it
  deliberately.
- **The USB port disappears on every reset**, so a serial monitor drops and
  must reconnect — unlike a UART, where the adapter stays enumerated.
- **Two stacks.** The built-in Pico SDK CDC is the default; `-DUSE_TINYUSB`
  (Tools → USB Stack in the IDE) switches to Adafruit TinyUSB for HID, MIDI and
  composite devices, and makes a prompt return from `loop()` a hard requirement
  — the core services the USB task in the gap between iterations. `-DNO_USB`
  removes it entirely, and with it the reset-on-upload path.
- `Serial1` / `Serial2` are real UARTs and none of the above applies to them.

## Reset reason — and the brownout you cannot see

```cpp
switch (rp2040.getResetReason()) {   // WDT_RESET, SOFT_RESET, PWRON_RESET,
  ...                                // RUN_PIN_RESET, DEBUG_RESET, UNKNOWN_RESET
}
```

**On RP2040 a brownout reports as `PWRON_RESET`** — the same power-on bit
covers both, so firmware cannot distinguish a sagging regulator from a fresh
plug-in. There is no equivalent of `ESP_RST_BROWNOUT` here. When the reset
correlates with load, diagnose it at the supply, per `arduino-debugging`'s
Step 1. RP2350 does report `BROWNOUT_RESET` and `GLITCH_RESET` separately.

**`rp2040.wdt_begin(ms)` clamps silently.** The counter is 24-bit and ticks
twice per microsecond on RP2040, so the ceiling is **8388 ms**; ask for 30000
and you get 8.4 s with no error. RP2350 ticks once per microsecond, so its
ceiling is about 16.7 s. Feed with `rp2040.wdt_reset()` — and note that a
flash write longer than the timeout will reset the board on its own.

## The two reference files — grep for the trigger, don't judge it

Both files carry defects that appear in ordinary-looking code and that nothing
else will catch. Decide by **searching the source for the symbols below**, not
by forming an impression of what the sketch is about:

| Read this | Whenever the source contains |
| --- | --- |
| `references/pio-and-timers.md` | `.pio`, `pio_`, `PIOProgram`, `SerialPIO`, `SoftwareSerial`, `Servo`, `tone(`, `I2S`, `add_repeating_timer`, `alarm_pool`, `analogWrite`, `pwm_`, `dma_`, `set_sys_clock` |
| `references/flash-and-usb.md` | `LittleFS`, `EEPROM`, `FatFS`, `flash_range`, `filesystem_size`, `Serial`, `TinyUSB`, `OTA`, `picotool`, `uf2` |

One `grep -nE 'pio_|SerialPIO|Servo|tone\(|analogWrite|LittleFS|EEPROM|TinyUSB'`
over the sketch answers both rows. A hit means read the file — a sketch that
calls `LittleFS.begin()` once has the same unconfigured-filesystem problem as
one that calls it in `loop()`.

## Verification before calling it done

- The core is earlephilhower, established from `board_build.core` or a source
  guard — not assumed from the board name.
- The chip is RP2040 or RP2350, established the same way — PIO count, PWM
  slices, watchdog ceiling and brownout reporting all differ.
- **The state-machine tally is written down as a number**, counting `tone()`,
  `Servo`, `SerialPIO` and friends alongside the explicit claims — and every
  claim's return value is checked.
- **Every row of the two-site table has been run and answered**, including the
  rows that came back clean. An unrun row is not a clean row.
- **`platformio.ini` has been read**, and each key in the config table above is
  either present with a stated value or noted as absent.
- If core 1 is used: the stack split is accounted for, cross-core state is
  behind a `CoreMutex` or the FIFO, and each `attachInterrupt()` runs on the
  core that was intended.
- Every flash write's freeze is accounted for against the tightest deadline in
  the sketch.
- Serial-dependent behaviour is reasoned about headless, not only with a
  terminal attached.
- API signatures match the **installed** core's headers, checked rather than
  recalled.
