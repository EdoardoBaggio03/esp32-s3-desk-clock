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

  void drawSplash(Adafruit_SPITFT& tft, bool darkMode, const char* subtitle);
  void renderFull(Adafruit_SPITFT& tft, const UiState& st);
  void renderDelta(Adafruit_SPITFT& tft, const UiState& prev, const UiState& curr);

private:
  AACanvas _canvas;
  QrCode _qr;
  char _lastQrUrl[40];

  static const UiTheme& themeFor(bool darkMode);

  // Elementi comuni
  void drawHeaderTitle(const UiTheme& th, const char* title);
  void drawWifiBadge(const UiTheme& th, bool connected, bool apMode);
  void drawPageDots(const UiTheme& th, Page activePage);
  void drawAlertBanner(const UiTheme& th, const UiState& st);

  void drawTempValueCentered(const UiTheme& th, float tempC, bool valid,
                             int16_t boxX, int16_t boxY, int16_t boxW, int16_t boxH,
                             const GFXfont* numFont, const GFXfont* unitFont, float degR);

  // Pagina 1: Orologio
  void drawClockDate(const UiTheme& th, const UiState& st);
  void drawClockCard(const UiTheme& th, const UiState& st);
  void drawClockTempCard(const UiTheme& th, const UiState& st);
  void drawClockHumCard(const UiTheme& th, const UiState& st);

  // Pagina 2: Pomodoro
  void drawPomodoroCard(const UiTheme& th, const UiState& st);
  void drawPomodoroPill(const UiTheme& th, const UiState& st);

  // Pagina 3: Clima
  void drawClimateTempCard(const UiTheme& th, const UiState& st);
  void drawClimateHumCard(const UiTheme& th, const UiState& st);
  void drawClimateComfortPill(const UiTheme& th, const UiState& st);

  // Pagina 4: Menu 2x2 su 3 pagine (9 app)
  void drawMenuHeader(const UiTheme& th, uint8_t menuPage);
  void drawMenuTile(const UiTheme& th, uint8_t idx, bool selected, const UiState& st);

  // Pagine Secondarie
  void drawSubLed(const UiTheme& th, const UiState& st);
  void drawSubAlarm(const UiTheme& th, const UiState& st);
  void drawSubTimerCardOnly(const UiTheme& th, const UiState& st);
  void drawSubTimer(const UiTheme& th, const UiState& st);
  void drawSubStopwatchCardOnly(const UiTheme& th, const UiState& st);
  void drawSubStopwatch(const UiTheme& th, const UiState& st);
  void drawSubWeather(const UiTheme& th, const UiState& st);
  void drawSubBreath(const UiTheme& th, const UiState& st);
  void drawSubBreathCardOnly(const UiTheme& th, const UiState& st);
  void drawSubSettings(const UiTheme& th, const UiState& st);
  void drawSubWebInfo(const UiTheme& th, const UiState& st);
  void drawSubSpeedtest(const UiTheme& th, const UiState& st);
};

#endif // UI_SCREENS_H
