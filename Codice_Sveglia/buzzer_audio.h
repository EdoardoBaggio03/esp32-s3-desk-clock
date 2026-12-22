#ifndef BUZZER_AUDIO_H
#define BUZZER_AUDIO_H

#include <Arduino.h>
#include <esp_timer.h>
#include <stdint.h>
#include "config_manager.h"

// ============================================================================
// PARAMETRI FEEDBACK APTICO ENCODER & TOUCH (Buzzer passivo su GPIO 2)
// Timer LEDC a 10 bit (duty range 0..1023).
// Non usa ledcWriteTone() (che forzerebbe duty 50% = 512 = volume massimo),
// ma micro-impulsi a duty bassissimo (~2.7% - 4.1%) spenti via esp_timer hardware
// al microsecondo esatto per simulare uno scatto meccanico/aptico discreto.
// ============================================================================
#define HAPTIC_ROT_FREQ_HZ     920U    // Frequenza scatto rotazione (Hz) - resa secca/tattile
#define HAPTIC_ROT_DUTY_10B    28U     // Duty 10-bit su 1023 (~2.7% duty cycle)
#define HAPTIC_ROT_DUR_US      2400UL  // Durata micro-impulso rotazione: 2.4 ms (2400 us)

#define HAPTIC_BTN_FREQ_HZ     1180U   // Frequenza click pulsante / touch (Hz)
#define HAPTIC_BTN_DUTY_10B    42U     // Duty 10-bit su 1023 (~4.1% duty cycle)
#define HAPTIC_BTN_DUR_US      4400UL  // Durata micro-impulso click: 4.4 ms (4400 us)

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

  // Feedback aptici ultra-brevi e silenziosi per rotazione encoder e click/touch
  void playClick(unsigned long now, bool enabled, bool nightActive);
  void playConfirm(unsigned long now, bool enabled, bool nightActive);

  // Avviso fine sessione Pomodoro (volume pieno)
  void playPomoDone(unsigned long now, bool enabled, bool nightActive);

  // Anteprima breve (~1.45s, volume pieno) per selezione tono in Impostazioni
  void playPreview(uint8_t toneProfile, unsigned long now);

  // Allarme continuo a volume pieno (sveglia o timer scaduto) finché non si chiama stop()
  void startAlert(uint8_t toneProfile, unsigned long now);

  // Da chiamare ad ogni ciclo di loop() - 100% non bloccante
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
  volatile PlayMode _mode;
  uint8_t _toneProfile;
  esp_timer_handle_t _hapticTimer;

  const ToneStep* _seq;
  uint8_t _seqLen;
  uint8_t _seqIdx;
  unsigned long _stepStartMs;
  bool _toneOn;

  unsigned long _profileStartMs;
  unsigned long _lastSweepMs;
  uint16_t _lastFreq;
  volatile uint16_t _lastDuty;

  static void onHapticTimerOff(void* arg);
  void triggerHapticPulse(uint16_t freqHz, uint16_t duty10b, uint32_t durUs);
  void setFullToneFreq(uint16_t freq);
  void startSeq(const ToneStep* seq, uint8_t len, unsigned long now);
  void updateProfile(unsigned long now);
};

#endif // BUZZER_AUDIO_H
