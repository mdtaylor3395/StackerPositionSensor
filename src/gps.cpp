// Dual ZED-F9P moving-base RTK heading.
//
//   Base  (GPS_BASE_ADDR,  0x42): streams RTCM corrections out of its UART2.
//   Rover (GPS_ROVER_ADDR, 0x43): takes them in on its UART2 and reports
//          UBX-NAV-RELPOSNED, the vector from the base antenna to the rover antenna.
//
// Wiring: base TX2 -> rover RX2, plus ground (already shared through Qwiic).
// Heading = direction from the base antenna to the rover antenna, + GPS heading offset.
// Both modules are configured in RAM/BBR at every connect, so a replacement module
// works without a separate setup tool (except the one-time I2C address change).
//
// The modules are polled from their own FreeRTOS task, so a blocking call in loop()
// (e.g. a DHCP retry, which can take ~10 s) doesn't starve them. The I2C bus and the
// GPS state below are shared with loop(): everything touching either holds BusLock.

#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include <SparkFun_u-blox_GNSS_v3.h>
#include "config.h"
#include "app.h"

static SFE_UBLOX_GNSS base, rover;
static Preferences gpsPrefs;

// ----------------------------- Shared I2C bus lock -------------------------
// Recursive, so a function holding the lock can call another that takes it.
static SemaphoreHandle_t busMutex() {
  static SemaphoreHandle_t m = xSemaphoreCreateRecursiveMutex();
  return m;
}
void busLock()   { xSemaphoreTakeRecursive(busMutex(), portMAX_DELAY); }
void busUnlock() { xSemaphoreGiveRecursive(busMutex()); }

static void gpsTask(void*);

static int16_t headingOffset = 0;  // x10 deg, HR GPS_C_HEADING_OFFSET

static bool baseOk = false, roverOk = false;
static uint32_t lastBaseTry = 0, lastRoverTry = 0;

static UBX_NAV_RELPOSNED_data_t rel;   // latest from rover
static UBX_NAV_PVT_data_t basePvt, roverPvt;
static bool haveRel = false, haveBasePvt = false, haveRoverPvt = false;
static uint32_t relMs = 0, basePvtMs = 0, roverPvtMs = 0;
static uint16_t relCount = 0;

// Callbacks: the library copies each message, then calls these from checkCallbacks().
static void onRel(UBX_NAV_RELPOSNED_data_t* d)  { rel = *d; haveRel = true; relMs = millis(); relCount++; }
static void onBasePvt(UBX_NAV_PVT_data_t* d);
static uint32_t basePvtCount = 0, roverPvtCount = 0;
static void onRoverPvt(UBX_NAV_PVT_data_t* d)   { roverPvt = *d; haveRoverPvt = true; roverPvtMs = millis(); roverPvtCount++; }
static void onBasePvt(UBX_NAV_PVT_data_t* d)    { basePvt = *d; haveBasePvt = true; basePvtMs = millis(); basePvtCount++; }

// ----------------------------- Module setup --------------------------------
static bool configureBase() {
  if (!base.begin(Wire, GPS_BASE_ADDR, 500)) return false;
  bool ok = base.setI2COutput(COM_TYPE_UBX);
  ok &= base.newCfgValset(VAL_LAYER_RAM_BBR);
  ok &= base.addCfgValset(UBLOX_CFG_TMODE_MODE, (uint8_t)0);        // moving base: no survey-in / fixed position
  ok &= base.addCfgValset(UBLOX_CFG_UART2_BAUDRATE, (uint32_t)GPS_UART2_BAUD);
  ok &= base.addCfgValset(UBLOX_CFG_UART2OUTPROT_UBX, (uint8_t)0);
  ok &= base.addCfgValset(UBLOX_CFG_UART2OUTPROT_NMEA, (uint8_t)0);
  ok &= base.addCfgValset(UBLOX_CFG_UART2OUTPROT_RTCM3X, (uint8_t)1);
  // Moving-base RTCM set (u-blox ZED-F9P integration manual, moving base section).
  ok &= base.addCfgValset(UBLOX_CFG_MSGOUT_RTCM_3X_TYPE4072_0_UART2, (uint8_t)1);
  ok &= base.addCfgValset(UBLOX_CFG_MSGOUT_RTCM_3X_TYPE1074_UART2, (uint8_t)1);  // GPS
  ok &= base.addCfgValset(UBLOX_CFG_MSGOUT_RTCM_3X_TYPE1084_UART2, (uint8_t)1);  // GLONASS
  ok &= base.addCfgValset(UBLOX_CFG_MSGOUT_RTCM_3X_TYPE1094_UART2, (uint8_t)1);  // Galileo
  ok &= base.addCfgValset(UBLOX_CFG_MSGOUT_RTCM_3X_TYPE1124_UART2, (uint8_t)1);  // BeiDou
  ok &= base.addCfgValset(UBLOX_CFG_MSGOUT_RTCM_3X_TYPE1230_UART2, (uint8_t)5);  // GLONASS biases, every 5th epoch
  ok &= base.sendCfgValset();
  ok &= base.setNavigationFrequency(GPS_NAV_HZ);
  ok &= base.setAutoPVTcallbackPtr(&onBasePvt);
  Serial.printf("GPS base 0x%02X %s\n", GPS_BASE_ADDR, ok ? "configured" : "found, but configuration FAILED");
  return true;
}

static bool configureRover() {
  if (!rover.begin(Wire, GPS_ROVER_ADDR, 500)) return false;
  bool ok = rover.setI2COutput(COM_TYPE_UBX);
  ok &= rover.newCfgValset(VAL_LAYER_RAM_BBR);
  ok &= rover.addCfgValset(UBLOX_CFG_TMODE_MODE, (uint8_t)0);
  ok &= rover.addCfgValset(UBLOX_CFG_UART2_BAUDRATE, (uint32_t)GPS_UART2_BAUD);
  ok &= rover.addCfgValset(UBLOX_CFG_UART2INPROT_RTCM3X, (uint8_t)1);
  ok &= rover.addCfgValset(UBLOX_CFG_UART2OUTPROT_NMEA, (uint8_t)0);   // keep TX2 quiet
  ok &= rover.addCfgValset(UBLOX_CFG_UART2OUTPROT_UBX, (uint8_t)0);
  ok &= rover.sendCfgValset();
  ok &= rover.setNavigationFrequency(GPS_NAV_HZ);
  ok &= rover.setAutoRELPOSNEDcallbackPtr(&onRel);
  ok &= rover.setAutoPVTcallbackPtr(&onRoverPvt);
  Serial.printf("GPS rover 0x%02X %s\n", GPS_ROVER_ADDR, ok ? "configured" : "found, but configuration FAILED");
  return true;
}

// ----------------------------- Public API ----------------------------------
void gpsBegin() {
  gpsPrefs.begin("gps", false);
  headingOffset = gpsPrefs.getShort("hdgOfs", 0);
  {
    BusGuard g;
    baseOk = configureBase();
    roverOk = configureRover();
    lastBaseTry = lastRoverTry = millis();
  }
  if (!baseOk)  Serial.printf("GPS base not found at 0x%02X\n", GPS_BASE_ADDR);
  if (!roverOk) Serial.printf("GPS rover not found at 0x%02X (send 'g' with only one module connected to move it there)\n", GPS_ROVER_ADDR);
  // Core 0: loop() runs on core 1, so GPS polling continues while loop() blocks.
  xTaskCreatePinnedToCore(gpsTask, "gps", 8192, nullptr, 1, nullptr, 0);
}

// Called with the bus lock held.
static void gpsService() {
  if (baseOk)  { base.checkUblox();  base.checkCallbacks(); }
  if (roverOk) { rover.checkUblox(); rover.checkCallbacks(); }
  // Read the time only now: the callbacks above stamp messages with millis(), and a
  // timestamp newer than 'now' would wrap the unsigned age to ~49 days ("stale").
  uint32_t now = millis();

  // A module that stops reporting is reconnected and reconfigured: this also covers
  // a module that lost power (RAM config gone) or was swapped out. PVT is sent every
  // epoch even without a fix, so it is the "alive" signal for both modules.
  bool baseStale  = !haveBasePvt || now - basePvtMs > GPS_STALE_MS;
  bool roverStale = !haveRoverPvt || now - roverPvtMs > GPS_STALE_MS;
  if (baseStale && now - lastBaseTry > GPS_RETRY_MS) {
    lastBaseTry = now;
    baseOk = configureBase();
  }
  if (roverStale && now - lastRoverTry > GPS_RETRY_MS) {
    lastRoverTry = now;
    Serial.printf("GPS rover silent for %ld ms, reconfiguring\n", haveRoverPvt ? (long)(now - roverPvtMs) : -1L);
    roverOk = configureRover();
  }
}

static void gpsTask(void*) {
  for (;;) {
    { BusGuard g; gpsService(); }
    vTaskDelay(pdMS_TO_TICKS(10));  // the library itself only polls the modules every ~50 ms
  }
}

static uint16_t wrap3600(float deg) {
  float d = fmodf(deg, 360.f); if (d < 0) d += 360.f;
  uint16_t r = (uint16_t)lroundf(d * 10.f); return r >= 3600 ? 0 : r;
}
static uint16_t s16(float v) { return (uint16_t)(int16_t)constrain(lroundf(v), -32768L, 32767L); }
static uint16_t u16(float v) { return (uint16_t)constrain(lroundf(v), 0L, 65535L); }

static bool fresh(bool have, uint32_t t) { return have && millis() - t <= GPS_STALE_MS; }

uint16_t gpsStatus() {
  BusGuard g;
  bool relFresh = fresh(haveRel, relMs);
  uint16_t st = 0;
  if (baseOk) st |= GPS_ST_BASE_OK;
  if (roverOk) st |= GPS_ST_ROVER_OK;
  if (relFresh) {
    auto& f = rel.flags.bits;
    if (f.relPosValid) st |= GPS_ST_RELPOS_VALID;
    if (f.carrSoln == 1) st |= GPS_ST_RTK_FLOAT;
    if (f.carrSoln == 2) st |= GPS_ST_RTK_FIXED;
    if (f.refObsMiss || f.refPosMiss) st |= GPS_ST_CORR_MISSING;
    if (f.gnssFixOK && f.relPosValid && f.relPosHeadingValid && f.carrSoln == 2) st |= GPS_ST_HEADING_VALID;
  } else {
    st |= GPS_ST_STALE;
  }
  if (fresh(haveBasePvt, basePvtMs) && basePvt.fixType >= 3 && basePvt.flags.bits.gnssFixOK) st |= GPS_ST_BASE_FIX;
  if (fresh(haveRoverPvt, roverPvtMs) && roverPvt.fixType >= 3 && roverPvt.flags.bits.gnssFixOK) st |= GPS_ST_ROVER_FIX;
  return st;
}

// Relative position in mm (standard cm part + 0.1 mm high-precision part).
static void relMm(float& n, float& e, float& d, float& len) {
  n = rel.relPosN * 10.f + rel.relPosHPN * 0.1f;
  e = rel.relPosE * 10.f + rel.relPosHPE * 0.1f;
  d = rel.relPosD * 10.f + rel.relPosHPD * 0.1f;
  len = rel.relPosLength * 10.f + rel.relPosHPLength * 0.1f;
}

void gpsRegisters(uint16_t out[GPS_REG_COUNT]) {
  // The heading keeps its last value when it goes invalid: always check status bit 2.
  static uint16_t lastHeading = 0;
  BusGuard g;
  uint16_t st = gpsStatus();
  float n = 0, e = 0, d = 0, len = 0;
  if (haveRel) relMm(n, e, d, len);
  if (st & GPS_ST_HEADING_VALID)
    lastHeading = wrap3600(rel.relPosHeading * 1e-5f + headingOffset / 10.f);
  float pitch = (n || e || d) ? degrees(atan2f(-d, sqrtf(n * n + e * e))) : 0;
  int32_t lat = haveBasePvt ? basePvt.lat : 0, lon = haveBasePvt ? basePvt.lon : 0;
  uint32_t age = haveRel ? millis() - relMs : 65535;

  uint16_t v[GPS_REG_COUNT] = {
    lastHeading,
    u16(haveRel ? rel.accHeading * 1e-3f : 65535),     // 1e-5 deg -> 0.01 deg
    u16(len),
    s16(pitch * 10),
    s16(n), s16(e), s16(d),
    (uint16_t)(haveRel && fresh(haveRel, relMs) ? rel.flags.bits.carrSoln : 0),
    st,
    (uint16_t)(haveBasePvt ? basePvt.numSV : 0),
    (uint16_t)(haveRoverPvt ? roverPvt.numSV : 0),
    (uint16_t)((uint32_t)lat >> 16), (uint16_t)((uint32_t)lat & 0xFFFF),
    (uint16_t)((uint32_t)lon >> 16), (uint16_t)((uint32_t)lon & 0xFFFF),
    u16(haveBasePvt ? basePvt.hAcc : 65535),
    u16(age),
    relCount,
  };
  memcpy(out, v, sizeof(v));
}

size_t gpsJson(char* buf, size_t len) {
  BusGuard g;
  return snprintf(buf, len,
                  "\"gps\":{\"hdgRaw\":%.2f,\"lat\":%.7f,\"lon\":%.7f,\"alt\":%.2f,"
                  "\"baseFix\":%d,\"roverFix\":%d}",
                  haveRel ? rel.relPosHeading * 1e-5f : 0.f,
                  haveBasePvt ? basePvt.lat * 1e-7 : 0.0, haveBasePvt ? basePvt.lon * 1e-7 : 0.0,
                  haveBasePvt ? basePvt.hMSL / 1000.f : 0.f,
                  haveBasePvt ? basePvt.fixType : 0, haveRoverPvt ? roverPvt.fixType : 0);
}

int16_t gpsReadConfig(uint16_t a) {
  return a == GPS_C_HEADING_OFFSET ? headingOffset : 0;
}
bool gpsWriteConfig(uint16_t a, int16_t v) {
  if (a != GPS_C_HEADING_OFFSET) return false;
  headingOffset = constrain(v, -3600, 3600);
  gpsPrefs.putShort("hdgOfs", headingOffset);
  return true;
}

// One-time setup: move a module from 0x42 to GPS_ROVER_ADDR.
// Both modules ship at 0x42, so only ONE may be on the bus while this runs,
// otherwise both would take the new address.
void gpsMoveToRoverAddress() {
  BusGuard g;  // also pauses the GPS task
  Serial.println("GPS address change: only ONE GPS module may be connected right now.");
  static SFE_UBLOX_GNSS m;  // static: the library allocates buffers it never frees
  if (m.begin(Wire, GPS_ROVER_ADDR, 500)) {
    Serial.printf("A module already answers at 0x%02X. Nothing changed.\n", GPS_ROVER_ADDR);
    return;
  }
  if (!m.begin(Wire, GPS_BASE_ADDR, 1000)) {
    Serial.printf("No GPS module found at 0x%02X. Nothing changed.\n", GPS_BASE_ADDR);
    return;
  }
  // Written to BBR + flash only (not RAM) so the module still ACKs at the old
  // address; the new address takes effect after the reset below.
  if (!m.setI2CAddress(GPS_ROVER_ADDR, VAL_LAYER_BBR | VAL_LAYER_FLASH)) {
    Serial.println("Module did not accept the new address.");
    return;
  }
  m.hardReset();
  delay(2000);
  if (m.begin(Wire, GPS_ROVER_ADDR, 1000)) {
    Serial.printf("Done: module now at 0x%02X (rover). Label it, then connect the other module (base, 0x42) and the TX2->RX2 wire.\n", GPS_ROVER_ADDR);
  } else {
    Serial.printf("Address written, but no answer at 0x%02X yet. Power-cycle the module and send 'i'.\n", GPS_ROVER_ADDR);
  }
  // Force re-detection of both modules.
  lastBaseTry = lastRoverTry = 0;
  haveRel = haveBasePvt = haveRoverPvt = false;
}

void gpsToggleDebug() {
  BusGuard g;
  static bool on = false;
  on = !on;
  if (on) { base.enableDebugging(Serial, true); rover.enableDebugging(Serial, true); }  // limited: errors only
  else    { base.disableDebugging(); rover.disableDebugging(); }
  Serial.printf("GPS library debug %s\n", on ? "ON" : "off");
}

void gpsPrintInfo() {
  BusGuard g;
  uint16_t st = gpsStatus();
  uint32_t now = millis();
  Serial.printf("GPS messages since boot: base PVT %lu (age %ld ms), rover PVT %lu (age %ld ms), rover RELPOSNED %u (age %ld ms)\n",
                basePvtCount, haveBasePvt ? (long)(now - basePvtMs) : -1L,
                roverPvtCount, haveRoverPvt ? (long)(now - roverPvtMs) : -1L,
                relCount, haveRel ? (long)(now - relMs) : -1L);
  Serial.printf("GPS base %s (SV %d, fix %d), rover %s (SV %d, fix %d), RTK %s, heading %s",
                baseOk ? "ok" : "MISSING", haveBasePvt ? basePvt.numSV : 0, haveBasePvt ? basePvt.fixType : 0,
                roverOk ? "ok" : "MISSING", haveRoverPvt ? roverPvt.numSV : 0, haveRoverPvt ? roverPvt.fixType : 0,
                st & GPS_ST_RTK_FIXED ? "fixed" : (st & GPS_ST_RTK_FLOAT ? "float" : "none"),
                st & GPS_ST_HEADING_VALID ? "valid" : "INVALID");
  if (haveRel) {
    float n, e, d, l; relMm(n, e, d, l);
    Serial.printf(" %.2f deg +/-%.2f, baseline %.3f m", rel.relPosHeading * 1e-5f, rel.accHeading * 1e-5f, l / 1000.f);
  }
  Serial.println();
}
