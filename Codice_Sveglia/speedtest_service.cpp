#include "speedtest_service.h"

#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <esp_heap_caps.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Buffer statico di fallback in DRAM se PSRAM non fosse attiva
static uint8_t s_fallbackChunkBuf[1024];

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
  char localMsg[24];
  bool hasMsg = (msg != nullptr);
  if (hasMsg) {
    strncpy(localMsg, msg, sizeof(localMsg) - 1);
    localMsg[sizeof(localMsg) - 1] = '\0';
  }

  portENTER_CRITICAL(&_mux);
  _data.phase = phase;
  _data.progressPct = pct;
  if (hasMsg) {
    memcpy(_data.statusMsg, localMsg, sizeof(_data.statusMsg));
  }
  portEXIT_CRITICAL(&_mux);
}

bool SpeedtestService::start(bool wifiConnected) {
  // IMPORTANTE: leggere stato Wi-Fi, RSSI e Heap FUORI da portENTER_CRITICAL!
  // Chiamare API driver Wi-Fi con interrupt disabilitati causa panic su ESP-IDF 5.x.
  const bool staUp = wifiConnected && (WiFi.status() == WL_CONNECTED);
  if (!staUp) {
    portENTER_CRITICAL(&_mux);
    _data.phase = ST_ERROR;
    _data.progressPct = 0;
    _data.pingMs = 0;
    _data.downloadMbps = 0.0f;
    _data.rssiDbm = 0;
    memcpy(_data.statusMsg, "Wi-Fi offline", 14);
    portEXIT_CRITICAL(&_mux);
    Serial.println("[Speedtest] Avvio annullato: Wi-Fi non connesso");
    return false;
  }

  const uint32_t freeDram  = ESP.getFreeHeap();
  const uint32_t freePsram = ESP.getFreePsram();
  const int8_t curRssi     = (int8_t)WiFi.RSSI();

  if (freeDram < MIN_FREE_HEAP) {
    portENTER_CRITICAL(&_mux);
    _data.phase = ST_ERROR;
    _data.progressPct = 0;
    memcpy(_data.statusMsg, "RAM insuff.", 12);
    portEXIT_CRITICAL(&_mux);
    Serial.printf("[Speedtest] Avvio annullato: DRAM libera insufficiente (%lu B)\n",
                  (unsigned long)freeDram);
    return false;
  }

  bool alreadyRunning = false;
  portENTER_CRITICAL(&_mux);
  if (_running) {
    alreadyRunning = true;
  } else {
    _running = true;
    _data.phase = ST_PING;
    _data.progressPct = 5;
    _data.pingMs = 0;
    _data.downloadMbps = 0.0f;
    _data.rssiDbm = curRssi;
    memcpy(_data.statusMsg, "Misura ping...", 15);
  }
  portEXIT_CRITICAL(&_mux);

  if (alreadyRunning) {
    return false;
  }

  Serial.printf("[Speedtest] Avvio | FreeDRAM=%lu B | MinDRAM=%lu B | FreePSRAM=%lu B | RSSI=%d dBm\n",
                (unsigned long)freeDram,
                (unsigned long)ESP.getMinFreeHeap(),
                (unsigned long)freePsram,
                (int)curRssi);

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
    memcpy(_data.statusMsg, "Err task RTOS", 14);
    portEXIT_CRITICAL(&_mux);
    Serial.println("[Speedtest] ERRORE: xTaskCreatePinnedToCore fallito");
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

static bool consumeHttpStream(HTTPClient& http, uint8_t* chunkBuf, size_t chunkCap,
                              uint32_t targetBytes, uint32_t& outBytes, uint32_t& outMs,
                              void (*onPct)(void*, uint8_t), void* ctx) {
  WiFiClient* stream = http.getStreamPtr();
  if (!stream || !chunkBuf || chunkCap == 0) return false;
  stream->setTimeout(1500);

  uint32_t totalRead = 0;
  uint8_t lastReportedPct = 20;
  unsigned long lastReportMs = millis();
  const unsigned long tStart = lastReportMs;
  unsigned long lastDataMs = tStart;

  while (totalRead < targetBytes) {
    if (WiFi.status() != WL_CONNECTED) break;

    const unsigned long now = millis();
    if ((now - tStart) >= 8500UL || (now - lastDataMs) >= 2800UL) {
      Serial.printf("[Speedtest] Timeout lettura stream a %lu B (dt=%lu ms)\n",
                    (unsigned long)totalRead, (unsigned long)(now - tStart));
      break;
    }

    const int avail = stream->available();
    if (avail > 0) {
      const size_t remaining = (size_t)(targetBytes - totalRead);
      size_t toRead = (size_t)avail;
      if (toRead > chunkCap) toRead = chunkCap;
      if (toRead > remaining) toRead = remaining;

      const int n = stream->read(chunkBuf, toRead);
      if (n > 0) {
        totalRead += (uint32_t)n;
        lastDataMs = now;
        if (onPct && (now - lastReportMs >= 110UL)) {
          uint8_t pct = (uint8_t)(20U + ((uint64_t)totalRead * 80ULL) / targetBytes);
          if (pct > 99) pct = 99;
          if (pct >= lastReportedPct + 4) {
            lastReportedPct = pct;
            lastReportMs = now;
            onPct(ctx, pct);
          }
        }
      } else if (n < 0) {
        break;
      }
      vTaskDelay(1);
    } else {
      if (!http.connected()) break;
      vTaskDelay(pdMS_TO_TICKS(4));
    }
  }

  outMs = millis() - tStart;
  outBytes = totalRead;
  return (totalRead >= 16384UL && outMs > 0UL);
}

static bool downloadPlainHttpHost(const char* host, const char* uri,
                                  uint8_t* chunkBuf, size_t chunkCap,
                                  uint32_t targetBytes, uint32_t& outBytes, uint32_t& outMs,
                                  void (*onPct)(void*, uint8_t), void* ctx) {
  if (!host || !uri || WiFi.status() != WL_CONNECTED) return false;

  Serial.printf("[Speedtest] Connessione HTTP -> http://%s%s\n", host, uri);

  WiFiClient plainClient;
  plainClient.setTimeout(3000);

  HTTPClient http;
  http.useHTTP10(true);
  http.setReuse(false);
  http.setConnectTimeout(4000);
  http.setTimeout(4000);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);

  bool ok = false;
  if (http.begin(plainClient, host, 80, uri, false)) {
    const int code = http.GET();
    Serial.printf("[Speedtest] Risposta HTTP %s -> code=%d\n", host, code);
    if (code == HTTP_CODE_OK || code == HTTP_CODE_PARTIAL_CONTENT) {
      ok = consumeHttpStream(http, chunkBuf, chunkCap, targetBytes, outBytes, outMs, onPct, ctx);
    }
    http.end();
  } else {
    Serial.printf("[Speedtest] http.begin fallito per %s\n", host);
  }
  plainClient.stop();
  return ok;
}

void SpeedtestService::runTest() {
  // Alloca buffer chunk da 4 KB in OPI PSRAM (8 MB su N16R8), fallback su buffer statico DRAM
  uint8_t* psramChunk = static_cast<uint8_t*>(
      heap_caps_malloc(PSRAM_CHUNK_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  uint8_t* activeBuf  = psramChunk ? psramChunk : s_fallbackChunkBuf;
  const size_t bufCap = psramChunk ? PSRAM_CHUNK_SIZE : sizeof(s_fallbackChunkBuf);

  Serial.printf("[Speedtest] Buffer chunk: %u B in %s\n",
                (unsigned)bufCap, psramChunk ? "OPI PSRAM" : "DRAM statica");

  // 1. Misura Ping tramite connessione TCP diretta a 1.1.1.1:80 (zero allocazioni DNS)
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
    }
    c.stop();
    setProgress(ST_PING, (uint8_t)(8 + i * 4), "Misura ping...");
    vTaskDelay(pdMS_TO_TICKS(30));
  }

  const uint16_t avgPing = (pingOk > 0) ? (uint16_t)(pingSum / pingOk) : 0;
  const bool stillConnected = (WiFi.status() == WL_CONNECTED);
  const int8_t sampledRssi  = stillConnected ? (int8_t)WiFi.RSSI() : 0;

  Serial.printf("[Speedtest] Ping medio: %u ms (%u/3 ok) | RSSI=%d dBm\n",
                (unsigned)avgPing, (unsigned)pingOk, (int)sampledRssi);

  portENTER_CRITICAL(&_mux);
  _data.pingMs  = avgPing;
  _data.rssiDbm = sampledRssi;
  portEXIT_CRITICAL(&_mux);

  if (!stillConnected) {
    if (psramChunk) free(psramChunk);
    portENTER_CRITICAL(&_mux);
    _data.phase = ST_ERROR;
    _data.progressPct = 0;
    memcpy(_data.statusMsg, "Wi-Fi perso", 12);
    _running = false;
    portEXIT_CRITICAL(&_mux);
    Serial.println("[Speedtest] Interrotto: Wi-Fi disconnesso dopo il ping");
    return;
  }

  // 2. Misura Download su endpoint HTTP leggeri
  setProgress(ST_DOWNLOAD, 20, "Download...");

  auto cbPct = [](void* ctx, uint8_t pct) {
    SpeedtestService* s = static_cast<SpeedtestService*>(ctx);
    if (s) s->setProgress(ST_DOWNLOAD, pct, nullptr);
  };

  char cfUri[48];
  snprintf(cfUri, sizeof(cfUri), "/__down?bytes=%lu", (unsigned long)TEST_BYTES);

  uint32_t gotBytes = 0;
  uint32_t elapsedMs = 0;
  bool ok = downloadPlainHttpHost("speed.cloudflare.com", cfUri,
                                  activeBuf, bufCap, TEST_BYTES,
                                  gotBytes, elapsedMs, cbPct, this);

  if (!ok && WiFi.status() == WL_CONNECTED) {
    setProgress(ST_DOWNLOAD, 20, "Server backup...");
    vTaskDelay(pdMS_TO_TICKS(40));
    gotBytes = 0;
    elapsedMs = 0;
    ok = downloadPlainHttpHost("cachefly.cachefly.net", "/1mb.test",
                               activeBuf, bufCap, TEST_BYTES,
                               gotBytes, elapsedMs, cbPct, this);
  }

  if (psramChunk) {
    free(psramChunk);
    psramChunk = nullptr;
  }

  const bool endWifiOk = (WiFi.status() == WL_CONNECTED);
  const float mbps = (ok && elapsedMs > 0)
                         ? (((float)gotBytes * 8.0f) / ((float)elapsedMs * 1000.0f))
                         : 0.0f;

  portENTER_CRITICAL(&_mux);
  if (ok && elapsedMs > 0) {
    _data.downloadMbps = mbps;
    _data.progressPct  = 100;
    _data.phase        = ST_DONE;
    memcpy(_data.statusMsg, "Completato", 11);
  } else {
    _data.phase       = ST_ERROR;
    _data.progressPct = 0;
    const char* errTxt = endWifiOk ? "Timeout server" : "Wi-Fi offline";
    strncpy(_data.statusMsg, errTxt, sizeof(_data.statusMsg) - 1);
    _data.statusMsg[sizeof(_data.statusMsg) - 1] = '\0';
  }
  _running = false;
  portEXIT_CRITICAL(&_mux);

  const UBaseType_t hwmWords = uxTaskGetStackHighWaterMark(nullptr);
  Serial.printf("[Speedtest] Fine | ok=%d | %lu B in %lu ms -> %.2f Mbps | FreeDRAM=%lu B | StackFree=%u B\n",
                (int)ok,
                (unsigned long)gotBytes,
                (unsigned long)elapsedMs,
                mbps,
                (unsigned long)ESP.getFreeHeap(),
                (unsigned)(hwmWords * sizeof(StackType_t)));
}
