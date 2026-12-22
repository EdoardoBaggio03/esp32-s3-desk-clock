#ifndef UI_THEME_H
#define UI_THEME_H

#include <stdint.h>
#include "calendar_service.h"
#include "config_manager.h"
#include "ota_service.h"
#include "speedtest_service.h"
#include "weather_service.h"

enum Page : uint8_t {
  PAGE_CLOCK = 0,
  PAGE_POMODORO = 1,
  PAGE_CLIMATE = 2,
  PAGE_MENU = 3,
  PAGE_COUNT = 4
};

// Mappatura 1:1 con le 11 voci del Menu 2x2 su 3 pagine (menuCursor + 1)
enum SubPage : uint8_t {
  SUB_NONE      = 0,
  SUB_LED       = 1,  // Menu 0  (Pag 1/3) - Luci LED (13 WS2812B)
  SUB_ALARM     = 2,  // Menu 1  (Pag 1/3) - Sveglia Alba
  SUB_TIMER     = 3,  // Menu 2  (Pag 1/3) - Timer Conto alla Rovescia
  SUB_STOPWATCH = 4,  // Menu 3  (Pag 1/3) - Cronometro
  SUB_WEATHER   = 5,  // Menu 4  (Pag 2/3) - Meteo Open-Meteo (Oggi + 4 Giorni)
  SUB_BREATH    = 6,  // Menu 5  (Pag 2/3) - Box Breathing 4-4-4-4
  SUB_SPEEDTEST = 7,  // Menu 6  (Pag 2/3) - Speedtest Rete
  SUB_SETTINGS  = 8,  // Menu 7  (Pag 2/3) - Opzioni & Impostazioni
  SUB_CALENDAR      = 9,  // Menu 8  (Pag 3/3) - Agenda Google Calendar (Sveglia Mimo)
  SUB_PAIRING       = 10, // Menu 9  (Pag 3/3) - Collega Calendario (QR Sveglia Mimo)
  SUB_WEBINFO       = 11, // Menu 10 (Pag 3/3) - WebApp & QR
  SUB_FACTORY_RESET = 12, // Accesso da Opzioni -> Reset fabbrica (conferma hold 2.5s)
  SUB_OTA           = 13  // Accesso da Opzioni -> Aggiornamenti OTA Remoto
};

static constexpr uint8_t MENU_ITEM_COUNT = 11;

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

// Palette RGB565 — Soft Architectural Light (Braun Moderno)
// Superfici bianche morbide su fondo pietra calda, contorno ultra-discreto, accento Signal Orange
static const UiTheme UI_THEME_LIGHT = {
  0xF79D, // bg:          #F0F0EB Pietra chiara morbida
  0xFFFF, // card:        #FFFFFF Superficie bianca pura
  0xE73B, // cardSubtle:  #E5E5DF Pillola / traccia incassata morbida
  0xDF1A, // cardBorder:  #DCDCD5 Contorno sottilissimo (niente gabbia scura)
  0xE73B, // shadow:      #E5E5DF
  0x1082, // textPrimary: #111214 Nero inchiostro (>16:1 contrasto)
  0x6B4E, // textMuted:   #686A70 Grigio neutro morbido (>4.7:1 contrasto)
  0xE240, // accent:      #E84A00 Braun Signal Orange
  0xFEDC, // accentSoft:  #FCECE3 Tinta attiva pastello
  0x1C89, // okColor:     #1E924A Verde stato
  0xD3E0, // warnColor:   #D67E00 Ambra avviso
  0x2419  // infoColor:   #2482CC Blu meteo
};

// Palette RGB565 — Soft Matte Obsidian (Futuristico Morbido)
// Superfici antracite vellutate ben staccate dal fondo #08090B, bordo appena percettibile
static const UiTheme UI_THEME_DARK = {
  0x0841, // bg:          #08090B Nero ossidiana profondo
  0x10C3, // card:        #14171D Antracite morbido sopraelevato
  0x1905, // cardSubtle:  #1E222B Pillola / traccia secondaria
  0x2125, // cardBorder:  #20242D Contorno discreto anti-wireframe
  0x0841, // shadow:      #08090B
  0xF7BE, // textPrimary: #F4F5F7 Bianco morbido ad alta leggibilità (>15:1 contrasto)
  0x7C11, // textMuted:   #7D828D Grigio neutro
  0xFAA0, // accent:      #FF5500 Signal Orange
  0x28C1, // accentSoft:  #29170E Superficie attiva calda
  0x2E8D, // okColor:     #2AD068 Verde telemetria
  0xFD64, // warnColor:   #FFB020 Ambra
  0x4D3F  // infoColor:   #4DA6FF Ciano meteo
};

struct UiState {
  // Navigazione
  Page page;
  SubPage subPage;
  uint8_t menuCursor;     // 0..10 nel Menu 2x2 su 3 pagine (11 app)
  uint8_t subCursor;      // cursore interno alla pagina secondaria
  bool subEditing;        // true quando la rotazione modifica il valore del campo attivo
  uint8_t weatherView;    // 0 = OGGI (Mattina/Pom/Sera), 1 = PROSSIMI 4 GIORNI

  // Feedback visivo Touch superiore (GPIO 4), hold Factory Reset (GPIO 17) e animazione Flip
  bool touchAnimActive;
  uint8_t touchAnimPct;   // 0..100 avanzamento barra luminosa non bloccante
  uint8_t resetHoldPct;   // 0..100 avanzamento barra hold 2.5s in SUB_FACTORY_RESET
  uint8_t otaHoldPct;     // 0..100 avanzamento barra hold 2.0s in SUB_OTA
  bool flipAnimActive;
  uint8_t flipAnimMask;   // bit 0 = HH, bit 1 = MM
  uint8_t flipAnimPct;    // 0..100 avanzamento animazione flip non bloccante
  uint8_t flipPrevHour;
  uint8_t flipPrevMin;

  // Rete
  bool wifiConnected;
  bool apMode;
  char ipStr[20];

  // Ora
  bool hasValidTime;
  uint32_t currentEpoch;
  uint8_t hour;
  uint8_t minute;
  uint8_t second;
  uint8_t wday;
  uint8_t mday;
  uint8_t mon;

  // Sensori locali interni (DHT22 - IN)
  float tempC;
  float humPct;
  bool sensorValid;

  // Pomodoro (a cicli automatici)
  int pomoMinutes;
  int pomoSecondsLeft;
  int pomoPhaseTotalSec;
  uint8_t pomoPhase;      // PomoPhase (0=FOCUS, 1=SHORT_BREAK, 2=LONG_BREAK)
  uint8_t pomoCycleIdx;   // 1..pomoLongEvery
  bool pomoCycles;
  uint8_t pomoShortBreak;
  uint8_t pomoLongBreak;
  uint8_t pomoLongEvery;
  bool pomoRunning;
  bool pomoEditMode;

  // Timer conto alla rovescia (background)
  uint8_t timerSetMin;    // 0..99
  uint8_t timerSetSec;    // 0..59
  uint32_t timerTotalSec;
  uint32_t timerSecLeft;
  bool timerRunning;
  bool timerRinging;

  // Cronometro (background)
  bool swRunning;
  uint32_t swElapsedMs;
  uint32_t swLapMs;
  uint8_t swLapCount;

  // Sveglia Pro, Snooze & Routine serale
  bool alarmRinging;
  bool snoozeActive;
  uint8_t snoozeHour;
  uint8_t snoozeMinute;
  bool hasNextAlarm;
  uint8_t nextAlarmHour;
  uint8_t nextAlarmMinute;
  uint8_t alarmViewSlot;  // 0..ALARM_SLOT_COUNT-1 in SUB_ALARM
  bool nightActive;
  bool windDownActive;

  // Box Breathing (4-4-4-4)
  bool breathRunning;
  uint8_t breathPhase;    // 0=INSPIRA, 1=TRATTIENI, 2=ESPIRA, 3=TRATTIENI
  uint8_t breathSecLeft;  // 4..1
  uint8_t breathStep;     // 0..100

  // Meteo Open-Meteo (OUT), Speedtest, Google Calendar & OTA Remoto
  WeatherData weather;
  SpeedtestData speedtest;
  CalendarData calendar;
  OtaData ota;
  bool otaUpdateAvailable;
  char otaLatestVersion[16];

  // Configurazione salvata (specchio per UI)
  bool darkMode;
  uint8_t watchface;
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
  AlarmSlot alarms[ALARM_SLOT_COUNT];
  uint8_t alarmSnoozeMin;
  uint8_t alarmSunriseMin;
  bool calReminder10m;
  char weatherCity[24];
};

#endif // UI_THEME_H
