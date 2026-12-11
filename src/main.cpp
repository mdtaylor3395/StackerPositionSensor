// Tilt-compensated compass served over Modbus TCP, with a built-in web page.
// Hardware/pins: include/config.h. Register map: README.md.

#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <Ethernet.h>
#include <ModbusEthernet.h>
#include <Preferences.h>
#include <esp_mac.h>
#include <SparkFun_BMA400_Arduino_Library.h>
#include <SparkFun_MMC5983MA_Arduino_Library.h>
#include "config.h"
#include "app.h"

// ----------------------------- Modbus register map -------------------------
// Live data: mirrored into Input Registers (FC4) and Holding Registers (FC3).
enum : uint16_t {
  R_HEADING = 0,      // true heading x10, 0..3599 (magnetic + declination + offset)
  R_PITCH,            // x10, signed, nose up = +
  R_ROLL,             // x10, signed, right side down = +
  R_MAG_HEADING,      // magnetic heading x10, 0..3599 (offset applied, no declination)
  R_MAG_X, R_MAG_Y, R_MAG_Z,   // calibrated field, milligauss, body frame
  R_ACC_X, R_ACC_Y, R_ACC_Z,   // milli-g, body frame
  R_FIELD,            // |B| milligauss
  R_STATUS,           // bit0 accel ok, bit1 mag ok, bit2 calibrating, bit3 cal stored, bit4 last cal rejected
  R_COUNTER,          // sample counter (wraps)
  R_UPTIME_HI, R_UPTIME_LO,    // uptime seconds, 32-bit
  R_LIVE_COUNT
};
// Configuration: Holding Registers, persisted to flash on write.
enum : uint16_t {
  C_DECLINATION = 100,  // x10 degrees, east = +
  C_HEADING_OFFSET,     // x10 degrees, mounting correction
  C_HARD_X, C_HARD_Y, C_HARD_Z,     // hard-iron offsets, milligauss
  C_SCALE_X, C_SCALE_Y, C_SCALE_Z,  // soft-iron axis scale x1000
  C_FILTER,             // smoothing 0..95 (% of previous value kept)
  C_COMMAND,            // write: 1 start cal, 2 finish cal, 3 cancel cal, 4 clear cal
  C_ACC_MAP_X, C_ACC_MAP_Y, C_ACC_MAP_Z,  // body axis <- sensor axis: +-1=X, +-2=Y, +-3=Z
  C_MAG_MAP_X, C_MAG_MAP_Y, C_MAG_MAP_Z,
  C_GPS_HEADING_OFFSET, // x10 degrees, added to the GPS heading (stored separately, see gps.cpp)
  C_END
};
constexpr uint16_t C_COUNT = C_END - C_DECLINATION;
static_assert(C_GPS_HEADING_OFFSET == GPS_C_HEADING_OFFSET, "GPS config register mismatch");
static_assert(GPS_REG_BASE >= R_LIVE_COUNT, "GPS registers overlap compass registers");
// GPS live data: GPS_REG_BASE .. GPS_REG_BASE+GPS_REG_COUNT-1 (see gps.cpp / README).
// Addresses between the compass block and the GPS block read as 0, so 0..37 can be read in one request.
uint16_t gpsLive[GPS_REG_COUNT];

enum Status : uint16_t {
  ST_ACC_OK = 1, ST_MAG_OK = 2, ST_CALIBRATING = 4, ST_CAL_STORED = 8, ST_CAL_REJECTED = 16
};

// ----------------------------- State ---------------------------------------
struct Vec3 { float x, y, z; };

BMA400 accel;
SFE_MMC5983MA mag;
ModbusEthernet mb;
Preferences prefs;

struct Config {
  int16_t declination = 0, headingOffset = 0;
  int16_t hard[3] = {0, 0, 0};
  int16_t scale[3] = {1000, 1000, 1000};
  int16_t filter = 50;
  int8_t accMap[3] = {+1, +2, +3};
  int8_t magMap[3] = {+1, +2, +3};
} cfg;
NetConfig net;

bool accOk = false, magOk = false, ethUp = false;
bool calibrating = false, calRejected = false;
Vec3 calMin, calMax;
uint32_t calStartMs = 0;
constexpr uint32_t CAL_TIMEOUT_MS = 120000;

Vec3 accF{0, 0, 1000}, magF{0, 0, 0};
Vec3 rawAcc{0, 0, 0}, rawMag{0, 0, 0};   // sensor frame, before mapping (shown on web page)
bool filterPrimed = false;
uint16_t counter = 0;
uint16_t live[R_LIVE_COUNT];
bool printRaw = false;
uint8_t macAddr[6];

// ----------------------------- Helpers -------------------------------------
static float pick(const float s[3], int8_t m) { return (m < 0 ? -1.f : 1.f) * s[abs(m) - 1]; }
static Vec3 remap(const float s[3], const int8_t map[3]) { return {pick(s, map[0]), pick(s, map[1]), pick(s, map[2])}; }
static int16_t clamp16(float v) { return (int16_t)constrain(lroundf(v), -32768L, 32767L); }
static uint16_t wrap3600(float deg) {
  float d = fmodf(deg, 360.f); if (d < 0) d += 360.f;
  uint16_t r = (uint16_t)lroundf(d * 10.f); return r >= 3600 ? 0 : r;
}
static bool calStored() {
  return cfg.hard[0] || cfg.hard[1] || cfg.hard[2] ||
         cfg.scale[0] != 1000 || cfg.scale[1] != 1000 || cfg.scale[2] != 1000;
}
// A map is valid only if it uses each sensor axis exactly once.
static bool validMap(const int8_t m[3]) {
  int seen = 0;
  for (int i = 0; i < 3; i++) {
    int a = abs(m[i]);
    if (a < 1 || a > 3) return false;
    seen |= 1 << a;
  }
  return seen == 0b1110;
}

void saveConfig() { prefs.putBytes("cfg", &cfg, sizeof(cfg)); }
void loadConfig() {
  if (prefs.getBytesLength("cfg") == sizeof(cfg)) prefs.getBytes("cfg", &cfg, sizeof(cfg));
  if (!validMap(cfg.accMap)) { int8_t d[3] = {1, 2, 3}; memcpy(cfg.accMap, d, 3); }
  if (!validMap(cfg.magMap)) { int8_t d[3] = {1, 2, 3}; memcpy(cfg.magMap, d, 3); }
}
void saveNetConfig() { prefs.putBytes("net", &net, sizeof(net)); }
void loadNetConfig() {
  if (prefs.getBytesLength("net") == sizeof(net)) prefs.getBytes("net", &net, sizeof(net));
}

int16_t readConfigRegister(uint16_t a) {
  switch (a) {
    case C_DECLINATION: return cfg.declination;
    case C_HEADING_OFFSET: return cfg.headingOffset;
    case C_HARD_X: case C_HARD_Y: case C_HARD_Z: return cfg.hard[a - C_HARD_X];
    case C_SCALE_X: case C_SCALE_Y: case C_SCALE_Z: return cfg.scale[a - C_SCALE_X];
    case C_FILTER: return cfg.filter;
    case C_ACC_MAP_X: case C_ACC_MAP_Y: case C_ACC_MAP_Z: return cfg.accMap[a - C_ACC_MAP_X];
    case C_MAG_MAP_X: case C_MAG_MAP_Y: case C_MAG_MAP_Z: return cfg.magMap[a - C_MAG_MAP_X];
    case C_GPS_HEADING_OFFSET: return gpsReadConfig(a);
    default: return 0;
  }
}
// The Modbus library runs the onSet callback on *every* register write, including
// ones made by the firmware. Firmware writes go through here so the callback skips them.
static bool internalWrite = false;
static void setHregInternal(uint16_t a, uint16_t v) {
  internalWrite = true; mb.Hreg(a, v); internalWrite = false;
}
void publishConfig() {
  for (uint16_t a = C_DECLINATION; a < C_END; a++) setHregInternal(a, (uint16_t)readConfigRegister(a));
}

// ----------------------------- Calibration ---------------------------------
void calStart() {
  calibrating = true; calRejected = false; calStartMs = millis();
  calMin = {1e9, 1e9, 1e9}; calMax = {-1e9, -1e9, -1e9};
  Serial.println("Calibration started: rotate the compass slowly through every orientation.");
}
void calFinish() {
  if (!calibrating) return;
  calibrating = false;
  float mn[3] = {calMin.x, calMin.y, calMin.z}, mx[3] = {calMax.x, calMax.y, calMax.z};
  float rad[3], avg = 0;
  for (int i = 0; i < 3; i++) { rad[i] = (mx[i] - mn[i]) / 2; avg += rad[i] / 3; }
  // Earth's field is ~250-650 mG; each axis must have swept most of +/-|B|.
  for (int i = 0; i < 3; i++) {
    if (rad[i] < 100) {
      calRejected = true;
      Serial.printf("Calibration rejected: axis %c only spanned %.0f mG. Rotate through more orientations.\n", "XYZ"[i], rad[i] * 2);
      return;
    }
  }
  for (int i = 0; i < 3; i++) {
    cfg.hard[i] = clamp16((mx[i] + mn[i]) / 2);
    cfg.scale[i] = clamp16(1000.f * avg / rad[i]);
  }
  saveConfig(); publishConfig();
  Serial.printf("Calibration saved: hard-iron %d %d %d mG, scale %d %d %d\n",
                cfg.hard[0], cfg.hard[1], cfg.hard[2], cfg.scale[0], cfg.scale[1], cfg.scale[2]);
}
void calClear() {
  calibrating = false; calRejected = false;
  for (int i = 0; i < 3; i++) { cfg.hard[i] = 0; cfg.scale[i] = 1000; }
  saveConfig(); publishConfig();
  Serial.println("Calibration cleared.");
}

// Shared by Modbus and the web page.
bool writeConfigRegister(uint16_t a, int16_t v) {
  switch (a) {
    case C_DECLINATION:    cfg.declination = constrain(v, -1800, 1800); break;
    case C_HEADING_OFFSET: cfg.headingOffset = constrain(v, -3600, 3600); break;
    case C_HARD_X: case C_HARD_Y: case C_HARD_Z: cfg.hard[a - C_HARD_X] = v; break;
    case C_SCALE_X: case C_SCALE_Y: case C_SCALE_Z: cfg.scale[a - C_SCALE_X] = constrain(v, 100, 10000); break;
    case C_FILTER:         cfg.filter = constrain(v, 0, 95); break;
    case C_COMMAND:
      if (v == 1) calStart(); else if (v == 2) calFinish();
      else if (v == 3) calibrating = false; else if (v == 4) calClear();
      setHregInternal(C_COMMAND, 0);
      return true;
    case C_ACC_MAP_X: case C_ACC_MAP_Y: case C_ACC_MAP_Z:
    case C_MAG_MAP_X: case C_MAG_MAP_Y: case C_MAG_MAP_Z: {
      // Applied one axis at a time; only saved once the whole map is valid.
      int8_t* m = a < C_MAG_MAP_X ? cfg.accMap : cfg.magMap;
      m[a < C_MAG_MAP_X ? a - C_ACC_MAP_X : a - C_MAG_MAP_X] = constrain(v, -3, 3);
      filterPrimed = false;
      break;
    }
    case C_GPS_HEADING_OFFSET:
      gpsWriteConfig(a, v);
      setHregInternal(a, (uint16_t)readConfigRegister(a));
      return true;
    default: return false;
  }
  if (validMap(cfg.accMap) && validMap(cfg.magMap)) saveConfig();
  setHregInternal(a, (uint16_t)readConfigRegister(a));
  return true;
}

// Modbus write handler. The returned value is what gets stored in the register.
uint16_t onConfigWrite(TRegister* reg, uint16_t val) {
  if (internalWrite) return val;
  uint16_t a = reg->address.address;
  writeConfigRegister(a, (int16_t)val);
  return (uint16_t)readConfigRegister(a);
}

// ----------------------------- Sensors -------------------------------------
bool initAccel() {
  if (accel.beginI2C(BMA400_ADDR, Wire) != BMA400_OK) return false;
  accel.setRange(BMA400_RANGE_2G);
  accel.setODR(BMA400_ODR_100HZ);
  return true;
}
bool initMag() {
  if (!mag.begin(Wire)) return false;
  mag.softReset();
  // Periodic SET/RESET removes the sensor's own bridge offset and temperature drift.
  mag.enableAutomaticSetReset();
  mag.setFilterBandwidth(100);
  return true;
}

void sample() {
  float a[3] = {0, 0, 0}, m[3] = {0, 0, 0};
  // A missing sensor is retried every few seconds, not every sample: the bus is shared with the GPS modules.
  static uint32_t lastAccTry = 0, lastMagTry = 0;
  constexpr uint32_t SENSOR_RETRY_MS = 5000;
  BusGuard bus;  // whole sample: it's short, and the GPS task polls the same bus

  if (accOk && accel.getSensorData() == BMA400_OK) {
    a[0] = accel.data.accelX * 1000; a[1] = accel.data.accelY * 1000; a[2] = accel.data.accelZ * 1000;
  } else if (accOk || millis() - lastAccTry >= SENSOR_RETRY_MS) {
    lastAccTry = millis();
    accOk = initAccel();
  }

  uint32_t rx, ry, rz;
  if (magOk && mag.getMeasurementXYZ(&rx, &ry, &rz)) {
    // 18-bit, offset binary, +/-8 G full scale -> milligauss
    m[0] = ((int32_t)rx - 131072) * (8000.f / 131072.f);
    m[1] = ((int32_t)ry - 131072) * (8000.f / 131072.f);
    m[2] = ((int32_t)rz - 131072) * (8000.f / 131072.f);
  } else if (magOk || millis() - lastMagTry >= SENSOR_RETRY_MS) {
    lastMagTry = millis();
    magOk = initMag();
  }
  rawAcc = {a[0], a[1], a[2]};
  rawMag = {m[0], m[1], m[2]};

  // While a map is being edited it may be temporarily invalid; keep the last good output.
  if (!validMap(cfg.accMap) || !validMap(cfg.magMap)) return;

  Vec3 acc = remap(a, cfg.accMap);
  Vec3 magRaw = remap(m, cfg.magMap);

  if (calibrating && magOk) {
    calMin = {min(calMin.x, magRaw.x), min(calMin.y, magRaw.y), min(calMin.z, magRaw.z)};
    calMax = {max(calMax.x, magRaw.x), max(calMax.y, magRaw.y), max(calMax.z, magRaw.z)};
    if (millis() - calStartMs > CAL_TIMEOUT_MS) calFinish();
  }

  Vec3 mc = {(magRaw.x - cfg.hard[0]) * cfg.scale[0] / 1000.f,
             (magRaw.y - cfg.hard[1]) * cfg.scale[1] / 1000.f,
             (magRaw.z - cfg.hard[2]) * cfg.scale[2] / 1000.f};

  // Low-pass the vectors (not the angle) so 359->0 wraparound is handled correctly.
  float k = filterPrimed ? cfg.filter / 100.f : 0.f;
  accF = {accF.x * k + acc.x * (1 - k), accF.y * k + acc.y * (1 - k), accF.z * k + acc.z * (1 - k)};
  magF = {magF.x * k + mc.x * (1 - k), magF.y * k + mc.y * (1 - k), magF.z * k + mc.z * (1 - k)};
  filterPrimed = true;

  // Tilt compensation (Freescale AN4248), in NED body axes: x fwd, y right, z down.
  // Body frame here is x fwd, y left, z up, so flip y and z. Gravity = -accel.
  float Gx = -accF.x, Gy = accF.y, Gz = accF.z;
  float Bx = magF.x, By = -magF.y, Bz = -magF.z;
  float roll = atan2f(Gy, Gz);
  float sr = sinf(roll), cr = cosf(roll);
  float pitch = atan2f(-Gx, Gy * sr + Gz * cr);
  float sp = sinf(pitch), cp = cosf(pitch);
  float yaw = atan2f(Bz * sr - By * cr, Bx * cp + By * sp * sr + Bz * sp * cr);

  float magHeading = degrees(yaw) + cfg.headingOffset / 10.f;
  float trueHeading = magHeading + cfg.declination / 10.f;
  float field = sqrtf(magF.x * magF.x + magF.y * magF.y + magF.z * magF.z);

  uint16_t status = (accOk ? ST_ACC_OK : 0) | (magOk ? ST_MAG_OK : 0) |
                    (calibrating ? ST_CALIBRATING : 0) | (calStored() ? ST_CAL_STORED : 0) |
                    (calRejected ? ST_CAL_REJECTED : 0);
  uint32_t up = millis() / 1000;

  uint16_t v[R_LIVE_COUNT] = {
    wrap3600(trueHeading),
    (uint16_t)clamp16(degrees(pitch) * 10), (uint16_t)clamp16(degrees(roll) * 10),
    wrap3600(magHeading),
    (uint16_t)clamp16(magF.x), (uint16_t)clamp16(magF.y), (uint16_t)clamp16(magF.z),
    (uint16_t)clamp16(accF.x), (uint16_t)clamp16(accF.y), (uint16_t)clamp16(accF.z),
    (uint16_t)clamp16(field), status, ++counter,
    (uint16_t)(up >> 16), (uint16_t)(up & 0xFFFF),
  };
  memcpy(live, v, sizeof(live));
  for (uint16_t i = 0; i < R_LIVE_COUNT; i++) { mb.Ireg(i, live[i]); mb.Hreg(i, live[i]); }

  static uint32_t lastPrint = 0;
  if (millis() - lastPrint >= 500) {
    lastPrint = millis();
    if (printRaw)
      Serial.printf("raw acc mg %7.0f %7.0f %7.0f | raw mag mG %7.1f %7.1f %7.1f\n",
                    rawAcc.x, rawAcc.y, rawAcc.z, rawMag.x, rawMag.y, rawMag.z);
    else
      Serial.printf("hdg %5.1f  mag %5.1f  pitch %5.1f  roll %5.1f  |B| %4.0f mG  st 0x%02X%s\n",
                    live[R_HEADING] / 10.f, live[R_MAG_HEADING] / 10.f, degrees(pitch), degrees(roll),
                    field, status, calibrating ? "  [CALIBRATING]" : "");
  }
}

// ----------------------------- Status JSON (for the web page) --------------
static void ip4(char* out, const uint8_t b[4]) { sprintf(out, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]); }

size_t buildStatusJson(char* buf, size_t len) {
  size_t n = 0;
  auto add = [&](const char* fmt, auto... args) {
    if (n < len) n += snprintf(buf + n, len - n, fmt, args...);
  };
  add("{\"live\":[");
  for (int i = 0; i < R_LIVE_COUNT; i++) add(i ? ",%d" : "%d", (i == R_STATUS || i >= R_COUNTER) ? (int)live[i] : (int)(int16_t)live[i]);
  add("],\"gpsLive\":[");
  // Signed registers: pitch (3) and rel N/E/D (4..6), relative to GPS_REG_BASE.
  for (int i = 0; i < GPS_REG_COUNT; i++) add(i ? ",%d" : "%d", (i >= 3 && i <= 6) ? (int)(int16_t)gpsLive[i] : (int)gpsLive[i]);
  add("],");
  if (n < len) n += gpsJson(buf + n, len - n);
  add(",\"cfg\":{");
  for (uint16_t a = C_DECLINATION; a < C_END; a++) add(a == C_DECLINATION ? "\"%u\":%d" : ",\"%u\":%d", a, readConfigRegister(a));
  add("},\"raw\":{\"acc\":[%.0f,%.0f,%.0f],\"mag\":[%.1f,%.1f,%.1f]}",
      rawAcc.x, rawAcc.y, rawAcc.z, rawMag.x, rawMag.y, rawMag.z);
  if (calibrating)
    add(",\"cal\":{\"active\":true,\"elapsed\":%lu,\"timeout\":%lu,\"span\":[%.0f,%.0f,%.0f]}",
        (millis() - calStartMs) / 1000, CAL_TIMEOUT_MS / 1000,
        max(0.f, calMax.x - calMin.x), max(0.f, calMax.y - calMin.y), max(0.f, calMax.z - calMin.z));
  else
    add(",\"cal\":{\"active\":false,\"rejected\":%s}", calRejected ? "true" : "false");
  char ip[16], mask[16], gw[16], dns[16], cur[16];
  ip4(ip, net.ip); ip4(mask, net.mask); ip4(gw, net.gw); ip4(dns, net.dns);
  IPAddress c = Ethernet.localIP();
  sprintf(cur, "%u.%u.%u.%u", c[0], c[1], c[2], c[3]);
  add(",\"net\":{\"dhcp\":%s,\"ip\":\"%s\",\"mask\":\"%s\",\"gw\":\"%s\",\"dns\":\"%s\",\"current\":\"%s\","
      "\"mac\":\"%02X:%02X:%02X:%02X:%02X:%02X\",\"link\":%s}",
      net.dhcp ? "true" : "false", ip, mask, gw, dns, cur,
      macAddr[0], macAddr[1], macAddr[2], macAddr[3], macAddr[4], macAddr[5],
      Ethernet.linkStatus() == LinkON ? "true" : "false");
  add("}");
  return n;
}

// ----------------------------- Ethernet ------------------------------------
bool startNetwork(uint32_t dhcpTimeout) {
  if (!net.dhcp) {
    Ethernet.begin(macAddr, IPAddress(net.ip), IPAddress(net.dns), IPAddress(net.gw), IPAddress(net.mask));
    return true;
  }
  return Ethernet.begin(macAddr, dhcpTimeout, 4000);
}

void initEthernet() {
  pinMode(PIN_FUNC_PWREN, OUTPUT);
  digitalWrite(PIN_FUNC_PWREN, HIGH);
  delay(50);
  pinMode(PIN_ETH_RST, OUTPUT);
  digitalWrite(PIN_ETH_RST, LOW);  delay(10);
  digitalWrite(PIN_ETH_RST, HIGH); delay(200);

  Ethernet.init(PIN_ETH_CS);
  esp_read_mac(macAddr, ESP_MAC_ETH);  // factory-unique MAC reserved for Ethernet

  Serial.printf("Ethernet MAC %02X:%02X:%02X:%02X:%02X:%02X, %s\n",
                macAddr[0], macAddr[1], macAddr[2], macAddr[3], macAddr[4], macAddr[5],
                net.dhcp ? "requesting DHCP..." : "static IP");
  if (startNetwork(15000)) {
    ethUp = true;
    Serial.print("IP address: "); Serial.println(Ethernet.localIP());
    return;
  }
  if (Ethernet.hardwareStatus() == EthernetNoHardware)
    Serial.println("W5500 not found. Check the function board power jumper (ALT PWR EN0 -> G5) and slot.");
  else if (Ethernet.linkStatus() == LinkOFF)
    Serial.println("No Ethernet link. Is the cable plugged in? Will retry.");
  else
    Serial.println("DHCP failed. Will retry.");
}

void serviceEthernet() {
  static uint32_t lastTry = 0, lastLinkCheck = 0;
  static bool linkWasUp = true;

  // Cable unplugged (or the port moved to another VLAN): drop the address and get a
  // fresh one as soon as the link returns, instead of keeping a stale lease.
  if (millis() - lastLinkCheck >= 500 && Ethernet.hardwareStatus() != EthernetNoHardware) {
    lastLinkCheck = millis();
    bool linkUp = Ethernet.linkStatus() != LinkOFF;
    if (!linkUp && linkWasUp) {
      Serial.println("Ethernet link lost.");
      ethUp = false;
    } else if (linkUp && !linkWasUp) {
      Serial.println(net.dhcp ? "Ethernet link restored, requesting new DHCP address..." : "Ethernet link restored.");
      lastTry = millis() - 10001;  // retry immediately
    }
    linkWasUp = linkUp;
  }

  if (!ethUp) {
    if (millis() - lastTry > 10000 && linkWasUp && Ethernet.hardwareStatus() != EthernetNoHardware) {
      lastTry = millis();
      if (startNetwork(5000)) {
        ethUp = true;
        Serial.print("IP address: "); Serial.println(Ethernet.localIP());
      } else {
        Serial.println("DHCP failed. Will retry.");
      }
    }
    return;
  }
  if (net.dhcp) Ethernet.maintain();  // DHCP lease renewal
  mb.task();
  webService();
}

// ----------------------------- Serial console ------------------------------
void scanI2C();

void handleSerial() {
  if (!Serial.available()) return;
  char c = Serial.read();
  switch (c) {
    case 'c': calStart(); break;
    case 'f': calFinish(); break;
    case 'x': calClear(); break;
    case 'r': printRaw = !printRaw; break;
    case 'n':
      net = NetConfig();
      saveNetConfig();
      Serial.println("Network reset to DHCP. Rebooting...");
      delay(200); ESP.restart();
      break;
    case 'i':
      Serial.print("IP: "); Serial.println(ethUp ? Ethernet.localIP() : IPAddress(0, 0, 0, 0));
      Serial.printf("accel %s, mag %s, link %s, %s\n", accOk ? "ok" : "MISSING", magOk ? "ok" : "MISSING",
                    Ethernet.linkStatus() == LinkON ? "up" : "down", net.dhcp ? "DHCP" : "static");
      gpsPrintInfo();
      break;
    case 'd':
      gpsToggleDebug();
      break;
    case 'g':
      gpsMoveToRoverAddress();
      scanI2C();
      break;
    case '?': case 'h':
      Serial.println("c=start cal  f=finish cal  x=clear cal  r=toggle raw  i=info  n=reset network to DHCP\n"
                     "g=move the ONLY connected GPS module from 0x42 to 0x43 (one-time rover setup)  d=toggle GPS library error output");
      break;
  }
}

void scanI2C() {
  BusGuard bus;
  Serial.print("I2C devices:");
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) Serial.printf(" 0x%02X", a);
  }
  Serial.println();
}

// ----------------------------- Arduino entry points ------------------------
void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== Modbus TCP Compass ===  (send '?' for commands)");

  prefs.begin("compass", false);
  loadConfig();
  loadNetConfig();

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_HZ);
  scanI2C();
  accOk = initAccel();
  magOk = initMag();
  Serial.printf("BMA400 %s, MMC5983MA %s\n", accOk ? "ok" : "NOT FOUND", magOk ? "ok" : "NOT FOUND");
  gpsBegin();

  initEthernet();

  mb.server(MODBUS_PORT);
  mb.addIreg(0, 0, GPS_REG_BASE + GPS_REG_COUNT);   // compass, reserved gap, GPS
  mb.addHreg(0, 0, GPS_REG_BASE + GPS_REG_COUNT);
  mb.addHreg(C_DECLINATION, 0, C_COUNT);
  publishConfig();
  mb.onSetHreg(C_DECLINATION, onConfigWrite, C_COUNT);

  webBegin();
}

void loop() {
  static uint32_t lastSample = 0;
  if (millis() - lastSample >= SAMPLE_PERIOD_MS) {
    lastSample = millis();
    sample();
    gpsRegisters(gpsLive);
    for (uint16_t i = 0; i < GPS_REG_COUNT; i++) { mb.Ireg(GPS_REG_BASE + i, gpsLive[i]); mb.Hreg(GPS_REG_BASE + i, gpsLive[i]); }
  }
  serviceEthernet();
  handleSerial();
}
