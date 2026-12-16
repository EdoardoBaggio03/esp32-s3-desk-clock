---
name: esp32-arduino
description: Use when Arduino code targets an ESP32 and a chip-specific question has come up that arduino-core's per-target rows defer — pinning a FreeRTOS task to a core or sharing state across cores, IRAM_ATTR and what an ISR may touch while flash is busy, WiFi/BT coexistence starving loop(), a brownout reset that looks like a firmware crash, Preferences/NVS and partition tables, deep sleep with RTC memory retention, LEDC or RMT behind analogWrite, or an Arduino-ESP32 3.x API break that silently invalidates 2.x example code. Also for the Arduino-as-ESP-IDF-component boundary. Reach for it from arduino-code-review, arduino-memory, arduino-timing-and-scheduling or arduino-debugging whenever their ESP32 column says the depth lives in a platform skill.
---

# ESP32 Arduino

The ESP32 half of `arduino-core`'s per-target rows. Every section here answers a
question a core skill raised and deferred; none of them re-decides anything the
core skill already settled.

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

What this skill adds is the ESP32 *fact* those rules need on this chip: which
core a task runs on, what an ISR may touch, why a reset was a brownout, where a
byte actually lands. Facts below are verified against **Arduino-ESP32 core
3.3.2**; confirm against the installed core before relying on a signature.

Report what you find the way `arduino-code-review` does — name the mechanism and
why it fails, not just the rule.

## `loopTask` — your sketch is one task among many

`setup()` and `loop()` do not own the chip. The core starts them inside a
FreeRTOS task:

```
xTaskCreateUniversal(loopTask, "loopTask", 8192, NULL, 1, &loopTaskHandle, ARDUINO_RUNNING_CORE);
```

Four facts follow, and most ESP32 "it works on the bench" reports trace to one:

- **Priority 1, near the bottom.** WiFi, BT and the IDF event loop run *above*
  `loopTask`. When the radio is busy, your sketch is descheduled — a `loop()`
  that measured 2 ms idle can measure 40 ms with WiFi associated. Timing
  measured without the radio up is not the timing you will ship.
- **Stack is 8192 bytes by default**, set at task creation, not grown on demand.
  A large local array or deep recursion overflows the *task* stack while
  `ESP.getFreeHeap()` still reports hundreds of KB free — the heap is fine and
  the task is dead. Size it with `uxTaskGetStackHighWaterMark(NULL)`, and raise
  it via `CONFIG_ARDUINO_LOOP_STACK_SIZE` or by running the work in your own
  task with an explicit stack.
- **Pinned to `ARDUINO_RUNNING_CORE`** (core 1 on dual-core parts; core 0 hosts
  the radio stack). `xTaskCreatePinnedToCore(..., 0)` places work beside the
  WiFi task and will contend with it; core 1 is usually where application work
  belongs.
- **The Task Watchdog watches it.** Starve `loopTask` past the TWDT timeout
  (5 s by default) and the panic handler reboots the chip. `arduino-timing-and-scheduling`'s
  Blocking row names this; the reset it produces is `ESP_RST_TASK_WDT`.

**State shared between two tasks needs a real guard**, not `volatile`.
`volatile` prevents caching; it does not make a read-modify-write atomic, and on
a dual-core part the other task runs *simultaneously*, not merely interleaved.
Use a `portMUX_TYPE` critical section, a mutex, or a queue:

```cpp
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
portENTER_CRITICAL(&mux);      // portENTER_CRITICAL_ISR from an ISR
sharedTotal += sample;
portEXIT_CRITICAL(&mux);
```

A queue is usually better than a lock: it moves the value instead of sharing it.

## XIP — code lives in flash, and flash is not always readable

The ESP32 executes application code straight out of external flash (execute in
place). Whenever flash is *busy* — an NVS commit, an OTA write, a
`Preferences.putX`, SPIFFS/LittleFS activity — the cache is disabled and any
code or constant living in flash is briefly unreadable. Touch it then and the
chip panics with `Cache disabled but cached memory region accessed`.

An ISR can fire during exactly that window. So an ISR must be resident:

```cpp
void IRAM_ATTR onPulse() {        // handler forced into internal RAM
  pulseCount++;                   // DRAM/RTC data, not a flash constant
}
```

- **`IRAM_ATTR` on the handler**, and on anything it calls. A helper without it
  is still in flash.
- **Data it touches must be in RAM too** — a `const char*` string literal, a
  `PROGMEM`-style table, or a `F()` string is a flash address. Keep ISR data in
  ordinary globals (DRAM) or `RTC_DATA_ATTR`.
- **`Serial`, `String`, `malloc`, and anything logging** are out of an ISR here
  for the same reason they are on AVR, plus this one.
- **IRAM is a scarce budget** (~128 KB shared with the core). Every `IRAM_ATTR`
  spends it, and running out is a link-time failure, not a runtime one.

`arduino-code-review`'s ISR-hygiene check finds the *shape*; `IRAM_ATTR` is the
ESP32-specific requirement on top of it.

## Coexistence — the radio is a hard real-time peer

WiFi and Bluetooth share one 2.4 GHz radio and are scheduled by the IDF, above
your sketch. Consequences that read as sketch bugs:

- **Blocking `loop()` starves the stack**, causing disconnects, failed DHCP, and
  dropped BLE connections before it ever trips the watchdog.
- **BT and WiFi active together** halve effective airtime; classic BT plus WiFi
  is materially worse than BLE plus WiFi.
- **`WiFi.begin()` is asynchronous.** Association takes hundreds of ms to
  seconds; a `while (WiFi.status() != WL_CONNECTED) delay(500);` in `setup()` is
  a blocking wait that the TWDT may outlive on a bad AP.
- **Radio TX is the load that triggers brownout** — see below.

## Brownout — the most misdiagnosed ESP32 reset

TX bursts pull hundreds of milliamps. An underpowered supply, a thin USB cable,
or a 3.3 V regulator sized for idle current sags below the detector threshold and
the chip resets. It presents as a random crash correlated with WiFi activity, and
sends people hunting a firmware bug that does not exist.

Read the reset reason before reading code:

```cpp
#include <esp_system.h>
esp_reset_reason_t r = esp_reset_reason();   // ESP_RST_BROWNOUT, ESP_RST_TASK_WDT,
                                             // ESP_RST_PANIC, ESP_RST_DEEPSLEEP, ...
```

`ESP_RST_BROWNOUT` ends the firmware investigation — it is a power problem.
This is the ESP32 instance of `arduino-debugging`'s Step 1 hardware-vs-firmware
bisection, and the reason that step runs first.

## Arduino versus ESP-IDF

Arduino-ESP32 *is* an IDF component; the two are layers, not alternatives.

- **Sketch on the Arduino core** — the default. `loopTask` is created for you.
- **Arduino as a component inside an IDF project** — you own `app_main()`,
  and `loopTask` exists only if you start it. IDF APIs (`esp_timer`, `nvs_flash`,
  `driver/gpio.h`) are available directly and are often the better call.

Mixing is legal and normal: `esp_reset_reason()`, `portMUX_TYPE`,
`uxTaskGetStackHighWaterMark()` and `esp_sleep_*` are all IDF APIs used from a
plain sketch throughout this skill. What changes between the two setups is who
calls `app_main()` and whether `setup()`/`loop()` run at all — not which APIs
you may use.

When a project already sits on IDF, prefer the IDF API for anything the Arduino
layer only wraps (timers, GPIO, NVS): fewer layers, and the Arduino wrapper's
defaults stop surprising you.

## The two reference files — grep for the trigger, don't judge it

Both files carry defects that appear in ordinary-looking code and that nothing
else will catch. Decide by **searching the source for the symbols below**, not by
forming an impression of what the sketch is about:

| Read this | Whenever the source contains |
| --- | --- |
| `references/api-3x.md` | `ledc`, `timer`, `analogWrite`, `analogWriteResolution`, `dacWrite`, `hallRead` — or the code predates 2024 |
| `references/storage-and-sleep.md` | `Preferences`, `prefs.`, `nvs`, `SPIFFS`, `LittleFS`, `OTA`, `esp_sleep`, `esp_deep_sleep`, `RTC_DATA_ATTR`, `ps_malloc`, `heap_caps`, `getFreeHeap` |

One `grep -nE 'ledc|timer|analogWrite|Preferences|esp_sleep|RTC_DATA_ATTR|ps_malloc'`
over the sketch answers both rows. A hit means read the file — a sketch calling
`prefs.begin()` once has the same NVS namespace limit as one calling it fifty
times.

### Peripherals and 3.x API breaks

`analogWrite()` on ESP32 is not AVR PWM — it is a LEDC channel underneath, and
core 3.x changed the LEDC and timer APIs in ways that compile-break or silently
change behaviour in 2.x example code found online. `ledcWrite(0, duty)` is the
one to look for: it compiles under both majors and means a different pin in each.

### Storage, partitions and sleep

Where a byte lands, what survives a reset, and why a build that used to fit
suddenly reports "not enough space". The 15-character NVS namespace cap and
`RTC_DATA_ATTR` retention are the two that most often read as lost settings or a
counter that will not increment.

## Verification before calling it done

- The target is a specific ESP32 variant, not "ESP32" — S2, S3, C3 and C6 differ
  in core count, IRAM, radio and USB. Facts above assume the dual-core original
  unless stated; single-core parts (S2, C3) have no core-pinning decision to make.
- Any task created has a reasoned stack size, a chosen core, and a priority
  relative to `loopTask`'s 1 — all three stated, not defaulted.
- Every ISR and everything it calls is `IRAM_ATTR`, and the data it touches is
  in RAM.
- Cross-task shared state is behind a critical section, mutex or queue.
- A reset under investigation has its `esp_reset_reason()` read before any code
  is changed.
- API calls match the **installed** core's headers, checked rather than recalled.
