# PlatformIO ↔ arduino-cli reference

## `[env]` inheritance

```ini
[env]
monitor_speed = 115200
build_flags = -D COMMON_FLAG

[env:esp32dev]
platform = espressif32
board = esp32dev
framework = arduino
build_flags = ${env.build_flags} -D ESP32_TARGET   ; extend, don't replace

[env:uno]
platform = atmelavr
board = uno
framework = arduino
build_unflags = -D COMMON_FLAG                       ; opt this env out
```

`${env.build_flags}` explicitly includes the base value — omitting it means
the named env's `build_flags` *replaces* the base value for that key, it
does not merge automatically. This is the most common source of "the flag I
set in `[env]` isn't showing up in one target."

## `extra_configs`

```ini
[platformio]
extra_configs = secrets.ini, boards/*.ini
```

Merged in before the rest of the file is evaluated; keys defined there
participate in the same inheritance rules as if written inline. Common use:
keeping Wi-Fi credentials or board-fleet variants out of the main file (and
out of version control, via `.gitignore` on `secrets.ini`).

## `lib_deps` source forms

```ini
lib_deps =
  bblanchon/ArduinoJson @ ^6.21.0        ; registry name + semver range
  adafruit/Adafruit BusIO @ 1.14.5       ; registry name, pinned
  https://github.com/user/repo.git#v2.0.0 ; Git URL pinned to a tag
  file://../local-lib                     ; local path, e.g. vendored fork
```

`^6.21.0` allows any compatible update PlatformIO's registry considers
non-breaking; pin exactly (`1.14.5`, a Git tag, or a commit hash) when a
reproducible build matters more than picking up upstream fixes silently.

## `arduino-cli` equivalents

| PlatformIO concept | `arduino-cli` equivalent |
| --- | --- |
| `platform` + `board` | `--fqbn <vendor>:<arch>:<board>[:options]` |
| `build_flags` | `--build-property "compiler.cpp.extra_flags=..."` |
| `lib_deps` | `arduino-cli lib install "<name>@<version>"` (registry), or manual clone into the sketchbook `libraries/` for Git/local sources |
| `monitor_speed` | `arduino-cli monitor -p <port> --config baudrate=<speed>` |
| `upload_protocol` / `upload_port` | `arduino-cli upload -p <port> --fqbn <fqbn>` (protocol implied by the FQBN/board definition) |
| `pio check` | No direct equivalent — run a standalone `cppcheck`/`clang-tidy` invocation against `arduino-cli compile --show-properties` output, or use PlatformIO for this step even in an otherwise arduino-cli workflow |
| Global settings (`~/.platformio`) | `arduino-cli.yaml` (`arduino-cli config init` to generate one) |

## `board_build.core` (RP2040)

```ini
[env:pico]
platform = raspberrypi
board = pico
framework = arduino
board_build.core = earlephilhower   ; community core: setup1()/loop1(), PIO access
; board_build.core = arduino        ; official Arduino Mbed OS core — different API surface
```

Code and libraries written against one core's specific APIs (e.g.
`earlephilhower`'s second-core entry points) are not guaranteed to build,
let alone behave the same, against the other — check which core a library's
examples target before assuming portability.

## Monitor filters

```ini
monitor_filters = esp32_exception_decoder, time, colorize
```

`esp32_exception_decoder` turns a raw backtrace address dump into
function/file/line names using the build's `.elf` — see `arduino-debugging`
for reading the decoded output. `time` and `colorize` are presentation only.
