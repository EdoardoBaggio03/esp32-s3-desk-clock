#ifndef STATS_LOGGER_H
#define STATS_LOGGER_H

#include <Arduino.h>
#include <WebServer.h>
#include <stdint.h>
#include <time.h>

struct HourlyRecord {
  uint32_t epoch;     // Timestamp Unix dell'ora registrata (0 se NTP non attivo)
  int16_t tempX10;    // Temperatura media * 10 (es. 215 = 21.5 °C)
  uint8_t hum;        // Umidità media % (0..100)
  uint8_t pomoCount;  // Pomodoro completati in quell'ora
};

struct DailyPomoRecord {
  uint32_t dayKey;    // YYYYMMDD (es. 20261217)
  uint16_t count;     // Sessioni completate nel giorno
  uint16_t minutes;   // Minuti di focus totali nel giorno
};

struct StatsSummary {
  bool fsMounted;
  uint16_t pomoToday;
  uint16_t pomoWeek;
  uint16_t pomoMinWeek;
  uint16_t hourlyCount;
  bool hasClimateAvg;
  float avgTemp7d;
  float avgHum7d;
};

class StatsLogger {
public:
  static constexpr uint16_t MAX_HOURS = 168; // 7 giorni * 24 ore
  static constexpr uint8_t  MAX_DAYS  = 7;

  StatsLogger();

  bool begin();
  bool isFsMounted() const { return _fsReady; }
  void clearAll();

  // Chiamata ad ogni lettura valida del DHT22: accumula in RAM e salva su LittleFS 1 volta/ora
  void onClimateSample(float tempC, float humPct, bool hasValidTime, time_t nowEpoch, uint8_t currentHour);

  // Chiamata al completamento di una sessione Pomodoro: salva subito su LittleFS
  void recordPomodoro(bool hasValidTime, uint16_t fullYear, uint8_t month1to12, uint8_t mday, uint8_t durationMin);

  static uint32_t makeDayKey(bool hasValidTime, uint16_t fullYear, uint8_t month1to12, uint8_t mday);

  StatsSummary getSummary(uint32_t todayKey) const;
  size_t writeStatsJson(uint32_t todayKey, char* outBuf, size_t outCap) const;
  void streamCsv(WebServer& server) const;

private:
  struct PersistBlob {
    uint32_t magic;
    uint16_t head;
    uint16_t count;
    HourlyRecord hours[MAX_HOURS];
    DailyPomoRecord days[MAX_DAYS];
  };

  bool _fsReady;
  PersistBlob _store;

  // Accumulatori orari in RAM (nessuna scrittura flash finché non cambia l'ora)
  int8_t _accumHour;
  float _tempSum;
  float _humSum;
  uint16_t _sampleCount;
  uint8_t _pomoInCurrentHour;
  uint32_t _accumEpoch;

  bool loadFromFs();
  bool saveToFs();
  void flushCurrentHour();
};

#endif // STATS_LOGGER_H
