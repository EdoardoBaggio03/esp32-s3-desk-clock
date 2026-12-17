#include "weather_service.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <stdio.h>
#include <string.h>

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

void WeatherService::update(unsigned long now, bool wifiConnected, float lat, float lon) {
  if (!wifiConnected) return;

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
        0 // Core 0 (con lo stack Wi-Fi)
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

static int performGetPayload(const char* url, bool useTls, String& outPayload) {
  HTTPClient http;
  http.useHTTP10(true); // Disabilita chunked encoding e gzip per parsing JSON diretto
  http.setConnectTimeout(7000);
  http.setTimeout(7000);

  int code = -1;
  if (useTls) {
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    WiFiClientSecure* tlsClient = new WiFiClientSecure();
    if (!tlsClient) return -1;
    tlsClient->setInsecure();
    if (http.begin(*tlsClient, url)) {
      code = http.GET();
      if (code == HTTP_CODE_OK) {
        outPayload = http.getString();
      }
      http.end();
    }
    delete tlsClient;
  } else {
    // Non seguire redirect HTTP->HTTPS su un WiFiClient non-TLS!
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    WiFiClient plainClient;
    if (http.begin(plainClient, url)) {
      code = http.GET();
      if (code == HTTP_CODE_OK) {
        outPayload = http.getString();
      }
      http.end();
    }
  }
  return code;
}

void WeatherService::runFetch() {
  char query[176];
  snprintf(query, sizeof(query),
           "api.open-meteo.com/v1/forecast"
           "?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,weather_code"
           "&daily=temperature_2m_max,temperature_2m_min"
           "&timezone=auto&forecast_days=1",
           _reqLat, _reqLon);

  char urlHttp[200];
  char urlHttps[200];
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
    String payload;
    // 1. Prova prima HTTP (zero overhead TLS, velocissimo)
    int code = performGetPayload(urlHttp, false, payload);
    // 2. Se HTTP non restituisce 200, fallback automatico su HTTPS
    if (code != HTTP_CODE_OK || payload.length() == 0) {
      Serial.printf("[Weather] HTTP code=%d, provo HTTPS...\n", code);
      payload = "";
      code = performGetPayload(urlHttps, true, payload);
    }

    if (code == HTTP_CODE_OK && payload.length() > 0) {
      JsonDocument doc;
      const DeserializationError err = deserializeJson(doc, payload);
      if (!err && !doc["current"]["temperature_2m"].isNull()) {
        const float curT = doc["current"]["temperature_2m"].as<float>();
        const int16_t wmo = doc["current"]["weather_code"] | 0;
        const float tMin = doc["daily"]["temperature_2m_min"][0] | curT;
        const float tMax = doc["daily"]["temperature_2m_max"][0] | curT;

        result.valid = true;
        result.tempCurrent = curT;
        result.tempMin = tMin;
        result.tempMax = tMax;
        result.wmoCode = wmo;
        result.icon = iconFromWmo(wmo);
        strncpy(result.desc, descFromWmo(wmo), sizeof(result.desc) - 1);
        result.desc[sizeof(result.desc) - 1] = '\0';
        Serial.printf("[Weather] OK: %.1f C (%.0f/%.0f) %s\n", curT, tMin, tMax, result.desc);
      } else {
        Serial.printf("[Weather] JSON err: %s\n", err.c_str());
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
  }

  portENTER_CRITICAL(&_mux);
  _data = result;
  _taskRunning = false;
  portEXIT_CRITICAL(&_mux);
}
