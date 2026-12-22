#include "ota_service.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <Update.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_heap_caps.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void sanitizeNotesUtf8ToAscii(const char* src, char* dst, size_t dstCap) {
  if (!dst || dstCap == 0) return;
  dst[0] = '\0';
  if (!src) return;

  size_t out = 0;
  const uint8_t* p = reinterpret_cast<const uint8_t*>(src);
  while (*p && (out + 1) < dstCap) {
    const uint8_t c = *p;
    if (c == '\r' || c == '\n' || c == '\t') {
      if (out > 0 && dst[out - 1] != ' ') {
        dst[out++] = ' ';
      }
      p++;
    } else if (c >= 0x20 && c <= 0x7E) {
      dst[out++] = (char)c;
      p++;
    } else if (c == 0xC3 && p[1] != 0) {
      const uint8_t c2 = p[1];
      char mapped = 0;
      switch (c2) {
        case 0x80: case 0x81: case 0x82: case 0x84: mapped = 'A'; break;
        case 0x88: case 0x89: case 0x8A: case 0x8B: mapped = 'E'; break;
        case 0x8C: case 0x8D: case 0x8E: case 0x8F: mapped = 'I'; break;
        case 0x92: case 0x93: case 0x94: case 0x96: mapped = 'O'; break;
        case 0x99: case 0x9A: case 0x9B: case 0x9C: mapped = 'U'; break;
        case 0xA0: case 0xA1: case 0xA2: case 0xA4: mapped = 'a'; break;
        case 0xA8: case 0xA9: case 0xAA: case 0xAB: mapped = 'e'; break;
        case 0xAC: case 0xAD: case 0xAE: case 0xAF: mapped = 'i'; break;
        case 0xB2: case 0xB3: case 0xB4: case 0xB6: mapped = 'o'; break;
        case 0xB9: case 0xBA: case 0xBB: case 0xBC: mapped = 'u'; break;
        default: mapped = 0; break;
      }
      if (mapped != 0) dst[out++] = mapped;
      p += 2;
    } else if (c == 0xE2 && p[1] == 0x80 && p[2] != 0) {
      const uint8_t c3 = p[2];
      if (c3 == 0x98 || c3 == 0x99) dst[out++] = '\'';
      else if (c3 == 0x9C || c3 == 0x9D) dst[out++] = '"';
      else if (c3 == 0x93 || c3 == 0x94) dst[out++] = '-';
      p += 3;
    } else if ((c & 0xE0) == 0xC0 && p[1] != 0) {
      p += 2;
    } else if ((c & 0xF0) == 0xE0 && p[1] != 0 && p[2] != 0) {
      p += 3;
    } else if ((c & 0xF8) == 0xF0 && p[1] != 0 && p[2] != 0 && p[3] != 0) {
      p += 4;
    } else {
      p++;
    }
  }
  while (out > 0 && dst[out - 1] == ' ') out--;
  dst[out] = '\0';
}

static void buildOtaWorkerUrl(const char* path, char* outUrl, size_t cap) {
  if (!outUrl || cap == 0) return;
  outUrl[0] = '\0';
  const char* base = CALENDAR_BRIDGE_URL;
  size_t baseLen = strlen(base);
  while (baseLen > 0 && base[baseLen - 1] == '/') {
    baseLen--;
  }
  snprintf(outUrl, cap, "%.*s%s", (int)baseLen, base, path);
}

OtaService::OtaService()
    : _mux(portMUX_INITIALIZER_UNLOCKED),
      _taskRunning(false),
      _silentCheck(false),
      _updateAvailable(false),
      _silentDoneEvent(false),
      _silentDoneFailed(false),
      _restartPending(false),
      _restartAtMs(0) {
  memset(&_data, 0, sizeof(_data));
  _data.configured = isConfigured();
  _data.state = OTA_IDLE;
}

bool OtaService::isConfigured() {
  return CALENDAR_CLOUD_ENABLED != 0;
}

const char* OtaService::stateName(OtaState st) {
  switch (st) {
    case OTA_IDLE:        return "idle";
    case OTA_CHECKING:    return "checking";
    case OTA_UP_TO_DATE:  return "up_to_date";
    case OTA_AVAILABLE:   return "available";
    case OTA_DOWNLOADING: return "downloading";
    case OTA_SUCCESS:     return "success";
    case OTA_ERROR:       return "error";
    default:              return "idle";
  }
}

void OtaService::begin() {
  portENTER_CRITICAL(&_mux);
  _data.configured = isConfigured();
  portEXIT_CRITICAL(&_mux);
}

void OtaService::update(unsigned long now) {
  bool doRestart = false;
  portENTER_CRITICAL(&_mux);
  if (_restartPending && (now - _restartAtMs >= 1500UL)) {
    _restartPending = false;
    doRestart = true;
  }
  portEXIT_CRITICAL(&_mux);

  if (doRestart) {
    Serial.println("[OTA] Riavvio sul nuovo firmware...");
    ESP.restart();
  }
}

OtaData OtaService::getData() const {
  OtaData copy;
  portENTER_CRITICAL(&_mux);
  copy = _data;
  portEXIT_CRITICAL(&_mux);
  return copy;
}

bool OtaService::isBusy() const {
  bool b = false;
  portENTER_CRITICAL(&_mux);
  b = _taskRunning || _restartPending;
  portEXIT_CRITICAL(&_mux);
  return b;
}

bool OtaService::isDownloading() const {
  bool d = false;
  portENTER_CRITICAL(&_mux);
  d = (_data.state == OTA_DOWNLOADING || _data.state == OTA_SUCCESS || _restartPending);
  portEXIT_CRITICAL(&_mux);
  return d;
}

bool OtaService::hasUpdateAvailable() const {
  bool avail = false;
  portENTER_CRITICAL(&_mux);
  avail = _updateAvailable;
  portEXIT_CRITICAL(&_mux);
  return avail;
}

bool OtaService::consumeSilentCheckDone(bool& outFailed) {
  bool done = false;
  outFailed = false;
  portENTER_CRITICAL(&_mux);
  if (_silentDoneEvent) {
    done = true;
    outFailed = _silentDoneFailed;
    _silentDoneEvent = false;
    _silentDoneFailed = false;
  }
  portEXIT_CRITICAL(&_mux);
  return done;
}

void OtaService::setError(const char* msg) {
  char buf[32];
  strncpy(buf, msg ? msg : "Errore OTA", sizeof(buf) - 1);
  buf[sizeof(buf) - 1] = '\0';
  portENTER_CRITICAL(&_mux);
  _data.state = OTA_ERROR;
  _data.progress = 0;
  memcpy(_data.lastError, buf, sizeof(_data.lastError));
  portEXIT_CRITICAL(&_mux);
}

bool OtaService::requestCheck(bool wifiConnected, bool apMode, bool networkBusy, bool silent) {
  if (!isConfigured()) {
    if (!silent) setError("NO_CLOUD");
    return false;
  }
  if (!wifiConnected || apMode || WiFi.status() != WL_CONNECTED) {
    if (!silent) setError("OFFLINE");
    return false;
  }
  if (networkBusy || isBusy()) {
    if (!silent) setError("BUSY");
    return false;
  }
  if (ESP.getFreeHeap() < MIN_FREE_HEAP_CHECK) {
    if (!silent) setError("RAM insuff.");
    return false;
  }

  portENTER_CRITICAL(&_mux);
  if (_taskRunning || _restartPending) {
    portEXIT_CRITICAL(&_mux);
    return false;
  }
  _taskRunning = true;
  _silentCheck = silent;
  if (!silent) {
    _data.state = OTA_CHECKING;
    _data.progress = 0;
    _data.lastError[0] = '\0';
  }
  portEXIT_CRITICAL(&_mux);

  const BaseType_t ok = xTaskCreatePinnedToCore(
      checkTaskEntry,
      "otaCheckTask",
      CHECK_STACK_BYTES,
      this,
      1,
      nullptr,
      0 // Core 0
  );
  if (ok != pdPASS) {
    portENTER_CRITICAL(&_mux);
    _taskRunning = false;
    if (silent) {
      _silentDoneEvent = true;
      _silentDoneFailed = true;
    }
    portEXIT_CRITICAL(&_mux);
    if (!silent) setError("Err task RTOS");
    return false;
  }
  return true;
}

bool OtaService::requestInstall(bool wifiConnected, bool apMode, bool networkBusy) {
  if (!isConfigured()) {
    setError("NO_CLOUD");
    return false;
  }
  if (!wifiConnected || apMode || WiFi.status() != WL_CONNECTED) {
    setError("OFFLINE");
    return false;
  }
  if (networkBusy || isBusy()) {
    setError("BUSY");
    return false;
  }

  bool canStart = false;
  portENTER_CRITICAL(&_mux);
  if (!_taskRunning && !_restartPending &&
      _data.state == OTA_AVAILABLE && _data.downloadUrl[0] != '\0') {
    _taskRunning = true;
    _data.state = OTA_DOWNLOADING;
    _data.progress = 0;
    _data.lastError[0] = '\0';
    canStart = true;
  }
  portEXIT_CRITICAL(&_mux);

  if (!canStart) {
    setError("Nessun update");
    return false;
  }

  const BaseType_t ok = xTaskCreatePinnedToCore(
      installTaskEntry,
      "otaInstallTask",
      INSTALL_STACK_BYTES,
      this,
      1,
      nullptr,
      0 // Core 0
  );
  if (ok != pdPASS) {
    portENTER_CRITICAL(&_mux);
    _taskRunning = false;
    portEXIT_CRITICAL(&_mux);
    setError("Err task RTOS");
    return false;
  }
  return true;
}

void OtaService::checkTaskEntry(void* param) {
  OtaService* self = static_cast<OtaService*>(param);
  if (self) self->runCheck();
  vTaskDelete(nullptr);
}

void OtaService::installTaskEntry(void* param) {
  OtaService* self = static_cast<OtaService*>(param);
  if (self) self->runInstall();
  vTaskDelete(nullptr);
}

void OtaService::runCheck() {
  bool isSilent = false;
  portENTER_CRITICAL(&_mux);
  isSilent = _silentCheck;
  portEXIT_CRITICAL(&_mux);

  char url[160];
  buildOtaWorkerUrl("/api/device/update", url, sizeof(url));

  char* jsonBuf = static_cast<char*>(
      heap_caps_malloc(JSON_BUF_CAP, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!jsonBuf) {
    jsonBuf = static_cast<char*>(malloc(JSON_BUF_CAP));
  }
  if (!jsonBuf) {
    if (!isSilent) setError("RAM insuff.");
    portENTER_CRITICAL(&_mux);
    if (isSilent) {
      _silentDoneEvent = true;
      _silentDoneFailed = true;
    }
    _taskRunning = false;
    portEXIT_CRITICAL(&_mux);
    return;
  }
  jsonBuf[0] = '\0';

  WiFiClientSecure* tlsClient = new WiFiClientSecure();
  int httpCode = -1;
  size_t outLen = 0;

  if (tlsClient) {
#if CALENDAR_TLS_INSECURE
    tlsClient->setInsecure();
#else
#ifdef CALENDAR_ROOT_CA_PEM
    tlsClient->setCACert(CALENDAR_ROOT_CA_PEM);
#else
    tlsClient->setInsecure();
#endif
#endif
    tlsClient->setTimeout(9);

    HTTPClient http;
    http.useHTTP10(true);
    http.setReuse(false);
    http.setConnectTimeout(8000);
    http.setTimeout(8000);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);

    if (http.begin(*tlsClient, url)) {
      http.addHeader("X-Device-Id", CALENDAR_DEVICE_ID);
      http.addHeader("X-Device-Secret", CALENDAR_DEVICE_SECRET);
      httpCode = http.GET();

      if (httpCode == HTTP_CODE_OK) {
        WiFiClient* s = http.getStreamPtr();
        if (s) {
          s->setTimeout(2500);
          const unsigned long t0 = millis();
          while ((outLen + 1) < JSON_BUF_CAP && (millis() - t0) < 8000UL) {
            const int avail = s->available();
            if (avail > 0) {
              size_t toRead = (size_t)avail;
              if (toRead > (JSON_BUF_CAP - 1 - outLen)) toRead = JSON_BUF_CAP - 1 - outLen;
              const int n = s->read(reinterpret_cast<uint8_t*>(jsonBuf + outLen), toRead);
              if (n > 0) outLen += (size_t)n;
              vTaskDelay(1);
            } else {
              if (!http.connected()) break;
              vTaskDelay(pdMS_TO_TICKS(5));
            }
          }
          jsonBuf[outLen] = '\0';
        }
      }
      http.end();
    }
    tlsClient->stop();
    delete tlsClient;
  }

  if (httpCode == HTTP_CODE_OK && outLen > 0) {
    JsonDocument doc;
    const DeserializationError err = deserializeJson(doc, jsonBuf, outLen);
    if (!err) {
      const char* ver   = doc["version"] | "";
      const char* dlUrl = doc["url"] | "";
      const char* notes = doc["notes"] | "";

      char cleanVer[16] = {0};
      strncpy(cleanVer, ver, sizeof(cleanVer) - 1);
      char cleanUrl[256] = {0};
      strncpy(cleanUrl, dlUrl, sizeof(cleanUrl) - 1);
      char cleanNotes[160] = {0};
      sanitizeNotesUtf8ToAscii(notes, cleanNotes, sizeof(cleanNotes));

      const bool hasNewer = (cleanVer[0] != '\0') &&
                            (cleanUrl[0] != '\0') &&
                            (compareSemVer(cleanVer, FW_VERSION) > 0);

      portENTER_CRITICAL(&_mux);
      memcpy(_data.latestVersion, cleanVer, sizeof(_data.latestVersion));
      memcpy(_data.downloadUrl, cleanUrl, sizeof(_data.downloadUrl));
      memcpy(_data.releaseNotes, cleanNotes, sizeof(_data.releaseNotes));
      _data.lastError[0] = '\0';
      _data.progress = 0;
      _data.state = hasNewer ? OTA_AVAILABLE : OTA_UP_TO_DATE;
      _updateAvailable = hasNewer;
      if (isSilent) {
        _silentDoneEvent = true;
        _silentDoneFailed = false;
      }
      _taskRunning = false;
      portEXIT_CRITICAL(&_mux);

      Serial.printf("[OTA] %s OK: attuale=%s, remota=%s -> %s\n",
                    isSilent ? "Silent check" : "Check",
                    FW_VERSION, cleanVer[0] ? cleanVer : "-",
                    hasNewer ? "AVAILABLE" : "UP_TO_DATE");
      free(jsonBuf);
      return;
    } else {
      if (!isSilent) {
        setError("Errore JSON");
      } else {
        Serial.println("[OTA] Silent check: errore JSON, riprovo tra 1h");
      }
    }
  } else {
    char errBuf[32];
    if (httpCode > 0) {
      snprintf(errBuf, sizeof(errBuf), "HTTP %d", httpCode);
    } else {
      snprintf(errBuf, sizeof(errBuf), "Errore rete (%d)", httpCode);
    }
    if (!isSilent) {
      setError(errBuf);
      Serial.printf("[OTA] Check fallito: %s\n", errBuf);
    } else {
      Serial.printf("[OTA] Silent check fallito (%s), riprovo tra 1h\n", errBuf);
    }
  }

  free(jsonBuf);
  portENTER_CRITICAL(&_mux);
  if (isSilent) {
    // Non sporcare SUB_OTA con OTA_ERROR e preserva eventuale updateAvailable già confermato
    if (!_updateAvailable && _data.state != OTA_AVAILABLE) {
      _data.state = OTA_IDLE;
    }
    _silentDoneEvent = true;
    _silentDoneFailed = true;
  }
  _taskRunning = false;
  portEXIT_CRITICAL(&_mux);
}

void OtaService::runInstall() {
  char dlUrl[256];
  portENTER_CRITICAL(&_mux);
  memcpy(dlUrl, _data.downloadUrl, sizeof(dlUrl));
  portEXIT_CRITICAL(&_mux);
  dlUrl[sizeof(dlUrl) - 1] = '\0';

  if (dlUrl[0] == '\0' ||
      (strncmp(dlUrl, "https://", 8) != 0 && strncmp(dlUrl, "http://", 7) != 0)) {
    setError("URL non valido");
    portENTER_CRITICAL(&_mux);
    _taskRunning = false;
    portEXIT_CRITICAL(&_mux);
    return;
  }

  uint8_t* chunkBuf = static_cast<uint8_t*>(
      heap_caps_malloc(CHUNK_BUF_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!chunkBuf) {
    chunkBuf = static_cast<uint8_t*>(malloc(CHUNK_BUF_SIZE));
  }
  if (!chunkBuf) {
    setError("RAM insuff.");
    portENTER_CRITICAL(&_mux);
    _taskRunning = false;
    portEXIT_CRITICAL(&_mux);
    return;
  }

  const bool isHttps = (strncmp(dlUrl, "https://", 8) == 0);
  WiFiClientSecure* tlsClient = isHttps ? new WiFiClientSecure() : nullptr;
  WiFiClient* plainClient = isHttps ? nullptr : new WiFiClient();

  if (isHttps && !tlsClient) {
    free(chunkBuf);
    setError("RAM TLS insuff.");
    portENTER_CRITICAL(&_mux);
    _taskRunning = false;
    portEXIT_CRITICAL(&_mux);
    return;
  }
  if (!isHttps && !plainClient) {
    free(chunkBuf);
    setError("RAM insuff.");
    portENTER_CRITICAL(&_mux);
    _taskRunning = false;
    portEXIT_CRITICAL(&_mux);
    return;
  }

  if (tlsClient) {
#if CALENDAR_TLS_INSECURE
    tlsClient->setInsecure();
#else
#ifdef CALENDAR_ROOT_CA_PEM
    tlsClient->setCACert(CALENDAR_ROOT_CA_PEM);
#else
    tlsClient->setInsecure();
#endif
#endif
    tlsClient->setTimeout(21);
  } else if (plainClient) {
    plainClient->setTimeout(21000);
  }

  HTTPClient http;
  http.setReuse(false);
  http.setConnectTimeout(15000);
  http.setTimeout(20000);
  // Mantiene supporto redirect HTTPS + margine 20s per primo hop proxy Worker -> GitHub privato
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setRedirectLimit(5);

  const char* bridgeBase = CALENDAR_BRIDGE_URL;
  size_t bridgeLen = strlen(bridgeBase);
  while (bridgeLen > 0 && bridgeBase[bridgeLen - 1] == '/') {
    bridgeLen--;
  }
  const bool isWorkerProxy = (bridgeLen > 0) &&
                             (strncmp(dlUrl, bridgeBase, bridgeLen) == 0) &&
                             (dlUrl[bridgeLen] == '/' || dlUrl[bridgeLen] == '\0');

  const bool begun = isHttps ? http.begin(*tlsClient, dlUrl) : http.begin(*plainClient, dlUrl);
  bool success = false;
  char failMsg[32] = "Errore download";

  if (!begun) {
    strncpy(failMsg, "Connessione err", sizeof(failMsg) - 1);
  } else {
    // Invia header di autenticazione dispositivo SOLO se il download passa dal nostro Worker proxy
    if (isWorkerProxy) {
      http.addHeader("X-Device-Id", CALENDAR_DEVICE_ID);
      http.addHeader("X-Device-Secret", CALENDAR_DEVICE_SECRET);
    }
    Serial.println("[OTA] Avvio download firmware remoto...");
    const int code = http.GET();
    if (code != HTTP_CODE_OK) {
      if (code > 0) snprintf(failMsg, sizeof(failMsg), "HTTP %d", code);
      else snprintf(failMsg, sizeof(failMsg), "Err rete (%d)", code);
    } else {
      const int contentLen = http.getSize();
      const uint32_t maxSpace = ESP.getFreeSketchSpace();
      if (contentLen <= 0) {
        strncpy(failMsg, "Dim. sconosciuta", sizeof(failMsg) - 1);
      } else if ((uint32_t)contentLen > maxSpace) {
        strncpy(failMsg, "Spazio insuff.", sizeof(failMsg) - 1);
      } else if (!Update.begin((size_t)contentLen, U_FLASH)) {
        strncpy(failMsg, "Errore flash", sizeof(failMsg) - 1);
      } else {
        WiFiClient* stream = http.getStreamPtr();
        size_t written = 0;
        const size_t total = (size_t)contentLen;
        uint8_t lastPct = 0;
        unsigned long lastDataMs = millis();
        bool aborted = false;

        while (written < total) {
          if (WiFi.status() != WL_CONNECTED) {
            strncpy(failMsg, "Wi-Fi perso", sizeof(failMsg) - 1);
            aborted = true;
            break;
          }
          if (millis() - lastDataMs >= 20000UL) {
            strncpy(failMsg, "Timeout stream", sizeof(failMsg) - 1);
            aborted = true;
            break;
          }

          const int avail = stream ? stream->available() : 0;
          if (avail > 0) {
            size_t toRead = (size_t)avail;
            if (toRead > CHUNK_BUF_SIZE) toRead = CHUNK_BUF_SIZE;
            if (toRead > (total - written)) toRead = total - written;
            const int n = stream->read(chunkBuf, toRead);
            if (n > 0) {
              const size_t w = Update.write(chunkBuf, (size_t)n);
              if (w != (size_t)n) {
                strncpy(failMsg, "Errore flash", sizeof(failMsg) - 1);
                aborted = true;
                break;
              }
              written += w;
              lastDataMs = millis();
              const uint8_t pct = (uint8_t)(((uint64_t)written * 100ULL) / (uint64_t)total);
              if (pct != lastPct) {
                lastPct = pct;
                portENTER_CRITICAL(&_mux);
                _data.progress = pct;
                portEXIT_CRITICAL(&_mux);
              }
            } else if (n < 0) {
              strncpy(failMsg, "Stream interrotto", sizeof(failMsg) - 1);
              aborted = true;
              break;
            }
            vTaskDelay(1);
          } else {
            if (!http.connected()) {
              strncpy(failMsg, "Connessione chiusa", sizeof(failMsg) - 1);
              aborted = true;
              break;
            }
            vTaskDelay(pdMS_TO_TICKS(5));
          }
        }

        if (!aborted && written == total && Update.end(true) && Update.isFinished()) {
          success = true;
          Serial.printf("[OTA] Flash completato: %u B scritti!\n", (unsigned)written);
        } else {
          Update.abort();
          if (!aborted) {
            strncpy(failMsg, "Errore checksum", sizeof(failMsg) - 1);
          }
          Serial.printf("[OTA] Installazione fallita: %s (scritti=%u/%u)\n",
                        failMsg, (unsigned)written, (unsigned)total);
        }
      }
    }
    http.end();
  }

  if (tlsClient) {
    tlsClient->stop();
    delete tlsClient;
  }
  if (plainClient) {
    plainClient->stop();
    delete plainClient;
  }
  free(chunkBuf);

  const unsigned long doneMs = millis();
  portENTER_CRITICAL(&_mux);
  if (success) {
    _data.state = OTA_SUCCESS;
    _data.progress = 100;
    _data.lastError[0] = '\0';
    _restartPending = true;
    _restartAtMs = doneMs;
  } else {
    _data.state = OTA_ERROR;
    _data.progress = 0;
    strncpy(_data.lastError, failMsg, sizeof(_data.lastError) - 1);
    _data.lastError[sizeof(_data.lastError) - 1] = '\0';
  }
  _taskRunning = false;
  portEXIT_CRITICAL(&_mux);
}
