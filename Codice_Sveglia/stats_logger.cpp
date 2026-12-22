#include "stats_logger.h"

#include <ArduinoJson.h>
#include <FS.h>
#include <LittleFS.h>
#include <stdio.h>
#include <string.h>

static constexpr uint32_t STATS_MAGIC = 0x44435337UL; // "DCS7"
static const char* const STATS_PATH   = "/stats7d.bin";

StatsLogger::StatsLogger()
    : _fsReady(false),
      _accumHour(-1),
      _tempSum(0.0f),
      _humSum(0.0f),
      _sampleCount(0),
      _pomoInCurrentHour(0),
      _accumEpoch(0) {
  memset(&_store, 0, sizeof(_store));
  _store.magic = STATS_MAGIC;
}

bool StatsLogger::begin() {
  _fsReady = LittleFS.begin(true);
  if (_fsReady) {
    if (!loadFromFs()) {
      memset(&_store, 0, sizeof(_store));
      _store.magic = STATS_MAGIC;
      saveToFs();
    }
  }
  return _fsReady;
}

void StatsLogger::clearAll() {
  memset(&_store, 0, sizeof(_store));
  _store.magic = STATS_MAGIC;
  _accumHour = -1;
  _tempSum = 0.0f;
  _humSum = 0.0f;
  _sampleCount = 0;
  _pomoInCurrentHour = 0;
  _accumEpoch = 0;
  if (_fsReady && LittleFS.exists(STATS_PATH)) {
    LittleFS.remove(STATS_PATH);
  }
}

bool StatsLogger::loadFromFs() {
  if (!_fsReady || !LittleFS.exists(STATS_PATH)) return false;
  File f = LittleFS.open(STATS_PATH, "r");
  if (!f) return false;
  if (f.size() != sizeof(PersistBlob)) {
    f.close();
    return false;
  }
  PersistBlob tmp;
  const size_t n = f.read(reinterpret_cast<uint8_t*>(&tmp), sizeof(PersistBlob));
  f.close();
  if (n != sizeof(PersistBlob) || tmp.magic != STATS_MAGIC ||
      tmp.head >= MAX_HOURS || tmp.count > MAX_HOURS) {
    return false;
  }
  _store = tmp;
  return true;
}

bool StatsLogger::saveToFs() {
  if (!_fsReady) return false;
  File f = LittleFS.open(STATS_PATH, "w");
  if (!f) return false;
  const size_t n = f.write(reinterpret_cast<const uint8_t*>(&_store), sizeof(PersistBlob));
  f.close();
  return (n == sizeof(PersistBlob));
}

void StatsLogger::flushCurrentHour() {
  if (_sampleCount == 0) return;

  const float avgT = _tempSum / (float)_sampleCount;
  const float avgH = _humSum / (float)_sampleCount;

  HourlyRecord rec;
  rec.epoch     = _accumEpoch;
  rec.tempX10   = (int16_t)(avgT * 10.0f + (avgT >= 0.0f ? 0.5f : -0.5f));
  int hInt      = (int)(avgH + 0.5f);
  if (hInt < 0) hInt = 0;
  if (hInt > 100) hInt = 100;
  rec.hum       = (uint8_t)hInt;
  rec.pomoCount = _pomoInCurrentHour;

  _store.hours[_store.head] = rec;
  _store.head = (uint16_t)((_store.head + 1) % MAX_HOURS);
  if (_store.count < MAX_HOURS) {
    _store.count++;
  }

  _tempSum = 0.0f;
  _humSum = 0.0f;
  _sampleCount = 0;
  _pomoInCurrentHour = 0;

  saveToFs();
}

void StatsLogger::onClimateSample(float tempC, float humPct, bool hasValidTime,
                                  time_t nowEpoch, uint8_t currentHour) {
  const int8_t hr = (int8_t)(currentHour % 24);
  if (_accumHour < 0) {
    _accumHour = hr;
    _accumEpoch = hasValidTime ? (uint32_t)nowEpoch : 0;
  } else if (hr != _accumHour) {
    // Scoccata la nuova ora -> salva la media dell'ora precedente su LittleFS (1 scrittura/ora)
    flushCurrentHour();
    _accumHour = hr;
    _accumEpoch = hasValidTime ? (uint32_t)nowEpoch : 0;
  }

  if (hasValidTime && _accumEpoch == 0) {
    _accumEpoch = (uint32_t)nowEpoch;
  }

  _tempSum += tempC;
  _humSum += humPct;
  if (_sampleCount < 60000) {
    _sampleCount++;
  }
}

uint32_t StatsLogger::makeDayKey(bool hasValidTime, uint16_t fullYear, uint8_t month1to12, uint8_t mday) {
  if (!hasValidTime || fullYear < 2024) return 1; // Bucket unico se offline senza NTP
  return (uint32_t)fullYear * 10000UL + (uint32_t)month1to12 * 100UL + (uint32_t)mday;
}

void StatsLogger::recordPomodoro(bool hasValidTime, uint16_t fullYear,
                                 uint8_t month1to12, uint8_t mday, uint8_t durationMin) {
  if (_pomoInCurrentHour < 250) {
    _pomoInCurrentHour++;
  }

  const uint32_t key = makeDayKey(hasValidTime, fullYear, month1to12, mday);

  // Cerca se il giorno esiste già negli ultimi 7 slot
  int found = -1;
  for (uint8_t i = 0; i < MAX_DAYS; i++) {
    if (_store.days[i].dayKey == key) {
      found = i;
      break;
    }
  }

  if (found >= 0) {
    _store.days[found].count++;
    _store.days[found].minutes += durationMin;
  } else {
    // Scorri a sinistra per mantenere gli ultimi 7 giorni in ordine cronologico
    for (uint8_t i = 0; i + 1 < MAX_DAYS; i++) {
      _store.days[i] = _store.days[i + 1];
    }
    _store.days[MAX_DAYS - 1].dayKey  = key;
    _store.days[MAX_DAYS - 1].count   = 1;
    _store.days[MAX_DAYS - 1].minutes = durationMin;
  }

  saveToFs();
}

StatsSummary StatsLogger::getSummary(uint32_t todayKey) const {
  StatsSummary s;
  memset(&s, 0, sizeof(s));
  s.fsMounted = _fsReady;
  s.hourlyCount = _store.count;

  for (uint8_t i = 0; i < MAX_DAYS; i++) {
    if (_store.days[i].dayKey != 0) {
      s.pomoWeek    += _store.days[i].count;
      s.pomoMinWeek += _store.days[i].minutes;
      if (_store.days[i].dayKey == todayKey) {
        s.pomoToday = _store.days[i].count;
      }
    }
  }

  if (_store.count > 0) {
    int64_t tSum = 0;
    uint32_t hSum = 0;
    for (uint16_t i = 0; i < _store.count; i++) {
      const uint16_t idx = (_store.count == MAX_HOURS)
                               ? (uint16_t)((_store.head + i) % MAX_HOURS)
                               : i;
      tSum += _store.hours[idx].tempX10;
      hSum += _store.hours[idx].hum;
    }
    s.hasClimateAvg = true;
    s.avgTemp7d = ((float)tSum / (float)_store.count) / 10.0f;
    s.avgHum7d  = (float)hSum / (float)_store.count;
  } else if (_sampleCount > 0) {
    s.hasClimateAvg = true;
    s.avgTemp7d = _tempSum / (float)_sampleCount;
    s.avgHum7d  = _humSum / (float)_sampleCount;
  }

  return s;
}

size_t StatsLogger::writeStatsJson(uint32_t todayKey, char* outBuf, size_t outCap) const {
  const StatsSummary s = getSummary(todayKey);
  JsonDocument doc;
  doc["fsMounted"]     = s.fsMounted;
  doc["pomoToday"]     = s.pomoToday;
  doc["pomoWeek"]      = s.pomoWeek;
  doc["pomoMinWeek"]   = s.pomoMinWeek;
  doc["hourlySamples"] = s.hourlyCount;
  doc["hasClimate"]    = s.hasClimateAvg;
  doc["avgTemp7d"]     = s.avgTemp7d;
  doc["avgHum7d"]      = s.avgHum7d;

  JsonArray daysArr = doc["days"].to<JsonArray>();
  for (uint8_t i = 0; i < MAX_DAYS; i++) {
    if (_store.days[i].dayKey != 0) {
      JsonObject d = daysArr.add<JsonObject>();
      d["day"] = _store.days[i].dayKey;
      d["count"] = _store.days[i].count;
      d["min"] = _store.days[i].minutes;
    }
  }

  return serializeJson(doc, outBuf, outCap);
}

void StatsLogger::streamCsv(WebServer& server) const {
  server.sendHeader("Content-Disposition", "attachment; filename=\"svegliamimo_7d.csv\"");
  server.sendHeader("Cache-Control", "no-cache");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/csv; charset=utf-8", "");

  server.sendContent("tipo,timestamp_iso,epoch_o_giorno,temp_media_c,umidita_media_pct,pomodoro_completati,minuti_focus\r\n");

  char line[128];

  // 1. Righe orarie Clima (fino a 168 ore = 7 giorni)
  const uint16_t startIdx = (_store.count == MAX_HOURS) ? _store.head : 0;
  for (uint16_t i = 0; i < _store.count; i++) {
    const uint16_t idx = (uint16_t)((startIdx + i) % MAX_HOURS);
    const HourlyRecord& r = _store.hours[idx];

    char isoBuf[24];
    if (r.epoch > 1700000000UL) {
      time_t ep = (time_t)r.epoch;
      struct tm tmv;
      localtime_r(&ep, &tmv);
      snprintf(isoBuf, sizeof(isoBuf), "%04u-%02u-%02u %02u:00",
               (unsigned)((tmv.tm_year + 1900) % 10000),
               (unsigned)((tmv.tm_mon + 1) % 100),
               (unsigned)(tmv.tm_mday % 100),
               (unsigned)(tmv.tm_hour % 100));
    } else {
      snprintf(isoBuf, sizeof(isoBuf), "ora_%u", (unsigned)(i + 1));
    }

    snprintf(line, sizeof(line), "ora,%s,%lu,%.1f,%u,%u,\r\n",
             isoBuf, (unsigned long)r.epoch, r.tempX10 / 10.0f,
             (unsigned)r.hum, (unsigned)r.pomoCount);
    server.sendContent(line);
  }

  // 2. Riepilogo giornaliero Pomodoro (ultimi 7 giorni)
  for (uint8_t i = 0; i < MAX_DAYS; i++) {
    if (_store.days[i].dayKey == 0) continue;
    const uint32_t dk = _store.days[i].dayKey;
    char dayIso[16];
    if (dk > 20000000UL) {
      snprintf(dayIso, sizeof(dayIso), "%04lu-%02lu-%02lu",
               (unsigned long)(dk / 10000UL),
               (unsigned long)((dk / 100UL) % 100UL),
               (unsigned long)(dk % 100UL));
    } else {
      snprintf(dayIso, sizeof(dayIso), "offline");
    }
    snprintf(line, sizeof(line), "giorno_pomo,%s,%lu,,,%u,%u\r\n",
             dayIso, (unsigned long)dk,
             (unsigned)_store.days[i].count,
             (unsigned)_store.days[i].minutes);
    server.sendContent(line);
  }

  // Chiude lo stream chunked
  server.sendContent("");
}
