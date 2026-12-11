// Minimal HTTP server on the W5500 for the compass web page.
//   GET  /             web page
//   GET  /api/status   live data + settings (JSON)
//   POST /api/config   form body "<register>=<value>&..." (config registers 100+)
//   POST /api/network  form body dhcp=0|1&ip=&mask=&gw=&dns=  (saves, then reboots)
//   POST /api/reboot

#include <Arduino.h>
#include <Ethernet.h>
#include "config.h"
#include "app.h"
#include "page.h"

static EthernetServer http(HTTP_PORT);
static bool rebootPending = false;
static uint32_t rebootAt = 0;

void webBegin() { http.begin(); }

// The Ethernet library's write() silently truncates anything larger than the
// W5500 socket buffer, so always send in small pieces.
static void sendAll(EthernetClient& c, const uint8_t* data, size_t len) {
  while (len && c.connected()) {
    size_t n = min(len, (size_t)1024);
    c.write(data, n);
    data += n; len -= n;
  }
}
static void sendHeader(EthernetClient& c, int code, const char* type, size_t len) {
  char h[192];
  int n = snprintf(h, sizeof(h),
                   "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %u\r\n"
                   "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
                   code, code == 200 ? "OK" : (code == 404 ? "Not Found" : "Bad Request"), type, (unsigned)len);
  sendAll(c, (const uint8_t*)h, n);
}
static void sendText(EthernetClient& c, int code, const char* type, const char* body) {
  size_t len = strlen(body);
  sendHeader(c, code, type, len);
  sendAll(c, (const uint8_t*)body, len);
}
static void sendStatus(EthernetClient& c) {
  static char buf[1400];
  size_t n = buildStatusJson(buf, sizeof(buf));
  sendHeader(c, 200, "application/json", n);
  sendAll(c, (const uint8_t*)buf, n);
}

// Iterate "key=value&key=value" pairs (values are plain numbers / dotted IPs, no escaping needed).
template <typename F>
static void forEachPair(String body, F fn) {
  int start = 0;
  while (start < (int)body.length()) {
    int amp = body.indexOf('&', start);
    if (amp < 0) amp = body.length();
    String pair = body.substring(start, amp);
    int eq = pair.indexOf('=');
    if (eq > 0) fn(pair.substring(0, eq), pair.substring(eq + 1));
    start = amp + 1;
  }
}

static bool parseIp(const String& s, uint8_t out[4]) {
  int v[4];
  char tail;
  if (sscanf(s.c_str(), "%d.%d.%d.%d%c", &v[0], &v[1], &v[2], &v[3], &tail) != 4) return false;
  for (int i = 0; i < 4; i++) {
    if (v[i] < 0 || v[i] > 255) return false;
    out[i] = v[i];
  }
  return true;
}

static void handleNetwork(EthernetClient& c, const String& body) {
  NetConfig n = net;
  bool ok = true;
  forEachPair(body, [&](const String& k, const String& v) {
    if (k == "dhcp") n.dhcp = v.toInt() ? 1 : 0;
    else if (k == "ip") ok &= parseIp(v, n.ip);
    else if (k == "mask") ok &= parseIp(v, n.mask);
    else if (k == "gw") ok &= parseIp(v, n.gw);
    else if (k == "dns") ok &= parseIp(v, n.dns);
  });
  if (!ok) { sendText(c, 400, "application/json", "{\"ok\":false,\"error\":\"Invalid IP address\"}"); return; }
  net = n;
  saveNetConfig();
  sendText(c, 200, "application/json", "{\"ok\":true}");
  rebootPending = true; rebootAt = millis() + 1000;
}

void webService() {
  if (rebootPending && (int32_t)(millis() - rebootAt) >= 0) ESP.restart();

  EthernetClient c = http.available();
  if (!c) return;

  // Read request line + headers.
  String line, method, path;
  int contentLength = 0;
  bool first = true;
  uint32_t t0 = millis();
  while (c.connected() && millis() - t0 < 2000) {
    if (!c.available()) { delay(1); continue; }
    char ch = c.read();
    if (ch == '\r') continue;
    if (ch != '\n') { if (line.length() < 256) line += ch; continue; }
    if (first) {
      int s1 = line.indexOf(' '), s2 = line.indexOf(' ', s1 + 1);
      method = line.substring(0, s1);
      path = line.substring(s1 + 1, s2 < 0 ? line.length() : s2);
      first = false;
    } else if (line.length() == 0) {
      break;
    } else {
      String lower = line; lower.toLowerCase();
      if (lower.startsWith("content-length:")) contentLength = lower.substring(15).toInt();
    }
    line = "";
  }
  String body;
  contentLength = constrain(contentLength, 0, 1024);
  while ((int)body.length() < contentLength && c.connected() && millis() - t0 < 3000) {
    if (c.available()) body += (char)c.read(); else delay(1);
  }

  if (method == "GET" && (path == "/" || path == "/index.html")) {
    sendHeader(c, 200, "text/html; charset=utf-8", sizeof(PAGE_HTML) - 1);
    sendAll(c, (const uint8_t*)PAGE_HTML, sizeof(PAGE_HTML) - 1);
  } else if (method == "GET" && path == "/api/status") {
    sendStatus(c);
  } else if (method == "POST" && path == "/api/config") {
    forEachPair(body, [](const String& k, const String& v) { writeConfigRegister(k.toInt(), v.toInt()); });
    sendStatus(c);
  } else if (method == "POST" && path == "/api/network") {
    handleNetwork(c, body);
  } else if (method == "POST" && path == "/api/reboot") {
    sendText(c, 200, "application/json", "{\"ok\":true}");
    rebootPending = true; rebootAt = millis() + 500;
  } else {
    sendText(c, 404, "text/plain", "Not found");
  }
  delay(1);
  c.stop();
}
