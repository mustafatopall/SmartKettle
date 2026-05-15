#ifndef RELAY_CONTROLLER_H
#define RELAY_CONTROLLER_H
#include <Arduino.h>

class RelayController {
private:
  int pin;
  bool isRunning;

public:
  RelayController(int relayPin);
  void init();
  void turnOn();
  void turnOff();
  bool getState();
};

#endif
