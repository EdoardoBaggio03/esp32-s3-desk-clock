#include "weather_service.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <esp_heap_caps.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Calcolo giorno della settimana (0=DOM..6=SAB) da stringa ISO "YYYY-MM-DD" (Sakamoto)
static uint8_t weekdayFromIsoDate(const char* iso) {
  if (!iso || strlen(iso) < 10) return 0;
  int y = (iso[0] - '0') * 1000 + (iso[1] - '0') * 100 + (iso[2] - '0') * 10 + (iso[3] - '0');
  int m = (iso[5] - '0') * 10 + (iso[6] - '0');
  int d = (iso[8] - '0') * 10 + (iso[9] - '0');
  if (m < 1 || m > 12 || d < 1 || d > 31) return 0;
  static const int t[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  if (m < 3) y -= 1;
  return (uint8_t)((y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7);
}

WeatherService::WeatherService()
    : _mux(portMUX_INITIALIZER_UNLOCKED),
      _taskRunning(false),
      _refreshRequested(false),
      _hasFetchedOnce(false),
      _lastAttemptMs(0),
      _reqLat(45.6710f),
      _reqLon(11.9277f) {
  memset(&_data, 0, sizeof(_data));
  _data.valid = false;
  _data.loading = false;
  _data.humidity = -1;
  _data.icon = WICON_SUN;
  strncpy(_data.desc, "In attesa...", sizeof(_data.desc) - 1);
}

void WeatherService::begin() {
  _refreshRequested = true;
}

void WeatherService::requestRefresh() {
  _refreshRequested = true;
}

WeatherIcon WeatherService::iconFromWmo(int16_t code) {
  if (code == 0) return WICON_SUN;
  if (code <= 2) return WICON_PARTLY;
  if (code == 3 || code == 45 || code == 48) return WICON_CLOUD;
  if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82)) return WICON_RAIN;
  if ((code >= 71 && code <= 77) || (code >= 85 && code <= 86)) return WICON_SNOW;
  if (code >= 95) return WICON_STORM;
  return WICON_CLOUD;
}

const char* WeatherService::descFromWmo(int16_t code) {
  if (code == 0) return "Sereno";
  if (code == 1) return "Preval. sereno";
  if (code == 2) return "Poco nuvoloso";
  if (code == 3) return "Nuvoloso";
  if (code == 45 || code == 48) return "Nebbia";
  if (code >= 51 && code <= 57) return "Pioviggine";
  if (code >= 61 && code <= 67) return "Pioggia";
  if (code >= 71 && code <= 77) return "Neve";
  if (code >= 80 && code <= 82) return "Rovesci";
  if (code == 85 || code == 86) return "Neve forte";
  if (code >= 95) return "Temporale";
  return "Variabile";
}

WeatherData WeatherService::getData() const {
  WeatherData copy;
  portENTER_CRITICAL(&_mux);
  copy = _data;
  portEXIT_CRITICAL(&_mux);
  return copy;
}

bool WeatherService::isBusy() const {
  bool running = false;
  portENTER_CRITICAL(&_mux);
  running = _taskRunning;
  portEXIT_CRITICAL(&_mux);
  return running;
}

void WeatherService::update(unsigned long now, bool wifiConnected, bool deferForSpeedtest,
                            float lat, float lon) {
  if (!wifiConnected || deferForSpeedtest) return;

  bool running = false;
  bool valid = false;
  portENTER_CRITICAL(&_mux);
  running = _taskRunning;
  valid = _data.valid;
  portEXIT_CRITICAL(&_mux);

  if (running) return;

  const unsigned long interval = valid ? REFRESH_INTERVAL_MS : RETRY_INTERVAL_MS;
  const bool timeDue = (!_hasFetchedOnce) || ((now - _lastAttemptMs) >= interval);

  if (_refreshRequested || timeDue) {
    _refreshRequested = false;
    _hasFetchedOnce = true;
    _lastAttemptMs = now;
    _reqLat = lat;
    _reqLon = lon;

    portENTER_CRITICAL(&_mux);
    _taskRunning = true;
    _data.loading = true;
    portEXIT_CRITICAL(&_mux);

    BaseType_t ok = xTaskCreatePinnedToCore(
        fetchTaskEntry,
        "weatherTask",
        TASK_STACK_BYTES,
        this,
        1,
        nullptr,
        0 // Core 0
    );

    if (ok != pdPASS) {
      portENTER_CRITICAL(&_mux);
      _taskRunning = false;
      _data.loading = false;
      portEXIT_CRITICAL(&_mux);
    }
  }
}

void WeatherService::fetchTaskEntry(void* param) {
  WeatherService* self = static_cast<WeatherService*>(param);
  if (self) {
    self->runFetch();
  }
  vTaskDelete(nullptr);
}

// Legge il body HTTP in un buffer preallocato (preferibilmente in OPI PSRAM) senza String dinamiche
static int fetchIntoBuffer(const char* url, bool useTls, char* buf, size_t bufCap, size_t& outLen) {
  outLen = 0;
  if (!buf || bufCap < 2) return -1;
  buf[0] = '\0';

  HTTPClient http;
  http.useHTTP10(true);
  http.setReuse(false);
  http.setConnectTimeout(6000);
  http.setTimeout(6000);

  auto readStreamSafe = [&](HTTPClient& h) {
    WiFiClient* s = h.getStreamPtr();
    if (!s) return;
    s->setTimeout(2000);
    const unsigned long t0 = millis();
    while ((outLen + 1) < bufCap && (millis() - t0) < 6500UL) {
      const int avail = s->available();
      if (avail > 0) {
        size_t toRead = (size_t)avail;
        if (toRead > (bufCap - 1 - outLen)) toRead = bufCap - 1 - outLen;
        const int n = s->read(reinterpret_cast<uint8_t*>(buf + outLen), toRead);
        if (n > 0) outLen += (size_t)n;
        vTaskDelay(1);
      } else {
        if (!h.connected()) break;
        vTaskDelay(pdMS_TO_TICKS(5));
      }
    }
    buf[outLen] = '\0';
  };

  int code = -1;
  if (useTls) {
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    WiFiClientSecure* tlsClient = new WiFiClientSecure();
    if (!tlsClient) return -1;
    tlsClient->setInsecure();
    if (http.begin(*tlsClient, url)) {
      code = http.GET();
      if (code == HTTP_CODE_OK) {
        readStreamSafe(http);
      }
      http.end();
    }
    tlsClient->stop();
    delete tlsClient;
  } else {
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    WiFiClient plainClient;
    if (http.begin(plainClient, url)) {
      code = http.GET();
      if (code == HTTP_CODE_OK) {
        readStreamSafe(http);
      }
      http.end();
    }
    plainClient.stop();
  }
  return code;
}

void WeatherService::runFetch() {
  // Richiede current (temp + umidità + codice WMO) + hourly (prime 24h) + 5 giorni daily (oggi + 4 futuri)
  char query[288];
  snprintf(query, sizeof(query),
           "api.open-meteo.com/v1/forecast"
           "?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,relative_humidity_2m,weather_code"
           "&hourly=temperature_2m,weather_code"
           "&daily=weather_code,temperature_2m_max,temperature_2m_min"
           "&timezone=auto&forecast_days=5",
           _reqLat, _reqLon);

  char urlHttp[304];
  char urlHttps[304];
  snprintf(urlHttp, sizeof(urlHttp), "http://%s", query);
  snprintf(urlHttps, sizeof(urlHttps), "https://%s", query);

  WeatherData result;
  portENTER_CRITICAL(&_mux);
  result = _data;
  portEXIT_CRITICAL(&_mux);
  result.loading = false;

  if (WiFi.status() != WL_CONNECTED) {
    if (!result.valid) {
      strncpy(result.desc, "Wi-Fi offline", sizeof(result.desc) - 1);
    }
  } else {
    // Alloca buffer JSON da 8 KB in OPI PSRAM (fallback automatico su DRAM)
    char* jsonBuf = static_cast<char*>(
        heap_caps_malloc(JSON_BUF_CAP, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!jsonBuf) {
      jsonBuf = static_cast<char*>(malloc(JSON_BUF_CAP));
    }

    if (jsonBuf) {
      size_t payloadLen = 0;
      int code = fetchIntoBuffer(urlHttp, false, jsonBuf, JSON_BUF_CAP, payloadLen);
      if (code != HTTP_CODE_OK || payloadLen == 0) {
        Serial.printf("[Weather] HTTP code=%d, fallback HTTPS...\n", code);
        code = fetchIntoBuffer(urlHttps, true, jsonBuf, JSON_BUF_CAP, payloadLen);
      }

      if (code == HTTP_CODE_OK && payloadLen > 0) {
        // Filtro ArduinoJson per minimizzare l'impronta in memoria durante il parsing
        JsonDocument filter;
        filter["current"]["temperature_2m"]       = true;
        filter["current"]["relative_humidity_2m"] = true;
        filter["current"]["weather_code"]         = true;
        filter["hourly"]["temperature_2m"]  = true;
        filter["hourly"]["weather_code"]    = true;
        filter["daily"]["time"]             = true;
        filter["daily"]["weather_code"]     = true;
        filter["daily"]["temperature_2m_min"] = true;
        filter["daily"]["temperature_2m_max"] = true;

        JsonDocument doc;
        const DeserializationError err = deserializeJson(
            doc, jsonBuf, payloadLen, DeserializationOption::Filter(filter));

        if (!err && !doc["current"]["temperature_2m"].isNull()) {
          const float curT  = doc["current"]["temperature_2m"].as<float>();
          const int16_t wmo = doc["current"]["weather_code"] | 0;
          const float tMin  = doc["daily"]["temperature_2m_min"][0] | curT;
          const float tMax  = doc["daily"]["temperature_2m_max"][0] | curT;

          result.valid       = true;
          result.tempCurrent = curT;
          if (!doc["current"]["relative_humidity_2m"].isNull()) {
            const int rh = (int)lroundf(doc["current"]["relative_humidity_2m"].as<float>());
            result.humidity = (int8_t)constrain(rh, 0, 100);
          } else {
            result.humidity = -1;
          }
          result.tempMin     = tMin;
          result.tempMax     = tMax;
          result.wmoCode     = wmo;
          result.icon        = iconFromWmo(wmo);
          strncpy(result.desc, descFromWmo(wmo), sizeof(result.desc) - 1);
          result.desc[sizeof(result.desc) - 1] = '\0';

          // Estrae le 3 fasce di oggi: Mattina (09:00), Pomeriggio (15:00), Sera (21:00)
          JsonArrayConst hTemps = doc["hourly"]["temperature_2m"].as<JsonArrayConst>();
          JsonArrayConst hCodes = doc["hourly"]["weather_code"].as<JsonArrayConst>();
          static const uint8_t SLOT_HOURS[3] = {9, 15, 21};
          if (!hTemps.isNull() && hTemps.size() >= 22) {
            result.hasSlots = true;
            for (uint8_t s = 0; s < 3; s++) {
              const uint8_t hIdx = SLOT_HOURS[s];
              result.todaySlots[s].tempC = hTemps[hIdx] | curT;
              const int16_t sWmo         = hCodes[hIdx] | wmo;
              result.todaySlots[s].icon  = iconFromWmo(sWmo);
            }
          }

          // Estrae i prossimi 4 giorni (indici daily 1..4)
          JsonArrayConst dTimes = doc["daily"]["time"].as<JsonArrayConst>();
          JsonArrayConst dMins  = doc["daily"]["temperature_2m_min"].as<JsonArrayConst>();
          JsonArrayConst dMaxs  = doc["daily"]["temperature_2m_max"].as<JsonArrayConst>();
          JsonArrayConst dCodes = doc["daily"]["weather_code"].as<JsonArrayConst>();

          uint8_t fCount = 0;
          if (!dTimes.isNull()) {
            for (uint8_t d = 1; d <= 4 && d < dTimes.size(); d++) {
              const char* iso = dTimes[d] | "";
              result.futureDays[fCount].wday    = weekdayFromIsoDate(iso);
              result.futureDays[fCount].tempMin = dMins[d] | 0.0f;
              result.futureDays[fCount].tempMax = dMaxs[d] | 0.0f;
              result.futureDays[fCount].icon    = iconFromWmo((int16_t)(dCodes[d] | 0));
              fCount++;
            }
          }
          result.futureCount = fCount;

          Serial.printf("[Weather] OK: %.1f C RH=%d%% (%s) | Slots=%d | Giorni futuri=%u | JSON=%u B\n",
                        curT, (int)result.humidity, result.desc, (int)result.hasSlots, (unsigned)fCount, (unsigned)payloadLen);
        } else {
          Serial.printf("[Weather] Errore JSON: %s\n", err.c_str());
          if (!result.valid) {
            strncpy(result.desc, "Errore JSON", sizeof(result.desc) - 1);
          }
        }
      } else {
        Serial.printf("[Weather] Fetch fallito, code=%d\n", code);
        if (!result.valid) {
          snprintf(result.desc, sizeof(result.desc), "Err rete (%d)", code);
        }
      }

      free(jsonBuf);
    }
  }

  portENTER_CRITICAL(&_mux);
  _data = result;
  _taskRunning = false;
  portEXIT_CRITICAL(&_mux);
}
