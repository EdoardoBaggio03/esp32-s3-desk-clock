# Timers, interrupts and ports — classic AVR registers

Register-level detail behind `SKILL.md`'s timer, interrupt and port sections.
ATmega328P unless a row says otherwise. Confirm bit positions against the part's
datasheet — they move between parts more often than the names suggest.

## Prescaler selection

`CSn2:0` in `TCCRnB`. **Timer2's ladder is different from Timer0's and
Timer1's** — copying a `CS` value between them silently gives a different
frequency.

| `CSn2:0` | Timer0 / Timer1 | Timer2 |
| --- | --- | --- |
| `000` | stopped | stopped |
| `001` | ÷1 | ÷1 |
| `010` | ÷8 | ÷8 |
| `011` | ÷64 | ÷32 |
| `100` | ÷256 | ÷64 |
| `101` | ÷1024 | ÷128 |
| `110` | external T*n*, falling | ÷256 |
| `111` | external T*n*, rising | ÷1024 |

Longest period before the counter wraps, at 16 MHz and ÷1024:

| Timer | TOP | Max period |
| --- | --- | --- |
| 8-bit (0, 2) | 255 | 16.4 ms |
| 16-bit (1, 3–5) | 65535 | 4.19 s |

Anything slower than that is a counter in the ISR, not a prescaler — or
`millis()`, which is what `arduino-timing-and-scheduling` will usually say.

## CTC — a periodic interrupt at an exact rate

`SKILL.md` has the `OCRnA` formula and the smallest-prescaler-that-fits rule.
Integer division makes the result approximate, so check the residual:
`F_CPU / (prescaler * (OCRnA + 1))` is the frequency you actually get.

```cpp
// 1 kHz tick on Timer1: 16e6 / (64 * 1000) - 1 = 249
void setupTick() {
  noInterrupts();
  TCCR1A = 0;                                     // no compare output
  TCCR1B = _BV(WGM12) | _BV(CS11) | _BV(CS10);    // CTC on OCR1A, ÷64
  TCNT1  = 0;
  OCR1A  = (F_CPU / (64UL * 1000UL)) - 1;
  TIMSK1 = _BV(OCIE1A);
  interrupts();
}

volatile uint16_t ticks;
ISR(TIMER1_COMPA_vect) { ticks++; }   // sets state and returns
```

`TCCRnA = 0` matters: the Arduino core may have left `COM` bits set from an
earlier `analogWrite()` on that timer's pins.

## Waveform generation modes

`WGMn3:0` is split across two registers — `WGMn1:0` in `TCCRnA` bits 1:0,
`WGMn3:2` in `TCCRnB` bits 4:3. Writing all four into one register is a common
and silent mistake.

| Mode | 16-bit (Timer1/3/4/5) | TOP |
| --- | --- | --- |
| 0 | Normal | 0xFFFF |
| 4 | CTC | `OCRnA` |
| 8 | PWM, phase & frequency correct | `ICRn` |
| 12 | CTC | `ICRn` |
| 14 | Fast PWM | `ICRn` |
| 15 | Fast PWM | `OCRnA` |

| Mode | 8-bit (Timer0/2) | TOP |
| --- | --- | --- |
| 0 | Normal | 0xFF |
| 1 | PWM, phase correct | 0xFF |
| 2 | CTC | `OCRnA` |
| 3 | Fast PWM | 0xFF |
| 7 | Fast PWM | `OCRnA` |

`COMnx1:0` in `TCCRnA` selects what the pin does. In a PWM mode: `10` =
non-inverting, `11` = inverting, `00` = pin released to the GPIO. In CTC/normal:
`01` = toggle on match, `10` = clear, `11` = set. **A `COM` bit only reaches the
pad if `DDRx` has that pin as an output.**

```cpp
// Fast PWM at an arbitrary frequency on pin 9 (OC1A), 50 % duty
TCCR1A = _BV(COM1A1) | _BV(WGM11);
TCCR1B = _BV(WGM13) | _BV(WGM12) | _BV(CS11);   // mode 14, ÷8
ICR1   = (F_CPU / (8UL * freq_hz)) - 1;         // TOP sets the frequency
OCR1A  = ICR1 / 2;                              // OCR sets the duty
pinMode(9, OUTPUT);
```

## What the core's `analogWrite()` already configured

| Pins | Timer | Mode | Frequency @16 MHz |
| --- | --- | --- | --- |
| 5, 6 | Timer0 | fast PWM, TOP 255, ÷64 | 976.56 Hz |
| 9, 10 | Timer1 | phase-correct, TOP 255, ÷64 | 490.20 Hz |
| 3, 11 | Timer2 | phase-correct, TOP 255, ÷64 | 490.20 Hz |

Changing a prescaler to raise the PWM frequency works — `TCCR1B = (TCCR1B &
0b11111000) | _BV(CS10)` gives ~31.4 kHz on pins 9/10 — but **doing it to
Timer0 rescales `millis()`, `micros()` and `delay()` by the same factor**.
Timer0's prescaler is not a tuning knob.

`analogWrite(pin, 0)` and `analogWrite(pin, 255)` are special-cased in the core
to `digitalWrite()` and release the pin from the timer; intermediate values do
not.

## Vector names, and the two the core already defines

`ISR(<name>_vect)`, `#include <avr/interrupt.h>`.

| Vector | Fires on |
| --- | --- |
| `TIMER1_COMPA_vect` / `_COMPB_vect` | compare match A / B |
| `TIMER1_OVF_vect` | counter overflow |
| `TIMER1_CAPT_vect` | input capture on ICP1 |
| `TIMER2_COMPA_vect` / `TIMER2_OVF_vect` | same for Timer2 |
| `INT0_vect` / `INT1_vect` | external interrupt, pins 2 / 3 |
| `PCINT0_vect` / `PCINT1_vect` / `PCINT2_vect` | pin change on port B / C / D |
| `ADC_vect` | conversion complete |
| `USART_RX_vect` / `USART_UDRE_vect` | serial receive / transmit-ready |
| `WDT_vect` | watchdog timeout in interrupt mode |
| `TWI_vect` / `SPI_STC_vect` | I2C / SPI transfer complete |

**`TIMER0_OVF_vect` and `USART_*_vect` are already defined by the core**
(`wiring.c`, `HardwareSerial*.cpp`). Defining them in a sketch fails to link
with `multiple definition of '__vector_16'` — the one AVR mistake in this file
the toolchain actually catches.

**Enabling an interrupt without writing its `ISR()` does not fail to link.**
The unfilled slot points at `__bad_interrupt`, which jumps to address 0 — the
sketch restarts with globals intact and the stack not reset. It reads as a
spontaneous reboot, and it is the standard consequence of setting a `TIMSKn`,
`PCICR` or `EIMSK` bit and forgetting the handler.

**An ISR that calls another function costs far more than one that doesn't** —
the compiler must save every register that call could clobber, which is tens of
cycles and tens of bytes of stack before your first statement. Keep handlers to
a flag and a counter.

## External and pin-change interrupts

**Only pins 2 and 3 are external interrupts on a 328P** (INT0, INT1). Always
pass `digitalPinToInterrupt(pin)`, never the pin number — `attachInterrupt(2,
...)` asks for INT2, which does not exist here.

`EICRA` sets the trigger: `ISCn1:0` = `00` low level, `01` any edge, `10`
falling, `11` rising. **Low-level triggering re-fires continuously** while the
level holds; it exists because it is one of only two sources that can wake the
chip from power-down sleep.

Everything else needs **pin change interrupts**, which behave differently
enough to be a design constraint rather than a substitute:

| | External (INT0/1) | Pin change (PCINT) |
| --- | --- | --- |
| Pins | 2, 3 | all of them |
| Vectors | one per pin | **one per port of 8** |
| Edge selection | rising / falling / any / low | **both edges, always** |
| Which pin fired | implied by the vector | you snapshot `PINx` and diff it |

```cpp
PCICR  |= _BV(PCIE2);            // enable the PORTD group
PCMSK2 |= _BV(PCINT20);          // ...for pin 4 only
ISR(PCINT2_vect) {
  uint8_t now = PIND;            // both edges land here — diff to identify
  uint8_t changed = now ^ lastPind;
  lastPind = now;
}
```

**A flag latched while the interrupt was disabled fires the moment you enable
it.** Clear `EIFR` / `PCIFR` by writing a 1 to the flag bit before setting the
enable bit, or the handler runs once for an edge that happened during `setup()`.

## Ports, and which writes are atomic

| Part | Ports | Arduino pins (328P) |
| --- | --- | --- |
| ATmega328P | B, C, D | B: 8–13 · C: A0–A5 · D: 0–7 |
| ATmega2560 | A–L (no I) | see the core's `pins_arduino.h` |
| ATtiny85 | B only | PB0–PB5 |

Three registers per port: `DDRx` direction, `PORTx` output latch (or pull-up
enable when the pin is an input), `PINx` pin state — and **writing a 1 to a
`PINx` bit toggles `PORTx`** in one instruction.

**A constant-bit `PORTx |= _BV(n)` on a 328P compiles to one atomic
instruction**, so it cannot be interrupted. A *computed* mask does not — it
becomes load-modify-store, and an ISR touching the same port in between loses
its write. The same applies to the ATmega2560's PORTH–PORTL, which sit outside
the range the atomic instruction can reach. Guard those with `ATOMIC_BLOCK`.

The `PORTx`-vs-`PINx` and pin-number-vs-bit-index traps, and the PWM pin a port
write cannot release, are in `SKILL.md`.

## ADC

`ADCSRA`'s `ADPS2:0` sets the prescaler; the Arduino core leaves it at ÷128 →
125 kHz at 16 MHz, inside the 50–200 kHz window the datasheet requires for full
10-bit accuracy. A conversion is 13 ADC clocks (**~104 µs**); the first
conversion after the ADC is enabled takes 25 (~200 µs).

Dropping to ÷16 (1 MHz) makes `analogRead()` roughly 8× faster and costs
effective bits. Whether that trade is acceptable is a measurement question, not
a firmware one.

`ADMUX`'s `REFS1:0` selects the reference, and **`INTERNAL` is not one voltage
across the family**:

| Part | `INTERNAL` |
| --- | --- |
| ATmega328P | 1.1 V |
| ATmega32U4 | 2.56 V |
| ATmega2560 | `INTERNAL1V1` and `INTERNAL2V56`, named separately |
| ATtiny85 | `INTERNAL1V1` and `INTERNAL2V56` |

Call `analogReference()` **before the first `analogRead()`**: with `AVCC` or
`INTERNAL` selected, the source is connected to the AREF pin, and an external
voltage already on AREF is then shorted to it. The reading immediately after a
reference change is also stale — discard one conversion.
