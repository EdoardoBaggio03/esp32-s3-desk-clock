#ifndef WEBHOOK_SERVICE_H
#define WEBHOOK_SERVICE_H

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <stdint.h>

class WebhookService {
public:
  WebhookService();

  void begin();

  // Accoda un evento IoT senza mai bloccare il loop()
  bool trigger(const char* url, const char* eventName, int valueInt,
               bool sensorValid, float tempC, float humPct);

private:
  struct WebhookJob {
    char url[129];
    char event[20];
    int valueInt;
    bool sensorValid;
    float tempC;
    float humPct;
  };

  static constexpr uint32_t TASK_STACK_BYTES = 12288; // 12 KB su Core 0 (copre anche HTTPS TLS)

  QueueHandle_t _queue;
  mutable portMUX_TYPE _mux;
  bool _workerRunning;

  static void workerEntry(void* param);
  void runWorker();
  static void sendJob(const WebhookJob& job);
};

#endif // WEBHOOK_SERVICE_H
