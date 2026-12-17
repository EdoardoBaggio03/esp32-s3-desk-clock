#ifndef WEB_PORTAL_H
#define WEB_PORTAL_H

#include <Arduino.h>
#include <DNSServer.h>
#include <WebServer.h>
#include <stdint.h>

#include "config_manager.h"
#include "speedtest_service.h"
#include "stats_logger.h"
#include "weather_service.h"

struct PortalLiveStatus {
  bool wifiConnected;
  bool apMode;
  char ipStr[20];
  bool hasValidTime;
  uint16_t fullYear;
  uint8_t month1to12;
  uint8_t mday;
  uint8_t hour;
  uint8_t minute;
  float tempC;
  float humPct;
  bool sensorValid;
  int pomoSecondsLeft;
  bool pomoRunning;
  bool alarmRinging;
  bool nightActive;
  bool windDownActive;
  WeatherData weather;
  SpeedtestData speedtest;
};

struct PortalChangeFlags {
  bool settingsChanged;
  bool wifiChanged;
  bool weatherChanged;
  bool rotationChanged;
  bool pomoResetRequested;
  bool pomoToggleRequested;
  bool alarmStopRequested;
  bool speedtestRequested;
  bool breathStartRequested;
};

class WebPortal {
public:
  WebPortal();

  void begin(AppConfig* cfg, ConfigManager* cfgMgr, StatsLogger* statsMgr);
  void startStationMode();
  void startCaptivePortal();

  // Da chiamare nel loop() - completamente non bloccante
  void update(unsigned long now, const PortalLiveStatus& live);

  bool isApMode() const { return _apMode; }
  PortalChangeFlags consumeChanges();

private:
  WebServer _server;
  DNSServer _dns;
  AppConfig* _cfg;
  ConfigManager* _cfgMgr;
  StatsLogger* _statsMgr;
  PortalLiveStatus _live;
  PortalChangeFlags _flags;
  bool _apMode;
  bool _started;
  bool _rebootPending;
  unsigned long _rebootAtMs;
  bool _otaError;

  void registerRoutes();
  void handleRoot();
  void handleApiStatus();
  void handleApiSettings();
  void handleApiAction();
  void handleApiStats();
  void handleApiStatsCsv();
  void handleApiBackup();
  void handleApiRestore();
  void handleUpdatePage();
  void handleUpdateDone();
  void handleUpdateUpload();
  void handleNotFound();
};

#endif // WEB_PORTAL_H
