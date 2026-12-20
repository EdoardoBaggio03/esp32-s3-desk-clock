#include "speedtest_service.h"

#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <stdio.h>
#include <string.h>

// Buffer statico piccolo in DRAM (1024 byte, 0 byte sullo stack del task FreeRTOS)
static uint8_t s_dlChunkBuf[1024];

SpeedtestService::SpeedtestService()
    : _mux(portMUX_INITIALIZER_UNLOCKED),
      _running(false) {
  memset(&_data, 0, sizeof(_data));
  _data.phase = ST_IDLE;
  strncpy(_data.statusMsg, "Pronto", sizeof(_data.statusMsg) - 1);
}

bool SpeedtestService::isRunning() const {
  bool r;
  portENTER_CRITICAL(&_mux);
  r = _running;
  portEXIT_CRITICAL(&_mux);
  return r;
}

SpeedtestData SpeedtestService::getData() const {
  SpeedtestData copy;
  portENTER_CRITICAL(&_mux);
  copy = _data;
  portEXIT_CRITICAL(&_mux);
  return copy;
}

void SpeedtestService::setProgress(SpeedtestPhase phase, uint8_t pct, const char* msg) {
  portENTER_CRITICAL(&_mux);
  _data.phase = phase;
  _data.progressPct = pct;
  if (msg) {
    strncpy(_data.statusMsg, msg, sizeof(_data.statusMsg) - 1);
    _data.statusMsg[sizeof(_data.statusMsg) - 1] = '\0';
  }
  portEXIT_CRITICAL(&_mux);
}

bool SpeedtestService::start(bool wifiConnected) {
  if (!wifiConnected || WiFi.status() != WL_CONNECTED) {
    portENTER_CRITICAL(&_mux);
    _data.phase = ST_ERROR;
    _data.progressPct = 0;
    _data.pingMs = 0;
    _data.downloadMbps = 0.0f;
    _data.rssiDbm = 0;
    strncpy(_data.statusMsg, "Wi-Fi offline", sizeof(_data.statusMsg) - 1);
    _data.statusMsg[sizeof(_data.statusMsg) - 1] = '\0';
    portEXIT_CRITICAL(&_mux);
    return false;
  }

  if (ESP.getFreeHeap() < MIN_FREE_HEAP) {
    portENTER_CRITICAL(&_mux);
    _data.phase = ST_ERROR;
    _data.progressPct = 0;
    strncpy(_data.statusMsg, "RAM bassa", sizeof(_data.statusMsg) - 1);
    _data.statusMsg[sizeof(_data.statusMsg) - 1] = '\0';
    portEXIT_CRITICAL(&_mux);
    return false;
  }

  portENTER_CRITICAL(&_mux);
  if (_running) {
    portEXIT_CRITICAL(&_mux);
    return false;
  }
  _running = true;
  _data.phase = ST_PING;
  _data.progressPct = 5;
  _data.pingMs = 0;
  _data.downloadMbps = 0.0f;
  _data.rssiDbm = (int8_t)WiFi.RSSI();
  strncpy(_data.statusMsg, "Test ping...", sizeof(_data.statusMsg) - 1);
  _data.statusMsg[sizeof(_data.statusMsg) - 1] = '\0';
  portEXIT_CRITICAL(&_mux);

  // Task dedicato su Core 1, priorità 1, stack 8192 byte (HTTP leggero senza TLS)
  BaseType_t ok = xTaskCreatePinnedToCore(
      taskEntry,
      "speedtestTask",
      TASK_STACK_BYTES,
      this,
      1,
      nullptr,
      1
  );

  if (ok != pdPASS) {
    portENTER_CRITICAL(&_mux);
    _running = false;
    _data.phase = ST_ERROR;
    strncpy(_data.statusMsg, "Memoria insuff.", sizeof(_data.statusMsg) - 1);
    _data.statusMsg[sizeof(_data.statusMsg) - 1] = '\0';
    portEXIT_CRITICAL(&_mux);
    return false;
  }
  return true;
}

void SpeedtestService::taskEntry(void* param) {
  SpeedtestService* self = static_cast<SpeedtestService*>(param);
  if (self) {
    self->runTest();
  }
  vTaskDelete(nullptr);
}

// Lettura non bloccante dello stream HTTP con vTaskDelay(1) anti-Watchdog
static bool consumeHttpStream(HTTPClient& http, uint32_t targetBytes,
                              uint32_t& outBytes, uint32_t& outMs,
                              void (*onPct)(void*, uint8_t), void* ctx) {
  WiFiClient* stream = http.getStreamPtr();
  if (!stream) return false;
  stream->setTimeout(1500);

  uint32_t totalRead = 0;
  uint8_t lastReportedPct = 20;
  const unsigned long tStart = millis();
  unsigned long lastDataMs = tStart;

  while (totalRead < targetBytes) {
    if (WiFi.status() != WL_CONNECTED) break;

    const unsigned long now = millis();
    if ((now - tStart) >= 8000UL || (now - lastDataMs) >= 2500UL) {
      break;
    }

    const int avail = stream->available();
    if (avail > 0) {
      const size_t remaining = (size_t)(targetBytes - totalRead);
      size_t toRead = (size_t)avail;
      if (toRead > sizeof(s_dlChunkBuf)) toRead = sizeof(s_dlChunkBuf);
      if (toRead > remaining) toRead = remaining;

      // stream->read() legge immediatamente i byte già pronti senza bloccare
      const int n = stream->read(s_dlChunkBuf, toRead);
      if (n > 0) {
        totalRead += (uint32_t)n;
        lastDataMs = now;
        if (onPct) {
          uint8_t pct = (uint8_t)(20U + ((uint64_t)totalRead * 80ULL) / targetBytes);
          if (pct > 100) pct = 100;
          if (pct >= lastReportedPct + 2) {
            lastReportedPct = pct;
            onPct(ctx, pct);
          }
        }
      }
      // Cede sempre 1 tick al RTOS per nutrire il WDT e mantenere UI e Wi-Fi fluidi
      vTaskDelay(1);
    } else {
      if (!http.connected()) break;
      vTaskDelay(pdMS_TO_TICKS(5));
    }
  }

  outMs = millis() - tStart;
  outBytes = totalRead;
  return (totalRead >= 8192UL && outMs > 0UL);
}

// Download HTTP leggero (zero TLS/mbedTLS, nessuna allocazione pesante)
static bool downloadPlainHttpUrl(const char* url, uint32_t targetBytes,
                                 uint32_t& outBytes, uint32_t& outMs,
                                 void (*onPct)(void*, uint8_t), void* ctx) {
  if (!url || !url[0] || WiFi.status() != WL_CONNECTED) return false;

  WiFiClient plainClient;
  plainClient.setTimeout(3000);

  HTTPClient http;
  http.useHTTP10(true);
  http.setReuse(false);
  http.setConnectTimeout(4000);
  http.setTimeout(4000);
  // Mai seguire redirect HTTP->HTTPS su WiFiClient non-TLS
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);

  bool ok = false;
  if (http.begin(plainClient, url)) {
    const int code = http.GET();
    if (code == HTTP_CODE_OK || code == HTTP_CODE_PARTIAL_CONTENT) {
      ok = consumeHttpStream(http, targetBytes, outBytes, outMs, onPct, ctx);
    }
    http.end();
  }
  plainClient.stop();
  return ok;
}

void SpeedtestService::runTest() {
  // 1. Misura Ping tramite connessione TCP diretta a IP 1.1.1.1:80 (zero overhead DNS)
  const IPAddress pingIp(1, 1, 1, 1);
  uint32_t pingSum = 0;
  uint8_t pingOk = 0;

  for (int i = 0; i < 3; i++) {
    if (WiFi.status() != WL_CONNECTED) break;
    WiFiClient c;
    c.setTimeout(2000);
    const unsigned long t0 = millis();
    if (c.connect(pingIp, 80, 2000)) {
      const unsigned long dt = millis() - t0;
      pingSum += (uint32_t)dt;
      pingOk++;
      c.stop();
    } else {
      c.stop();
    }
    setProgress(ST_PING, (uint8_t)(8 + i * 4), "Test ping...");
    vTaskDelay(pdMS_TO_TICKS(35));
  }

  const uint16_t avgPing = (pingOk > 0) ? (uint16_t)(pingSum / pingOk) : 0;
  portENTER_CRITICAL(&_mux);
  _data.pingMs = avgPing;
  _data.rssiDbm = (WiFi.status() == WL_CONNECTED) ? (int8_t)WiFi.RSSI() : 0;
  portEXIT_CRITICAL(&_mux);

  if (WiFi.status() != WL_CONNECTED) {
    portENTER_CRITICAL(&_mux);
    _data.phase = ST_ERROR;
    _data.progressPct = 0;
    strncpy(_data.statusMsg, "Wi-Fi disconnesso", sizeof(_data.statusMsg) - 1);
    _data.statusMsg[sizeof(_data.statusMsg) - 1] = '\0';
    _running = false;
    portEXIT_CRITICAL(&_mux);
    return;
  }

  // 2. Misura Download su endpoint HTTP leggeri e affidabili (con fallback plain-HTTP)
  setProgress(ST_DOWNLOAD, 20, "Download...");

  auto cbPct = [](void* ctx, uint8_t pct) {
    SpeedtestService* s = static_cast<SpeedtestService*>(ctx);
    if (s) s->setProgress(ST_DOWNLOAD, pct, nullptr);
  };

  char primaryUrl[96];
  snprintf(primaryUrl, sizeof(primaryUrl),
           "http://speed.cloudflare.com/__down?bytes=%lu",
           (unsigned long)TEST_BYTES);

  uint32_t gotBytes = 0;
  uint32_t elapsedMs = 0;
  bool ok = downloadPlainHttpUrl(primaryUrl, TEST_BYTES, gotBytes, elapsedMs, cbPct, this);

  if (!ok && WiFi.status() == WL_CONNECTED) {
    setProgress(ST_DOWNLOAD, 20, "Server backup...");
    vTaskDelay(pdMS_TO_TICKS(40));
    gotBytes = 0;
    elapsedMs = 0;
    ok = downloadPlainHttpUrl("http://cachefly.cachefly.net/1mb.test",
                              TEST_BYTES, gotBytes, elapsedMs, cbPct, this);
  }

  portENTER_CRITICAL(&_mux);
  if (ok && elapsedMs > 0) {
    _data.downloadMbps = ((float)gotBytes * 8.0f) / ((float)elapsedMs * 1000.0f);
    _data.progressPct = 100;
    _data.phase = ST_DONE;
    strncpy(_data.statusMsg, "Completato", sizeof(_data.statusMsg) - 1);
    _data.statusMsg[sizeof(_data.statusMsg) - 1] = '\0';
  } else {
    _data.phase = ST_ERROR;
    _data.progressPct = 0;
    strncpy(_data.statusMsg,
            (WiFi.status() == WL_CONNECTED) ? "Timeout server" : "Wi-Fi offline",
            sizeof(_data.statusMsg) - 1);
    _data.statusMsg[sizeof(_data.statusMsg) - 1] = '\0';
  }
  _running = false;
  portEXIT_CRITICAL(&_mux);
}
