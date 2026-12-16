# Migrating a growing sketch out of `.ino`

## Before — one sketch folder, prototype-generation-dependent

```
MySketch/
  MySketch.ino     // setup(), loop(), plus a dozen helper functions
```

## After — `.ino` as a thin wrapper, real logic in `src/`

```
MySketch/
  MySketch.ino     // setup() { app.begin(); }  loop() { app.run(); }
  src/
    App.h
    App.cpp
```

`App.h`:

```cpp
#pragma once

class App {
 public:
  void begin();
  void run();
 private:
  unsigned long lastPoll_ = 0;
};
```

`App.cpp`:

```cpp
#include <Arduino.h>   // not automatic outside .ino — add it explicitly
#include "App.h"

void App::begin() {
  Serial.begin(115200);
}

void App::run() {
  if (millis() - lastPoll_ >= 100) {
    lastPoll_ = millis();
    // ...
  }
}
```

`MySketch.ino`:

```cpp
#include "src/App.h"

App app;

void setup() { app.begin(); }
void loop()  { app.run(); }
```

## Multi-module split, when one class isn't the right endpoint

A sketch with several named subsystems (its own comment banners usually mark
them) collapses badly into one `App`. Give each seam its own translation unit
and keep the shared state in exactly one owner:

```
Greenhouse/
  Greenhouse.ino      // setup() { app.begin(); }  loop() { app.run(); }
  src/
    Config.h          // pins, intervals, sizes — constants only, no storage
    Sensors.h/.cpp    // owns the readings; exposes latest() / update(now)
    Outputs.h/.cpp    // owns actuator state; exposes apply(const Readings&)
    Logging.h/.cpp    // owns the log buffer
    Storage.h/.cpp    // owns the EEPROM layout — both save and load, so the
                      // two can never disagree about addresses
    App.h/.cpp        // owns the scheduler; the only thing that knows the order
```

Sequencing that keeps the sketch building at every step:

1. Move constants to `Config.h` first — no behavior change, and it reveals
   which "constants" were actually mutable globals.
2. Move one subsystem at a time, leaf-first (the one that reads nothing else).
   Build after each.
3. Turn each moved global `static` inside its `.cpp` as you go. A global that
   *can't* become `static` is telling you it has more than one owner — resolve
   that before continuing, don't export it.
4. Move `setup()`/`loop()` bodies into `App` last.

State that several modules genuinely share goes in the owner's header as an
accessor, not in a `Globals.h`. A `Globals.h` recreates the single-namespace
problem you are migrating away from.

Points that matter in the move, not just the shape:

- `App.cpp` needs `#include <Arduino.h>` itself — the `.ino` file's implicit
  include doesn't extend to it.
- **Transitive C headers may not survive either.** A sketch calling `strcpy`,
  `malloc` or `sprintf` gets `<string.h>`, `<stdlib.h>` and `<stdio.h>`
  through `Arduino.h` today; that chain is a core implementation detail, not a
  guarantee. Add them explicitly to any `.cpp` that uses them, or the move
  fails on a different core version with errors that look unrelated to the
  refactor.
- Library includes travel with the code that uses them: `#include <EEPROM.h>`
  belongs in `Storage.cpp`, not left behind in the `.ino`.
- Real header guards (`#pragma once` or `#ifndef`) now do something, because
  `App.h` can be included from more than one real translation unit — unlike
  two `.ino` files, which were never separate translation units to guard
  between.
- No more auto-generated prototypes to fight — declare methods in the
  header, as normal C++.
- The Arduino IDE still opens and builds this layout (the `src/` subfolder
  convention is recognized since Arduino IDE 1.5+); PlatformIO builds it
  without any special configuration.
