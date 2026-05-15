#include "TemperatureSensor.h"

TemperatureSensor::TemperatureSensor(int pin) {
  oneWire = new OneWire(pin);
  sensors = new DallasTemperature(oneWire);
  currentTemp = -127.0;
  lastReadTime = 0;
}

TemperatureSensor::~TemperatureSensor() {
  delete sensors;
  delete oneWire;
}

void TemperatureSensor::init() {
  sensors->begin();
  sensors->setResolution(9);
  sensors->setWaitForConversion(false);
  sensors->requestTemperatures();
}

void TemperatureSensor::update() {
  if (millis() - lastReadTime >= READ_INTERVAL) {
    float newTemp = sensors->getTempCByIndex(0);
    if (newTemp != DEVICE_DISCONNECTED_C && newTemp != 85.0)
      currentTemp = newTemp;
    sensors->requestTemperatures();
    lastReadTime = millis();
  }
}

float TemperatureSensor::getTemperature() { return currentTemp; }
