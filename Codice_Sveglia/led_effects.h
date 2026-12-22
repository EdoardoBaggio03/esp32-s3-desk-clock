#ifndef LED_EFFECTS_H
#define LED_EFFECTS_H

#include <Arduino.h>
#include <Adafruit_NeoPixel.h>
#include <stdint.h>
#include "config_manager.h"

struct LedRenderContext {
  bool alarmRinging;
  unsigned long alarmStartMs;
  bool alarmHasPreSunrise; // True se alrsun > 0 (alba già al 100% allo scatto)
  float preSunriseProgress; // 0.0 = inattiva, >0.0..1.0 = alba anticipata prima del buzzer
  bool timerRinging;
  bool isSleeping;
  bool nightActive;
  bool speedtestActive;    // Attenua i 13 LED durante burst TX/RX Wi-Fi anti-brownout
  bool breathActive;
  uint8_t breathStep;      // 0..100
  bool pomoRunning;
  uint8_t pomoPhase;       // PomoPhase (0=FOCUS, 1=SHORT_BREAK, 2=LONG_BREAK)
  float windDownProgress;  // 0.0..1.0
  int smoothLdr;
};

class LedEffects {
public:
  static constexpr uint8_t LED_COUNT = 13;

  LedEffects();

  void begin(Adafruit_NeoPixel& strip);
  void update(Adafruit_NeoPixel& strip, const AppConfig& cfg,
              const LedRenderContext& ctx, unsigned long now);

  static const char* presetName(uint8_t preset);
  static const char* presetShortName(uint8_t preset);
  static void presetSwatchRgb(uint8_t preset, const AppConfig& cfg,
                              uint8_t& r, uint8_t& g, uint8_t& b);

private:
  uint8_t _fireHeat[LED_COUNT];
  uint8_t _twinkleVal[LED_COUNT];
  int8_t  _twinkleDir[LED_COUNT];
  unsigned long _lastFireStepMs;
  unsigned long _lastTwinkleStepMs;
  uint32_t _prngState;

  uint8_t nextRand8();
  static void getBasePresetRgb(const AppConfig& cfg, bool pomoRunning, uint8_t pomoPhase,
                               uint8_t& r, uint8_t& g, uint8_t& b);
  static uint8_t computeSafeBrightness(const AppConfig& cfg, int smoothLdr);
  static uint32_t lerpRgb(Adafruit_NeoPixel& strip,
                          uint8_t r0, uint8_t g0, uint8_t b0,
                          uint8_t r1, uint8_t g1, uint8_t b1,
                          float t);
};

#endif // LED_EFFECTS_H
