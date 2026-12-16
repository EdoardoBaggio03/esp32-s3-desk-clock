# Timing and scheduling patterns

Minimal, adapt-in-place templates for each row of the decision framework in
`SKILL.md`. Every template obeys the same discipline: `loop()` (and every
scheduler callback and ISR within it) checks state and returns — none of them
wait.

## Rollover-safe single deadline

```cpp
unsigned long lastBlink = 0;
const unsigned long BLINK_INTERVAL = 500;

void loop() {
  if (millis() - lastBlink >= BLINK_INTERVAL) {
    lastBlink = millis();
    digitalWrite(LED_BUILTIN, !digitalRead(LED_BUILTIN));
  }
}
```

## `millis()` state machine

```cpp
enum class PourState { Idle, Pouring, Settling };
PourState state = PourState::Idle;
unsigned long stateEntered = 0;

void loop() {
  unsigned long now = millis();
  switch (state) {
    case PourState::Idle:
      if (startRequested()) {
        openValve();
        state = PourState::Pouring;
        stateEntered = now;
      }
      break;
    case PourState::Pouring:
      if (now - stateEntered >= POUR_DURATION_MS) {
        closeValve();
        state = PourState::Settling;
        stateEntered = now;
      }
      break;
    case PourState::Settling:
      if (now - stateEntered >= SETTLE_DURATION_MS) {
        state = PourState::Idle;
      }
      break;
  }
}
```

Each `case` checks-and-returns on its own deadline; none of them ever blocks
waiting for the next one.

**A one-shot actuator pulse is this same shape with two states**, and it is
the correct replacement for `digitalWrite(HIGH); delay(N); digitalWrite(LOW);`.
The `delay()` version is not merely unresponsive — the turn-off is a
straight-line instruction, so any reset or hang during the window leaves the
actuator latched on with no code path that clears it. Keep the `Settling`
state as a cooldown whenever re-triggering the condition immediately (a dry
soil probe, an open thermostat contact) would otherwise fire the pulse again
on the very next pass.

## Debounce state machine

```cpp
const uint8_t PIN = 2;
const unsigned long DEBOUNCE_MS = 25;

int stableState = HIGH;
int lastReading = HIGH;
unsigned long lastEdge = 0;

void loop() {
  int reading = digitalRead(PIN);
  if (reading != lastReading) {
    lastEdge = millis();
    lastReading = reading;
  }
  if (millis() - lastEdge >= DEBOUNCE_MS && reading != stableState) {
    stableState = reading;
    onStableChange(stableState);
  }
}
```

Never `delay(DEBOUNCE_MS)` after seeing an edge — that reintroduces blocking
and misses fast repeated edges (mechanical bounce, encoder detents arriving
faster than the delay clears). Inside an ISR it is worse than blocking: it
never returns at all.

## Debouncing an input that is also an interrupt source

The common arrangement the two templates above don't cover on their own: the
pin is wired to `attachInterrupt()` *and* needs a debounce filter. Compose
them — the ISR only records that an edge happened, `loop()` runs the timing.

```cpp
#include <util/atomic.h>

const uint8_t BUTTON_PIN = 2;
const unsigned long DEBOUNCE_MS = 25;

volatile bool edgeSeen = false;        // ISR-shared: volatile is mandatory

void onButton() {                      // ISR: set a flag, nothing else
  edgeSeen = true;
}

void serviceButton(unsigned long now) {   // called every loop() pass
  static uint8_t stable   = HIGH;
  static uint8_t lastRead = HIGH;
  static unsigned long lastEdge = 0;

  bool pending;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {   // test-and-clear together, or
    pending  = edgeSeen;                // edges arriving during the work
    edgeSeen = false;                   // below are silently dropped
  }

  uint8_t reading = digitalRead(BUTTON_PIN);
  if (pending || reading != lastRead) {
    lastEdge = now;
    lastRead = reading;
  }
  if (now - lastEdge >= DEBOUNCE_MS && reading != stable) {
    stable = reading;
    if (stable == LOW) onPressed();     // INPUT_PULLUP: LOW == pressed
  }
}

void setup() {
  pinMode(BUTTON_PIN, INPUT_PULLUP);    // a button to GND needs the pull-up;
                                        // INPUT alone floats and fires CHANGE
                                        // interrupts on noise, continuously
  attachInterrupt(digitalPinToInterrupt(BUTTON_PIN), onButton, CHANGE);
}                                       // arm last, after state is initialized
```

Poll *or* interrupt — never both writing the same state. A second
`digitalRead()`-based mode advance elsewhere in `loop()` will fight this one,
and a level test with no edge detection advances on every pass regardless of
the button.

## Cooperative scheduler (task table)

```cpp
struct Task {
  unsigned long interval;
  unsigned long lastRun;
  void (*run)();
};

void pollSensors();
void updateDisplay();
void checkNetwork();

Task tasks[] = {
  {   50, 0, pollSensors   },
  {  200, 0, updateDisplay },
  { 1000, 0, checkNetwork  },
};

void loop() {
  unsigned long now = millis();
  for (auto &t : tasks) {
    if (now - t.lastRun >= t.interval) {
      t.lastRun = now;
      t.run();          // must itself be non-blocking
    }
  }
}
```

"Cooperative" means nothing preempts a slow `run()` — one task that blocks or
runs long delays every task after it in the same `loop()` pass. Each `run()`
function is itself held to the same non-blocking discipline as `loop()`.

Note `t.lastRun = now` re-anchors to execution time, so each slot's real period
is its interval *plus* the loop period — fine for "at least N ms apart", wrong
when an average rate matters. For fixed-rate slots use `t.lastRun += t.interval`
and clamp catch-up after a stall:

```cpp
if (now - t.lastRun >= t.interval) {
  t.lastRun += t.interval;
  if (now - t.lastRun >= t.interval) t.lastRun = now;   // fell behind; resync
  t.run();
}
```

A slot's interval can never be finer than the loop period — a 2000 ms gate in a
1080 ms loop actually fires every ~2160 ms. Check the requested intervals
against the measured period before trusting them.

## Hardware timer ISR

Generic shape; the API that wires `onTimerTick()` to an actual hardware timer
is chip-specific (`Ticker` on ESP32, a hand-written `TCCRn`/`OCRnA` setup or
`TimerOne`/`MsTimer2` on AVR, the `repeating_timer` API on RP2040) and belongs
in the matching platform skill.

```cpp
#include <util/atomic.h>

#if defined(ESP32) || defined(ESP8266)
  #define TIMER_ISR_ATTR IRAM_ATTR   // ESP: handler must not live in flash
#else
  #define TIMER_ISR_ATTR             // AVR / SAMD: none. RP2040: none unless
#endif                               // the sketch writes flash, then
                                     // __not_in_flash_func() — rp2040-arduino

volatile uint32_t tickCount = 0;

void TIMER_ISR_ATTR onTimerTick() {   // ISR: keep it this short
  tickCount++;
}

// setup() wires onTimerTick() to a hardware timer/Ticker per the
// core's API — see esp32-arduino / rp2040-arduino.
// On AVR the handler is more often written directly as ISR(TIMER1_COMPA_vect);
// prescaler and mode bits are in avr-arduino.

void loop() {
  uint32_t snapshot;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {   // AVR; on other cores use
    snapshot = tickCount;               // noInterrupts()/interrupts()
  }
  // use snapshot; never read tickCount directly outside the guard
}
```

`IRAM_ATTR` is **ESP-only** and does not exist on AVR — copying it verbatim
onto an Uno will not compile. Guard it as above in code meant to be portable.

Prefer `ATOMIC_BLOCK(ATOMIC_RESTORESTATE)` to a bare
`noInterrupts()`/`interrupts()` pair on AVR: the pair does not nest, because
`interrupts()` re-enables unconditionally rather than restoring the previous
state — so using it inside an ISR, or inside another critical section,
silently re-enables interrupts in the middle of the outer one.
`ATOMIC_RESTORESTATE` saves and restores `SREG`.

The ISR rules in `SKILL.md` ("Writing the ISR this framework hands work to")
apply here unchanged: a timer ISR is still an ISR.

## FreeRTOS task skeleton — the graduation point (ESP32)

```cpp
void slowSensorTask(void *pvParameters) {
  for (;;) {
    readSlowSensorBlocking();     // fine here: this task owns its own stack
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

void setup() {
  xTaskCreate(slowSensorTask, "slowSensor", 4096, nullptr, 1, nullptr);
}
```

`loop()` itself already runs as a FreeRTOS task (`loopTask`) on the
Arduino-ESP32 core — `xTaskCreate` adds a sibling, not a new architecture.
Size the stack (`4096` above) per task rather than copying it blindly;
task-to-task communication (queues, semaphores, priority tuning) is further
platform-skill depth, not covered here.
