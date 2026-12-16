---
name: arduino-toolchain
description: Use when configuring or debugging the Arduino build toolchain itself — platformio.ini anatomy (env inheritance, extra_configs, build_flags, lib_deps forms, board_build.core), running pio check / pio test, monitor filters, choosing an upload protocol, or translating between PlatformIO and arduino-cli. Not for Arduino-specific code defects (arduino-code-review) or the .ino preprocessor (arduino-sketch-structure).
---

# Arduino Toolchain

`platformio.ini` and `arduino-cli` configure the same underlying Arduino
cores and boards through different surfaces. Misreading either — especially
`[env]` inheritance and `lib_deps` version forms — produces build behavior
that looks like a code bug but is a config bug.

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
| Arduino-specific code defects (rollover, ISR hygiene, blocking) | Different layer — this skill is build configuration, not code | `arduino-code-review` |
| `.ino` preprocessor behavior | Separate concern even though it also affects the build | `arduino-sketch-structure` |
| Chip-specific board settings (partition tables, flash size, `board_fuses.*`, what a fuse or bootloader choice costs, `board_build.*` beyond `core`) | Needs per-chip depth | `avr-arduino` (use it on AVR) / `esp32-arduino` (use it on ESP32) / `rp2040-arduino` (use it on RP2040/RP2350) |
| Library packaging (`library.properties`/`library.json` as an author) | Authoring a library, not configuring a project that consumes one | `arduino-library-authoring` |
| Interpreting the build's RAM/flash percentage or `.map` file | This skill runs the build; budgeting the result is its own discipline | `arduino-memory` |

## `platformio.ini` anatomy

- **`[env:name]`** sections define one build target; **`[env]`** (no name)
  is the base section every named env inherits from unless it overrides a
  key. A key set in both wins with the named env's value — inheritance is
  per-key, not all-or-nothing.
- **`extra_configs = other.ini`** pulls in additional `.ini` files (secrets,
  a shared fleet of board configs) — list it as its own key; it does not
  change how the rest of inheritance resolves.
- **`build_flags`** appends compiler flags (`-D` defines, `-I` include
  paths, warning flags); **`build_unflags`** removes a flag the base `[env]`
  set, for one env that needs to differ. **`build_src_filter`** includes or
  excludes source subtrees from the build.
- **`lib_deps`** accepts several source forms in the same list: a registry
  name, a registry ID, a Git URL (optionally `#tag`/`#branch`/`#commit`), or
  a local path (`file://../mylib` or symlink). Version constraints on
  registry entries follow semver ranges (`^1.2.3` allows compatible
  updates) — pin exactly when reproducibility matters more than picking up
  fixes automatically.
- **`board_build.core`** matters most on RP2040, where it selects between
  the community `earlephilhower` core and the official Arduino Mbed core —
  they are not interchangeable; libraries and APIs assuming one can fail to
  build or behave differently on the other.
- **`pio check`** runs static analysis (`check_tool`, `check_flags`,
  `check_skip_packages` control which backend and how strict); this is the
  generic-C++ layer `arduino-code-review` explicitly defers to.
- **`pio test`** runs unit tests, either natively (fast, no hardware) or on
  the target itself (`test_framework = unity` is the common default) —
  native catches logic bugs quickly, on-target catches what only exists on
  real hardware.
- **`monitor_speed`** and **`monitor_filters`** shape `pio device monitor`
  output — e.g. `esp32_exception_decoder` turns a raw ESP32 backtrace into
  symbol names (see `arduino-debugging`), `time` timestamps each line,
  `colorize` and `send_on_enter` are UX conveniences.
- **`upload_protocol`** picks the tool that flashes the board — `esptool`
  for ESP32, `picotool`/UF2-drag-drop or SWD for RP2040, an `avrdude`
  programmer protocol for AVR — alongside `upload_port` and `upload_speed`.

Full field-by-field tables, plus the `arduino-cli` flag/config equivalent
for each PlatformIO concept above, are in `references/config-reference.md`.

## Common failure diagnostics

- **A key set in `[env]` isn't taking effect in one env** — check whether
  that env's own section redefines the same key; the named env always wins,
  even if the override looks accidental (e.g. inherited from a copy-pasted
  block).
- **A dependency resolves to the wrong version** — check whether `lib_deps`
  mixes a loose semver range with a pinned Git tag elsewhere for the same
  library; PlatformIO does not merge them, the entry present wins.
- **Upload fails after working yesterday** — `upload_protocol`/`upload_port`
  drift is the first suspect (a different board enumerated on a different
  port, or a protocol that assumes a bootloader mode the board isn't in).
- **`pio check` reports nothing you expect** — read the resolved
  `check_tool`/`check_flags` for that env first (Step 2 of
  `arduino-code-review`); a quiet run is often a disabled or misconfigured
  backend, not a clean codebase.

## Verification before calling it done

- The env inheritance actually resolves the way intended — check the
  merged config (`pio project config` for the effective values) rather than
  reading `[env]` and `[env:name]` separately and assuming the merge.
- Every `lib_deps` entry has a deliberate version form (pinned vs. ranged),
  not whatever the registry search page suggested.
- `board_build.core` (RP2040) or platform/board fields match the actual
  hardware attached, not copy-pasted from a different project.

**Done when** the config change achieves the intended build/upload/test
behavior and the diagnostic that motivated it (if any) is resolved, not just
silenced.
