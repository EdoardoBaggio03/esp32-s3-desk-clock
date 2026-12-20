#ifndef UI_THEME_H
#define UI_THEME_H

#include <stdint.h>
#include "config_manager.h"
#include "speedtest_service.h"
#include "weather_service.h"

enum Page : uint8_t {
  PAGE_CLOCK = 0,
  PAGE_POMODORO = 1,
  PAGE_CLIMATE = 2,
  PAGE_MENU = 3,
  PAGE_COUNT = 4
};

// Mappatura 1:1 con le 9 voci del Menu 2x2 su 3 pagine (menuCursor + 1)
enum SubPage : uint8_t {
  SUB_NONE      = 0,
  SUB_LED       = 1,  // Menu 0 (Pag 1/3) - Luci LED (13 WS2812B)
  SUB_ALARM     = 2,  // Menu 1 (Pag 1/3) - Sveglia Alba
  SUB_TIMER     = 3,  // Menu 2 (Pag 1/3) - Timer Conto alla Rovescia
  SUB_STOPWATCH = 4,  // Menu 3 (Pag 1/3) - Cronometro
  SUB_WEATHER   = 5,  // Menu 4 (Pag 2/3) - Meteo Open-Meteo
  SUB_BREATH    = 6,  // Menu 5 (Pag 2/3) - Box Breathing 4-4-4-4
  SUB_SPEEDTEST = 7,  // Menu 6 (Pag 2/3) - Speedtest Rete
  SUB_SETTINGS  = 8,  // Menu 7 (Pag 2/3) - Opzioni & Impostazioni
  SUB_WEBINFO   = 9   // Menu 8 (Pag 3/3) - WebApp & QR
};

static constexpr uint8_t MENU_ITEM_COUNT = 9;

struct UiTheme {
  uint16_t bg;
  uint16_t card;
  uint16_t cardSubtle;
  uint16_t cardBorder;
  uint16_t shadow;
  uint16_t textPrimary;
  uint16_t textMuted;
  uint16_t accent;
  uint16_t accentSoft;
  uint16_t okColor;
  uint16_t warnColor;
  uint16_t infoColor;
};

// Palette RGB565 — Braun / Dieter Rams Minimalist (Chiaro)
static const UiTheme UI_THEME_LIGHT = {
  0xF77D, // bg:          #F4F1EA Crema caldo
  0xFFFF, // card:        #FFFFFF Bianco puro elevato
  0xEF3B, // cardSubtle:  #EAE4DA Track / pillola tenue
  0xDF19, // cardBorder:  #DDD8CE Bordo hairline morbido
  0xE71A, // shadow:      #E4DFD4 Ombra soffusa
  0x18E3, // textPrimary: #1C1C1E Antracite profondo
  0x7BCE, // textMuted:   #7A7872 Grigio caldo
  0xE303, // accent:      #E6601A Arancione Braun
  0xF73B, // accentSoft:  #FBE5D8 Arancione pastello
  0x2CEB, // okColor:     #2E9E5B Verde salvia
  0xDBAC, // warnColor:   #D97706 Ambra
  0x347C  // infoColor:   #348EE0 Blu pulito (meteo/relax)
};

// Palette RGB565 — Matte Obsidian (Scuro)
static const UiTheme UI_THEME_DARK = {
  0x0882, // bg:          #0F1114 Nero opaco profondo
  0x18E4, // card:        #1B1E24 Card ardesia elevata
  0x2146, // cardSubtle:  #262A32 Track / pillola scura
  0x2987, // cardBorder:  #2E333D Bordo sottile
  0x0841, // shadow:      #090A0C Ombra scura
  0xF7BE, // textPrimary: #F5F4F0 Bianco caldo
  0x8C93, // textMuted:   #8E929B Grigio neutro
  0xFC63, // accent:      #FF8C1A Ambra caldo
  0x3923, // accentSoft:  #3A2618 Ambra scuro tenue
  0x3E6F, // okColor:     #3FD078 Verde menta morbido
  0xF4E1, // warnColor:   #F59E0B Ambra acceso
  0x557F  // infoColor:   #55AEFF Azzurro morbido
};

struct UiState {
  // Navigazione
  Page page;
  SubPage subPage;
  uint8_t menuCursor;     // 0..8 nel Menu 2x2 su 3 pagine
  uint8_t subCursor;      // cursore interno alla pagina secondaria
  bool subEditing;        // true quando la rotazione modifica il valore del campo attivo

  // Rete
  bool wifiConnected;
  bool apMode;
  char ipStr[20];

  // Ora
  bool hasValidTime;
  uint8_t hour;
  uint8_t minute;
  uint8_t second;
  uint8_t wday;
  uint8_t mday;
  uint8_t mon;

  // Sensori locali (DHT22)
  float tempC;
  float humPct;
  bool sensorValid;

  // Pomodoro
  int pomoMinutes;
  int pomoSecondsLeft;
  bool pomoRunning;
  bool pomoEditMode;

  // Timer conto alla rovescia (attivo anche in background)
  uint8_t timerSetMin;    // 0..99
  uint8_t timerSetSec;    // 0..59
  uint32_t timerTotalSec; // durata iniziale per barra progresso
  uint32_t timerSecLeft;  // secondi rimanenti
  bool timerRunning;
  bool timerRinging;

  // Cronometro (attivo anche in background)
  bool swRunning;
  uint32_t swElapsedMs;
  uint32_t swLapMs;
  uint8_t swLapCount;

  // Sveglia & Routine serale
  bool alarmRinging;
  bool nightActive;
  bool windDownActive;

  // Box Breathing (4-4-4-4)
  bool breathRunning;
  uint8_t breathPhase;    // 0=INSPIRA, 1=TRATTIENI, 2=ESPIRA, 3=TRATTIENI
  uint8_t breathSecLeft;  // 4..1
  uint8_t breathStep;     // 0..100 fattore espansione cerchio

  // Meteo Open-Meteo & Speedtest
  WeatherData weather;
  SpeedtestData speedtest;

  // Configurazione salvata (specchio per UI)
  bool darkMode;
  bool buzzerEnabled;
  uint8_t buzzerTone;
  uint8_t screenTimeout;
  bool autoBrightness;
  uint8_t tftRotation;
  uint8_t ledPreset;
  uint8_t ledBrightness;
  uint8_t ledCustomR;
  uint8_t ledCustomG;
  uint8_t ledCustomB;
  bool alarmEnabled;
  uint8_t alarmHour;
  uint8_t alarmMinute;
  char weatherCity[24];
};

#endif // UI_THEME_H
