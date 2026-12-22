#ifndef CALENDAR_SERVICE_H
#define CALENDAR_SERVICE_H

#include <Arduino.h>
#include <stdint.h>

#if defined(__has_include)
#if __has_include("cloud_secrets.h")
#include "cloud_secrets.h"
#define CALENDAR_HAS_SECRETS_HEADER 1
#endif
#endif

#ifndef CALENDAR_HAS_SECRETS_HEADER
#define CALENDAR_HAS_SECRETS_HEADER 0
#endif

#ifndef CALENDAR_BRIDGE_URL
#define CALENDAR_BRIDGE_URL ""
#endif

#ifndef CALENDAR_DEVICE_ID
#define CALENDAR_DEVICE_ID ""
#endif

#ifndef CALENDAR_DEVICE_SECRET
#define CALENDAR_DEVICE_SECRET ""
#endif

#ifndef CALENDAR_TLS_INSECURE
#define CALENDAR_TLS_INSECURE 1
#endif

static constexpr bool calendarStrEqConst(const char* a, const char* b) {
  while (*a && *b) {
    if (*a != *b) return false;
    ++a;
    ++b;
  }
  return (*a == '\0' && *b == '\0');
}

static constexpr bool calendarSecretsValidConst() {
  return (CALENDAR_HAS_SECRETS_HEADER == 1) &&
         (CALENDAR_BRIDGE_URL[0] != '\0') &&
         (CALENDAR_DEVICE_ID[0] != '\0') &&
         (CALENDAR_DEVICE_SECRET[0] != '\0') &&
         !calendarStrEqConst(CALENDAR_DEVICE_SECRET, "INSERISCI_QUI_IL_TUO_DEVICE_SECRET");
}

#define CALENDAR_CLOUD_ENABLED (calendarSecretsValidConst() ? 1 : 0)

static constexpr uint8_t CAL_MAX_EVENTS = 6;

struct CalendarEvent {
  char title[40];
  char loc[28];
  char date[11];       // "YYYY-MM-DD"
  bool allDay;
  uint32_t startEpoch; // Epoch UTC (0 se allDay == true)
  uint32_t endEpoch;   // Epoch UTC (0 se allDay == true)
};

struct CalendarPairState {
  bool active;
  bool loading;
  bool expired;             // true SOLO quando un QR generato ha esaurito ttlSec
  bool startedWhilePaired;  // true se il QR è stato richiesto con account già collegato
  char code[12];
  char displayCode[16];
  char url[112];            // >= 96 byte (URL Worker ~63 byte)
  uint16_t ttlSec;
  uint16_t remainSec;
  unsigned long startedAtMs;
  char error[24];
};

struct CalendarData {
  bool configured;
  bool paired;
  bool unpairPending;  // True se scollegamento remoto pendente da Factory Reset offline
  bool loading;
  bool hasSynced;
  bool justPaired;     // Passaggio live paired: false -> true
  uint8_t eventCount;  // 0..CAL_MAX_EVENTS (grezzi dal Worker)
  CalendarEvent events[CAL_MAX_EVENTS];
  uint32_t serverTime;
  uint8_t lastSyncHour;
  uint8_t lastSyncMin;
  bool hasSyncTime;
  char lastError[24];
  CalendarPairState pair;
};

class CalendarService {
public:
  CalendarService();

  void begin(bool initialUnpairPending = false);
  void setUnpairPending(bool pending);
  bool consumeUnpairPendingCleared();
  void requestRefresh();
  void requestPairStart();
  void clearJustPaired();

  // Scollega immediatamente Google Calendar su Worker (task TLS 12 KB dedicato, timeout ~5-6 s).
  // Da chiamare solo fuori dagli handler HTTP (es. durante performFactoryReset).
  bool disconnectNow(uint32_t timeoutMs = 6000UL);

  // Chiamata non bloccante nel loop(): gestisce scheduler, backoff, TTL pairing e lancio task TLS
  void update(unsigned long now, bool wifiConnected, bool apMode,
              bool hasValidTime, bool networkBusy, bool pairingScreenOpen);

  CalendarData getData() const;
  bool isBusy() const;

  static bool isConfigured();
  static const char* deviceId();

  // Filtra in tempo reale gli eventi terminati (endEpoch <= nowEpoch o date passata)
  static bool isEventVisible(const CalendarEvent& ev, uint32_t nowEpoch);
  static uint8_t getVisibleEvents(const CalendarData& data, uint32_t nowEpoch,
                                  CalendarEvent* outEvents, uint8_t maxOut);

private:
  enum TaskReq : uint8_t {
    REQ_NONE = 0,
    REQ_FETCH_CALENDAR = 1,
    REQ_START_PAIR = 2,
    REQ_DISCONNECT = 3
  };

  static constexpr uint32_t POLL_NORMAL_MS    = 5UL * 60UL * 1000UL; // 5 min
  static constexpr uint32_t POLL_FAST_PAIR_MS = 5000UL;              // 5 s durante QR pairing
  static constexpr uint32_t TASK_STACK_BYTES  = 12288;               // 12 KB per TLS WiFiClientSecure
  static constexpr size_t   JSON_BUF_CAP      = 4096;                // 4 KB in OPI PSRAM
  static constexpr size_t   MIN_FREE_HEAP_TLS = 56320;               // > 55 KB soglia sicurezza DRAM

  mutable portMUX_TYPE _mux;
  CalendarData _data;
  bool _taskRunning;
  TaskReq _activeReq;
  bool _refreshRequested;
  bool _pairRequested;
  bool _unpairPending;
  bool _unpairClearedEvent;
  bool _hasFetchedOnce;
  uint8_t _failCount;
  unsigned long _lastCalPollMs;
  unsigned long _lastUnpairTryMs;
  bool _webPairFastActive;
  unsigned long _webPairFastStartMs;

  uint32_t currentPollIntervalMs(bool pairingFastMode) const;
  uint32_t currentUnpairRetryMs() const;
  static void taskEntry(void* param);
  void runTask();
  void executePairStart();
  void executeCalendarFetch();
  void executeDisconnect();
};

#endif // CALENDAR_SERVICE_H
