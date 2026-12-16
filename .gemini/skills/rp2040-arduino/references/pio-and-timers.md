# PIO, DMA and the timers everything divides

Read when the sketch assembles its own PIO program, uses a library that quietly
claims one, or reaches past `millis()` for timing. Counts below are from the
pico-SDK bundled with arduino-pico 5.6.1.

## The budget

| Resource | RP2040 | RP2350 |
| --- | --- | --- |
| PIO blocks | 2 | 3 |
| State machines per block | 4 | 4 |
| Instruction slots per block | 32 | 32 |
| DMA channels | 12 | 16 |
| PWM slices (× 2 channels) | 8 | 12 |
| Microsecond timers (4 alarms each) | 1 | 2 |

Instruction memory is the constraint people forget: four state machines share
**32 instructions per block**, so two moderately sized programs can fill a block
while three of its state machines sit idle. `PIOProgram` deduplicates — a second
`Servo` reuses the first one's loaded program and only claims a state machine.

## Writing your own PIO program

Most sketches never do — `tone()`, `Servo`, `SerialPIO`, `I2S` and the NeoPixel
libraries all ship theirs. If you are editing a `.pio` file: PlatformIO
recompiles it automatically, the Arduino IDE does **not** (run `pioasm -o c-sdk
in.pio out.pio.h` and commit the header). A stale `.pio.h` builds clean against
the old program, so compare timestamps before debugging the logic.

## Claiming, and the two ways to fail

```cpp
// Core helper: arbitrates across libraries, returns false when full
static PIOProgram _pgm(&my_program);
PIO pio; int sm, offset;
if (!_pgm.prepare(&pio, &sm, &offset, FIRST_PIN, PIN_COUNT)) { /* handle */ }

// SDK direct: `required = true` panics instead of returning
bool ok = pio_claim_free_sm_and_add_program_for_gpio_range(
            &my_program, &pio, &sm, &offset, FIRST_PIN, PIN_COUNT, true);
```

- Both paths share the SDK's claim bitmap, so they coexist safely.
- **A claim is held until something releases it.** `noTone()` and
  `Servo::detach()` unclaim; a tone left ringing or a servo never detached holds
  its state machine for the life of the sketch. `~PIOProgram` unclaims the state
  machine but deliberately leaves the program in instruction memory.
- `PIN_COUNT`/`FIRST_PIN` matter on RP2350: a program touching GPIO ≥ 32 needs a
  PIO block whose GPIO base is 16, and the allocator uses these arguments to
  pick one. Pass the real pin range, not `0, 1`.
- On RP2040 all four state machines in a block share its instruction memory *and
  its two IRQ lines* — `pio_set_irq0_source_enabled()` targets one, and the
  handler you install with `irq_set_exclusive_handler(PIO0_IRQ_0, …)` runs on
  **the core that installed it**.

## The divider is derived from the live clock, not `F_CPU`

A state machine's clock is `clk_sys / clkdiv`. `F_CPU` is a compile-time
constant that happens to match `clk_sys` at boot; anything that changes the
system clock at runtime — `set_sys_clock_khz()`, a power-saving step down —
leaves every divider computed from `F_CPU` wrong, and the symptom is a protocol
that works until the clock changes.

```cpp
sm_config_set_clkdiv(&c, (float)clock_get_hz(clk_sys) / (baud * CYCLES_PER_BIT));
```

`rp2040.usToPIOCycles(us)` converts a microsecond delay to cycles against the
live clock for the same reason. After any runtime clock change, re-initialise
every state machine, and remember that UART baud rates and `analogWrite`
frequencies are on the same hook.

## Feeding a state machine

Each state machine has a **4-word TX and 4-word RX FIFO** (8 in one direction
when joined with `PIO_FIFO_JOIN_TX`/`_RX`). Three ways to keep it fed, in
increasing order of what they cost `loop()`:

- `pio_sm_put_blocking()` — blocks when the FIFO is full. This is a blocking
  call in the sense `arduino-timing-and-scheduling` means; at low baud rates it
  is a long one.
- `pio_sm_is_tx_fifo_full()` guarding `pio_sm_put()` — the non-blocking shape,
  and the one that belongs in a `millis()` state machine.
- **DMA** feeds the FIFO with no CPU involvement, and is the only shape that
  survives a 100 ms flash write on the other core. Reach for it only when the
  guarded `put()` above genuinely cannot keep up.

RX overrun is silent: the state machine keeps running and words are dropped.
If a receive program can outpace its consumer, size the drain with the freeze
budget from `SKILL.md`'s XIP section in mind.

## Timers above `millis()`

`millis()` and `micros()` both derive from the one 64-bit microsecond timer, so
they are consistent across cores — there is no per-core cycle counter to
disagree, unlike ESP32.

| Need | Reach for |
| --- | --- |
| Periodic work, ms-class, no jitter requirement | `millis()` state machine — `arduino-timing-and-scheduling` owns this |
| Periodic callback in IRQ context | `add_repeating_timer_us/ms(period, cb, user_data, &timer)` |
| One-shot at an absolute time | `add_alarm_at()` / `add_alarm_in_us()` |
| Sub-microsecond, edge-exact | PIO — a CPU interrupt cannot hold that jitter |
| Busy wait under ~10 µs | `busy_wait_us()` — cheaper than any interrupt |

Repeating-timer facts that bite:

- The callback runs **in IRQ context on the core that created the timer**, from
  flash. Everything `arduino-code-review`'s ISR-hygiene check says applies, plus
  `__not_in_flash_func()` if the sketch ever writes flash.
- Returning `false` from the callback stops the timer; returning `true`
  continues it. A callback that forgets to return anything is undefined
  behaviour, not a warning, in some SDK versions.
- The **default alarm pool lives on core 0**, so callbacks run there even if
  core 1 set the timer up.
- Four alarms exist per timer, and `tone()` takes one for its duration timing —
  count them alongside state machines.

## PWM slices

`analogWrite()` uses the PWM block, not PIO. GPIO *n* maps to slice
`(n >> 1) & 7` on RP2040, channel A for even pins and B for odd; GPIO *n* and
*n + 16* land on the same slice.

Two pins on one slice **share the wrap and the divider**, so they share a
frequency and a resolution; only duty is independent. The Arduino layer sidesteps
this by making `analogWriteFreq()`/`analogWriteRange()` global, but code driving
`pwm_*` directly must respect the pairing — and a mixed sketch (one pin via
`analogWrite`, its slice partner via `pwm_set_wrap`) fights over the same
registers.

`tone()` and `Servo` do **not** consume slices; they are PIO programs here.
