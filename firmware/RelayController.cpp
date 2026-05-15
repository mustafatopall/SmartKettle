#include "RelayController.h"

RelayController::RelayController(int relayPin) {
  pin = relayPin;
  isRunning = false;
}

void RelayController::init() {
  pinMode(pin, INPUT);
  isRunning = false;
}

void RelayController::turnOn() {
  pinMode(pin, OUTPUT);
  digitalWrite(pin, LOW);
  isRunning = true;
}

void RelayController::turnOff() {
  pinMode(pin, INPUT);
  isRunning = false;
}

bool RelayController::getState() { return isRunning; }
