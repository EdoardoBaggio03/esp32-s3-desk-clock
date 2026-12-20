#ifndef SPEEDTEST_SERVICE_H
#define SPEEDTEST_SERVICE_H

#include <Arduino.h>
#include <stdint.h>

enum SpeedtestPhase : uint8_t {
  ST_IDLE = 0,
  ST_PING = 1,
  ST_DOWNLOAD = 2,
  ST_DONE = 3,
  ST_ERROR = 4
};

struct SpeedtestData {
  SpeedtestPhase phase;
  uint8_t progressPct;  // 0..100
  uint16_t pingMs;
  float downloadMbps;
  int8_t rssiDbm;
  char statusMsg[24];
};

class SpeedtestService {
public:
  SpeedtestService();

  bool start(bool wifiConnected);
  bool isRunning() const;
  SpeedtestData getData() const;

private:
  // 8 KB stack dedicati per HTTP leggero (senza TLS/mbedTLS) su Core 1
  static constexpr uint32_t TASK_STACK_BYTES = 8192;
  static constexpr uint32_t TEST_BYTES       = 262144; // 256 KB
  static constexpr uint32_t MIN_FREE_HEAP    = 20480;  // Guardrail anti-OOM

  mutable portMUX_TYPE _mux;
  SpeedtestData _data;
  bool _running;

  static void taskEntry(void* param);
  void runTest();
  void setProgress(SpeedtestPhase phase, uint8_t pct, const char* msg);
};

#endif // SPEEDTEST_SERVICE_H
