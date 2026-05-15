#ifndef TEMPERATURE_SENSOR_H
#define TEMPERATURE_SENSOR_H

#include <DallasTemperature.h>
#include <OneWire.h>

class TemperatureSensor {
private:
  OneWire *oneWire;
  DallasTemperature *sensors;
  float currentTemp;
  unsigned long lastReadTime;
  const unsigned long READ_INTERVAL = 100;

public:
  TemperatureSensor(int pin);
  ~TemperatureSensor();
  void init();
  void update();
  float getTemperature();
};

#endif
