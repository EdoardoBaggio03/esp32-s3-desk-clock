# Arduino-ESP32 3.x API breaks

Core 3.0 moved to ESP-IDF 5.1 and rewrote the LEDC and timer APIs. Most ESP32
tutorials, forum answers and library examples predate it, so 2.x code is the
default thing you will be handed. Signatures below are read from **core 3.3.2**
headers (`cores/esp32/esp32-hal-ledc.h`, `esp32-hal-timer.h`, `esp32-hal.h`).

Two failure shapes:

- **Compile break** — obvious, cheap. The signature changed arity or types.
- **Silent behaviour change** — expensive. It still compiles and does something
  different.

## LEDC — channels became pins

2.x addressed a *channel* and bound a pin to it. 3.x addresses the **pin**; the
channel is allocated for you.

| 2.x | 3.x |
| --- | --- |
| `ledcSetup(ch, freq, res)` | `ledcAttach(pin, freq, resolution)` |
| `ledcAttachPin(pin, ch)` | — folded into `ledcAttach` |
| `ledcWrite(ch, duty)` | `ledcWrite(pin, duty)` |
| `ledcDetachPin(pin)` | `ledcDetach(pin)` |
| `ledcRead(ch)` | `ledcRead(pin)` |
| — | `ledcAttachChannel(pin, freq, res, channel)` when you need a specific channel |
| — | `ledcWriteChannel(channel, duty)` |

```cpp
// 3.x
ledcAttach(FAN_PIN, 25000, 10);      // 25 kHz, 10-bit
ledcWrite(FAN_PIN, 512);             // pin, not channel
```

**The dangerous case is `ledcWrite`.** `ledcWrite(0, 512)` compiles under both:
2.x writes to *channel 0*, 3.x writes to *GPIO 0*. Same call, different pin, no
diagnostic. Any surviving `ledcWrite` with a small integer first argument is
suspect — check whether it means a channel.

`ledcChangeFrequency(pin, freq, resolution)` also takes a pin now.

## `analogWrite` — a LEDC wrapper, not AVR PWM

```cpp
void analogWrite(uint8_t pin, int value);
void analogWriteFrequency(uint8_t pin, uint32_t freq);
void analogWriteResolution(uint8_t pin, uint8_t bits);
```

- It **consumes a LEDC channel** on first use for that pin. LEDC channels are
  finite (8 or 16 depending on variant); a sketch calling `analogWrite` on many
  pins can exhaust them, and the failure is a silent no-op on the last pins.
- **`analogWriteResolution` takes a pin in 3.x.** In 2.x it was global. A 2.x
  call `analogWriteResolution(12)` compiles in 3.x as `pin=12, bits=<garbage>`
  only if the arity happens to match — check every call site.
- Default is 8-bit at ~1 kHz. Writing 255 is full scale at 8-bit; after raising
  resolution to 12-bit, 255 is ~6% duty. Resolution changes rescale duty
  silently.
- It shares the LEDC peripheral with any explicit `ledcAttach` — mixing both on
  one pin fights over the same channel.

## Timers — frequency, not prescaler

2.x took a timer number and an 80 MHz-clock divider. 3.x takes the frequency you
want and returns a handle.

| 2.x | 3.x |
| --- | --- |
| `timerBegin(num, divider, countUp)` | `timerBegin(frequency)` → `hw_timer_t*` |
| `timerAttachInterrupt(t, fn, edge)` | `timerAttachInterrupt(t, fn)` — no edge argument |
| `timerAlarmWrite(t, val, autoreload)` + `timerAlarmEnable(t)` | `timerAlarm(t, alarm_value, autoreload, reload_count)` |

```cpp
// 3.x — 1 MHz tick, alarm every 1000 ticks = 1 ms
hw_timer_t *t = timerBegin(1000000);
timerAttachInterrupt(t, &onTick);
timerAlarm(t, 1000, true, 0);
```

The handler still needs `IRAM_ATTR` and the shared-state rules from `SKILL.md`.

## Removed and renamed

- **`hallRead()` is gone** — the hall sensor was removed in 3.x. Code calling it
  will not compile.
- **`adcAttachPin()` is gone**; `analogRead` attaches on demand.
- **`analogReadResolution(bits)`** stayed global (ADC side), unlike its
  `analogWrite` counterpart — the asymmetry is easy to misread.
- **SPIFFS is deprecated** in favour of LittleFS; `SPIFFS.h` still builds but
  new work should use `LittleFS.h`.
- **`WiFiClientSecure`** certificate/session APIs shifted with the IDF 5 mbedTLS
  bump; verify against the installed core rather than a 2.x snippet.

## RMT — when LEDC is the wrong peripheral

LEDC produces a duty cycle. RMT produces an **exact pulse sequence** with
100 ns-class resolution, in hardware, without CPU involvement per edge. Reach for
RMT for WS2812/NeoPixel timing, IR send/receive, and any protocol where an
interrupt-driven bit-bang would jitter under radio load — which, given
`loopTask`'s priority, it will.

In practice use a library that wraps RMT rather than the driver directly; the
point for a review is recognising that a bit-banged WS2812 or IR routine on ESP32
is a *peripheral choice* defect, not a timing-loop defect. `arduino-timing-and-scheduling`'s
"hardware timer interrupt" row lands here on this chip.

## Detecting the core version in source

```cpp
#include <core_version.h>
#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
  ledcAttach(pin, freq, res);
#else
  ledcSetup(ch, freq, res);
  ledcAttachPin(pin, ch);
#endif
```

Worth adding to a library that must span both; worth removing from an
application that has settled on one.
