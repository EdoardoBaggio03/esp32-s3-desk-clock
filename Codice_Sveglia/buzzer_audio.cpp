#include "buzzer_audio.h"

#include <esp_arduino_version.h>
#include <math.h>

static constexpr uint8_t  BUZZER_LEDC_RES_BITS  = 10;
static constexpr uint16_t BUZZER_FULL_DUTY_10B  = 512; // 50% duty per massimo volume sveglia/timer
static constexpr uint8_t  BUZZER_LEDC_CH_2X     = 4;
static constexpr unsigned long PREVIEW_MAX_MS   = 1450UL;

static const char* const TONE_NAMES[BUZZ_TONE_COUNT] = {
  "Classico",
  "Doppio Beep",
  "Sveglia Digital",
  "Crescente",
  "Dolce Melodia",
  "Sirena"
};

static const char* const TONE_SHORT_NAMES[BUZZ_TONE_COUNT] = {
  "Classico",
  "Doppio",
  "Digital",
  "Cresc.",
  "Dolce",
  "Sirena"
};

static const BuzzerAudio::ToneStep SEQ_POMO[] = {
  {2000, 130, 65}, {2000, 130, 65}, {2500, 220, 0}
};

BuzzerAudio::BuzzerAudio()
    : _pin(255),
      _attached(false),
      _mode(MODE_IDLE),
      _toneProfile(BUZZ_TONE_CLASSIC),
      _hapticTimer(nullptr),
      _seq(nullptr),
      _seqLen(0),
      _seqIdx(0),
      _stepStartMs(0),
      _toneOn(false),
      _profileStartMs(0),
      _lastSweepMs(0),
      _lastFreq(0),
      _lastDuty(0) {}

void BuzzerAudio::onHapticTimerOff(void* arg) {
  BuzzerAudio* self = static_cast<BuzzerAudio*>(arg);
  if (!self || !self->_attached || self->_pin == 255) return;
  // Se nel frattempo non è partito un tono pieno (sveglia/anteprima), azzera il duty
  if (self->_mode == MODE_IDLE) {
#if defined(ESP_ARDUINO_VERSION) && (ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0))
    ledcWrite(self->_pin, 0);
#else
    ledcWrite(BUZZER_LEDC_CH_2X, 0);
#endif
    self->_lastDuty = 0;
  }
}

void BuzzerAudio::begin(uint8_t pin) {
  _pin = pin;
  pinMode(_pin, OUTPUT);
  digitalWrite(_pin, LOW);
#if defined(ESP_ARDUINO_VERSION) && (ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0))
  _attached = ledcAttach(_pin, 1000, BUZZER_LEDC_RES_BITS);
  if (_attached) {
    ledcWrite(_pin, 0);
  }
#else
  ledcSetup(BUZZER_LEDC_CH_2X, 1000, BUZZER_LEDC_RES_BITS);
  ledcAttachPin(_pin, BUZZER_LEDC_CH_2X);
  ledcWrite(BUZZER_LEDC_CH_2X, 0);
  _attached = true;
#endif

  if (!_hapticTimer) {
    esp_timer_create_args_t tArgs = {};
    tArgs.callback = &BuzzerAudio::onHapticTimerOff;
    tArgs.arg = this;
    tArgs.dispatch_method = ESP_TIMER_TASK;
    tArgs.name = "hapticOff";
    esp_timer_create(&tArgs, &_hapticTimer);
  }

  _lastFreq = 0;
  _lastDuty = 0;
}

void BuzzerAudio::triggerHapticPulse(uint16_t freqHz, uint16_t duty10b, uint32_t durUs) {
  if (!_attached || _pin == 255) return;
  // Non sovrascrivere mai sveglia, anteprima o sequenza Pomodoro attiva
  if (_mode != MODE_IDLE) return;

  if (_hapticTimer) {
    esp_timer_stop(_hapticTimer);
  }

#if defined(ESP_ARDUINO_VERSION) && (ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0))
  ledcChangeFrequency(_pin, freqHz, BUZZER_LEDC_RES_BITS);
  ledcWrite(_pin, duty10b);
#else
  ledcSetup(BUZZER_LEDC_CH_2X, freqHz, BUZZER_LEDC_RES_BITS);
  ledcWrite(BUZZER_LEDC_CH_2X, duty10b);
#endif
  _lastFreq = freqHz;
  _lastDuty = duty10b;

  if (_hapticTimer) {
    esp_timer_start_once(_hapticTimer, durUs);
  }
}

void BuzzerAudio::setFullToneFreq(uint16_t freq) {
  if (!_attached || _pin == 255) return;
  const uint16_t targetDuty = (freq > 0) ? BUZZER_FULL_DUTY_10B : 0;
  if (freq == _lastFreq && targetDuty == _lastDuty) return;

  _lastFreq = freq;
  _lastDuty = targetDuty;

#if defined(ESP_ARDUINO_VERSION) && (ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0))
  if (freq > 0) {
    ledcChangeFrequency(_pin, freq, BUZZER_LEDC_RES_BITS);
    ledcWrite(_pin, BUZZER_FULL_DUTY_10B);
  } else {
    ledcWrite(_pin, 0);
  }
#else
  if (freq > 0) {
    ledcSetup(BUZZER_LEDC_CH_2X, freq, BUZZER_LEDC_RES_BITS);
    ledcWrite(BUZZER_LEDC_CH_2X, BUZZER_FULL_DUTY_10B);
  } else {
    ledcWrite(BUZZER_LEDC_CH_2X, 0);
  }
#endif
}

void BuzzerAudio::stop() {
  if (_hapticTimer) {
    esp_timer_stop(_hapticTimer);
  }
  _mode = MODE_IDLE;
  _seq = nullptr;
  _seqLen = 0;
  _seqIdx = 0;
  _toneOn = false;
  setFullToneFreq(0);
}

void BuzzerAudio::startSeq(const ToneStep* seq, uint8_t len, unsigned long now) {
  if (_mode == MODE_ALERT) return;
  _mode = MODE_SEQ;
  if (_hapticTimer) {
    esp_timer_stop(_hapticTimer);
  }
  _seq = seq;
  _seqLen = len;
  _seqIdx = 0;
  _stepStartMs = now;
  _toneOn = (len > 0 && seq[0].freq > 0);
  setFullToneFreq(_toneOn ? seq[0].freq : 0);
}

void BuzzerAudio::playClick(unsigned long now, bool enabled, bool nightActive) {
  (void)now;
  if (!enabled || nightActive) return;
  triggerHapticPulse(HAPTIC_ROT_FREQ_HZ, HAPTIC_ROT_DUTY_10B, HAPTIC_ROT_DUR_US);
}

void BuzzerAudio::playConfirm(unsigned long now, bool enabled, bool nightActive) {
  (void)now;
  if (!enabled || nightActive) return;
  triggerHapticPulse(HAPTIC_BTN_FREQ_HZ, HAPTIC_BTN_DUTY_10B, HAPTIC_BTN_DUR_US);
}

void BuzzerAudio::playPomoDone(unsigned long now, bool enabled, bool nightActive) {
  if (!enabled || nightActive) return;
  startSeq(SEQ_POMO, 3, now);
}

void BuzzerAudio::playPreview(uint8_t toneProfile, unsigned long now) {
  if (_mode == MODE_ALERT) return;
  _toneProfile = (toneProfile < BUZZ_TONE_COUNT) ? toneProfile : (uint8_t)BUZZ_TONE_CLASSIC;
  _mode = MODE_PREVIEW;
  if (_hapticTimer) {
    esp_timer_stop(_hapticTimer);
  }
  _profileStartMs = now;
  _lastSweepMs = now - 25UL;
  updateProfile(now);
}

void BuzzerAudio::startAlert(uint8_t toneProfile, unsigned long now) {
  _toneProfile = (toneProfile < BUZZ_TONE_COUNT) ? toneProfile : (uint8_t)BUZZ_TONE_CLASSIC;
  _mode = MODE_ALERT;
  if (_hapticTimer) {
    esp_timer_stop(_hapticTimer);
  }
  _profileStartMs = now;
  _lastSweepMs = now - 25UL;
  updateProfile(now);
}

void BuzzerAudio::updateProfile(unsigned long now) {
  const unsigned long elapsed = now - _profileStartMs;

  if (_mode == MODE_PREVIEW && elapsed >= PREVIEW_MAX_MS) {
    stop();
    return;
  }

  switch (_toneProfile) {
    case BUZZ_TONE_CLASSIC: {
      const unsigned long phase = elapsed % 800UL;
      setFullToneFreq((phase < 260UL) ? 2000 : 0);
      break;
    }

    case BUZZ_TONE_DOUBLE: {
      const unsigned long phase = elapsed % 900UL;
      if (phase < 110UL || (phase >= 180UL && phase < 290UL)) {
        setFullToneFreq(2250);
      } else {
        setFullToneFreq(0);
      }
      break;
    }

    case BUZZ_TONE_DIGITAL: {
      const unsigned long phase = elapsed % 960UL;
      if (phase < 480UL) {
        const unsigned long sub = phase % 120UL;
        setFullToneFreq((sub < 65UL) ? 3100 : 0);
      } else {
        setFullToneFreq(0);
      }
      break;
    }

    case BUZZ_TONE_RISING: {
      if (now - _lastSweepMs < 20UL) return;
      _lastSweepMs = now;
      const unsigned long phase = elapsed % 1300UL;
      if (phase < 900UL) {
        const uint16_t f = (uint16_t)(900UL + (phase * 2000UL) / 900UL);
        setFullToneFreq(f);
      } else {
        setFullToneFreq(0);
      }
      break;
    }

    case BUZZ_TONE_MELODY: {
      static const uint16_t notes[5] = {523, 659, 784, 988, 1047};
      const unsigned long phase = elapsed % 1500UL;
      if (phase < 900UL) {
        const uint8_t idx = (uint8_t)(phase / 180UL);
        const unsigned long sub = phase % 180UL;
        setFullToneFreq((sub < 140UL && idx < 5) ? notes[idx] : 0);
      } else {
        setFullToneFreq(0);
      }
      break;
    }

    case BUZZ_TONE_SIREN: {
      if (now - _lastSweepMs < 20UL) return;
      _lastSweepMs = now;
      const float phaseRad = ((float)(elapsed % 1100UL) / 1100.0f) * 6.2831853f;
      const float wave = 0.5f - 0.5f * cosf(phaseRad);
      const uint16_t f = (uint16_t)(1100.0f + wave * 1450.0f);
      setFullToneFreq(f);
      break;
    }

    default:
      setFullToneFreq(0);
      break;
  }
}

void BuzzerAudio::update(unsigned long now) {
  if (_mode == MODE_IDLE) return;

  if (_mode == MODE_SEQ) {
    if (!_seq || _seqIdx >= _seqLen) {
      stop();
      return;
    }
    const ToneStep& st = _seq[_seqIdx];
    const unsigned long stepElapsed = now - _stepStartMs;

    if (_toneOn && stepElapsed >= (unsigned long)st.durMs) {
      _toneOn = false;
      setFullToneFreq(0);
    }

    const unsigned long stepTotal = (unsigned long)st.durMs + (unsigned long)st.gapMs;
    if (stepElapsed >= stepTotal) {
      _seqIdx++;
      if (_seqIdx < _seqLen) {
        _stepStartMs = now;
        _toneOn = (_seq[_seqIdx].freq > 0);
        setFullToneFreq(_toneOn ? _seq[_seqIdx].freq : 0);
      } else {
        stop();
      }
    }
    return;
  }

  updateProfile(now);
}

const char* BuzzerAudio::toneName(uint8_t toneProfile) {
  return (toneProfile < BUZZ_TONE_COUNT) ? TONE_NAMES[toneProfile] : TONE_NAMES[0];
}

const char* BuzzerAudio::toneShortName(uint8_t toneProfile) {
  return (toneProfile < BUZZ_TONE_COUNT) ? TONE_SHORT_NAMES[toneProfile] : TONE_SHORT_NAMES[0];
}
