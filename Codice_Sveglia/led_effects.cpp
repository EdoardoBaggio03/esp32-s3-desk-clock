#include "led_effects.h"

#include <math.h>
#include <string.h>

static const char* const LED_NAMES[LED_PRESET_COUNT] = {
  "Caldo Braun",
  "Focus Arancio",
  "Relax Blu",
  "Arcobaleno",
  "Custom Web",
  "Spento",
  "Respiro",
  "Cometa",
  "Camino",
  "Aurora",
  "Tramonto",
  "Scintillio",
  "Onda Colore"
};

static const char* const LED_SHORT_NAMES[LED_PRESET_COUNT] = {
  "Braun",
  "Focus",
  "Relax",
  "Rainbow",
  "Custom",
  "OFF",
  "Respiro",
  "Cometa",
  "Camino",
  "Aurora",
  "Tramonto",
  "Twinkle",
  "Onda"
};

LedEffects::LedEffects()
    : _lastFireStepMs(0),
      _lastTwinkleStepMs(0),
      _prngState(0xA511E9B3UL) {
  memset(_fireHeat, 0, sizeof(_fireHeat));
  memset(_twinkleVal, 0, sizeof(_twinkleVal));
  memset(_twinkleDir, 0, sizeof(_twinkleDir));
}

void LedEffects::begin(Adafruit_NeoPixel& strip) {
  strip.begin();
  strip.setBrightness(0);
  strip.clear();
  strip.show();
}

uint8_t LedEffects::nextRand8() {
  // Xorshift32 velocissimo e deterministico (zero allocazioni)
  uint32_t x = _prngState;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  _prngState = x;
  return (uint8_t)(x & 0xFFU);
}

void LedEffects::getBasePresetRgb(const AppConfig& cfg, bool pomoRunning, uint8_t pomoPhase,
                                  uint8_t& r, uint8_t& g, uint8_t& b) {
  if (pomoRunning && cfg.ledPreset == LED_PRESET_WARM_BRAUN) {
    if (pomoPhase == POMO_FOCUS) {
      r = 255; g = 95; b = 15;   // Arancio Focus
    } else {
      r = 45;  g = 210; b = 145; // Verde/Acqua rilassante per pausa Pomodoro
    }
    return;
  }
  switch (cfg.ledPreset) {
    case LED_PRESET_WARM_BRAUN:   r = 255; g = 175; b = 80;  break;
    case LED_PRESET_FOCUS_ORANGE: r = 255; g = 95;  b = 15;  break;
    case LED_PRESET_RELAX_BLUE:   r = 50;  g = 140; b = 255; break;
    case LED_PRESET_CUSTOM_WEB:
    case LED_PRESET_BREATHING:
      if (cfg.ledCustomR == 0 && cfg.ledCustomG == 0 && cfg.ledCustomB == 0) {
        r = 255; g = 175; b = 80;
      } else {
        r = cfg.ledCustomR; g = cfg.ledCustomG; b = cfg.ledCustomB;
      }
      break;
    default:
      r = 255; g = 175; b = 80;
      break;
  }
}

uint8_t LedEffects::computeSafeBrightness(const AppConfig& cfg, int smoothLdr) {
  uint8_t bri = cfg.ledBrightness;
  if (bri > LED_MAX_SAFE_BRIGHTNESS) bri = LED_MAX_SAFE_BRIGHTNESS;

  if (cfg.autoBrightness) {
    const int clampedLdr = constrain(smoothLdr, 300, 3600);
    const int scale = map(clampedLdr, 300, 3600, 35, 100);
    bri = (uint8_t)((bri * scale) / 100);
    if (bri < 8) bri = 8;
  }
  if (cfg.darkMode && bri > 95) {
    bri = 95;
  }
  if (bri > LED_MAX_SAFE_BRIGHTNESS) {
    bri = LED_MAX_SAFE_BRIGHTNESS;
  }
  return bri;
}

uint32_t LedEffects::lerpRgb(Adafruit_NeoPixel& strip,
                             uint8_t r0, uint8_t g0, uint8_t b0,
                             uint8_t r1, uint8_t g1, uint8_t b1,
                             float t) {
  if (t < 0.0f) t = 0.0f;
  if (t > 1.0f) t = 1.0f;
  const uint8_t r = (uint8_t)((float)r0 + ((float)r1 - (float)r0) * t + 0.5f);
  const uint8_t g = (uint8_t)((float)g0 + ((float)g1 - (float)g0) * t + 0.5f);
  const uint8_t b = (uint8_t)((float)b0 + ((float)b1 - (float)b0) * t + 0.5f);
  return strip.Color(r, g, b);
}

static void renderSunriseStrip(Adafruit_NeoPixel& strip, uint8_t ledCount, float prog) {
  if (prog < 0.0f) prog = 0.0f;
  if (prog > 1.0f) prog = 1.0f;

  // Rampa graduale: rosso caldo -> arancio -> bianco caldo fino al cap sicurezza 180
  const uint8_t bri = (uint8_t)(18.0f + prog * (float)(LED_MAX_SAFE_BRIGHTNESS - 18));
  const uint8_t r = 255;
  const uint8_t g = (uint8_t)(38.0f + prog * 182.0f);
  const uint8_t b = (uint8_t)(prog * prog * 145.0f);

  strip.setBrightness(bri);
  const uint32_t col = strip.Color(r, g, b);
  for (uint8_t i = 0; i < ledCount; i++) strip.setPixelColor(i, col);
  strip.show();
}

void LedEffects::update(Adafruit_NeoPixel& strip, const AppConfig& cfg,
                        const LedRenderContext& ctx, unsigned long now) {
  // 1. Priorità massima: Effetto alba durante la sveglia (100% se pre-alba attiva, altrimenti rampa 60s)
  if (ctx.alarmRinging) {
    float prog = 1.0f;
    if (!ctx.alarmHasPreSunrise) {
      const unsigned long elapsed = now - ctx.alarmStartMs;
      prog = (float)elapsed / 60000.0f;
      if (prog > 1.0f) prog = 1.0f;
    }
    renderSunriseStrip(strip, LED_COUNT, prog);
    return;
  }

  // 2. Timer scaduto: pulsazione ambra brillante sull'anello da 13 LED
  if (ctx.timerRinging) {
    const float wave = 0.5f - 0.5f * cosf(((float)(now % 900UL) / 900.0f) * 6.2831853f);
    const uint8_t bri = (uint8_t)(25.0f + wave * (float)(LED_MAX_SAFE_BRIGHTNESS - 30));
    strip.setBrightness(bri);
    const uint32_t col = strip.Color(255, (uint8_t)(70.0f + wave * 90.0f), 10);
    for (uint8_t i = 0; i < LED_COUNT; i++) strip.setPixelColor(i, col);
    strip.show();
    return;
  }

  // 2b. Alba anticipata (pre-sunrise prima del buzzer: scavalca Auto-Sleep e Modalità Notte sui soli LED)
  if (ctx.preSunriseProgress > 0.0f) {
    renderSunriseStrip(strip, LED_COUNT, ctx.preSunriseProgress);
    return;
  }

  // 3. Box Breathing 4-4-4-4 sincronizzato
  if (ctx.breathActive) {
    const float norm = (float)ctx.breathStep / 100.0f;
    const uint8_t bri = (uint8_t)(16.0f + norm * 140.0f);
    const uint8_t r = 255;
    const uint8_t g = (uint8_t)(75.0f + norm * 95.0f);
    const uint8_t b = (uint8_t)(15.0f + norm * 45.0f);
    strip.setBrightness(bri);
    const uint32_t col = strip.Color(r, g, b);
    for (uint8_t i = 0; i < LED_COUNT; i++) strip.setPixelColor(i, col);
    strip.show();
    return;
  }

  // 4. Auto-Sleep, Modalità Notte o Preset Spento -> spegne tutti i 13 LED
  if (ctx.isSleeping || ctx.nightActive || cfg.ledPreset == LED_PRESET_OFF) {
    strip.setBrightness(0);
    strip.clear();
    strip.show();
    return;
  }

  uint8_t bri = computeSafeBrightness(cfg, ctx.smoothLdr);
  // Durante lo Speedtest Wi-Fi limita temporaneamente l'assorbimento dei 13 LED (anti-brownout 5V)
  if (ctx.speedtestActive && bri > 28) {
    bri = 28;
  }

  // 5. Wind-Down Mode (30 min prima della Modalità Notte)
  if (ctx.windDownProgress > 0.0f) {
    uint8_t baseR, baseG, baseB;
    getBasePresetRgb(cfg, ctx.pomoRunning, ctx.pomoPhase, baseR, baseG, baseB);
    const float p = ctx.windDownProgress;
    const uint8_t r = (uint8_t)((float)baseR + (255.0f - (float)baseR) * p);
    const uint8_t g = (uint8_t)((float)baseG + (60.0f  - (float)baseG) * p);
    const uint8_t b = (uint8_t)((float)baseB + (10.0f  - (float)baseB) * p);

    uint8_t wdBri = (uint8_t)((float)bri * (1.0f - p));
    if (wdBri < 2 && p < 0.98f) wdBri = 2;

    strip.setBrightness(wdBri);
    const uint32_t col = strip.Color(r, g, b);
    for (uint8_t i = 0; i < LED_COUNT; i++) strip.setPixelColor(i, col);
    strip.show();
    return;
  }

  // 6. Preset statici & animati calibrati su 13 LED ad anello (~45 FPS non bloccanti)
  strip.setBrightness(bri);

  switch (cfg.ledPreset) {
    case LED_PRESET_RAINBOW: {
      // Arcobaleno fluido continuo lungo i 13 LED (ciclo ~6.5s)
      const uint16_t baseHue = (uint16_t)((now * 10UL) & 0xFFFFUL);
      for (uint8_t i = 0; i < LED_COUNT; i++) {
        const uint16_t h = (uint16_t)(baseHue + ((uint32_t)i * 65536UL) / LED_COUNT);
        strip.setPixelColor(i, strip.gamma32(strip.ColorHSV(h, 235, 255)));
      }
      break;
    }

    case LED_PRESET_BREATHING: {
      // Dissolvenza sinusoidale morbida (periodo 4.5s) sul colore scelto
      uint8_t r, g, b;
      getBasePresetRgb(cfg, ctx.pomoRunning, ctx.pomoPhase, r, g, b);
      const float phase = ((float)(now % 4500UL) / 4500.0f) * 6.2831853f;
      const float breath = 0.14f + 0.86f * (0.5f - 0.5f * cosf(phase));
      const uint32_t col = strip.Color(
          (uint8_t)((float)r * breath),
          (uint8_t)((float)g * breath),
          (uint8_t)((float)b * breath));
      for (uint8_t i = 0; i < LED_COUNT; i++) strip.setPixelColor(i, col);
      break;
    }

    case LED_PRESET_COMET: {
      // Cometa rotante su 13 LED con scia esponenziale in dissolvenza
      const float head = fmodf((float)now * 0.0085f, (float)LED_COUNT);
      const uint16_t hue = (uint16_t)((now * 3UL) & 0xFFFFUL);
      const uint32_t headCol = strip.gamma32(strip.ColorHSV(hue, 220, 255));
      const uint8_t hr = (uint8_t)((headCol >> 16) & 0xFFU);
      const uint8_t hg = (uint8_t)((headCol >> 8) & 0xFFU);
      const uint8_t hb = (uint8_t)(headCol & 0xFFU);

      for (uint8_t i = 0; i < LED_COUNT; i++) {
        float dist = head - (float)i;
        if (dist < 0.0f) dist += (float)LED_COUNT;
        float inten = 0.0f;
        if (dist < 1.0f) {
          inten = 1.0f - dist * 0.25f;
        } else if (dist < 6.5f) {
          inten = expf(-0.62f * dist);
        }
        strip.setPixelColor(i, strip.Color(
            (uint8_t)((float)hr * inten),
            (uint8_t)((float)hg * inten),
            (uint8_t)((float)hb * inten)));
      }
      break;
    }

    case LED_PRESET_FIRE: {
      // Effetto camino/fuoco caldo sui 13 LED (aggiornato ogni ~40 ms)
      if (now - _lastFireStepMs >= 40UL) {
        _lastFireStepMs = now;
        for (uint8_t i = 0; i < LED_COUNT; i++) {
          const uint8_t cool = (uint8_t)(12 + (nextRand8() % 28));
          _fireHeat[i] = (_fireHeat[i] > cool) ? (uint8_t)(_fireHeat[i] - cool) : 0;
        }
        // Diffusione leggera lungo l'anello da 13 LED
        uint8_t nextH[LED_COUNT];
        for (uint8_t i = 0; i < LED_COUNT; i++) {
          const uint8_t prev = (i == 0) ? (LED_COUNT - 1) : (uint8_t)(i - 1);
          const uint8_t nxt  = (uint8_t)((i + 1) % LED_COUNT);
          nextH[i] = (uint8_t)(((uint16_t)_fireHeat[i] * 2U + _fireHeat[prev] + _fireHeat[nxt]) / 4U);
        }
        memcpy(_fireHeat, nextH, LED_COUNT);

        // Scintille casuali su 2 punti dell'anello
        for (uint8_t s = 0; s < 2; s++) {
          if (nextRand8() < 150) {
            const uint8_t idx = (uint8_t)(nextRand8() % LED_COUNT);
            const uint16_t boost = (uint16_t)_fireHeat[idx] + 95U + (nextRand8() % 95U);
            _fireHeat[idx] = (boost > 255U) ? 255 : (uint8_t)boost;
          }
        }
      }
      for (uint8_t i = 0; i < LED_COUNT; i++) {
        // Mappa calore 0..255 -> brace rossa -> arancio -> ambra calda
        const uint8_t h = _fireHeat[i];
        uint8_t r, g, b;
        if (h < 85) {
          r = (uint8_t)(55 + (uint16_t)h * 200U / 85U);
          g = (uint8_t)((uint16_t)h * 28U / 85U);
          b = 0;
        } else if (h < 170) {
          const uint8_t k = (uint8_t)(h - 85);
          r = 255;
          g = (uint8_t)(28 + (uint16_t)k * 105U / 85U);
          b = (uint8_t)((uint16_t)k * 8U / 85U);
        } else {
          const uint8_t k = (uint8_t)(h - 170);
          r = 255;
          g = (uint8_t)(133 + (uint16_t)k * 85U / 85U);
          b = (uint8_t)(8 + (uint16_t)k * 48U / 85U);
        }
        strip.setPixelColor(i, strip.Color(r, g, b));
      }
      break;
    }

    case LED_PRESET_AURORA: {
      // Aurora rilassante: ciano / verde smeraldo / viola in onde lente
      const float t1 = (float)now * 0.00055f;
      const float t2 = (float)now * 0.00037f;
      for (uint8_t i = 0; i < LED_COUNT; i++) {
        const float a = ((float)i / (float)LED_COUNT) * 6.2831853f;
        const float w1 = 0.5f + 0.5f * sinf(a + t1);
        const float w2 = 0.5f + 0.5f * sinf(a * 2.0f - t2);
        // Miscela ciano (0,220,195) <-> verde (30,240,105) <-> viola (145,55,255)
        const uint8_t r = (uint8_t)(10.0f + w2 * 135.0f);
        const uint8_t g = (uint8_t)(75.0f + w1 * 165.0f * (1.0f - 0.45f * w2));
        const uint8_t b = (uint8_t)(110.0f + (1.0f - w1) * 145.0f);
        strip.setPixelColor(i, strip.Color(r, g, b));
      }
      break;
    }

    case LED_PRESET_SUNSET: {
      // Tramonto rilassante: arancio caldo / rosa corallo / viola crepuscolo
      const float t = (float)now * 0.00048f;
      for (uint8_t i = 0; i < LED_COUNT; i++) {
        const float a = ((float)i / (float)LED_COUNT) * 6.2831853f;
        const float w = 0.5f + 0.5f * sinf(a + t);
        uint32_t col;
        if (w < 0.5f) {
          col = lerpRgb(strip, 255, 82, 12, 255, 62, 118, w * 2.0f);
        } else {
          col = lerpRgb(strip, 255, 62, 118, 125, 35, 185, (w - 0.5f) * 2.0f);
        }
        strip.setPixelColor(i, col);
      }
      break;
    }

    case LED_PRESET_TWINKLE: {
      // Scintillio morbido su base calda soffusa
      if (now - _lastTwinkleStepMs >= 28UL) {
        _lastTwinkleStepMs = now;
        for (uint8_t i = 0; i < LED_COUNT; i++) {
          if (_twinkleDir[i] > 0) {
            const uint16_t nv = (uint16_t)_twinkleVal[i] + 14U;
            if (nv >= 255U) {
              _twinkleVal[i] = 255;
              _twinkleDir[i] = -1;
            } else {
              _twinkleVal[i] = (uint8_t)nv;
            }
          } else if (_twinkleDir[i] < 0) {
            if (_twinkleVal[i] <= 10) {
              _twinkleVal[i] = 0;
              _twinkleDir[i] = 0;
            } else {
              _twinkleVal[i] = (uint8_t)(_twinkleVal[i] - 10);
            }
          } else if (nextRand8() < 14) {
            _twinkleDir[i] = 1;
          }
        }
      }
      for (uint8_t i = 0; i < LED_COUNT; i++) {
        const float s = (float)_twinkleVal[i] / 255.0f;
        const uint8_t r = (uint8_t)(48.0f + s * 207.0f);
        const uint8_t g = (uint8_t)(28.0f + s * 185.0f);
        const uint8_t b = (uint8_t)(10.0f + s * 135.0f);
        strip.setPixelColor(i, strip.Color(r, g, b));
      }
      break;
    }

    case LED_PRESET_COLOR_WIPE: {
      // Onda rotante bicolore (Arancio Braun <-> Blu Ciano) lungo i 13 LED
      const float t = (float)now * 0.0022f;
      for (uint8_t i = 0; i < LED_COUNT; i++) {
        const float a = ((float)i / (float)LED_COUNT) * 6.2831853f;
        const float w = 0.5f + 0.5f * sinf(a - t);
        strip.setPixelColor(i, lerpRgb(strip, 255, 92, 16, 28, 150, 255, w));
      }
      break;
    }

    default: {
      // Preset statici (Caldo Braun, Focus Arancio, Relax Blu, Custom Web)
      uint8_t r, g, b;
      getBasePresetRgb(cfg, ctx.pomoRunning, ctx.pomoPhase, r, g, b);
      const uint32_t col = strip.Color(r, g, b);
      for (uint8_t i = 0; i < LED_COUNT; i++) strip.setPixelColor(i, col);
      break;
    }
  }

  strip.show();
}

const char* LedEffects::presetName(uint8_t preset) {
  return (preset < LED_PRESET_COUNT) ? LED_NAMES[preset] : LED_NAMES[0];
}

const char* LedEffects::presetShortName(uint8_t preset) {
  return (preset < LED_PRESET_COUNT) ? LED_SHORT_NAMES[preset] : LED_SHORT_NAMES[0];
}

void LedEffects::presetSwatchRgb(uint8_t preset, const AppConfig& cfg,
                                 uint8_t& r, uint8_t& g, uint8_t& b) {
  switch (preset) {
    case LED_PRESET_WARM_BRAUN:   r = 255; g = 175; b = 80;  break;
    case LED_PRESET_FOCUS_ORANGE: r = 255; g = 95;  b = 15;  break;
    case LED_PRESET_RELAX_BLUE:   r = 60;  g = 145; b = 255; break;
    case LED_PRESET_RAINBOW:      r = 65;  g = 210; b = 120; break;
    case LED_PRESET_CUSTOM_WEB:   r = cfg.ledCustomR; g = cfg.ledCustomG; b = cfg.ledCustomB; break;
    case LED_PRESET_OFF:          r = 90;  g = 90;  b = 95;  break;
    case LED_PRESET_BREATHING:    r = 255; g = 195; b = 115; break;
    case LED_PRESET_COMET:        r = 255; g = 210; b = 60;  break;
    case LED_PRESET_FIRE:         r = 255; g = 75;  b = 15;  break;
    case LED_PRESET_AURORA:       r = 35;  g = 220; b = 175; break;
    case LED_PRESET_SUNSET:       r = 245; g = 78;  b = 125; break;
    case LED_PRESET_TWINKLE:      r = 255; g = 230; b = 170; break;
    case LED_PRESET_COLOR_WIPE:   r = 45;  g = 165; b = 255; break;
    default:                      r = 255; g = 175; b = 80;  break;
  }
}
