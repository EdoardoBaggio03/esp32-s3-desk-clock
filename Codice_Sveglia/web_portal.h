#ifndef WEB_PORTAL_H
#define WEB_PORTAL_H

#include <Arduino.h>
#include <DNSServer.h>
#include <WebServer.h>
#include <stdint.h>

#include "calendar_service.h"
#include "config_manager.h"
#include "ota_service.h"
#include "speedtest_service.h"
#include "stats_logger.h"
#include "weather_service.h"

struct PortalLiveStatus {
  bool wifiConnected;
  bool apMode;
  char ipStr[20];
  char connectedSsid[33];
  int8_t wifiRssi;
  bool speedtestRunning;
  bool otaBusy;
  bool wifiSwitching;
  char wifiSwitchMsg[48];
  bool hasValidTime;
  uint32_t currentEpoch;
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
  uint8_t pomoPhase;
  uint8_t pomoCycleIdx;
  bool alarmRinging;
  bool snoozeActive;
  uint8_t snoozeHour;
  uint8_t snoozeMinute;
  bool nightActive;
  bool windDownActive;
  WeatherData weather;
  SpeedtestData speedtest;
  CalendarData calendar;
  OtaData ota;
  bool otaUpdateAvailable;
};

struct PortalChangeFlags {
  bool settingsChanged;
  bool wifiChanged;
  bool wifiSwitchRequested;
  bool weatherChanged;
  bool rotationChanged;
  bool pomoResetRequested;
  bool pomoToggleRequested;
  bool alarmStopRequested;
  bool speedtestRequested;
  bool breathStartRequested;
  bool calendarRefreshRequested;
  bool calendarPairRequested;
  bool factoryResetRequested;
  bool otaCheckRequested;
  bool otaInstallRequested;
};

class WebPortal {
public:
  WebPortal();

  void begin(AppConfig* cfg, ConfigManager* cfgMgr, StatsLogger* statsMgr);
  void startStationMode();
  void startCaptivePortal();
  void stopCaptivePortal();

  // Da chiamare nel loop() - completamente non bloccante
  void update(unsigned long now, const PortalLiveStatus& live);

  bool isApMode() const { return _apMode; }
  bool isWifiScanPending() const { return _scanPending; }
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
  bool _scanPending;
  unsigned long _scanStartMs;

  void registerRoutes();
  void handleRoot();
  void handleApiStatus();
  void handleApiWifiStatus();
  void handleApiWifiScan();
  void handleApiWifiSave();
  void handleApiWifiConnect();
  void handleApiWifiDelete();
  void handleApiCalendarStatus();
  void handleApiCalendarPair();
  void handleApiCalendarRefresh();
  void handleApiCalendarReminder();
  void handleApiFactoryReset();
  void handleApiOtaStatus();
  void handleApiOtaCheck();
  void handleApiOtaInstall();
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
