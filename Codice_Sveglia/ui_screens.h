#ifndef UI_SCREENS_H
#define UI_SCREENS_H

#include <Arduino.h>
#include <Adafruit_SPITFT.h>
#include "qr_gen.h"
#include "ui_gfx.h"
#include "ui_theme.h"

class UiRenderer {
public:
  UiRenderer();

  bool begin();
  bool isReady() const { return _canvas.isReady(); }
  bool isCanvasInPsram() const { return _canvas.isInPsram(); }

  void drawSplash(Adafruit_SPITFT& tft, bool darkMode, const char* subtitle);
  void drawFactoryResetProgress(Adafruit_SPITFT& tft, bool darkMode,
                                const char* stepText, float progress,
                                const char* subText = nullptr);
  void drawBootResetHold(Adafruit_SPITFT& tft, bool darkMode,
                         uint8_t pct, uint8_t secLeft);
  void renderFull(Adafruit_SPITFT& tft, const UiState& st);
  void renderDelta(Adafruit_SPITFT& tft, const UiState& prev, const UiState& curr);

  // Restituisce l'hint contestuale corrente per il sensore Touch superiore (GPIO 4)
  static const char* touchHintFor(const UiState& st);

private:
  AACanvas _canvas;
  QrCode _qr;
  char _lastQrUrl[112];

  static const UiTheme& themeFor(bool darkMode);

  // Barra superiore: animazione Touch + Titolo + Hint Touch + Stato Rete
  void drawTouchPulseBar(const UiTheme& th, const UiState& st);
  void drawTopBar(const UiTheme& th, const UiState& st, const char* title);
  void drawPageDots(const UiTheme& th, Page activePage);
  void drawAlertBanner(const UiTheme& th, const UiState& st);

  void drawTempValueCentered(const UiTheme& th, float tempC, bool valid,
                             int16_t boxX, int16_t boxY, int16_t boxW, int16_t boxH,
                             const GFXfont* numFont, const GFXfont* unitFont, float degR);

  // Pagina 1: Home (Watchface 0=Braun, 1=Flip, 2=Analog)
  void drawClockHeroPanel(const UiTheme& th, const UiState& st, bool compactForCal);
  void drawFlipClockPanel(const UiTheme& th, const UiState& st, bool compactForCal);
  void drawHomeCalendarPillAt(const UiTheme& th, const UiState& st, const CalendarEvent& ev, int16_t pillY);
  void drawHomeCalendarPill(const UiTheme& th, const UiState& st, const CalendarEvent& ev);
  void drawHomeOutdoorPanel(const UiTheme& th, const UiState& st, bool compactForCal);
  void drawHomeStatusPanel(const UiTheme& th, const UiState& st, bool compactForCal);

  // Watchface 2: Analogico minimal stile Braun (Quadrante sx + 3 card impilate dx)
  void drawAnalogDialPanel(const UiTheme& th, const UiState& st, bool compactForCal);
  void drawAnalogMetaCard(const UiTheme& th, const UiState& st, bool compactForCal);
  void drawAnalogWeatherCard(const UiTheme& th, const UiState& st, bool compactForCal);
  void drawAnalogStatusCard(const UiTheme& th, const UiState& st, bool compactForCal);

  // Pagina 2: Focus Pomodoro
  void drawPomodoroCard(const UiTheme& th, const UiState& st);
  void drawPomodoroPill(const UiTheme& th, const UiState& st);

  // Pagina 3: Stanza IN (DHT22 Temp + Umidità + Comfort + Delta OUT)
  void drawClimateTempCard(const UiTheme& th, const UiState& st);
  void drawClimateHumCard(const UiTheme& th, const UiState& st);
  void drawClimateComfortStrip(const UiTheme& th, const UiState& st);

  // Pagina 4: Menu 2x2 su 3 pagine (11 app)
  void drawMenuTile(const UiTheme& th, uint8_t idx, bool selected, const UiState& st);

  // Pagine Secondarie
  void drawSubLed(const UiTheme& th, const UiState& st);
  void drawSubAlarm(const UiTheme& th, const UiState& st);
  void drawSubTimerCardOnly(const UiTheme& th, const UiState& st);
  void drawSubTimer(const UiTheme& th, const UiState& st);

  // Cronometro con redraw chirurgico separato (MM:SS a 1 Hz, .d decimi a 10 Hz < 0.4 ms)
  void drawSubStopwatchStatusRow(const UiTheme& th, const UiState& st);
  void drawSubStopwatchMainDigits(const UiTheme& th, const UiState& st);
  void drawSubStopwatchTenthsOnly(const UiTheme& th, const UiState& st);
  void drawSubStopwatchLapRow(const UiTheme& th, const UiState& st);
  void drawSubStopwatch(const UiTheme& th, const UiState& st);

  // Meteo esteso: Vista 0 = OGGI (Mattina/Pom/Sera), Vista 1 = 4 GIORNI
  void drawSubWeather(const UiTheme& th, const UiState& st);

  void drawSubBreath(const UiTheme& th, const UiState& st);
  void drawSubBreathCardOnly(const UiTheme& th, const UiState& st);
  void drawSubSettings(const UiTheme& th, const UiState& st);
  void drawSubCalendar(const UiTheme& th, const UiState& st);
  void drawSubPairing(const UiTheme& th, const UiState& st);
  void drawSubWebInfo(const UiTheme& th, const UiState& st);
  void drawSubFactoryResetCardOnly(const UiTheme& th, const UiState& st);
  void drawSubFactoryReset(const UiTheme& th, const UiState& st);
  void drawSubOtaCardOnly(const UiTheme& th, const UiState& st);
  void drawSubOta(const UiTheme& th, const UiState& st);

  void drawSubSpeedtestCoreOnly(const UiTheme& th, const UiState& st);
  void drawSubSpeedtest(const UiTheme& th, const UiState& st);
};

#endif // UI_SCREENS_H
