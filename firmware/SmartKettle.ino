#include "RelayController.h"
#include "TemperatureSensor.h"
#include <ESPAsyncWebServer.h>
#include <LittleFS.h>
#include <WiFi.h>

const char *ssid = "WIFI_SSID";
const char *password = "WIFI_PASSWORD";

RelayController kettleRelay(5);
TemperatureSensor tempSensor(4);
AsyncWebServer server(80);

float targetTemp = -1.0;
bool keepWarmEnabled = false;
bool isKeepingWarm = false;
unsigned long keepWarmStartTime = 0;
const unsigned long KEEP_WARM_DURATION = 10 * 60 * 1000;

bool isCoasting = false;
float coastingTargetTemp = 0.0;
float coastingPeakTemp = 0.0;

float tempHistory[5] = {0, 0, 0, 0, 0};
unsigned long lastHistoryUpdate = 0;
const float K_SABITI = 38.5;
float predictedTemp = 0.0;
float currentHeatingRate = 0.0;

unsigned long pulseTimer = 0;
bool isPulseOn = false;

void updateTempHistory(float temp) {
  for (int i = 4; i > 0; i--)
    tempHistory[i] = tempHistory[i - 1];
  tempHistory[0] = temp;
}

void resetPrediction() {
  for (int i = 0; i < 5; i++)
    tempHistory[i] = 0;
  predictedTemp = 0;
  currentHeatingRate = 0;
  isPulseOn = false;
  lastHistoryUpdate = millis();
}

void calculatePrediction(float currentTemp) {
  if (millis() - lastHistoryUpdate >= 1000) {
    updateTempHistory(currentTemp);
    lastHistoryUpdate = millis();

    if (tempHistory[4] != 0) {
      float tempIncreaseIn5Sec = tempHistory[0] - tempHistory[4];
      currentHeatingRate = tempIncreaseIn5Sec / 5.0;
      if (currentHeatingRate < 0)
        currentHeatingRate = 0;
      predictedTemp = currentTemp + (currentHeatingRate * K_SABITI);
    } else {
      predictedTemp = currentTemp;
    }
  }
}

bool shouldShutOff() { return (predictedTemp >= targetTemp); }

void setup() {
  Serial.begin(115200);

  kettleRelay.init();
  tempSensor.init();
  if (!LittleFS.begin(true)) {
    Serial.println("LittleFS init failed");
    return;
  }

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(1000);
    Serial.print(".");
  }
  Serial.println("\nConnected: " + WiFi.localIP().toString());

  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request) {
    request->send(LittleFS, "/index.html", "text/html");
  });

  server.on("/style.css", HTTP_GET, [](AsyncWebServerRequest *request) {
    request->send(LittleFS, "/style.css", "text/css");
  });

  server.on("/script.js", HTTP_GET, [](AsyncWebServerRequest *request) {
    request->send(LittleFS, "/script.js", "text/javascript");
  });

  server.on("/status", HTTP_GET, [](AsyncWebServerRequest *request) {
    String stateStr = "BEKLEMEDE";
    if (isKeepingWarm)
      stateStr = "SICAK TUTULUYOR";
    else if (isCoasting)
      stateStr = "ISITILIYOR";
    else if (targetTemp > 0)
      stateStr = "ISITILIYOR";

    String json = "{\"temp\":\"" + String(tempSensor.getTemperature(), 1) +
                  "\", \"state\":\"" + stateStr + "\"}";
    request->send(200, "application/json", json);
  });

  server.on("/set_target", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (request->hasParam("temp")) {
      float requestedTemp = request->getParam("temp")->value().toFloat();
      float currentTemp = tempSensor.getTemperature();

      if (requestedTemp <= currentTemp) {
        request->send(400, "text/plain", "HEDEF_DUSUK");
        return;
      }

      targetTemp = requestedTemp;

      if (request->hasParam("keepWarm"))
        keepWarmEnabled = (request->getParam("keepWarm")->value() == "true");
      else
        keepWarmEnabled = false;

      isKeepingWarm = false;
      isCoasting = false;
      resetPrediction();
      pulseTimer = millis();
    }
    request->send(200);
  });

  server.on("/stop", HTTP_GET, [](AsyncWebServerRequest *request) {
    targetTemp = -1.0;
    keepWarmEnabled = false;
    isKeepingWarm = false;
    isCoasting = false;
    isPulseOn = false;
    kettleRelay.turnOff();
    request->send(200);
  });

  server.begin();
}

void loop() {
  tempSensor.update();
  float currentTemp = tempSensor.getTemperature();

  if (currentTemp <= -100.0)
    return;

  if (targetTemp > 0)
    calculatePrediction(currentTemp);

  if (isCoasting) {
    if (currentTemp > coastingPeakTemp)
      coastingPeakTemp = currentTemp;
    if (currentTemp >= coastingTargetTemp ||
        coastingPeakTemp - currentTemp >= 0.5)
      isCoasting = false;
  }

  if (targetTemp > 0) {
    if (!isKeepingWarm) {
      float distanceToTarget = targetTemp - currentTemp;

      if (distanceToTarget > 0 && distanceToTarget <= 7.0 &&
          currentHeatingRate < 0.2) {
        unsigned long pulseOnMs, pulsePeriodMs;

        if (distanceToTarget > 5.0) {
          pulseOnMs = 1500;
          pulsePeriodMs = 4000;
        } else if (distanceToTarget > 3.0) {
          pulseOnMs = 1000;
          pulsePeriodMs = 4000;
        } else {
          pulseOnMs = 500;
          pulsePeriodMs = 5000;
        }

        unsigned long pulseCycle = (millis() - pulseTimer) % pulsePeriodMs;
        if (pulseCycle < pulseOnMs) {
          if (!kettleRelay.getState())
            kettleRelay.turnOn();
        } else {
          if (kettleRelay.getState())
            kettleRelay.turnOff();
        }
      } else if (distanceToTarget > 7.0) {
        if (!kettleRelay.getState())
          kettleRelay.turnOn();
      }

      bool isContinuousHeating =
          (distanceToTarget > 7.0) || (currentHeatingRate >= 0.2);
      if ((isContinuousHeating && shouldShutOff()) || currentTemp >= 100.0) {
        kettleRelay.turnOff();

        if (keepWarmEnabled && currentTemp < 100.0) {
          isKeepingWarm = true;
          keepWarmStartTime = millis();
        } else {
          isCoasting = true;
          coastingTargetTemp = targetTemp;
          coastingPeakTemp = currentTemp;
          targetTemp = -1.0;
        }
      }

    } else {
      if (millis() - keepWarmStartTime >= KEEP_WARM_DURATION ||
          currentTemp >= 100.0) {
        kettleRelay.turnOff();
        targetTemp = -1.0;
        isKeepingWarm = false;
        keepWarmEnabled = false;
      } else {
        float keepWarmDistance = targetTemp - currentTemp;

        if (kettleRelay.getState() && shouldShutOff()) {
          kettleRelay.turnOff();
        } else if (kettleRelay.getState() && keepWarmDistance <= 0) {
          kettleRelay.turnOff();
        } else if (keepWarmDistance > 0) {
          unsigned long pulseOnMs, pulsePeriodMs;

          if (keepWarmDistance >= 2.0) {
            pulseOnMs = 1500;
            pulsePeriodMs = 4000;
          } else {
            pulseOnMs = 800;
            pulsePeriodMs = 5000;
          }

          unsigned long pulseCycle = (millis() - pulseTimer) % pulsePeriodMs;
          if (pulseCycle < pulseOnMs) {
            if (!kettleRelay.getState())
              kettleRelay.turnOn();
          } else {
            if (kettleRelay.getState())
              kettleRelay.turnOff();
          }
        }
      }
    }
  }
}
