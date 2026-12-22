#ifndef CONFIG_MANAGER_H
#define CONFIG_MANAGER_H

#include <Arduino.h>
#include <stdint.h>

// Versione firmware SemVer (confrontata con /api/device/update dal servizio OTA remoto)
#define FW_VERSION "1.1.0"

// Confronto SemVer sicuro: >0 se a>b, 0 se uguali, <0 se a<b
int compareSemVer(const char* a, const char* b);

// Limite sicuro luminosità LED WS2812B (13 LED) per evitare cali di tensione sui 5V / brownout
static constexpr uint8_t LED_MAX_SAFE_BRIGHTNESS = 180;

enum LedPreset : uint8_t {
  LED_PRESET_WARM_BRAUN   = 0,
  LED_PRESET_FOCUS_ORANGE = 1,
  LED_PRESET_RELAX_BLUE   = 2,
  LED_PRESET_RAINBOW      = 3,
  LED_PRESET_CUSTOM_WEB   = 4,
  LED_PRESET_OFF          = 5,
  LED_PRESET_BREATHING    = 6,
  LED_PRESET_COMET        = 7,
  LED_PRESET_FIRE         = 8,
  LED_PRESET_AURORA       = 9,
  LED_PRESET_SUNSET       = 10,
  LED_PRESET_TWINKLE      = 11,
  LED_PRESET_COLOR_WIPE   = 12,
  LED_PRESET_COUNT        = 13
};

enum ScreenTimeout : uint8_t {
  SCR_TO_30S   = 0,
  SCR_TO_1M    = 1,  // Default: 1 minuto
  SCR_TO_2M    = 2,
  SCR_TO_5M    = 3,
  SCR_TO_10M   = 4,
  SCR_TO_NEVER = 5,
  SCR_TO_COUNT = 6
};

enum Watchface : uint8_t {
  WF_BRAUN  = 0,  // Default: stile Braun attuale
  WF_FLIP   = 1,  // Flip Clock retrò a palette
  WF_ANALOG = 2,  // Analogico minimal stile Braun
  WF_COUNT  = 3
};

enum BuzzerTone : uint8_t {
  BUZZ_TONE_CLASSIC = 0,  // Beep singolo cadenzato
  BUZZ_TONE_DOUBLE  = 1,  // Doppio beep rapido con pausa
  BUZZ_TONE_DIGITAL = 2,  // 4 bip veloci stile Casio
  BUZZ_TONE_RISING  = 3,  // Frequenza crescente progressiva
  BUZZ_TONE_MELODY  = 4,  // Arpeggio morbido
  BUZZ_TONE_SIREN   = 5,  // Oscillazione continua
  BUZZ_TONE_COUNT   = 6
};

// Numero massimo di reti Wi-Fi memorizzabili in NVS
static constexpr uint8_t WIFI_MAX_NETWORKS = 4;

// Numero di slot Sveglia Pro memorizzabili in NVS
static constexpr uint8_t ALARM_SLOT_COUNT = 3;

// Convenzione daysMask allineata a tm_wday: bit 0=Dom, 1=Lun, ..., 6=Sab
static constexpr uint8_t ALARM_DAYS_ONCE    = 0x00; // Una tantum (auto-OFF dopo lo scatto)
static constexpr uint8_t ALARM_DAYS_WEEKDAY = 0x3E; // Lun-Ven (bit 1..5)
static constexpr uint8_t ALARM_DAYS_WEEKEND = 0x41; // Sab-Dom (bit 6, 0)
static constexpr uint8_t ALARM_DAYS_ALL     = 0x7F; // Tutti i giorni

struct AlarmSlot {
  bool enabled;
  uint8_t hour;      // 0..23
  uint8_t minute;    // 0..59
  uint8_t daysMask;  // bit 0=Dom..bit 6=Sab; 0x00=una tantum
};

struct NextAlarmInfo {
  bool found;
  uint8_t slotIdx;
  uint8_t hour;
  uint8_t minute;
  uint32_t secondsUntil; // 0..604800, oppure 0xFFFFFFFFUL se ora NTP non valida
};

enum PomoPhase : uint8_t {
  POMO_FOCUS       = 0,
  POMO_SHORT_BREAK = 1,
  POMO_LONG_BREAK  = 2
};

struct WifiNetworkEntry {
  char ssid[33];
  char pass[65];
};

struct AppConfig {
  // Wi-Fi (wifiSsid/wifiPass restano sincronizzati con la rete attiva per retrocompatibilità)
  char wifiSsid[33];
  char wifiPass[65];
  WifiNetworkEntry wifiNets[WIFI_MAX_NETWORKS];
  uint8_t wifiNetCount;     // 0..WIFI_MAX_NETWORKS
  uint8_t wifiActiveIdx;    // indice preferito in wifiNets[]

  // Sistema & Display
  bool darkMode;
  uint8_t watchface;        // Watchface (0=Braun, 1=Flip, 2=Analog)
  bool buzzerEnabled;
  uint8_t buzzerTone;       // BuzzerTone (0..BUZZ_TONE_COUNT-1)
  uint8_t screenTimeout;    // ScreenTimeout (0..SCR_TO_COUNT-1)
  bool autoBrightness;
  uint8_t manualBrightness; // 20..255
  uint8_t tftRotation;      // 1 o 3

  // LED WS2812B (13 LED)
  uint8_t ledPreset;        // LedPreset
  uint8_t ledBrightness;    // 5..LED_MAX_SAFE_BRIGHTNESS
  uint8_t ledCustomR;
  uint8_t ledCustomG;
  uint8_t ledCustomB;

  // Modalità Notte & Wind-Down (tramonto 30 min prima)
  bool nightModeEnabled;
  uint8_t nightStartHour;   // 0..23 (default 23)
  uint8_t nightEndHour;     // 0..23 (default 7)
  bool windDownEnabled;     // sfuma LED verso ambra/rosso 30 min prima della notte

  // Pomodoro a cicli automatici
  uint8_t pomoMinutes;      // 5..60 (default 25)
  bool    pomoCycles;       // true = cicli automatici Focus/Pausa (default true)
  uint8_t pomoShortBreak;   // 1..15 min (default 5)
  uint8_t pomoLongBreak;    // 5..45 min (default 15)
  uint8_t pomoLongEvery;    // 2..8 sessioni Focus prima della pausa lunga (default 4)

  // Sveglia Pro (3 slot, giorni, Snooze, alba anticipata)
  AlarmSlot alarms[ALARM_SLOT_COUNT];
  uint8_t alarmSnoozeMin;   // 0=OFF, 5, 9, 10, 15 (default 9)
  uint8_t alarmSunriseMin;  // 0, 5, 10, 15 min prima del buzzer (default 10)

  // Meteo Open-Meteo
  float weatherLat;
  float weatherLon;
  char weatherCity[24];

  // Webhook IoT (opzionale, disattivo se vuoto)
  char webhookUrl[129];
  bool whPomoStart;
  bool whPomoEnd;
  bool whAlarmStart;

  // Google Calendar ("Sveglia Mimo")
  bool calReminder10m;      // Promemoria discreto LED + micro-tick 10 min prima dell'evento
  bool calUnpairPending;    // True se Factory Reset eseguito offline: scollega Calendar al prox Wi-Fi
};

class ConfigManager {
public:
  void setDefaults(AppConfig& cfg);
  void load(AppConfig& cfg);
  bool save(const AppConfig& cfg);

  // Cancella integralmente il namespace NVS ("deskclock_v1"), imposta 0 reti Wi-Fi per AP Setup
  // e salva opzionalmente solo calUnpairPending=true se il reset avviene offline
  bool factoryResetNvs(bool setCalUnpairPending);
  bool setCalUnpairPending(bool pending);

  static bool isInNightWindow(const AppConfig& cfg, uint8_t currentHour);

  // Restituisce il timeout schermo in millisecondi (0 = Mai)
  static unsigned long screenTimeoutMs(uint8_t mode);

  // True se il preset LED richiede animazione continua (~45 FPS)
  static bool isAnimatedLedPreset(uint8_t preset);

  // Restituisce 0.0 se fuori dal Wind-Down, oppure 0.0..1.0 nei 30 min prima di nightStartHour
  static float calcWindDownProgress(const AppConfig& cfg, bool hasValidTime,
                                    uint8_t hour, uint8_t minute, uint8_t second);

  // Helper Sveglia Pro: sanitizzazione Snooze/Alba, preset giorni e calcolo prossima sveglia
  static uint8_t sanitizeSnoozeMin(int val);
  static uint8_t sanitizeSunriseMin(int val);
  static uint8_t stepSnoozeMin(uint8_t current, int dir);
  static uint8_t stepSunriseMin(uint8_t current, int dir);
  static uint8_t stepAlarmDaysPreset(uint8_t currentMask, int dir);
  static const char* alarmDaysLabel(uint8_t mask);
  static NextAlarmInfo findNextAlarm(const AppConfig& cfg, bool hasValidTime,
                                     uint8_t curWday, uint8_t curHour,
                                     uint8_t curMin, uint8_t curSec);

  // Gestione multi-rete Wi-Fi (max 4 reti in NVS, retrocompatibile)
  static bool isValidWifiSsid(const char* ssid);
  static bool isValidWifiPass(const char* pass);
  static void syncActiveWifiFields(AppConfig& cfg);
  static int  findWifiNetwork(const AppConfig& cfg, const char* ssid);
  static bool upsertWifiNetwork(AppConfig& cfg, const char* ssid, const char* pass,
                                bool keepExistingPassIfEmpty = false);
  static bool selectWifiNetwork(AppConfig& cfg, const char* ssid);
  static bool deleteWifiNetwork(AppConfig& cfg, const char* ssid);

  // Serializza tutte le impostazioni in JSON per Backup (esclude wifiPass per sicurezza)
  static size_t exportBackupJson(const AppConfig& cfg, char* outBuf, size_t outCap);

  // Ripristina impostazioni da JSON di Backup, validando i range (preserva Wi-Fi se non presente)
  static bool importBackupJson(const char* jsonStr, AppConfig& cfg,
                               bool& outWifiChanged, bool& outWeatherChanged, bool& outRotChanged);
};

#endif // CONFIG_MANAGER_H
