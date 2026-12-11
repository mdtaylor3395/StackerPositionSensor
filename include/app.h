#pragma once
// Interface between the compass core (main.cpp) and the web server (web.cpp).
#include <Arduino.h>

// Network settings, persisted. Applied at boot.
struct NetConfig {
  uint8_t dhcp = 1;
  uint8_t ip[4]   = {192, 168, 1, 50};
  uint8_t mask[4] = {255, 255, 255, 0};
  uint8_t gw[4]   = {192, 168, 1, 1};
  uint8_t dns[4]  = {192, 168, 1, 1};
};
extern NetConfig net;
void saveNetConfig();

// Write a configuration register (same addresses as Modbus, 100+).
// Returns false if the address is not a writable config register.
bool writeConfigRegister(uint16_t addr, int16_t value);

// Status snapshot as JSON (live registers, config, calibration, network).
size_t buildStatusJson(char* buf, size_t len);

void webBegin();
void webService();
