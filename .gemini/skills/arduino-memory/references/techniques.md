# Memory budgeting techniques

Concrete commands and code for the table in `SKILL.md`.

## Getting a size report

Either front-end prints RAM and flash totals at the end of a build. Use
whichever the project already has:

```bash
# PlatformIO project
pio run                      # -> .pio/build/<env>/firmware.elf (+ .map)

# arduino-cli (any sketch, no project file needed)
#   --clean matters: a cached rebuild emits no compiler diagnostics at all,
#   so a warning-free log from a warm cache means nothing.
arduino-cli compile --clean --fqbn arduino:avr:uno --output-dir ./build MySketch
#   -> ./build/MySketch.ino.elf
```

If neither is installed, install one — that is a five-minute fix, and every
number below comes from the build it produces. Don't try to reconstruct the
build by invoking `avr-g++` by hand; the flag set is long, easy to get subtly
wrong, and a hand build that omits `-ffunction-sections -fdata-sections
-Wl,--gc-sections` reports numbers larger than the real firmware.

## `F()` / `PROGMEM` / `pgm_read_*`

On AVR the linker script places `.rodata` **inside the `.data` segment**, and
the startup routine `__do_copy_data` copies that whole segment from flash into
SRAM before `main()` runs. That is the entire mechanism: a string literal
costs its bytes twice — once in flash, once in RAM for the life of the program
— and it shows up under `.data` in `avr-size -A`, not under any `.rodata`
line. `F()` and `PROGMEM` opt a literal out of that copy.

Which one to reach for depends on the consumer, not on taste: **`F()` works
only where a `Print` method (`Serial.print`, `lcd.print`) accepts the
`__FlashStringHelper*` it produces.** Anything else — a format string for
`sprintf`, a table you index, a literal you `strcpy` — needs `PROGMEM` plus an
explicit `pgm_read_*` / `strcpy_P` / `snprintf_P` read.

```cpp
// Bad on AVR: every literal below is copied into RAM at startup.
const char *errors[] = { "timeout", "bad checksum", "no ack" };

// Good: literals live in flash; F() wraps a single string for Print
// functions, PROGMEM + pgm_read_* handles an array of them.
Serial.println(F("timeout"));

const char errTimeout[]  PROGMEM = "timeout";
const char errChecksum[] PROGMEM = "bad checksum";
const char errNoAck[]    PROGMEM = "no ack";
const char *const errors[] PROGMEM = { errTimeout, errChecksum, errNoAck };

char buf[16];
strcpy_P(buf, (char *)pgm_read_ptr(&errors[i]));
```

That last line needs **two** reads — one for the pointer, one for the
characters — and getting it wrong is silent. `avr-arduino` owns that rule.

On ESP32/RP2040 the plain `const char *errors[] = {...}` version already
places the literals in flash — `F()`/`PROGMEM` compiles there too (useful for
code shared with AVR) but isn't the thing making the difference.

## Free-RAM check (AVR)

The practical way to see the squeeze, and the one to reach for first:

```cpp
extern unsigned int __heap_start;
extern void *__brkval;

int freeRam() {
  int v;
  return (int)&v - (__brkval == 0
    ? (int)&__heap_start
    : (int)__brkval);
}
```

Call it from a debug path during development, not in the shipped hot path —
it's a diagnostic, not a runtime guard. Print it at the top of `loop()` for a
few minutes: a **shrinking** number is a leak or fragmentation, and a small or
negative one is the stack/heap collision itself.

**It overstates usable heap by `__malloc_margin` (128 B on AVR)** — it
measures raw distance to `__brkval` and subtracts nothing. Treat a reading
under ~200 bytes as already failing.

## Estimating stack without a board

`freeRam()` needs running hardware. When you only have the source, three things
account for nearly all of the stack on a hobby sketch — read them off the code
rather than the binary:

- **Large locals on the deepest call chain.** A `char buf[128]` inside a
  function called from `loop()` is 128 bytes live for as long as that call
  runs. Add up the big ones that can be live at the same time.
- **Recursion depth.** A literal argument (`countdown(200)`) is checkable right
  now: 200 frames of whatever that function's locals cost. A depth that depends
  on runtime input is the unbounded case — size it for the worst input, not the
  typical one.
- **The worst ISR that can land on top.** Any enabled interrupt can fire at the
  deepest point. Budget **~20 B for a bare flag-setting ISR, 40–60 B for one
  that calls into a library** (`Print`, `Wire`, `String`).

Compare the total against the free region from `SKILL.md`, minus
`__malloc_margin`, minus peak heap. This is an estimate, and saying so is
fine — "roughly 300 B of stack against 545 B free, before heap" is a usable
answer; "cannot check without hardware" is not. Quote the numbers this sketch
produced, not a remembered example.

## Finding what owns the size

When the total is tight, get the per-symbol breakdown:

```bash
# AVR
avr-size -C --mcu=atmega328p firmware.elf     # section summary
avr-nm --size-sort -C firmware.elf            # per symbol, largest last

# ESP32 / RP2040 — same tools, different prefix
xtensa-esp32-elf-size  /  riscv32-esp-elf-size  /  arm-none-eabi-size
```

`pio run -t size` gives a component-level breakdown on PlatformIO, and
`.pio/build/<env>/firmware.map` can be grepped for a symbol name to find which
library pulled it in — useful when one dependency is suspected of bloating the
build.

**A symbol you expected and cannot find is a finding, not an absence of risk.**
Arduino AVR builds with `-flto -ffunction-sections -fdata-sections
-Wl,--gc-sections`, so a global that is written but never read, or a function
made unreachable by a bug elsewhere, vanishes from the binary while remaining
in the source. Both directions bite: the report *understates* what the source
demands (fix the unrelated bug and the cost reappears), and a table you were
about to move to `PROGMEM` may already cost nothing.

## FreeRTOS task stack headroom (ESP32/RP2040)

```cpp
void slowSensorTask(void *pvParameters) {
  for (;;) {
    readSlowSensorBlocking();
    vTaskDelay(pdMS_TO_TICKS(100));
    // during development, not in shipped hot path:
    Serial.println(uxTaskGetStackHighWaterMark(nullptr));
  }
}
```

A high-water mark close to zero means the stack size passed to
`xTaskCreate()` needs to grow — see `arduino-timing-and-scheduling` for
where that call is made.
