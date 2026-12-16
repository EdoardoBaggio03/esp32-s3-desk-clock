---
name: arduino-memory
description: Use when budgeting flash or RAM on an Arduino target — deciding whether a string or table needs PROGMEM/F(), producing and reading a size report (pio run or arduino-cli compile), chasing down what's eating RAM or flash via the size report and .map, estimating stack headroom from the source when no board is attached, or diagnosing a sketch that behaves fine until uptime/call depth grows and then corrupts or hangs (stack/heap collision). Reports measured byte-level line items; severity-rated defect reports go to arduino-code-review. Not for chip-specific flash layout — partitions, NVS, deep sleep RTC memory, or the pgm_read_* correctness of a PROGMEM read (avr-arduino / esp32-arduino / rp2040-arduino platform skills).
---

# Arduino Memory Budgeting

Two budgets, flash and RAM, and neither behaves like memory on a desktop.
Flash is read-only at runtime and split from RAM by the Harvard-ish
architecture every Arduino core runs on, which is why a string literal
doesn't just "go" somewhere — where it ends up, and whether that's a
resource-class problem, depends on the target. This skill is the resource
class from `arduino-code-review`'s table, made into its own budgeting
discipline instead of a review flag.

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
| Judging whether a `String`/`F()`/`PROGMEM` mistake is a *defect worth reporting*, with severity | This skill budgets and fixes; that skill flags | `arduino-code-review` |
| Confirming a hang/corruption symptom isn't power or wiring before budgeting anything | Same symptom, different root cause — a brownout under load can look identical to a stack/heap collision | `arduino-debugging`'s hardware-vs-firmware bisection (Step 1), run first |
| Flash partitioning, NVS, deep sleep RTC memory retention; whether a `PROGMEM` object is *read* correctly | Chip-specific layout and address-space rules beyond generic budgeting — **load that skill and apply it; this row defers the material, it does not discard it** | `avr-arduino` (use it on AVR) / `esp32-arduino` (use it on ESP32) / `rp2040-arduino` (use it on RP2040/RP2350) |
| FreeRTOS task stack sizing itself | Covered where the decision to add a task is made | `arduino-timing-and-scheduling` |
| Generic C++ memory management (RAII, smart pointers, `new`/`delete` style) | Not resource-class-dependent | general C++ practice |

**On the `arduino-code-review` boundary:** it routes away *per-finding
severity labels*, not the arithmetic and not the overall verdict. A budget
cannot be produced without naming which allocations own the bytes, so
identifying un-`F()`'d literals, oversized arrays and heap churn is squarely
this skill's work — report them as **measured line items with byte counts**.

This skill *does* own the whole-budget verdict ("broken / tight / adequate",
below) — that is what a budget is for. What it doesn't do is attach
`CRITICAL`/`WARNING`/`NOTE` to each line item and write the defect-by-defect
learning blocks; that shape of report is `arduino-code-review`'s. If a caller
asks for per-finding severities anyway, supply them as an explicitly labelled
overlay rather than pretending the boundary didn't exist.

## The two budgets

**Flash** holds the compiled program plus anything explicitly placed there
(`PROGMEM` data, string literals depending on target — see below). It's
read-only at runtime and, past AVR, is not one flat region — ESP32 and
RP2040 partition it (app, OTA slot, filesystem), which is why "flash %% used"
in a build report isn't the whole flash chip's capacity.

**RAM** holds globals/statics (fixed at link time — this is what a build
report's RAM percentage actually measures), the heap (dynamic allocation:
`new`, `malloc`, `String` concatenation, `std::vector`), and the stack (one
frame per function call, deepest at the point of deepest recursion or ISR
nesting). The build report's RAM number is the *static* piece only — heap and
stack are invisible in it and can still collide with each other or with the
static region at runtime, no matter how healthy the reported percentage
looks.

**EEPROM is a third budget on AVR** — 1 KB on an ATmega328P, separate from
flash and RAM, and absent from every size report. Budget it the same way:
how many of the 1024 bytes the layout claims, and whether `save` and `load`
agree on the map. ESP32/RP2040 have no real EEPROM; the library emulates it in
a flash partition, which is `esp32-arduino`/`rp2040-arduino` territory.

Two adjacent EEPROM concerns are **not** this skill's: the write-endurance API
(`EEPROM.update` vs `.write`) is `arduino-code-review`'s API-misuse row, and
the ~3.4 ms-per-byte busy-wait is a blocking cost in
`arduino-timing-and-scheduling`'s table. Name them and move on.

### The number the build report does not show — **AVR / single-heap targets**

Everything in this subsection assumes one flat RAM region shared by heap and
stack, which is the AVR model. On ESP32/RP2040 there is no single free region
to compute: stacks are sized separately from the heap — per FreeRTOS task on
ESP32, per core out of the two 4 KB scratch banks on RP2040 — so the equivalent
questions are stack headroom (`uxTaskGetStackHighWaterMark()` /
`rp2040.getFreeStack()`) and `ESP.getFreeHeap()`/`rp2040.getFreeHeap()`. Don't
apply the formula or the threshold table below to those targets; the RP2040
split, including what starting core 1 costs core 0, is in `rp2040-arduino`.

```
free region  =  (RAMEND + 1)  −  __heap_start   (heap and stack share it)
```

In practice this is just **total RAM minus the static figure the build report
printed** — 2048 B minus what "Global variables use N bytes" says on an
ATmega328P. That is the number to judge against, not the percentage.

That single figure — not the percentage — is what every runtime question is
answered against. Two things live inside it that the percentage never hints at:

- **Peak stack**, which on AVR is dominated by the largest local buffers on
  the deepest call chain, plus the worst-case ISR that can land on top of it.
  Budget **~20 B for a bare flag-setting ISR, 40–60 B for one that calls into
  a library** (`Print`, `Wire`, `String`) — the register saves alone are ~15 B
  before anything the handler calls. Measure it; don't assume the low end.
- **`__malloc_margin`** (128 bytes by default on AVR): avr-libc refuses to
  extend the heap within this distance of the stack pointer. It is why a
  failing allocation returns `NULL` rather than colliding — and why a
  `freeRam()` reading **overstates usable heap by 128 bytes**. Subtract it
  before calling a budget survivable.

## Resource-class technique table

| Concern | AVR (~2 KB RAM, ~32 KB flash) | ESP32 / RP2040 (256 KB+ RAM, MB-class flash) |
| --- | --- | --- |
| String literals / constant tables | Copied into RAM at startup by default — wrap in `F()` or `PROGMEM`, read back with `pgm_read_byte`/`_word`/`_dword` — mandatory once tables are non-trivial | Placed in flash/`.rodata` by the linker already — `F()` still compiles (for portable code) but isn't load-bearing |
| Heap allocation (`String` concat, `new`, `std::vector`) | Avoid — ~2 KB fragments to uselessness in minutes, see `arduino-code-review`'s String check | Workable in moderation; still avoid on a hot path or inside an ISR |
| Stack vs heap collision | Real and silent — one shared region, heap grows up from `__brkval`, stack grows down from `RAMEND`, no MMU to fault on overlap | Each FreeRTOS task owns its own sized stack; a collision is scoped to that task, but FreeRTOS doesn't guard it either unless `configCHECK_FOR_STACK_OVERFLOW` is enabled — sizing still matters, see `arduino-timing-and-scheduling` |
| Detecting the squeeze | A `freeRam()` check (see `references/techniques.md`) during development | Task stack high-water mark (`uxTaskGetStackHighWaterMark`) per task |

## Reading the build size report

`pio run` and `arduino-cli compile --verbose` both print a static RAM/flash
percentage at the end of a build. Two things to keep in mind every time:

- It is a **static** number — globals, statics, and the compiled program.
  Heap and stack peaks are not in it. A build reporting 40% RAM used can
  still crash from a heap/stack collision under real load.
- A number by itself doesn't say *what's* using the space. When it's tight
  or trending that way, drop to the object/symbol level — the commands for
  that per toolchain are in `references/techniques.md`, alongside the
  `.map` file location PlatformIO writes per environment.
- **The build may have deleted what you are budgeting.** Arduino AVR builds
  with `-flto -ffunction-sections -fdata-sections -Wl,--gc-sections` by
  default, so a global array that is written but never read, or a function
  made unreachable by a bug elsewhere, vanishes from the artifact while
  remaining in the source. Both directions bite: the report *understates* the
  source's demand (fix the unrelated bug and the cost reappears), and a table
  you were about to move to `PROGMEM` may already cost nothing.

### "Tight" — a stated threshold, not a judgement call

Percentages mislead on small parts; judge the **absolute free region**.

| AVR free region (RAM − static) | Verdict |
| --- | --- |
| < 256 B | Broken. Below `__malloc_margin` + one ordinary call chain. |
| 256–512 B | Tight — symbol-level breakdown required before shipping. |
| > 512 B | Adequate *if* nothing allocates per-iteration and no deep recursion exists. |

Any heap allocation inside `loop()` overrides the table: an unbounded consumer
exhausts any fixed budget, so the verdict is "broken" regardless of headroom.
On ESP32/RP2040, judge per-task stack high-water marks instead; the free-region
figure is not the constraint.

### What this skill does *not* judge

Whether code writes outside an allocation — `strcpy`/`sprintf` past a fixed
buffer, an off-by-one index, a pointer to a dead frame, an unchecked `malloc`
dereference — is **not a budget question** and belongs to
`arduino-code-review`'s Buffer-safety check. Don't re-derive it here.

Two budget-side facts do stay:

- A large **local** is a stack cost. `char buf[128]` on a part with a few
  hundred free bytes is a peak-stack line item regardless of whether it also
  overflows.
- An **unchecked allocation** matters to the budget because a heap that can
  fail is a heap you have over-committed — size it, and let the review skill
  judge the missing NULL check.

### Reconcile the artifact against the source

Never close a budget on measurements alone. Read the source for the three
things the artifact cannot show: allocations inside `loop()` that grow without
bound, recursion depth, and large locals on the deepest call chain. Then check
each one against the symbol table — **a symbol you expected and cannot find is
a finding, not an absence of risk.**

## Verification before calling it done

- Every string literal or constant table has been placed correctly for the
  **detected** target — `F()`/`PROGMEM` on AVR, optional elsewhere — not
  applied or skipped by default habit.
- The reported RAM/flash percentage was read as static-only, and heap/stack
  headroom was reasoned about separately, not inferred from that number.
- On AVR, for any sketch doing deep recursion, large local buffers, or heap
  allocation, headroom has been established — a `freeRam()` check during
  development if a board is attached, otherwise the source-level estimate in
  `references/techniques.md` (large locals + recursion depth + worst-case ISR)
  compared against the free region. Reporting "cannot check without hardware"
  is not an acceptable outcome; the estimate is always available.
- On ESP32/RP2040, any FreeRTOS task added has a stack size chosen with a
  headroom check, not copy-pasted without measurement.

**Done when** both budgets (flash, RAM) are accounted for on the detected
target, every technique applied traces to a row in the table above, and any
remaining risk is stated rather than assumed away.
