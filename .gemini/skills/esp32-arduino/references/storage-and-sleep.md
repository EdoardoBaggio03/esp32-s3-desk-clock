# Storage, partitions and sleep

Where a byte actually lands on ESP32, and what survives a reset. This is the
chip-specific layer under `arduino-memory`'s budgeting — that skill sizes RAM and
flash; this one says which flash region, and which RAM survives sleep.

## Flash is partitioned — "not enough space" is usually a partition, not a build

An ESP32 image is a **partition table**, not one flat region. A default 4 MB
layout gives roughly:

| Partition | Typical size | Holds |
| --- | --- | --- |
| `nvs` | 20 KB | `Preferences`, WiFi credentials the stack stores itself |
| `otadata` | 8 KB | which OTA slot is active |
| `app0` | ~1.25 MB | your firmware |
| `app1` | ~1.25 MB | the OTA target — **half your flash, reserved** |
| `spiffs`/`littlefs` | remainder | filesystem |

Consequences a size report alone will not explain:

- **A 4 MB chip gives ~1.25 MB for the sketch**, because OTA reserves a second
  identical slot. "24% of 1310720" in a build report is a *partition* figure.
- **A sketch that no longer fits** is often fixed by selecting a scheme with no
  OTA slot (`Huge APP`) rather than by shrinking code — a menu choice
  (`board_build.partitions` in PlatformIO, Tools → Partition Scheme in the IDE).
- **Changing the scheme moves NVS**, which can orphan stored `Preferences`.
- **Flash chip size and configured size can disagree.** A board with 16 MB
  configured as 4 MB silently wastes 12 MB.

## NVS and `Preferences`

`Preferences` is a thin wrapper over NVS, a key–value store in the `nvs`
partition with wear levelling.

- **Namespace and key names cap at 15 characters.** Longer names fail — a
  namespace like `"weathernode-config-v2"` (21) does not open, and reads return
  the default you passed, so the sketch looks like it lost its settings rather
  than like it failed. Keys silently misbehave the same way.
- **`begin(name, readOnly)` then `end()`.** Leaving a namespace open holds a
  handle; opening in a loop without closing leaks them.
- **Writes are erase-before-write with wear levelling**, so a `put` per `loop()`
  is a wear problem the same way `EEPROM.write` is on AVR — the mechanism differs,
  the fix is identical: write on change, not on schedule. `arduino-code-review`'s
  API-misuse row owns the defect; the NVS mechanics are here.
- **`putX` returns the bytes written** — 0 means the write failed (full
  partition, bad namespace). It is routinely discarded.
- **A full `nvs` partition** returns errors on every write until erased. WiFi
  credentials the stack stores itself share this space.
- **The same key written repeatedly with the same value** still costs a cycle
  unless you read-compare first.

## Deep sleep and what survives it

Deep sleep powers down the CPUs and most RAM. On wake, execution restarts at
`setup()` — it is a reset, not a resume.

| Memory | Survives deep sleep | Notes |
| --- | --- | --- |
| Ordinary globals (DRAM) | **No** | Re-initialised from flash on wake |
| `RTC_DATA_ATTR` variables | **Yes** | RTC slow memory, ~8 KB, survives deep sleep; lost on power cycle or EXT reset |
| `RTC_NOINIT_ATTR` | **Yes**, uninitialised | Survives deep sleep *and* most resets |
| NVS / filesystem | Yes | It is flash |

```cpp
RTC_DATA_ATTR int bootCount = 0;      // persists across deep sleep

void setup() {
  bootCount++;                        // reads the retained value
  esp_sleep_wakeup_cause_t why = esp_sleep_get_wakeup_cause();
  esp_sleep_enable_timer_wakeup(30ULL * 1000000ULL);   // microseconds
  esp_deep_sleep_start();             // does not return
}
```

- **`esp_deep_sleep_start()` never returns.** Code after it is unreachable — a
  dead-code finding `arduino-sketch-structure` will flag without knowing why.
- **The timer argument is microseconds** in a `uint64_t`. A 32-bit expression
  overflows at ~71 minutes: `60*60*1000000` in `int` is wrong; suffix `ULL`.
- **Wake source must be enabled before sleeping**, or the chip sleeps forever.
- **Light sleep** *does* resume in place and keeps DRAM — a different mechanism
  with different rules.
- **Pin state during sleep** needs `gpio_hold_en()` / RTC GPIO handling, or
  outputs float and actuators can twitch on the way down.

## Heap types — not all RAM is equal

`arduino-memory` treats the heap as one pool. On ESP32 it is several, and the
distinction matters when an allocation fails while free heap looks healthy:

- **Internal DRAM** — the default, fastest, DMA-capable. What `malloc` prefers.
- **PSRAM/SPIRAM** — external, megabytes, present only on `-WROVER`-class parts
  and only if enabled in the build. Allocate with `ps_malloc()` or via
  `heap_caps_malloc(size, MALLOC_CAP_SPIRAM)`. **Not DMA-capable** for most
  peripherals — a buffer handed to DMA must be internal.
- **IRAM** — instruction RAM, spent by `IRAM_ATTR` (see `SKILL.md`).

```cpp
ESP.getFreeHeap();          // internal, the number that usually matters
ESP.getMinFreeHeap();       // low-water mark — the one that reveals a leak
ESP.getPsramSize();         // 0 when PSRAM is absent or not enabled
heap_caps_get_free_size(MALLOC_CAP_DMA);
```

The useful diagnostic is `getMinFreeHeap()`: a steadily falling low-water mark is
a leak, and a healthy instantaneous `getFreeHeap()` hides it. **Largest free
block** matters more than total free for fragmentation —
`heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)` — because a 20 KB allocation
fails against 100 KB free spread over 4 KB holes.
