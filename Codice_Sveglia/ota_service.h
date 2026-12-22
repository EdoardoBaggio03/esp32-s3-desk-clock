#ifndef OTA_SERVICE_H
#define OTA_SERVICE_H

#include <Arduino.h>
#include <stdint.h>

#include "calendar_service.h"
#include "config_manager.h"

enum OtaState : uint8_t {
  OTA_IDLE        = 0,
  OTA_CHECKING    = 1,
  OTA_UP_TO_DATE  = 2,
  OTA_AVAILABLE   = 3,
  OTA_DOWNLOADING = 4,
  OTA_SUCCESS     = 5,
  OTA_ERROR       = 6
};

struct OtaData {
  bool configured;
  OtaState state;
  uint8_t progress;        // 0..100
  char latestVersion[16];
  char downloadUrl[256];
  char releaseNotes[160];  // Sanitizzata ASCII 7-bit per display TFT
  char lastError[32];
};

class OtaService {
public:
  OtaService();

  void begin();
  void update(unsigned long now);

  bool requestCheck(bool wifiConnected, bool apMode, bool networkBusy, bool silent = false);
  bool requestInstall(bool wifiConnected, bool apMode, bool networkBusy);

  OtaData getData() const;
  bool isBusy() const;
  bool isDownloading() const;
  bool hasUpdateAvailable() const;
  bool consumeSilentCheckDone(bool& outFailed);

  static bool isConfigured();
  static const char* stateName(OtaState st);

private:
  static constexpr uint32_t CHECK_STACK_BYTES   = 12288; // 12 KB su Core 0
  static constexpr uint32_t INSTALL_STACK_BYTES = 16384; // 16 KB su Core 0
  static constexpr size_t   MIN_FREE_HEAP_CHECK = 51200; // >= 50 KB DRAM libera
  static constexpr size_t   JSON_BUF_CAP        = 2048;
  static constexpr size_t   CHUNK_BUF_SIZE      = 4096;

  mutable portMUX_TYPE _mux;
  OtaData _data;
  bool _taskRunning;
  bool _silentCheck;
  bool _updateAvailable;
  bool _silentDoneEvent;
  bool _silentDoneFailed;
  bool _restartPending;
  unsigned long _restartAtMs;

  void setError(const char* msg);
  static void checkTaskEntry(void* param);
  static void installTaskEntry(void* param);
  void runCheck();
  void runInstall();
};

#endif // OTA_SERVICE_H
