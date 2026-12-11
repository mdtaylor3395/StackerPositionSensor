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

// ----------------------------- GPS heading (gps.cpp) -----------------------
// Live GPS registers: Input + Holding registers GPS_REG_BASE.. (see README).
constexpr uint16_t GPS_REG_BASE  = 20;
constexpr uint16_t GPS_REG_COUNT = 18;
// GPS configuration holding register (in the main config block).
constexpr uint16_t GPS_C_HEADING_OFFSET = 116;

enum GpsStatus : uint16_t {
  GPS_ST_BASE_OK       = 1 << 0,  // base module answering on I2C
  GPS_ST_ROVER_OK      = 1 << 1,  // rover module answering on I2C
  GPS_ST_HEADING_VALID = 1 << 2,  // RTK fixed + heading valid + fresh: use the heading
  GPS_ST_RELPOS_VALID  = 1 << 3,
  GPS_ST_RTK_FLOAT     = 1 << 4,
  GPS_ST_RTK_FIXED     = 1 << 5,
  GPS_ST_BASE_FIX      = 1 << 6,  // base has a 3D fix
  GPS_ST_ROVER_FIX     = 1 << 7,
  GPS_ST_CORR_MISSING  = 1 << 8,  // rover had to extrapolate base data (check TX2->RX2 wire)
  GPS_ST_STALE         = 1 << 9,  // no relative position from the rover for 2 s
};

// The I2C bus is shared between loop() (compass sensors) and the GPS task.
// Hold this around any Wire traffic. Recursive.
void busLock();
void busUnlock();
struct BusGuard { BusGuard() { busLock(); } ~BusGuard() { busUnlock(); } };

void gpsBegin();                         // configures the modules and starts the GPS task
uint16_t gpsStatus();
void gpsRegisters(uint16_t out[GPS_REG_COUNT]);
size_t gpsJson(char* buf, size_t len);   // writes "\"gps\":{...}"
int16_t gpsReadConfig(uint16_t addr);
bool gpsWriteConfig(uint16_t addr, int16_t value);
void gpsMoveToRoverAddress();            // serial 'g': one-time I2C address change
void gpsPrintInfo();
void gpsToggleDebug();                   // serial 'd': u-blox library debug output (errors only)
