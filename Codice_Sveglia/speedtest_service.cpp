#include "speedtest_service.h"

#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <stdio.h>
#include <string.h>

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
  if (!wifiConnected) {
    portENTER_CRITICAL(&_mux);
    _data.phase = ST_ERROR;
    _data.progressPct = 0;
    _data.pingMs = 0;
    _data.downloadMbps = 0.0f;
    _data.rssiDbm = 0;
    strncpy(_data.statusMsg, "Wi-Fi offline", sizeof(_data.statusMsg) - 1);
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
  portEXIT_CRITICAL(&_mux);

  BaseType_t ok = xTaskCreatePinnedToCore(
      taskEntry,
      "speedtestTask",
      TASK_STACK_BYTES,
      this,
      1,
      nullptr,
      0 // Core 0
  );

  if (ok != pdPASS) {
    portENTER_CRITICAL(&_mux);
    _running = false;
    _data.phase = ST_ERROR;
    strncpy(_data.statusMsg, "Errore task", sizeof(_data.statusMsg) - 1);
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

static bool runDownloadStream(bool useTls, uint32_t targetBytes,
                              uint32_t& outBytes, uint32_t& outMs,
                              void (*onPct)(void*, uint8_t), void* ctx) {
  char url[96];
  snprintf(url, sizeof(url), "%s://speed.cloudflare.com/__down?bytes=%lu",
           useTls ? "https" : "http", (unsigned long)targetBytes);

  HTTPClient http;
  http.useHTTP10(true);
  http.setConnectTimeout(6000);
  http.setTimeout(8000);

  WiFiClient plainClient;
  WiFiClientSecure tlsClient;
  bool began = false;

  if (useTls) {
    tlsClient.setInsecure();
    began = http.begin(tlsClient, url);
  } else {
    began = http.begin(plainClient, url);
  }
  if (!began) return false;

  const int code = http.GET();
  if (code != HTTP_CODE_OK) {
    http.end();
    return false;
  }

  WiFiClient* stream = http.getStreamPtr();
  uint8_t buf[2048];
  uint32_t totalRead = 0;
  const unsigned long tStart = millis();
  unsigned long lastDataMs = tStart;

  while ((http.connected() || stream->available() > 0) && totalRead < targetBytes) {
    const unsigned long now = millis();
    if (now - tStart >= 9000UL || now - lastDataMs >= 3000UL) {
      break;
    }
    const int avail = stream->available();
    if (avail > 0) {
      const size_t toRead = ((size_t)avail > sizeof(buf)) ? sizeof(buf) : (size_t)avail;
      const int n = stream->readBytes(buf, toRead);
      if (n > 0) {
        totalRead += (uint32_t)n;
        lastDataMs = now;
        if (onPct) {
          const uint8_t pct = (uint8_t)(20U + ((uint64_t)totalRead * 80ULL) / targetBytes);
          onPct(ctx, (pct > 100) ? 100 : pct);
        }
      }
    } else {
      vTaskDelay(1);
    }
  }

  outMs = millis() - tStart;
  outBytes = totalRead;
  http.end();
  return (totalRead > 4096 && outMs > 0);
}

void SpeedtestService::runTest() {
  // 1. Misura Ping (3 connessioni TCP verso 1.1.1.1:80)
  uint32_t pingSum = 0;
  uint8_t pingOk = 0;
  for (int i = 0; i < 3; i++) {
    WiFiClient c;
    const unsigned long t0 = millis();
    if (c.connect("1.1.1.1", 80, 2500)) {
      const unsigned long dt = millis() - t0;
      pingSum += (uint32_t)dt;
      pingOk++;
      c.stop();
    }
    setProgress(ST_PING, (uint8_t)(8 + i * 4), "Test ping...");
    vTaskDelay(pdMS_TO_TICKS(40));
  }

  const uint16_t avgPing = (pingOk > 0) ? (uint16_t)(pingSum / pingOk) : 0;
  portENTER_CRITICAL(&_mux);
  _data.pingMs = avgPing;
  _data.rssiDbm = (int8_t)WiFi.RSSI();
  portEXIT_CRITICAL(&_mux);

  // 2. Misura Download (512 KB da Cloudflare, HTTP con fallback HTTPS)
  setProgress(ST_DOWNLOAD, 20, "Download...");

  auto cbPct = [](void* ctx, uint8_t pct) {
    SpeedtestService* s = static_cast<SpeedtestService*>(ctx);
    s->setProgress(ST_DOWNLOAD, pct, nullptr);
  };

  uint32_t gotBytes = 0;
  uint32_t elapsedMs = 0;
  bool ok = runDownloadStream(false, TEST_BYTES, gotBytes, elapsedMs, cbPct, this);
  if (!ok) {
    Serial.println("[Speedtest] HTTP fallback -> HTTPS");
    gotBytes = 0;
    elapsedMs = 0;
    ok = runDownloadStream(true, TEST_BYTES, gotBytes, elapsedMs, cbPct, this);
  }

  portENTER_CRITICAL(&_mux);
  if (ok && elapsedMs > 0) {
    // Mbps = (bytes * 8) / (elapsedMs * 1000)
    _data.downloadMbps = ((float)gotBytes * 8.0f) / ((float)elapsedMs * 1000.0f);
    _data.progressPct = 100;
    _data.phase = ST_DONE;
    strncpy(_data.statusMsg, "Completato", sizeof(_data.statusMsg) - 1);
    Serial.printf("[Speedtest] OK: %.2f Mbps, ping %u ms, RSSI %d dBm\n",
                  _data.downloadMbps, (unsigned)_data.pingMs, (int)_data.rssiDbm);
  } else {
    _data.phase = ST_ERROR;
    _data.progressPct = 0;
    strncpy(_data.statusMsg, "Test fallito", sizeof(_data.statusMsg) - 1);
    Serial.println("[Speedtest] Fallito");
  }
  _running = false;
  portEXIT_CRITICAL(&_mux);
}
