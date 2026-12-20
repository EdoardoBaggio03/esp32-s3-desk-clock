#ifndef BUZZER_AUDIO_H
#define BUZZER_AUDIO_H

#include <Arduino.h>
#include <stdint.h>
#include "config_manager.h"

class BuzzerAudio {
public:
  struct ToneStep {
    uint16_t freq;
    uint16_t durMs;
    uint16_t gapMs;
  };

  BuzzerAudio();

  void begin(uint8_t pin);
  void stop();

  // Brevi feedback UI (rispettano buzzerEnabled e nightActive)
  void playClick(unsigned long now, bool enabled, bool nightActive);
  void playConfirm(unsigned long now, bool enabled, bool nightActive);
  void playPomoDone(unsigned long now, bool enabled, bool nightActive);

  // Anteprima breve (~1.4s) per la selezione del tono in Impostazioni
  void playPreview(uint8_t toneProfile, unsigned long now);

  // Allarme continuo (sveglia o timer scaduto) finché non si chiama stop()
  void startAlert(uint8_t toneProfile, unsigned long now);

  // Da chiamare ad ogni ciclo di loop() - 100% non bloccante (millis())
  void update(unsigned long now);

  bool isAlertActive() const { return _mode == MODE_ALERT; }

  static const char* toneName(uint8_t toneProfile);
  static const char* toneShortName(uint8_t toneProfile);

private:
  enum PlayMode : uint8_t {
    MODE_IDLE = 0,
    MODE_SEQ = 1,
    MODE_PREVIEW = 2,
    MODE_ALERT = 3
  };

  uint8_t _pin;
  bool _attached;
  PlayMode _mode;
  uint8_t _toneProfile;

  // Sequenza one-shot (click / confirm / pomo)
  const ToneStep* _seq;
  uint8_t _seqLen;
  uint8_t _seqIdx;
  unsigned long _stepStartMs;
  bool _toneOn;

  // Stato per profili sveglia / anteprima
  unsigned long _profileStartMs;
  unsigned long _lastSweepMs;
  uint16_t _lastFreq;

  void setFreq(uint16_t freq);
  void startSeq(const ToneStep* seq, uint8_t len, unsigned long now);
  void updateProfile(unsigned long now);
};

#endif // BUZZER_AUDIO_H
