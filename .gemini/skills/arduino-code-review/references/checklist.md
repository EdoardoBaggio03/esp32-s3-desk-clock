# Arduino-specific defect checklist

Patterns to look for during Steps 3–4 of the review process, with the
reasoning behind each. Seven named mechanisms hold on every core (Universal
checks); seven more recalibrate by resource class (Resource-class checks). A
finding earns its place in the report by mapping to one of these fourteen —
this file is that mapping's single source of truth. Draw on the reasoning
below for the "learning block"; don't just cite the rule, explain the
mechanism.

## Ownership — what this file may repeat, and what it must not

This file **names** each mechanism, explains why it fails, and shows the
minimal corrected snippet. It does not teach technique. Each row below has one
owning skill; when a finding needs more than a name and a snippet, point there
rather than reproducing it, so the two never drift apart.

| Concern | Owned by | This file's job |
| --- | --- | --- |
| Buffer safety, Int-width, Actuator-state, Init-order, API-misuse | **this skill** — no other owner | full mechanism + snippet |
| Writing a safe ISR; debounce; schedulers; blocking costs; loop period | `arduino-timing-and-scheduling` | detect and flag; point for the pattern |
| `F()`/`PROGMEM` technique; RAM/flash budgeting; peak stack; free region | `arduino-memory` | size the *severity*; point for the budget |
| `Arduino.h` macros; `.ino` preprocessor; file organization; dead symbols | `arduino-sketch-structure` | flag the instance; point for the list |
| EEPROM capacity/layout budget | `arduino-memory` | — (the `write` vs `update` **API** is this skill's) |

This file names each mechanism and shows the minimal corrected snippet — it
doesn't teach the full discipline behind the fix. For a Rollover, ISR
hygiene, or Blocking finding, the constructive pattern (a real state
machine, a cooperative scheduler, an ISR-driven timer) lives in
`arduino-timing-and-scheduling`. For a Resource-class finding, the
budgeting technique (where a literal actually needs to live, how to read
the build's size report) lives in `arduino-memory`.

## Universal checks

These hold on every Arduino core (AVR, ESP32, RP2040, SAMD, ...) because they
follow from the Arduino API and runtime model itself, not from chip resources.

### Rollover — `millis()` / `micros()` timing wraparound

`millis()` and `micros()` return `unsigned long`, which is 32-bit on every
Arduino core including AVR. Both wrap: `millis()` after ~49.7 days
(2^32 ms), `micros()` after ~71.6 minutes (2^32 µs) — far more likely to be
hit in a running system, and easy to miss because it "only happens after the
demo."

**Bad — breaks at the wrap boundary:**
```cpp
unsigned long deadline = start + timeout;
if (millis() > deadline) { ... }   // breaks when start+timeout overflows
                                     // past 0 while millis() hasn't wrapped yet
```

**Good — unsigned subtraction wraps correctly by construction:**
```cpp
if (millis() - start >= timeout) { ... }
```

*Why the fix works:* unsigned arithmetic is modular. `millis() - start`
computes the correct elapsed duration even when `millis()` has wrapped past
`start`, because the subtraction wraps the same way the clock did. Comparing
absolute timestamps (`now > deadline`) has no such property — it silently
breaks for one full rollover period.

**The storage type is a separate defect from the comparison form,** and it is
the more severe of the two. Every variable holding a `millis()`/`micros()`
value must be `unsigned long`/`uint32_t`. Two ways it goes wrong, both
`CRITICAL` on their own:

- **Signed** (`long`, `int32_t`): once uptime passes 2^31 ms the assignment is
  a signed overflow — UB, which the compiler may optimize against — and any
  arithmetic on it before an unsigned comparison converts unexpectedly. A
  signed deadline typically fails **permanently at ~24.9 days**, half the
  rollover period anyone is watching for, and the behavior never recovers.
- **Narrower than 32-bit — and this one is target-dependent, so resolve it
  against the detected target before reporting anything.** `unsigned int` is
  **16-bit on AVR** and **32-bit on ESP32/RP2040/SAMD**:
  - *AVR:* the assignment truncates to the low 16 bits and the value wraps
    every **65.5 seconds** instead of every 49.7 days. `CRITICAL`. Harmless
    only while nothing reads it — a trap for whoever adds the rate-limiter it
    looks designed for.
  - *32-bit targets:* `unsigned int` is the same width as `unsigned long`.
    **This is not a defect at all** — do not report it. Flagging a 65.5 s wrap
    on a 32-bit target is carrying an AVR fact onto hardware where it is
    false, which is a worse failure than missing it.

  Same for `uint16_t`, which is 16-bit everywhere and always wrong for a
  `millis()` value. The rule is: check the width **on this target**, not the
  spelling of the type.

Also check for: `micros()` used for anything longer than a few minutes without
accounting for its much shorter wrap period, and a timestamp sampled more than
once in a block that should describe a single instant (call `millis()` once
into a local `now`).

### ISR hygiene

**Bad:**
```cpp
int counter;                      // not volatile — read in loop(), written in ISR
void onPulse() {                  // ISR
  counter++;
  Serial.println("pulse");        // blocking call inside an ISR
  delay(1);                       // delay() depends on interrupts; never call in an ISR
}
```

**Good:**
```cpp
volatile int counter;
void onPulse() {                  // ISR — do the minimum, then leave
  counter++;
}
// in loop():
noInterrupts();
int snapshot = counter;
interrupts();
```

*Why this matters:*
- **`volatile` is required**, not stylistic. Without it, the compiler is free
  to cache the variable in a register in `loop()` and never re-read the
  value the ISR wrote — code that looks correct and passes review can loop
  forever on a stale value once optimization is enabled. This is a classic
  "worked in debug, hung in release" bug.
- **ISRs must be short.** They block all other interrupts on AVR until they
  return, so flag any `delay()`, `Serial`/blocking I/O, `malloc`/`String`, or
  bus transaction inside one. Two precise mechanisms, because "deadlock" is
  the wrong word for both: `delay()` in an ISR **never returns** (it is built
  on the timer0 interrupt it is blocking), while `Serial.print()` **busy-waits
  and silently steals `millis()` time** — the AVR core polls `UDRE0` when
  interrupts are off, so it completes, just slowly and at the clock's expense.
  The rules for *writing* a safe ISR, and the flag/debounce patterns that
  replace this code, are `arduino-timing-and-scheduling`'s.
- **Multi-byte `volatile` reads aren't atomic**, especially on 8-bit AVR: a
  `volatile uint32_t` can be read half-updated if the ISR fires mid-read.
  Guard multi-byte shared state when reading it outside the ISR — on AVR with
  `ATOMIC_BLOCK` from `util/atomic.h`, which is preferred over a bare
  `noInterrupts()/interrupts()` pair because that pair does not nest. The
  mechanism is `arduino-timing-and-scheduling`'s; `avr-arduino` has the AVR
  specifics.

### Init-order — static initialization order

**Bad:**
```cpp
class SensorLogger {
 public:
  SensorLogger() { startTime = millis(); }   // millis() isn't live yet
  unsigned long startTime;
};
SensorLogger logger;   // global object — constructed before setup()
void setup() { Serial.begin(115200); }
```

**Good:**
```cpp
class SensorLogger {
 public:
  void begin() { startTime = millis(); }     // called explicitly from setup()
  unsigned long startTime;
};
SensorLogger logger;
void setup() { Serial.begin(115200); logger.begin(); }
```

*Why this matters:* global/static object constructors run during C++ runtime
startup, **before** the Arduino runtime's own `init()` has configured the
timer interrupt that backs `millis()`/`micros()`, and before `setup()` has run
`Serial.begin()`. Anything hardware- or timing-dependent in a global
constructor either reads garbage (`millis()` returns 0 or an undefined value)
or silently does nothing (`Serial` calls before `begin()`). This is why
Arduino libraries universally use a `begin()` method instead of doing setup
work in the constructor — flag any global object whose constructor calls
`millis()`, `micros()`, touches `Serial`, or calls a peripheral `begin()`.

### Blocking — non-yielding `loop()`

**Bad:**
```cpp
void loop() {
  while (digitalRead(BUTTON_PIN) == LOW) {}  // busy-wait, blocks everything
  doWork();
  delay(1000);                                // nothing else runs for a full second
}
```

**Good:**
```cpp
void loop() {
  static unsigned long lastRun = 0;
  if (digitalRead(BUTTON_PIN) == HIGH && millis() - lastRun >= 1000) {
    lastRun = millis();
    doWork();
  }
}
```

*Why this matters:* `loop()` is the only place most sketch logic runs, so
anything that blocks inside it blocks *everything else* — other sensors,
serial commands, any other millis()-based state machine in the same sketch.
On ESP32 specifically this is worse than "unresponsive": `loop()` runs as a
FreeRTOS task, and starving it past the Task Watchdog timeout (5s by default)
triggers a watchdog panic and reset; sustained blocking can also starve the
WiFi/BT stack's own tasks and cause disconnects. Flag long `delay()` calls,
busy-wait polling loops, and blocking library calls (full-screen display
redraws, synchronous HTTP requests) sitting in the hot path of `loop()`.

### API-misuse — ignored Arduino API return values

**Bad:**
```cpp
Wire.beginTransmission(addr);
Wire.write(reg);
Wire.endTransmission();                 // status code discarded
Wire.requestFrom(addr, 2);
int val = Wire.read() << 8 | Wire.read();  // no check that 2 bytes arrived
```

**Good:**
```cpp
Wire.beginTransmission(addr);
Wire.write(reg);
uint8_t status = Wire.endTransmission();
if (status != 0) { /* handle NACK / bus error explicitly */ }
if (Wire.requestFrom(addr, (uint8_t)2) == 2) {
  int val = Wire.read() << 8 | Wire.read();
}
```

*Why this matters:* `Wire.endTransmission()` returns a real status code (0 =
success; 1–4 cover buffer overflow, NACK on address/data, and other bus
errors). Ignoring it means a disconnected sensor, a bad pull-up, or a bus
lockup produces stale or garbage data instead of a detectable error — exactly
the failure mode that shows up as "the sensor sometimes reads nonsense" days
later. Similarly, `Wire.read()` without checking `Wire.available()` /
the return of `requestFrom()` can return -1 (aliased to `0xFF` in a `uint8_t`
read) on a failed transaction, which looks like a plausible sensor value
rather than an obvious error.

Also check for:

- `while (!Serial) {}` on boards without native USB CDC (classic AVR
  Uno/Nano/Mega) — `Serial` is truthy immediately on those boards, so this is
  usually copied from ESP32/SAMD/Leonardo example code and is harmless there
  but can hang forever if ported to the wrong board.
- Missing `analogReadResolution()` before assuming a resolution other than the
  core's default — 10-bit on AVR **and on the RP2040 arduino-pico core despite
  12-bit hardware**, 12-bit on ESP32. The default does not follow the chip.
- `pinMode()` omitted or set to the wrong direction before the first
  `digitalWrite()`/`digitalRead()`. On AVR, `digitalWrite(HIGH)` on a pin left
  as `INPUT` enables the internal pull-up instead of driving the pin — the
  output silently never actuates.
- **`analogWrite()` on a pin with no PWM channel.** It degrades to a plain
  `digitalWrite()` thresholded at 128. Uno PWM pins are D3, D5, D6, D9, D10,
  D11 — `LED_BUILTIN` (D13) is *not* one of them.
- **`EEPROM.write()` where `EEPROM.update()` is meant.** `write` maps to
  `eeprom_write_byte`, which burns a cycle unconditionally; only `update`
  read-compares first. `write` also busy-waits ~3.4 ms per byte on AVR, so a
  save loop is a blocking call with no `delay()` in sight — count it in the
  Blocking check too.
- **`delayMicroseconds()` above 16383.** The argument is `unsigned int` and the
  16 MHz path does `us <<= 2`, so it wraps: `delayMicroseconds(50000)` waits
  ~847 µs, not 50 ms. It does not clamp and does not warn.
- **Any function-like macro given a side-effecting argument.** `abs`, `min`,
  `max` and friends are `#define`s in `Arduino.h`, not functions, so
  `abs(i++)` substitutes the argument more than once and increments `i` twice
  — unsequenced-modification UB. Flag it; the complete macro list, the
  unparenthesized-user-macro precedence hazard, and how to verify an expansion
  live in `arduino-sketch-structure`.
- **`map()` given float arguments.** It is `long map(long, long, long, long,
  long)` — float bounds are truncated and the whole computation is integer,
  advertising a precision the call cannot deliver.

### Buffer-safety — fixed-size buffers, indices, and pointer lifetime

The characteristic embedded-C defect, and the one with the worst consequences
on a microcontroller: there is no MMU and no MPU, so an overrun does not
fault. It silently rewrites whatever the linker happened to place next.

**Bad:**
```cpp
struct Reading { float temp; unsigned long ts; char tag[8]; };
Reading history[20];
int count = 0;

char *describe() {
  char tmp[32];
  sprintf(tmp, "dev=%s", deviceName.c_str());   // no length bound
  return tmp;                                    // pointer to a dead frame
}

void record() {
  strcpy(history[count].tag, "greenhouse");      // 11 bytes into 8
  count++;
  if (count > 20) count = 0;                     // writes history[20] first
}
```

**Good:**
```cpp
void describe(char *out, size_t n) {
  snprintf(out, n, "dev=%s", deviceName.c_str());  // caller owns the storage
}

void record() {
  strlcpy(history[count].tag, "greenhs", sizeof history[count].tag);
  if (++count >= 20) count = 0;                    // >=, and before the write
}
```

*Why this matters:*
- **`strcpy`/`strcat`/`sprintf` have no bound.** `sprintf` into a fixed buffer
  is unbounded by construction — its output length depends on the *arguments*,
  so a buffer that fits today overflows when a name is loaded from EEPROM
  tomorrow. Use `snprintf`/`strlcpy`/`strlcat`, and size against
  `sizeof buf`, never a repeated literal.
- **Ring-buffer wrap checks are off-by-one magnets.** `> SIZE` instead of
  `>= SIZE`, or the check placed after the write instead of before it, writes
  exactly one element past the end — rarely enough to crash, always enough to
  corrupt the neighbouring symbol.
- **Returning a pointer to a local is undefined behaviour**, and the symptom
  is unpredictable — often a blank line rather than the garbage you'd expect,
  because the compiler may return `NULL` outright. Report the defect without
  promising a specific output.
- **An unchecked allocation is a write to address 0.** `malloc`/`new` return
  `NULL` on a full heap, and on AVR address 0 is a CPU register rather than
  unmapped memory — so there is no crash. The firmware just starts computing
  wrong values.
- **A buffer filled from an external source may have no terminator.** Blank
  EEPROM and un-received serial both read as all-`0xFF`/uninitialized; passing
  such a buffer to `strlen`/`String`/`Serial.println` reads until it happens
  to find a zero.

Also check for: a local buffer large enough to matter against the target's
stack budget (a `char[128]` on a 2 KB part is a Stack-depth finding too), and
an index or length accumulator whose type can wrap before the buffer fills.

### Actuator-state — an output that can be left energized

Firmware that drives a relay, pump, heater, solenoid or motor has a failure
mode ordinary software doesn't: the wrong state persists in the physical
world after the code that set it is gone.

**Bad:**
```cpp
switch (mode) {
  case 0:
    analogWrite(FAN_PIN, 0);      // no break — falls through
  case 1:
    digitalWrite(PUMP_PIN, HIGH); // mode 0 silently starts the pump
    break;
}

digitalWrite(PUMP_PIN, HIGH);
delay(3000);                      // a reset here leaves the pump on forever
digitalWrite(PUMP_PIN, LOW);
```

**Good:**
```cpp
switch (mode) {
  case 0: analogWrite(FAN_PIN, 0); break;   // every case terminated
  case 1: digitalWrite(PUMP_PIN, HIGH); break;
}

// turn-off owned by a deadline the main loop re-evaluates, so it survives
// any path that doesn't reach the straight-line statement:
if (pumping && millis() - pumpStart >= PUMP_MS) { digitalWrite(PUMP_PIN, LOW); pumping = false; }
```

*Why this matters:* an unbroken `switch` case, a turn-off reachable only on a
straight-line path, or two writers racing for one pin all produce an output
stuck in the energized state. Nothing crashes and no log records it. Check
that every actuator has a reachable off-path that does not depend on the
happy path completing, that `setup()` defines a safe boot state for each
output pin, and that exactly one piece of code owns each pin. Report these
even when the compiler also flagged them (`-Wimplicit-fallthrough`) — see
"Two classes that are always in scope" in `SKILL.md`.

## Resource-class checks

Same bug shape, but whether it's a real problem depends on the target's
resource budget. Use the platform detected in Step 1 to pick severity from
this table; if undetected, say so and flag as target-dependent rather than
guessing.

| Mechanism | Check | AVR (8-bit, ~2 KB RAM) | ESP32 / RP2040 (32-bit, 256 KB+ RAM) |
| --- | --- | --- | --- |
| Int-width | `int`-typed arithmetic — **overflow** (`analogRead() * gain`, a loop bound above 32767) **and truncation** (`analogRead()/1023*100` evaluating as integer division before a float assignment; a narrower type silently capping a counter) | **CRITICAL-leaning** — `int` is 16-bit, overflows past 32767, and integer division truncates before any float conversion on the left | **NOTE-leaning** — `int` is 32-bit, but the truncation half applies on every target |
| Float-numeric | `float` used as a counter or accumulator, or compared with `==` | **NOTE-leaning** — 24-bit mantissa: `+= 1.0` becomes a no-op past 2^24 and an unbounded accumulator freezes; exact equality between two *computed* floats is a dead branch. Comparing against a value only ever assigned literally (e.g. `== 0.0` on a counter reset to `0`) is exact and **correct** — don't flag it | **NOTE-leaning** — identical; `float` is 32-bit on every Arduino core |
| String/heap | `String` concatenation in `loop()` | **CRITICAL-leaning** — fragments a ~2 KB heap until allocation fails | **NOTE-leaning** — usually tolerable with hundreds of KB free, but still flag if in a genuinely hot path |
| Flash-literal | Missing `F()` / `PROGMEM` on string literals | **WARNING-leaning** — RAM is the scarce resource | **NOTE-leaning** — rarely needed |
| Static-footprint | Oversized, duplicated, or **never-read** global arrays/tables/buffers; a large struct whose fields are write-only | **WARNING-leaning** — one table can be 10%+ of total RAM; a dead one is pure loss | **NOTE-leaning** — measure before caring |
| Volatile-atomicity | Multi-byte `volatile` shared with an ISR | **WARNING** — needs `ATOMIC_BLOCK`, see ISR hygiene above | **NOTE** — naturally atomic at 32 bits for simple loads/stores, but compound read-modify-write still isn't |
| Stack-depth | Recursive functions / deep call nesting | **WARNING-leaning** — small stack, collides with heap easily | **NOTE-leaning** — much larger stack budget |

#### Int-width, applied to loop bounds — check this explicitly

The Int-width row's highest-consequence form is easy to walk past, because the
loop looks ordinary and the defect is in the *type*, not the code:

```cpp
for (int i = 0; i < 40000; i++) { sum += analogRead(PIN); }
```

On AVR `int` is 16-bit and maxes at **32767**, so `i < 40000` can never be
false: `i` wraps negative and the loop **never exits**. This is not a slow
loop or a wrong sum — it is a permanent hang, and reporting it as a duration
("~4.2 s of blocking") is worse than missing it entirely.

Check every loop bound and every accumulator that gates an exit condition
against its counter's type: `int` ≤ 32767, `unsigned int` ≤ 65535,
`int8_t`/`uint8_t` ≤ 127/255. The compiler names it directly —
`-Wtype-limits: comparison is always true` — so a Step 2 run that reports that
warning has found an infinite loop, not a style nit. The same check catches
`if (byteVar == 256)`, which is always *false* and silently deletes the branch.

For each row: state the pattern found, state the severity given the detected
target (or both branches if undetected), and explain *why* the resource
budget changes the verdict — not just that it does. E.g. "on this AVR target
with ~2 KB of RAM, three `String` concatenations per `loop()` iteration will
fragment the heap within minutes of uptime; the same code on the ESP32 target
detected here has ~300 KB free and would take considerably longer to become a
problem, if it ever does — still worth avoiding in a hot path, but not
urgent."

If a chip-specific hazard from this table needs more depth than "flag and
size the severity" — e.g. exactly how ESP32's `IRAM_ATTR` requirement
interacts with an ISR touching flash, RP2040's XIP flash-access-during-ISR
hazard, or which AVR timer `millis()` already owns — that belongs in the
`avr-arduino` / `esp32-arduino` / `rp2040-arduino` platform skill, not here.
All three exist — load the matching one and apply it; note in the finding
where the deeper detail came from rather than reproducing it.
