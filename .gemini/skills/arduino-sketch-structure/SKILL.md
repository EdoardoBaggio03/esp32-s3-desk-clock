---
name: arduino-sketch-structure
description: Use when a growing .ino sketch shows a preprocessor-shaped symptom — "was not declared in this scope" for a function that's clearly defined below it, behavior that depends on which .ino file's code runs first, or a build that only breaks after splitting one sketch into several .ino files. Also for Arduino.h's function-like macros (abs/min/max/constrain/round/sq) misfiring on side-effecting arguments, and for deciding whether to keep growing a sketch in .ino files or move it into src/*.cpp — including the large single-file case, judged on coupling rather than file count. Not for PlatformIO/arduino-cli build configuration (arduino-toolchain) or redistributable library layout (arduino-library-authoring).
---

# Arduino Sketch Structure

The `.ino` file isn't C++ as the compiler sees it — the Arduino build system
rewrites it first. That rewrite is invisible until it breaks, and every way
it breaks is a Arduino-specific quirk no generic C++ knowledge predicts.

## Board first — not required here

This skill is board-independent: the `.ino` preprocessor, `Arduino.h`'s macros
and file organisation behave the same on every core, so none of
`avr-arduino` / `esp32-arduino` / `rp2040-arduino` needs loading first —
deliberately, not by omission. The one thing that *does* vary is the **core
version** (prototype insertion point, the macro list) — verify those against
the installed core, per the sections below.

## Scope

| Out of scope | Why | Goes to |
| --- | --- | --- |
| `platformio.ini` / `arduino-cli` build configuration | Different layer — this skill is about what the `.ino` preprocessor does before the compiler ever runs | `arduino-toolchain` |
| `library.properties`, `src/` layout for a redistributable library | Structuring code for reuse by others, not for one sketch | `arduino-library-authoring` |
| Generic C++ file/header organization *style* — naming, header ordering, formatting | Not `.ino`-specific | general C++ practice |
| RAM/flash cost of anything — heap leaks, `malloc` sizing, `F()`/`PROGMEM`, stack depth | A byte budget is a different axis from a file layout | `arduino-memory` |
| `millis()` rollover, blocking `delay()`, ISR semantics (`volatile`, atomicity, debounce) | Runtime behavior, not source organization | `arduino-timing-and-scheduling` |
| Buffer overflows, off-by-one indexing, unchecked allocation results | Correctness of a write, not where the code lives | `arduino-code-review` |
| Business logic — whether an algorithm or threshold is *right* | Not decidable without guessing intent | Not delegated — not judged |

**Dead symbols are the boundary case, and they belong here.** A global nothing reads,
a function nothing calls, a struct field nothing consumes — report these as *unused
symbols*, which is structural evidence for migration trigger 2. Do **not** cost them in
bytes or call them leaks; "`sineTable` is never read" is this skill's finding, "that is
256 bytes of SRAM" is `arduino-memory`'s.

Report them **from the source, whether or not the linker keeps them**. LTO routinely
strips a written-but-never-read global, so it is absent from the binary while still
present in the code a maintainer has to read — and it returns the moment anything reads
it. "Absent from the artifact" is not "not a finding"; say that the linker dropped it and
move on.

**Encapsulation and dead code are in scope, not generic C++.** Migration
trigger 2 below turns on whether the sketch needs `static` file-scope privacy,
which cannot be assessed without counting mutable globals and finding the
symbols nothing reads. Dead code, write-only globals and unused functions are
therefore structural evidence this skill must gather — report them as inputs to
the stay-or-move decision. What routes away is *styling* advice about how the
resulting files should look.

**Reading the coupling table onto the triggers.** The table's rows are the
evidence; the triggers are the verdict. The mapping is direct: the globals row
landing in *Move* **is** trigger 2 (that is what "needs real translation-unit
boundaries" means in practice), and the lines row landing in *Move* **is**
trigger 4. Count the globals and the lines, then read the triggers off the
table rather than judging them separately.

**If the caller asks for severities on structural findings, give them.** The
routing to `arduino-code-review` concerns which skill owns a *defect class*,
not what output format the user is allowed to request.

## What the `.ino` preprocessor actually does

Before compiling, the Arduino build system:

1. **Concatenates every `.ino` file in the sketch folder into one
   translation unit**, in **alphabetical filename order** — not creation
   order, not the order they appear in the IDE's tabs. A `Sensors.ino`
   sorts before a `Main.ino`; if `Main.ino` was written assuming it's read
   first, that assumption is simply wrong.
2. **Inserts `#include <Arduino.h>`** at the top of that concatenated file
   automatically. `.cpp` files get no such insertion — split code out of
   `.ino` into a `.cpp` and lose this include, and `millis`/`Serial`/etc.
   stop being declared with no other change to the code.
3. **Auto-generates forward declarations** (prototypes) for every function
   it finds defined in the sketch. **Where they land is toolchain-version
   dependent, and this matters — verify it with `--preprocess` rather than
   assuming.** The legacy ctags-based preprocessor inserted them after the
   last `#include`; `arduino-cli` 1.x inserts them immediately **before the
   first function definition**, which means `#define`s, `struct`/`enum`
   declarations and globals written above the first function are all safely
   *ahead* of the prototype block. This is the step that breaks in specific,
   recognizable ways:
   - A function using a type declared *below the first function definition*
     gets a prototype inserted before that type exists — "does not name a
     type" for a perfectly normal function. **Largely obsolete on
     `arduino-cli` 1.x**, since types are nearly always declared at the top;
     still live on older IDE toolchains and still worth a glance when the
     error text matches.
   - A function with a default argument gets a prototype without it
     silently duplicating (or, in some toolchain versions, conflicting
     with) the default — "default argument given for parameter N" from a
     prototype you never wrote.
   - A function whose definition is wrapped in `#ifdef`/`#endif` can get a
     prototype generated outside that guard, so the prototype exists even
     when the definition doesn't.

None of this happens in a `.cpp` file compiled normally — there is no
implicit prototype generation, no forced include, no concatenation. It is
unique to how the Arduino IDE / `arduino-cli` treat `.ino`.

**Seeing the rewrite — run this, don't reason about it.** Whenever the task
touches declaration order or trigger 1, `arduino-cli compile --preprocess
<sketch>` is **required**, not advisory: it prints the concatenated,
prototype-injected translation unit to stdout, which is the actual input the
compiler sees. The placement rules below are toolchain-version dependent, so
"the rules are stable enough" is not an acceptable substitute — one command
replaces the assumption with the fact. (`--show-properties` gives the build path if you want the
intermediate on disk instead.) Diff it against the source when a
declaration-order symptom is suspected: find where the generated prototype
block actually landed in *this* toolchain's output, and its position relative
to the type declarations above it is usually the whole answer.

## Macros: `Arduino.h` redefines names C++ programmers expect to be functions

The other half of "the `.ino` isn't what the compiler sees." `Arduino.h`
defines these as **function-like macros**, not functions:

```cpp
// arithmetic — argument substituted 2-3× each
#define abs(x)             ((x)>0?(x):-(x))
#define min(a,b)           ((a)<(b)?(a):(b))
#define max(a,b)           ((a)>(b)?(a):(b))
#define constrain(a,lo,hi) ((a)<(lo)?(lo):((a)>(hi)?(hi):(a)))
#define round(x)           ((x)>=0?(long)((x)+0.5):(long)((x)-0.5))
#define sq(x)              ((x)*(x))
#define radians(deg)       ((deg)*DEG_TO_RAD)
#define degrees(rad)       ((rad)*RAD_TO_DEG)
// bit/byte manipulation — the ones people forget are macros
#define lowByte(w)         ((uint8_t) ((w) & 0xff))
#define highByte(w)        ((uint8_t) ((w) >> 8))
#define bitRead(v, b)      (((v) >> (b)) & 0x01)
#define bitSet(v, b)       ((v) |= (1UL << (b)))
#define bitClear(v, b)     ((v) &= ~(1UL << (b)))
#define bitWrite(v, b, bv) ((bv) ? bitSet(v, b) : bitClear(v, b))
#define bit(b)             (1UL << (b))
```

That is the complete list for AVR core 1.8.x — **fifteen names**, not the six
arithmetic ones people remember. `bitWrite(buf[i++], 3, 1)` expands `i++`
through `bitSet`/`bitClear` and is the same defect as `abs(i++)`. Confirm
against the installed core rather than this list when it matters:
`grep -nE '^#define [a-z]+\(' $(arduino-cli config get directories.data)/packages/arduino/hardware/avr/*/cores/arduino/Arduino.h`

Two consequences, neither predicted by generic C++ knowledge — in standard
C++ every one of these is a real function or template:

- **The argument is evaluated more than once.** `abs(i++)` expands to
  `((i++)>0?(i++):-(i++))`, incrementing `i` twice per call, with no sequence
  point between them — unsequenced-modification UB. Any argument with a side
  effect (`i++`, a function call, a volatile read) is a defect. `sq(x++)` and
  `constrain(read(), lo, hi)` fail the same way.
- **They defeat overload resolution and `std::` equivalents.** `min(a, b)`
  with mixed types silently picks whichever branch the ternary yields rather
  than a common type, and `std::min` won't compile while the macro is in
  scope.

Fixes: hoist the side effect out (`i++; v = abs(i);`), or `#undef` the macro
and use the `<algorithm>` / `<cstdlib>` version.

User macros in the sketch have the ordinary C hazards, and they are worth
checking because a sketch is exactly where unparenthesized ones survive:

```cpp
#define HALF(x) x / 2      // HALF(255 - 40)  ->  255 - 40 / 2  ->  235, not 107
#define HALF(x) ((x) / 2)  // parenthesize the parameter and the whole body
```

## Symptom → mechanism

| Symptom | Mechanism |
| --- | --- |
| "was not declared in this scope" for a function clearly defined lower in the same file | Not actually — check whether it's the *auto-generated* prototype failing, not the real definition; usually a type-ordering or `#ifdef` case above |
| Behavior differs depending on which `.ino` file "runs first" | Alphabetical concatenation order, not file-creation or tab order |
| Code worked in `.ino`, breaks with the same errors after moving to `.cpp` | Lost the implicit `#include <Arduino.h>` — add it explicitly |
| A function overload or default-argument error appears only in `.ino`, never in a standalone `.cpp` test | Auto-generated prototype interacting badly with the real declaration |
| Duplicate-definition-shaped errors across multiple `.ino` files | All `.ino` files are one translation unit — there's no per-file boundary for include guards or `static` to work against, unlike separate `.cpp` files |

## When to stay in `.ino`, when to move to `src/`

"Small" is not a file count. A single 400-line `.ino` with thirty mutable
globals is past this boundary; four 40-line `.ino` files with no shared state
are not. Judge on **coupling**, then size, then file count:

| Signal | Stay | Move |
| --- | --- | --- |
| Mutable file-scope globals | under ~10 | more, or any shared with an ISR |
| Total sketch lines | under ~200 | over ~300 |
| `.ino` files | 1 | 2+ where load order matters |
| Functions reaching into each other's state | few, one direction | most functions read and write the same globals |

Move to explicit `src/*.cpp` + `.h` — as PlatformIO projects already do —
when **either** trigger 1 fires **or** two of triggers 2–4 do:

1. **Auto-prototype generation has already produced one of the symptoms
   above.** Decisive on its own: the workaround is to write the prototype
   yourself, which means you've already opted back into normal C++ and should
   finish the move.
2. **The project needs real translation-unit boundaries** — `static`
   file-scope privacy, include guards that actually guard something, or
   independently compiled objects. This is the trigger that fires for a large
   single-file sketch, and it carries the most weight of the three below.
3. **The project is already on PlatformIO**, which supports `src/` and
   `include/` natively — the `.ino` conveniences buy nothing there and only
   add the failure modes above. An observation more than a criterion; it
   lowers the cost of moving rather than raising the need.
4. **The sketch is over ~300 lines with subsystems that already have names**
   — comment banners separating sensors/outputs/logging/storage are the
   author telling you where the translation-unit seams belong.

Splitting into several `.ino` files instead is almost always the wrong middle
step: all `.ino` files are concatenated into **one** translation unit, so it
buys no encapsulation — `static` still has nothing to act against — while
introducing alphabetical load-order dependence that the single file didn't
have. Recommend it only when the files are genuinely independent.

A `.ino` can stay as a thin wrapper (`setup()`/`loop()` calling into `src/`)
even after the real logic moves out — see `references/migration.md` for the
concrete split.

## Verification before calling it done

Applies to any task — the first four are answerable by reading, so an
analysis or read-only review satisfies them without touching the sketch:

- Every function called before its point of definition either relies on
  auto-generated prototypes correctly (no default args, no type-ordering
  issue, no `#ifdef`-guarded definition) or has an explicit, hand-written
  prototype instead of hoping the generator gets it right.
- No `Arduino.h` function-like macro is called with a side-effecting
  argument — all fifteen, not just the arithmetic six: `abs`, `min`, `max`,
  `constrain`, `round`, `sq`, `radians`, `degrees`, `lowByte`, `highByte`,
  `bitRead`, `bitSet`, `bitClear`, `bitWrite`, `bit`. Every user `#define`
  with a parameter parenthesizes both the parameter and the body.
- The stay-or-move decision has been made against the coupling table above,
  and stated with which triggers fired — not left implicit.
- Multi-`.ino`-file projects don't rely on alphabetical load order for
  correctness — shared state is initialized in `setup()`, not by
  file-concatenation side effects.

If a migration was actually performed, additionally:

- Any file moved from `.ino` to `.cpp` has `#include <Arduino.h>` added
  explicitly, **plus** the C headers it had been getting transitively —
  `<string.h>` for `strcpy`/`strlen`, `<stdlib.h>` for `malloc`,
  `<stdio.h>` for `sprintf`. Those arrive via `Arduino.h` today but that is
  not guaranteed to survive the move.
- The sketch still builds: `arduino-cli compile --fqbn <fqbn>`.

**Done when** the sketch's structure has been judged against the coupling
table and either matches a supported shape (small, low-coupling `.ino`; or
migrated to `src/`) or carries an explicit recommendation to move, with the
triggers named. A read-only analysis that names the verdict and its evidence
is complete — performing the migration is not required to close this out.
