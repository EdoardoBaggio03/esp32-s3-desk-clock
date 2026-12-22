#include "webhook_service.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <stdio.h>
#include <string.h>

WebhookService::WebhookService()
    : _queue(nullptr),
      _mux(portMUX_INITIALIZER_UNLOCKED),
      _workerRunning(false) {}

void WebhookService::begin() {
  if (!_queue) {
    _queue = xQueueCreate(4, sizeof(WebhookJob));
  }
}

bool WebhookService::trigger(const char* url, const char* eventName, int valueInt,
                             bool sensorValid, float tempC, float humPct) {
  if (!_queue || !url || !url[0] || !eventName || !eventName[0]) return false;
  if (strncmp(url, "http://", 7) != 0 && strncmp(url, "https://", 8) != 0) {
    return false;
  }

  WebhookJob job;
  memset(&job, 0, sizeof(job));
  strncpy(job.url, url, sizeof(job.url) - 1);
  strncpy(job.event, eventName, sizeof(job.event) - 1);
  job.valueInt    = valueInt;
  job.sensorValid = sensorValid;
  job.tempC       = tempC;
  job.humPct      = humPct;

  if (xQueueSend(_queue, &job, 0) != pdTRUE) {
    return false;
  }

  bool needSpawn = false;
  portENTER_CRITICAL(&_mux);
  if (!_workerRunning) {
    _workerRunning = true;
    needSpawn = true;
  }
  portEXIT_CRITICAL(&_mux);

  if (needSpawn) {
    BaseType_t ok = xTaskCreatePinnedToCore(
        workerEntry,
        "webhookTask",
        TASK_STACK_BYTES,
        this,
        1,
        nullptr,
        0 // Core 0
    );
    if (ok != pdPASS) {
      portENTER_CRITICAL(&_mux);
      _workerRunning = false;
      portEXIT_CRITICAL(&_mux);
      return false;
    }
  }
  return true;
}

void WebhookService::workerEntry(void* param) {
  WebhookService* self = static_cast<WebhookService*>(param);
  if (self) {
    self->runWorker();
  }
  vTaskDelete(nullptr);
}

void WebhookService::runWorker() {
  WebhookJob job;
  while (true) {
    if (xQueueReceive(_queue, &job, pdMS_TO_TICKS(40)) == pdTRUE) {
      if (WiFi.status() == WL_CONNECTED) {
        sendJob(job);
      }
    } else {
      if (uxQueueMessagesWaiting(_queue) == 0) {
        portENTER_CRITICAL(&_mux);
        _workerRunning = false;
        portEXIT_CRITICAL(&_mux);
        // Ricontrolla fuori dallo spinlock per evitare race condition senza lock annidati
        if (uxQueueMessagesWaiting(_queue) == 0) {
          break;
        }
        bool reclaimed = false;
        portENTER_CRITICAL(&_mux);
        if (!_workerRunning) {
          _workerRunning = true;
          reclaimed = true;
        }
        portEXIT_CRITICAL(&_mux);
        if (!reclaimed) break;
      }
    }
  }
}

void WebhookService::sendJob(const WebhookJob& job) {
  JsonDocument doc;
  doc["device"] = "svegliamimo";
  doc["event"]  = job.event;
  doc["value"]  = job.valueInt;
  if (job.sensorValid) {
    doc["temp"] = job.tempC;
    doc["hum"]  = (int)(job.humPct + 0.5f);
  }

  char payload[192];
  const size_t len = serializeJson(doc, payload, sizeof(payload));
  (void)len;

  HTTPClient http;
  http.setConnectTimeout(3000);
  http.setTimeout(3000);

  int code = -1;
  if (strncmp(job.url, "https://", 8) == 0) {
    // HTTPS esterno: allocato su heap per non pesare sullo stack durante mbedTLS
    WiFiClientSecure* tlsClient = new WiFiClientSecure();
    if (tlsClient) {
      tlsClient->setInsecure();
      if (http.begin(*tlsClient, job.url)) {
        http.addHeader("Content-Type", "application/json");
        code = http.POST((uint8_t*)payload, strlen(payload));
        http.end();
      }
      delete tlsClient;
    }
  } else {
    // HTTP su LAN (Home Assistant, Node-RED, ecc.): WiFiClient diretto senza overhead TLS
    WiFiClient plainClient;
    if (http.begin(plainClient, job.url)) {
      http.addHeader("Content-Type", "application/json");
      code = http.POST((uint8_t*)payload, strlen(payload));
      http.end();
    }
  }

  Serial.printf("[Webhook] %s -> HTTP %d\n", job.event, code);
}
