#ifndef WEATHER_SERVICE_H
#define WEATHER_SERVICE_H

#include <Arduino.h>
#include <stdint.h>

enum WeatherIcon : uint8_t {
  WICON_SUN = 0,
  WICON_PARTLY = 1,
  WICON_CLOUD = 2,
  WICON_RAIN = 3,
  WICON_SNOW = 4,
  WICON_STORM = 5
};

// Fascia oraria di oggi (0=Mattina 09:00, 1=Pomeriggio 15:00, 2=Sera 21:00)
struct WeatherSlot {
  float tempC;
  WeatherIcon icon;
};

// Previsione giornaliera per i prossimi 4 giorni
struct WeatherDayForecast {
  uint8_t wday;      // 0=DOM, 1=LUN, ..., 6=SAB
  float tempMin;
  float tempMax;
  WeatherIcon icon;
};

struct WeatherData {
  bool valid;
  bool loading;
  float tempCurrent;
  int8_t humidity;           // Umidità esterna % (0..100), -1 se non disponibile
  float tempMin;
  float tempMax;
  int16_t wmoCode;
  WeatherIcon icon;
  char desc[24];

  bool hasSlots;
  WeatherSlot todaySlots[3]; // 0=Mattina, 1=Pomeriggio, 2=Sera

  uint8_t futureCount;       // 0..4
  WeatherDayForecast futureDays[4];
};

class WeatherService {
public:
  WeatherService();

  void begin();
  void requestRefresh();
  void update(unsigned long now, bool wifiConnected, bool deferForSpeedtest, float lat, float lon);
  WeatherData getData() const;
  bool isBusy() const;

  static WeatherIcon iconFromWmo(int16_t code);
  static const char* descFromWmo(int16_t code);

private:
  static constexpr uint32_t REFRESH_INTERVAL_MS = 30UL * 60UL * 1000UL; // 30 min
  static constexpr uint32_t RETRY_INTERVAL_MS   = 2UL * 60UL * 1000UL;  // 2 min se fallisce
  static constexpr uint32_t TASK_STACK_BYTES    = 12288;                // 12 KB su Core 0
  static constexpr size_t   JSON_BUF_CAP        = 8192;                 // 8 KB in OPI PSRAM

  mutable portMUX_TYPE _mux;
  WeatherData _data;
  bool _taskRunning;
  bool _refreshRequested;
  bool _hasFetchedOnce;
  unsigned long _lastAttemptMs;
  float _reqLat;
  float _reqLon;

  static void fetchTaskEntry(void* param);
  void runFetch();
};

#endif // WEATHER_SERVICE_H
