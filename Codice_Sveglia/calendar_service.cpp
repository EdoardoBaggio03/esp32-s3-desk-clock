#include "calendar_service.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_heap_caps.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

// Normalizza testo UTF-8 in ASCII stampabile pulito (0x20..0x7E) per font Adafruit_GFX 7-bit,
// convertendo le vocali accentate italiane e la punteggiatura tipografica comune.
static void sanitizeUtf8ToAscii(const char* src, char* dst, size_t dstCap) {
  if (!dst || dstCap == 0) return;
  dst[0] = '\0';
  if (!src) return;

  size_t out = 0;
  const uint8_t* p = reinterpret_cast<const uint8_t*>(src);
  while (*p && (out + 1) < dstCap) {
    const uint8_t c = *p;
    if (c >= 0x20 && c <= 0x7E) {
      dst[out++] = (char)c;
      p++;
    } else if (c == 0xC3 && p[1] != 0) {
      // Blocco Latin-1 Supplement UTF-8 (U+00C0..U+00FF)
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
      // Apostrofi / virgolette / trattini tipografici UTF-8
      const uint8_t c3 = p[2];
      if (c3 == 0x98 || c3 == 0x99) {
        dst[out++] = '\'';
      } else if (c3 == 0x9C || c3 == 0x9D) {
        dst[out++] = '"';
      } else if (c3 == 0x93 || c3 == 0x94) {
        dst[out++] = '-';
      }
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
  // Rimuovi eventuali spazi iniziali residui (es. se il titolo iniziava con un'emoji)
  size_t trim = 0;
  while (trim < out && dst[trim] == ' ') trim++;
  if (trim > 0 && trim <= out) {
    memmove(dst, dst + trim, out - trim);
    out -= trim;
  }
  dst[out] = '\0';
}

static uint32_t parseIsoDateKey(const char* iso) {
  if (!iso || strlen(iso) < 10) return 0;
  if (iso[4] != '-' || iso[7] != '-') return 0;
  const uint32_t y = (uint32_t)(iso[0] - '0') * 1000U + (uint32_t)(iso[1] - '0') * 100U +
                     (uint32_t)(iso[2] - '0') * 10U   + (uint32_t)(iso[3] - '0');
  const uint32_t m = (uint32_t)(iso[5] - '0') * 10U   + (uint32_t)(iso[6] - '0');
  const uint32_t d = (uint32_t)(iso[8] - '0') * 10U   + (uint32_t)(iso[9] - '0');
  if (m < 1U || m > 12U || d < 1U || d > 31U) return 0;
  return y * 10000U + m * 100U + d;
}

static void buildBridgeEndpointUrl(const char* path, char* outUrl, size_t cap) {
  if (!outUrl || cap == 0) return;
  outUrl[0] = '\0';
  const char* base = CALENDAR_BRIDGE_URL;
  size_t baseLen = strlen(base);
  while (baseLen > 0 && base[baseLen - 1] == '/') {
    baseLen--;
  }
  snprintf(outUrl, cap, "%.*s%s", (int)baseLen, base, path);
}

CalendarService::CalendarService()
    : _mux(portMUX_INITIALIZER_UNLOCKED),
      _taskRunning(false),
      _activeReq(REQ_NONE),
      _refreshRequested(false),
      _pairRequested(false),
      _unpairPending(false),
      _unpairClearedEvent(false),
      _hasFetchedOnce(false),
      _failCount(0),
      _lastCalPollMs(0),
      _lastUnpairTryMs(0),
      _webPairFastActive(false),
      _webPairFastStartMs(0) {
  memset(&_data, 0, sizeof(_data));
  _data.configured = isConfigured();
}

bool CalendarService::isConfigured() {
  return CALENDAR_CLOUD_ENABLED != 0;
}

const char* CalendarService::deviceId() {
  return isConfigured() ? CALENDAR_DEVICE_ID : "non-configurato";
}

void CalendarService::begin(bool initialUnpairPending) {
  portENTER_CRITICAL(&_mux);
  _data.configured = isConfigured();
  if (initialUnpairPending) {
    if (isConfigured()) {
      _unpairPending      = true;
      _data.unpairPending = true;
      _data.paired        = false;
      _data.eventCount    = 0;
      memset(_data.events, 0, sizeof(_data.events));
    } else {
      _unpairPending       = false;
      _data.unpairPending  = false;
      _unpairClearedEvent  = true;
    }
  }
  portEXIT_CRITICAL(&_mux);
  if (isConfigured() && !_unpairPending) {
    _refreshRequested = true;
  }
}

void CalendarService::setUnpairPending(bool pending) {
  portENTER_CRITICAL(&_mux);
  if (pending && !isConfigured()) {
    _unpairPending      = false;
    _data.unpairPending = false;
    _unpairClearedEvent = true;
  } else {
    _unpairPending      = pending;
    _data.unpairPending = pending;
    if (pending) {
      _data.paired     = false;
      _data.justPaired = false;
      _data.eventCount = 0;
      memset(_data.events, 0, sizeof(_data.events));
      memset(&_data.pair, 0, sizeof(_data.pair));
    }
  }
  portEXIT_CRITICAL(&_mux);
}

bool CalendarService::consumeUnpairPendingCleared() {
  bool cleared = false;
  portENTER_CRITICAL(&_mux);
  cleared = _unpairClearedEvent;
  _unpairClearedEvent = false;
  portEXIT_CRITICAL(&_mux);
  return cleared;
}

void CalendarService::requestRefresh() {
  if (!isConfigured()) return;
  _refreshRequested = true;
}

void CalendarService::requestPairStart() {
  if (!isConfigured()) return;
  const unsigned long nowMs = millis();
  portENTER_CRITICAL(&_mux);
  _data.justPaired = false;
  _data.pair.expired = false;
  _data.pair.error[0] = '\0';
  portEXIT_CRITICAL(&_mux);
  _pairRequested = true;
  _webPairFastActive = true;
  _webPairFastStartMs = nowMs; // Poll rapido per 2 min anche da WebApp
}

void CalendarService::clearJustPaired() {
  portENTER_CRITICAL(&_mux);
  _data.justPaired = false;
  portEXIT_CRITICAL(&_mux);
}

CalendarData CalendarService::getData() const {
  CalendarData copy;
  portENTER_CRITICAL(&_mux);
  copy = _data;
  portEXIT_CRITICAL(&_mux);
  return copy;
}

bool CalendarService::isBusy() const {
  bool running = false;
  portENTER_CRITICAL(&_mux);
  running = _taskRunning;
  portEXIT_CRITICAL(&_mux);
  return running;
}

uint32_t CalendarService::currentPollIntervalMs(bool pairingFastMode) const {
  if (pairingFastMode) {
    return POLL_FAST_PAIR_MS;
  }
  switch (_failCount) {
    case 0:  return POLL_NORMAL_MS;     // 300 s (5 min)
    case 1:  return 30UL * 1000UL;      // 30 s
    case 2:  return 60UL * 1000UL;      // 60 s
    case 3:  return 180UL * 1000UL;     // 180 s
    default: return POLL_NORMAL_MS;     // 300 s
  }
}

uint32_t CalendarService::currentUnpairRetryMs() const {
  switch (_failCount) {
    case 0:  return 0UL;
    case 1:  return 5000UL;
    case 2:  return 15000UL;
    case 3:  return 30000UL;
    default: return 60000UL;
  }
}

void CalendarService::update(unsigned long now, bool wifiConnected, bool apMode,
                             bool hasValidTime, bool networkBusy, bool pairingScreenOpen) {
  (void)now;
  // Usa millis() fresco per evitare underflow unsigned se Core 0 ha appena scritto startedAtMs
  // pochi millisecondi dopo lo snapshot di inizio loop() su Core 1.
  const unsigned long freshNow = millis();

  // 1. Aggiorna in modo non bloccante e rollover-safe il countdown TTL del codice QR di pairing
  unsigned long lastPollSnapshot = 0;
  unsigned long lastUnpairSnapshot = 0;
  bool unpairPendingNow = false;
  portENTER_CRITICAL(&_mux);
  _data.configured = isConfigured();
  if (_unpairPending && !_data.configured) {
    _unpairPending      = false;
    _data.unpairPending = false;
    _unpairClearedEvent = true;
  }
  unpairPendingNow = _unpairPending;
  _data.unpairPending = unpairPendingNow;
  if (_data.pair.active) {
    const int32_t dtMs = (int32_t)(freshNow - _data.pair.startedAtMs);
    const unsigned long elapsedSec = (dtMs > 0) ? ((unsigned long)dtMs / 1000UL) : 0UL;
    if (elapsedSec >= (unsigned long)_data.pair.ttlSec) {
      _data.pair.active = false;
      _data.pair.expired = true;
      _data.pair.remainSec = 0;
      _data.pair.code[0] = '\0';
      _data.pair.displayCode[0] = '\0';
      _data.pair.url[0] = '\0';
    } else {
      _data.pair.remainSec = (uint16_t)((unsigned long)_data.pair.ttlSec - elapsedSec);
    }
  }
  const bool running = _taskRunning;
  const bool pairActive = _data.pair.active;
  const bool alreadyPaired = _data.paired;
  lastPollSnapshot   = _lastCalPollMs;
  lastUnpairSnapshot = _lastUnpairTryMs;
  portEXIT_CRITICAL(&_mux);

  if (!isConfigured() || running) return;
  if (!wifiConnected || apMode || networkBusy) return;

  if (_webPairFastActive && ((int32_t)(freshNow - _webPairFastStartMs) >= 120000L)) {
    _webPairFastActive = false;
  }
  const bool webFastActive = _webPairFastActive && (!alreadyPaired || pairActive);
  const bool fastPairPoll  = pairingScreenOpen || webFastActive;

  // Priorità 0 (bloccante): se calUnpairPending == true da Factory Reset offline,
  // esegui POST /api/device/calendar/disconnect PRIMA di qualsiasi GET /api/device/calendar o pairing!
  TaskReq nextReq = REQ_NONE;
  if (unpairPendingNow) {
    const uint32_t retryMs = currentUnpairRetryMs();
    const bool due = (_failCount == 0) ||
                     ((int32_t)(freshNow - lastUnpairSnapshot) >= (int32_t)retryMs);
    if (due) {
      portENTER_CRITICAL(&_mux);
      _lastUnpairTryMs = freshNow;
      portEXIT_CRITICAL(&_mux);
      nextReq = REQ_DISCONNECT;
    }
  } else if (_pairRequested) {
    // Priorità 1: richiesta generazione codice/URL QR pairing
    _pairRequested = false;
    nextReq = REQ_START_PAIR;
  } else {
    // Priorità 2: fetch eventi calendario (al boot dopo sync NTP + ogni 5 min o 5 s in pairing)
    const uint32_t interval = currentPollIntervalMs(fastPairPoll);
    const bool initialReady = (!_hasFetchedOnce) && (hasValidTime || fastPairPoll);
    const int32_t sincePoll = (int32_t)(freshNow - lastPollSnapshot);
    const bool periodicDue  = _hasFetchedOnce && (sincePoll >= (int32_t)interval);
    if (_refreshRequested || initialReady || periodicDue) {
      _refreshRequested = false;
      _hasFetchedOnce = true;
      portENTER_CRITICAL(&_mux);
      _lastCalPollMs = freshNow;
      portEXIT_CRITICAL(&_mux);
      nextReq = REQ_FETCH_CALENDAR;
    }
  }

  if (nextReq == REQ_NONE) return;

  portENTER_CRITICAL(&_mux);
  _taskRunning = true;
  _activeReq = nextReq;
  if (nextReq == REQ_START_PAIR) {
    _data.justPaired = false;
    _data.pair.loading = true;
    _data.pair.expired = false;
    _data.pair.error[0] = '\0';
  } else {
    _data.loading = true;
  }
  portEXIT_CRITICAL(&_mux);

  const BaseType_t ok = xTaskCreatePinnedToCore(
      taskEntry,
      "calTlsTask",
      TASK_STACK_BYTES,
      this,
      1,
      nullptr,
      0 // Core 0: non contende il rendering UI/encoder su Core 1
  );

  if (ok != pdPASS) {
    portENTER_CRITICAL(&_mux);
    _taskRunning = false;
    _activeReq = REQ_NONE;
    _data.loading = false;
    _data.pair.loading = false;
    strncpy(_data.lastError, "task_err", sizeof(_data.lastError) - 1);
    portEXIT_CRITICAL(&_mux);
    if (_failCount < 4) _failCount++;
  }
}

void CalendarService::taskEntry(void* param) {
  CalendarService* self = static_cast<CalendarService*>(param);
  if (self) {
    self->runTask();
  }
  vTaskDelete(nullptr);
}

// Esegue una richiesta HTTPS autenticata verso il Cloudflare Worker leggendo in buffer PSRAM
static int calendarHttpsRequest(const char* url, bool isPost,
                                char* outBuf, size_t bufCap, size_t& outLen,
                                uint32_t timeoutMs = 8000UL) {
  outLen = 0;
  if (!outBuf || bufCap < 2) return -1;
  outBuf[0] = '\0';

  if (WiFi.status() != WL_CONNECTED) {
    return -10;
  }
  if (ESP.getFreeHeap() < 56320U) {
    return -11; // Soglia sicurezza DRAM interna per handshake TLS
  }

  WiFiClientSecure* tlsClient = new WiFiClientSecure();
  if (!tlsClient) return -12;

#if CALENDAR_TLS_INSECURE
  tlsClient->setInsecure();
#else
  // Con CALENDAR_TLS_INSECURE == 0 definire CALENDAR_ROOT_CA_PEM in cloud_secrets.h
#ifdef CALENDAR_ROOT_CA_PEM
  tlsClient->setCACert(CALENDAR_ROOT_CA_PEM);
#else
  tlsClient->setInsecure();
#endif
#endif

  const uint32_t secTimeout = (timeoutMs / 1000UL) + 1UL;
  tlsClient->setTimeout(secTimeout);

  HTTPClient http;
  http.useHTTP10(true);
  http.setReuse(false);
  http.setConnectTimeout((int32_t)timeoutMs);
  http.setTimeout((uint16_t)(timeoutMs > 60000UL ? 60000UL : timeoutMs));
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);

  int httpCode = -1;
  if (http.begin(*tlsClient, url)) {
    // Header di autenticazione dispositivo obbligatori (mai stampati su Serial)
    http.addHeader("X-Device-Id", CALENDAR_DEVICE_ID);
    http.addHeader("X-Device-Secret", CALENDAR_DEVICE_SECRET);

    if (isPost) {
      // Body vuoto con Content-Length: 0 per evitare rifiuti HTTP 411 su Worker
      http.addHeader("Content-Length", "0");
      uint8_t emptyBody = 0;
      httpCode = http.POST(&emptyBody, 0);
    } else {
      httpCode = http.GET();
    }

    if (httpCode == HTTP_CODE_OK) {
      WiFiClient* s = http.getStreamPtr();
      if (s) {
        s->setTimeout(2500);
        const unsigned long t0 = millis();
        while ((outLen + 1) < bufCap && (millis() - t0) < timeoutMs) {
          const int avail = s->available();
          if (avail > 0) {
            size_t toRead = (size_t)avail;
            if (toRead > (bufCap - 1 - outLen)) toRead = bufCap - 1 - outLen;
            const int n = s->read(reinterpret_cast<uint8_t*>(outBuf + outLen), toRead);
            if (n > 0) outLen += (size_t)n;
            vTaskDelay(1);
          } else {
            if (!http.connected()) break;
            vTaskDelay(pdMS_TO_TICKS(5));
          }
        }
        outBuf[outLen] = '\0';
      }
    }
    http.end();
  }

  tlsClient->stop();
  delete tlsClient;
  return httpCode;
}

struct SyncDisconnectCtx {
  uint32_t timeoutMs;
  volatile bool done;
  volatile bool ok;
};

static void syncDisconnectTaskEntry(void* param) {
  SyncDisconnectCtx* ctx = static_cast<SyncDisconnectCtx*>(param);
  bool ok = false;
  if (ctx) {
    char url[160];
    buildBridgeEndpointUrl("/api/device/calendar/disconnect", url, sizeof(url));
    char respBuf[256];
    size_t respLen = 0;
    const int code = calendarHttpsRequest(url, true, respBuf, sizeof(respBuf), respLen, ctx->timeoutMs);
    if (code == HTTP_CODE_OK) {
      ok = true;
      Serial.println("[Calendar] Disconnect remoto confermato (200 OK)");
    } else {
      Serial.printf("[Calendar] Disconnect remoto fallito, code=%d\n", code);
    }
    ctx->ok = ok;
    ctx->done = true;
  }
  vTaskDelete(nullptr);
}

bool CalendarService::disconnectNow(uint32_t timeoutMs) {
  if (!isConfigured()) return true;
  if (WiFi.status() != WL_CONNECTED) return false;

  // Attende brevemente (max 1.5s) eventuale task Calendar già in volo
  const unsigned long w0 = millis();
  while (isBusy() && (millis() - w0) < 1500UL) {
    vTaskDelay(pdMS_TO_TICKS(20));
  }
  if (isBusy()) return false;

  static SyncDisconnectCtx s_discCtx;
  s_discCtx.timeoutMs = (timeoutMs >= 2000UL && timeoutMs <= 10000UL) ? timeoutMs : 5500UL;
  s_discCtx.done = false;
  s_discCtx.ok = false;

  const BaseType_t created = xTaskCreatePinnedToCore(
      syncDisconnectTaskEntry,
      "calDiscTask",
      TASK_STACK_BYTES,
      &s_discCtx,
      1,
      nullptr,
      0
  );
  if (created != pdPASS) {
    return false;
  }

  const unsigned long t0 = millis();
  const unsigned long hardWait = s_discCtx.timeoutMs + 2500UL;
  while (!s_discCtx.done && (millis() - t0) < hardWait) {
    vTaskDelay(pdMS_TO_TICKS(20));
  }

  const bool result = s_discCtx.done && s_discCtx.ok;
  if (result) {
    portENTER_CRITICAL(&_mux);
    _data.paired        = false;
    _data.justPaired    = false;
    _data.unpairPending = false;
    _data.eventCount    = 0;
    memset(_data.events, 0, sizeof(_data.events));
    memset(&_data.pair, 0, sizeof(_data.pair));
    portEXIT_CRITICAL(&_mux);
  }
  return result;
}

void CalendarService::runTask() {
  TaskReq req = REQ_NONE;
  portENTER_CRITICAL(&_mux);
  req = _activeReq;
  portEXIT_CRITICAL(&_mux);

  if (req == REQ_DISCONNECT) {
    executeDisconnect();
  } else if (req == REQ_START_PAIR) {
    executePairStart();
  } else if (req == REQ_FETCH_CALENDAR) {
    executeCalendarFetch();
  }

  portENTER_CRITICAL(&_mux);
  _data.loading = false;
  _data.pair.loading = false;
  _activeReq = REQ_NONE;
  _taskRunning = false;
  portEXIT_CRITICAL(&_mux);
}

void CalendarService::executeDisconnect() {
  char url[160];
  buildBridgeEndpointUrl("/api/device/calendar/disconnect", url, sizeof(url));

  char respBuf[256];
  size_t respLen = 0;
  const int code = calendarHttpsRequest(url, true, respBuf, sizeof(respBuf), respLen, 5500UL);

  if (code == HTTP_CODE_OK) {
    portENTER_CRITICAL(&_mux);
    _unpairPending       = false;
    _unpairClearedEvent  = true;
    _data.unpairPending  = false;
    _data.paired         = false;
    _data.justPaired     = false;
    _data.hasSynced      = true;
    _data.eventCount     = 0;
    memset(_data.events, 0, sizeof(_data.events));
    memset(&_data.pair, 0, sizeof(_data.pair));
    _data.lastError[0]   = '\0';
    portEXIT_CRITICAL(&_mux);
    _failCount = 0;
    _hasFetchedOnce = false; // Riprende il normale polling dopo la conferma
    Serial.println("[Calendar] calUnpairPending completato: calendario scollegato sul Worker (200 OK)");
  } else {
    if (_failCount < 4) _failCount++;
    portENTER_CRITICAL(&_mux);
    snprintf(_data.lastError, sizeof(_data.lastError), "unpair_%d", code);
    portEXIT_CRITICAL(&_mux);
    Serial.printf("[Calendar] Retry disconnect fallito (code=%d), riprovo tra %lus\n",
                  code, (unsigned long)(currentUnpairRetryMs() / 1000UL));
  }
}

void CalendarService::executePairStart() {
  char url[160];
  buildBridgeEndpointUrl("/api/device/pair/start", url, sizeof(url));

  char* jsonBuf = static_cast<char*>(
      heap_caps_malloc(JSON_BUF_CAP, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!jsonBuf) {
    jsonBuf = static_cast<char*>(malloc(JSON_BUF_CAP));
  }
  if (!jsonBuf) {
    portENTER_CRITICAL(&_mux);
    strncpy(_data.pair.error, "oom_buf", sizeof(_data.pair.error) - 1);
    portEXIT_CRITICAL(&_mux);
    return;
  }

  size_t payloadLen = 0;
  const int code = calendarHttpsRequest(url, true, jsonBuf, JSON_BUF_CAP, payloadLen);

  bool startedPaired = false;
  portENTER_CRITICAL(&_mux);
  startedPaired = _data.paired;
  portEXIT_CRITICAL(&_mux);

  CalendarPairState newPair;
  memset(&newPair, 0, sizeof(newPair));
  newPair.loading = false;
  newPair.expired = false;
  newPair.startedWhilePaired = startedPaired;

  if (code == HTTP_CODE_OK && payloadLen > 0) {
    JsonDocument doc;
    const DeserializationError err = deserializeJson(doc, jsonBuf, payloadLen);
    const char* pCode = doc["code"] | "";
    const char* pDisp = doc["displayCode"] | "";
    const char* pUrl  = doc["url"] | "";
    const int ttl     = doc["ttlSec"] | 900;

    if (!err && pUrl[0] != '\0' && (pDisp[0] != '\0' || pCode[0] != '\0')) {
      newPair.active = true;
      strncpy(newPair.code, pCode, sizeof(newPair.code) - 1);
      strncpy(newPair.displayCode, pDisp[0] ? pDisp : pCode, sizeof(newPair.displayCode) - 1);
      strncpy(newPair.url, pUrl, sizeof(newPair.url) - 1);
      newPair.ttlSec = (uint16_t)constrain(ttl, 30, 3600);
      newPair.remainSec = newPair.ttlSec;
      newPair.startedAtMs = millis();
      Serial.printf("[Calendar] Pairing QR avviato: code=%s ttl=%us (giaPaired=%d)\n",
                    newPair.displayCode, (unsigned)newPair.ttlSec, (int)startedPaired);
    } else {
      snprintf(newPair.error, sizeof(newPair.error), "json_err");
      Serial.println("[Calendar] Errore JSON su /pair/start");
    }
  } else if (code == -11) {
    snprintf(newPair.error, sizeof(newPair.error), "low_heap");
  } else {
    snprintf(newPair.error, sizeof(newPair.error), "http_%d", code);
    Serial.printf("[Calendar] /pair/start fallito, code=%d\n", code);
  }

  free(jsonBuf);

  const unsigned long doneMs = millis();
  portENTER_CRITICAL(&_mux);
  _data.pair = newPair;
  _lastCalPollMs = doneMs; // Avvia il prossimo poll di verifica tra 5s
  portEXIT_CRITICAL(&_mux);
}

void CalendarService::executeCalendarFetch() {
  char url[160];
  buildBridgeEndpointUrl("/api/device/calendar", url, sizeof(url));

  char* jsonBuf = static_cast<char*>(
      heap_caps_malloc(JSON_BUF_CAP, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!jsonBuf) {
    jsonBuf = static_cast<char*>(malloc(JSON_BUF_CAP));
  }
  if (!jsonBuf) {
    portENTER_CRITICAL(&_mux);
    strncpy(_data.lastError, "oom_buf", sizeof(_data.lastError) - 1);
    portEXIT_CRITICAL(&_mux);
    if (_failCount < 4) _failCount++;
    return;
  }

  size_t payloadLen = 0;
  const int code = calendarHttpsRequest(url, false, jsonBuf, JSON_BUF_CAP, payloadLen);

  // Copia lo stato attuale per preservare gli eventi validi in caso di errore transitorio
  CalendarData nextState;
  portENTER_CRITICAL(&_mux);
  nextState = _data;
  portEXIT_CRITICAL(&_mux);
  nextState.loading = false;
  nextState.configured = isConfigured();

  bool risingEdgePaired = false;

  if (code == HTTP_CODE_OK && payloadLen > 0) {
    JsonDocument doc;
    const DeserializationError err = deserializeJson(doc, jsonBuf, payloadLen);
    if (!err && doc["paired"].is<bool>()) {
      const bool hadSyncedBefore = nextState.hasSynced;
      const bool wasPaired       = nextState.paired;
      const bool nowPaired       = doc["paired"].as<bool>();
      const uint32_t srvSec      = doc["serverTime"] | 0U;
      const char* gcalErr        = doc["error"] | "";

      // Fronte di salita reale (false -> true): solo se avevamo già fatto almeno un sync con
      // paired==false OPPURE era attiva una sessione QR avviata da non-collegato.
      // Non scatta al primo boot se la sveglia era già collegata, e NON cancella mai un QR
      // generato quando paired era già true (usato per scollegare/cambiare account).
      const bool realPairTransition =
          (!wasPaired && nowPaired) &&
          (hadSyncedBefore || (nextState.pair.active && !nextState.pair.startedWhilePaired));

      if (srvSec > 0U) {
        nextState.serverTime = srvSec;
      }

      // Calcola orario locale dell'ultimo sync riuscito
      time_t refEpoch = time(nullptr);
      if (refEpoch < 1700000000 && srvSec > 1700000000U) {
        refEpoch = (time_t)srvSec;
      }
      if (refEpoch > 1700000000) {
        struct tm tmSync;
        if (localtime_r(&refEpoch, &tmSync)) {
          nextState.lastSyncHour = (uint8_t)tmSync.tm_hour;
          nextState.lastSyncMin  = (uint8_t)tmSync.tm_min;
          nextState.hasSyncTime  = true;
        }
      }

      if (!nowPaired) {
        // Non collegato: azzera eventi (se era un QR avviato da collegato e l'utente ha appena
        // scollegato l'account, aggiorna startedWhilePaired=false così eventuale nuovo link chiuderà il QR)
        nextState.paired     = false;
        nextState.justPaired = false;
        nextState.hasSynced  = true;
        nextState.eventCount = 0;
        memset(nextState.events, 0, sizeof(nextState.events));
        nextState.lastError[0] = '\0';
        _failCount = 0;
        Serial.println("[Calendar] Dispositivo non collegato (paired=false)");
      } else if (gcalErr[0] != '\0') {
        // Errore temporaneo Google (es. gcal_500): NON azzerare gli eventi precedenti validi!
        nextState.paired    = true;
        nextState.hasSynced = true;
        if (realPairTransition) {
          nextState.justPaired = true;
          risingEdgePaired     = true;
          _webPairFastActive   = false;
        }
        sanitizeUtf8ToAscii(gcalErr, nextState.lastError, sizeof(nextState.lastError));
        if (_failCount < 4) _failCount++;
        Serial.printf("[Calendar] Errore transitorio Worker: %s (eventi preservati=%u)\n",
                      nextState.lastError, (unsigned)nextState.eventCount);
      } else {
        // Collegato e risposta valida
        nextState.paired    = true;
        nextState.hasSynced = true;
        nextState.lastError[0] = '\0';
        if (realPairTransition) {
          nextState.justPaired = true;
          risingEdgePaired     = true;
          _webPairFastActive   = false;
          Serial.println("[Calendar] Pairing completato! (paired: false -> true)");
        }

        memset(nextState.events, 0, sizeof(nextState.events));
        uint8_t cnt = 0;
        JsonArrayConst arr = doc["events"].as<JsonArrayConst>();
        if (!arr.isNull()) {
          for (JsonObjectConst evObj : arr) {
            if (cnt >= CAL_MAX_EVENTS) break;
            CalendarEvent& dst = nextState.events[cnt];
            const char* rawTitle = evObj["title"] | "Evento";
            const char* rawLoc   = evObj["loc"] | "";
            const char* rawDate  = evObj["date"] | "";

            sanitizeUtf8ToAscii(rawTitle, dst.title, sizeof(dst.title));
            if (dst.title[0] == '\0') {
              strncpy(dst.title, "Evento", sizeof(dst.title) - 1);
            }
            sanitizeUtf8ToAscii(rawLoc, dst.loc, sizeof(dst.loc));
            strncpy(dst.date, rawDate, sizeof(dst.date) - 1);
            dst.date[sizeof(dst.date) - 1] = '\0';

            dst.allDay     = evObj["allDay"] | false;
            dst.startEpoch = dst.allDay ? 0U : (uint32_t)(evObj["startEpoch"] | 0U);
            dst.endEpoch   = dst.allDay ? 0U : (uint32_t)(evObj["endEpoch"] | 0U);
            cnt++;
          }
        }
        nextState.eventCount = cnt;
        _failCount = 0;
        Serial.printf("[Calendar] Sync OK: paired=true, eventi=%u, FreeHeap=%lu B\n",
                      (unsigned)cnt, (unsigned long)ESP.getFreeHeap());
      }
    } else {
      snprintf(nextState.lastError, sizeof(nextState.lastError), "json_err");
      if (_failCount < 4) _failCount++;
      Serial.println("[Calendar] Errore parsing JSON /calendar");
    }
  } else if (code == -11) {
    snprintf(nextState.lastError, sizeof(nextState.lastError), "low_heap");
    if (_failCount < 4) _failCount++;
    Serial.printf("[Calendar] Skip TLS: heap basso (%lu B)\n", (unsigned long)ESP.getFreeHeap());
  } else {
    snprintf(nextState.lastError, sizeof(nextState.lastError), "http_%d", code);
    if (_failCount < 4) _failCount++;
    Serial.printf("[Calendar] Fetch /calendar fallito, code=%d\n", code);
  }

  free(jsonBuf);

  portENTER_CRITICAL(&_mux);
  // Chiude la sessione QR SOLO sul fronte di salita reale (false -> true).
  // Se paired era già true (QR generato per scollegare/cambiare account), livePair resta intatto!
  CalendarPairState livePair = _data.pair;
  if (!nextState.paired && livePair.active && livePair.startedWhilePaired) {
    // L'utente ha appena scollegato l'account tramite il QR: se ora ricollega, il fronte false->true lo chiuderà
    livePair.startedWhilePaired = false;
  }
  _data = nextState;
  if (risingEdgePaired) {
    memset(&_data.pair, 0, sizeof(_data.pair));
  } else {
    _data.pair = livePair;
  }
  portEXIT_CRITICAL(&_mux);
}

bool CalendarService::isEventVisible(const CalendarEvent& ev, uint32_t nowEpoch) {
  if (!ev.allDay) {
    if (ev.endEpoch > 0U && nowEpoch > 1700000000U && ev.endEpoch <= nowEpoch) {
      return false; // Evento orario già concluso
    }
    return true;
  }
  // Evento allDay: confronta "YYYY-MM-DD" con la data locale odierna
  if (nowEpoch > 1700000000U) {
    const uint32_t evKey = parseIsoDateKey(ev.date);
    if (evKey > 0U) {
      time_t t = (time_t)nowEpoch;
      struct tm tmNow;
      if (localtime_r(&t, &tmNow)) {
        const uint32_t todayKey = (uint32_t)(tmNow.tm_year + 1900) * 10000U +
                                  (uint32_t)(tmNow.tm_mon + 1) * 100U +
                                  (uint32_t)tmNow.tm_mday;
        if (evKey < todayKey) return false;
      }
    }
  }
  return true;
}

uint8_t CalendarService::getVisibleEvents(const CalendarData& data, uint32_t nowEpoch,
                                          CalendarEvent* outEvents, uint8_t maxOut) {
  if (!data.paired) return 0;
  uint8_t outCnt = 0;
  const uint8_t rawCnt = (data.eventCount <= CAL_MAX_EVENTS) ? data.eventCount : CAL_MAX_EVENTS;
  for (uint8_t i = 0; i < rawCnt; ++i) {
    if (isEventVisible(data.events[i], nowEpoch)) {
      if (outEvents && outCnt < maxOut) {
        outEvents[outCnt] = data.events[i];
      }
      outCnt++;
    }
  }
  return outCnt;
}
