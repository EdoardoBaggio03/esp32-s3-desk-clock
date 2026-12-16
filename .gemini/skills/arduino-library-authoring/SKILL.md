---
name: arduino-library-authoring
description: Use when packaging Arduino code as a reusable library — writing library.properties or library.json, laying out src/ (including per-architecture subfolders), keywords.txt for IDE highlighting, examples/ conventions, versioning against the Arduino Library Manager index, declaring dependencies, or choosing header-only versus compiled distribution on constrained targets. Not for judging or selecting someone else's library to depend on, or for configuring how a project consumes one via lib_deps (arduino-toolchain).
---

# Arduino Library Authoring

A library's metadata files aren't documentation — they're what the Arduino
IDE's Library Manager, the `#include` resolver, and dependency declarations
actually parse. Getting them wrong doesn't fail loudly; it produces a
library that compiles for the author and silently fails to appear, update,
or resolve dependencies for anyone else.

## Board first — not required here

This skill is board-independent: `library.properties`, `library.json` and
`keywords.txt` are parsed identically regardless of target, so none of
`avr-arduino` / `esp32-arduino` / `rp2040-arduino` needs loading first —
deliberately, not by omission. Per-architecture `src/` subfolders are covered
below and need no platform skill to reason about.

## Scope

| Out of scope | Why | Goes to |
| --- | --- | --- |
| Judging or selecting a third-party library to depend on | Consumer's decision, not the author's | Not covered by this skill set — say so rather than improvising criteria |
| Configuring `lib_deps` to consume a library in a project | Consumer-side toolchain concern | `arduino-toolchain` |
| Generic C++ header/ODR hygiene | Not library-format-specific | general C++ practice |

## Metadata: `library.properties` vs `library.json`

`library.properties` is the format the Arduino IDE and Library Manager
index read; `library.json` is PlatformIO's, with a richer schema (more
flexible dependency version constraints, multiple maintainers). A library
targeting both ecosystems ships both files at the repo root — PlatformIO
reads `library.json` if present, falling back to `library.properties`.
Field-by-field tables for both are in `references/metadata.md`.

The two fields most worth getting right on the first pass:

- **`name`** must be unique across the Library Manager index and must
  **exactly** match what any dependent library's `depends` field lists —
  a mismatched case or spacing silently breaks the dependency resolution
  rather than erroring.
- **`version`** must be valid semver and bumped on every published change —
  the Library Manager index refreshes from Git tags/releases periodically,
  not on every commit; an unbumped version means users see no update at
  all, not a stale one.

## `src/` layout, including per-architecture code

Flat is the default: `src/MyLib.h` + `src/MyLib.cpp`. When behavior
genuinely differs by core, the Arduino build system recognizes
per-architecture subfolders — `src/avr/`, `src/esp32/`, etc. — compiled only
for a matching target, selected via the `architectures` field in
`library.properties`. Prefer this over `#ifdef` forests inside one file
when the divergence is large (register-level code, not just a few
constants) — it keeps each core's code independently readable and
compilable in isolation.

## `keywords.txt`

Tab-separated, three keyword classes plus literals: `KEYWORD1` (classes,
datatypes), `KEYWORD2` (methods, functions), `KEYWORD3` (structures),
`LITERAL1` (constants). This file affects **only** IDE syntax highlighting
and Library Manager listing quality — it has no effect on compilation, so a
missing or wrong entry never shows up as a build error, only as a library
that "looks unfinished" in the IDE. Exact format in `references/metadata.md`.

## `examples/` conventions

Each example lives in its own folder whose name matches its `.ino` file:
`examples/Blink/Blink.ino`. This exact match is what populates the IDE's
File → Examples submenu for the library — a mismatched folder/file name
means the example silently doesn't appear there, even though it still
compiles standalone.

## Declaring dependencies

`library.properties`' `depends` field is a comma-separated list of exact
`name` values from the depended-on libraries — no version constraint
expressiveness beyond "this name, whatever version is installed."
`library.json`'s `dependencies` array allows the same version-range forms
covered in `arduino-toolchain`'s `lib_deps` reference (semver ranges, Git
refs) — use it when the library needs a minimum version of a dependency to
function, not just its presence.

## Header-only versus compiled distribution

Header-only (`.h`-only, everything `inline` or templated) simplifies
distribution — no separate compilation step, trivially portable — but every
translation unit that includes it re-instantiates non-`inline` symbols,
which is an ODR violation risk once a project has more than one `.cpp`
including it (a `.ino` sketch is a single translation unit, which hides this
until code moves to `src/*.cpp` — see `arduino-sketch-structure`), and it
adds to each translation unit's compile time, felt more on constrained
targets' slower toolchains. Compiled (`.cpp` + `.h`) avoids both, at the
cost of an explicit build step. To measure which choice actually costs what on
a given target rather than reasoning about it in the abstract, see
`arduino-memory`'s build size report.

## Verification before calling it done

- `library.properties`/`library.json` `name` matches exactly what any
  dependent library's `depends`/`dependencies` entry expects — checked by
  string comparison, not by eye.
- `version` was bumped for this change and is valid semver.
- Every `examples/<Name>/<Name>.ino` folder/file name pair matches exactly.
- `keywords.txt` entries use tabs (not spaces) and the correct `KEYWORD`/
  `LITERAL` class for each identifier.
- The header-only-vs-compiled choice was made deliberately for the target
  resource class, not defaulted to whichever was less setup work.

**Done when** the library installs, resolves its dependencies, and shows its
examples correctly from a clean install of the published metadata — not just
from the author's own already-configured environment.
