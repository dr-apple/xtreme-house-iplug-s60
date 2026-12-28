// xtreme house iPlug S60 - eigene Firmware für den Zwischenstecker Sonoff S60 (ESP32-C3, ein Relais, CSE7766)
// Schalten, messen, Verbrauch zählen, Taster mit Gesten, Überlastschutz, Countdown und ein abschaltbarer
// Bluetooth-Proxy. Weboberfläche und Update kommen aus xtreme-house-core.

#include <Arduino.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <Update.h>
#include <driver/gpio.h>
#include <esp_flash.h>
#include <esp_ota_ops.h>
#include <nvs.h>
#include <soc/usb_serial_jtag_reg.h>
#include <time.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include "logic.h"
#include "wifi_join.h"

// Der Flash hängt mit zwei Datenleitungen am Chip. Mit "qio" liest die Firmware nur Datenmüll: nichts bleibt gespeichert,
// Updates scheitern, und die Arduino-Basis löscht den vermeintlich defekten Speicher samt Werkskalibrierung.
#ifdef CONFIG_ESPTOOLPY_FLASHMODE_QIO
#error "S60: board_build.flash_mode = dio setzen"
#endif
#include "ui.h"
#include "ble_proxy.h"
#include <secure_io.h>
#include <web_auth.h>

// Startwerte für WLAN und MQTT nur im lokalen Build (env:local), nie in der verteilten Firmware
#ifdef USE_SECRETS
#include "secrets.h"
#else
#define WIFI1_SSID ""
#define WIFI1_PASS ""
#define WIFI2_SSID ""
#define WIFI2_PASS ""
#define MQTT_HOST ""
#define MQTT_USER ""
#define MQTT_PASS ""
#endif

#define FW_VERSION "0.1.2"
#define DEFAULT_NAME "iPlug S60"
#define UPD_REPO "dr-apple/xtreme-house-iplug-s60"
#define FW_USER_AGENT "xhs60-firmware"
#include <github_update.h>
#include <web_update.h>
#include <device_ip.h>
#include <device_button.h>
#include <wifi_scan.h>
#include <host_name.h>

static const char *MODEL = "iPlug S60";
static const char *EXPORT_FORMAT = "xhs60-config";
static const char *AP_SSID = "XHS60-Setup";
static const uint32_t AP_AFTER_MS = 30000;  // ohne WLAN nach 30 s Setup-Netz öffnen

// ---------------------------------------------------------------- Anschlüsse des Sonoff S60
static const gpio_num_t PIN_RELAY = GPIO_NUM_4, PIN_LED = GPIO_NUM_5, PIN_BUTTON = GPIO_NUM_9;
static const gpio_num_t PIN_BOARD[] = {GPIO_NUM_6, GPIO_NUM_10, GPIO_NUM_19};  // Platinenausführung
static const int PIN_METER_RX = 7;

// MQTT-Kennungen: Ausgang xhs60_<id>, Taster xhs60_<id>_in, wie beim xtreme house 2.5
static String gBase, gIn;

struct Gewerk { const char *icon; const char *devclass; };
static const Gewerk GEW[] = {
    {"mdi:power-socket-de", "outlet"}, {"mdi:lightbulb", ""}, {"mdi:heat-wave", ""}, {"mdi:radiator", ""},
    {"mdi:fan", ""}, {"mdi:pump", ""}, {"mdi:speaker", ""}, {"mdi:toggle-switch", ""},
};
static const uint8_t NUM_GEW = sizeof(GEW) / sizeof(GEW[0]);

enum : uint8_t { IN_AUS = 0, IN_TASTER = 3, IN_MEHR = 4 };  // Nummern wie beim 16-Kanal-Eingang
enum : uint8_t { PON_AUS = 0, PON_EIN = 1, PON_LETZTER = 2 };
enum : uint8_t { LED_FAULT = 0, LED_RELAY = 1 };

// ---------------------------------------------------------------- Einstellungen (Werksspeicher des ESP32, Bereich "xhs60")
struct Settings {
  uint32_t magic;
  char gname[25];
  char groom[25];
  uint8_t gewerk, powerOn, led, bt;
  uint8_t btnType, btnLink, longRelease;
  uint16_t holdMs;
  uint16_t maxPower;  // Watt
};
struct NetCfg {
  uint32_t magic;
  char ssid1[33], pass1[65], ssid2[33], pass2[65];
  char mqttHost[65];
  uint16_t mqttPort;
  char mqttUser[33], mqttPass[65];
};
struct Energy {
  uint32_t magic;
  uint16_t day;
  uint16_t spare;
  double tot, per[NUM_PER];  // Wh, per: heute, Woche, Monat, Jahr
};
static const uint32_t SET_MAGIC = 0x53363031, NET_MAGIC = 0x4E455431, EN_MAGIC = 0x454E4531;

static Preferences prefs;
static Settings cfg, cfgNew;
static volatile bool cfgNewPending = false;
static NetCfg net;
static XhWebAuth auth;
static Energy energy;

// Webserver und loop() laufen in verschiedenen Tasks. Wer Einstellungen ändert oder im Webserver liest, sperrt vorher
static SemaphoreHandle_t cfgMutex = xSemaphoreCreateRecursiveMutex();
struct CfgLock {
  CfgLock() { xSemaphoreTakeRecursive(cfgMutex, portMAX_DELAY); }
  ~CfgLock() { xSemaphoreGiveRecursive(cfgMutex); }
};

static uint32_t clampU(long v, long lo, long hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void copyStr(char *dst, size_t n, const String &s) {
  memset(dst, 0, n);
  size_t len = min((size_t)s.length(), n - 1);
  while (len && len < s.length() && ((uint8_t)s[len] & 0xC0) == 0x80) len--;  // Umlaute nicht zerschneiden
  memcpy(dst, s.c_str(), len);
}
static String cleanName(const String &in) {
  String o;
  for (size_t i = 0; i < in.length(); i++) {
    const char c = in[i];
    if (c == '"' || c == '\\' || (uint8_t)c < 32) continue;
    o += c;
  }
  o.trim();
  return o;
}

static void loadDefaults(Settings &s) {
  memset(&s, 0, sizeof(s));
  s.magic = SET_MAGIC;
  s.powerOn = PON_LETZTER;
  s.btnType = IN_TASTER;
  s.btnLink = 1;
  s.holdMs = 800;
  s.maxPower = 3500;
}
// Alle Werte in gültige Grenzen bringen (Import, alte Stände)
static void sanitize(Settings &s) {
  s.gname[24] = s.groom[24] = 0;
  if (!s.gname[0]) strcpy(s.gname, DEFAULT_NAME);
  if (s.gewerk >= NUM_GEW) s.gewerk = 0;
  if (s.powerOn > PON_LETZTER) s.powerOn = PON_LETZTER;
  if (s.btnType != IN_AUS && s.btnType != IN_MEHR) s.btnType = IN_TASTER;
  s.led = s.led ? 1 : 0;
  s.bt = s.bt ? 1 : 0;
  s.btnLink = s.btnLink ? 1 : 0;
  s.longRelease = s.longRelease ? 1 : 0;
  s.holdMs = clampU(s.holdMs, 100, 5000);
  s.maxPower = clampU(s.maxPower, 100, 4000);
}

static void saveSettings() { prefs.putBytes("set", &cfg, sizeof(cfg)); }
static void saveNet() {
  net.magic = NET_MAGIC;
  prefs.putBytes("net", &net, sizeof(net));
}
template <typename T>
static bool loadBlob(const char *key, T &d) {
  return prefs.getBytesLength(key) == sizeof(T) && prefs.getBytes(key, &d, sizeof(T)) == sizeof(T);
}
static void loadAll() {
  if (!loadBlob("set", cfg) || cfg.magic != SET_MAGIC) loadDefaults(cfg);
  sanitize(cfg);
  if (!loadBlob("net", net) || net.magic != NET_MAGIC) {
    memset(&net, 0, sizeof(net));
    copyStr(net.ssid1, sizeof(net.ssid1), WIFI1_SSID);
    copyStr(net.pass1, sizeof(net.pass1), WIFI1_PASS);
    copyStr(net.ssid2, sizeof(net.ssid2), WIFI2_SSID);
    copyStr(net.pass2, sizeof(net.pass2), WIFI2_PASS);
    copyStr(net.mqttHost, sizeof(net.mqttHost), MQTT_HOST);
    copyStr(net.mqttUser, sizeof(net.mqttUser), MQTT_USER);
    copyStr(net.mqttPass, sizeof(net.mqttPass), MQTT_PASS);
    net.mqttPort = 1883;
#ifdef USE_SECRETS
    saveNet();  // gleich merken, damit danach die verteilte Firmware ohne Startwerte läuft
#endif
  }
  if (!net.mqttPort) net.mqttPort = 1883;
  if (!loadBlob("auth", auth) || auth.enabled != 1) memset(&auth, 0, sizeof(auth));
  if (!loadBlob("energy", energy) || energy.magic != EN_MAGIC) memset(&energy, 0, sizeof(energy));
  energy.magic = EN_MAGIC;
}

// ---------------------------------------------------------------- Zustand
static WiFiClient wifiClient;
static PubSubClient mqtt(wifiClient);

static bool apOn = false;
static uint32_t wifiLostSince = 0;
static volatile bool restartPending = false, factoryPending = false;
static volatile uint32_t restartAt = 0;
static bool dirtyOut = false, dirtyIn = false, dirtySet = false;
static uint8_t pubStep = 0;  // nächster Schritt der Discovery, 0 = fertig

static Key key;
static Countdown countdown;
static Overload overload;
static Calib calib;
static bool btFailed = false;

static bool btnTaster() { return cfg.btnType != IN_AUS; }
static bool btnMulti() { return cfg.btnType == IN_MEHR; }

static void scheduleRestart() {
  restartAt = millis() + 1500;
  restartPending = true;
}

// ---------------------------------------------------------------- Relais
// Der Ausgang ist außer beim Umschalten festgehalten (gpio_hold). So bleibt das angeschlossene Gerät bei Neustart,
// Update oder Absturz ohne Unterbrechung an. Der Zustand steht dafür im RAM, der einen Neustart übersteht
struct Warm { uint32_t magic, on, inv; };
static RTC_NOINIT_ATTR Warm warm;
static const uint32_t WARM_MAGIC = 0x53363057;

enum : uint8_t { PROT_OK = 0, PROT_LOAD = 1 };
static uint8_t prot = PROT_OK;
static bool outOn = false;

static void relayPin(bool on) {
  gpio_set_level(PIN_RELAY, on);
  gpio_set_direction(PIN_RELAY, GPIO_MODE_OUTPUT);
  gpio_hold_dis(PIN_RELAY);
  gpio_set_level(PIN_RELAY, on);
  gpio_hold_en(PIN_RELAY);
  warm.magic = WARM_MAGIC;
  warm.on = on;
  warm.inv = ~(uint32_t)on;
}
static void relaySet(bool on) {
  dirtyOut = true;
  if (outOn == on) return;
  outOn = on;
  relayPin(on);
  prefs.putBool("relay", on);
}
static void switchCmd(bool on) {
  if (on && prot != PROT_OK) {  // nach einer Überlast hebt der nächste Befehl die Sperre auf
    prot = PROT_OK;
    dirtySet = true;
  }
  relaySet(on);
}

// ---------------------------------------------------------------- Messung
struct Meter {
  bool ok = false;
  float v = 0, a = 0, p = 0, s = 0, q = 0, pf = NAN, temp = NAN;
};
static Meter meter;
static Cse7766 cse;
static float pubP = -99;
static uint32_t measPubAt = 0;
#ifdef XHS60_SIM
static float simLoad = 0;
static bool simDead = false;
#endif

// Werkskalibrierung von Sonoff und Platinenausführung lesen. Der Bereich gehört der Originalfirmware: nur lesen
static bool flashReadable() {
  uint8_t b = 0;
  const esp_partition_t *app = esp_ota_get_running_partition();
  return app && esp_flash_read(nullptr, &b, app->address, 1) == ESP_OK && b == 0xE9;  // Kennung am Anfang jeder Firmware
}

// Die Arduino-Basis löscht den Speicher, wenn er ihr voll oder zu neu erscheint. Dort liegt auch die Werkskalibrierung,
// deshalb diese beiden Meldungen umwandeln: dann bleibt alles, wie es ist
extern "C" esp_err_t __real_nvs_flash_init(void);
extern "C" esp_err_t __wrap_nvs_flash_init(void) {
  const esp_err_t e = __real_nvs_flash_init();
  return e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND ? ESP_FAIL : e;
}

// Sonst bestätigt die Arduino-Basis eine neue Firmware sofort. Das macht bootDone(), wenn sie wirklich läuft
extern "C" bool verifyRollbackLater() { return true; }

static void loadCalibration() {
  CLEAR_PERI_REG_MASK(USB_SERIAL_JTAG_CONF0_REG, USB_SERIAL_JTAG_USB_PAD_ENABLE);  // sonst ist GPIO19 nicht lesbar
  bool high = true;
  for (const gpio_num_t p : PIN_BOARD) pinMode(p, INPUT_PULLUP);
  delayMicroseconds(100);
  for (const gpio_num_t p : PIN_BOARD) high &= digitalRead(p);
  calib.factor = high ? 1.0f : 1.02f;
  nvs_handle_t h;
  if (nvs_open("user_unusual", NVS_READONLY, &h) != ESP_OK) return;
  size_t n = 0;
  if (nvs_get_blob(h, "content", nullptr, &n) == ESP_OK && n && n < 16384) {
    char *b = (char *)calloc(1, n + 1);
    if (b && nvs_get_blob(h, "content", b, &n) == ESP_OK) {
      for (size_t i = 0; i < n; i++)
        if (!b[i]) b[i] = ' ';  // eine Null mitten im Text würde die Suche beenden
      calib.parse(b);
    }
    free(b);
  }
  nvs_close(h);
}

static uint16_t today() {
  const time_t t = time(nullptr);
  if (t < 1700000000) return 0;  // Uhrzeit noch nicht bekannt
  struct tm l;
  localtime_r(&t, &l);
  return dayNumber(l.tm_year, l.tm_yday);
}

static void saveEnergy(bool force) {
  static uint32_t at = 0;
  static double saved = -1;
  static uint16_t day = 0;
  if (saved < 0) {
    saved = energy.tot;
    day = energy.day;
  }
  if (!force && day == energy.day && millis() - at < 300000UL) return;
  at = millis();
  if (day == energy.day && fabs(energy.tot - saved) < (force ? 0.001 : 0.5)) return;
  saved = energy.tot;
  day = energy.day;
  prefs.putBytes("energy", &energy, sizeof(energy));
}

static void measureTick() {
  static uint32_t frameAt = 0, byteAt = 0, tickAt = 0;
  static double sv = 0, sa = 0, sp = 0;
  static uint16_t cnt = 0;
  const uint32_t now = millis();
  while (Serial1.available()) {
    if (now - byteAt > 200) cse.gap();
    byteAt = now;
    if (!cse.feed(Serial1.read())) continue;
    frameAt = stamp(now);
    const float rp = cse.p * calib.factor;
    const float p = max(0.0f, calib.apply(Calib::WATT, rp, rp));
    // Bei offenem Relais ist die Last sicher 0, der Chip zeigt dann nur Grundrauschen
    if (outOn) {
      sp += rp > 0 ? p : 0;
      sa += cse.a > 0 ? max(0.0f, calib.apply(Calib::AMP, cse.a, rp)) : 0;
      const double wh = cse.wh * calib.factor * (rp > 0 ? p / rp : 1);
      energy.tot += wh;
      for (double &x : energy.per) x += wh;
    }
    cse.wh = 0;
    sv += calib.apply(Calib::VOLT, cse.v * calib.factor, rp);
    cnt++;
  }
  if (now - tickAt < 1000) return;
  const uint32_t dt = now - tickAt;
  tickAt = now;
  // Eine Störung ist erst, wenn 5 s lang kein gültiges Paket kommt. Fehlermeldungen des Chips zählen nicht als gültig
  bool ok = frameAt && now - frameAt < 5000;
  if (cnt) {
    meter.v = sv / cnt;
    meter.a = sa / cnt;
    meter.p = sp / cnt;
    sv = sa = sp = cnt = 0;
  }
  if (!ok) meter.v = meter.a = meter.p = 0;
#ifdef XHS60_SIM
  if (simLoad > 0) {
    meter.p = outOn ? simLoad : 0;
    meter.v = 230;
    meter.a = meter.p / 230 / 0.9f;
    ok = true;
    const double wh = (double)meter.p * dt / 3600000.0;
    energy.tot += wh;
    for (double &x : energy.per) x += wh;
  }
  if (simDead) ok = false;
#else
  (void)dt;
#endif
  if (ok != meter.ok) {
    meter.ok = ok;
    dirtySet = true;
  }
  meter.s = meter.v * meter.a;
  // Rauschen kann die Wirkleistung knapp über die Scheinleistung heben
  meter.q = meter.s > meter.p * 1.015f ? sqrtf(meter.s * meter.s - meter.p * meter.p) : 0;
  meter.pf = meter.s > 0 ? min(1.0f, meter.p / meter.s) : NAN;
  meter.temp = temperatureRead();
  if (overload.tick(meter.p, cfg.maxPower, outOn && meter.ok, now)) {
    prot = PROT_LOAD;
    countdown.set(0, now);
    relaySet(false);
    dirtySet = true;
  }
  const uint16_t d = today();
  if (d && d != energy.day) {
    const uint8_t over = periodsOver(energy.day, d);
    for (uint8_t k = 0; k < NUM_PER; k++)
      if ((over >> k) & 1) energy.per[k] = 0;
    energy.day = d;
  }
  saveEnergy(false);
}

// ---------------------------------------------------------------- Taster
struct Queue4 {  // Ereignisse für Home Assistant, loop() sendet sie
  const char *ev[8];
  uint8_t head = 0, cnt = 0;
  void add(const char *e) {
    if (cnt < 8) ev[(head + cnt++) % 8] = e;
  }
};
static Queue4 events;
static int8_t simBtn = -1;  // Testeingabe über /api/input
struct TestPulse { uint32_t start; uint16_t on, off; uint8_t n; };
static TestPulse pulse;

static void onEdge(bool active) {
  dirtyIn = true;
  if (active && cfg.btnLink && !btnMulti()) switchCmd(!outOn);  // schaltet schon beim Drücken
}
static void onGesture(const char *ev) {
  if (!cfg.btnLink) events.add(ev);
  else if (!btnMulti()) return;  // schon beim Drücken erledigt
  else if (!strcmp(ev, "single")) switchCmd(!outOn);
  else events.add(ev);  // die übrigen Gesten bleiben frei für Home Assistant
}
static void applyKey() {
  key.enabled = btnTaster();
  key.multi = btnMulti();
  key.holdMs = cfg.holdMs;
  key.longRelease = cfg.longRelease;
}
static bool readButton(uint32_t now) {
  bool down = gpio_get_level(PIN_BUTTON) == 0;
  CfgLock l;
  if (simBtn >= 0) down = simBtn;
  if (pulse.n && (int32_t)(now - pulse.start) >= 0) {
    const uint32_t t = now - pulse.start, one = (uint32_t)pulse.on + pulse.off;
    if (t >= one * pulse.n) pulse.n = 0;
    else down |= t % one < pulse.on;
  }
  return down;
}

// Fünfmal kurz Strom aus und ein: WLAN vergessen, danach öffnet das Gerät sein Setup-Netz
static void bootCheck() {
  if (esp_reset_reason() != ESP_RST_POWERON) return;
  const uint8_t n = prefs.getUChar("boots", 0) + 1;
  if (n >= 5) {
    memset(net.ssid1, 0, sizeof(net.ssid1));
    memset(net.pass1, 0, sizeof(net.pass1));
    memset(net.ssid2, 0, sizeof(net.ssid2));
    memset(net.pass2, 0, sizeof(net.pass2));
    saveNet();
    prefs.putUChar("boots", 0);
  } else {
    prefs.putUChar("boots", n);
  }
}
static void bootDone() {
  static bool done = false;
  if (done || millis() < 10000) return;
  done = true;
  // Kann sie den Flash nicht lesen, bleibt sie unbestätigt, und der nächste Neustart führt zur vorigen Firmware
  if (flashReadable()) esp_ota_mark_app_valid_cancel_rollback();  // läuft: der Startbereich soll nicht zur alten Firmware zurückkehren
  if (prefs.getUChar("boots", 0)) prefs.putUChar("boots", 0);
}

// ---------------------------------------------------------------- MQTT-Ausgabe
static String availTopic() { return gBase + "/availability"; }

static void pub(const String &topic, const String &payload, bool retain = true) {
  if (topic.startsWith("homeassistant/") && payload.startsWith("{")) {
    const String p = "{\"availability_topic\":\"" + availTopic() + "\"," + payload.substring(1);
    if (!mqtt.publish(topic.c_str(), p.c_str(), retain)) Serial.printf("MQTT zu lang: %s\n", topic.c_str());
    return;
  }
  mqtt.publish(topic.c_str(), payload.c_str(), retain);
}

static const char *statusText() {
  if (prot == PROT_LOAD) return "Überlast: ausgeschaltet";
  if (!meter.ok) return "Messchip antwortet nicht";
  if (btFailed) return "Bluetooth startet nicht";
  return "ok";
}
static const char *calibText() { return calib.factory ? "Werk" : "fehlt"; }

static void publishOut() { pub(gBase + "/ch01/state", outOn ? "ON" : "OFF"); }
static void publishIn() {
  if (!btnTaster()) return;
  // Gekoppelt gehört der einzelne Druck dem Gerät. Bei mehreren Gesten braucht HA den Zustand zum Halten
  const bool report = !cfg.btnLink || btnMulti();
  pub(gIn + "/ch01/state", key.on && report ? "ON" : "OFF");
}
static void publishEvents() {
  while (events.cnt) {
    const char *ev = events.ev[events.head];
    events.head = (events.head + 1) % 8;
    events.cnt--;
    pub(gIn + "/ch01/event/" + ev, String("{\"event_type\":\"") + ev + "\"}", false);
    pub(gIn + "/event", String("{\"ch\":1,\"event_type\":\"") + ev + "\"}", false);
  }
}

static const char *PON_TEXT[] = {"Aus", "Ein", "Letzter Zustand"};
static const char *IN_TEXT[] = {"Aus", "Taster", "Taster mehrfach"};
static const char *LED_TEXT[] = {"Nur Störungen", "Zeigt Schaltzustand"};
static const uint8_t IN_CODE[] = {IN_AUS, IN_TASTER, IN_MEHR};

static void publishSettings() {
  pub(gBase + "/power_on/state", PON_TEXT[cfg.powerOn]);
  pub(gBase + "/led/state", LED_TEXT[cfg.led]);
  pub(gBase + "/bt/state", cfg.bt ? "ON" : "OFF");
  pub(gBase + "/maxp/state", String(cfg.maxPower));
  pub(gBase + "/msg/state", statusText());
  pub(gBase + "/overload/state", prot == PROT_LOAD ? "ON" : "OFF");
  pub(gBase + "/calib/state", calibText());
  pub(gBase + "/countdown/state", String(countdown.active ? countdown.secs : 0));
  pub(gIn + "/hold/state", String(cfg.holdMs));
  pub(gIn + "/ch01/link/state", cfg.btnLink ? "ON" : "OFF");
  pub(gIn + "/ch01/art/state", IN_TEXT[cfg.btnType == IN_AUS ? 0 : cfg.btnType - 2]);
}

static String num(float v, uint8_t digits, bool ok = true) { return ok && !isnan(v) ? String(v, (unsigned int)digits) : String("null"); }
static const char PER_KEY[NUM_PER + 1] = "dwmy";  // heute, Woche, Monat, Jahr
static void publishMeas() {
  String s = "{\"v\":" + num(meter.v, 1, meter.ok) + ",\"p\":" + num(meter.p, 1, meter.ok) + ",\"a\":" + num(meter.a, 2, meter.ok) +
             ",\"s\":" + num(meter.s, 1, meter.ok) + ",\"q\":" + num(meter.q, 1, meter.ok) + ",\"pf\":" + num(meter.pf, 2, meter.ok) +
             ",\"t\":" + num(meter.temp, 1) + ",\"rssi\":" + String(WiFi.RSSI()) + ",\"e\":" + String(energy.tot / 1000, 3u);
  for (uint8_t k = 0; k < NUM_PER; k++) s += String(",\"") + PER_KEY[k] + "\":" + String(energy.per[k] / 1000, 3u);
  pub(gBase + "/meas/state", s + "}");
  pubP = meter.p;
  measPubAt = millis();
}

// ---------------------------------------------------------------- Discovery: alles in einem Gerät
static String device() {
  // Über die MAC erkennt Home Assistant, dass der Bluetooth-Proxy (ESPHome-Integration) dasselbe Gerät ist
  String s = "\"device\":{\"identifiers\":[\"" + gBase + "\"],\"connections\":[[\"mac\",\"" + WiFi.macAddress() + "\"]],\"name\":\"" +
             cfg.gname + "\",\"model\":\"" + MODEL + "\",\"manufacturer\":\"xtreme house\",\"sw_version\":\"" FW_VERSION "\"";
  if (cfg.groom[0]) s += String(",\"suggested_area\":\"") + cfg.groom + "\"";
  return s + "}";
}
static void ent(const char *comp, const String &uid, bool want, const String &body) {
  const String topic = String("homeassistant/") + comp + "/" + uid + "/config";
  if (want) pub(topic, "{\"unique_id\":\"" + uid + "\"," + body + "," + device() + "}");
  else mqtt.publish(topic.c_str(), "", true);
}
static String topics(const String &base) { return "\"command_topic\":\"" + base + "/set\",\"state_topic\":\"" + base + "/state\""; }
static String nm(const char *name, const char *icon, const char *cat) {
  String s = String("\"name\":\"") + name + "\"";
  if (icon) s += String(",\"icon\":\"") + icon + "\"";
  if (cat) s += String(",\"entity_category\":\"") + cat + "\"";
  return s + ",";
}
static void sensor(const char *id, const char *name, const char *key_, const char *unit, const char *cls, const char *state, uint8_t digits,
                   uint8_t kind = 0) {  // 1 = Diagnose, 2 = zuerst deaktiviert
  String b = nm(name, nullptr, kind == 1 ? "diagnostic" : nullptr) + "\"state_topic\":\"" + gBase + "/meas/state\",\"value_template\":\"{{ value_json." +
             key_ + " }}\",\"device_class\":\"" + cls + "\",\"state_class\":\"" + state + "\",\"suggested_display_precision\":" + digits;
  if (unit) b += String(",\"unit_of_measurement\":\"") + unit + "\"";
  if (kind == 2) b += ",\"enabled_by_default\":false";
  ent("sensor", gBase + id, true, b);
}

static void discOut() {
  const Gewerk &g = GEW[cfg.gewerk];
  const char *want = cfg.gewerk == 1 ? "light" : cfg.gewerk == 4 ? "fan" : "switch";
  for (const char *t : {"switch", "light", "fan"})
    if (strcmp(t, want)) ent(t, gBase + "_ch01", false, "");
  String b = String("\"name\":null,\"icon\":\"") + g.icon + "\"," + topics(gBase + "/ch01") + ",\"payload_on\":\"ON\",\"payload_off\":\"OFF\"";
  if (g.devclass[0]) b += String(",\"device_class\":\"") + g.devclass + "\"";
  ent(want, gBase + "_ch01", true, b);
}
static void discMeter() {
  sensor("_ch01_power", "Leistung", "p", "W", "power", "measurement", 1);
  sensor("_ch01_current", "Stromstärke", "a", "A", "current", "measurement", 2);
  sensor("_voltage", "Spannung", "v", "V", "voltage", "measurement", 1);
  sensor("_ch01_today", "Verbrauch heute", "d", "kWh", "energy", "total_increasing", 3);
  sensor("_ch01_week", "Verbrauch Woche", "w", "kWh", "energy", "total_increasing", 3);
  sensor("_ch01_month", "Verbrauch Monat", "m", "kWh", "energy", "total_increasing", 3);
  sensor("_ch01_year", "Verbrauch Jahr", "y", "kWh", "energy", "total_increasing", 3);
  sensor("_ch01_energy", "Verbrauch gesamt", "e", "kWh", "energy", "total_increasing", 3);
}
static void discMeter2() {
  sensor("_apparent", "Scheinleistung", "s", "VA", "apparent_power", "measurement", 1, 2);
  sensor("_reactive", "Blindleistung", "q", "var", "reactive_power", "measurement", 1, 2);
  sensor("_pf", "Leistungsfaktor", "pf", nullptr, "power_factor", "measurement", 2, 2);
  sensor("_temp", "Chip-Temperatur", "t", "°C", "temperature", "measurement", 1, 1);
  sensor("_rssi", "WLAN-Signal", "rssi", "dBm", "signal_strength", "measurement", 0, 1);
}
static void discMain() {
  ent("sensor", gBase + "_msg", true, nm("Meldung", "mdi:shield-check", "diagnostic") + "\"state_topic\":\"" + gBase + "/msg/state\"");
  ent("sensor", gBase + "_calib", true, nm("Kalibrierung", "mdi:tune", "diagnostic") + "\"state_topic\":\"" + gBase + "/calib/state\"");
  ent("binary_sensor", gBase + "_overload", true, nm("Überlast", nullptr, nullptr) + "\"device_class\":\"problem\",\"state_topic\":\"" + gBase + "/overload/state\"");
  ent("select", gBase + "_power_on", true, nm("Einschaltverhalten", "mdi:power-settings", "config") + "\"options\":[\"Aus\",\"Ein\",\"Letzter Zustand\"]," + topics(gBase + "/power_on"));
  ent("select", gBase + "_led", true, nm("LED", "mdi:led-on", "config") + "\"options\":[\"Nur Störungen\",\"Zeigt Schaltzustand\"]," + topics(gBase + "/led"));
  ent("switch", gBase + "_bt", true, nm("Bluetooth-Proxy", "mdi:bluetooth", "config") + topics(gBase + "/bt"));
  ent("number", gBase + "_maxp", true, nm("Überlast-Grenze", "mdi:flash-alert", "config") + "\"min\":100,\"max\":4000,\"step\":10,\"unit_of_measurement\":\"W\",\"mode\":\"box\"," + topics(gBase + "/maxp"));
  ent("number", gBase + "_countdown", true, nm("Countdown", "mdi:timer-outline", nullptr) + "\"min\":0,\"max\":86400,\"step\":1,\"unit_of_measurement\":\"s\",\"mode\":\"box\"," + topics(gBase + "/countdown"));
}
static void discIn() {
  const String uid = gIn + "_ch01", topic = gIn + "/ch01";
  ent("binary_sensor", uid, btnTaster(), nm("Taster", "mdi:gesture-tap-button", nullptr) + "\"state_topic\":\"" + topic + "/state\",\"payload_on\":\"ON\",\"payload_off\":\"OFF\"");
  static const char *ev[] = {"single", "double", "triple", "long"};
  static const char *label[] = {"Taster Einzel", "Taster Doppel", "Taster Dreifach", "Taster Lang"};
  for (uint8_t k = 0; k < 4; k++)
    ent("event", uid + "_" + ev[k], btnTaster() && (k == 0 || btnMulti()),
        nm(label[k], "mdi:gesture-tap-button", nullptr) + "\"state_topic\":\"" + topic + "/event/" + ev[k] + "\",\"event_types\":[\"" + ev[k] + "\"]");
  ent("switch", uid + "_link", true, nm("Taster Gekoppelt", "mdi:link-variant", "config") + topics(topic + "/link"));
  ent("select", uid + "_art", true, nm("Taster Eingangsart", "mdi:gesture-tap-button", "config") + "\"options\":[\"Aus\",\"Taster\",\"Taster mehrfach\"]," + topics(topic + "/art"));
  ent("number", gIn + "_hold", true, nm("Taster Haltezeit", "mdi:timer-outline", "config") + "\"min\":100,\"max\":5000,\"step\":50,\"unit_of_measurement\":\"ms\",\"mode\":\"box\"," + topics(gIn + "/hold"));
}
static void publishFwState() {
  const String latest = updLatestVersion();
  pub(gBase + "/fw/state", "{\"installed_version\":\"" FW_VERSION "\",\"latest_version\":\"" + (latest.length() ? latest : String(FW_VERSION)) +
                               "\",\"release_url\":\"https://github.com/" UPD_REPO "/releases\",\"ip\":\"" + WiFi.localIP().toString() + "\"}");
}
static void discFw() {
  ent("update", gBase + "_fw", true,
      nm("Firmware", nullptr, "config") + "\"state_topic\":\"" + gBase +
          "/fw/state\",\"value_template\":\"{{ dict(value_json.items()|rejectattr(0,'eq','ip'))|tojson }}\",\"device_class\":\"firmware\"");
  pub(xhIpDiscoveryTopic(gBase), xhIpDiscoveryPayload(gBase, cfg.gname, MODEL, cfg.groom));
  pub(xhRebootDiscoveryTopic(gBase), xhRebootDiscoveryPayload(gBase, cfg.gname, MODEL, cfg.groom, FW_VERSION));
}

// Ein Schritt je loop()-Durchlauf, damit der Taster dabei nicht warten muss
static void discoveryTick() {
  switch (pubStep++) {
    case 1: discFw(); break;
    case 2: discOut(); break;
    case 3: discMeter(); break;
    case 4: discMeter2(); break;
    case 5: discMain(); break;
    case 6: discIn(); break;
    default:
      pubStep = 0;
      publishFwState();
      publishSettings();
      publishMeas();
      dirtyOut = dirtyIn = true;
      pub(availTopic(), "online");  // zuletzt, damit HA die Zustände schon kennt
  }
}

// ---------------------------------------------------------------- Befehle
enum Op : uint8_t { OP_SET, OP_COUNT, OP_PON, OP_LED, OP_BT, OP_MAXP, OP_LINK, OP_ART, OP_HOLD };
struct Cmd { Op op; long v; };
static QueueHandle_t cmdQ = xQueueCreate(8, sizeof(Cmd));  // aus dem Webserver, ausgeführt wird in loop()

static void exec(const Cmd &c) {
  if (c.op == OP_SET) return switchCmd(c.v);
  if (c.op == OP_COUNT) {
    countdown.set(clampU(c.v, 0, 86400), millis());
    dirtySet = true;
    return;
  }
  CfgLock l;
  const Settings before = cfg;
  switch (c.op) {
    case OP_PON: cfg.powerOn = c.v; break;
    case OP_LED: cfg.led = c.v; break;
    case OP_BT: cfg.bt = c.v; break;
    case OP_MAXP: cfg.maxPower = clampU(c.v, 100, 4000); break;
    case OP_LINK: cfg.btnLink = c.v; dirtyIn = true; break;
    case OP_ART: cfg.btnType = c.v; break;
    case OP_HOLD: cfg.holdMs = clampU(c.v, 100, 5000); break;
    default: break;
  }
  sanitize(cfg);
  dirtySet = true;
  if (!memcmp(&before, &cfg, sizeof(cfg))) return;
  applyKey();
  saveSettings();
  if (c.op == OP_ART) pubStep = 1;
  if (before.bt != cfg.bt) scheduleRestart();  // das Relais bleibt dabei unverändert
}

static int indexOf(const char *const *list, uint8_t n, const String &s) {
  for (uint8_t k = 0; k < n; k++)
    if (s == list[k]) return k;
  return -1;
}
static void onMessage(char *topic, byte *payload, unsigned int len) {
  const String t(topic);
  String p;
  p.concat((const char *)payload, len);
  if (t == xhRebootTopic(gBase)) return scheduleRestart();
  if (!t.endsWith("/set")) return;
  const bool isIn = t.startsWith(gIn + "/");
  const String r = t.substring((isIn ? gIn : gBase).length() + 1, t.length() - 4);
  const bool isNum = p.length() && isDigit(p[0]), onOff = p == "ON" || p == "OFF";
  int k;
  if (isIn) {
    if (r == "hold" && isNum) exec({OP_HOLD, p.toInt()});
    else if (r == "ch01/link" && onOff) exec({OP_LINK, p == "ON"});
    else if (r == "ch01/art" && (k = indexOf(IN_TEXT, 3, p)) >= 0) exec({OP_ART, IN_CODE[k]});
    return;
  }
  if (r == "ch01" && onOff) exec({OP_SET, p == "ON"});
  else if (r == "countdown" && isNum) exec({OP_COUNT, p.toInt()});
  else if (r == "maxp" && isNum) exec({OP_MAXP, p.toInt()});
  else if (r == "bt" && onOff) exec({OP_BT, p == "ON"});
  else if (r == "power_on" && (k = indexOf(PON_TEXT, 3, p)) >= 0) exec({OP_PON, k});
  else if (r == "led" && (k = indexOf(LED_TEXT, 2, p)) >= 0) exec({OP_LED, k});
}

// ---------------------------------------------------------------- WLAN, MQTT, LED
static WifiJoin wifiJoin;

static void setupWifi() {
  wifiJoin.have[0] = net.ssid1[0];
  wifiJoin.have[1] = net.ssid2[0];
  wifiJoin.startScan = [] {
    WiFi.disconnect();
    WiFi.scanNetworks(true);
  };
  wifiJoin.scanCount = [] { return (int)WiFi.scanComplete(); };
  wifiJoin.endScan = [] { WiFi.scanDelete(); };
  wifiJoin.scanCell = [](int i, WifiCell &c) {
    const String ssid = WiFi.SSID(i);
    if (!ssid.length() || (ssid != net.ssid1 && ssid != net.ssid2)) return false;
    memcpy(c.bssid, WiFi.BSSID(i), 6);
    c.channel = WiFi.channel(i);
    c.rssi = WiFi.RSSI(i);
    c.net = ssid == net.ssid1 ? 0 : 1;
    return true;
  };
  wifiJoin.join = [](const WifiCell &c) {
    const char *pass = c.net ? net.pass2 : net.pass1;
    WiFi.begin(c.net ? net.ssid2 : net.ssid1, pass[0] ? pass : nullptr, c.channel, c.channel ? c.bssid : nullptr);
  };
  wifiJoin.failed = [] {
    const wl_status_t st = WiFi.status();
    return st == WL_CONNECT_FAILED || st == WL_NO_SSID_AVAIL;
  };
}
static void wifiTick() {
  if (WiFi.status() == WL_CONNECTED) {
    wifiLostSince = 0;
    wifiJoin.connected(millis());
    if (apOn) {
      WiFi.softAPdisconnect(true);
      WiFi.mode(WIFI_STA);
      apOn = false;
    }
    return;
  }
  if (!wifiLostSince) wifiLostSince = stamp(millis());
  if (!apOn && (millis() - wifiLostSince > AP_AFTER_MS || (!net.ssid1[0] && !net.ssid2[0]))) {
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(AP_SSID);  // offen, nur solange kein WLAN verbunden ist
    apOn = true;
  }
  if (!xhWifiScanBusy()) wifiJoin.tick(millis(), apOn ? 30000 : 5000);  // im Setup-Netz seltener, die Suche stört dessen Verbindung
}

// Ohne eigenen Namen die Kennung, sonst hießen mehrere Stecker gleich
static const char *hostName() { return strcmp(cfg.gname, DEFAULT_NAME) ? cfg.gname : ""; }

// Nur solange der Proxy läuft, darüber findet ihn Home Assistant
static bool netUp = false;
static void announceBle() {
  static bool done = false;
  if (done || !xhHostUp || !BleProxy::self().running) return;
  done = true;
  String mac = WiFi.macAddress();
  mac.replace(":", "");
  mac.toLowerCase();
  MDNS.addService("esphomelib", "tcp", BleProxy::PORT);
  mdns_service_instance_name_set("_esphomelib", "_tcp", BleProxy::self().host.c_str());  // unter dieser Kennung kennt HA den Proxy
  MDNS.addServiceTxt("esphomelib", "tcp", "friendly_name", BleProxy::self().friendly.c_str());
  MDNS.addServiceTxt("esphomelib", "tcp", "version", "2026.12.0");
  MDNS.addServiceTxt("esphomelib", "tcp", "mac", mac.c_str());
  MDNS.addServiceTxt("esphomelib", "tcp", "platform", "ESP32");
  MDNS.addServiceTxt("esphomelib", "tcp", "network", "wifi");
  MDNS.addServiceTxt("esphomelib", "tcp", "project_name", "xtreme house.iPlug S60");
  MDNS.addServiceTxt("esphomelib", "tcp", "project_version", FW_VERSION);
}

// Die Suche nach Updates braucht für die verschlüsselte Verbindung mehr Speicher, als neben Bluetooth frei ist.
// Deshalb läuft sie beim Start zuerst, danach beginnt der Proxy
static bool btBoot = false;  // Einstellung beim Start, eine Änderung löst einen Neustart aus
static void btTick() {
  static uint8_t step = 0;
  if (step == 2) return announceBle();
  if (!btBoot || !netUp || WiFi.status() != WL_CONNECTED) return;
  if (step == 0) {
    step = 1;
    updAutoOn = false;
    updCheckReq = true;
    return;
  }
  if (updCheckReq || updChecking || Update.isRunning()) return;
  step = 2;
  btFailed = !BleProxy::self().begin();
}

// Uhr erst mit WLAN
static void netTick() {
  static bool started = false;
  if (started || WiFi.status() != WL_CONNECTED) return;
  started = netUp = true;
  static String gw;  // die Uhr merkt sich nur den Zeiger
  gw = WiFi.gatewayIP().toString();
  configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", gw.c_str(), "pool.ntp.org");  // zuerst der Router
}

// connect() kann bei nicht erreichbarem Broker Sekunden dauern, deshalb in einer eigenen Task. Solange gehört ihr mqtt
static volatile bool mqttBusy = false;
static void mqttTick() {
  static uint32_t lastTry = 0;
  static bool was = false;
  if (mqttBusy) return;
  if (mqtt.connected()) {
    if (!was) {
      was = true;
      for (const String &b : {gBase, gIn}) {
        mqtt.subscribe((b + "/+/set").c_str());
        mqtt.subscribe((b + "/+/+/set").c_str());
      }
      pubStep = 1;
    }
    mqtt.loop();
    return;
  }
  was = false;
  if (WiFi.status() != WL_CONNECTED || !net.mqttHost[0] || (lastTry && millis() - lastTry < 5000)) return;
  lastTry = stamp(millis());
  mqttBusy = true;
  const BaseType_t ok = xTaskCreate(
      [](void *) {
        {
          mqtt.connect((gBase + "-fw").c_str(), net.mqttUser[0] ? net.mqttUser : nullptr, net.mqttPass[0] ? net.mqttPass : nullptr,
                       availTopic().c_str(), 0, true, "offline");
        }
        mqttBusy = false;
        vTaskDelete(nullptr);
      },
      "mqttconn", 4096, nullptr, 1, nullptr);
  if (ok != pdPASS) mqttBusy = false;
}
static volatile bool mqttOk = false;  // für den Webserver, der mqtt nicht selbst anfassen darf
static bool mqttUp() { return mqttOk = !mqttBusy && mqtt.connected(); }

// Schnell: kein WLAN, langsam: kein MQTT, dreimal kurz: Überlast. Sonst aus oder Schaltzustand, je nach Einstellung
static void ledTick() {
  const uint32_t t = millis();
  bool on = cfg.led == LED_RELAY && outOn;
  if (prot != PROT_OK) on = t % 1500 < 600 && (t % 200) < 100;
  else if (WiFi.status() != WL_CONNECTED) on = (t / 150) & 1;
  else if (net.mqttHost[0] && !mqttUp()) on = (t / 1000) & 1;
  gpio_set_level(PIN_LED, on);
}

#include "web.h"
#ifdef XHS60_TRIAL
#include "trial.h"
#endif

// ---------------------------------------------------------------- Setup / Loop
void setup() {
  // Zuerst das Relais: nach Neustart, Update oder Absturz unverändert, nach Stromausfall laut Einstellung
  const esp_reset_reason_t why = esp_reset_reason();
  const bool isWarm = why != ESP_RST_POWERON && why != ESP_RST_BROWNOUT && warm.magic == WARM_MAGIC && warm.inv == ~warm.on && warm.on <= 1;
  if (isWarm) relayPin(outOn = warm.on);
#ifdef XHS60_TRIAL
  trialSetup();
#endif
  gpio_reset_pin(PIN_LED);
  gpio_hold_dis(PIN_LED);  // nach einem Umbau evtl. noch festgehalten
  gpio_set_direction(PIN_LED, GPIO_MODE_OUTPUT);

  Serial.begin(115200);
  prefs.begin("xhs60");
  loadAll();
  // Kein eigener Zustand gespeichert (erster Start nach dem Umbau): an, wie es die bisherige Firmware auch tut
  if (!isWarm) relayPin(outOn = cfg.powerOn == PON_EIN || (cfg.powerOn == PON_LETZTER && prefs.getBool("relay", true)));
  prefs.putBool("relay", outOn);

  const uint64_t mac = ESP.getEfuseMac();
  char id[8];
  snprintf(id, sizeof(id), "%02x%02x%02x", (uint8_t)(mac >> 24), (uint8_t)(mac >> 32), (uint8_t)(mac >> 40));
  gBase = String("xhs60_") + id;
  gIn = gBase + "_in";
  bootCheck();

  pinMode(PIN_BUTTON, INPUT_PULLUP);
  loadCalibration();
  Serial1.begin(4800, SERIAL_8E1, PIN_METER_RX, -1);
  key.edge = onEdge;
  key.gesture = onGesture;
  applyKey();
  delay(5);
  key.init(gpio_get_level(PIN_BUTTON) == 0);

  String host = gBase;
  host.replace("_", "-");
  WiFi.persistent(false);
  xhHostBegin(hostName(), gBase.c_str());
  WiFi.mode(WIFI_STA);
  WiFi.setMinSecurity(WIFI_AUTH_WPA2_PSK);
  WiFi.setAutoReconnect(false);  // das übernimmt WifiJoin mit dem jeweils stärksten Zugangspunkt
  WiFi.setSleep(cfg.bt ? WIFI_PS_MIN_MODEM : WIFI_PS_NONE);  // mit Bluetooth teilen sich beide die Antenne
  setupWifi();
  if (cfg.bt) {
    BleProxy &b = BleProxy::self();
    b.host = host.c_str();
    b.friendly = std::string(cfg.gname) + " Bluetooth";  // HA führt den Proxy als eigenes Gerät
    b.room = cfg.groom;
    b.model = MODEL;
    b.version = FW_VERSION;
    btBoot = true;
  }
  mqtt.setServer(net.mqttHost, net.mqttPort);
  mqtt.setBufferSize(1200);
  mqtt.setSocketTimeout(4);
  mqtt.setCallback(onMessage);
  setupWeb();
}

void loop() {
  static uint32_t keyAt = 0, fwAt = 0;
  uint32_t now = millis();
  if (now - keyAt >= 10) {
    keyAt = now;
    key.step(readButton(now), now);
  }
  Cmd c;
  while (xQueueReceive(cmdQ, &c, 0) == pdTRUE) exec(c);
  applyPending();
  measureTick();
  if (countdown.tick(now)) {
    switchCmd(!outOn);
    dirtySet = true;
  }
  ledTick();
  wifiTick();
  BleProxy &ble = BleProxy::self();
  ble.quiet = xhWifiScanPending();
  xhWifiScanTick(wifiJoin.state != WifiJoin::SCAN && !(ble.running && ble_gap_disc_active()));
  netTick();
  xhHostTick(hostName(), gBase.c_str());
  btTick();
#ifdef XHS60_TRIAL
  trialTick();
#endif
  mqttTick();
  bootDone();
  if (!restartPending) updateTick();

  now = millis();
  if (mqttUp()) {
    if (pubStep) {
      discoveryTick();
    } else {
      publishEvents();
      if (dirtyOut) { dirtyOut = false; publishOut(); }
      if (dirtyIn) { dirtyIn = false; publishIn(); }
      if (dirtySet) { dirtySet = false; publishSettings(); }
      const bool jump = fabsf(meter.p - pubP) >= max(1.0f, pubP * 0.02f);
      if (now - measPubAt > 30000 || (jump && now - measPubAt > 900)) publishMeas();
      if (now - fwAt > 60000) {
        fwAt = now;
        publishFwState();
        pub(availTopic(), "online");
      }
    }
  } else {
    events.cnt = 0;  // ohne Verbindung verfallen Tastendrücke, sonst kämen sie viel zu spät an
  }
  if (restartPending && (int32_t)(now - restartAt) >= 0) {
    saveEnergy(true);
    if (factoryPending) prefs.clear();  // nur der eigene Bereich, die Werkskalibrierung bleibt
    if (mqttUp()) {
      pub(availTopic(), "offline");
      mqtt.disconnect();
    }
    delay(50);
    ESP.restart();
  }
  delay(2);
}
