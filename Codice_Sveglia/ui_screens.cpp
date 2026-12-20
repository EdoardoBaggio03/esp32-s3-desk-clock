#include "ui_screens.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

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

static const char* const MENU_LABELS[MENU_ITEM_COUNT] = {
  "Luci", "Sveglia", "Timer", "Cronom.",
  "Meteo", "Respiro", "Speedtest", "Opzioni",
  "WebApp"
};

static constexpr int16_t SCR_W = 320;
static constexpr int16_t SCR_H = 240;

// Header
static constexpr int16_t HDR_TITLE_X = 16;
static constexpr int16_t HDR_TITLE_Y = 8;
static constexpr int16_t HDR_TITLE_W = 222;
static constexpr int16_t HDR_TITLE_H = 24;

static constexpr int16_t WIFI_X = 246;
static constexpr int16_t WIFI_Y = 9;
static constexpr int16_t WIFI_W = 58;
static constexpr int16_t WIFI_H = 22;

// Pagina 1: Orologio
static constexpr int16_t CLK_CARD_X = 16;
static constexpr int16_t CLK_CARD_Y = 40;
static constexpr int16_t CLK_CARD_W = 288;
static constexpr int16_t CLK_CARD_H = 104;

static constexpr int16_t CLK_SUB_Y  = 154;
static constexpr int16_t CLK_SUB_W  = 138;
static constexpr int16_t CLK_SUB_H  = 62;
static constexpr int16_t CLK_TEMP_X = 16;
static constexpr int16_t CLK_HUM_X  = 166;

// Pagina 2: Pomodoro
static constexpr int16_t POMO_CARD_X = 16;
static constexpr int16_t POMO_CARD_Y = 40;
static constexpr int16_t POMO_CARD_W = 288;
static constexpr int16_t POMO_CARD_H = 116;

static constexpr int16_t POMO_PILL_X = 16;
static constexpr int16_t POMO_PILL_Y = 166;
static constexpr int16_t POMO_PILL_W = 288;
static constexpr int16_t POMO_PILL_H = 44;

// Pagina 3: Clima
static constexpr int16_t CLM_CARD_Y  = 40;
static constexpr int16_t CLM_CARD_W  = 138;
static constexpr int16_t CLM_CARD_H  = 116;
static constexpr int16_t CLM_TEMP_X  = 16;
static constexpr int16_t CLM_HUM_X   = 166;

static constexpr int16_t CLM_PILL_X  = 16;
static constexpr int16_t CLM_PILL_Y  = 166;
static constexpr int16_t CLM_PILL_W  = 288;
static constexpr int16_t CLM_PILL_H  = 44;

// Pagina 4: Menu 2x2 su 2 pagine (8 app totali, 4 per pagina)
static constexpr int16_t MENU_TILE_W = 138;
static constexpr int16_t MENU_TILE_H = 80;
static constexpr int16_t MENU_GAP_X  = 12;
static constexpr int16_t MENU_GAP_Y  = 10;
static constexpr int16_t MENU_X0     = 16;
static constexpr int16_t MENU_Y0     = 40;

UiRenderer::UiRenderer() : _canvas(SCR_W, SCR_H) {
  _lastQrUrl[0] = '\0';
}

bool UiRenderer::begin() {
  return _canvas.begin();
}

const UiTheme& UiRenderer::themeFor(bool darkMode) {
  return darkMode ? UI_THEME_DARK : UI_THEME_LIGHT;
}

// ==========================================
// ELEMENTI COMUNI
// ==========================================
void UiRenderer::drawHeaderTitle(const UiTheme& th, const char* title) {
  _canvas.fillRect(HDR_TITLE_X, HDR_TITLE_Y, HDR_TITLE_W, HDR_TITLE_H, th.bg);
  _canvas.drawLeftTextInBox(title, HDR_TITLE_X + 2, HDR_TITLE_Y,
                            HDR_TITLE_W - 4, HDR_TITLE_H,
                            &FreeSansBold9pt7b, th.textMuted);
}

void UiRenderer::drawWifiBadge(const UiTheme& th, bool connected, bool apMode) {
  _canvas.fillRect(WIFI_X - 2, WIFI_Y - 2, WIFI_W + 4, WIFI_H + 6, th.bg);
  _canvas.drawCard(WIFI_X, WIFI_Y, WIFI_W, WIFI_H, 11.0f,
                   th.card, th.cardBorder, th.shadow);

  if (apMode) {
    _canvas.fillCircleAA((float)(WIFI_X + 14), (float)(WIFI_Y + 11), 4.0f, th.infoColor);
    _canvas.drawFittedText("AP", WIFI_X + 20, WIFI_Y, WIFI_W - 22, WIFI_H,
                           &FreeSansBold9pt7b, nullptr, th.infoColor, 2);
  } else {
    const uint16_t iconCol = connected ? th.textPrimary : th.textMuted;
    const uint16_t dotCol  = connected ? th.okColor : th.accent;
    _canvas.drawWifiIconAA((float)(WIFI_X + 21), (float)(WIFI_Y + 11), 11.5f, iconCol, connected);
    _canvas.fillCircleAA((float)(WIFI_X + 44), (float)(WIFI_Y + 11), 4.0f, dotCol);
  }
}

void UiRenderer::drawPageDots(const UiTheme& th, Page activePage) {
  const float centerY = 229.0f;
  const float positions[4] = {124.0f, 148.0f, 172.0f, 196.0f};
  for (int i = 0; i < (int)PAGE_COUNT; i++) {
    if (i == (int)activePage) {
      _canvas.fillRoundRectAA(positions[i] - 8.0f, centerY - 3.0f, 16.0f, 6.0f, 3.0f, th.accent);
    } else {
      _canvas.fillCircleAA(positions[i], centerY, 3.0f, th.cardBorder);
    }
  }
}

void UiRenderer::drawAlertBanner(const UiTheme& th, const UiState& st) {
  // Margine opaco per staccare nettamente il banner dalle card sottostanti (TEMP/UMIDITA)
  _canvas.fillRoundRectAA(14.0f, 192.0f, 292.0f, 42.0f, 21.0f, th.bg);
  _canvas.fillRoundRectAA(16.0f, 194.0f, 288.0f, 38.0f, 19.0f, th.accent);
  if (st.alarmRinging) {
    _canvas.drawBellIconAA(38.0f, 213.0f, 18.0f, th.bg);
    _canvas.drawFittedText("SVEGLIA! CLICK O TOUCH", 52, 194, 244, 38,
                           &FreeSansBold9pt7b, &FreeSans9pt7b, th.bg, 6);
  } else if (st.timerRinging) {
    _canvas.drawTimerIconAA(38.0f, 213.0f, 18.0f, th.bg);
    _canvas.drawFittedText("TIMER SCADUTO! STOP", 52, 194, 244, 38,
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
// SPLASH SCREEN
// ==========================================
void UiRenderer::drawSplash(Adafruit_SPITFT& tft, bool darkMode, const char* subtitle) {
  const UiTheme& th = themeFor(darkMode);
  _canvas.fillScreen(th.bg);

  _canvas.drawCard(34, 60, 252, 120, 22.0f, th.card, th.cardBorder, th.shadow);
  _canvas.fillCircleAA(160.0f, 84.0f, 6.0f, th.accent);

  _canvas.drawFittedText("DESK CLOCK", 46, 98, 228, 32,
                         &FreeSansBold12pt7b, &FreeSansBold9pt7b, th.textPrimary, 8);
  _canvas.drawFittedText(subtitle, 46, 134, 228, 26,
                         &FreeSans9pt7b, nullptr, th.textMuted, 8);

  _canvas.pushFull(tft);
}

// ==========================================
// PAGINA 1: OROLOGIO
// ==========================================
void UiRenderer::drawClockDate(const UiTheme& th, const UiState& st) {
  char dateBuf[32];
  if (st.hasValidTime) {
    const uint8_t wd = (st.wday < 7) ? st.wday : 0;
    const uint8_t mo = (st.mon < 12) ? st.mon : 0;
    if (st.alarmEnabled) {
      snprintf(dateBuf, sizeof(dateBuf), "%s %u %s  |  %02u:%02u",
               GIORNI_IT[wd], (unsigned)st.mday, MESI_IT[mo],
               (unsigned)st.alarmHour, (unsigned)st.alarmMinute);
    } else {
      snprintf(dateBuf, sizeof(dateBuf), "%s %u %s",
               GIORNI_IT[wd], (unsigned)st.mday, MESI_IT[mo]);
    }
  } else {
    snprintf(dateBuf, sizeof(dateBuf), st.apMode ? "MODO SETUP AP" : "SINCRONIZZAZIONE...");
  }
  drawHeaderTitle(th, dateBuf);
}

void UiRenderer::drawClockCard(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(CLK_CARD_X - 2, CLK_CARD_Y - 2, CLK_CARD_W + 4, CLK_CARD_H + 6, th.bg);
  _canvas.drawCard(CLK_CARD_X, CLK_CARD_Y, CLK_CARD_W, CLK_CARD_H, 20.0f,
                   th.card, th.cardBorder, th.shadow);

  const uint16_t colonCol = (st.second % 2 == 0) ? th.accent : th.cardSubtle;
  _canvas.drawTimeDisplayAA(st.hour, st.minute,
                            CLK_CARD_X, CLK_CARD_Y, CLK_CARD_W, CLK_CARD_H,
                            42.0f, 66.0f, 8.0f,
                            th.textPrimary, colonCol);
}

void UiRenderer::drawClockTempCard(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(CLK_TEMP_X - 2, CLK_SUB_Y - 2, CLK_SUB_W + 4, CLK_SUB_H + 6, th.bg);
  _canvas.drawCard(CLK_TEMP_X, CLK_SUB_Y, CLK_SUB_W, CLK_SUB_H, 16.0f,
                   th.card, th.cardBorder, th.shadow);

  _canvas.drawThermoIconAA((float)(CLK_TEMP_X + 42), (float)(CLK_SUB_Y + 16), 11.0f, th.accent);
  _canvas.drawLeftTextInBox("TEMP", CLK_TEMP_X + 52, CLK_SUB_Y + 8, 72, 16,
                            &FreeSans9pt7b, th.textMuted);

  drawTempValueCentered(th, st.tempC, st.sensorValid,
                        CLK_TEMP_X + 8, CLK_SUB_Y + 28, CLK_SUB_W - 16, 26,
                        &FreeSansBold12pt7b, &FreeSans9pt7b, 2.4f);
}

void UiRenderer::drawClockHumCard(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(CLK_HUM_X - 2, CLK_SUB_Y - 2, CLK_SUB_W + 4, CLK_SUB_H + 6, th.bg);
  _canvas.drawCard(CLK_HUM_X, CLK_SUB_Y, CLK_SUB_W, CLK_SUB_H, 16.0f,
                   th.card, th.cardBorder, th.shadow);

  _canvas.drawDropIconAA((float)(CLK_HUM_X + 28), (float)(CLK_SUB_Y + 16), 11.0f, th.okColor);
  _canvas.drawLeftTextInBox("UMIDITA", CLK_HUM_X + 38, CLK_SUB_Y + 8, 90, 16,
                            &FreeSans9pt7b, th.textMuted);

  char hBuf[10];
  if (st.sensorValid) {
    snprintf(hBuf, sizeof(hBuf), "%d%%", (int)roundf(st.humPct));
  } else {
    snprintf(hBuf, sizeof(hBuf), "--%%");
  }
  _canvas.drawFittedText(hBuf, CLK_HUM_X + 8, CLK_SUB_Y + 28, CLK_SUB_W - 16, 26,
                         &FreeSansBold12pt7b, &FreeSans9pt7b, th.textPrimary, 4);
}

// ==========================================
// PAGINA 2: POMODORO
// ==========================================
void UiRenderer::drawPomodoroCard(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(POMO_CARD_X - 2, POMO_CARD_Y - 2, POMO_CARD_W + 4, POMO_CARD_H + 6, th.bg);
  _canvas.drawCard(POMO_CARD_X, POMO_CARD_Y, POMO_CARD_W, POMO_CARD_H, 20.0f,
                   th.card, th.cardBorder, th.shadow);

  if (st.pomoEditMode) {
    _canvas.drawRoundRectAA((float)POMO_CARD_X + 1.0f, (float)POMO_CARD_Y + 1.0f,
                            (float)POMO_CARD_W - 2.0f, (float)POMO_CARD_H - 2.0f,
                            19.5f, 2.2f, th.accent);
  }

  const uint8_t mm = (uint8_t)(st.pomoSecondsLeft / 60);
  const uint8_t ss = (uint8_t)(st.pomoSecondsLeft % 60);
  const uint16_t numCol = (st.pomoRunning || st.pomoEditMode) ? th.accent : th.textPrimary;

  _canvas.drawTimeDisplayAA(mm, ss,
                            POMO_CARD_X, POMO_CARD_Y + 8, POMO_CARD_W, 78,
                            38.0f, 60.0f, 7.5f,
                            numCol, numCol);

  const float barX = (float)(POMO_CARD_X + 24);
  const float barY = (float)(POMO_CARD_Y + 96);
  const float barW = (float)(POMO_CARD_W - 48);
  const float barH = 8.0f;

  _canvas.fillRoundRectAA(barX, barY, barW, barH, 4.0f, th.cardSubtle);
  const float totalSec = (float)((st.pomoMinutes > 0) ? (st.pomoMinutes * 60) : 1);
  float progress = (float)st.pomoSecondsLeft / totalSec;
  if (progress < 0.0f) progress = 0.0f;
  if (progress > 1.0f) progress = 1.0f;
  const float fillW = fmaxf(barH, barW * progress);
  _canvas.fillRoundRectAA(barX, barY, fillW, barH, 4.0f, th.accent);
}

void UiRenderer::drawPomodoroPill(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(POMO_PILL_X - 2, POMO_PILL_Y - 2, POMO_PILL_W + 4, POMO_PILL_H + 6, th.bg);

  if (st.pomoEditMode) {
    _canvas.drawCard(POMO_PILL_X, POMO_PILL_Y, POMO_PILL_W, POMO_PILL_H, 22.0f,
                     th.accentSoft, th.accent, th.shadow);
    _canvas.drawFittedText("RUOTA MINUTI  |  CLICK OK",
                           POMO_PILL_X, POMO_PILL_Y, POMO_PILL_W, POMO_PILL_H,
                           &FreeSansBold9pt7b, &FreeSans9pt7b, th.accent, 14);
  } else if (st.pomoRunning) {
    _canvas.fillRoundRectAA((float)POMO_PILL_X, (float)POMO_PILL_Y + 2.0f,
                            (float)POMO_PILL_W, (float)POMO_PILL_H, 22.0f, th.shadow);
    _canvas.fillRoundRectAA((float)POMO_PILL_X, (float)POMO_PILL_Y,
                            (float)POMO_PILL_W, (float)POMO_PILL_H, 22.0f, th.accent);
    _canvas.drawPauseIconAA((float)(POMO_PILL_X + 26), (float)(POMO_PILL_Y + 22), 13.0f, th.bg);
    _canvas.drawFittedText("IN CORSO  -  CLICK PAUSA",
                           POMO_PILL_X + 34, POMO_PILL_Y, POMO_PILL_W - 44, POMO_PILL_H,
                           &FreeSansBold9pt7b, &FreeSans9pt7b, th.bg, 8);
  } else {
    _canvas.drawCard(POMO_PILL_X, POMO_PILL_Y, POMO_PILL_W, POMO_PILL_H, 22.0f,
                     th.card, th.cardBorder, th.shadow);
    _canvas.drawPlayIconAA((float)(POMO_PILL_X + 26), (float)(POMO_PILL_Y + 22), 13.0f, th.accent);
    _canvas.drawFittedText("AVVIA  |  2x CLICK DURATA",
                           POMO_PILL_X + 34, POMO_PILL_Y, POMO_PILL_W - 44, POMO_PILL_H,
                           &FreeSans9pt7b, nullptr, th.textPrimary, 8);
  }
}

// ==========================================
// PAGINA 3: CLIMA
// ==========================================
void UiRenderer::drawClimateTempCard(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(CLM_TEMP_X - 2, CLM_CARD_Y - 2, CLM_CARD_W + 4, CLM_CARD_H + 6, th.bg);
  _canvas.drawCard(CLM_TEMP_X, CLM_CARD_Y, CLM_CARD_W, CLM_CARD_H, 20.0f,
                   th.card, th.cardBorder, th.shadow);

  _canvas.drawThermoIconAA((float)(CLM_TEMP_X + 42), (float)(CLM_CARD_Y + 20), 12.0f, th.accent);
  _canvas.drawLeftTextInBox("TEMP", CLM_TEMP_X + 52, CLM_CARD_Y + 12, 72, 16,
                            &FreeSansBold9pt7b, th.textMuted);

  drawTempValueCentered(th, st.tempC, st.sensorValid,
                        CLM_TEMP_X + 6, CLM_CARD_Y + 38, CLM_CARD_W - 12, 48,
                        &FreeSansBold18pt7b, &FreeSans9pt7b, 3.0f);

  const float barX = (float)(CLM_TEMP_X + 18);
  const float barY = (float)(CLM_CARD_Y + 98);
  const float barW = (float)(CLM_CARD_W - 36);
  _canvas.fillRoundRectAA(barX, barY, barW, 6.0f, 3.0f, th.cardSubtle);
  if (st.sensorValid) {
    float norm = (st.tempC - 15.0f) / 17.0f;
    if (norm < 0.0f) norm = 0.0f;
    if (norm > 1.0f) norm = 1.0f;
    _canvas.fillRoundRectAA(barX, barY, fmaxf(6.0f, barW * norm), 6.0f, 3.0f, th.accent);
  }
}

void UiRenderer::drawClimateHumCard(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(CLM_HUM_X - 2, CLM_CARD_Y - 2, CLM_CARD_W + 4, CLM_CARD_H + 6, th.bg);
  _canvas.drawCard(CLM_HUM_X, CLM_CARD_Y, CLM_CARD_W, CLM_CARD_H, 20.0f,
                   th.card, th.cardBorder, th.shadow);

  _canvas.drawDropIconAA((float)(CLM_HUM_X + 26), (float)(CLM_CARD_Y + 20), 12.0f, th.okColor);
  _canvas.drawLeftTextInBox("UMIDITA", CLM_HUM_X + 36, CLM_CARD_Y + 12, 92, 16,
                            &FreeSansBold9pt7b, th.textMuted);

  char hBuf[10];
  if (st.sensorValid) {
    snprintf(hBuf, sizeof(hBuf), "%d%%", (int)roundf(st.humPct));
  } else {
    snprintf(hBuf, sizeof(hBuf), "--%%");
  }
  _canvas.drawFittedText(hBuf, CLM_HUM_X + 8, CLM_CARD_Y + 38, CLM_CARD_W - 16, 48,
                         &FreeSansBold18pt7b, &FreeSansBold12pt7b, th.textPrimary, 4);

  const float barX = (float)(CLM_HUM_X + 18);
  const float barY = (float)(CLM_CARD_Y + 98);
  const float barW = (float)(CLM_CARD_W - 36);
  _canvas.fillRoundRectAA(barX, barY, barW, 6.0f, 3.0f, th.cardSubtle);
  if (st.sensorValid) {
    float norm = st.humPct / 100.0f;
    if (norm < 0.0f) norm = 0.0f;
    if (norm > 1.0f) norm = 1.0f;
    const uint16_t barCol = (st.humPct >= 35.0f && st.humPct <= 65.0f) ? th.okColor : th.warnColor;
    _canvas.fillRoundRectAA(barX, barY, fmaxf(6.0f, barW * norm), 6.0f, 3.0f, barCol);
  }
}

void UiRenderer::drawClimateComfortPill(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(CLM_PILL_X - 2, CLM_PILL_Y - 2, CLM_PILL_W + 4, CLM_PILL_H + 6, th.bg);
  _canvas.drawCard(CLM_PILL_X, CLM_PILL_Y, CLM_PILL_W, CLM_PILL_H, 22.0f,
                   th.card, th.cardBorder, th.shadow);

  uint16_t dotCol = th.textMuted;
  uint16_t txtCol = th.textMuted;
  const char* label = "LETTURA SENSORE...";

  if (st.sensorValid) {
    if (st.humPct < 35.0f) {
      dotCol = th.warnColor; txtCol = th.accent; label = "ARIA SECCA";
    } else if (st.humPct > 65.0f) {
      dotCol = th.warnColor; txtCol = th.accent; label = "AMBIENTE UMIDO";
    } else {
      dotCol = th.okColor; txtCol = th.textPrimary; label = "COMFORT IDEALE";
    }
  }

  _canvas.fillCircleAA((float)(CLM_PILL_X + 26), (float)(CLM_PILL_Y + 22), 5.0f, dotCol);
  _canvas.drawFittedText(label, CLM_PILL_X + 36, CLM_PILL_Y, CLM_PILL_W - 52, CLM_PILL_H,
                         &FreeSansBold9pt7b, &FreeSans9pt7b, txtCol, 8);
}

// ==========================================
// PAGINA 4: MENU APP 2x2 SU 3 PAGINE (9 APP)
// ==========================================
void UiRenderer::drawMenuHeader(const UiTheme& th, uint8_t menuPage) {
  char hdr[24];
  const uint8_t totalPages = (uint8_t)((MENU_ITEM_COUNT + 3U) / 4U);
  snprintf(hdr, sizeof(hdr), "MENU APP  %u/%u", (unsigned)(menuPage + 1), (unsigned)totalPages);
  drawHeaderTitle(th, hdr);
}

void UiRenderer::drawMenuTile(const UiTheme& th, uint8_t idx, bool selected, const UiState& st) {
  if (idx >= MENU_ITEM_COUNT) return;
  const uint8_t localIdx = idx % 4;
  const uint8_t col = localIdx % 2;
  const uint8_t row = localIdx / 2;
  const int16_t x = MENU_X0 + (int16_t)col * (MENU_TILE_W + MENU_GAP_X);
  const int16_t y = MENU_Y0 + (int16_t)row * (MENU_TILE_H + MENU_GAP_Y);

  _canvas.fillRect(x - 2, y - 2, MENU_TILE_W + 4, MENU_TILE_H + 6, th.bg);
  _canvas.drawCard(x, y, MENU_TILE_W, MENU_TILE_H, 18.0f,
                   selected ? th.accentSoft : th.card,
                   selected ? th.accent : th.cardBorder,
                   th.shadow);
  if (selected) {
    _canvas.drawRoundRectAA((float)x + 1.0f, (float)y + 1.0f,
                            (float)MENU_TILE_W - 2.0f, (float)MENU_TILE_H - 2.0f,
                            17.5f, 2.0f, th.accent);
  }

  const float icx = (float)(x + 28);
  const float icy = (float)(y + 40);
  const uint16_t iconCol = selected ? th.accent : th.textPrimary;

  char subBuf[16];
  subBuf[0] = '\0';

  switch (idx) {
    case 0:
      _canvas.drawBulbIconAA(icx, icy, 28.0f, iconCol);
      snprintf(subBuf, sizeof(subBuf), "%s", LedEffects::presetShortName(st.ledPreset));
      break;
    case 1:
      _canvas.drawBellIconAA(icx, icy, 28.0f, st.alarmEnabled ? th.accent : iconCol);
      if (st.alarmEnabled) {
        snprintf(subBuf, sizeof(subBuf), "%02u:%02u", (unsigned)st.alarmHour, (unsigned)st.alarmMinute);
      } else {
        snprintf(subBuf, sizeof(subBuf), "OFF");
      }
      break;
    case 2:
      _canvas.drawTimerIconAA(icx, icy, 28.0f, (st.timerRunning || st.timerRinging) ? th.accent : iconCol);
      if (st.timerRunning || st.timerSecLeft > 0) {
        snprintf(subBuf, sizeof(subBuf), "%02lu:%02lu",
                 (unsigned long)(st.timerSecLeft / 60UL), (unsigned long)(st.timerSecLeft % 60UL));
      } else {
        snprintf(subBuf, sizeof(subBuf), "Conto");
      }
      break;
    case 3:
      _canvas.drawStopwatchIconAA(icx, icy, 28.0f, st.swRunning ? th.okColor : iconCol);
      if (st.swRunning || st.swElapsedMs > 0) {
        const uint32_t totSec = st.swElapsedMs / 1000UL;
        snprintf(subBuf, sizeof(subBuf), "%02lu:%02lu",
                 (unsigned long)((totSec / 60UL) % 100UL), (unsigned long)(totSec % 60UL));
      } else {
        snprintf(subBuf, sizeof(subBuf), "Start");
      }
      break;
    case 4:
      _canvas.drawWeatherIconAA(icx, icy, 30.0f, st.weather.icon, th.accent, th.textMuted, th.infoColor);
      if (st.weather.valid) {
        snprintf(subBuf, sizeof(subBuf), "%.1f C", st.weather.tempCurrent);
      } else {
        snprintf(subBuf, sizeof(subBuf), "Live");
      }
      break;
    case 5:
      _canvas.drawBreathIconAA(icx, icy, 28.0f, iconCol);
      snprintf(subBuf, sizeof(subBuf), "4-4-4-4");
      break;
    case 6:
      _canvas.drawSpeedIconAA(icx, icy, 28.0f, iconCol);
      if (st.speedtest.phase == ST_DONE) {
        snprintf(subBuf, sizeof(subBuf), "%.0f Mbps", st.speedtest.downloadMbps);
      } else {
        snprintf(subBuf, sizeof(subBuf), "Rete");
      }
      break;
    case 7:
      _canvas.drawGearIconAA(icx, icy, 28.0f, iconCol);
      snprintf(subBuf, sizeof(subBuf), "Sistema");
      break;
    case 8:
    default:
      _canvas.drawGlobeIconAA(icx, icy, 28.0f, iconCol);
      snprintf(subBuf, sizeof(subBuf), "QR & IP");
      break;
  }

  _canvas.drawLeftTextInBox(MENU_LABELS[idx], x + 52, y + 18, 80, 22,
                            &FreeSansBold9pt7b, selected ? th.accent : th.textPrimary);
  _canvas.drawLeftTextInBox(subBuf, x + 52, y + 44, 80, 18,
                            &FreeSans9pt7b, th.textMuted);
}

// ==========================================
// SUB 1: LUCI LED
// ==========================================
void UiRenderer::drawSubLed(const UiTheme& th, const UiState& st) {
  drawHeaderTitle(th, "< LUCI LED");

  // Card 0: Preset
  const bool sel0 = (st.subCursor == 0);
  _canvas.drawCard(16, 40, 288, 78, 18.0f,
                   (sel0 && st.subEditing) ? th.accentSoft : th.card,
                   sel0 ? th.accent : th.cardBorder, th.shadow);
  if (sel0) {
    _canvas.drawRoundRectAA(17.0f, 41.0f, 286.0f, 76.0f, 17.5f, 2.0f, th.accent);
  }

  // Anteprima colore del preset (13 LED WS2812B)
  AppConfig tmpCfg;
  tmpCfg.ledCustomR = st.ledCustomR;
  tmpCfg.ledCustomG = st.ledCustomG;
  tmpCfg.ledCustomB = st.ledCustomB;
  uint8_t sr = 255, sg = 175, sb = 80;
  LedEffects::presetSwatchRgb(st.ledPreset, tmpCfg, sr, sg, sb);
  const uint16_t swatchCol = (st.ledPreset == LED_PRESET_OFF)
                                 ? th.cardSubtle
                                 : AACanvas::rgb888to565(sr, sg, sb);
  _canvas.fillCircleAA(48.0f, 79.0f, 16.0f, swatchCol);
  _canvas.drawCircleAA(48.0f, 79.0f, 16.0f, 1.5f, th.cardBorder);

  _canvas.drawLeftTextInBox(st.subEditing && sel0 ? "PRESET (RUOTA)" : "PRESET LED (13)",
                            78, 48, 210, 18, &FreeSans9pt7b, th.textMuted);
  _canvas.drawLeftTextInBox(LedEffects::presetName(st.ledPreset), 78, 72, 214, 32,
                            &FreeSansBold12pt7b, th.textPrimary);

  // Card 1: Luminosità LED (limitata a LED_MAX_SAFE_BRIGHTNESS per sicurezza 5V)
  const bool sel1 = (st.subCursor == 1);
  _canvas.drawCard(16, 128, 288, 56, 16.0f,
                   (sel1 && st.subEditing) ? th.accentSoft : th.card,
                   sel1 ? th.accent : th.cardBorder, th.shadow);
  if (sel1) {
    _canvas.drawRoundRectAA(17.0f, 129.0f, 286.0f, 54.0f, 15.5f, 2.0f, th.accent);
  }

  const int clampedBri = (st.ledBrightness > LED_MAX_SAFE_BRIGHTNESS) ? LED_MAX_SAFE_BRIGHTNESS : st.ledBrightness;
  const int pct = (int)((clampedBri * 100) / LED_MAX_SAFE_BRIGHTNESS);
  char briBuf[24];
  snprintf(briBuf, sizeof(briBuf), "LUMINOSITA  %d%%", pct);
  _canvas.drawLeftTextInBox(briBuf, 30, 134, 256, 20, &FreeSans9pt7b, th.textMuted);

  _canvas.fillRoundRectAA(30.0f, 162.0f, 260.0f, 10.0f, 5.0f, th.cardSubtle);
  const float fillW = fmaxf(10.0f, 260.0f * ((float)clampedBri / (float)LED_MAX_SAFE_BRIGHTNESS));
  _canvas.fillRoundRectAA(30.0f, 162.0f, fillW, 10.0f, 5.0f, th.accent);

  // Pillola 2: Indietro
  const bool sel2 = (st.subCursor == 2);
  _canvas.drawCard(16, 194, 288, 36, 18.0f,
                   sel2 ? th.accent : th.card,
                   sel2 ? th.accent : th.cardBorder, th.shadow);
  _canvas.drawFittedText("< TORNA AL MENU", 16, 194, 288, 36,
                         &FreeSansBold9pt7b, &FreeSans9pt7b,
                         sel2 ? th.bg : th.textPrimary, 12);
}

// ==========================================
// SUB 2: SVEGLIA
// ==========================================
void UiRenderer::drawSubAlarm(const UiTheme& th, const UiState& st) {
  drawHeaderTitle(th, "< SVEGLIA");

  _canvas.drawCard(16, 40, 288, 112, 20.0f, th.card, th.cardBorder, th.shadow);

  const bool editH = (st.subCursor == 1 && st.subEditing);
  const bool editM = (st.subCursor == 2 && st.subEditing);
  const uint16_t digitCol = st.alarmEnabled ? th.textPrimary : th.textMuted;

  _canvas.drawTimeDisplayAA(st.alarmHour, st.alarmMinute,
                            16, 44, 288, 86,
                            40.0f, 64.0f, 7.8f,
                            digitCol, st.alarmEnabled ? th.accent : th.cardSubtle);

  // Sottolineatura visiva su ORA o MINUTI durante modifica
  if (editH || st.subCursor == 1) {
    _canvas.fillRoundRectAA(66.0f, 134.0f, 84.0f, 6.0f, 3.0f, editH ? th.accent : th.cardBorder);
  }
  if (editM || st.subCursor == 2) {
    _canvas.fillRoundRectAA(170.0f, 134.0f, 84.0f, 6.0f, 3.0f, editM ? th.accent : th.cardBorder);
  }

  // 4 pulsanti in basso: ON/OFF, Ora, Min, Menu (font uniforme FreeSans9pt7b)
  const char* btns[4] = {
    st.alarmEnabled ? "ON" : "OFF",
    "Ora",
    "Min",
    "Menu"
  };
  for (uint8_t i = 0; i < 4; i++) {
    const int16_t bx = 16 + (int16_t)i * 74;
    const int16_t bw = 66;
    const bool sel = (st.subCursor == i);
    uint16_t bg = th.card;
    uint16_t txt = th.textPrimary;
    if (i == 0 && st.alarmEnabled) {
      bg = th.okColor; txt = th.bg;
    } else if (sel && st.subEditing) {
      bg = th.accent; txt = th.bg;
    } else if (sel) {
      bg = th.accentSoft; txt = th.accent;
    }
    _canvas.drawCard(bx, 166, bw, 46, 15.0f, bg, sel ? th.accent : th.cardBorder, th.shadow);
    if (sel) {
      _canvas.drawRoundRectAA((float)bx + 1.0f, 167.0f, (float)bw - 2.0f, 44.0f, 14.5f, 2.0f, th.accent);
    }
    _canvas.drawFittedText(btns[i], bx, 166, bw, 46, &FreeSans9pt7b, nullptr, txt, 4);
  }

  const char* hint = st.subEditing ? "RUOTA PER MODIFICARE  |  CLICK OK" : "RUOTA SELEZIONA  |  CLICK CONFERMA";
  _canvas.drawFittedText(hint, 16, 218, 288, 18, nullptr, nullptr, th.textMuted, 4);
}

// ==========================================
// SUB 3: TIMER CONTO ALLA ROVESCIA
// ==========================================
void UiRenderer::drawSubTimerCardOnly(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(14, 38, 292, 114, th.bg);
  _canvas.drawCard(16, 40, 288, 108, 20.0f, th.card, th.cardBorder, th.shadow);

  const bool editM = (st.subCursor == 2 && st.subEditing);
  const bool editS = (st.subCursor == 3 && st.subEditing);
  if (editM || editS) {
    _canvas.drawRoundRectAA(17.0f, 41.0f, 286.0f, 106.0f, 19.5f, 2.0f, th.accent);
  }

  const uint8_t mm = (uint8_t)((st.timerSecLeft / 60UL) > 99UL ? 99UL : (st.timerSecLeft / 60UL));
  const uint8_t ss = (uint8_t)(st.timerSecLeft % 60UL);
  const uint16_t digitCol = (st.timerRunning || st.timerRinging || editM || editS)
                                ? th.accent
                                : th.textPrimary;

  _canvas.drawTimeDisplayAA(mm, ss,
                            16, 44, 288, 76,
                            38.0f, 58.0f, 7.2f,
                            digitCol, st.timerRunning ? th.accent : th.cardSubtle);

  if (editM || st.subCursor == 2) {
    _canvas.fillRoundRectAA(66.0f, 122.0f, 80.0f, 4.0f, 2.0f, editM ? th.accent : th.cardBorder);
  }
  if (editS || st.subCursor == 3) {
    _canvas.fillRoundRectAA(174.0f, 122.0f, 80.0f, 4.0f, 2.0f, editS ? th.accent : th.cardBorder);
  }

  // Barra progresso conto alla rovescia
  const float barX = 36.0f;
  const float barY = 132.0f;
  const float barW = 248.0f;
  _canvas.fillRoundRectAA(barX, barY, barW, 7.0f, 3.5f, th.cardSubtle);
  const float tot = (st.timerTotalSec > 0UL) ? (float)st.timerTotalSec : 1.0f;
  float prog = (float)st.timerSecLeft / tot;
  if (prog < 0.0f) prog = 0.0f;
  if (prog > 1.0f) prog = 1.0f;
  if (st.timerSecLeft > 0UL) {
    _canvas.fillRoundRectAA(barX, barY, fmaxf(7.0f, barW * prog), 7.0f, 3.5f, th.accent);
  }
}

void UiRenderer::drawSubTimer(const UiTheme& th, const UiState& st) {
  drawHeaderTitle(th, "< TIMER");
  drawSubTimerCardOnly(th, st);

  // 4 pulsanti rapidi: Avvia/Pausa, Reset, Min, Sec
  const char* btns[4] = {
    st.timerRunning ? "Pausa" : "Avvia",
    "Reset",
    "Min",
    "Sec"
  };
  for (uint8_t i = 0; i < 4; i++) {
    const int16_t bx = 16 + (int16_t)i * 74;
    const int16_t bw = 66;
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
    _canvas.drawCard(bx, 156, bw, 38, 13.0f, bg, sel ? th.accent : th.cardBorder, th.shadow);
    if (sel) {
      _canvas.drawRoundRectAA((float)bx + 1.0f, 157.0f, (float)bw - 2.0f, 36.0f, 12.5f, 1.8f, th.accent);
    }
    _canvas.drawFittedText(btns[i], bx, 156, bw, 38, &FreeSans9pt7b, nullptr, txt, 3);
  }

  // Pillola 4: Torna al Menu
  const bool selBack = (st.subCursor == 4);
  _canvas.drawCard(16, 200, 288, 32, 16.0f,
                   selBack ? th.accent : th.card,
                   selBack ? th.accent : th.cardBorder, th.shadow);
  const char* footTxt = st.subEditing ? "RUOTA VALORE  |  CLICK OK" : "< TORNA AL MENU";
  _canvas.drawFittedText(footTxt, 16, 200, 288, 32,
                         &FreeSansBold9pt7b, &FreeSans9pt7b,
                         selBack ? th.bg : th.textPrimary, 8);
}

// ==========================================
// SUB 4: CRONOMETRO (MM:SS.d / HH:MM:SS + GIRO)
// ==========================================
static void formatStopwatch(uint32_t ms, char* buf, size_t cap) {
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

void UiRenderer::drawSubStopwatchCardOnly(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(14, 38, 292, 120, th.bg);
  _canvas.drawCard(16, 40, 288, 114, 20.0f, th.card, th.cardBorder, th.shadow);

  // Stato in alto nella card
  const uint16_t stDot = st.swRunning ? th.okColor : (st.swElapsedMs > 0UL ? th.accent : th.textMuted);
  const char* stLbl = st.swRunning ? "IN CORSO" : (st.swElapsedMs > 0UL ? "IN PAUSA" : "PRONTO");
  _canvas.fillCircleAA(36.0f, 56.0f, 4.5f, stDot);
  _canvas.drawLeftTextInBox(stLbl, 46, 47, 130, 18, &FreeSansBold9pt7b, stDot);

  // Tempo principale MM:SS.d (o HH:MM:SS)
  char timeBuf[16];
  formatStopwatch(st.swElapsedMs, timeBuf, sizeof(timeBuf));
  _canvas.drawFittedText(timeBuf, 24, 66, 272, 48,
                         &FreeSansBold18pt7b, &FreeSansBold12pt7b,
                         st.swRunning ? th.accent : th.textPrimary, 8);

  // Riga Giro / Lap in basso nella card
  char lapBuf[32];
  if (st.swLapCount > 0) {
    char lapTime[16];
    formatStopwatch(st.swLapMs, lapTime, sizeof(lapTime));
    snprintf(lapBuf, sizeof(lapBuf), "GIRO #%u   %s", (unsigned)st.swLapCount, lapTime);
  } else {
    snprintf(lapBuf, sizeof(lapBuf), "NESSUN GIRO REGISTRATO");
  }
  _canvas.fillRoundRectAA(32.0f, 122.0f, 256.0f, 22.0f, 11.0f, th.cardSubtle);
  _canvas.drawFittedText(lapBuf, 36, 122, 248, 22, nullptr, nullptr, th.textMuted, 4);
}

void UiRenderer::drawSubStopwatch(const UiTheme& th, const UiState& st) {
  drawHeaderTitle(th, "< CRONOMETRO");
  drawSubStopwatchCardOnly(th, st);

  const char* btns[4] = {
    st.swRunning ? "Stop" : "Start",
    "Giro",
    "Reset",
    "Menu"
  };
  for (uint8_t i = 0; i < 4; i++) {
    const int16_t bx = 16 + (int16_t)i * 74;
    const int16_t bw = 66;
    const bool sel = (st.subCursor == i);
    uint16_t bg = th.card;
    uint16_t txt = th.textPrimary;
    if (i == 0 && st.swRunning) {
      bg = th.okColor; txt = th.bg;
    } else if (sel) {
      bg = th.accentSoft; txt = th.accent;
    }
    _canvas.drawCard(bx, 164, bw, 46, 15.0f, bg, sel ? th.accent : th.cardBorder, th.shadow);
    if (sel) {
      _canvas.drawRoundRectAA((float)bx + 1.0f, 165.0f, (float)bw - 2.0f, 44.0f, 14.5f, 2.0f, th.accent);
    }
    _canvas.drawFittedText(btns[i], bx, 164, bw, 46, &FreeSans9pt7b, nullptr, txt, 4);
  }

  _canvas.drawFittedText("RUOTA SELEZIONA  |  CLICK CONFERMA",
                         16, 218, 288, 18, nullptr, nullptr, th.textMuted, 4);
}

// ==========================================
// SUB 5: METEO OPEN-METEO
// ==========================================
void UiRenderer::drawSubWeather(const UiTheme& th, const UiState& st) {
  drawHeaderTitle(th, "< METEO");

  // Card principale meteo
  _canvas.drawCard(16, 40, 288, 118, 20.0f, th.card, th.cardBorder, th.shadow);

  // Icona meteo grande a sinistra
  _canvas.drawWeatherIconAA(78.0f, 98.0f, 58.0f, st.weather.icon,
                            th.accent, th.textMuted, th.infoColor);

  // Città + Temperatura + Stato a destra
  _canvas.drawLeftTextInBox(st.weatherCity, 134, 48, 160, 20, &FreeSansBold9pt7b, th.textMuted);
  drawTempValueCentered(th, st.weather.tempCurrent, st.weather.valid,
                        134, 72, 154, 46,
                        &FreeSansBold18pt7b, &FreeSans9pt7b, 3.0f);
  const char* statusTxt = st.weather.loading ? "Aggiornamento..." : st.weather.desc;
  _canvas.drawFittedText(statusTxt, 134, 124, 158, 24,
                         &FreeSans9pt7b, nullptr, th.accent, 4);

  // Min / Max a sinistra in basso
  _canvas.drawCard(16, 168, 156, 56, 16.0f, th.card, th.cardBorder, th.shadow);
  _canvas.drawFittedText("MIN  /  MAX", 22, 174, 144, 16, nullptr, nullptr, th.textMuted, 4);
  char mmBuf[20];
  if (st.weather.valid) {
    snprintf(mmBuf, sizeof(mmBuf), "%.0f / %.0f C", st.weather.tempMin, st.weather.tempMax);
  } else {
    snprintf(mmBuf, sizeof(mmBuf), "-- / -- C");
  }
  _canvas.drawFittedText(mmBuf, 22, 192, 144, 26, &FreeSansBold12pt7b, &FreeSans9pt7b, th.textPrimary, 4);

  // Azione a destra (0 = Aggiorna, 1 = Indietro)
  const bool selBack = (st.subCursor == 1);
  _canvas.drawCard(182, 168, 122, 56, 16.0f,
                   selBack ? th.accent : th.accentSoft,
                   th.accent, th.shadow);
  _canvas.drawFittedText(selBack ? "< MENU" : "AGGIORNA", 186, 168, 114, 56,
                         &FreeSansBold9pt7b, &FreeSans9pt7b,
                         selBack ? th.bg : th.accent, 6);
}

// ==========================================
// SUB 5: BOX BREATHING GUIDATO (4-4-4-4)
// ==========================================
void UiRenderer::drawSubBreathCardOnly(const UiTheme& th, const UiState& st) {
  _canvas.fillRect(14, 38, 292, 150, th.bg);
  _canvas.drawCard(16, 40, 288, 144, 20.0f, th.card, th.cardBorder, th.shadow);

  const float cx = 90.0f;
  const float cy = 112.0f;
  const float norm = (float)st.breathStep / 100.0f;
  const float minR = 16.0f;
  const float maxR = 45.0f;
  const float curR = minR + (maxR - minR) * norm;

  _canvas.drawCircleAA(cx, cy, maxR + 3.0f, 1.4f, th.cardSubtle);
  _canvas.fillCircleAA(cx, cy, curR + 5.0f, th.accentSoft);
  const uint16_t mainCol = st.breathRunning ? th.accent : th.cardBorder;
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
                            154, 70, 140, 28, &FreeSansBold12pt7b,
                            st.breathRunning ? th.textPrimary : th.textMuted);
  _canvas.drawLeftTextInBox(st.breathRunning ? PHASE_HINTS[ph] : "Click per riprendere",
                            154, 102, 140, 22, &FreeSans9pt7b, th.textMuted);

  for (uint8_t i = 0; i < 4; i++) {
    const float px = 154.0f + (float)i * 33.0f;
    const uint16_t pCol = (st.breathRunning && i == ph) ? th.accent : th.cardSubtle;
    _canvas.fillRoundRectAA(px, 138.0f, 26.0f, 7.0f, 3.5f, pCol);
  }
}

void UiRenderer::drawSubBreath(const UiTheme& th, const UiState& st) {
  drawHeaderTitle(th, "< RESPIRO 4-4-4-4");
  drawSubBreathCardOnly(th, st);

  _canvas.drawCard(16, 194, 288, 36, 18.0f,
                   st.breathRunning ? th.card : th.accent,
                   st.breathRunning ? th.cardBorder : th.accent, th.shadow);
  const char* pillTxt = st.breathRunning
                            ? "CLICK: PAUSA  |  TIENI: MENU"
                            : "CLICK: AVVIA  |  TIENI: MENU";
  _canvas.drawFittedText(pillTxt, 16, 194, 288, 36,
                         &FreeSansBold9pt7b, &FreeSans9pt7b,
                         st.breathRunning ? th.textPrimary : th.bg, 10);
}

// ==========================================
// SUB 8: IMPOSTAZIONI RAPIDE (7 VOCI SCROLLABILI)
// ==========================================
void UiRenderer::drawSubSettings(const UiTheme& th, const UiState& st) {
  drawHeaderTitle(th, st.subEditing ? "< IMPOSTAZ. (RUOTA)" : "< IMPOSTAZIONI");

  static constexpr uint8_t ITEM_COUNT = 7;
  const char* names[ITEM_COUNT] = {
    "Tema Display",
    "Buzzer Audio",
    "Suono Sveglia",
    "Auto-Sleep",
    "Luminosita",
    "Rotazione",
    "Torna al Menu"
  };
  const char* scrVal = (st.screenTimeout < SCR_TO_COUNT)
                           ? SCREEN_TIMEOUT_NAMES[st.screenTimeout]
                           : SCREEN_TIMEOUT_NAMES[SCR_TO_1M];
  const char* vals[ITEM_COUNT] = {
    st.darkMode ? "Scuro" : "Chiaro",
    st.buzzerEnabled ? "ON" : "OFF",
    BuzzerAudio::toneShortName(st.buzzerTone),
    scrVal,
    st.autoBrightness ? "Auto" : "Man.",
    (st.tftRotation == 3) ? "Cap 3" : "Std 1",
    "<"
  };

  uint8_t topIdx = 0;
  if (st.subCursor >= 4) topIdx = (uint8_t)(st.subCursor - 3);
  if (topIdx > ITEM_COUNT - 4) topIdx = ITEM_COUNT - 4;

  for (uint8_t row = 0; row < 4; row++) {
    const uint8_t idx = (uint8_t)(topIdx + row);
    if (idx >= ITEM_COUNT) break;
    const int16_t y = 40 + (int16_t)row * 48;
    const bool sel = (st.subCursor == idx);
    const bool editingRow = (sel && st.subEditing);

    _canvas.drawCard(16, y, 288, 42, 14.0f,
                     sel ? th.accentSoft : th.card,
                     sel ? th.accent : th.cardBorder, th.shadow);
    if (sel) {
      _canvas.drawRoundRectAA(17.0f, (float)y + 1.0f, 286.0f, 40.0f, 13.5f,
                              editingRow ? 2.4f : 1.8f, th.accent);
    }

    _canvas.drawLeftTextInBox(names[idx], 30, y, 162, 42, &FreeSans9pt7b,
                              sel ? th.accent : th.textPrimary);

    const uint16_t pillBg  = editingRow ? th.okColor : (sel ? th.accent : th.cardSubtle);
    const uint16_t pillTxt = (editingRow || sel) ? th.bg : th.textPrimary;
    _canvas.fillRoundRectAA(198.0f, (float)(y + 8), 94.0f, 26.0f, 13.0f, pillBg);
    _canvas.drawFittedText(vals[idx], 198, y + 8, 94, 26,
                           &FreeSans9pt7b, nullptr, pillTxt, 4);
  }
}

// ==========================================
// SUB 7: SPEEDTEST RETE
// ==========================================
void UiRenderer::drawSubSpeedtest(const UiTheme& th, const UiState& st) {
  drawHeaderTitle(th, "< SPEEDTEST RETE");

  // Card principale Download + barra progresso
  _canvas.drawCard(16, 38, 288, 96, 18.0f, th.card, th.cardBorder, th.shadow);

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
  _canvas.drawFittedText(speedBuf, 24, 46, 272, 42,
                         &FreeSansBold18pt7b, &FreeSansBold12pt7b, valCol, 8);

  _canvas.drawFittedText(st.speedtest.statusMsg, 24, 90, 272, 18,
                         &FreeSans9pt7b, nullptr, th.textMuted, 8);

  // Barra progresso arrotondata
  _canvas.fillRoundRectAA(34.0f, 116.0f, 252.0f, 8.0f, 4.0f, th.cardSubtle);
  if (st.speedtest.progressPct > 0) {
    const float fillW = fmaxf(8.0f, 252.0f * ((float)st.speedtest.progressPct / 100.0f));
    const uint16_t barCol = (st.speedtest.phase == ST_DONE) ? th.okColor : th.accent;
    _canvas.fillRoundRectAA(34.0f, 116.0f, fillW, 8.0f, 4.0f, barCol);
  }

  // Due mini-card: Ping & Segnale Wi-Fi
  _canvas.drawCard(16, 142, 138, 46, 14.0f, th.card, th.cardBorder, th.shadow);
  _canvas.drawFittedText("PING", 20, 145, 130, 14, nullptr, nullptr, th.textMuted, 4);
  char pingBuf[16];
  if (st.speedtest.pingMs > 0) {
    snprintf(pingBuf, sizeof(pingBuf), "%u ms", (unsigned)st.speedtest.pingMs);
  } else {
    snprintf(pingBuf, sizeof(pingBuf), "-- ms");
  }
  _canvas.drawFittedText(pingBuf, 20, 160, 130, 24, &FreeSansBold12pt7b, &FreeSans9pt7b, th.textPrimary, 4);

  _canvas.drawCard(166, 142, 138, 46, 14.0f, th.card, th.cardBorder, th.shadow);
  _canvas.drawFittedText("SEGNALE", 170, 145, 130, 14, nullptr, nullptr, th.textMuted, 4);
  char rssiBuf[16];
  if (st.speedtest.rssiDbm < 0) {
    snprintf(rssiBuf, sizeof(rssiBuf), "%d dBm", (int)st.speedtest.rssiDbm);
  } else {
    snprintf(rssiBuf, sizeof(rssiBuf), "-- dBm");
  }
  _canvas.drawFittedText(rssiBuf, 170, 160, 130, 24, &FreeSansBold12pt7b, &FreeSans9pt7b, th.textPrimary, 4);

  // Due pillole azione in basso: RIPETI / < OPZIONI
  const bool selBack = (st.subCursor == 1);
  _canvas.drawCard(16, 196, 138, 36, 18.0f,
                   !selBack ? th.accent : th.card,
                   !selBack ? th.accent : th.cardBorder, th.shadow);
  _canvas.drawFittedText("RIPETI", 20, 196, 130, 36,
                         &FreeSansBold9pt7b, &FreeSans9pt7b,
                         !selBack ? th.bg : th.textPrimary, 4);

  _canvas.drawCard(166, 196, 138, 36, 18.0f,
                   selBack ? th.accent : th.card,
                   selBack ? th.accent : th.cardBorder, th.shadow);
  _canvas.drawFittedText("< MENU", 170, 196, 130, 36,
                         &FreeSansBold9pt7b, &FreeSans9pt7b,
                         selBack ? th.bg : th.textPrimary, 4);
}

// ==========================================
// SUB 6: WEBAPP / INFO + QR CODE
// ==========================================
void UiRenderer::drawSubWebInfo(const UiTheme& th, const UiState& st) {
  drawHeaderTitle(th, "< WEBAPP & INFO");

  // Card sinistra: Info rete (IP + mDNS)
  _canvas.drawCard(16, 40, 152, 150, 18.0f, th.card, th.cardBorder, th.shadow);

  const char* netStatus = st.apMode ? "AP SETUP" : (st.wifiConnected ? "WI-FI CONNESSO" : "WI-FI OFFLINE");
  const uint16_t stCol  = st.apMode ? th.infoColor : (st.wifiConnected ? th.okColor : th.accent);
  _canvas.fillCircleAA(30.0f, 58.0f, 4.5f, stCol);
  _canvas.drawLeftTextInBox(netStatus, 40, 48, 122, 20, nullptr, stCol);

  _canvas.drawLeftTextInBox("Indirizzo IP:", 26, 76, 134, 14, nullptr, th.textMuted);
  _canvas.drawLeftTextInBox(st.ipStr[0] ? st.ipStr : "0.0.0.0", 26, 92, 136, 22,
                            &FreeSansBold9pt7b, th.textPrimary);

  _canvas.drawLeftTextInBox(st.apMode ? "Rete Wi-Fi AP:" : "Hostname mDNS:", 26, 122, 134, 14, nullptr, th.textMuted);
  _canvas.drawLeftTextInBox(st.apMode ? "DeskClock-Setup" : "http://deskclock.local",
                            26, 138, 136, 20, nullptr, th.accent);

  _canvas.drawLeftTextInBox("OTA: /update", 26, 166, 134, 16, nullptr, th.textMuted);

  // Card destra: QR Code su sfondo bianco puro per scansione immediata
  _canvas.drawCard(176, 40, 128, 150, 18.0f, 0xFFFF, th.cardBorder, th.shadow);

  char urlBuf[40];
  if (st.apMode) {
    snprintf(urlBuf, sizeof(urlBuf), "http://192.168.4.1");
  } else if (st.wifiConnected && st.ipStr[0]) {
    snprintf(urlBuf, sizeof(urlBuf), "http://%s", st.ipStr);
  } else {
    snprintf(urlBuf, sizeof(urlBuf), "http://deskclock.local");
  }

  if (strcmp(urlBuf, _lastQrUrl) != 0) {
    if (_qr.encodeText(urlBuf)) {
      strncpy(_lastQrUrl, urlBuf, sizeof(_lastQrUrl) - 1);
      _lastQrUrl[sizeof(_lastQrUrl) - 1] = '\0';
    }
  }
  _canvas.drawQrCode(_qr, 182, 46, 116, 118, 0x0000, 0xFFFF);
  _canvas.drawFittedText("SCANSIONA QR", 180, 166, 120, 18, nullptr, nullptr, 0x18E3, 4);

  // Pillola indietro
  _canvas.drawCard(16, 198, 288, 34, 17.0f, th.accent, th.accent, th.shadow);
  _canvas.drawFittedText("< CLICK PER TORNARE AL MENU", 16, 198, 288, 34,
                         &FreeSansBold9pt7b, &FreeSans9pt7b, th.bg, 10);
}

// ==========================================
// RENDER COMPLETO & DELTA (ZERO FLICKER + BANNER SEMPRE IN PRIMO PIANO)
// ==========================================
void UiRenderer::renderFull(Adafruit_SPITFT& tft, const UiState& st) {
  const UiTheme& th = themeFor(st.darkMode);
  _canvas.fillScreen(th.bg);

  drawWifiBadge(th, st.wifiConnected, st.apMode);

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
      case SUB_WEBINFO:   drawSubWebInfo(th, st); break;
      default: break;
    }
  } else {
    drawPageDots(th, st.page);
    if (st.page == PAGE_CLOCK) {
      drawClockDate(th, st);
      drawClockCard(th, st);
      drawClockTempCard(th, st);
      drawClockHumCard(th, st);
    } else if (st.page == PAGE_POMODORO) {
      drawHeaderTitle(th, "POMODORO FOCUS");
      drawPomodoroCard(th, st);
      drawPomodoroPill(th, st);
    } else if (st.page == PAGE_CLIMATE) {
      drawHeaderTitle(th, "AMBIENTE STANZA");
      drawClimateTempCard(th, st);
      drawClimateHumCard(th, st);
      drawClimateComfortPill(th, st);
    } else {
      const uint8_t menuPage = st.menuCursor / 4;
      drawMenuHeader(th, menuPage);
      const uint8_t baseIdx = menuPage * 4;
      for (uint8_t i = 0; i < 4; i++) {
        const uint8_t idx = baseIdx + i;
        if (idx < MENU_ITEM_COUNT) {
          drawMenuTile(th, idx, idx == st.menuCursor, st);
        }
      }
    }
  }

  // Banner sveglia/timer disegnato SEMPRE per ultimo (primo piano garantito)
  if (st.alarmRinging || st.timerRinging) {
    drawAlertBanner(th, st);
  }

  _canvas.pushFull(tft);
}

void UiRenderer::renderDelta(Adafruit_SPITFT& tft, const UiState& prev, const UiState& curr) {
  // Cambio pagina, sottopagina, tema o stato sveglia/timer che suona -> full render pulito senza artefatti
  if (prev.page != curr.page || prev.subPage != curr.subPage ||
      prev.darkMode != curr.darkMode ||
      prev.alarmRinging != curr.alarmRinging ||
      prev.timerRinging != curr.timerRinging) {
    renderFull(tft, curr);
    return;
  }

  const UiTheme& th = themeFor(curr.darkMode);
  const bool alertActive = curr.alarmRinging || curr.timerRinging;

  if (prev.wifiConnected != curr.wifiConnected || prev.apMode != curr.apMode) {
    drawWifiBadge(th, curr.wifiConnected, curr.apMode);
    _canvas.pushRect(tft, WIFI_X - 2, WIFI_Y - 2, WIFI_W + 4, WIFI_H + 6);
  }

  // Sottopagine: ridisegno solo quando cambia effettivamente lo stato rilevante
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
                (prev.alarmEnabled != curr.alarmEnabled) ||
                (prev.alarmHour != curr.alarmHour) ||
                (prev.alarmMinute != curr.alarmMinute);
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
          _canvas.pushRect(tft, 14, 38, 292, 114);
        }
        return;
      case SUB_STOPWATCH:
        if (prev.subCursor != curr.subCursor ||
            prev.swRunning != curr.swRunning) {
          renderFull(tft, curr);
          return;
        }
        if ((prev.swElapsedMs / 100UL) != (curr.swElapsedMs / 100UL) ||
            prev.swLapCount != curr.swLapCount ||
            prev.swLapMs != curr.swLapMs) {
          drawSubStopwatchCardOnly(th, curr);
          _canvas.pushRect(tft, 14, 38, 292, 120);
        }
        return;
      case SUB_WEATHER:
        dirty = (prev.subCursor != curr.subCursor) ||
                (prev.weather.valid != curr.weather.valid) ||
                (prev.weather.loading != curr.weather.loading) ||
                (prev.weather.wmoCode != curr.weather.wmoCode) ||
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
          _canvas.pushRect(tft, 14, 38, 292, 150);
        }
        return;
      case SUB_SETTINGS:
        dirty = (prev.subCursor != curr.subCursor) ||
                (prev.subEditing != curr.subEditing) ||
                (prev.buzzerEnabled != curr.buzzerEnabled) ||
                (prev.buzzerTone != curr.buzzerTone) ||
                (prev.screenTimeout != curr.screenTimeout) ||
                (prev.autoBrightness != curr.autoBrightness) ||
                (prev.tftRotation != curr.tftRotation);
        break;
      case SUB_WEBINFO:
        dirty = (strcmp(prev.ipStr, curr.ipStr) != 0) ||
                (prev.wifiConnected != curr.wifiConnected) ||
                (prev.apMode != curr.apMode);
        break;
      case SUB_SPEEDTEST:
        dirty = (prev.subCursor != curr.subCursor) ||
                (prev.speedtest.phase != curr.speedtest.phase) ||
                (prev.speedtest.progressPct != curr.speedtest.progressPct) ||
                (prev.speedtest.pingMs != curr.speedtest.pingMs) ||
                (fabsf(prev.speedtest.downloadMbps - curr.speedtest.downloadMbps) >= 0.05f);
        break;
      default:
        break;
    }
    if (dirty) {
      renderFull(tft, curr);
    }
    return;
  }

  // 4 Schermate principali: delta parziali per card (banner sempre protetto in primo piano)
  if (curr.page == PAGE_CLOCK) {
    const bool dateChanged = (prev.hasValidTime != curr.hasValidTime) ||
                             (prev.wday != curr.wday) ||
                             (prev.mday != curr.mday) ||
                             (prev.mon != curr.mon) ||
                             (prev.alarmEnabled != curr.alarmEnabled) ||
                             (prev.alarmHour != curr.alarmHour) ||
                             (prev.alarmMinute != curr.alarmMinute);
    if (dateChanged) {
      drawClockDate(th, curr);
      _canvas.pushRect(tft, HDR_TITLE_X, HDR_TITLE_Y, HDR_TITLE_W, HDR_TITLE_H);
    }

    if (prev.hour != curr.hour || prev.minute != curr.minute || prev.second != curr.second) {
      drawClockCard(th, curr);
      _canvas.pushRect(tft, CLK_CARD_X, CLK_CARD_Y, CLK_CARD_W, CLK_CARD_H);
    }

    // Se il banner sveglia/timer è attivo, ridisegna il banner sopra prima del pushRect
    // così il box TEMP/UMIDITA (y=154..216) non taglia mai il banner (y=192..234)
    if (prev.sensorValid != curr.sensorValid || fabsf(prev.tempC - curr.tempC) >= 0.05f) {
      drawClockTempCard(th, curr);
      if (alertActive) {
        drawAlertBanner(th, curr);
      }
      _canvas.pushRect(tft, CLK_TEMP_X, CLK_SUB_Y, CLK_SUB_W, CLK_SUB_H);
    }

    if (prev.sensorValid != curr.sensorValid || (int)roundf(prev.humPct) != (int)roundf(curr.humPct)) {
      drawClockHumCard(th, curr);
      if (alertActive) {
        drawAlertBanner(th, curr);
      }
      _canvas.pushRect(tft, CLK_HUM_X, CLK_SUB_Y, CLK_SUB_W, CLK_SUB_H);
    }
  } else if (curr.page == PAGE_POMODORO) {
    if (prev.pomoSecondsLeft != curr.pomoSecondsLeft ||
        prev.pomoMinutes != curr.pomoMinutes ||
        prev.pomoRunning != curr.pomoRunning ||
        prev.pomoEditMode != curr.pomoEditMode) {
      drawPomodoroCard(th, curr);
      _canvas.pushRect(tft, POMO_CARD_X, POMO_CARD_Y, POMO_CARD_W, POMO_CARD_H);
    }
    if (prev.pomoRunning != curr.pomoRunning || prev.pomoEditMode != curr.pomoEditMode) {
      drawPomodoroPill(th, curr);
      if (alertActive) {
        drawAlertBanner(th, curr);
      }
      _canvas.pushRect(tft, POMO_PILL_X, POMO_PILL_Y, POMO_PILL_W, POMO_PILL_H);
    }
  } else if (curr.page == PAGE_CLIMATE) {
    if (prev.sensorValid != curr.sensorValid || fabsf(prev.tempC - curr.tempC) >= 0.05f) {
      drawClimateTempCard(th, curr);
      _canvas.pushRect(tft, CLM_TEMP_X, CLM_CARD_Y, CLM_CARD_W, CLM_CARD_H);
    }
    if (prev.sensorValid != curr.sensorValid || (int)roundf(prev.humPct) != (int)roundf(curr.humPct)) {
      drawClimateHumCard(th, curr);
      _canvas.pushRect(tft, CLM_HUM_X, CLM_CARD_Y, CLM_CARD_W, CLM_CARD_H);
      drawClimateComfortPill(th, curr);
      if (alertActive) {
        drawAlertBanner(th, curr);
      }
      _canvas.pushRect(tft, CLM_PILL_X, CLM_PILL_Y, CLM_PILL_W, CLM_PILL_H);
    }
  } else if (curr.page == PAGE_MENU) {
    if (prev.menuCursor != curr.menuCursor) {
      const uint8_t oldPage = prev.menuCursor / 4;
      const uint8_t newPage = curr.menuCursor / 4;
      if (oldPage != newPage) {
        drawMenuHeader(th, newPage);
        _canvas.pushRect(tft, HDR_TITLE_X, HDR_TITLE_Y, HDR_TITLE_W, HDR_TITLE_H);
        _canvas.fillRect(MENU_X0 - 2, MENU_Y0 - 2, 292, 176, th.bg);
        const uint8_t baseIdx = newPage * 4;
        for (uint8_t i = 0; i < 4; i++) {
          const uint8_t idx = baseIdx + i;
          if (idx < MENU_ITEM_COUNT) {
            drawMenuTile(th, idx, idx == curr.menuCursor, curr);
          }
        }
        if (alertActive) {
          drawAlertBanner(th, curr);
        }
        _canvas.pushRect(tft, MENU_X0 - 2, MENU_Y0 - 2, 292, 176);
      } else {
        const uint8_t oldIdx = prev.menuCursor;
        const uint8_t newIdx = curr.menuCursor;
        drawMenuTile(th, oldIdx, false, curr);
        drawMenuTile(th, newIdx, true, curr);
        if (alertActive) {
          drawAlertBanner(th, curr);
        }

        auto pushTile = [&](uint8_t idx) {
          const uint8_t loc = idx % 4;
          const int16_t x = MENU_X0 + (int16_t)(loc % 2) * (MENU_TILE_W + MENU_GAP_X);
          const int16_t y = MENU_Y0 + (int16_t)(loc / 2) * (MENU_TILE_H + MENU_GAP_Y);
          _canvas.pushRect(tft, x - 2, y - 2, MENU_TILE_W + 4, MENU_TILE_H + 6);
        };
        pushTile(oldIdx);
        pushTile(newIdx);
      }
    } else if (curr.menuCursor < 4 &&
               ((prev.timerSecLeft != curr.timerSecLeft) ||
                ((prev.swElapsedMs / 1000UL) != (curr.swElapsedMs / 1000UL)))) {
      // Aggiorna in tempo reale i badge di Timer / Cronometro su Pag 1/3 del menu
      if (prev.timerSecLeft != curr.timerSecLeft) {
        drawMenuTile(th, 2, curr.menuCursor == 2, curr);
        if (alertActive) drawAlertBanner(th, curr);
        _canvas.pushRect(tft, MENU_X0 - 2, MENU_Y0 + MENU_TILE_H + MENU_GAP_Y - 2,
                         MENU_TILE_W + 4, MENU_TILE_H + 6);
      }
      if ((prev.swElapsedMs / 1000UL) != (curr.swElapsedMs / 1000UL)) {
        drawMenuTile(th, 3, curr.menuCursor == 3, curr);
        if (alertActive) drawAlertBanner(th, curr);
        _canvas.pushRect(tft, MENU_X0 + MENU_TILE_W + MENU_GAP_X - 2,
                         MENU_Y0 + MENU_TILE_H + MENU_GAP_Y - 2,
                         MENU_TILE_W + 4, MENU_TILE_H + 6);
      }
    }
  }
}
