#include "buzzer_audio.h"

#include <esp_arduino_version.h>
#include <math.h>

static constexpr uint8_t BUZZER_LEDC_RES_BITS = 10;
static constexpr uint8_t BUZZER_LEDC_CH_2X    = 4;
static constexpr unsigned long PREVIEW_MAX_MS = 1450UL;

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

static const BuzzerAudio::ToneStep SEQ_CLICK[]   = {{2400, 14, 0}};
static const BuzzerAudio::ToneStep SEQ_CONFIRM[] = {{1800, 32, 12}, {2600, 48, 0}};
static const BuzzerAudio::ToneStep SEQ_POMO[]    = {{2000, 130, 65}, {2000, 130, 65}, {2500, 220, 0}};

BuzzerAudio::BuzzerAudio()
    : _pin(255),
      _attached(false),
      _mode(MODE_IDLE),
      _toneProfile(BUZZ_TONE_CLASSIC),
      _seq(nullptr),
      _seqLen(0),
      _seqIdx(0),
      _stepStartMs(0),
      _toneOn(false),
      _profileStartMs(0),
      _lastSweepMs(0),
      _lastFreq(0) {}

void BuzzerAudio::begin(uint8_t pin) {
  _pin = pin;
  pinMode(_pin, OUTPUT);
  digitalWrite(_pin, LOW);
#if defined(ESP_ARDUINO_VERSION) && (ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0))
  _attached = ledcAttach(_pin, 2000, BUZZER_LEDC_RES_BITS);
  if (_attached) {
    ledcWriteTone(_pin, 0);
  }
#else
  ledcSetup(BUZZER_LEDC_CH_2X, 2000, BUZZER_LEDC_RES_BITS);
  ledcAttachPin(_pin, BUZZER_LEDC_CH_2X);
  ledcWriteTone(BUZZER_LEDC_CH_2X, 0);
  _attached = true;
#endif
  _lastFreq = 0;
}

void BuzzerAudio::setFreq(uint16_t freq) {
  if (!_attached || _pin == 255) return;
  if (freq == _lastFreq) return;
  _lastFreq = freq;
#if defined(ESP_ARDUINO_VERSION) && (ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0))
  ledcWriteTone(_pin, freq);
#else
  ledcWriteTone(BUZZER_LEDC_CH_2X, freq);
#endif
}

void BuzzerAudio::stop() {
  _mode = MODE_IDLE;
  _seq = nullptr;
  _seqLen = 0;
  _seqIdx = 0;
  _toneOn = false;
  setFreq(0);
}

void BuzzerAudio::startSeq(const ToneStep* seq, uint8_t len, unsigned long now) {
  if (_mode == MODE_ALERT) return; // Non interrompere un allarme attivo con un click
  _mode = MODE_SEQ;
  _seq = seq;
  _seqLen = len;
  _seqIdx = 0;
  _stepStartMs = now;
  _toneOn = (len > 0 && seq[0].freq > 0);
  setFreq(_toneOn ? seq[0].freq : 0);
}

void BuzzerAudio::playClick(unsigned long now, bool enabled, bool nightActive) {
  if (!enabled || nightActive) return;
  startSeq(SEQ_CLICK, 1, now);
}

void BuzzerAudio::playConfirm(unsigned long now, bool enabled, bool nightActive) {
  if (!enabled || nightActive) return;
  startSeq(SEQ_CONFIRM, 2, now);
}

void BuzzerAudio::playPomoDone(unsigned long now, bool enabled, bool nightActive) {
  if (!enabled || nightActive) return;
  startSeq(SEQ_POMO, 3, now);
}

void BuzzerAudio::playPreview(uint8_t toneProfile, unsigned long now) {
  if (_mode == MODE_ALERT) return;
  _toneProfile = (toneProfile < BUZZ_TONE_COUNT) ? toneProfile : BUZZ_TONE_CLASSIC;
  _mode = MODE_PREVIEW;
  _profileStartMs = now;
  _lastSweepMs = now - 25UL;
  updateProfile(now);
}

void BuzzerAudio::startAlert(uint8_t toneProfile, unsigned long now) {
  _toneProfile = (toneProfile < BUZZ_TONE_COUNT) ? toneProfile : BUZZ_TONE_CLASSIC;
  _mode = MODE_ALERT;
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
      // Beep singolo cadenzato: 260 ms ON (2000 Hz), 540 ms OFF
      const unsigned long phase = elapsed % 800UL;
      setFreq((phase < 260UL) ? 2000 : 0);
      break;
    }

    case BUZZ_TONE_DOUBLE: {
      // Doppio beep rapido con pausa: 110 ON, 70 OFF, 110 ON, 610 OFF
      const unsigned long phase = elapsed % 900UL;
      if (phase < 110UL || (phase >= 180UL && phase < 290UL)) {
        setFreq(2250);
      } else {
        setFreq(0);
      }
      break;
    }

    case BUZZ_TONE_DIGITAL: {
      // 4 bip veloci stile Casio: 4 x (65 ON + 55 OFF) = 480 ms, poi 480 ms pausa
      const unsigned long phase = elapsed % 960UL;
      if (phase < 480UL) {
        const unsigned long sub = phase % 120UL;
        setFreq((sub < 65UL) ? 3100 : 0);
      } else {
        setFreq(0);
      }
      break;
    }

    case BUZZ_TONE_RISING: {
      // Frequenza crescente progressiva: 900 Hz -> 2900 Hz in 900 ms + 400 ms pausa
      if (now - _lastSweepMs < 20UL) return;
      _lastSweepMs = now;
      const unsigned long phase = elapsed % 1300UL;
      if (phase < 900UL) {
        const uint16_t f = (uint16_t)(900UL + (phase * 2000UL) / 900UL);
        setFreq(f);
      } else {
        setFreq(0);
      }
      break;
    }

    case BUZZ_TONE_MELODY: {
      // Arpeggio morbido C5 - E5 - G5 - B5 - C6 con pausa rilassante
      static const uint16_t notes[5] = {523, 659, 784, 988, 1047};
      const unsigned long phase = elapsed % 1500UL;
      if (phase < 900UL) {
        const uint8_t idx = (uint8_t)(phase / 180UL);
        const unsigned long sub = phase % 180UL;
        setFreq((sub < 140UL && idx < 5) ? notes[idx] : 0);
      } else {
        setFreq(0);
      }
      break;
    }

    case BUZZ_TONE_SIREN: {
      // Oscillazione sinusoidale continua 1100 Hz <-> 2550 Hz (ciclo 1100 ms)
      if (now - _lastSweepMs < 20UL) return;
      _lastSweepMs = now;
      const float phaseRad = ((float)(elapsed % 1100UL) / 1100.0f) * 6.2831853f;
      const float wave = 0.5f - 0.5f * cosf(phaseRad);
      const uint16_t f = (uint16_t)(1100.0f + wave * 1450.0f);
      setFreq(f);
      break;
    }

    default:
      setFreq(0);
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
      setFreq(0);
    }

    const unsigned long stepTotal = (unsigned long)st.durMs + (unsigned long)st.gapMs;
    if (stepElapsed >= stepTotal) {
      _seqIdx++;
      if (_seqIdx < _seqLen) {
        _stepStartMs = now;
        _toneOn = (_seq[_seqIdx].freq > 0);
        setFreq(_toneOn ? _seq[_seqIdx].freq : 0);
      } else {
        stop();
      }
    }
    return;
  }

  // MODE_PREVIEW o MODE_ALERT
  updateProfile(now);
}

const char* BuzzerAudio::toneName(uint8_t toneProfile) {
  return (toneProfile < BUZZ_TONE_COUNT) ? TONE_NAMES[toneProfile] : TONE_NAMES[0];
}

const char* BuzzerAudio::toneShortName(uint8_t toneProfile) {
  return (toneProfile < BUZZ_TONE_COUNT) ? TONE_SHORT_NAMES[toneProfile] : TONE_SHORT_NAMES[0];
}
