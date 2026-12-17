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
  // 16 KB stack per evitare qualsiasi stack overflow durante handshake TLS su ESP-IDF 5.x
  static constexpr uint32_t TASK_STACK_BYTES = 16384;
  static constexpr uint32_t TEST_BYTES       = 524288; // 512 KB

  mutable portMUX_TYPE _mux;
  SpeedtestData _data;
  bool _running;

  static void taskEntry(void* param);
  void runTest();
  void setProgress(SpeedtestPhase phase, uint8_t pct, const char* msg);
};

#endif // SPEEDTEST_SERVICE_H
