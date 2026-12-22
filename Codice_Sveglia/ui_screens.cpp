#include "ui_screens.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "buzzer_audio.h"
#include "led_effects.h"

#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSans9pt7b.h>

static const char* const GIORNI_IT[7] = {"DOM", "LUN", "MAR", "MER", "GIO", "VEN", "SAB"};
static const char* const MESI_IT[12]  = {"GEN", "FEB", "MAR", "APR", "MAG", "GIU",
                                         "LUG", "AGO", "SET", "OTT", "NOV", "DIC"};

static const char* const SCREEN_TIMEOUT_NAMES[SCR_TO_COUNT] = {
  "30s", "1 min", "2 min", "5 min", "10 min", "Mai"
};

static const char* const WATCHFACE_NAMES[WF_COUNT] = {
  "Braun", "Flip", "Analog"
};

static const char* const MENU_LABELS[MENU_ITEM_COUNT] = {
  "Luci", "Sveglia", "Timer", "Cronom.",
  "Meteo", "Respiro", "Speedtest", "Opzioni",
  "Agenda", "Collega", "WebApp"
};

// Griglia geometrica 4px rigorosa su 320x240
static constexpr int16_t SCR_W = 320;
static constexpr int16_t SCR_H = 240;

// Top Bar (y = 0..27)
static constexpr int16_t TOP_PULSE_H = 4;
static constexpr int16_t TOP_BAR_Y   = 5;
static constexpr int16_t TOP_BAR_H   = 22;
static constexpr int16_t TOP_RULE_Y  = 27;

// Pagina 1: Home (Ora + eventuale Pill Calendar + OUT Meteo + Stato)
static constexpr int16_t HOME_CLK_X       = 12;
static constexpr int16_t HOME_CLK_Y       = 32;
static constexpr int16_t HOME_CLK_W       = 296;
static constexpr int16_t HOME_CLK_H       = 112;

static constexpr int16_t HOME_CLK_CMP_Y   = 30;
static constexpr int16_t HOME_CLK_CMP_H   = 102;
static constexpr int16_t HOME_CAL_PILL_X  = 12;
static constexpr int16_t HOME_CAL_PILL_Y  = 136;
static constexpr int16_t HOME_CAL_PILL_W  = 296;
static constexpr int16_t HOME_CAL_PILL_H  = 22;

static constexpr int16_t HOME_ROW_Y       = 152;
static constexpr int16_t HOME_ROW_H       = 68;
static constexpr int16_t HOME_ROW_CMP_Y   = 162;
static constexpr int16_t HOME_ROW_CMP_H   = 60;
static constexpr int16_t HOME_OUT_X       = 12;
static constexpr int16_t HOME_OUT_W       = 188;
static constexpr int16_t HOME_MOD_X       = 208;
static constexpr int16_t HOME_MOD_W       = 100;

static uint32_t effectiveNowEpoch(const UiState& st) {
  if (st.currentEpoch > 1700000000U) return st.currentEpoch;
  if (st.calendar.serverTime > 1700000000U) return st.calendar.serverTime;
  return 0U;
}

static bool getHomeFeaturedEvent(const UiState& st, CalendarEvent& outEv) {
  if (!st.calendar.configured || !st.calendar.paired) return false;
  return CalendarService::getVisibleEvents(st.calendar, effectiveNowEpoch(st), &outEv, 1) > 0;
}

static void formatCalendarEventMeta(const CalendarEvent& ev, uint32_t nowEpoch,
                                    char* badgeOut, size_t badgeCap,
                                    char* dayOut, size_t dayCap,
                                    char* countOut, size_t countCap,
                                    bool& outInProgress) {
  outInProgress = false;
  if (badgeCap > 0) badgeOut[0] = '\0';
  if (dayCap > 0) dayOut[0] = '\0';
  if (countCap > 0) countOut[0] = '\0';

  int todayY = 0, todayM = 0, todayD = 0;
  int tomY = 0, tomM = 0, tomD = 0;
  bool hasRefDate = false;
  if (nowEpoch > 1700000000U) {
    time_t tNow = (time_t)nowEpoch;
    time_t tTom = (time_t)(nowEpoch + 86400U);
    struct tm tmN, tmT;
    if (localtime_r(&tNow, &tmN) && localtime_r(&tTom, &tmT)) {
      hasRefDate = true;
      todayY = tmN.tm_year + 1900; todayM = tmN.tm_mon + 1; todayD = tmN.tm_mday;
      tomY   = tmT.tm_year + 1900; tomM   = tmT.tm_mon + 1; tomD   = tmT.tm_mday;
    }
  }

  if (ev.allDay) {
    snprintf(badgeOut, badgeCap, "TUTTO IL GIORNO");
    if (strlen(ev.date) >= 10) {
      const int y = (ev.date[0] - '0') * 1000 + (ev.date[1] - '0') * 100 +
                    (ev.date[2] - '0') * 10   + (ev.date[3] - '0');
      const int m = (ev.date[5] - '0') * 10   + (ev.date[6] - '0');
      const int d = (ev.date[8] - '0') * 10   + (ev.date[9] - '0');
      if (hasRefDate && y == todayY && m == todayM && d == todayD) {
        snprintf(dayOut, dayCap, "OGGI");
      } else if (hasRefDate && y == tomY && m == tomM && d == tomD) {
        snprintf(dayOut, dayCap, "DOMANI");
      } else if (m >= 1 && m <= 12 && d >= 1 && d <= 31) {
        snprintf(dayOut, dayCap, "%02d/%02d", d, m);
      }
    }
    return;
  }

  if (ev.startEpoch > 1700000000U) {
    time_t tStart = (time_t)ev.startEpoch;
    struct tm tmS;
    if (localtime_r(&tStart, &tmS)) {
      const unsigned hh = (unsigned)(tmS.tm_hour % 24);
      const unsigned mm = (unsigned)(tmS.tm_min % 60);
      snprintf(badgeOut, badgeCap, "%02u:%02u", hh, mm);
      const int y = tmS.tm_year + 1900;
      const int m = tmS.tm_mon + 1;
      const int d = tmS.tm_mday;
      if (hasRefDate && y == todayY && m == todayM && d == todayD) {
        snprintf(dayOut, dayCap, "OGGI");
      } else if (hasRefDate && y == tomY && m == tomM && d == tomD) {
        snprintf(dayOut, dayCap, "DOMANI");
      } else {
        snprintf(dayOut, dayCap, "%02u/%02u", (unsigned)(d % 100), (unsigned)(m % 100));
      }
    }
  } else {
    snprintf(badgeOut, badgeCap, "--:--");
  }

  if (nowEpoch > 1700000000U && ev.startEpoch > 0U) {
    if (nowEpoch >= ev.startEpoch && (ev.endEpoch == 0U || nowEpoch < ev.endEpoch)) {
      outInProgress = true;
      snprintf(countOut, countCap, "IN CORSO");
    } else if (ev.startEpoch > nowEpoch) {
      const uint32_t diffMin = (ev.startEpoch - nowEpoch + 30U) / 60U;
      if (diffMin == 0U) {
        snprintf(countOut, countCap, "ORA");
      } else if (diffMin < 60U) {
        snprintf(countOut, countCap, "TRA %um", (unsigned)diffMin);
      } else if (diffMin < 1440U) {
        const unsigned h = (unsigned)(diffMin / 60U);
        const unsigned m = (unsigned)(diffMin % 60U);
        if (m == 0U) {
          snprintf(countOut, countCap, "TRA %uh", h);
        } else {
          snprintf(countOut, countCap, "TRA %uh %02um", h, m);
        }
      } else {
        snprintf(countOut, countCap, "TRA %ug", (unsigned)(diffMin / 1440U));
      }
    }
  }
}

// Pagina 2: Focus Pomodoro
static constexpr int16_t POMO_CARD_X = 12;
static constexpr int16_t POMO_CARD_Y = 32;
static constexpr int16_t POMO_CARD_W = 296;
static constexpr int16_t POMO_CARD_H = 132;

static constexpr int16_t POMO_PILL_X = 12;
static constexpr int16_t POMO_PILL_Y = 172;
static constexpr int16_t POMO_PILL_W = 296;
static constexpr int16_t POMO_PILL_H = 48;

// Pagina 3: Stanza IN (DHT22 esclusivo + confronto OUT)
static constexpr int16_t CLM_CARD_Y  = 32;
static constexpr int16_t CLM_CARD_W  = 144;
static constexpr int16_t CLM_CARD_H  = 116;
static constexpr int16_t CLM_TEMP_X  = 12;
static constexpr int16_t CLM_HUM_X   = 164;

static constexpr int16_t CLM_STRIP_X = 12;
static constexpr int16_t CLM_STRIP_Y = 156;
static constexpr int16_t CLM_STRIP_W = 296;
static constexpr int16_t CLM_STRIP_H = 64;

// Pagina 4: Menu 2x2 su 3 pagine
static constexpr int16_t MENU_TILE_W = 144;
static constexpr int16_t MENU_TILE_H = 88;
static constexpr int16_t MENU_GAP_X  = 8;
static constexpr int16_t MENU_GAP_Y  = 8;
static constexpr int16_t MENU_X0     = 12;
static constexpr int16_t MENU_Y0     = 34;

// Cronometro: box chirurgici separati per MM:SS (1 Hz) e .d decimi (10 Hz)
static constexpr int16_t SW_PANEL_X  = 12;
static constexpr int16_t SW_PANEL_Y  = 32;
static constexpr int16_t SW_PANEL_W  = 296;
static constexpr int16_t SW_PANEL_H  = 122;

static constexpr int16_t SW_STAT_X   = 28;
static constexpr int16_t SW_STAT_Y   = 39;
static constexpr int16_t SW_STAT_W   = 264;
static constexpr int16_t SW_STAT_H   = 16;

static constexpr int16_t SW_MAIN_X   = 32;
static constexpr int16_t SW_MAIN_Y   = 58;
static constexpr int16_t SW_MAIN_W   = 192;
static constexpr int16_t SW_MAIN_H   = 54;

static constexpr int16_t SW_TENTH_X  = 228;
static constexpr int16_t SW_TENTH_Y  = 64;
static constexpr int16_t SW_TENTH_W  = 52;
static constexpr int16_t SW_TENTH_H  = 48;

static constexpr int16_t SW_LAP_X    = 26;
static constexpr int16_t SW_LAP_Y    = 120;
static constexpr int16_t SW_LAP_W    = 268;
static constexpr int16_t SW_LAP_H    = 24;

UiRenderer::UiRenderer() : _canvas(SCR_W, SCR_H) {
  _lastQrUrl[0] = '\0';
}

bool UiRenderer::begin() {
  return _canvas.begin();
}

const UiTheme& UiRenderer::themeFor(bool darkMode) {
  return darkMode ? UI_THEME_DARK : UI_THEME_LIGHT;
}

const char* UiRenderer::touchHintFor(const UiState& st) {
  if (st.alarmRinging) {
    return (st.alarmSnoozeMin > 0) ? "TOUCH: SNOOZE" : "TOUCH: STOP";
  }
  if (st.timerRinging) {
    return "TOUCH: STOP";
  }
  if (st.subPage != SUB_NONE) {
    switch (st.subPage) {
      case SUB_WEATHER:
        return (st.weatherView == 0) ? "TOUCH: 4 GIORNI" : "TOUCH: OGGI";
      case SUB_STOPWATCH:
        if (st.swRunning) return "TOUCH: GIRO";
        return (st.swElapsedMs > 0UL) ? "TOUCH: RESET" : "TOUCH: HOME";
      case SUB_TIMER:
        if (!st.timerRunning && st.timerSecLeft != st.timerTotalSec) {
          return "TOUCH: RESET";
        }
        return "TOUCH: INDIETRO";
      case SUB_CALENDAR:
        if (!st.calendar.configured) return "TOUCH: INDIETRO";
        if (st.calendar.loading) return "AGGIORNO...";
        return st.calendar.paired ? "TOUCH: SYNC" : "TOUCH: INDIETRO";
      case SUB_PAIRING:
        return "TOUCH: INDIETRO";
      case SUB_FACTORY_RESET:
        return "TOUCH: ANNULLA";
      case SUB_OTA:
        return (st.ota.state == OTA_DOWNLOADING || st.ota.state == OTA_SUCCESS)
                   ? "FLASH IN CORSO"
                   : "TOUCH: ESCI";
      default:
        return "TOUCH: INDIETRO";
    }
  }
  switch (st.page) {
    case PAGE_CLOCK:    return "TOUCH: LUCI";
    case PAGE_POMODORO: return "TOUCH: RESET";
    case PAGE_CLIMATE:  return "TOUCH: TEMA";
    case PAGE_MENU:     return "TOUCH: HOME";
    default:            return "TOUCH: LUCI";
  }
}

// ==========================================
// TOP TOUCH ANIMATION BAR (PILL) + HEADER MORBIDO
// ==========================================
void UiRenderer::drawTouchPulseBar(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(0, 0, SCR_W, TOP_PULSE_H, th.bg);
  if (st.touchAnimActive && st.touchAnimPct <= 100) {
    const float p = (float)st.touchAnimPct / 100.0f;
    const float expand = sinf(p * 1.5707963f);
    float halfW = 18.0f + expand * 136.0f;
    if (halfW > 154.0f) halfW = 154.0f;
    const uint8_t alpha = (p < 0.65f) ? 255 : (uint8_t)((1.0f - (p - 0.65f) / 0.35f) * 255.0f);
    const uint16_t barCol = AACanvas::blend565(th.accent, th.bg, alpha);
    _canvas.fillRoundRectAA(160.0f - halfW, 0.5f, halfW * 2.0f, 3.0f, 1.5f, barCol);
  } else {
    // Pillola centrale morbida che indica la zona Touch superiore
    _canvas.fillRoundRectAA(144.0f, 1.0f, 32.0f, 2.0f, 1.0f, th.cardSubtle);
  }
}

void UiRenderer::drawTopBar(const UiTheme& th, const UiState& st, const char* title) {
  drawTouchPulseBar(th, st);
  _canvas.fillRect(0, TOP_BAR_Y, SCR_W, TOP_RULE_Y - TOP_BAR_Y + 1, th.bg);

  // Titolo contestuale a sinistra con margine morbido
  _canvas.drawLeftTextInBox(title, 14, TOP_BAR_Y, 152, TOP_BAR_H,
                            &FreeSansBold9pt7b, th.textPrimary);

  // Badge Hint Touch in forma PILL (o pillola discreta UPD vX.Y.Z in Home quando update disponibile)
  const bool showOtaTop = st.otaUpdateAvailable && (st.subPage == SUB_NONE) &&
                          (st.page == PAGE_CLOCK) && !st.alarmRinging && !st.timerRinging;
  const char* hint = touchHintFor(st);
  const bool lit = st.touchAnimActive;
  if (showOtaTop) {
    char updTag[20];
    if (st.otaLatestVersion[0] != '\0') {
      snprintf(updTag, sizeof(updTag), "UPD v%.10s", st.otaLatestVersion);
    } else {
      snprintf(updTag, sizeof(updTag), "UPD");
    }
    _canvas.drawTechPanel(170, 6, 118, 18, th.accent, th.accent, false, 0, 9.0f);
    _canvas.drawFittedText(updTag, 174, 6, 110, 18, nullptr, nullptr, th.bg, 4);
  } else {
    _canvas.drawTechPanel(170, 6, 118, 18,
                          lit ? th.accent : th.cardSubtle,
                          lit ? th.accent : th.cardBorder,
                          false, 0, 9.0f);
    _canvas.drawFittedText(hint, 176, 6, 106, 18,
                           nullptr, nullptr,
                           lit ? th.bg : th.textMuted, 4);
  }

  // Stato rete minimale morbido a destra (+ pallino Signal Orange statico se update disponibile in Home)
  if (st.apMode) {
    _canvas.fillCircleAA(299.0f, 15.0f, 3.5f, th.infoColor);
  } else {
    const uint16_t netCol = st.wifiConnected ? th.textPrimary : th.textMuted;
    _canvas.drawWifiIconAA(299.0f, 15.0f, 10.5f, netCol, st.wifiConnected);
    if (!st.wifiConnected) {
      _canvas.fillCircleAA(306.0f, 10.0f, 2.0f, th.accent);
    } else if (showOtaTop) {
      _canvas.fillCircleAA(309.0f, 9.0f, 3.0f, th.accent);
    }
  }
}

void UiRenderer::drawPageDots(const UiTheme& th, Page activePage) {
  _canvas.fillRect(100, 226, 120, 10, th.bg);
  // Indicatori pagina morbidi: pillola per la pagina attiva, punti tondi per le altre
  const float centers[4] = {127.0f, 149.0f, 171.0f, 193.0f};
  for (int i = 0; i < (int)PAGE_COUNT; i++) {
    if (i == (int)activePage) {
      _canvas.fillRoundRectAA(centers[i] - 9.0f, 228.0f, 18.0f, 4.0f, 2.0f, th.accent);
    } else {
      _canvas.fillCircleAA(centers[i], 230.0f, 2.0f, th.cardSubtle);
    }
  }
}

void UiRenderer::drawAlertBanner(const UiTheme& th, const UiState& st) {
  // Alone opaco arrotondato (14px) + banner sveglia/timer arrotondato (12px) sempre in primo piano
  _canvas.fillRoundRectAA(10.0f, 193.0f, 300.0f, 40.0f, 14.0f, th.bg);
  _canvas.drawTechPanel(12, 195, 296, 36, th.accent, th.accent, false, 0, 12.0f);
  if (st.alarmRinging) {
    _canvas.drawBellIconAA(34.0f, 213.0f, 16.0f, th.bg);
    const char* msg = (st.alarmSnoozeMin > 0) ? "SVEGLIA  |  TOUCH: SNOOZE" : "SVEGLIA ATTIVA  |  STOP";
    _canvas.drawFittedText(msg, 50, 195, 244, 36,
                           &FreeSansBold9pt7b, &FreeSans9pt7b, th.bg, 6);
  } else if (st.timerRinging) {
    _canvas.drawTimerIconAA(34.0f, 213.0f, 16.0f, th.bg);
    _canvas.drawFittedText("TIMER SCADUTO  |  STOP", 50, 195, 244, 36,
                           &FreeSansBold9pt7b, &FreeSans9pt7b, th.bg, 6);
  }
}

void UiRenderer::drawTempValueCentered(const UiTheme& th, float tempC, bool valid,
                                       int16_t boxX, int16_t boxY, int16_t boxW, int16_t boxH,
                                       const GFXfont* numFont, const GFXfont* unitFont, float degR) {
  char numBuf[10];
  if (valid) {
    snprintf(numBuf, sizeof(numBuf), "%.1f", tempC);
  } else {
    snprintf(numBuf, sizeof(numBuf), "--.-");
  }

  _canvas.setTextWrap(false);
  _canvas.setTextSize(1);

  int16_t nx1 = 0, ny1 = 0, ux1 = 0, uy1 = 0;
  uint16_t nw = 0, nh = 0, uw = 0, uh = 0;

  _canvas.setFont(numFont);
  _canvas.getTextBounds(numBuf, 0, 0, &nx1, &ny1, &nw, &nh);

  _canvas.setFont(unitFont);
  _canvas.getTextBounds("C", 0, 0, &ux1, &uy1, &uw, &uh);

  const float gapNumDeg = 3.0f;
  const float degDiam   = degR * 2.0f;
  const float gapDegC   = 2.5f;
  const float totalW    = (float)nw + gapNumDeg + degDiam + gapDegC + (float)uw;

  const float startX = (float)boxX + ((float)boxW - totalW) * 0.5f;
  const int16_t baseY = boxY + (boxH - (int16_t)nh) / 2 - ny1;

  _canvas.setFont(numFont);
  _canvas.setTextColor(th.textPrimary);
  _canvas.setCursor((int16_t)roundf(startX) - nx1, baseY);
  _canvas.print(numBuf);

  const float degCx = startX + (float)nw + gapNumDeg + degR;
  const float degCy = (float)(baseY + ny1) + degR + 2.0f;
  _canvas.drawCircleAA(degCx, degCy, degR, 1.5f, th.textMuted);

  _canvas.setFont(unitFont);
  _canvas.setTextColor(th.textMuted);
  const int16_t cX = (int16_t)roundf(degCx + degR + gapDegC) - ux1;
  _canvas.setCursor(cX, baseY);
  _canvas.print("C");
}

// ==========================================
// SPLASH SCREEN TECNICO
// ==========================================
void UiRenderer::drawSplash(Adafruit_SPITFT& tft, bool darkMode, const char* subtitle) {
  const UiTheme& th = themeFor(darkMode);
  _canvas.fillScreen(th.bg);

  _canvas.drawTechPanel(28, 56, 264, 128, th.card, th.cardBorder, true, th.accent, 16.0f);
  _canvas.fillRoundRectAA(48.0f, 76.0f, 24.0f, 4.0f, 2.0f, th.accent);
  _canvas.drawLeftTextInBox("ESP32-S3  N16R8", 80, 70, 180, 16, nullptr, th.textMuted);

  _canvas.drawLeftTextInBox("Sveglia Mimo", 48, 96, 224, 32,
                            &FreeSansBold12pt7b, th.textPrimary);
  _canvas.writeFastHLine(48, 134, 216, th.cardSubtle);
  _canvas.drawLeftTextInBox(subtitle, 48, 144, 224, 24,
                            &FreeSans9pt7b, th.textMuted);

  _canvas.pushFull(tft);
}

void UiRenderer::drawFactoryResetProgress(Adafruit_SPITFT& tft, bool darkMode,
                                          const char* stepText, float progress,
                                          const char* subText) {
  const UiTheme& th = themeFor(darkMode);
  _canvas.fillScreen(th.bg);

  _canvas.drawTechPanel(20, 36, 280, 168, th.card, th.accent, true, th.accent, 16.0f);
  _canvas.fillRoundRectAA(38.0f, 54.0f, 28.0f, 4.0f, 2.0f, th.accent);
  _canvas.drawLeftTextInBox("SVEGLIA MIMO", 74, 48, 196, 16, nullptr, th.textMuted);

  _canvas.drawLeftTextInBox("RESET IN CORSO...", 38, 72, 244, 28,
                            &FreeSansBold12pt7b, th.textPrimary);
  _canvas.drawLeftTextInBox(stepText ? stepText : "Attendere...", 38, 108, 244, 22,
                            &FreeSans9pt7b, th.accent);

  _canvas.drawPillProgress(38, 144, 244, 10, progress, th.cardSubtle, th.accent);

  if (subText && subText[0] != '\0') {
    _canvas.drawLeftTextInBox(subText, 38, 166, 244, 22, nullptr, th.textMuted);
  } else {
    _canvas.drawLeftTextInBox("Non scollegare l'alimentazione", 38, 166, 244, 22,
                              nullptr, th.textMuted);
  }

  _canvas.pushFull(tft);
}

void UiRenderer::drawBootResetHold(Adafruit_SPITFT& tft, bool darkMode,
                                   uint8_t pct, uint8_t secLeft) {
  const UiTheme& th = themeFor(darkMode);
  _canvas.fillScreen(th.bg);

  _canvas.drawTechPanel(20, 34, 280, 172, th.card, th.accent, true, th.accent, 16.0f);
  _canvas.fillRoundRectAA(38.0f, 52.0f, 28.0f, 4.0f, 2.0f, th.accent);
  _canvas.drawLeftTextInBox("EMERGENZA BOOT", 74, 46, 196, 16, nullptr, th.accent);

  _canvas.drawLeftTextInBox("RESET DI FABBRICA", 38, 70, 244, 26,
                            &FreeSansBold12pt7b, th.textPrimary);

  char msg[36];
  snprintf(msg, sizeof(msg), "Tieni premuto ancora %us...", (unsigned)secLeft);
  _canvas.drawLeftTextInBox(msg, 38, 104, 244, 22, &FreeSans9pt7b, th.textMuted);

  const float prog = (float)(pct > 100U ? 100U : pct) / 100.0f;
  _canvas.drawPillProgress(38, 138, 244, 12, prog, th.cardSubtle, th.accent);

  _canvas.drawFittedText("Rilascia ora per avviare normalmente", 32, 166, 256, 22,
                         nullptr, nullptr, th.textMuted, 4);

  _canvas.pushFull(tft);
}

// ==========================================
// PAGINA 1: HOME (ORA + OUT METEO ESTERNO + MODULO LIVE)
// Nessuna duplicazione di temperatura/umidità interna DHT22
// ==========================================
void UiRenderer::drawClockHeroPanel(const UiTheme& th, const UiState& st, bool compactForCal) {
  const int16_t clkY = compactForCal ? HOME_CLK_CMP_Y : HOME_CLK_Y;
  const int16_t clkH = compactForCal ? HOME_CLK_CMP_H : HOME_CLK_H;

  _canvas.fillRect(HOME_CLK_X, clkY, HOME_CLK_W, clkH, th.bg);
  _canvas.drawTechPanel(HOME_CLK_X, clkY, HOME_CLK_W, clkH,
                        th.card, th.cardBorder, false, 0, 16.0f);

  const int16_t tagY = clkY + (compactForCal ? 6 : 8);
  const char* modeTag = st.nightActive ? "NOTTE" : (st.windDownActive ? "TRAMONTO" : "ORA");
  _canvas.drawLeftTextInBox(modeTag, HOME_CLK_X + 16, tagY, 84, 12,
                            nullptr, st.nightActive ? th.accent : th.textMuted);

  if (st.snoozeActive) {
    char snzBuf[18];
    snprintf(snzBuf, sizeof(snzBuf), "SNZ %02u:%02u",
             (unsigned)(st.snoozeHour % 24U), (unsigned)(st.snoozeMinute % 60U));
    _canvas.fillCircleAA((float)(HOME_CLK_X + 194), (float)(tagY + 6), 2.4f, th.accent);
    _canvas.drawRightTextInBox(snzBuf, HOME_CLK_X + 198, tagY, 82, 12,
                               nullptr, th.accent);
  } else if (st.hasNextAlarm) {
    char alrBuf[18];
    snprintf(alrBuf, sizeof(alrBuf), "ALR %02u:%02u",
             (unsigned)(st.nextAlarmHour % 24U), (unsigned)(st.nextAlarmMinute % 60U));
    _canvas.fillCircleAA((float)(HOME_CLK_X + 194), (float)(tagY + 6), 2.4f, th.accent);
    _canvas.drawRightTextInBox(alrBuf, HOME_CLK_X + 198, tagY, 82, 12,
                               nullptr, th.accent);
  } else {
    char secTag[8];
    snprintf(secTag, sizeof(secTag), ":%02u", (unsigned)(st.second % 60U));
    _canvas.drawRightTextInBox(secTag, HOME_CLK_X + 232, tagY, 48, 12,
                               nullptr, th.textMuted);
  }

  // L'ora hero mantiene esattamente le dimensioni 44x68 stroke 8.0 senza alcuna compressione
  const uint16_t colonCol = (st.second % 2 == 0) ? th.accent : th.cardSubtle;
  const int16_t boxOffY = compactForCal ? 14 : 15;
  const int16_t boxSubH = compactForCal ? 16 : 18;
  _canvas.drawTimeDisplayAA(st.hour, st.minute,
                            HOME_CLK_X, clkY + boxOffY, HOME_CLK_W, clkH - boxSubH,
                            44.0f, 68.0f, 8.0f,
                            th.textPrimary, colonCol);
}

void UiRenderer::drawHomeCalendarPillAt(const UiTheme& th, const UiState& st,
                                        const CalendarEvent& ev, int16_t pillY) {
  _canvas.fillRect(HOME_CAL_PILL_X, pillY, HOME_CAL_PILL_W, HOME_CAL_PILL_H, th.bg);
  _canvas.drawTechPanel(HOME_CAL_PILL_X, pillY, HOME_CAL_PILL_W, HOME_CAL_PILL_H,
                        th.card, th.cardBorder, false, 0, 11.0f);

  char badge[20];
  char dayLbl[12];
  char cntLbl[18];
  bool inProg = false;
  formatCalendarEventMeta(ev, effectiveNowEpoch(st),
                          badge, sizeof(badge),
                          dayLbl, sizeof(dayLbl),
                          cntLbl, sizeof(cntLbl),
                          inProg);

  const uint16_t leadCol = inProg ? th.okColor : th.accent;
  _canvas.fillCircleAA((float)(HOME_CAL_PILL_X + 12), (float)(pillY + 11), 2.5f, leadCol);

  const char* leftTag = inProg ? "IN CORSO" : (ev.allDay ? (dayLbl[0] ? dayLbl : "OGGI") : badge);
  _canvas.drawLeftTextInBox(leftTag, HOME_CAL_PILL_X + 20, pillY, 54, HOME_CAL_PILL_H,
                            nullptr, leadCol);

  const bool showRight = (!inProg && !ev.allDay && cntLbl[0] != '\0');
  const int16_t titleW = showRight ? 156 : 212;
  _canvas.drawLeftTextInBox(ev.title, HOME_CAL_PILL_X + 76, pillY, titleW, HOME_CAL_PILL_H,
                            nullptr, th.textPrimary);

  if (showRight) {
    _canvas.drawRightTextInBox(cntLbl, HOME_CAL_PILL_X + 234, pillY, 52, HOME_CAL_PILL_H,
                               nullptr, th.textMuted);
  }
}

void UiRenderer::drawHomeCalendarPill(const UiTheme& th, const UiState& st, const CalendarEvent& ev) {
  drawHomeCalendarPillAt(th, st, ev, HOME_CAL_PILL_Y);
}

// ==========================================
// WATCHFACE 1: FLIP CLOCK RETRÒ A PALETTE
// ==========================================
void UiRenderer::drawFlipClockPanel(const UiTheme& th, const UiState& st, bool compactForCal) {
  const int16_t clkY = compactForCal ? HOME_CLK_CMP_Y : HOME_CLK_Y;
  const int16_t clkH = compactForCal ? HOME_CLK_CMP_H : HOME_CLK_H;
  const int16_t cardW = 138;
  const int16_t leftX = HOME_CLK_X;
  const int16_t rightX = HOME_CLK_X + cardW + 20; // 170 (gap centrale 20 px)
  const int16_t midY = clkY + 16 + (clkH - 18) / 2;

  _canvas.fillRect(HOME_CLK_X, clkY, HOME_CLK_W, clkH, th.bg);

  const float digW = compactForCal ? 38.0f : 40.0f;
  const float digH = compactForCal ? 56.0f : 62.0f;
  const float stroke = compactForCal ? 7.2f : 7.8f;
  const float digGap = compactForCal ? 16.0f : 18.0f;
  const float pairW = digW * 2.0f + digGap;
  const float digY = (float)midY - digH * 0.5f;

  auto drawSplitCard = [&](int16_t cx, uint8_t currVal, uint8_t prevVal, bool anim,
                           const char* topTag, uint16_t tagCol, bool rightAlignTag, bool tagDot) {
    _canvas.drawTechPanel(cx, clkY, cardW, clkH, th.card, th.cardBorder, false, 0, 14.0f);

    const uint8_t pct = anim ? (st.flipAnimPct > 100U ? 100U : st.flipAnimPct) : 100U;
    const uint8_t showVal = (anim && pct < 50U) ? prevVal : currVal;
    const float x0 = (float)cx + ((float)cardW - pairW) * 0.5f;

    _canvas.drawRoundedDigitAA((showVal / 10U) % 10U, x0, digY, digW, digH, stroke, th.textPrimary);
    _canvas.drawRoundedDigitAA(showVal % 10U, x0 + digW + digGap, digY, digW, digH, stroke, th.textPrimary);

    // Animazione flip non bloccante (Fase 1: chiusura paletta sup.; Fase 2: apertura paletta inf.)
    if (anim && pct < 100U) {
      const int16_t innerX = cx + 8;
      const int16_t innerW = cardW - 16;
      const int16_t topLim = clkY + 17;
      const int16_t botLim = clkY + clkH - 5;
      if (pct < 50U) {
        const float t = (float)pct / 50.0f;
        const int16_t halfH = midY - topLim;
        const int16_t flapH = (int16_t)roundf((float)halfH * cosf(t * 1.5707963f));
        const int16_t flapY = midY - flapH;
        if (flapY > topLim) {
          _canvas.fillRect(innerX, topLim, innerW, flapY - topLim, th.card);
        }
        if (flapH > 1) {
          const uint16_t shade = AACanvas::blend565(th.cardSubtle, th.card, (uint8_t)(45.0f + t * 145.0f));
          _canvas.fillRect(innerX, flapY, innerW, flapH, shade);
          _canvas.writeFastHLine(innerX, flapY, innerW, th.cardBorder);
        }
      } else {
        const float t = (float)(pct - 50U) / 50.0f;
        const int16_t halfH = botLim - (midY + 2);
        const int16_t sweepH = (int16_t)roundf((float)halfH * sinf(t * 1.5707963f));
        const int16_t edgeY = midY + 2 + sweepH;
        if (edgeY < botLim) {
          const uint16_t shade = AACanvas::blend565(th.cardSubtle, th.card, (uint8_t)((1.0f - t) * 120.0f));
          _canvas.fillRect(innerX, edgeY, innerW, botLim - edgeY, shade);
          _canvas.writeFastHLine(innerX, edgeY, innerW, th.cardBorder);
        }
      }
    }

    // Tag superiore discreto (modalità o ALR/SNZ/:SS)
    const int16_t tagY = clkY + 4;
    if (topTag && topTag[0]) {
      if (rightAlignTag) {
        if (tagDot) {
          _canvas.fillCircleAA((float)(cx + 42), (float)(tagY + 6), 2.2f, tagCol);
        }
        _canvas.drawRightTextInBox(topTag, cx + 46, tagY, cardW - 56, 12, nullptr, tagCol);
      } else {
        _canvas.drawLeftTextInBox(topTag, cx + 12, tagY, cardW - 24, 12, nullptr, tagCol);
      }
    }

    // Linea orizzontale centrale di divisione paletta + perni laterali
    _canvas.fillRect(cx + 2, midY - 1, cardW - 4, 2, th.bg);
    _canvas.writeFastHLine(cx + 4, midY + 1, cardW - 8, th.cardBorder);
    _canvas.fillRoundRectAA((float)(cx + 3), (float)(midY - 5), 4.0f, 10.0f, 2.0f, th.cardBorder);
    _canvas.fillRoundRectAA((float)(cx + cardW - 7), (float)(midY - 5), 4.0f, 10.0f, 2.0f, th.cardBorder);
  };

  const char* modeTag = st.nightActive ? "NOTTE" : (st.windDownActive ? "TRAMONTO" : "ORE");
  char rightTag[18];
  bool rightDot = false;
  uint16_t rightCol = th.textMuted;
  if (st.snoozeActive) {
    snprintf(rightTag, sizeof(rightTag), "SNZ %02u:%02u",
             (unsigned)(st.snoozeHour % 24U), (unsigned)(st.snoozeMinute % 60U));
    rightCol = th.accent;
    rightDot = true;
  } else if (st.hasNextAlarm) {
    snprintf(rightTag, sizeof(rightTag), "ALR %02u:%02u",
             (unsigned)(st.nextAlarmHour % 24U), (unsigned)(st.nextAlarmMinute % 60U));
    rightCol = th.accent;
    rightDot = true;
  } else {
    snprintf(rightTag, sizeof(rightTag), ":%02u", (unsigned)(st.second % 60U));
  }

  const bool animH = st.flipAnimActive && ((st.flipAnimMask & 1U) != 0U);
  const bool animM = st.flipAnimActive && ((st.flipAnimMask & 2U) != 0U);
  drawSplitCard(leftX, st.hour, st.flipPrevHour, animH,
                modeTag, st.nightActive ? th.accent : th.textMuted, false, false);
  drawSplitCard(rightX, st.minute, st.flipPrevMin, animM,
                rightTag, rightCol, true, rightDot);

  // Due punti centrali puliti a 1 Hz tra le due palette
  const uint16_t colonCol = (st.second % 2 == 0) ? th.accent : th.cardSubtle;
  _canvas.fillCircleAA(160.0f, (float)(midY - 12), 3.0f, colonCol);
  _canvas.fillCircleAA(160.0f, (float)(midY + 12), 3.0f, colonCol);
}

// ==========================================
// WATCHFACE 2: ANALOGICO MINIMAL STILE BRAUN
// ==========================================
void UiRenderer::drawAnalogDialPanel(const UiTheme& th, const UiState& st, bool compactForCal) {
  const int16_t dx = 12;
  const int16_t dy = compactForCal ? 30 : 32;
  const int16_t dw = compactForCal ? 162 : 172;
  const int16_t dh = compactForCal ? 162 : 188;

  _canvas.fillRect(dx, dy, dw, dh, th.bg);
  _canvas.drawTechPanel(dx, dy, dw, dh, th.card, th.cardBorder, false, 0, 16.0f);

  const float cx = (float)dx + (float)dw * 0.5f;
  const float cy = (float)dy + (float)dh * 0.5f;
  const float R  = compactForCal ? 67.0f : 76.0f;

  // Ghiera sottile esterna
  _canvas.drawCircleAA(cx, cy, R, 1.3f, th.cardBorder);

  // 12 tacche orarie (12/3/6/9 più marcate)
  static constexpr float DEG2RAD = 0.0174532925f;
  for (uint8_t i = 0; i < 12; ++i) {
    const float ang = ((float)i * 30.0f - 90.0f) * DEG2RAD;
    const float ca = cosf(ang);
    const float sa = sinf(ang);
    const bool cardinal = ((i % 3U) == 0U);
    const float rOut = R - 4.0f;
    const float rIn  = cardinal ? (R - 13.0f) : (R - 9.0f);
    const float rad  = cardinal ? 1.6f : 1.0f;
    const uint16_t col = cardinal ? th.textPrimary : th.textMuted;
    _canvas.drawCapsuleAA(cx + ca * rIn, cy + sa * rIn,
                          cx + ca * rOut, cy + sa * rOut, rad, col);
  }

  // Angoli lancette con avanzamento progressivo
  const float hAng = (((float)(st.hour % 12U) + (float)st.minute / 60.0f) * 30.0f - 90.0f) * DEG2RAD;
  const float mAng = (((float)st.minute + (float)st.second / 60.0f) * 6.0f - 90.0f) * DEG2RAD;
  const float sAng = ((float)st.second * 6.0f - 90.0f) * DEG2RAD;

  // Lancetta Ore (spessa arrotondata)
  const float hLen = R * 0.52f;
  _canvas.drawCapsuleAA(cx, cy, cx + cosf(hAng) * hLen, cy + sinf(hAng) * hLen,
                        compactForCal ? 2.6f : 3.0f, th.textPrimary);

  // Lancetta Minuti (lunga arrotondata)
  const float mLen = R * 0.75f;
  _canvas.drawCapsuleAA(cx, cy, cx + cosf(mAng) * mLen, cy + sinf(mAng) * mLen,
                        compactForCal ? 1.9f : 2.2f, th.textPrimary);

  // Lancetta Secondi sottile in Signal Orange con contrappeso corto
  const float sLen  = R * 0.82f;
  const float sTail = R * 0.16f;
  _canvas.drawCapsuleAA(cx - cosf(sAng) * sTail, cy - sinf(sAng) * sTail,
                        cx + cosf(sAng) * sLen,  cy + sinf(sAng) * sLen,
                        1.0f, th.accent);

  // Perno centrale
  _canvas.fillCircleAA(cx, cy, 4.4f, th.textPrimary);
  _canvas.fillCircleAA(cx, cy, 2.1f, th.accent);
}

void UiRenderer::drawAnalogMetaCard(const UiTheme& th, const UiState& st, bool compactForCal) {
  const int16_t x = compactForCal ? 182 : 192;
  const int16_t y = compactForCal ? 30  : 32;
  const int16_t w = compactForCal ? 126 : 116;
  const int16_t h = compactForCal ? 38  : 44;

  _canvas.fillRect(x, y, w, h, th.bg);
  const bool hi = st.snoozeActive || st.hasNextAlarm;
  _canvas.drawTechPanel(x, y, w, h, th.card, hi ? th.accent : th.cardBorder, hi, th.accent, 13.0f);

  const int16_t topY = y + (compactForCal ? 4 : 6);
  const int16_t valY = y + (compactForCal ? 17 : 20);
  char valBuf[16];

  if (st.snoozeActive) {
    _canvas.drawLeftTextInBox("SNOOZE", x + 14, topY, w - 20, 12, nullptr, th.accent);
    snprintf(valBuf, sizeof(valBuf), "%02u:%02u",
             (unsigned)(st.snoozeHour % 24U), (unsigned)(st.snoozeMinute % 60U));
    _canvas.drawLeftTextInBox(valBuf, x + 14, valY, w - 20, 18, &FreeSansBold9pt7b, th.accent);
  } else if (st.hasNextAlarm) {
    _canvas.drawLeftTextInBox("SVEGLIA", x + 14, topY, w - 20, 12, nullptr, th.accent);
    snprintf(valBuf, sizeof(valBuf), "%02u:%02u",
             (unsigned)(st.nextAlarmHour % 24U), (unsigned)(st.nextAlarmMinute % 60U));
    _canvas.drawLeftTextInBox(valBuf, x + 14, valY, w - 20, 18, &FreeSansBold9pt7b, th.textPrimary);
  } else {
    const char* modeLbl = st.nightActive ? "NOTTE" : (st.windDownActive ? "TRAMONTO" : "ORA");
    _canvas.drawLeftTextInBox(modeLbl, x + 14, topY, w - 20, 12, nullptr,
                              st.nightActive ? th.accent : th.textMuted);
    snprintf(valBuf, sizeof(valBuf), "%02u:%02u",
             (unsigned)(st.hour % 24U), (unsigned)(st.minute % 60U));
    _canvas.drawLeftTextInBox(valBuf, x + 14, valY, w - 20, 18, &FreeSansBold9pt7b, th.textPrimary);
  }
}

void UiRenderer::drawAnalogWeatherCard(const UiTheme& th, const UiState& st, bool compactForCal) {
  const int16_t x = compactForCal ? 182 : 192;
  const int16_t y = compactForCal ? 74  : 82;
  const int16_t w = compactForCal ? 126 : 116;
  const int16_t h = compactForCal ? 56  : 66;

  _canvas.fillRect(x, y, w, h, th.bg);
  _canvas.drawTechPanel(x, y, w, h, th.card, th.cardBorder, false, 0, 13.0f);

  const int16_t topPad = compactForCal ? 5 : 7;
  _canvas.fillRoundRectAA((float)(x + 10), (float)(y + topPad), 26.0f, 13.0f, 6.5f, th.cardSubtle);
  _canvas.drawFittedText("OUT", x + 10, y + topPad, 26, 13, nullptr, nullptr, th.accent, 2);
  _canvas.drawLeftTextInBox(st.weatherCity[0] ? st.weatherCity : "METEO",
                            x + 40, y + topPad, w - 46, 13, nullptr, th.textMuted);

  const float icY = (float)(y + (compactForCal ? 37 : 43));
  _canvas.drawWeatherIconAA((float)(x + 24), icY, compactForCal ? 21.0f : 23.0f,
                            st.weather.icon, th.accent, th.textMuted, th.infoColor);

  char tBuf[12];
  if (st.weather.valid) {
    snprintf(tBuf, sizeof(tBuf), "%.1f C", st.weather.tempCurrent);
  } else {
    snprintf(tBuf, sizeof(tBuf), "--.- C");
  }
  _canvas.drawLeftTextInBox(tBuf, x + 42, y + (compactForCal ? 21 : 25), w - 48, 19,
                            &FreeSansBold9pt7b, th.textPrimary);

  const char* desc = st.weather.loading ? "Sync..." : st.weather.desc;
  _canvas.drawLeftTextInBox(desc, x + 42, y + (compactForCal ? 41 : 47), w - 48, 12,
                            nullptr, th.textMuted);
}

void UiRenderer::drawAnalogStatusCard(const UiTheme& th, const UiState& st, bool compactForCal) {
  const int16_t x = compactForCal ? 182 : 192;
  const int16_t y = compactForCal ? 136 : 154;
  const int16_t w = compactForCal ? 126 : 116;
  const int16_t h = compactForCal ? 56  : 66;

  _canvas.fillRect(x, y, w, h, th.bg);
  const bool liveActive  = st.timerRunning || st.pomoRunning;
  const bool pomoBreak   = (!st.timerRunning && st.pomoRunning && st.pomoPhase != POMO_FOCUS);
  const uint16_t liveCol = pomoBreak ? th.okColor : th.accent;
  _canvas.drawTechPanel(x, y, w, h, th.card, liveActive ? liveCol : th.cardBorder,
                        liveActive, liveCol, 13.0f);

  const int16_t yTop = y + (compactForCal ? 5  : 7);
  const int16_t yMid = y + (compactForCal ? 20 : 25);
  const int16_t yBot = y + (compactForCal ? 40 : 47);

  if (st.timerRunning) {
    _canvas.drawLeftTextInBox("TIMER", x + 14, yTop, w - 20, 12, nullptr, th.accent);
    char tBuf[12];
    snprintf(tBuf, sizeof(tBuf), "%02lu:%02lu",
             (unsigned long)(st.timerSecLeft / 60UL), (unsigned long)(st.timerSecLeft % 60UL));
    _canvas.drawLeftTextInBox(tBuf, x + 14, yMid, w - 20, 20, &FreeSansBold9pt7b, th.textPrimary);
    _canvas.drawLeftTextInBox("Attivo", x + 14, yBot, w - 20, 12, nullptr, th.textMuted);
  } else if (st.pomoRunning) {
    _canvas.drawLeftTextInBox(pomoBreak ? "PAUSA" : "FOCUS", x + 14, yTop, w - 20, 12, nullptr, liveCol);
    char pBuf[12];
    const unsigned pSec = (st.pomoSecondsLeft > 0) ? (unsigned)st.pomoSecondsLeft : 0U;
    snprintf(pBuf, sizeof(pBuf), "%02u:%02u", (pSec / 60U) % 100U, pSec % 60U);
    _canvas.drawLeftTextInBox(pBuf, x + 14, yMid, w - 20, 20, &FreeSansBold9pt7b, th.textPrimary);
    const char* pSub = (st.pomoPhase == POMO_LONG_BREAK) ? "Lunga"
                       : (pomoBreak ? "Breve" : "Pomodoro");
    _canvas.drawLeftTextInBox(pSub, x + 14, yBot, w - 20, 12, nullptr, th.textMuted);
  } else {
    _canvas.drawLeftTextInBox("13 LED", x + 14, yTop, w - 20, 12, nullptr, th.textMuted);
    _canvas.drawLeftTextInBox(LedEffects::presetShortName(st.ledPreset),
                              x + 14, yMid, w - 20, 20, &FreeSansBold9pt7b,
                              (st.ledPreset == LED_PRESET_OFF) ? th.textMuted : th.textPrimary);
    char bBuf[16];
    if (st.ledPreset == LED_PRESET_OFF) {
      snprintf(bBuf, sizeof(bBuf), "Spenti");
    } else {
      const int pct = ((int)st.ledBrightness * 100) / LED_MAX_SAFE_BRIGHTNESS;
      snprintf(bBuf, sizeof(bBuf), "Lum %d%%", pct > 100 ? 100 : pct);
    }
    _canvas.drawLeftTextInBox(bBuf, x + 14, yBot, w - 20, 12, nullptr, th.textMuted);
  }
}

void UiRenderer::drawHomeOutdoorPanel(const UiTheme& th, const UiState& st, bool compactForCal) {
  const int16_t rowY = compactForCal ? HOME_ROW_CMP_Y : HOME_ROW_Y;
  const int16_t rowH = compactForCal ? HOME_ROW_CMP_H : HOME_ROW_H;

  _canvas.fillRect(HOME_OUT_X, rowY, HOME_OUT_W, rowH, th.bg);
  _canvas.drawTechPanel(HOME_OUT_X, rowY, HOME_OUT_W, rowH,
                        th.card, th.cardBorder, false, 0, 14.0f);

  const int16_t topPad = compactForCal ? 6 : 8;
  // Badge OUT in forma PILL morbida
  _canvas.fillRoundRectAA((float)(HOME_OUT_X + 12), (float)(rowY + topPad), 28.0f, 14.0f, 7.0f, th.cardSubtle);
  _canvas.drawFittedText("OUT", HOME_OUT_X + 12, rowY + topPad, 28, 14,
                         nullptr, nullptr, th.accent, 2);

  _canvas.drawLeftTextInBox(st.weatherCity[0] ? st.weatherCity : "ESTERNO",
                            HOME_OUT_X + 46, rowY + topPad, 130, 14,
                            nullptr, th.textMuted);

  const float iconCy = (float)(rowY + (compactForCal ? 39 : 44));
  const float iconSz = compactForCal ? 24.0f : 26.0f;
  _canvas.drawWeatherIconAA((float)(HOME_OUT_X + 30), iconCy, iconSz,
                            st.weather.icon, th.accent, th.textMuted, th.infoColor);

  char outTemp[12];
  if (st.weather.valid) {
    snprintf(outTemp, sizeof(outTemp), "%.1f C", st.weather.tempCurrent);
  } else {
    snprintf(outTemp, sizeof(outTemp), "--.- C");
  }
  _canvas.drawLeftTextInBox(outTemp, HOME_OUT_X + 54, rowY + (compactForCal ? 21 : 25), 122, 22,
                            &FreeSansBold12pt7b, th.textPrimary);

  const char* cond = st.weather.loading ? "Sync meteo..." : st.weather.desc;
  _canvas.drawLeftTextInBox(cond, HOME_OUT_X + 54, rowY + (compactForCal ? 44 : 49), 122, 12,
                            nullptr, th.textMuted);
}

void UiRenderer::drawHomeStatusPanel(const UiTheme& th, const UiState& st, bool compactForCal) {
  const int16_t rowY = compactForCal ? HOME_ROW_CMP_Y : HOME_ROW_Y;
  const int16_t rowH = compactForCal ? HOME_ROW_CMP_H : HOME_ROW_H;
  const int16_t yTop = rowY + (compactForCal ? 6 : 8);
  const int16_t yMid = rowY + (compactForCal ? 21 : 26);
  const int16_t yBot = rowY + (compactForCal ? 44 : 49);

  _canvas.fillRect(HOME_MOD_X, rowY, HOME_MOD_W, rowH, th.bg);
  const bool liveActive = st.timerRunning || st.pomoRunning;
  const bool pomoBreak  = (!st.timerRunning && st.pomoRunning && st.pomoPhase != POMO_FOCUS);
  const uint16_t liveCol = pomoBreak ? th.okColor : th.accent;
  _canvas.drawTechPanel(HOME_MOD_X, rowY, HOME_MOD_W, rowH,
                        th.card, liveActive ? liveCol : th.cardBorder,
                        liveActive, liveCol, 14.0f);

  if (st.timerRunning) {
    _canvas.drawLeftTextInBox("TIMER", HOME_MOD_X + 14, yTop, 74, 14,
                              nullptr, th.accent);
    char tBuf[12];
    snprintf(tBuf, sizeof(tBuf), "%02lu:%02lu",
             (unsigned long)(st.timerSecLeft / 60UL), (unsigned long)(st.timerSecLeft % 60UL));
    _canvas.drawLeftTextInBox(tBuf, HOME_MOD_X + 14, yMid, 76, 22,
                              &FreeSansBold9pt7b, th.textPrimary);
    _canvas.drawLeftTextInBox("Attivo", HOME_MOD_X + 14, yBot, 76, 12,
                              nullptr, th.textMuted);
  } else if (st.pomoRunning) {
    _canvas.drawLeftTextInBox(pomoBreak ? "PAUSA" : "FOCUS", HOME_MOD_X + 14, yTop, 74, 14,
                              nullptr, liveCol);
    char pBuf[12];
    const unsigned pSec = (st.pomoSecondsLeft > 0) ? (unsigned)st.pomoSecondsLeft : 0U;
    snprintf(pBuf, sizeof(pBuf), "%02u:%02u", (pSec / 60U) % 100U, pSec % 60U);
    _canvas.drawLeftTextInBox(pBuf, HOME_MOD_X + 14, yMid, 76, 22,
                              &FreeSansBold9pt7b, th.textPrimary);
    const char* pSub = (st.pomoPhase == POMO_LONG_BREAK) ? "Lunga"
                       : (pomoBreak ? "Breve" : "Pomodoro");
    _canvas.drawLeftTextInBox(pSub, HOME_MOD_X + 14, yBot, 76, 12,
                              nullptr, th.textMuted);
  } else {
    _canvas.drawLeftTextInBox("13 LED", HOME_MOD_X + 14, yTop, 76, 14,
                              nullptr, th.textMuted);
    _canvas.drawLeftTextInBox(LedEffects::presetShortName(st.ledPreset),
                              HOME_MOD_X + 14, yMid, 76, 22,
                              &FreeSansBold9pt7b,
                              (st.ledPreset == LED_PRESET_OFF) ? th.textMuted : th.textPrimary);
    char bBuf[16];
    if (st.ledPreset == LED_PRESET_OFF) {
      snprintf(bBuf, sizeof(bBuf), "Spenti");
    } else {
      const int pct = ((int)st.ledBrightness * 100) / LED_MAX_SAFE_BRIGHTNESS;
      snprintf(bBuf, sizeof(bBuf), "Lum %d%%", pct > 100 ? 100 : pct);
    }
    _canvas.drawLeftTextInBox(bBuf, HOME_MOD_X + 14, yBot, 76, 12,
                              nullptr, th.textMuted);
  }
}

// ==========================================
// PAGINA 2: FOCUS POMODORO (A CICLI AUTOMATICI)
// ==========================================
void UiRenderer::drawPomodoroCard(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(POMO_CARD_X, POMO_CARD_Y, POMO_CARD_W, POMO_CARD_H, th.bg);
  const bool isBreak  = (st.pomoPhase != POMO_FOCUS);
  const bool hi       = st.pomoRunning || st.pomoEditMode || isBreak;
  const uint16_t pCol = isBreak ? th.okColor : th.accent;
  _canvas.drawTechPanel(POMO_CARD_X, POMO_CARD_Y, POMO_CARD_W, POMO_CARD_H,
                        th.card, hi ? pCol : th.cardBorder, hi, pCol, 16.0f);

  const char* phaseLbl = "FOCUS";
  if (st.pomoEditMode) {
    phaseLbl = "IMPOSTA DURATA";
  } else if (st.pomoPhase == POMO_LONG_BREAK) {
    phaseLbl = "PAUSA LUNGA";
  } else if (st.pomoPhase == POMO_SHORT_BREAK) {
    phaseLbl = "PAUSA";
  }
  _canvas.drawLeftTextInBox(phaseLbl,
                            POMO_CARD_X + 16, POMO_CARD_Y + 9, 114, 12,
                            nullptr, hi ? pCol : th.textMuted);

  // 4 (o N) pallini di avanzamento del ciclo quando cicli automatici attivi
  if (st.pomoCycles && !st.pomoEditMode) {
    const uint8_t totDots = (st.pomoLongEvery >= 2 && st.pomoLongEvery <= 8) ? st.pomoLongEvery : 4;
    const float step = (totDots <= 5) ? 12.0f : 10.0f;
    const float totalW = (float)(totDots - 1U) * step;
    const float startX = (float)(POMO_CARD_X + POMO_CARD_W / 2) - totalW * 0.5f + 12.0f;
    const float dotY   = (float)(POMO_CARD_Y + 15);
    for (uint8_t i = 0; i < totDots; ++i) {
      const uint8_t idx1 = (uint8_t)(i + 1U);
      const bool done = (idx1 < st.pomoCycleIdx) || (isBreak && idx1 == st.pomoCycleIdx);
      const bool cur  = (!isBreak && idx1 == st.pomoCycleIdx);
      const uint16_t dCol = done ? th.okColor : (cur ? th.accent : th.cardSubtle);
      _canvas.fillCircleAA(startX + (float)i * step, dotY, cur ? 3.2f : 2.5f, dCol);
    }
  }

  const int totalSecInt = (st.pomoPhaseTotalSec > 0) ? st.pomoPhaseTotalSec : (st.pomoMinutes * 60);
  char durTag[16];
  snprintf(durTag, sizeof(durTag), "%d MIN", (totalSecInt + 59) / 60);
  _canvas.drawRightTextInBox(durTag, POMO_CARD_X + 216, POMO_CARD_Y + 9, 64, 12,
                             nullptr, th.textMuted);

  const uint8_t mm = (uint8_t)(st.pomoSecondsLeft / 60);
  const uint8_t ss = (uint8_t)(st.pomoSecondsLeft % 60);
  const uint16_t numCol = hi ? pCol : th.textPrimary;

  _canvas.drawTimeDisplayAA(mm, ss,
                            POMO_CARD_X, POMO_CARD_Y + 22, POMO_CARD_W, 82,
                            40.0f, 62.0f, 7.6f,
                            numCol, numCol);

  // Barra progresso PILL morbida
  const float totalSec = (totalSecInt > 0) ? (float)totalSecInt : 1.0f;
  const float progress = (float)st.pomoSecondsLeft / totalSec;
  _canvas.drawPillProgress(POMO_CARD_X + 22, POMO_CARD_Y + 114, POMO_CARD_W - 44, 6,
                           progress, th.cardSubtle, pCol);
}

void UiRenderer::drawPomodoroPill(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(POMO_PILL_X, POMO_PILL_Y, POMO_PILL_W, POMO_PILL_H, th.bg);
  const bool isBreak  = (st.pomoPhase != POMO_FOCUS);
  const uint16_t pCol = isBreak ? th.okColor : th.accent;

  if (st.pomoEditMode) {
    _canvas.drawTechPanel(POMO_PILL_X, POMO_PILL_Y, POMO_PILL_W, POMO_PILL_H,
                          th.accentSoft, th.accent, false, 0, 24.0f);
    _canvas.drawFittedText("Ruota minuti  |  Click conferma",
                           POMO_PILL_X + 14, POMO_PILL_Y, POMO_PILL_W - 28, POMO_PILL_H,
                           &FreeSansBold9pt7b, &FreeSans9pt7b, th.accent, 10);
  } else if (st.pomoRunning) {
    _canvas.drawTechPanel(POMO_PILL_X, POMO_PILL_Y, POMO_PILL_W, POMO_PILL_H,
                          pCol, pCol, false, 0, 24.0f);
    _canvas.drawPauseIconAA((float)(POMO_PILL_X + 28), (float)(POMO_PILL_Y + 24), 12.0f, th.bg);
    const char* runTxt = isBreak ? "Pausa in corso  |  Click pausa" : "In corso  |  Click pausa";
    _canvas.drawFittedText(runTxt,
                           POMO_PILL_X + 38, POMO_PILL_Y, POMO_PILL_W - 52, POMO_PILL_H,
                           &FreeSansBold9pt7b, &FreeSans9pt7b, th.bg, 8);
  } else {
    _canvas.drawTechPanel(POMO_PILL_X, POMO_PILL_Y, POMO_PILL_W, POMO_PILL_H,
                          th.card, th.cardBorder, false, 0, 24.0f);
    _canvas.drawPlayIconAA((float)(POMO_PILL_X + 28), (float)(POMO_PILL_Y + 24), 12.0f, pCol);
    _canvas.drawFittedText("Click avvia  |  2x Click durata",
                           POMO_PILL_X + 38, POMO_PILL_Y, POMO_PILL_W - 52, POMO_PILL_H,
                           &FreeSans9pt7b, nullptr, th.textPrimary, 8);
  }
}

// ==========================================
// PAGINA 3: STANZA IN (UNICA SCHERMATA CON DHT22 INTERNO + CONFRONTO OUT)
// ==========================================
void UiRenderer::drawClimateTempCard(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(CLM_TEMP_X, CLM_CARD_Y, CLM_CARD_W, CLM_CARD_H, th.bg);
  _canvas.drawTechPanel(CLM_TEMP_X, CLM_CARD_Y, CLM_CARD_W, CLM_CARD_H,
                        th.card, th.cardBorder, false, 0, 14.0f);

  _canvas.fillRoundRectAA((float)(CLM_TEMP_X + 12), (float)(CLM_CARD_Y + 10), 22.0f, 14.0f, 7.0f, th.cardSubtle);
  _canvas.drawFittedText("IN", CLM_TEMP_X + 12, CLM_CARD_Y + 10, 22, 14,
                         nullptr, nullptr, th.accent, 2);
  _canvas.drawLeftTextInBox("TEMP STANZA", CLM_TEMP_X + 40, CLM_CARD_Y + 10, 92, 14,
                            nullptr, th.textMuted);

  drawTempValueCentered(th, st.tempC, st.sensorValid,
                        CLM_TEMP_X + 8, CLM_CARD_Y + 36, CLM_CARD_W - 16, 52,
                        &FreeSansBold18pt7b, &FreeSans9pt7b, 3.0f);

  const float norm = st.sensorValid ? ((st.tempC - 15.0f) / 17.0f) : 0.0f;
  _canvas.drawPillProgress(CLM_TEMP_X + 16, CLM_CARD_Y + 99, CLM_CARD_W - 32, 6,
                           norm, th.cardSubtle, th.accent);
}

void UiRenderer::drawClimateHumCard(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(CLM_HUM_X, CLM_CARD_Y, CLM_CARD_W, CLM_CARD_H, th.bg);
  _canvas.drawTechPanel(CLM_HUM_X, CLM_CARD_Y, CLM_CARD_W, CLM_CARD_H,
                        th.card, th.cardBorder, false, 0, 14.0f);

  _canvas.fillRoundRectAA((float)(CLM_HUM_X + 12), (float)(CLM_CARD_Y + 10), 22.0f, 14.0f, 7.0f, th.cardSubtle);
  _canvas.drawFittedText("IN", CLM_HUM_X + 12, CLM_CARD_Y + 10, 22, 14,
                         nullptr, nullptr, th.textPrimary, 2);
  _canvas.drawLeftTextInBox("UMIDITA RH", CLM_HUM_X + 40, CLM_CARD_Y + 10, 92, 14,
                            nullptr, th.textMuted);

  char hBuf[10];
  if (st.sensorValid) {
    snprintf(hBuf, sizeof(hBuf), "%d%%", (int)roundf(st.humPct));
  } else {
    snprintf(hBuf, sizeof(hBuf), "--%%");
  }
  _canvas.drawFittedText(hBuf, CLM_HUM_X + 10, CLM_CARD_Y + 36, CLM_CARD_W - 20, 52,
                         &FreeSansBold18pt7b, &FreeSansBold12pt7b, th.textPrimary, 4);

  const float norm = st.sensorValid ? (st.humPct / 100.0f) : 0.0f;
  const uint16_t barCol = (st.humPct >= 35.0f && st.humPct <= 65.0f) ? th.okColor : th.warnColor;
  _canvas.drawPillProgress(CLM_HUM_X + 16, CLM_CARD_Y + 99, CLM_CARD_W - 32, 6,
                           norm, th.cardSubtle, barCol);
}

// Formula di Magnus per il calcolo del punto di rugiada (Dew Point in °C)
static float calcDewPointC(float tempC, float humPct) {
  static constexpr float MAGNUS_A = 17.625f;
  static constexpr float MAGNUS_B = 243.04f;
  const float rh = (humPct < 1.0f) ? 1.0f : ((humPct > 100.0f) ? 100.0f : humPct);
  const float gamma = logf(rh / 100.0f) + (MAGNUS_A * tempC) / (MAGNUS_B + tempC);
  const float denom = MAGNUS_A - gamma;
  if (fabsf(denom) < 0.001f) return tempC;
  return (MAGNUS_B * gamma) / denom;
}

void UiRenderer::drawClimateComfortStrip(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(CLM_STRIP_X, CLM_STRIP_Y, CLM_STRIP_W, CLM_STRIP_H, th.bg);
  _canvas.drawTechPanel(CLM_STRIP_X, CLM_STRIP_Y, CLM_STRIP_W, CLM_STRIP_H,
                        th.card, th.cardBorder, false, 0, 14.0f);

  uint16_t dotCol = th.textMuted;
  const char* headerTag = "DIAGNOSI INTERNA";
  const char* label = "Sensore DHT22...";
  bool isAdvice = false;

  if (st.sensorValid) {
    // 1. Verifica consiglio arieggiamento tramite Punto di Rugiada (Magnus) se IN e OUT validi
    if (st.weather.valid && st.weather.humidity >= 0) {
      const float dewIn  = calcDewPointC(st.tempC, st.humPct);
      const float dewOut = calcDewPointC(st.weather.tempCurrent, (float)st.weather.humidity);
      if (st.tempC > 24.0f && st.weather.tempCurrent < (st.tempC - 2.0f) && dewOut <= (dewIn + 1.0f)) {
        dotCol = th.okColor;
        headerTag = "CONSIGLIO ARIA";
        label = "ARIA FRESCA: APRI";
        isAdvice = true;
      } else if (st.humPct > 60.0f && dewOut < (dewIn - 1.5f)) {
        dotCol = th.okColor;
        headerTag = "CONSIGLIO ARIA";
        label = "ARIEGGIA STANZA";
        isAdvice = true;
      } else if (st.humPct > 65.0f && dewOut > (dewIn + 1.5f)) {
        dotCol = th.accent;
        headerTag = "CONSIGLIO ARIA";
        label = "TIENI CHIUSO";
        isAdvice = true;
      }
    }

    // 2. Fallback: diagnosi comfort standard
    if (!isAdvice) {
      if (st.humPct < 35.0f) {
        dotCol = th.warnColor; label = "Aria secca";
      } else if (st.humPct > 65.0f) {
        dotCol = th.warnColor; label = "Ambiente umido";
      } else {
        dotCol = th.okColor; label = "Comfort ottimale";
      }
    }
  }

  _canvas.fillCircleAA((float)(CLM_STRIP_X + 17), (float)(CLM_STRIP_Y + 16), 3.0f, dotCol);
  _canvas.drawLeftTextInBox(headerTag, CLM_STRIP_X + 26, CLM_STRIP_Y + 9, 132, 14,
                            nullptr, isAdvice ? dotCol : th.textMuted);
  if (isAdvice) {
    _canvas.fillRoundRectAA((float)(CLM_STRIP_X + 12), (float)(CLM_STRIP_Y + 29),
                            148.0f, 24.0f, 12.0f, dotCol);
    _canvas.drawFittedText(label, CLM_STRIP_X + 12, CLM_STRIP_Y + 29, 148, 24,
                           &FreeSansBold9pt7b, &FreeSans9pt7b, th.bg, 6);
  } else {
    _canvas.drawLeftTextInBox(label, CLM_STRIP_X + 14, CLM_STRIP_Y + 28, 150, 26,
                              &FreeSansBold9pt7b, th.textPrimary);
  }

  _canvas.writeFastVLine(CLM_STRIP_X + 170, CLM_STRIP_Y + 12, CLM_STRIP_H - 24, th.cardSubtle);
  _canvas.drawLeftTextInBox("ESTERNO OUT", CLM_STRIP_X + 182, CLM_STRIP_Y + 9, 102, 14,
                            nullptr, th.textMuted);

  char outCmp[24];
  if (st.weather.valid && st.sensorValid) {
    const float diff = st.tempC - st.weather.tempCurrent;
    snprintf(outCmp, sizeof(outCmp), "%.1fC (%+.0f)", st.weather.tempCurrent, diff);
  } else if (st.weather.valid) {
    snprintf(outCmp, sizeof(outCmp), "%.1f C", st.weather.tempCurrent);
  } else {
    snprintf(outCmp, sizeof(outCmp), "--.- C");
  }
  _canvas.drawLeftTextInBox(outCmp, CLM_STRIP_X + 182, CLM_STRIP_Y + 28, 102, 26,
                            &FreeSansBold9pt7b, th.accent);
}

// ==========================================
// PAGINA 4: MENU APP 2x2 SU 3 PAGINE (11 APP)
// ==========================================
void UiRenderer::drawMenuTile(const UiTheme& th, uint8_t idx, bool selected, const UiState& st) {
  if (idx >= MENU_ITEM_COUNT) return;
  const uint8_t localIdx = idx % 4;
  const uint8_t col = localIdx % 2;
  const uint8_t row = localIdx / 2;
  const int16_t x = MENU_X0 + (int16_t)col * (MENU_TILE_W + MENU_GAP_X);
  const int16_t y = MENU_Y0 + (int16_t)row * (MENU_TILE_H + MENU_GAP_Y);

  _canvas.fillRect(x, y, MENU_TILE_W, MENU_TILE_H, th.bg);
  _canvas.drawTechPanel(x, y, MENU_TILE_W, MENU_TILE_H,
                        selected ? th.accentSoft : th.card,
                        selected ? th.accent : th.cardBorder,
                        selected, th.accent, 14.0f);

  const float icx = (float)(x + 30);
  const float icy = (float)(y + 44);
  const uint16_t iconCol = selected ? th.accent : th.textPrimary;

  char subBuf[16];
  subBuf[0] = '\0';

  switch (idx) {
    case 0:
      _canvas.drawBulbIconAA(icx, icy, 26.0f, iconCol);
      snprintf(subBuf, sizeof(subBuf), "%s", LedEffects::presetShortName(st.ledPreset));
      break;
    case 1:
      _canvas.drawBellIconAA(icx, icy, 26.0f, iconCol);
      if (st.snoozeActive) {
        snprintf(subBuf, sizeof(subBuf), "SNZ %02u:%02u",
                 (unsigned)st.snoozeHour, (unsigned)st.snoozeMinute);
      } else if (st.hasNextAlarm) {
        snprintf(subBuf, sizeof(subBuf), "%02u:%02u",
                 (unsigned)st.nextAlarmHour, (unsigned)st.nextAlarmMinute);
      } else {
        snprintf(subBuf, sizeof(subBuf), "Spenta");
      }
      break;
    case 2:
      _canvas.drawTimerIconAA(icx, icy, 26.0f, iconCol);
      if (st.timerRunning || st.timerSecLeft > 0) {
        snprintf(subBuf, sizeof(subBuf), "%02lu:%02lu",
                 (unsigned long)(st.timerSecLeft / 60UL), (unsigned long)(st.timerSecLeft % 60UL));
      } else {
        snprintf(subBuf, sizeof(subBuf), "Pronto");
      }
      break;
    case 3:
      _canvas.drawStopwatchIconAA(icx, icy, 26.0f, iconCol);
      if (st.swRunning || st.swElapsedMs > 0) {
        const uint32_t totSec = st.swElapsedMs / 1000UL;
        snprintf(subBuf, sizeof(subBuf), "%02lu:%02lu",
                 (unsigned long)((totSec / 60UL) % 100UL), (unsigned long)(totSec % 60UL));
      } else {
        snprintf(subBuf, sizeof(subBuf), "00:00");
      }
      break;
    case 4:
      _canvas.drawWeatherIconAA(icx, icy, 28.0f, st.weather.icon, iconCol, th.textMuted, iconCol);
      if (st.weather.valid) {
        snprintf(subBuf, sizeof(subBuf), "%.1f C", st.weather.tempCurrent);
      } else {
        snprintf(subBuf, sizeof(subBuf), "4 giorni");
      }
      break;
    case 5:
      _canvas.drawBreathIconAA(icx, icy, 26.0f, iconCol);
      snprintf(subBuf, sizeof(subBuf), "4-4-4-4");
      break;
    case 6:
      _canvas.drawSpeedIconAA(icx, icy, 26.0f, iconCol);
      if (st.speedtest.phase == ST_DONE) {
        snprintf(subBuf, sizeof(subBuf), "%.0f Mbps", st.speedtest.downloadMbps);
      } else {
        snprintf(subBuf, sizeof(subBuf), "Rete");
      }
      break;
    case 7:
      _canvas.drawGearIconAA(icx, icy, 26.0f, iconCol);
      snprintf(subBuf, sizeof(subBuf), "Sistema");
      if (st.otaUpdateAvailable) {
        _canvas.fillCircleAA((float)(x + MENU_TILE_W - 14), (float)(y + 14), 3.5f, th.accent);
      }
      break;
    case 8: {
      _canvas.drawCalendarIconAA(icx, icy, 26.0f, iconCol);
      if (!st.calendar.configured) {
        snprintf(subBuf, sizeof(subBuf), "Config");
      } else if (!st.calendar.paired) {
        snprintf(subBuf, sizeof(subBuf), "Collega");
      } else {
        const uint8_t vis = CalendarService::getVisibleEvents(
            st.calendar, effectiveNowEpoch(st), nullptr, 0);
        if (vis == 1) {
          snprintf(subBuf, sizeof(subBuf), "1 evento");
        } else {
          snprintf(subBuf, sizeof(subBuf), "%u eventi", (unsigned)vis);
        }
      }
      break;
    }
    case 9:
      _canvas.drawQrLinkIconAA(icx, icy, 26.0f, iconCol);
      if (!st.calendar.configured) {
        snprintf(subBuf, sizeof(subBuf), "Secret");
      } else {
        snprintf(subBuf, sizeof(subBuf), st.calendar.paired ? "Attivo" : "QR Mimo");
      }
      break;
    case 10:
    default:
      _canvas.drawGlobeIconAA(icx, icy, 26.0f, iconCol);
      snprintf(subBuf, sizeof(subBuf), "QR & IP");
      break;
  }

  _canvas.drawLeftTextInBox(MENU_LABELS[idx], x + 54, y + 20, 78, 22,
                            &FreeSansBold9pt7b, selected ? th.accent : th.textPrimary);
  _canvas.drawLeftTextInBox(subBuf, x + 54, y + 48, 78, 18,
                            &FreeSans9pt7b, th.textMuted);
}

// ==========================================
// SUB 1: LUCI LED (13 WS2812B)
// ==========================================
void UiRenderer::drawSubLed(const UiTheme& th, const UiState& st) {
  drawTopBar(th, st, "LUCI / 13 LED");

  const bool sel0 = (st.subCursor == 0);
  _canvas.drawTechPanel(12, 34, 296, 82,
                        (sel0 && st.subEditing) ? th.accentSoft : th.card,
                        sel0 ? th.accent : th.cardBorder,
                        sel0, th.accent, 14.0f);

  AppConfig tmpCfg;
  tmpCfg.ledCustomR = st.ledCustomR;
  tmpCfg.ledCustomG = st.ledCustomG;
  tmpCfg.ledCustomB = st.ledCustomB;
  uint8_t sr = 255, sg = 175, sb = 80;
  LedEffects::presetSwatchRgb(st.ledPreset, tmpCfg, sr, sg, sb);
  const uint16_t swatchCol = (st.ledPreset == LED_PRESET_OFF)
                                 ? th.cardSubtle
                                 : AACanvas::rgb888to565(sr, sg, sb);
  _canvas.fillRoundRectAA(26.0f, 55.0f, 32.0f, 40.0f, 9.0f, swatchCol);
  _canvas.drawRoundRectAA(26.0f, 55.0f, 32.0f, 40.0f, 9.0f, 1.0f, th.cardBorder);

  _canvas.drawLeftTextInBox(st.subEditing && sel0 ? "RUOTA PRESET" : "EFFETTO ATTIVO",
                            70, 44, 218, 16, nullptr, sel0 ? th.accent : th.textMuted);
  _canvas.drawLeftTextInBox(LedEffects::presetName(st.ledPreset), 70, 68, 218, 32,
                            &FreeSansBold12pt7b, th.textPrimary);

  const bool sel1 = (st.subCursor == 1);
  _canvas.drawTechPanel(12, 124, 296, 62,
                        (sel1 && st.subEditing) ? th.accentSoft : th.card,
                        sel1 ? th.accent : th.cardBorder,
                        sel1, th.accent, 14.0f);

  const int clampedBri = (st.ledBrightness > LED_MAX_SAFE_BRIGHTNESS) ? LED_MAX_SAFE_BRIGHTNESS : st.ledBrightness;
  const int pct = (int)((clampedBri * 100) / LED_MAX_SAFE_BRIGHTNESS);
  char briBuf[28];
  snprintf(briBuf, sizeof(briBuf), "LUMINOSITA   %d%%", pct);
  _canvas.drawLeftTextInBox(briBuf, 28, 134, 260, 18, &FreeSans9pt7b,
                            sel1 ? th.accent : th.textMuted);

  const float briProg = (float)clampedBri / (float)LED_MAX_SAFE_BRIGHTNESS;
  _canvas.drawPillProgress(28, 163, 264, 7, briProg, th.cardSubtle, th.accent);

  const bool sel2 = (st.subCursor == 2);
  _canvas.drawTechPanel(12, 194, 296, 36,
                        sel2 ? th.accent : th.card,
                        sel2 ? th.accent : th.cardBorder,
                        false, 0, 18.0f);
  _canvas.drawFittedText("Torna al menu", 12, 194, 296, 36,
                         &FreeSansBold9pt7b, &FreeSans9pt7b,
                         sel2 ? th.bg : th.textPrimary, 14);
}

// ==========================================
// SUB 2: SVEGLIA PRO (3 SLOT, GIORNI, SNOOZE, ALBA)
// ==========================================
void UiRenderer::drawSubAlarm(const UiTheme& th, const UiState& st) {
  drawTopBar(th, st, st.subEditing ? "SVEGLIA / RUOTA" : "SVEGLIA PRO");

  const uint8_t sIdx = (st.alarmViewSlot < ALARM_SLOT_COUNT) ? st.alarmViewSlot : 0;
  const AlarmSlot& sl = st.alarms[sIdx];

  // 1. Selettore 3 Slot (cursor 0 -> Click cicla 1/2/3)
  const bool selSlotBar = (st.subCursor == 0);
  for (uint8_t i = 0; i < ALARM_SLOT_COUNT; ++i) {
    const int16_t tx = 12 + (int16_t)i * 101;
    const int16_t tw = 94;
    const bool isCur = (i == sIdx);
    const uint16_t bg = (isCur && selSlotBar) ? th.accent
                        : (isCur ? th.accentSoft : th.card);
    const uint16_t bd = isCur ? th.accent : th.cardBorder;
    const uint16_t fg = (isCur && selSlotBar) ? th.bg
                        : (isCur ? th.accent : th.textMuted);
    _canvas.drawTechPanel(tx, 32, tw, 24, bg, bd, false, 0, 12.0f);

    const uint16_t dotCol = st.alarms[i].enabled
                                ? ((isCur && selSlotBar) ? th.bg : th.okColor)
                                : ((isCur && selSlotBar) ? th.accentSoft : th.cardSubtle);
    _canvas.fillCircleAA((float)(tx + 15), 44.0f, 3.0f, dotCol);

    char tabLbl[12];
    snprintf(tabLbl, sizeof(tabLbl), "ALR %u", (unsigned)(i + 1U));
    _canvas.drawLeftTextInBox(tabLbl, tx + 24, 32, tw - 28, 24, nullptr, fg);
  }

  // 2. Hero Card slot selezionato (HH:MM + indicatori L M M G V S D + preset giorni)
  _canvas.drawTechPanel(12, 61, 296, 82, th.card, sl.enabled ? th.accent : th.cardBorder,
                        sl.enabled, th.accent, 14.0f);

  const bool editH = (st.subCursor == 2 && st.subEditing);
  const bool editM = (st.subCursor == 3 && st.subEditing);
  const uint16_t digitCol = sl.enabled ? th.textPrimary : th.textMuted;

  _canvas.drawTimeDisplayAA(sl.hour, sl.minute,
                            12, 66, 296, 50,
                            30.0f, 44.0f, 5.6f,
                            digitCol, sl.enabled ? th.accent : th.cardSubtle);

  if (editH || st.subCursor == 2) {
    _canvas.fillRoundRectAA(78.0f, 117.0f, 68.0f, 3.0f, 1.5f, editH ? th.accent : th.cardSubtle);
  }
  if (editM || st.subCursor == 3) {
    _canvas.fillRoundRectAA(174.0f, 117.0f, 68.0f, 3.0f, 1.5f, editM ? th.accent : th.cardSubtle);
  }

  // Indicatori visivi L M M G V S D (bit 1..6, 0) + pill preset giorni
  static const char DAY_CH[7]   = {'L', 'M', 'M', 'G', 'V', 'S', 'D'};
  static const uint8_t DAY_B[7] = {1, 2, 3, 4, 5, 6, 0};
  for (uint8_t d = 0; d < 7; ++d) {
    const int16_t dx = 22 + (int16_t)d * 25;
    const bool on = (sl.daysMask != ALARM_DAYS_ONCE) && ((sl.daysMask & (1U << DAY_B[d])) != 0U);
    const uint16_t dbg = on ? th.accent : th.cardSubtle;
    const uint16_t dfg = on ? th.bg : th.textMuted;
    _canvas.fillRoundRectAA((float)dx, 123.0f, 21.0f, 15.0f, 7.5f, dbg);
    char cStr[2] = {DAY_CH[d], '\0'};
    _canvas.drawFittedText(cStr, dx, 123, 21, 15, nullptr, nullptr, dfg, 2);
  }

  const bool editDays = (st.subCursor == 4 && st.subEditing);
  const uint16_t dpBg = editDays ? th.accent : th.cardSubtle;
  const uint16_t dpFg = editDays ? th.bg : ((sl.daysMask == ALARM_DAYS_ONCE) ? th.accent : th.textMuted);
  _canvas.fillRoundRectAA(206.0f, 123.0f, 92.0f, 15.0f, 7.5f, dpBg);
  _canvas.drawFittedText(ConfigManager::alarmDaysLabel(sl.daysMask), 208, 123, 88, 15,
                         nullptr, nullptr, dpFg, 2);

  // 3. Riga A (cursor 1..4): ON/OFF, Ora, Min, Giorni
  const char* rowA[4] = {
    sl.enabled ? "ON" : "OFF",
    "Ora",
    "Min",
    "Giorni"
  };
  for (uint8_t i = 0; i < 4; ++i) {
    const uint8_t curIdx = (uint8_t)(i + 1U);
    const int16_t bx = 12 + (int16_t)i * 76;
    const int16_t bw = 68;
    const bool sel = (st.subCursor == curIdx);
    uint16_t bg = th.card;
    uint16_t txt = th.textPrimary;
    if (i == 0 && sl.enabled) {
      bg = th.okColor; txt = th.bg;
    } else if (sel && st.subEditing) {
      bg = th.accent; txt = th.bg;
    } else if (sel) {
      bg = th.accentSoft; txt = th.accent;
    }
    _canvas.drawTechPanel(bx, 149, bw, 36, bg, sel ? th.accent : th.cardBorder, false, 0, 10.0f);
    _canvas.drawFittedText(rowA[i], bx, 149, bw, 36, &FreeSans9pt7b, nullptr, txt, 5);
  }

  // 4. Riga B (cursor 5..7): Snooze, Alba anticipata, Menu
  char snzLbl[16];
  if (st.alarmSnoozeMin == 0) snprintf(snzLbl, sizeof(snzLbl), "Snz: OFF");
  else snprintf(snzLbl, sizeof(snzLbl), "Snz: %um", (unsigned)st.alarmSnoozeMin);

  char sunLbl[16];
  if (st.alarmSunriseMin == 0) snprintf(sunLbl, sizeof(sunLbl), "Alba: OFF");
  else snprintf(sunLbl, sizeof(sunLbl), "Alba: %um", (unsigned)st.alarmSunriseMin);

  const char* rowB[3] = {snzLbl, sunLbl, "Menu"};
  const int16_t bX[3] = {12, 122, 232};
  const int16_t bW[3] = {104, 104, 76};
  for (uint8_t i = 0; i < 3; ++i) {
    const uint8_t curIdx = (uint8_t)(i + 5U);
    const bool sel = (st.subCursor == curIdx);
    uint16_t bg = th.card;
    uint16_t txt = th.textPrimary;
    if (sel && st.subEditing) {
      bg = th.accent; txt = th.bg;
    } else if (sel) {
      bg = th.accentSoft; txt = th.accent;
    }
    _canvas.drawTechPanel(bX[i], 191, bW[i], 36, bg, sel ? th.accent : th.cardBorder, false, 0, 11.0f);
    _canvas.drawFittedText(rowB[i], bX[i], 191, bW[i], 36, &FreeSans9pt7b, nullptr, txt, 5);
  }
}

// ==========================================
// SUB 3: TIMER CONTO ALLA ROVESCIA
// ==========================================
void UiRenderer::drawSubTimerCardOnly(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(12, 34, 296, 112, th.bg);
  const bool editM = (st.subCursor == 2 && st.subEditing);
  const bool editS = (st.subCursor == 3 && st.subEditing);
  const bool hi    = st.timerRunning || editM || editS;

  _canvas.drawTechPanel(12, 34, 296, 112, th.card, hi ? th.accent : th.cardBorder, hi, th.accent, 16.0f);

  const uint8_t mm = (uint8_t)((st.timerSecLeft / 60UL) > 99UL ? 99UL : (st.timerSecLeft / 60UL));
  const uint8_t ss = (uint8_t)(st.timerSecLeft % 60UL);
  const uint16_t digitCol = (hi || st.timerRinging) ? th.accent : th.textPrimary;

  _canvas.drawTimeDisplayAA(mm, ss,
                            12, 40, 296, 76,
                            38.0f, 58.0f, 7.2f,
                            digitCol, st.timerRunning ? th.accent : th.cardSubtle);

  if (editM || st.subCursor == 2) {
    _canvas.fillRoundRectAA(66.0f, 119.0f, 80.0f, 4.0f, 2.0f, editM ? th.accent : th.cardSubtle);
  }
  if (editS || st.subCursor == 3) {
    _canvas.fillRoundRectAA(174.0f, 119.0f, 80.0f, 4.0f, 2.0f, editS ? th.accent : th.cardSubtle);
  }

  const float tot = (st.timerTotalSec > 0UL) ? (float)st.timerTotalSec : 1.0f;
  const float prog = (st.timerSecLeft > 0UL) ? ((float)st.timerSecLeft / tot) : 0.0f;
  _canvas.drawPillProgress(28, 130, 264, 6, prog, th.cardSubtle, th.accent);
}

void UiRenderer::drawSubTimer(const UiTheme& th, const UiState& st) {
  drawTopBar(th, st, "TIMER");
  drawSubTimerCardOnly(th, st);

  const char* btns[4] = {
    st.timerRunning ? "Pausa" : "Avvia",
    "Reset",
    "Min",
    "Sec"
  };
  for (uint8_t i = 0; i < 4; i++) {
    const int16_t bx = 12 + (int16_t)i * 76;
    const int16_t bw = 68;
    const bool sel = (st.subCursor == i);
    uint16_t bg = th.card;
    uint16_t txt = th.textPrimary;
    if (i == 0 && st.timerRunning) {
      bg = th.accent; txt = th.bg;
    } else if (sel && st.subEditing) {
      bg = th.accent; txt = th.bg;
    } else if (sel) {
      bg = th.accentSoft; txt = th.accent;
    }
    _canvas.drawTechPanel(bx, 154, bw, 38, bg, sel ? th.accent : th.cardBorder, false, 0, 10.0f);
    _canvas.drawFittedText(btns[i], bx, 154, bw, 38, &FreeSans9pt7b, nullptr, txt, 5);
  }

  const bool selBack = (st.subCursor == 4);
  _canvas.drawTechPanel(12, 198, 296, 32,
                        selBack ? th.accent : th.card,
                        selBack ? th.accent : th.cardBorder,
                        false, 0, 16.0f);
  const char* footTxt = st.subEditing ? "Ruota valore | Click salva" : "Torna al menu";
  _canvas.drawFittedText(footTxt, 12, 198, 296, 32,
                         &FreeSansBold9pt7b, &FreeSans9pt7b,
                         selBack ? th.bg : th.textPrimary, 12);
}

// ==========================================
// SUB 4: CRONOMETRO (REDRAW CHIRURGICO ULTRA-RAPIDO < 0.4 ms A 10 Hz)
// ==========================================
static void formatStopwatchStr(uint32_t ms, char* buf, size_t cap) {
  const uint32_t totalSec = ms / 1000UL;
  const uint32_t hours    = totalSec / 3600UL;
  const uint32_t mins     = (totalSec / 60UL) % 60UL;
  const uint32_t secs     = totalSec % 60UL;
  const uint32_t tenths   = (ms / 100UL) % 10UL;
  if (hours > 0UL) {
    snprintf(buf, cap, "%02lu:%02lu:%02lu",
             (unsigned long)hours, (unsigned long)mins, (unsigned long)secs);
  } else {
    snprintf(buf, cap, "%02lu:%02lu.%lu",
             (unsigned long)mins, (unsigned long)secs, (unsigned long)tenths);
  }
}

void UiRenderer::drawSubStopwatchStatusRow(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(SW_STAT_X, SW_STAT_Y, SW_STAT_W, SW_STAT_H, th.card);
  const uint16_t stCol = st.swRunning ? th.okColor : (st.swElapsedMs > 0UL ? th.accent : th.textMuted);
  const char* stLbl    = st.swRunning ? "IN CORSO" : (st.swElapsedMs > 0UL ? "IN PAUSA" : "PRONTO");
  _canvas.fillCircleAA((float)(SW_STAT_X + 4), (float)(SW_STAT_Y + 8), 3.0f, stCol);
  _canvas.drawLeftTextInBox(stLbl, SW_STAT_X + 13, SW_STAT_Y, 140, SW_STAT_H, nullptr, stCol);
}

void UiRenderer::drawSubStopwatchMainDigits(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(SW_MAIN_X, SW_MAIN_Y, SW_MAIN_W, SW_MAIN_H, th.card);
  const uint32_t totalSec = st.swElapsedMs / 1000UL;
  const uint32_t hours    = totalSec / 3600UL;
  const uint8_t leftVal   = (hours > 0UL) ? (uint8_t)(hours % 100UL) : (uint8_t)((totalSec / 60UL) % 60UL);
  const uint8_t rightVal  = (hours > 0UL) ? (uint8_t)((totalSec / 60UL) % 60UL) : (uint8_t)(totalSec % 60UL);
  const uint16_t col      = st.swRunning ? th.textPrimary : (st.swElapsedMs > 0UL ? th.accent : th.textPrimary);

  _canvas.drawTimeDisplayAA(leftVal, rightVal,
                            SW_MAIN_X, SW_MAIN_Y, SW_MAIN_W, SW_MAIN_H,
                            33.0f, 50.0f, 6.2f,
                            col, th.accent);
}

void UiRenderer::drawSubStopwatchTenthsOnly(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(SW_TENTH_X, SW_TENTH_Y, SW_TENTH_W, SW_TENTH_H, th.card);
  const uint32_t totalSec = st.swElapsedMs / 1000UL;
  const uint32_t hours    = totalSec / 3600UL;

  if (hours > 0UL) {
    const uint8_t secs = (uint8_t)(totalSec % 60UL);
    _canvas.fillCircleAA((float)(SW_TENTH_X + 3), (float)(SW_TENTH_Y + 16), 1.8f, th.textMuted);
    _canvas.fillCircleAA((float)(SW_TENTH_X + 3), (float)(SW_TENTH_Y + 30), 1.8f, th.textMuted);
    _canvas.drawRoundedDigitAA((secs / 10) % 10, (float)(SW_TENTH_X + 9), (float)(SW_TENTH_Y + 8),
                               18.0f, 32.0f, 3.8f, th.textMuted);
    _canvas.drawRoundedDigitAA(secs % 10, (float)(SW_TENTH_X + 31), (float)(SW_TENTH_Y + 8),
                               18.0f, 32.0f, 3.8f, th.textMuted);
  } else {
    // Punto decimale tondo + singola cifra tabulare .d (2496 pixel -> < 0.4 ms SPI a 10 Hz!)
    const uint8_t tenth = (uint8_t)((st.swElapsedMs / 100UL) % 10UL);
    const uint16_t tCol = st.swRunning ? th.accent : th.textMuted;
    _canvas.fillCircleAA((float)(SW_TENTH_X + 6), (float)(SW_TENTH_Y + 39), 2.3f, tCol);
    _canvas.drawRoundedDigitAA(tenth, (float)(SW_TENTH_X + 14), (float)(SW_TENTH_Y + 6),
                               24.0f, 38.0f, 4.8f, tCol);
  }
}

void UiRenderer::drawSubStopwatchLapRow(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(SW_LAP_X, SW_LAP_Y, SW_LAP_W, SW_LAP_H, th.card);
  _canvas.fillRoundRectAA((float)SW_LAP_X, (float)SW_LAP_Y, (float)SW_LAP_W, (float)SW_LAP_H,
                          8.0f, th.cardSubtle);
  char lapBuf[36];
  if (st.swLapCount > 0) {
    char lapTime[16];
    formatStopwatchStr(st.swLapMs, lapTime, sizeof(lapTime));
    snprintf(lapBuf, sizeof(lapBuf), "GIRO #%u   %s", (unsigned)st.swLapCount, lapTime);
  } else {
    snprintf(lapBuf, sizeof(lapBuf), "TOUCH O TASTO GIRO PER PARZIALE");
  }
  _canvas.drawFittedText(lapBuf, SW_LAP_X + 8, SW_LAP_Y, SW_LAP_W - 16, SW_LAP_H,
                         nullptr, nullptr, st.swLapCount > 0 ? th.textPrimary : th.textMuted, 4);
}

void UiRenderer::drawSubStopwatch(const UiTheme& th, const UiState& st) {
  drawTopBar(th, st, "CRONOMETRO");

  // Card arrotondata esterna disegnata SOLO in renderFull / cambio stato (mai a 10 Hz!)
  _canvas.drawTechPanel(SW_PANEL_X, SW_PANEL_Y, SW_PANEL_W, SW_PANEL_H,
                        th.card, st.swRunning ? th.accent : th.cardBorder,
                        st.swRunning, th.accent, 16.0f);

  drawSubStopwatchStatusRow(th, st);
  drawSubStopwatchMainDigits(th, st);
  drawSubStopwatchTenthsOnly(th, st);
  drawSubStopwatchLapRow(th, st);

  const char* btns[4] = {
    st.swRunning ? "Stop" : "Start",
    "Giro",
    "Reset",
    "Menu"
  };
  for (uint8_t i = 0; i < 4; i++) {
    const int16_t bx = 12 + (int16_t)i * 76;
    const int16_t bw = 68;
    const bool sel = (st.subCursor == i);
    uint16_t bg = th.card;
    uint16_t txt = th.textPrimary;
    if (i == 0 && st.swRunning) {
      bg = th.okColor; txt = th.bg;
    } else if (sel) {
      bg = th.accentSoft; txt = th.accent;
    }
    _canvas.drawTechPanel(bx, 162, bw, 44, bg, sel ? th.accent : th.cardBorder, false, 0, 11.0f);
    _canvas.drawFittedText(btns[i], bx, 162, bw, 44, &FreeSans9pt7b, nullptr, txt, 6);
  }

  _canvas.drawFittedText("Ruota seleziona | Click conferma",
                         12, 214, 296, 18, nullptr, nullptr, th.textMuted, 6);
}

// ==========================================
// SUB 5: METEO ESTESO (VISTA 0: OGGI 3 FASCE | VISTA 1: 4 GIORNI)
// ==========================================
void UiRenderer::drawSubWeather(const UiTheme& th, const UiState& st) {
  drawTopBar(th, st, (st.weatherView == 0) ? "METEO / OGGI" : "METEO / 4 GIORNI");

  if (st.weatherView == 0) {
    _canvas.drawTechPanel(12, 32, 296, 56, th.card, th.cardBorder, true, th.accent, 14.0f);

    _canvas.drawWeatherIconAA(38.0f, 60.0f, 32.0f, st.weather.icon,
                              th.accent, th.textMuted, th.infoColor);

    char curBuf[14];
    if (st.weather.valid) {
      snprintf(curBuf, sizeof(curBuf), "%.1f C", st.weather.tempCurrent);
    } else {
      snprintf(curBuf, sizeof(curBuf), "--.- C");
    }
    _canvas.drawLeftTextInBox(curBuf, 66, 36, 110, 26, &FreeSansBold12pt7b, th.textPrimary);

    const char* subDesc = st.weather.loading ? "Aggiornamento..." : st.weather.desc;
    _canvas.drawLeftTextInBox(subDesc, 66, 64, 120, 16, nullptr, th.accent);

    _canvas.drawRightTextInBox(st.weatherCity, 184, 38, 110, 14, nullptr, th.textMuted);
    char mmBuf[24];
    if (st.weather.valid) {
      snprintf(mmBuf, sizeof(mmBuf), "%.0f / %.0f C", st.weather.tempMin, st.weather.tempMax);
    } else {
      snprintf(mmBuf, sizeof(mmBuf), "-- / -- C");
    }
    _canvas.drawRightTextInBox(mmBuf, 184, 62, 110, 18, &FreeSansBold9pt7b, th.textPrimary);

    static const char* const SLOT_TITLES[3] = {"MATTINA", "POMERIG.", "SERA"};
    for (uint8_t s = 0; s < 3; s++) {
      const int16_t cx = 12 + (int16_t)s * 101;
      const int16_t cw = 94;
      _canvas.drawTechPanel(cx, 94, cw, 94, th.card, th.cardBorder, false, 0, 13.0f);
      _canvas.drawFittedText(SLOT_TITLES[s], cx + 8, 100, cw - 16, 14,
                             nullptr, nullptr, th.textMuted, 2);
      _canvas.writeFastHLine(cx + 12, 116, cw - 24, th.cardSubtle);

      const WeatherIcon ic = st.weather.hasSlots ? st.weather.todaySlots[s].icon : st.weather.icon;
      _canvas.drawWeatherIconAA((float)(cx + cw / 2), 140.0f, 24.0f, ic,
                                th.accent, th.textMuted, th.infoColor);

      char sTemp[12];
      if (st.weather.valid && st.weather.hasSlots) {
        snprintf(sTemp, sizeof(sTemp), "%.0f C", st.weather.todaySlots[s].tempC);
      } else {
        snprintf(sTemp, sizeof(sTemp), "-- C");
      }
      _canvas.drawFittedText(sTemp, cx + 6, 162, cw - 12, 22,
                             &FreeSansBold9pt7b, nullptr, th.textPrimary, 2);
    }
  } else {
    for (uint8_t d = 0; d < 4; d++) {
      const int16_t dx = 12 + (int16_t)d * 76;
      const int16_t dw = 68;
      _canvas.drawTechPanel(dx, 32, dw, 156, th.card, th.cardBorder, d == 0, th.accent, 13.0f);

      const bool hasDay = (st.weather.valid && d < st.weather.futureCount);
      const char* dayLbl = hasDay ? GIORNI_IT[st.weather.futureDays[d].wday % 7] : "---";
      _canvas.drawFittedText(dayLbl, dx + 6, 40, dw - 12, 18,
                             &FreeSansBold9pt7b, nullptr,
                             d == 0 ? th.accent : th.textPrimary, 2);
      _canvas.writeFastHLine(dx + 10, 62, dw - 20, th.cardSubtle);

      const WeatherIcon ic = hasDay ? st.weather.futureDays[d].icon : WICON_CLOUD;
      _canvas.drawWeatherIconAA((float)(dx + dw / 2), 92.0f, 26.0f, ic,
                                th.accent, th.textMuted, th.infoColor);

      char maxB[10], minB[10];
      if (hasDay) {
        snprintf(maxB, sizeof(maxB), "%.0fC", st.weather.futureDays[d].tempMax);
        snprintf(minB, sizeof(minB), "%.0fC", st.weather.futureDays[d].tempMin);
      } else {
        snprintf(maxB, sizeof(maxB), "--");
        snprintf(minB, sizeof(minB), "--");
      }
      _canvas.drawFittedText(maxB, dx + 6, 126, dw - 12, 24,
                             &FreeSansBold9pt7b, nullptr, th.textPrimary, 2);
      _canvas.drawFittedText(minB, dx + 6, 154, dw - 12, 20,
                             &FreeSans9pt7b, nullptr, th.textMuted, 2);
    }
  }

  const char* btns[3] = {
    (st.weatherView == 0) ? "4 Giorni" : "Oggi",
    "Aggiorna",
    "Menu"
  };
  for (uint8_t i = 0; i < 3; i++) {
    const int16_t bx = 12 + (int16_t)i * 101;
    const int16_t bw = 94;
    const bool sel = (st.subCursor == i);
    _canvas.drawTechPanel(bx, 196, bw, 34,
                          sel ? th.accent : th.card,
                          sel ? th.accent : th.cardBorder,
                          false, 0, 11.0f);
    _canvas.drawFittedText(btns[i], bx, 196, bw, 34,
                           &FreeSansBold9pt7b, &FreeSans9pt7b,
                           sel ? th.bg : th.textPrimary, 6);
  }
}

// ==========================================
// SUB 6: BOX BREATHING GUIDATO (4-4-4-4)
// ==========================================
void UiRenderer::drawSubBreathCardOnly(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(12, 34, 296, 152, th.bg);
  _canvas.drawTechPanel(12, 34, 296, 152, th.card, th.cardBorder, st.breathRunning, th.accent, 16.0f);

  const float cx = 86.0f;
  const float cy = 110.0f;
  const float norm = (float)st.breathStep / 100.0f;
  const float minR = 16.0f;
  const float maxR = 44.0f;
  const float curR = minR + (maxR - minR) * norm;

  _canvas.drawCircleAA(cx, cy, maxR + 3.0f, 1.2f, th.cardSubtle);
  if (st.breathRunning) {
    _canvas.fillCircleAA(cx, cy, curR + 4.0f, th.accentSoft);
  }
  const uint16_t mainCol = st.breathRunning ? th.accent : th.cardSubtle;
  _canvas.fillCircleAA(cx, cy, curR, mainCol);

  char secBuf[4];
  snprintf(secBuf, sizeof(secBuf), "%u", (unsigned)(st.breathSecLeft > 0 ? st.breathSecLeft : 4));
  _canvas.drawFittedText(secBuf, (int16_t)(cx - 18), (int16_t)(cy - 14), 36, 28,
                         &FreeSansBold12pt7b, &FreeSansBold9pt7b,
                         st.breathRunning ? th.bg : th.textPrimary, 2);

  static const char* const PHASE_NAMES[4] = {"INSPIRA", "TRATTIENI", "ESPIRA", "TRATTIENI"};
  static const char* const PHASE_HINTS[4] = {
    "Riempi i polmoni",
    "Mantieni calmo",
    "Rilascia piano",
    "Polmoni vuoti"
  };
  const uint8_t ph = st.breathPhase & 3;
  _canvas.drawLeftTextInBox(st.breathRunning ? PHASE_NAMES[ph] : "IN PAUSA",
                            152, 66, 140, 28, &FreeSansBold12pt7b,
                            st.breathRunning ? th.textPrimary : th.textMuted);
  _canvas.drawLeftTextInBox(st.breathRunning ? PHASE_HINTS[ph] : "Click per riprendere",
                            152, 100, 140, 22, &FreeSans9pt7b, th.textMuted);

  for (uint8_t i = 0; i < 4; i++) {
    const float px = 152.0f + (float)i * 34.0f;
    const uint16_t pCol = (st.breathRunning && i == ph) ? th.accent : th.cardSubtle;
    _canvas.fillRoundRectAA(px, 138.0f, 26.0f, 6.0f, 3.0f, pCol);
  }
}

void UiRenderer::drawSubBreath(const UiTheme& th, const UiState& st) {
  drawTopBar(th, st, "RESPIRO 4-4-4-4");
  drawSubBreathCardOnly(th, st);

  _canvas.drawTechPanel(12, 194, 296, 36,
                        st.breathRunning ? th.card : th.accent,
                        st.breathRunning ? th.cardBorder : th.accent,
                        false, 0, 18.0f);
  const char* pillTxt = st.breathRunning
                            ? "Click pausa  |  Touch menu"
                            : "Click avvia  |  Touch menu";
  _canvas.drawFittedText(pillTxt, 12, 194, 296, 36,
                         &FreeSansBold9pt7b, &FreeSans9pt7b,
                         st.breathRunning ? th.textPrimary : th.bg, 12);
}

// ==========================================
// SUB 7: SPEEDTEST RETE (CON DELTA PARZIALE LEGGERO)
// ==========================================
void UiRenderer::drawSubSpeedtestCoreOnly(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(12, 32, 296, 156, th.bg);
  _canvas.drawTechPanel(12, 32, 296, 98, th.card, th.cardBorder,
                        (st.speedtest.phase == ST_PING || st.speedtest.phase == ST_DOWNLOAD),
                        th.accent, 14.0f);

  char speedBuf[24];
  if (st.speedtest.phase == ST_DONE) {
    snprintf(speedBuf, sizeof(speedBuf), "%.1f Mbps", st.speedtest.downloadMbps);
  } else if (st.speedtest.phase == ST_ERROR) {
    snprintf(speedBuf, sizeof(speedBuf), "Errore");
  } else if (st.speedtest.phase == ST_PING || st.speedtest.phase == ST_DOWNLOAD) {
    snprintf(speedBuf, sizeof(speedBuf), "%u%%", (unsigned)st.speedtest.progressPct);
  } else {
    snprintf(speedBuf, sizeof(speedBuf), "--.- Mbps");
  }

  const uint16_t valCol = (st.speedtest.phase == ST_DONE) ? th.okColor
                        : (st.speedtest.phase == ST_ERROR ? th.accent : th.textPrimary);
  _canvas.drawFittedText(speedBuf, 22, 40, 276, 44,
                         &FreeSansBold18pt7b, &FreeSansBold12pt7b, valCol, 8);

  _canvas.drawFittedText(st.speedtest.statusMsg, 22, 88, 276, 18,
                         &FreeSans9pt7b, nullptr, th.textMuted, 8);

  const float stProg = (float)st.speedtest.progressPct / 100.0f;
  const uint16_t barCol = (st.speedtest.phase == ST_DONE) ? th.okColor : th.accent;
  _canvas.drawPillProgress(28, 113, 264, 6, stProg, th.cardSubtle, barCol);

  _canvas.drawTechPanel(12, 138, 144, 50, th.card, th.cardBorder, false, 0, 12.0f);
  _canvas.drawFittedText("PING", 18, 142, 132, 12, nullptr, nullptr, th.textMuted, 4);
  char pingBuf[16];
  if (st.speedtest.pingMs > 0) {
    snprintf(pingBuf, sizeof(pingBuf), "%u ms", (unsigned)st.speedtest.pingMs);
  } else {
    snprintf(pingBuf, sizeof(pingBuf), "-- ms");
  }
  _canvas.drawFittedText(pingBuf, 18, 158, 132, 24, &FreeSansBold12pt7b, &FreeSans9pt7b, th.textPrimary, 4);

  _canvas.drawTechPanel(164, 138, 144, 50, th.card, th.cardBorder, false, 0, 12.0f);
  _canvas.drawFittedText("SEGNALE", 170, 142, 132, 12, nullptr, nullptr, th.textMuted, 4);
  char rssiBuf[16];
  if (st.speedtest.rssiDbm < 0) {
    snprintf(rssiBuf, sizeof(rssiBuf), "%d dBm", (int)st.speedtest.rssiDbm);
  } else {
    snprintf(rssiBuf, sizeof(rssiBuf), "-- dBm");
  }
  _canvas.drawFittedText(rssiBuf, 170, 158, 132, 24, &FreeSansBold12pt7b, &FreeSans9pt7b, th.textPrimary, 4);
}

void UiRenderer::drawSubSpeedtest(const UiTheme& th, const UiState& st) {
  drawTopBar(th, st, "SPEEDTEST");
  drawSubSpeedtestCoreOnly(th, st);

  const bool selBack = (st.subCursor == 1);
  _canvas.drawTechPanel(12, 196, 144, 34,
                        !selBack ? th.accent : th.card,
                        !selBack ? th.accent : th.cardBorder,
                        false, 0, 17.0f);
  _canvas.drawFittedText("Ripeti", 18, 196, 132, 34,
                         &FreeSansBold9pt7b, &FreeSans9pt7b,
                         !selBack ? th.bg : th.textPrimary, 6);

  _canvas.drawTechPanel(164, 196, 144, 34,
                        selBack ? th.accent : th.card,
                        selBack ? th.accent : th.cardBorder,
                        false, 0, 17.0f);
  _canvas.drawFittedText("Menu", 170, 196, 132, 34,
                         &FreeSansBold9pt7b, &FreeSans9pt7b,
                         selBack ? th.bg : th.textPrimary, 6);
}

// ==========================================
// SUB 8: IMPOSTAZIONI RAPIDE (11 VOCI SCROLLABILI)
// ==========================================
void UiRenderer::drawSubSettings(const UiTheme& th, const UiState& st) {
  drawTopBar(th, st, st.subEditing ? "OPZIONI / RUOTA" : "OPZIONI");

  static constexpr uint8_t ITEM_COUNT = 11;
  const char* names[ITEM_COUNT] = {
    "Tema display",
    "Quadrante",
    "Buzzer audio",
    "Suono sveglia",
    "Auto-sleep",
    "Luminosita",
    "Rotazione",
    "Promem. 10m",
    "Aggiornamenti",
    "Reset fabbrica",
    "Torna al menu"
  };
  const char* scrVal = (st.screenTimeout < SCR_TO_COUNT)
                           ? SCREEN_TIMEOUT_NAMES[st.screenTimeout]
                           : SCREEN_TIMEOUT_NAMES[SCR_TO_1M];
  const char* wfVal  = (st.watchface < WF_COUNT)
                           ? WATCHFACE_NAMES[st.watchface]
                           : WATCHFACE_NAMES[WF_BRAUN];
  char otaValBuf[20];
  if (st.otaUpdateAvailable && st.otaLatestVersion[0] != '\0') {
    snprintf(otaValBuf, sizeof(otaValBuf), "v%.12s", st.otaLatestVersion);
  } else {
    snprintf(otaValBuf, sizeof(otaValBuf), "v" FW_VERSION);
  }
  const char* vals[ITEM_COUNT] = {
    st.darkMode ? "Scuro" : "Chiaro",
    wfVal,
    st.buzzerEnabled ? "ON" : "OFF",
    BuzzerAudio::toneShortName(st.buzzerTone),
    scrVal,
    st.autoBrightness ? "Auto" : "Man.",
    (st.tftRotation == 3) ? "Cap 3" : "Std 1",
    st.calReminder10m ? "ON" : "OFF",
    otaValBuf,
    "Apri >",
    "<"
  };

  uint8_t topIdx = 0;
  if (st.subCursor >= 4) topIdx = (uint8_t)(st.subCursor - 3);
  if (topIdx > ITEM_COUNT - 4) topIdx = ITEM_COUNT - 4;

  for (uint8_t row = 0; row < 4; row++) {
    const uint8_t idx = (uint8_t)(topIdx + row);
    if (idx >= ITEM_COUNT) break;
    const int16_t y = 34 + (int16_t)row * 50;
    const bool sel = (st.subCursor == idx);
    const bool editingRow = (sel && st.subEditing);

    _canvas.drawTechPanel(12, y, 296, 44,
                          sel ? th.accentSoft : th.card,
                          sel ? th.accent : th.cardBorder,
                          sel, th.accent, 12.0f);

    _canvas.drawLeftTextInBox(names[idx], 26, y, 152, 44, &FreeSans9pt7b,
                              sel ? th.accent : th.textPrimary);

    if (idx == 8 && st.otaUpdateAvailable) {
      _canvas.fillCircleAA(186.0f, (float)(y + 22), 3.5f, th.accent);
    }

    // Pillola valore interna (r = 13px su altezza 26px)
    const uint16_t badgeBg  = editingRow ? th.okColor : (sel ? th.accent : th.cardSubtle);
    const uint16_t badgeTxt = (editingRow || sel) ? th.bg : th.textPrimary;
    _canvas.fillRoundRectAA(198.0f, (float)(y + 9), 96.0f, 26.0f, 13.0f, badgeBg);
    _canvas.drawFittedText(vals[idx], 198, y + 9, 96, 26,
                           &FreeSans9pt7b, nullptr, badgeTxt, 6);
  }
}

// ==========================================
// SUB 9: AGENDA GOOGLE CALENDAR ("SVEGLIA MIMO")
// ==========================================
void UiRenderer::drawSubCalendar(const UiTheme& th, const UiState& st) {
  drawTopBar(th, st, st.calendar.loading ? "AGGIORNO..." : "AGENDA");

  // 1. Secret non ancora configurata (cloud_secrets.h assente o placeholder)
  if (!st.calendar.configured) {
    _canvas.drawTechPanel(12, 34, 296, 150, th.card, th.cardBorder, false, 0, 16.0f);
    _canvas.drawCalendarIconAA(160.0f, 66.0f, 32.0f, th.accent);
    _canvas.drawFittedText("Sveglia Mimo", 24, 92, 272, 24,
                           &FreeSansBold9pt7b, nullptr, th.textPrimary, 6);
    _canvas.drawFittedText("Configura cloud_secrets.h per attivare", 24, 120, 272, 18,
                           nullptr, nullptr, th.textMuted, 6);
    _canvas.drawFittedText("il bridge Google Calendar", 24, 138, 272, 18,
                           nullptr, nullptr, th.textMuted, 6);

    _canvas.drawTechPanel(12, 194, 296, 36, th.card, th.cardBorder, false, 0, 18.0f);
    _canvas.drawFittedText("Click o Touch: Torna al menu", 12, 194, 296, 36,
                           &FreeSansBold9pt7b, &FreeSans9pt7b, th.textPrimary, 10);
    return;
  }

  // 2. Account Google non ancora collegato (!paired)
  if (!st.calendar.paired) {
    _canvas.drawTechPanel(12, 34, 296, 150, th.card, th.cardBorder, true, th.accent, 16.0f);
    _canvas.drawCalendarIconAA(160.0f, 64.0f, 32.0f, th.accent);
    _canvas.drawFittedText("Sveglia Mimo", 24, 90, 272, 24,
                           &FreeSansBold12pt7b, &FreeSansBold9pt7b, th.textPrimary, 6);
    _canvas.drawFittedText("Collega il tuo Google Calendar", 24, 118, 272, 20,
                           &FreeSans9pt7b, nullptr, th.textMuted, 6);

    const char* subHint = st.calendar.loading ? "Verifica collegamento..." : "Associazione rapida con QR";
    _canvas.fillRoundRectAA(78.0f, 148.0f, 164.0f, 22.0f, 11.0f, th.cardSubtle);
    _canvas.drawFittedText(subHint, 82, 148, 156, 22, nullptr, nullptr, th.accent, 4);

    _canvas.drawTechPanel(12, 194, 296, 36, th.accent, th.accent, false, 0, 18.0f);
    _canvas.drawFittedText("CLICK: QR PAIRING", 12, 194, 296, 36,
                           &FreeSansBold9pt7b, &FreeSans9pt7b, th.bg, 10);
    return;
  }

  // 3. Account collegato: filtra eventi terminati in tempo reale
  CalendarEvent visEvents[CAL_MAX_EVENTS];
  const uint32_t nowEp = effectiveNowEpoch(st);
  const uint8_t visCnt = CalendarService::getVisibleEvents(
      st.calendar, nowEp, visEvents, CAL_MAX_EVENTS);

  char syncBuf[28];
  if (st.calendar.loading) {
    snprintf(syncBuf, sizeof(syncBuf), "Aggiorno...");
  } else if (st.calendar.lastError[0] != '\0') {
    snprintf(syncBuf, sizeof(syncBuf), "Avviso: %.16s", st.calendar.lastError);
  } else if (st.calendar.hasSyncTime) {
    snprintf(syncBuf, sizeof(syncBuf), "Sync %02u:%02u",
             (unsigned)(st.calendar.lastSyncHour % 24U),
             (unsigned)(st.calendar.lastSyncMin % 60U));
  } else {
    snprintf(syncBuf, sizeof(syncBuf), "Collegato");
  }

  if (visCnt == 0) {
    _canvas.drawTechPanel(12, 34, 296, 150, th.card, th.cardBorder, false, 0, 16.0f);
    _canvas.drawCalendarIconAA(160.0f, 66.0f, 30.0f, th.okColor);
    _canvas.drawFittedText("Nessun evento nelle prossime 48h", 22, 96, 276, 24,
                           &FreeSansBold9pt7b, &FreeSans9pt7b, th.textPrimary, 6);

    _canvas.fillRoundRectAA(96.0f, 134.0f, 128.0f, 24.0f, 12.0f, th.cardSubtle);
    _canvas.drawFittedText(syncBuf, 100, 134, 120, 24, nullptr, nullptr, th.textMuted, 4);

    _canvas.drawTechPanel(12, 194, 296, 36, th.card, th.cardBorder, false, 0, 18.0f);
    _canvas.drawFittedText("Click: QR Mimo  |  Hold: Menu", 12, 194, 296, 36,
                           &FreeSans9pt7b, nullptr, th.textPrimary, 10);
    return;
  }

  // 4. Lista scorrevole di card arrotondate (3 visibili, r = 12.5px)
  const uint8_t selIdx = (st.subCursor < visCnt) ? st.subCursor : (uint8_t)(visCnt - 1U);
  uint8_t topIdx = 0;
  if (visCnt > 3) {
    if (selIdx >= 2) topIdx = (uint8_t)(selIdx - 1U);
    if (topIdx > (uint8_t)(visCnt - 3U)) topIdx = (uint8_t)(visCnt - 3U);
  }

  for (uint8_t row = 0; row < 3; ++row) {
    const uint8_t idx = (uint8_t)(topIdx + row);
    if (idx >= visCnt) break;
    const CalendarEvent& ev = visEvents[idx];
    const bool sel = (idx == selIdx);
    const int16_t cy = 33 + (int16_t)row * 58;
    const int16_t ch = 53;

    _canvas.drawTechPanel(12, cy, 296, ch,
                          sel ? th.accentSoft : th.card,
                          sel ? th.accent : th.cardBorder,
                          sel, th.accent, 12.5f);

    char badge[20];
    char dayLbl[12];
    char cntLbl[18];
    bool inProg = false;
    formatCalendarEventMeta(ev, nowEp,
                            badge, sizeof(badge),
                            dayLbl, sizeof(dayLbl),
                            cntLbl, sizeof(cntLbl),
                            inProg);

    // Pillola orario / Tutto il giorno
    const int16_t pillW = ev.allDay ? 102 : 46;
    const uint16_t pillBg = inProg ? th.okColor : (sel ? th.accent : th.cardSubtle);
    const uint16_t pillFg = (inProg || sel) ? th.bg : th.accent;
    _canvas.fillRoundRectAA(22.0f, (float)(cy + 6), (float)pillW, 15.0f, 7.5f, pillBg);
    _canvas.drawFittedText(badge, 22, cy + 6, pillW, 15, nullptr, nullptr, pillFg, 3);

    // Giorno (OGGI / DOMANI / DD/MM)
    if (dayLbl[0] != '\0') {
      _canvas.drawLeftTextInBox(dayLbl, 28 + pillW, cy + 6, 70, 15, nullptr, th.textMuted);
    }

    // Countdown o IN CORSO a destra
    if (cntLbl[0] != '\0') {
      _canvas.drawRightTextInBox(cntLbl, 206, cy + 6, 90, 15, nullptr,
                                 inProg ? th.okColor : (sel ? th.accent : th.textMuted));
    }

    // Titolo (troncato pulito) + eventuale luogo
    const bool hasLoc = (ev.loc[0] != '\0');
    const int16_t titleW = hasLoc ? 186 : 272;
    _canvas.drawLeftTextInBox(ev.title, 24, cy + 25, titleW, 22,
                              &FreeSansBold9pt7b, th.textPrimary);
    if (hasLoc) {
      _canvas.drawRightTextInBox(ev.loc, 214, cy + 28, 82, 16,
                                 nullptr, th.textMuted);
    }
  }

  // Barra inferiore discreta con paginazione, ultimo sync e hint QR
  char footLeft[40];
  snprintf(footLeft, sizeof(footLeft), "%u/%u  %s",
           (unsigned)(selIdx + 1U), (unsigned)visCnt, syncBuf);
  _canvas.drawLeftTextInBox(footLeft, 16, 212, 178, 20, nullptr, th.textMuted);
  _canvas.drawRightTextInBox("Click: QR Mimo", 198, 212, 108, 20, nullptr, th.accent);
}

// ==========================================
// SUB 10: COLLEGA CALENDARIO ("SVEGLIA MIMO" QR PAIRING)
// ==========================================
void UiRenderer::drawSubPairing(const UiTheme& th, const UiState& st) {
  drawTopBar(th, st, "SVEGLIA MIMO");

  if (!st.calendar.configured) {
    _canvas.drawTechPanel(12, 34, 296, 150, th.card, th.cardBorder, false, 0, 16.0f);
    _canvas.drawQrLinkIconAA(160.0f, 66.0f, 32.0f, th.accent);
    _canvas.drawFittedText("Secret non configurata", 24, 96, 272, 24,
                           &FreeSansBold9pt7b, nullptr, th.textPrimary, 6);
    _canvas.drawFittedText("Inserisci cloud_secrets.h nello sketch", 24, 126, 272, 18,
                           nullptr, nullptr, th.textMuted, 6);
    _canvas.drawTechPanel(12, 194, 296, 36, th.card, th.cardBorder, false, 0, 18.0f);
    _canvas.drawFittedText("Click o Touch: Indietro", 12, 194, 296, 36,
                           &FreeSansBold9pt7b, &FreeSans9pt7b, th.textPrimary, 10);
    return;
  }

  // Card bianca arrotondata ad alto contrasto per il QR (154x154, quiet zone >= 11px su QR V4 33x33 @ 4px)
  _canvas.drawTechPanel(12, 34, 154, 154, 0xFFFF, th.cardBorder, false, 0, 14.0f);

  const CalendarPairState& pr = st.calendar.pair;
  if (pr.active && pr.url[0] != '\0') {
    if (strcmp(pr.url, _lastQrUrl) != 0) {
      if (_qr.encodeText(pr.url)) {
        strncpy(_lastQrUrl, pr.url, sizeof(_lastQrUrl) - 1);
        _lastQrUrl[sizeof(_lastQrUrl) - 1] = '\0';
      }
    }
    _canvas.drawQrCode(_qr, 15, 37, 148, 148, 0x0000, 0xFFFF);
  } else if (pr.loading) {
    _canvas.drawFittedText("Generazione", 22, 88, 134, 20, &FreeSansBold9pt7b, nullptr, 0x1082, 4);
    _canvas.drawFittedText("QR Mimo...", 22, 112, 134, 18, nullptr, nullptr, 0x6B4E, 4);
  } else if (!st.wifiConnected || st.apMode) {
    _canvas.drawFittedText("Wi-Fi offline", 22, 98, 134, 22, &FreeSansBold9pt7b, nullptr, 0x1082, 4);
  } else if (pr.error[0] != '\0') {
    _canvas.drawFittedText("Errore rete", 22, 88, 134, 20, &FreeSansBold9pt7b, nullptr, 0x1082, 4);
    _canvas.drawFittedText("Click rigenera", 22, 114, 134, 18, nullptr, nullptr, 0x6B4E, 4);
  } else if (pr.expired) {
    _canvas.drawFittedText("QR scaduto", 22, 88, 134, 20, &FreeSansBold9pt7b, nullptr, 0x1082, 4);
    _canvas.drawFittedText("Click rigenera", 22, 114, 134, 18, nullptr, nullptr, 0x6B4E, 4);
  } else if (st.calendar.justPaired) {
    _canvas.drawFittedText("Collegato!", 22, 88, 134, 20, &FreeSansBold9pt7b, nullptr, 0x1C89, 4);
    _canvas.drawFittedText("Click Agenda", 22, 114, 134, 18, nullptr, nullptr, 0x6B4E, 4);
  } else {
    _canvas.drawFittedText("QR Mimo", 22, 88, 134, 20, &FreeSansBold9pt7b, nullptr, 0x1082, 4);
    _canvas.drawFittedText("Click genera", 22, 114, 134, 18, nullptr, nullptr, 0x6B4E, 4);
  }

  // Card destra: codice breve in pill, guida e stato live
  const bool confirmedNow = st.calendar.justPaired;
  _canvas.drawTechPanel(172, 34, 136, 154, th.card,
                        confirmedNow ? th.okColor : th.cardBorder,
                        confirmedNow, th.okColor, 14.0f);

  _canvas.drawFittedText("Scansiona per", 178, 41, 124, 13, nullptr, nullptr, th.textMuted, 2);
  _canvas.drawFittedText(st.calendar.paired && !confirmedNow ? "scollegare/account" : "collegare Mimo",
                         178, 54, 124, 13, nullptr, nullptr, th.textMuted, 2);

  // Pillola codice breve (es. ABC-DEF)
  _canvas.drawTechPanel(180, 73, 120, 34, th.accentSoft, th.accent, false, 0, 17.0f);
  const char* codeTxt = (pr.active && pr.displayCode[0]) ? pr.displayCode : (pr.loading ? "..." : "---");
  _canvas.drawFittedText(codeTxt, 182, 73, 116, 34,
                         &FreeSansBold9pt7b, &FreeSans9pt7b, th.accent, 4);

  // Timer scadenza TTL
  char ttlBuf[24];
  if (pr.active && pr.remainSec > 0) {
    snprintf(ttlBuf, sizeof(ttlBuf), "Scade %02u:%02u",
             (unsigned)(pr.remainSec / 60U), (unsigned)(pr.remainSec % 60U));
  } else if (pr.loading) {
    snprintf(ttlBuf, sizeof(ttlBuf), "Richiesta...");
  } else if (pr.expired) {
    snprintf(ttlBuf, sizeof(ttlBuf), "Codice scaduto");
  } else {
    snprintf(ttlBuf, sizeof(ttlBuf), "Premi per QR");
  }
  _canvas.drawFittedText(ttlBuf, 178, 114, 124, 16, nullptr, nullptr, th.textMuted, 2);

  // Pillola stato live
  uint16_t stBg = th.cardSubtle;
  uint16_t stFg = th.accent;
  const char* stTxt = "IN ATTESA...";
  if (confirmedNow) {
    stBg = th.okColor;
    stFg = th.bg;
    stTxt = "COLLEGATO!";
  } else if (pr.error[0] != '\0') {
    stBg = th.cardSubtle;
    stFg = th.warnColor;
    stTxt = pr.error;
  } else if (st.calendar.paired) {
    stBg = th.cardSubtle;
    stFg = th.okColor;
    stTxt = pr.active ? "QR GESTIONE" : "ATTIVO";
  } else if (pr.expired) {
    stBg = th.cardSubtle;
    stFg = th.warnColor;
    stTxt = "SCADUTO";
  }
  _canvas.fillRoundRectAA(180.0f, 146.0f, 120.0f, 28.0f, 14.0f, stBg);
  _canvas.drawFittedText(stTxt, 182, 146, 116, 28, nullptr, nullptr, stFg, 4);

  // Pill azione inferiore
  if (confirmedNow) {
    _canvas.drawTechPanel(12, 196, 296, 34, th.okColor, th.okColor, false, 0, 17.0f);
    _canvas.drawFittedText("CALENDARIO COLLEGATO | Click Agenda", 16, 196, 288, 34,
                           &FreeSansBold9pt7b, &FreeSans9pt7b, th.bg, 8);
  } else if (!pr.active && !pr.loading) {
    _canvas.drawTechPanel(12, 196, 296, 34, th.accent, th.accent, false, 0, 17.0f);
    _canvas.drawFittedText("Click: Genera nuovo QR  |  Touch: Menu", 16, 196, 288, 34,
                           &FreeSansBold9pt7b, &FreeSans9pt7b, th.bg, 8);
  } else if (st.calendar.paired) {
    _canvas.drawTechPanel(12, 196, 296, 34, th.card, th.cardBorder, false, 0, 17.0f);
    _canvas.drawFittedText("Click: Apri Agenda  |  QR: Scollega", 16, 196, 288, 34,
                           &FreeSans9pt7b, nullptr, th.textPrimary, 8);
  } else {
    _canvas.drawTechPanel(12, 196, 296, 34, th.card, th.cardBorder, false, 0, 17.0f);
    _canvas.drawFittedText("Scansiona per collegare Sveglia Mimo", 16, 196, 288, 34,
                           &FreeSans9pt7b, nullptr, th.textPrimary, 8);
  }
}

// ==========================================
// SUB 11: WEBAPP / INFO + QR CODE
// ==========================================
void UiRenderer::drawSubWebInfo(const UiTheme& th, const UiState& st) {
  drawTopBar(th, st, "WEBAPP & QR");

  _canvas.drawTechPanel(12, 34, 156, 154, th.card, th.cardBorder, false, 0, 14.0f);

  const char* netStatus = st.apMode ? "AP SETUP" : (st.wifiConnected ? "ONLINE" : "OFFLINE");
  const uint16_t stCol  = st.apMode ? th.infoColor : (st.wifiConnected ? th.okColor : th.accent);
  _canvas.fillCircleAA(27.0f, 51.0f, 3.0f, stCol);
  _canvas.drawLeftTextInBox(netStatus, 36, 42, 122, 18, nullptr, stCol);

  _canvas.drawLeftTextInBox("INDIRIZZO IP", 24, 70, 132, 12, nullptr, th.textMuted);
  _canvas.drawLeftTextInBox(st.ipStr[0] ? st.ipStr : "0.0.0.0", 24, 86, 134, 22,
                            &FreeSansBold9pt7b, th.textPrimary);

  _canvas.drawLeftTextInBox(st.apMode ? "RETE AP" : "MDNS", 24, 118, 132, 12, nullptr, th.textMuted);
  _canvas.drawLeftTextInBox(st.apMode ? "SvegliaMimo-Setup" : "svegliamimo.local",
                            24, 134, 134, 18, nullptr, th.accent);

  _canvas.drawLeftTextInBox("OTA /update", 24, 162, 132, 14, nullptr, th.textMuted);

  _canvas.drawTechPanel(176, 34, 132, 154, 0xFFFF, th.cardBorder, false, 0, 14.0f);

  char urlBuf[40];
  if (st.apMode) {
    snprintf(urlBuf, sizeof(urlBuf), "http://192.168.4.1");
  } else if (st.wifiConnected && st.ipStr[0]) {
    snprintf(urlBuf, sizeof(urlBuf), "http://%s", st.ipStr);
  } else {
    snprintf(urlBuf, sizeof(urlBuf), "http://svegliamimo.local");
  }

  if (strcmp(urlBuf, _lastQrUrl) != 0) {
    if (_qr.encodeText(urlBuf)) {
      strncpy(_lastQrUrl, urlBuf, sizeof(_lastQrUrl) - 1);
      _lastQrUrl[sizeof(_lastQrUrl) - 1] = '\0';
    }
  }
  _canvas.drawQrCode(_qr, 184, 42, 116, 116, 0x0000, 0xFFFF);
  _canvas.drawFittedText("SCANSIONA", 182, 163, 120, 18, nullptr, nullptr, 0x1082, 6);

  _canvas.drawTechPanel(12, 196, 296, 34, th.accent, th.accent, false, 0, 17.0f);
  _canvas.drawFittedText("Torna al menu", 12, 196, 296, 34,
                         &FreeSansBold9pt7b, &FreeSans9pt7b, th.bg, 12);
}

// ==========================================
// SUB 12: CONFERMA FACTORY RESET (HOLD ENCODER 2.5s)
// ==========================================
void UiRenderer::drawSubFactoryResetCardOnly(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(12, 34, 296, 150, th.bg);
  const bool holding = (st.resetHoldPct > 0U);
  _canvas.drawTechPanel(12, 34, 296, 150,
                        holding ? th.accentSoft : th.card,
                        holding ? th.accent : th.cardBorder,
                        holding, th.accent, 16.0f);

  _canvas.drawFittedText("Ripristina dati di fabbrica?", 22, 46, 276, 24,
                         &FreeSansBold9pt7b, nullptr,
                         holding ? th.accent : th.textPrimary, 6);

  _canvas.drawFittedText("Cancella Wi-Fi, calendario e", 22, 76, 276, 18,
                         nullptr, nullptr, th.textMuted, 6);
  _canvas.drawFittedText("tutte le impostazioni salvate", 22, 94, 276, 18,
                         nullptr, nullptr, th.textMuted, 6);

  const float prog = (float)(st.resetHoldPct > 100U ? 100U : st.resetHoldPct) / 100.0f;
  _canvas.drawPillProgress(28, 124, 264, 12, prog, th.cardSubtle, th.accent);

  char holdBuf[36];
  if (holding) {
    snprintf(holdBuf, sizeof(holdBuf), "Tieni premuto... %u%%", (unsigned)st.resetHoldPct);
  } else {
    snprintf(holdBuf, sizeof(holdBuf), "Tieni premuto encoder 2.5s");
  }
  _canvas.drawFittedText(holdBuf, 22, 148, 276, 22,
                         &FreeSansBold9pt7b, &FreeSans9pt7b,
                         holding ? th.accent : th.textPrimary, 6);
}

void UiRenderer::drawSubFactoryReset(const UiTheme& th, const UiState& st) {
  drawTopBar(th, st, "RESET FABBRICA");
  drawSubFactoryResetCardOnly(th, st);

  _canvas.drawTechPanel(12, 194, 296, 36, th.card, th.cardBorder, false, 0, 18.0f);
  _canvas.drawFittedText("Click o Touch breve: Annulla", 12, 194, 296, 36,
                         &FreeSansBold9pt7b, &FreeSans9pt7b, th.textPrimary, 10);
}

// ==========================================
// SUB 13: AGGIORNAMENTO FIRMWARE OTA REMOTO
// ==========================================
static void splitTwoLinesClean(const char* src, char* line1, size_t cap1, char* line2, size_t cap2) {
  if (cap1 > 0) line1[0] = '\0';
  if (cap2 > 0) line2[0] = '\0';
  if (!src || !src[0]) return;

  const size_t len = strlen(src);
  const size_t max1 = (cap1 > 1) ? (cap1 - 1) : 0;
  if (len <= max1) {
    strncpy(line1, src, max1);
    line1[max1] = '\0';
    return;
  }

  size_t split = max1;
  while (split > 10 && src[split] != ' ') split--;
  if (src[split] != ' ') split = max1;

  memcpy(line1, src, split);
  line1[split] = '\0';

  const char* rest = src + split;
  while (*rest == ' ') rest++;
  if (*rest && cap2 > 1) {
    strncpy(line2, rest, cap2 - 1);
    line2[cap2 - 1] = '\0';
  }
}

void UiRenderer::drawSubOtaCardOnly(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(12, 34, 296, 150, th.bg);

  const OtaState oSt = st.ota.state;
  const bool holding = (oSt == OTA_AVAILABLE && st.otaHoldPct > 0U);
  const bool activeCard = holding || (oSt == OTA_DOWNLOADING) || (oSt == OTA_SUCCESS);
  const uint16_t accentC = (oSt == OTA_SUCCESS) ? th.okColor : th.accent;

  _canvas.drawTechPanel(12, 34, 296, 150,
                        holding ? th.accentSoft : th.card,
                        activeCard ? accentC : th.cardBorder,
                        activeCard, accentC, 16.0f);

  // Pillola versione corrente in alto nella card
  _canvas.fillRoundRectAA(102.0f, 43.0f, 116.0f, 16.0f, 8.0f, th.cardSubtle);
  _canvas.drawFittedText("ATTUALE v" FW_VERSION, 104, 43, 112, 16,
                         nullptr, nullptr, th.textMuted, 3);

  if (oSt == OTA_CHECKING || oSt == OTA_IDLE) {
    _canvas.drawFittedText("Controllo in corso...", 22, 82, 276, 28,
                           &FreeSansBold12pt7b, &FreeSansBold9pt7b, th.textPrimary, 6);
    _canvas.drawFittedText("Verifica versione su Sveglia Mimo Cloud", 22, 122, 276, 20,
                           nullptr, nullptr, th.textMuted, 6);
  } else if (oSt == OTA_UP_TO_DATE) {
    _canvas.fillCircleAA(160.0f, 80.0f, 10.0f, th.okColor);
    _canvas.drawFittedText("OK", 148, 72, 24, 16, nullptr, nullptr, th.bg, 2);
    _canvas.drawFittedText("Firmware aggiornato", 22, 102, 276, 28,
                           &FreeSansBold12pt7b, &FreeSansBold9pt7b, th.textPrimary, 6);
    _canvas.drawFittedText("Sei gia all'ultima versione disponibile", 22, 138, 276, 20,
                           nullptr, nullptr, th.textMuted, 6);
  } else if (oSt == OTA_AVAILABLE) {
    char newVer[28];
    snprintf(newVer, sizeof(newVer), "Nuova: v%.14s", st.ota.latestVersion);
    _canvas.drawFittedText(newVer, 22, 64, 276, 24,
                           &FreeSansBold12pt7b, &FreeSansBold9pt7b, th.accent, 6);

    char l1[40], l2[40];
    const char* notes = st.ota.releaseNotes[0] ? st.ota.releaseNotes : "Aggiornamento firmware disponibile";
    splitTwoLinesClean(notes, l1, sizeof(l1), l2, sizeof(l2));
    _canvas.drawFittedText(l1, 22, 92, 276, 15, nullptr, nullptr, th.textMuted, 4);
    if (l2[0]) {
      _canvas.drawFittedText(l2, 22, 108, 276, 15, nullptr, nullptr, th.textMuted, 4);
    }

    const float prog = (float)(st.otaHoldPct > 100U ? 100U : st.otaHoldPct) / 100.0f;
    _canvas.drawPillProgress(28, 132, 264, 10, prog, th.cardSubtle, th.accent);

    char holdBuf[40];
    if (holding) {
      snprintf(holdBuf, sizeof(holdBuf), "Tieni premuto... %u%%", (unsigned)st.otaHoldPct);
    } else {
      snprintf(holdBuf, sizeof(holdBuf), "Tieni premuto 2s per installare");
    }
    _canvas.drawFittedText(holdBuf, 22, 150, 276, 22,
                           &FreeSansBold9pt7b, &FreeSans9pt7b,
                           holding ? th.accent : th.textPrimary, 6);
  } else if (oSt == OTA_DOWNLOADING) {
    char dlHdr[28];
    snprintf(dlHdr, sizeof(dlHdr), "AGGIORNAMENTO... %u%%", (unsigned)st.ota.progress);
    _canvas.drawFittedText(dlHdr, 22, 74, 276, 28,
                           &FreeSansBold12pt7b, &FreeSansBold9pt7b, th.accent, 6);

    const float prog = (float)(st.ota.progress > 100U ? 100U : st.ota.progress) / 100.0f;
    _canvas.drawPillProgress(28, 114, 264, 12, prog, th.cardSubtle, th.accent);

    _canvas.drawFittedText("Non scollegare la corrente", 22, 142, 276, 22,
                           &FreeSans9pt7b, nullptr, th.textMuted, 6);
  } else if (oSt == OTA_SUCCESS) {
    _canvas.drawFittedText("Aggiornamento OK!", 22, 74, 276, 28,
                           &FreeSansBold12pt7b, &FreeSansBold9pt7b, th.okColor, 6);
    _canvas.drawPillProgress(28, 114, 264, 12, 1.0f, th.cardSubtle, th.okColor);
    _canvas.drawFittedText("Riavvio automatico in corso...", 22, 142, 276, 22,
                           &FreeSans9pt7b, nullptr, th.textMuted, 6);
  } else {
    _canvas.drawFittedText("Errore aggiornamento", 22, 74, 276, 26,
                           &FreeSansBold12pt7b, &FreeSansBold9pt7b, th.accent, 6);
    const char* errTxt = st.ota.lastError[0] ? st.ota.lastError : "Errore sconosciuto";
    _canvas.fillRoundRectAA(62.0f, 112.0f, 196.0f, 24.0f, 12.0f, th.cardSubtle);
    _canvas.drawFittedText(errTxt, 66, 112, 188, 24, nullptr, nullptr, th.textPrimary, 4);
    _canvas.drawFittedText("Firmware attuale integro", 22, 148, 276, 18,
                           nullptr, nullptr, th.textMuted, 6);
  }
}

void UiRenderer::drawSubOta(const UiTheme& th, const UiState& st) {
  drawTopBar(th, st, "AGGIORNAMENTI");
  drawSubOtaCardOnly(th, st);

  const OtaState oSt = st.ota.state;
  const char* foot = "Click: ricontrolla  |  Touch: esci";
  uint16_t bg = th.card;
  uint16_t fg = th.textPrimary;
  if (oSt == OTA_CHECKING || oSt == OTA_IDLE) {
    foot = "Attendere...  |  Touch: esci";
  } else if (oSt == OTA_AVAILABLE) {
    foot = "Hold 2s: Installa  |  Touch: esci";
    bg = th.accent; fg = th.bg;
  } else if (oSt == OTA_DOWNLOADING) {
    foot = "Download & Flash in corso...";
  } else if (oSt == OTA_SUCCESS) {
    foot = "Riavvio su nuova versione...";
    bg = th.okColor; fg = th.bg;
  } else if (oSt == OTA_ERROR) {
    foot = "Click: riprova  |  Touch: esci";
  }

  _canvas.drawTechPanel(12, 194, 296, 36, bg, (bg == th.card) ? th.cardBorder : bg, false, 0, 18.0f);
  _canvas.drawFittedText(foot, 12, 194, 296, 36,
                         &FreeSansBold9pt7b, &FreeSans9pt7b, fg, 10);
}

// ==========================================
// RENDER COMPLETO & DELTA CHIRURGICO
// ==========================================
static void topBarTitleFor(const UiState& st, char* buf, size_t cap) {
  if (st.subPage != SUB_NONE) {
    switch (st.subPage) {
      case SUB_LED:       snprintf(buf, cap, "LUCI / 13 LED"); break;
      case SUB_ALARM:     snprintf(buf, cap, st.subEditing ? "SVEGLIA / RUOTA" : "SVEGLIA PRO"); break;
      case SUB_TIMER:     snprintf(buf, cap, "TIMER"); break;
      case SUB_STOPWATCH: snprintf(buf, cap, "CRONOMETRO"); break;
      case SUB_WEATHER:   snprintf(buf, cap, (st.weatherView == 0) ? "METEO / OGGI" : "METEO / 4 GIORNI"); break;
      case SUB_BREATH:    snprintf(buf, cap, "RESPIRO 4-4-4-4"); break;
      case SUB_SPEEDTEST: snprintf(buf, cap, "SPEEDTEST"); break;
      case SUB_SETTINGS:  snprintf(buf, cap, st.subEditing ? "OPZIONI / RUOTA" : "OPZIONI"); break;
      case SUB_CALENDAR:  snprintf(buf, cap, st.calendar.loading ? "AGGIORNO..." : "AGENDA"); break;
      case SUB_PAIRING:       snprintf(buf, cap, "SVEGLIA MIMO"); break;
      case SUB_WEBINFO:       snprintf(buf, cap, "WEBAPP & QR"); break;
      case SUB_FACTORY_RESET: snprintf(buf, cap, "RESET FABBRICA"); break;
      case SUB_OTA:           snprintf(buf, cap, "AGGIORNAMENTI"); break;
      default:            snprintf(buf, cap, "MENU"); break;
    }
    return;
  }
  switch (st.page) {
    case PAGE_CLOCK:
      if (st.hasValidTime) {
        snprintf(buf, cap, "%s %u %s",
                 GIORNI_IT[st.wday < 7 ? st.wday : 0],
                 (unsigned)st.mday,
                 MESI_IT[st.mon < 12 ? st.mon : 0]);
      } else {
        snprintf(buf, cap, st.apMode ? "SETUP AP" : "SYNC NTP");
      }
      break;
    case PAGE_POMODORO: snprintf(buf, cap, "FOCUS"); break;
    case PAGE_CLIMATE:  snprintf(buf, cap, "STANZA / IN"); break;
    case PAGE_MENU:
    default: {
      const uint8_t mp = st.menuCursor / 4;
      const uint8_t tp = (uint8_t)((MENU_ITEM_COUNT + 3U) / 4U);
      snprintf(buf, cap, "MENU  %u/%u", (unsigned)(mp + 1), (unsigned)tp);
      break;
    }
  }
}

void UiRenderer::renderFull(Adafruit_SPITFT& tft, const UiState& st) {
  const UiTheme& th = themeFor(st.darkMode);
  _canvas.fillScreen(th.bg);

  if (st.subPage != SUB_NONE) {
    switch (st.subPage) {
      case SUB_LED:       drawSubLed(th, st); break;
      case SUB_ALARM:     drawSubAlarm(th, st); break;
      case SUB_TIMER:     drawSubTimer(th, st); break;
      case SUB_STOPWATCH: drawSubStopwatch(th, st); break;
      case SUB_WEATHER:   drawSubWeather(th, st); break;
      case SUB_BREATH:    drawSubBreath(th, st); break;
      case SUB_SPEEDTEST: drawSubSpeedtest(th, st); break;
      case SUB_SETTINGS:  drawSubSettings(th, st); break;
      case SUB_CALENDAR:  drawSubCalendar(th, st); break;
      case SUB_PAIRING:       drawSubPairing(th, st); break;
      case SUB_WEBINFO:       drawSubWebInfo(th, st); break;
      case SUB_FACTORY_RESET: drawSubFactoryReset(th, st); break;
      case SUB_OTA:           drawSubOta(th, st); break;
      default: break;
    }
  } else {
    char hdr[32];
    topBarTitleFor(st, hdr, sizeof(hdr));
    drawTopBar(th, st, hdr);
    drawPageDots(th, st.page);

    if (st.page == PAGE_CLOCK) {
      CalendarEvent homeEv;
      const bool hasHomeEv = getHomeFeaturedEvent(st, homeEv);
      if (st.watchface == WF_ANALOG) {
        drawAnalogDialPanel(th, st, hasHomeEv);
        drawAnalogMetaCard(th, st, hasHomeEv);
        drawAnalogWeatherCard(th, st, hasHomeEv);
        drawAnalogStatusCard(th, st, hasHomeEv);
        if (hasHomeEv) {
          drawHomeCalendarPillAt(th, st, homeEv, 198);
        }
      } else {
        if (st.watchface == WF_FLIP) {
          drawFlipClockPanel(th, st, hasHomeEv);
        } else {
          drawClockHeroPanel(th, st, hasHomeEv);
        }
        if (hasHomeEv) {
          drawHomeCalendarPill(th, st, homeEv);
        }
        drawHomeOutdoorPanel(th, st, hasHomeEv);
        drawHomeStatusPanel(th, st, hasHomeEv);
      }
    } else if (st.page == PAGE_POMODORO) {
      drawPomodoroCard(th, st);
      drawPomodoroPill(th, st);
    } else if (st.page == PAGE_CLIMATE) {
      drawClimateTempCard(th, st);
      drawClimateHumCard(th, st);
      drawClimateComfortStrip(th, st);
    } else {
      const uint8_t menuPage = st.menuCursor / 4;
      const uint8_t baseIdx = menuPage * 4;
      for (uint8_t i = 0; i < 4; i++) {
        const uint8_t idx = baseIdx + i;
        if (idx < MENU_ITEM_COUNT) {
          drawMenuTile(th, idx, idx == st.menuCursor, st);
        }
      }
    }
  }

  if (st.alarmRinging || st.timerRinging) {
    drawAlertBanner(th, st);
  }

  _canvas.pushFull(tft);
}

void UiRenderer::renderDelta(Adafruit_SPITFT& tft, const UiState& prev, const UiState& curr) {
  if (prev.page != curr.page || prev.subPage != curr.subPage ||
      prev.darkMode != curr.darkMode ||
      prev.watchface != curr.watchface ||
      prev.alarmRinging != curr.alarmRinging ||
      prev.timerRinging != curr.timerRinging) {
    renderFull(tft, curr);
    return;
  }

  const UiTheme& th = themeFor(curr.darkMode);
  const bool alertActive = curr.alarmRinging || curr.timerRinging;

  // 1. Animazione Touch fluida e leggera in cima allo schermo (+ badge OTA su Home)
  const bool hintChanged = (strcmp(touchHintFor(prev), touchHintFor(curr)) != 0);
  const bool otaTopChanged = (prev.otaUpdateAvailable != curr.otaUpdateAvailable) ||
                             (strcmp(prev.otaLatestVersion, curr.otaLatestVersion) != 0);
  if (prev.touchAnimActive != curr.touchAnimActive ||
      prev.wifiConnected != curr.wifiConnected ||
      prev.apMode != curr.apMode ||
      hintChanged || otaTopChanged) {
    char hdr[32];
    topBarTitleFor(curr, hdr, sizeof(hdr));
    drawTopBar(th, curr, hdr);
    _canvas.pushRect(tft, 0, 0, SCR_W, TOP_RULE_Y + 1);
  } else if (curr.touchAnimActive && prev.touchAnimPct != curr.touchAnimPct) {
    // Singolo burst SPI da 320x3 pixel (< 0.2 ms!) per l'onda luminosa touch
    drawTouchPulseBar(th, curr);
    _canvas.pushRect(tft, 0, 0, SCR_W, TOP_PULSE_H);
  }

  // 2. Pagine secondarie
  if (curr.subPage != SUB_NONE) {
    bool dirty = false;
    switch (curr.subPage) {
      case SUB_LED:
        dirty = (prev.subCursor != curr.subCursor) ||
                (prev.subEditing != curr.subEditing) ||
                (prev.ledPreset != curr.ledPreset) ||
                (prev.ledBrightness != curr.ledBrightness) ||
                (prev.ledCustomR != curr.ledCustomR) ||
                (prev.ledCustomG != curr.ledCustomG) ||
                (prev.ledCustomB != curr.ledCustomB);
        break;

      case SUB_ALARM:
        dirty = (prev.subCursor != curr.subCursor) ||
                (prev.subEditing != curr.subEditing) ||
                (prev.alarmViewSlot != curr.alarmViewSlot) ||
                (prev.alarmSnoozeMin != curr.alarmSnoozeMin) ||
                (prev.alarmSunriseMin != curr.alarmSunriseMin) ||
                (memcmp(prev.alarms, curr.alarms, sizeof(curr.alarms)) != 0);
        break;

      case SUB_TIMER:
        if (prev.subCursor != curr.subCursor ||
            prev.subEditing != curr.subEditing ||
            prev.timerRunning != curr.timerRunning) {
          renderFull(tft, curr);
          return;
        }
        if (prev.timerSecLeft != curr.timerSecLeft ||
            prev.timerTotalSec != curr.timerTotalSec) {
          drawSubTimerCardOnly(th, curr);
          _canvas.pushRect(tft, 12, 34, 296, 112);
        }
        return;

      case SUB_STOPWATCH: {
        if (prev.subCursor != curr.subCursor || prev.swRunning != curr.swRunning) {
          renderFull(tft, curr);
          return;
        }
        // Redraw chirurgico: MM:SS solo a cambio secondo (1 Hz), .d decimi a 10 Hz (52x48 px < 0.4 ms!)
        const uint32_t prevSec = prev.swElapsedMs / 1000UL;
        const uint32_t currSec = curr.swElapsedMs / 1000UL;
        const uint32_t prevTen = prev.swElapsedMs / 100UL;
        const uint32_t currTen = curr.swElapsedMs / 100UL;

        if (prevSec != currSec) {
          drawSubStopwatchMainDigits(th, curr);
          _canvas.pushRect(tft, SW_MAIN_X, SW_MAIN_Y, SW_MAIN_W, SW_MAIN_H);
          drawSubStopwatchTenthsOnly(th, curr);
          _canvas.pushRect(tft, SW_TENTH_X, SW_TENTH_Y, SW_TENTH_W, SW_TENTH_H);
        } else if (prevTen != currTen && (currSec < 3600UL)) {
          drawSubStopwatchTenthsOnly(th, curr);
          _canvas.pushRect(tft, SW_TENTH_X, SW_TENTH_Y, SW_TENTH_W, SW_TENTH_H);
        }

        if (prev.swLapCount != curr.swLapCount || prev.swLapMs != curr.swLapMs) {
          drawSubStopwatchLapRow(th, curr);
          _canvas.pushRect(tft, SW_LAP_X, SW_LAP_Y, SW_LAP_W, SW_LAP_H);
        }
        return;
      }

      case SUB_WEATHER:
        dirty = (prev.subCursor != curr.subCursor) ||
                (prev.weatherView != curr.weatherView) ||
                (prev.weather.valid != curr.weather.valid) ||
                (prev.weather.loading != curr.weather.loading) ||
                (prev.weather.wmoCode != curr.weather.wmoCode) ||
                (prev.weather.hasSlots != curr.weather.hasSlots) ||
                (prev.weather.futureCount != curr.weather.futureCount) ||
                (fabsf(prev.weather.tempCurrent - curr.weather.tempCurrent) >= 0.05f) ||
                (strcmp(prev.weatherCity, curr.weatherCity) != 0);
        break;

      case SUB_BREATH:
        if (prev.breathRunning != curr.breathRunning) {
          renderFull(tft, curr);
          return;
        }
        if (prev.breathStep != curr.breathStep ||
            prev.breathPhase != curr.breathPhase ||
            prev.breathSecLeft != curr.breathSecLeft) {
          drawSubBreathCardOnly(th, curr);
          _canvas.pushRect(tft, 12, 34, 296, 152);
        }
        return;

      case SUB_SPEEDTEST:
        if (prev.subCursor != curr.subCursor) {
          renderFull(tft, curr);
          return;
        }
        if (prev.speedtest.phase != curr.speedtest.phase ||
            prev.speedtest.progressPct != curr.speedtest.progressPct ||
            prev.speedtest.pingMs != curr.speedtest.pingMs ||
            prev.speedtest.rssiDbm != curr.speedtest.rssiDbm ||
            fabsf(prev.speedtest.downloadMbps - curr.speedtest.downloadMbps) >= 0.05f ||
            strcmp(prev.speedtest.statusMsg, curr.speedtest.statusMsg) != 0) {
          drawSubSpeedtestCoreOnly(th, curr);
          _canvas.pushRect(tft, 12, 32, 296, 156);
        }
        return;

      case SUB_SETTINGS:
        dirty = (prev.subCursor != curr.subCursor) ||
                (prev.subEditing != curr.subEditing) ||
                (prev.watchface != curr.watchface) ||
                (prev.buzzerEnabled != curr.buzzerEnabled) ||
                (prev.buzzerTone != curr.buzzerTone) ||
                (prev.screenTimeout != curr.screenTimeout) ||
                (prev.autoBrightness != curr.autoBrightness) ||
                (prev.tftRotation != curr.tftRotation) ||
                (prev.calReminder10m != curr.calReminder10m) ||
                (prev.ota.state != curr.ota.state) ||
                (prev.otaUpdateAvailable != curr.otaUpdateAvailable) ||
                (strcmp(prev.otaLatestVersion, curr.otaLatestVersion) != 0);
        break;

      case SUB_CALENDAR:
        dirty = (prev.subCursor != curr.subCursor) ||
                (prev.minute != curr.minute) ||
                (prev.calendar.configured != curr.calendar.configured) ||
                (prev.calendar.paired != curr.calendar.paired) ||
                (prev.calendar.loading != curr.calendar.loading) ||
                (prev.calendar.eventCount != curr.calendar.eventCount) ||
                (prev.calendar.lastSyncHour != curr.calendar.lastSyncHour) ||
                (prev.calendar.lastSyncMin != curr.calendar.lastSyncMin) ||
                (strcmp(prev.calendar.lastError, curr.calendar.lastError) != 0) ||
                (memcmp(prev.calendar.events, curr.calendar.events, sizeof(curr.calendar.events)) != 0);
        break;

      case SUB_PAIRING:
        dirty = (prev.wifiConnected != curr.wifiConnected) ||
                (prev.apMode != curr.apMode) ||
                (prev.calendar.configured != curr.calendar.configured) ||
                (prev.calendar.paired != curr.calendar.paired) ||
                (prev.calendar.justPaired != curr.calendar.justPaired) ||
                (prev.calendar.pair.active != curr.calendar.pair.active) ||
                (prev.calendar.pair.loading != curr.calendar.pair.loading) ||
                (prev.calendar.pair.expired != curr.calendar.pair.expired) ||
                (prev.calendar.pair.remainSec != curr.calendar.pair.remainSec) ||
                (strcmp(prev.calendar.pair.displayCode, curr.calendar.pair.displayCode) != 0) ||
                (strcmp(prev.calendar.pair.url, curr.calendar.pair.url) != 0) ||
                (strcmp(prev.calendar.pair.error, curr.calendar.pair.error) != 0);
        break;

      case SUB_WEBINFO:
        dirty = (strcmp(prev.ipStr, curr.ipStr) != 0);
        break;

      case SUB_FACTORY_RESET:
        if (prev.resetHoldPct != curr.resetHoldPct) {
          drawSubFactoryResetCardOnly(th, curr);
          _canvas.pushRect(tft, 12, 34, 296, 150);
        }
        return;

      case SUB_OTA:
        if (prev.ota.state != curr.ota.state ||
            strcmp(prev.ota.latestVersion, curr.ota.latestVersion) != 0 ||
            strcmp(prev.ota.lastError, curr.ota.lastError) != 0 ||
            strcmp(prev.ota.releaseNotes, curr.ota.releaseNotes) != 0) {
          renderFull(tft, curr);
          return;
        }
        if (prev.otaHoldPct != curr.otaHoldPct || prev.ota.progress != curr.ota.progress) {
          drawSubOtaCardOnly(th, curr);
          _canvas.pushRect(tft, 12, 34, 296, 150);
        }
        return;

      default:
        break;
    }
    if (dirty) {
      renderFull(tft, curr);
    }
    return;
  }

  // 3. Schermate principali (delta parziale protetto per banner allarme/timer)
  if (curr.page == PAGE_CLOCK) {
    CalendarEvent prevHomeEv, currHomeEv;
    const bool prevHasEv = getHomeFeaturedEvent(prev, prevHomeEv);
    const bool currHasEv = getHomeFeaturedEvent(curr, currHomeEv);
    if (prevHasEv != currHasEv) {
      renderFull(tft, curr);
      return;
    }

    const int16_t clkY = currHasEv ? HOME_CLK_CMP_Y : HOME_CLK_Y;
    const int16_t clkH = currHasEv ? HOME_CLK_CMP_H : HOME_CLK_H;
    const int16_t rowY = currHasEv ? HOME_ROW_CMP_Y : HOME_ROW_Y;
    const int16_t rowH = currHasEv ? HOME_ROW_CMP_H : HOME_ROW_H;

    if (prev.hasValidTime != curr.hasValidTime ||
        prev.wday != curr.wday || prev.mday != curr.mday || prev.mon != curr.mon) {
      char hdr[32];
      topBarTitleFor(curr, hdr, sizeof(hdr));
      drawTopBar(th, curr, hdr);
      _canvas.pushRect(tft, 0, 0, SCR_W, TOP_RULE_Y + 1);
    }

    if (curr.watchface == WF_ANALOG) {
      const int16_t dialY = currHasEv ? 30  : 32;
      const int16_t dialW = currHasEv ? 162 : 172;
      const int16_t dialH = currHasEv ? 162 : 188;
      const int16_t rX    = currHasEv ? 182 : 192;
      const int16_t rW    = currHasEv ? 126 : 116;

      if (prev.hour != curr.hour || prev.minute != curr.minute || prev.second != curr.second) {
        drawAnalogDialPanel(th, curr, currHasEv);
        if (alertActive) drawAlertBanner(th, curr);
        _canvas.pushRect(tft, 12, dialY, dialW, dialH);
      }

      if (prev.hour != curr.hour || prev.minute != curr.minute ||
          prev.snoozeActive != curr.snoozeActive || prev.snoozeHour != curr.snoozeHour ||
          prev.snoozeMinute != curr.snoozeMinute || prev.hasNextAlarm != curr.hasNextAlarm ||
          prev.nextAlarmHour != curr.nextAlarmHour || prev.nextAlarmMinute != curr.nextAlarmMinute ||
          prev.nightActive != curr.nightActive || prev.windDownActive != curr.windDownActive) {
        drawAnalogMetaCard(th, curr, currHasEv);
        _canvas.pushRect(tft, rX, currHasEv ? 30 : 32, rW, currHasEv ? 38 : 44);
      }

      if (prev.weather.valid != curr.weather.valid ||
          prev.weather.loading != curr.weather.loading ||
          prev.weather.wmoCode != curr.weather.wmoCode ||
          fabsf(prev.weather.tempCurrent - curr.weather.tempCurrent) >= 0.05f ||
          strcmp(prev.weatherCity, curr.weatherCity) != 0) {
        drawAnalogWeatherCard(th, curr, currHasEv);
        _canvas.pushRect(tft, rX, currHasEv ? 74 : 82, rW, currHasEv ? 56 : 66);
      }

      if (prev.timerRunning != curr.timerRunning ||
          prev.timerSecLeft != curr.timerSecLeft ||
          prev.pomoRunning != curr.pomoRunning ||
          prev.pomoPhase != curr.pomoPhase ||
          prev.pomoSecondsLeft != curr.pomoSecondsLeft ||
          prev.ledPreset != curr.ledPreset ||
          prev.ledBrightness != curr.ledBrightness) {
        drawAnalogStatusCard(th, curr, currHasEv);
        if (alertActive) drawAlertBanner(th, curr);
        _canvas.pushRect(tft, rX, currHasEv ? 136 : 154, rW, currHasEv ? 56 : 66);
      }

      if (currHasEv &&
          (prev.minute != curr.minute ||
           prevHomeEv.startEpoch != currHomeEv.startEpoch ||
           prevHomeEv.endEpoch != currHomeEv.endEpoch ||
           prevHomeEv.allDay != currHomeEv.allDay ||
           strcmp(prevHomeEv.title, currHomeEv.title) != 0 ||
           strcmp(prevHomeEv.date, currHomeEv.date) != 0)) {
        drawHomeCalendarPillAt(th, curr, currHomeEv, 198);
        if (alertActive) drawAlertBanner(th, curr);
        _canvas.pushRect(tft, HOME_CAL_PILL_X, 198, HOME_CAL_PILL_W, HOME_CAL_PILL_H);
      }
      return;
    }

    const bool flipChanged = (curr.watchface == WF_FLIP) &&
                             ((prev.flipAnimActive != curr.flipAnimActive) ||
                              (curr.flipAnimActive && prev.flipAnimPct != curr.flipAnimPct));
    if (prev.hour != curr.hour || prev.minute != curr.minute || prev.second != curr.second ||
        prev.snoozeActive != curr.snoozeActive || prev.snoozeHour != curr.snoozeHour ||
        prev.snoozeMinute != curr.snoozeMinute || prev.hasNextAlarm != curr.hasNextAlarm ||
        prev.nextAlarmHour != curr.nextAlarmHour || prev.nextAlarmMinute != curr.nextAlarmMinute ||
        prev.nightActive != curr.nightActive || prev.windDownActive != curr.windDownActive ||
        flipChanged) {
      if (curr.watchface == WF_FLIP) {
        drawFlipClockPanel(th, curr, currHasEv);
      } else {
        drawClockHeroPanel(th, curr, currHasEv);
      }
      _canvas.pushRect(tft, HOME_CLK_X, clkY, HOME_CLK_W, clkH);
    }

    if (currHasEv &&
        (prev.minute != curr.minute ||
         prevHomeEv.startEpoch != currHomeEv.startEpoch ||
         prevHomeEv.endEpoch != currHomeEv.endEpoch ||
         prevHomeEv.allDay != currHomeEv.allDay ||
         strcmp(prevHomeEv.title, currHomeEv.title) != 0 ||
         strcmp(prevHomeEv.date, currHomeEv.date) != 0)) {
      drawHomeCalendarPill(th, curr, currHomeEv);
      _canvas.pushRect(tft, HOME_CAL_PILL_X, HOME_CAL_PILL_Y, HOME_CAL_PILL_W, HOME_CAL_PILL_H);
    }

    if (prev.weather.valid != curr.weather.valid ||
        prev.weather.loading != curr.weather.loading ||
        prev.weather.wmoCode != curr.weather.wmoCode ||
        fabsf(prev.weather.tempCurrent - curr.weather.tempCurrent) >= 0.05f ||
        strcmp(prev.weatherCity, curr.weatherCity) != 0) {
      drawHomeOutdoorPanel(th, curr, currHasEv);
      if (alertActive) drawAlertBanner(th, curr);
      _canvas.pushRect(tft, HOME_OUT_X, rowY, HOME_OUT_W, rowH);
    }

    if (prev.timerRunning != curr.timerRunning ||
        prev.timerSecLeft != curr.timerSecLeft ||
        prev.pomoRunning != curr.pomoRunning ||
        prev.pomoPhase != curr.pomoPhase ||
        prev.pomoSecondsLeft != curr.pomoSecondsLeft ||
        prev.ledPreset != curr.ledPreset ||
        prev.ledBrightness != curr.ledBrightness) {
      drawHomeStatusPanel(th, curr, currHasEv);
      if (alertActive) drawAlertBanner(th, curr);
      _canvas.pushRect(tft, HOME_MOD_X, rowY, HOME_MOD_W, rowH);
    }
  } else if (curr.page == PAGE_POMODORO) {
    if (prev.pomoSecondsLeft != curr.pomoSecondsLeft ||
        prev.pomoPhaseTotalSec != curr.pomoPhaseTotalSec ||
        prev.pomoMinutes != curr.pomoMinutes ||
        prev.pomoPhase != curr.pomoPhase ||
        prev.pomoCycleIdx != curr.pomoCycleIdx ||
        prev.pomoCycles != curr.pomoCycles ||
        prev.pomoLongEvery != curr.pomoLongEvery ||
        prev.pomoRunning != curr.pomoRunning ||
        prev.pomoEditMode != curr.pomoEditMode) {
      drawPomodoroCard(th, curr);
      _canvas.pushRect(tft, POMO_CARD_X, POMO_CARD_Y, POMO_CARD_W, POMO_CARD_H);
    }
    if (prev.pomoRunning != curr.pomoRunning || prev.pomoEditMode != curr.pomoEditMode ||
        prev.pomoPhase != curr.pomoPhase) {
      drawPomodoroPill(th, curr);
      if (alertActive) drawAlertBanner(th, curr);
      _canvas.pushRect(tft, POMO_PILL_X, POMO_PILL_Y, POMO_PILL_W, POMO_PILL_H);
    }
  } else if (curr.page == PAGE_CLIMATE) {
    const bool tempChg = (prev.sensorValid != curr.sensorValid) ||
                         (fabsf(prev.tempC - curr.tempC) >= 0.05f);
    const bool humChg  = (prev.sensorValid != curr.sensorValid) ||
                         ((int)roundf(prev.humPct) != (int)roundf(curr.humPct));
    const bool outChg  = (prev.weather.valid != curr.weather.valid) ||
                         (prev.weather.humidity != curr.weather.humidity) ||
                         (fabsf(prev.weather.tempCurrent - curr.weather.tempCurrent) >= 0.05f);

    if (tempChg) {
      drawClimateTempCard(th, curr);
      _canvas.pushRect(tft, CLM_TEMP_X, CLM_CARD_Y, CLM_CARD_W, CLM_CARD_H);
    }
    if (humChg) {
      drawClimateHumCard(th, curr);
      _canvas.pushRect(tft, CLM_HUM_X, CLM_CARD_Y, CLM_CARD_W, CLM_CARD_H);
    }
    if (tempChg || humChg || outChg) {
      drawClimateComfortStrip(th, curr);
      if (alertActive) drawAlertBanner(th, curr);
      _canvas.pushRect(tft, CLM_STRIP_X, CLM_STRIP_Y, CLM_STRIP_W, CLM_STRIP_H);
    }
  } else if (curr.page == PAGE_MENU) {
    if (prev.menuCursor != curr.menuCursor) {
      const uint8_t oldPage = prev.menuCursor / 4;
      const uint8_t newPage = curr.menuCursor / 4;
      if (oldPage != newPage) {
        char hdr[32];
        topBarTitleFor(curr, hdr, sizeof(hdr));
        drawTopBar(th, curr, hdr);
        _canvas.pushRect(tft, 0, 0, SCR_W, TOP_RULE_Y + 1);
        _canvas.fillRect(MENU_X0, MENU_Y0, 296, 188, th.bg);
        const uint8_t baseIdx = newPage * 4;
        for (uint8_t i = 0; i < 4; i++) {
          const uint8_t idx = baseIdx + i;
          if (idx < MENU_ITEM_COUNT) {
            drawMenuTile(th, idx, idx == curr.menuCursor, curr);
          }
        }
        if (alertActive) drawAlertBanner(th, curr);
        _canvas.pushRect(tft, MENU_X0, MENU_Y0, 296, 188);
      } else {
        const uint8_t oldIdx = prev.menuCursor;
        const uint8_t newIdx = curr.menuCursor;
        drawMenuTile(th, oldIdx, false, curr);
        drawMenuTile(th, newIdx, true, curr);
        if (alertActive) drawAlertBanner(th, curr);

        auto pushTile = [&](uint8_t idx) {
          const uint8_t loc = idx % 4;
          const int16_t x = MENU_X0 + (int16_t)(loc % 2) * (MENU_TILE_W + MENU_GAP_X);
          const int16_t y = MENU_Y0 + (int16_t)(loc / 2) * (MENU_TILE_H + MENU_GAP_Y);
          _canvas.pushRect(tft, x, y, MENU_TILE_W, MENU_TILE_H);
        };
        pushTile(oldIdx);
        pushTile(newIdx);
      }
    } else if (curr.menuCursor < 4 &&
               ((prev.timerSecLeft != curr.timerSecLeft) ||
                ((prev.swElapsedMs / 1000UL) != (curr.swElapsedMs / 1000UL)))) {
      if (prev.timerSecLeft != curr.timerSecLeft) {
        drawMenuTile(th, 2, curr.menuCursor == 2, curr);
        if (alertActive) drawAlertBanner(th, curr);
        _canvas.pushRect(tft, MENU_X0, MENU_Y0 + MENU_TILE_H + MENU_GAP_Y,
                         MENU_TILE_W, MENU_TILE_H);
      }
      if ((prev.swElapsedMs / 1000UL) != (curr.swElapsedMs / 1000UL)) {
        drawMenuTile(th, 3, curr.menuCursor == 3, curr);
        if (alertActive) drawAlertBanner(th, curr);
        _canvas.pushRect(tft, MENU_X0 + MENU_TILE_W + MENU_GAP_X,
                         MENU_Y0 + MENU_TILE_H + MENU_GAP_Y,
                         MENU_TILE_W, MENU_TILE_H);
      }
    } else if ((curr.menuCursor / 4 == 1) && (prev.otaUpdateAvailable != curr.otaUpdateAvailable)) {
      drawMenuTile(th, 7, curr.menuCursor == 7, curr);
      if (alertActive) drawAlertBanner(th, curr);
      _canvas.pushRect(tft, MENU_X0 + MENU_TILE_W + MENU_GAP_X,
                       MENU_Y0 + MENU_TILE_H + MENU_GAP_Y,
                       MENU_TILE_W, MENU_TILE_H);
    }
  }
}
