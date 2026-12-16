---
name: arduino-code-review
description: Use when asked to review or audit Arduino/embedded C++ code — .ino sketches or PlatformIO projects — before committing or shipping firmware. Judges only Arduino-specific mechanisms — millis()/micros() rollover, ISR hygiene, static-init order, blocking loop(), Arduino API misuse, fixed-buffer memory safety, actuator state (a relay, pump, heater or solenoid left energized with no reachable path that clears it), and resource-class memory pressure (String, PROGMEM, int width, static RAM footprint). Read-only, so it shows fixes as code without applying them, defers generic C++ to pio check / arduino-cli only when that tooling actually ran, and traces every finding to a named mechanism rather than guessed intent. Does not judge business logic or algorithm choice. Findings are learning blocks — what, why it matters, how to fix, confidence.
---

# Arduino Code Review

Read-only audit for defects that exist only because of the Arduino programming
model — bugs that compile clean, pass generic static analysis, and surface on
real hardware after hours or weeks of uptime. Every finding traces to a named
mechanism in `references/checklist.md`; none rests on a guess about what the
code is trying to do. Suggested fixes are written into the report as code —
nothing is applied to the reviewed files.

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
| Generic C++ *style* (const-correctness, member init, copies, modernization) | Already covered by tooling | `pio check` / `arduino-cli --warnings all` — run in Step 2, never re-reported here. **This delegation is conditional on Step 2 actually running — see "Two classes that are always in scope" below.** |
| Chip internals (`IRAM_ATTR`, task pinning, PIO, AVR timer/port/fuse registers, flash/EEPROM *wear physics* — cell endurance counts, wear-levelling schemes) | Needs per-chip depth this skill doesn't carry | `avr-arduino` (use it on AVR) / `esp32-arduino` (use it on ESP32) / `rp2040-arduino` (use it on RP2040/RP2350). **The Arduino API that exists to avoid the wear (`EEPROM.update` vs `EEPROM.write`, write-on-change gating) is API-misuse and stays in scope.** |
| Applying a fix, or building the full pattern a fix implies | This is an audit, not a construction skill | Fix shown as code in the report; the developer applies it — for the full state-machine/scheduler pattern beyond the snippet, `arduino-timing-and-scheduling` |
| Full flash/RAM budgeting technique behind a resource-class finding | This skill flags severity; budgeting and fixing it is its own discipline | `arduino-memory` |
| A runtime symptom (crash, hang, corrupted state, bad reading) that doesn't map to any checklist mechanism | Not decidable by static review alone | `arduino-debugging` |
| Business logic — thresholds, algorithm choice, control-flow "rightness" | Not decidable without guessing intent | Not delegated anywhere — simply not judged. A finding earns its place by naming a mechanism, not an inferred intent |
| `.ino` multi-file / prototype-generation quirks | Separate concern, unless it's the actual mechanism behind a finding | `arduino-sketch-structure` |
| Style with no correctness impact (naming, braces) | Not a defect | — |
| Datasheet-level hardware advice (gain staging, pull-up sizing) | Not firmware | Not covered by this skill set — name the gap rather than guessing at it |

The mechanisms this skill *does* judge live in `references/checklist.md` —
every category under "Universal checks," plus the "Resource-class checks"
table that recalibrates severity by target. A finding that doesn't map to a
row there doesn't belong in the report.

### Two classes that are always in scope, tool or no tool

The generic-C++ delegation above covers *style*. These two classes are never
delegated, **whether or not Step 2 ran**, because both fail silently on a part
with no MPU and a one-line compiler warning buried in a build log is not a
report:

- **Memory-safety** — writes past a fixed buffer, array indexing off by one,
  returning or storing a pointer to a dead frame, unchecked allocation
  results, missing NUL termination. Maps to the Buffer-safety check.
- **Actuator-state** — a control path that can leave an output energized with
  no reachable path that clears it: an unbroken `switch` case that drives a
  pin, a turn-off that only exists on a straight-line path a reset can skip,
  two writers racing for one output. Maps to Actuator-state.

When Step 2 *did* run and its tool also flagged the defect, still write the
full finding and add "also flagged by `-Wimplicit-fallthrough`" (or whichever
check) to the **How to fix** section. Duplication with a tool is fine here;
silence is not.

When Step 2 did **not** run, additionally label the section "Unverified
supplement — generic static analysis unavailable," since nothing
cross-checked the rest of the file. Everything else on the generic-C++ list
stays out of scope regardless.

## Process

### Step 1 — Detect the target, and load its platform skill

1. `platformio.ini` — `board` / `platform` / `board_build.core`.
2. Source guards — `#if defined(ESP32)`, `defined(ARDUINO_ARCH_RP2040)`,
   `defined(__AVR__)`.
3. Neither present: **ask.** Step 2 cannot compile without the board, and a
   guess here produces wrong severity in Step 4 — an AVR-fatal `String` waved
   off as fine, or a harmless 32-bit `int` treated as an overflow risk.

**Then load the platform skill for that target, if one exists.** The Scope
table's chip-internals row names it — `avr-arduino` for AVR, `esp32-arduino`
for ESP32, `rp2040-arduino` for RP2040. That row marks the material as *not
carried here*; it does not mean the material is unwanted. Read the platform
skill now, before Steps 3–4, and apply it alongside this checklist.

Concretely: once the target is ESP32, read the `esp32-arduino` skill and the
reference files its pointers name. Defects like `ledcWrite()` addressing a pin rather than a
channel, a missing `IRAM_ATTR`, an NVS namespace over 15 characters, or a task
racing `loopTask` across two cores are invisible to this checklist and to any
compiler — they exist only in that skill. Skipping it silently drops a whole
defect class from the report.

On AVR the same is true and is easy to skip *because* AVR is this skill's
severity baseline: a `PROGMEM` table read with a plain `[]`, a `TCCR0B` write
that rescales `millis()`, a `PORTH |=` on a Mega that an ISR can lose, or a
`TIMSK1` bit enabled with no `ISR()` behind it all map to no row in
`references/checklist.md`. Read the `avr-arduino` skill once the target is
classic AVR.

No platform skill for the detected target — or the `arduino-platform` plugin
is not installed, which you can tell because the skill does not appear in the
available-skills listing: say so in the report, as the Scope table instructs,
and continue. Do not substitute a guess for the material it would have carried.

**Done when:** the target is identified as a specific part or board (or the
report states the assumption used in its place), the FQBN Step 2 needs is
known, **and** the matching platform skill has been loaded or its absence
recorded.

### Step 2 — Run generic static analysis, if available

Branch on the *tools present*, not only on the project files present — a
machine can have `pio` installed with no `platformio.ini`, or `arduino-cli`
installed with no core package for the detected board.

1. PlatformIO project (`platformio.ini` present) **and** `pio` installed: run
   `pio check` to completion — a slow run is still a completed one. Read its
   `check_tool` / `check_flags` (inline or via `extra_configs`) so the active
   checks are known, not re-derived.
2. `arduino-cli` installed: `arduino-cli compile --fqbn <fqbn> --warnings all`,
   with the FQBN from Step 1. Keep the size report it prints — Step 4 needs it.
3. `arduino-cli` installed but the build fails with a missing-platform error:
   the board's core package isn't installed. `arduino-cli core install
   arduino:avr` (or `esp32:esp32`, `rp2040:rp2040`) and retry once — this is a
   setup gap, not a reason to skip the step.
4. Neither installed: say so in the report — generic C++ correctness wasn't
   checked, and the review is a read of the source alone. A real coverage gap
   belongs in the report, not folded away. Suggest installing `arduino-cli`,
   which is a small download and makes every check above available.

Branch 4 counts as "Step 2 did not run" for the scope rule above.

**`--clean` is mandatory, and omitting it silently reports zero warnings.**
`arduino-cli` caches compiled objects. A sketch built once — by you a moment
ago, by an earlier review, by the IDE — recompiles from cache on every later
invocation and **re-emits none of its diagnostics**. The build succeeds, the
size report prints, and the warning list is empty because nothing was
recompiled, not because nothing is wrong. The gap is not small: a cached run
can report 0 warnings where `--clean` on the same source reports several,
including a `-Wtype-limits` marking an infinite loop.

```bash
arduino-cli compile --clean --fqbn <fqbn> --warnings all <sketch> 2>&1 \
  | grep -E "warning:|error:" | grep -v "/packages/"
```

The second `grep` drops the core's own warnings, which are not yours. Whatever
survives **is** the diagnostic list — transcribe each line's `file:line` and
flag name into the report. Report "0 diagnostics" only from a `--clean` run;
from a cached one it is an artifact, not a result. A `-Wtype-limits` on a loop
condition means an infinite loop you are about to describe as a duration.

**Done when:** the report carries either the diagnostic list described above
(or an explicit "0 sketch diagnostics" backed by the actual output), a
partial-substitute disclosure naming the compiler and flags used, or the
explicit no-tool disclosure.

**Reading the size report (branch 1 or 2):** the RAM percentage is *static
only* — globals and statics. It excludes heap and stack, and link-time
optimization may have deleted static data that is still present in the
source. Treat it as a floor, never as headroom. Sizing it properly is
`arduino-memory`.

Keep the report — it is the evidence for two Step 4 rows specifically: the
**Static-footprint** row (which globals own the bytes, and which the linker
dropped) and the **Flash-literal** row (`.data` size ≈ RAM spent on string
literals). Quote the measured numbers in those findings rather than
describing them qualitatively.

### Step 3 — Apply the universal checklist

Apply every category under "Universal checks" in `references/checklist.md` —
Rollover, ISR hygiene, Init-order, Blocking, API-misuse, Buffer-safety,
Actuator-state — against every reviewed file. These hold on any Arduino core, so
the Step 1 target does not change what to look for — only Step 4's severity.

**Done when:** every category has been checked against every file, not just
the first match per category.

### Step 4 — Apply the resource-class table

Apply the "Resource-class checks" table in `references/checklist.md`, using
the Step 1 target to pick the severity column. Target undetected: flag the
finding as target-dependent and state which assumption is being used, rather
than picking a column silently.

**Resolving a severity.** This rule governs **every** finding — Universal
checks as well as the resource table. Checklist severities are defaults, not
verdicts; Step 5 admits only `CRITICAL`, `WARNING`, `NOTE`. Start from the
default and move it by reachability and blast radius:

- **Down one level** when the path is unreachable, the symbol was dead-stripped,
  or the value is provably never read — state the evidence.
- **Up one level** when the instance is worse than the default anticipates:
  it fails in the field, corrupts memory, or leaves an actuator energized.
  A `WARNING-leaning` Stack-depth row describing a *guaranteed* overflow on
  the measured budget is a `CRITICAL`.
- Move **at most one level** without saying why at greater length.
- Never report the string "`X`-leaning" as the severity.

State the resolution in one clause whenever it isn't the default:
"WARNING-leaning → NOTE: `pulsePump()` is never called", or
"WARNING-leaning → CRITICAL: 1200 B of frames against 545 B of measured free
RAM."

**Masked by another defect.** When a finding is unreachable *only* because a
different CRITICAL blocks the path to it, keep its own severity and say so —
fixing the blocker exposes it immediately. Do not downgrade for dead-path in
that case.

**Done when:** every row has been checked and assigned one of the three
literal severities, or an explicit target-dependent flag.

### Step 5 — Write the review

One finding, one learning block:

```
### [SEVERITY] Short title — path/to/file.cpp:LINE

**What:** the exact issue at that location, one or two sentences.

**Why this matters:** the mechanism — what invariant breaks, why it compiles
and runs fine yet fails, under what condition it actually manifests (elapsed
time, board, input, load). Written for someone who knows C++ but not this
embedded quirk. This is what turns "fix this" into "understand this."

**How to fix:** a concrete corrected snippet or pattern name, shown as code
in the report — not applied to the file.

**Confidence:** high / medium / low, with a one-clause reason if not high.
```

SEVERITY is `CRITICAL` (fails in the field — rollover, ISR corruption),
`WARNING` (real bug, situational), or `NOTE` (worth knowing, low impact on
the detected target).

**Ordering within a severity.** "Most-severe-first" doesn't settle a report
with a dozen `CRITICAL`s. Break the tie by **time-to-failure on the detected
target**, soonest first: hangs on the first triggering event, then defects
that corrupt state within seconds of uptime, then hours, then days. A defect
that only manifests after a rollover period sorts last among its peers.

If more than ~10 findings share a severity, group them under a one-line
heading naming the shared mechanism and keep the four-part block for each —
don't drop the blocks, and don't collapse distinct mechanisms together.

**Done when:** every retained finding is written as a complete four-part
block, ordered most-severe-first and by time-to-failure within a severity,
and the report closes with one line stating the detected target (or
assumption), the Step 2 static-analysis outcome, the finding count by
severity, and that no files were modified.

### Step 6 — Verify, then present

- The reviewed files are unmodified, established by **either** method — a
  hash is always acceptable and needs no justification, so reach for it
  directly when the files sit outside the working directory or outside any
  repo. Record each file's size and hash (`shasum`) *before* reading and again
  at the end, and put the matching hash in the report. The `git status
  --short` / `git diff` route is equivalent when the files are tracked.
  Self-attestation ("I didn't call Edit") is not verification; a hash is.
- Every finding maps to a row in `references/checklist.md` by name — that
  mapping is what keeps generic C++ and guessed intent out of the report.
- Chip-internal detail stays inside the resource-class table's severity
  note; anything deeper becomes a one-line pointer to the matching platform
  skill.
- Each finding carries all four learning-block parts, and "Why this
  matters" states the mechanism — not a restatement of "What."
- Severity is `CRITICAL`, `WARNING`, or `NOTE`, ordered most severe first.
- The closing summary carries the four elements Step 5 defined.

**Done when:** every line above holds. Fix the *report*, never the code, and
recheck before presenting.
