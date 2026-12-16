# Crash diagnosis reference

## ESP32 reset reasons

`esp_reset_reason()` (ESP-IDF, available under Arduino-ESP32 too) returns
one of a fixed set of causes. Read it at the top of `setup()` and log it —
otherwise a watchdog reset and a brownout reset both just look like "the
board restarted."

| Reason | Meaning |
| --- | --- |
| `ESP_RST_POWERON` | Normal power-on |
| `ESP_RST_EXT` | External reset pin pulled |
| `ESP_RST_SW` | Software-triggered (`ESP.restart()` or similar) |
| `ESP_RST_PANIC` | Firmware exception (the backtrace below applies) |
| `ESP_RST_INT_WDT` | Interrupt watchdog — an ISR ran too long |
| `ESP_RST_TASK_WDT` | Task watchdog — a task (often `loopTask`) starved past the timeout; see `arduino-timing-and-scheduling`'s blocking discipline |
| `ESP_RST_WDT` | Other watchdog |
| `ESP_RST_DEEPSLEEP` | Woke from deep sleep — not a crash |
| `ESP_RST_BROWNOUT` | Supply voltage dropped below the brownout threshold — check the power rail under load, not the code, first |
| `ESP_RST_SDIO` | SDIO reset |

```cpp
void setup() {
  Serial.begin(115200);
  Serial.printf("reset reason: %d\n", esp_reset_reason());
}
```

## Decoding a backtrace by hand

```
Backtrace: 0x400d1234:0x3ffb1e80 0x400d5678:0x3ffb1ea0
```

```sh
xtensa-esp32-elf-addr2line -e .pio/build/esp32dev/firmware.elf 0x400d1234
```

Run each address through `addr2line` to get `file:line`. The PlatformIO
`esp32_exception_decoder` monitor filter does this automatically against
the matching `.elf` as the crash prints, which is why it's worth enabling
by default during bring-up (see `arduino-toolchain`).

## GDB over Picoprobe / JTAG (generic shape)

```sh
openocd -f interface/picoprobe.cfg -f target/rp2040.cfg &
arm-none-eabi-gdb firmware.elf \
  -ex "target remote localhost:3333" \
  -ex "monitor reset halt" \
  -ex "break loop" \
  -ex "continue"
```

The interface/target config files are chip- and probe-specific — this is
the session shape, not a copy-paste-ready command for every board. Once
connected, normal GDB commands apply: `break`, `watch`, `step`, `bt`,
`print`. Chip-specific OpenOCD configuration (SWD pinout, flash driver)
belongs in the matching `esp32-arduino`/`rp2040-arduino` platform skill.

**Classic AVR has no SWD and nothing here applies to it.** On-chip debug is
debugWIRE over the reset pin, enabled by the `DWEN` fuse — which disables ISP
until the debug session turns it back off, and needs an Atmel-ICE or similar.
That trade, and how to recover a board stuck with `DWEN` programmed, is in
`avr-arduino`'s fuse reference. In practice AVR debugging is Steps 1–3, not
Step 4.
