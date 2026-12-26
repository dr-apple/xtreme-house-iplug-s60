// Web-API. Gleiche Adressen und Formate wie bei den anderen xtreme-house-Modulen.
// Die Handler laufen in der Task des Webservers: Schalten und Übernehmen erledigt loop().
#pragma once

#define AUTH_OR_RETURN(req) CfgLock cfgLock; if (!xhAuthOk(req, auth)) { xhAuthChallenge(req); return; }

template <typename T>
static String jsonStr(const T &doc) {
  String s;
  serializeJson(doc, s);
  return s;
}
static void sendOk(XhReq *req) { req->send(200, "application/json", "{\"ok\":true}"); }
static void sendErr(XhReq *req, int code, const char *err) {
  req->send(code, "application/json", String("{\"ok\":false,\"err\":\"") + err + "\"}");
}
static const char *resetText() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "Einschalten";
    case ESP_RST_SW: return "Neustart";
    case ESP_RST_BROWNOUT: return "Unterspannung";
    case ESP_RST_PANIC: return "Absturz";
    case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: return "Watchdog";
    default: return "unbekannt";
  }
}

static void sendState(XhReq *req) {
  AUTH_OR_RETURN(req);
  DynamicJsonDocument d(2048);
  JsonObject sys = d.createNestedObject("sys");
  sys["v"] = FW_VERSION;
  sys["up"] = millis() / 1000;
  sys["heap"] = ESP.getFreeHeap();
  sys["minheap"] = ESP.getMinFreeHeap();
  sys["stack"] = uxTaskGetStackHighWaterMark(nullptr);  // so viel blieb dem Webserver mindestens frei
  sys["sta"] = WiFi.status() == WL_CONNECTED;
  sys["ip"] = WiFi.localIP().toString();
  sys["ssid"] = WiFi.SSID();
  sys["rssi"] = WiFi.RSSI();
  sys["ap"] = apOn;
  sys["mqtt"] = mqttOk;
  sys["reset"] = resetText();
  const time_t t = time(nullptr);
  sys["time"] = t > 1700000000 ? (uint32_t)t : 0;
  JsonObject m = d.createNestedObject("m");
  m["ok"] = meter.ok;
  m["v"] = roundf(meter.v * 10) / 10;
  m["p"] = roundf(meter.p * 10) / 10;
  m["a"] = roundf(meter.a * 100) / 100;
  m["s"] = roundf(meter.s * 10) / 10;
  m["q"] = roundf(meter.q * 10) / 10;
  if (!isnan(meter.pf)) m["pf"] = roundf(meter.pf * 100) / 100;
  if (!isnan(meter.temp)) m["t"] = roundf(meter.temp * 10) / 10;
  m["prot"] = prot;
  m["msg"] = statusText();
  m["cal"] = calib.factory;
  m["fac"] = calib.factor;
  JsonObject e = d.createNestedObject("e");
  e["d"] = energy.per[PER_DAY] / 1000;
  e["w"] = energy.per[PER_WEEK] / 1000;
  e["m"] = energy.per[PER_MONTH] / 1000;
  e["y"] = energy.per[PER_YEAR] / 1000;
  e["e"] = energy.tot / 1000;
  d["n"] = cfg.gname;
  d["g"] = cfg.gewerk;
  d["on"] = outOn;
  d["cd"] = countdown.left(millis());
  JsonObject b = d.createNestedObject("btn");
  b["t"] = cfg.btnType;
  b["l"] = cfg.btnLink == 1;
  b["on"] = key.on;
  const BleProxy &p = BleProxy::self();
  JsonObject x = d.createNestedObject("bt");
  x["on"] = cfg.bt == 1;
  x["run"] = p.running;
  x["ha"] = p.subscribed == 1;
  x["conn"] = p.connected;
  x["max"] = BleProxy::MAX_CONN;
  x["adv"] = p.advSeen;
  req->send(200, "application/json", jsonStr(d));
}

static void configJson(JsonObject d, bool) {
  d["name"] = cfg.gname;
  d["groom"] = cfg.groom;
  d["g"] = cfg.gewerk;
  d["pon"] = cfg.powerOn;
  d["led"] = cfg.led;
  d["maxp"] = cfg.maxPower;
  d["bt"] = cfg.bt == 1;
  d["btn"] = cfg.btnType;
  d["link"] = cfg.btnLink == 1;
  d["hold"] = cfg.holdMs;
  d["longRelease"] = cfg.longRelease == 1;
}

static void sendConfig(XhReq *req) {
  AUTH_OR_RETURN(req);
  DynamicJsonDocument d(2048);
  d["id"] = gBase;
  configJson(d.as<JsonObject>(), true);
  JsonObject nw = d.createNestedObject("net");
  nw["ssid1"] = net.ssid1;
  nw["ssid2"] = net.ssid2;
  nw["host"] = net.mqttHost;
  nw["port"] = net.mqttPort;
  nw["user"] = net.mqttUser;
  nw["hasPass1"] = net.pass1[0] != 0;
  nw["hasPass2"] = net.pass2[0] != 0;
  nw["hasMqttPass"] = net.mqttPass[0] != 0;
  req->send(200, "application/json", jsonStr(d));
}

static void jsonName(JsonVariantConst v, char *dst, size_t n) {
  if (v.is<const char *>()) copyStr(dst, n, cleanName(v.as<const char *>()));
}

// Fehlende Felder bleiben unverändert
static void applyConfigJson(JsonObjectConst d) {
  cfgNew = cfg;
  Settings &s = cfgNew;
  jsonName(d["name"], s.gname, sizeof(s.gname));
  jsonName(d["groom"], s.groom, sizeof(s.groom));
  if (d.containsKey("g")) s.gewerk = clampU(d["g"].as<long>(), 0, NUM_GEW - 1);
  if (d.containsKey("pon")) s.powerOn = clampU(d["pon"].as<long>(), 0, 2);
  if (d.containsKey("led")) s.led = clampU(d["led"].as<long>(), 0, 1);
  if (d.containsKey("maxp")) s.maxPower = clampU(d["maxp"].as<long>(), 100, 4000);
  if (d.containsKey("bt")) s.bt = d["bt"].as<bool>();
  if (d.containsKey("btn")) s.btnType = clampU(d["btn"].as<long>(), 0, 4);
  if (d.containsKey("link")) s.btnLink = d["link"].as<bool>();
  if (d.containsKey("hold")) s.holdMs = clampU(d["hold"].as<long>(), 100, 5000);
  if (d.containsKey("longRelease")) s.longRelease = d["longRelease"].as<bool>();
  sanitize(s);
  cfgNewPending = true;
}
// Bluetooth ein- und ausschalten geht nur mit Neustart, der Name steht auch in dessen Anmeldung
static bool needsRestart() {
  return cfgNew.bt != cfg.bt || (cfg.bt && (strcmp(cfg.gname, cfgNew.gname) || strcmp(cfg.groom, cfgNew.groom)));
}

// Aus loop(): neue Einstellungen übernehmen
static void applyPending() {
  if (!cfgNewPending) return;
  CfgLock l;
  cfgNewPending = false;
  if (!memcmp(&cfg, &cfgNew, sizeof(cfg))) return;
  const bool again = needsRestart();
  cfg = cfgNew;
  applyKey();
  saveSettings();
  dirtySet = true;
  pubStep = 1;
  if (again) scheduleRestart();
}

static void applyConfig(XhReq *req) {
  AUTH_OR_RETURN(req);
  DynamicJsonDocument d(1024);
  if (deserializeJson(d, req->body)) return sendErr(req, 400, "body");
  applyConfigJson(d.as<JsonObjectConst>());
  req->send(200, "application/json", needsRestart() ? "{\"ok\":true,\"restart\":true}" : "{\"ok\":true,\"restart\":false}");
}

static void applyNetJson(JsonObjectConst d) {
  auto wifi = [&](const char *ks, const char *kp, char *ssid, char *pass) {
    if (d.containsKey(ks)) {
      const String s = d[ks].as<String>();
      if (s != String(ssid)) pass[0] = 0;  // neues WLAN ohne Passwort: altes nicht übernehmen
      copyStr(ssid, 33, s);
    }
    const String p = d[kp] | "";
    if (p.length()) copyStr(pass, 65, p);
  };
  wifi("ssid1", "pass1", net.ssid1, net.pass1);
  wifi("ssid2", "pass2", net.ssid2, net.pass2);
  if (d.containsKey("host")) copyStr(net.mqttHost, sizeof(net.mqttHost), d["host"].as<String>());
  if (d.containsKey("port")) {
    const int p = d["port"].as<int>();
    net.mqttPort = (p < 1 || p > 65535) ? 1883 : p;
  }
  if (d.containsKey("user")) copyStr(net.mqttUser, sizeof(net.mqttUser), d["user"].as<String>());
  const String mp = d["mqttPass"] | "";
  if (mp.length()) copyStr(net.mqttPass, sizeof(net.mqttPass), mp);
}

static void applyNetwork(XhReq *req) {
  AUTH_OR_RETURN(req);
  DynamicJsonDocument d(1024);
  if (deserializeJson(d, req->body)) return sendErr(req, 400, "body");
  const NetCfg before = net;
  applyNetJson(d.as<JsonObjectConst>());
  saveNet();
  sendOk(req);
  if (memcmp(&before, &net, sizeof(net))) scheduleRestart();
}

static void applyPassword(XhReq *req) {
  AUTH_OR_RETURN(req);
  DynamicJsonDocument d(256);
  if (deserializeJson(d, req->body)) return sendErr(req, 400, "body");
  const String pw = d["pw"] | "";
  if (pw.length() == 0) {
    auth.enabled = 0;
  } else if (pw.length() < 8) {
    return sendErr(req, 400, "short");
  } else {
    esp_fill_random(auth.salt, sizeof(auth.salt));
    xhPwHash(pw, auth.salt, auth.hash);
    auth.enabled = 1;
  }
  prefs.putBytes("auth", &auth, sizeof(auth));
  sendOk(req);
}

// ---------------------------------------------------------------- Export / Import
static void applyExport(XhReq *req) {
  AUTH_OR_RETURN(req);
  DynamicJsonDocument in(512);
  if (deserializeJson(in, req->body)) return sendErr(req, 400, "body");
  const bool secrets = in["secrets"] | false;
  const String pass = in["pass"] | "";
  if (secrets && pass.length() < 8) return sendErr(req, 400, "pass");
  String plain;
  {
    DynamicJsonDocument d(3072);
    configJson(d.to<JsonObject>(), true);
    if (secrets) {
      JsonObject nw = d.createNestedObject("net");
      nw["ssid1"] = net.ssid1;
      nw["pass1"] = net.pass1;
      nw["ssid2"] = net.ssid2;
      nw["pass2"] = net.pass2;
      nw["host"] = net.mqttHost;
      nw["port"] = net.mqttPort;
      nw["user"] = net.mqttUser;
      nw["mqttPass"] = net.mqttPass;
    }
    plain = jsonStr(d);
  }
  const String head = String("{\"format\":\"") + EXPORT_FORMAT + "\",\"version\":1,\"encrypted\":";
  if (!secrets) {
    req->send(200, "application/json", head + "false,\"config\":" + plain + "}");
    return;
  }
  String s, iv, dt, mc;
  if (!sealConfig(pass, (const uint8_t *)plain.c_str(), plain.length(), s, iv, dt, mc)) return sendErr(req, 500, "crypto");
  plain = String();
  req->send(200, "application/json",
            head + "true,\"kdf\":\"PBKDF2-HMAC-SHA256\",\"iter\":" + KDF_ITER + ",\"salt\":\"" + s + "\",\"iv\":\"" + iv +
                "\",\"data\":\"" + dt + "\",\"mac\":\"" + mc + "\"}");
}

static void applyImport(XhReq *req) {
  AUTH_OR_RETURN(req);
  DynamicJsonDocument d(4096);
  if (deserializeJson(d, req->body) || String(d["format"] | "") != EXPORT_FORMAT) return sendErr(req, 400, "format");
  DynamicJsonDocument pd(3072);
  JsonObjectConst root;
  if (d["encrypted"] | false) {
    const size_t cap = 2600;
    uint8_t *buf = (uint8_t *)malloc(cap);
    size_t len = 0;
    if (!buf || !openConfig(d["pass"] | "", d["salt"] | "", d["iv"] | "", d["data"] | "", d["mac"] | "", buf, cap, len)) {
      free(buf);
      return sendErr(req, 403, "pass");
    }
    const DeserializationError e = deserializeJson(pd, (const uint8_t *)buf, len);
    free(buf);
    if (e) return sendErr(req, 400, "data");
    root = pd.as<JsonObjectConst>();
  } else {
    root = d["config"].as<JsonObjectConst>();
  }
  if (root.isNull()) return sendErr(req, 400, "data");
  applyConfigJson(root);
  bool restart = needsRestart();
  if (root.containsKey("net")) {
    const NetCfg before = net;
    applyNetJson(root["net"].as<JsonObjectConst>());
    if (memcmp(&before, &net, sizeof(net))) {
      saveNet();
      restart = true;
    }
  }
  req->send(200, "application/json", restart ? "{\"ok\":true,\"restart\":true}" : "{\"ok\":true,\"restart\":false}");
  if (restart) scheduleRestart();
}

// ---------------------------------------------------------------- Routen
static long argInt(XhReq *req, const char *name, long def) {
  return req->hasParam(name) ? req->param(name).toInt() : def;
}
static String argStr(XhReq *req, const char *name) {
  return req->param(name);
}
static bool queueCmd(Op op, long v) {
  const Cmd c = {op, v};
  return xQueueSend(cmdQ, &c, 0) == pdTRUE;
}
static void queued(XhReq *req, bool ok) {
  if (ok) sendOk(req);
  else sendErr(req, 503, "busy");
}

static void setupWeb() {
  const httpd_handle_t server = xhServerStart(20);
  xhOn(server, "/", HTTP_GET, [](XhReq *req) {
    AUTH_OR_RETURN(req);
    xhSendUi(req, UI_PARTS, UI_PARTS_N);
  });
  xhOn(server, "/api/update/check", HTTP_POST, [](XhReq *req) {
    AUTH_OR_RETURN(req);
    if (BleProxy::self().running) scheduleRestart();  // geprüft wird beim Start, das Relais bleibt unverändert
    updCheckReq = true;
    sendOk(req);
  });
  xhOn(server, "/api/update/info", HTTP_GET, [](XhReq *req) {
    AUTH_OR_RETURN(req);
    req->send(200, "application/json", updInfoJson());
  });
  xhUpdateRoute(server, [](XhReq *req, bool antworten) {
    CfgLock l;
    const bool ok = xhAuthOk(req, auth);
    if (!ok && antworten) xhAuthChallenge(req);
    return ok;
  }, scheduleRestart);
  xhOn(server, "/api/state", HTTP_GET, sendState);
  xhOn(server, "/api/config", HTTP_GET, sendConfig);
  xhOn(server, "/api/wifi", HTTP_GET, [](XhReq *req) {
    AUTH_OR_RETURN(req);
    xhWifiScanSend(req);
  });
  xhOn(server, "/api/config", HTTP_POST, applyConfig);
  xhOn(server, "/api/network", HTTP_POST, applyNetwork);
  xhOn(server, "/api/password", HTTP_POST, applyPassword);
  xhOn(server, "/api/export", HTTP_POST, applyExport);
  xhOn(server, "/api/import", HTTP_POST, applyImport);
  xhOn(server, "/api/reboot", HTTP_POST, [](XhReq *req) {
    AUTH_OR_RETURN(req);
    sendOk(req);
    scheduleRestart();
  });
  xhOn(server, "/api/factory", HTTP_POST, [](XhReq *req) {
    AUTH_OR_RETURN(req);
    if (argStr(req, "ok") != "ja") return sendErr(req, 400, "confirm");
    sendOk(req);
    factoryPending = true;
    scheduleRestart();
  });
  xhOn(server, "/api/relay", HTTP_POST, [](XhReq *req) {
    AUTH_OR_RETURN(req);
    const long v = argInt(req, "v", -1);
    if (argInt(req, "ch", 1) != 1 || v < 0) return sendErr(req, 400, "ch");
    queued(req, queueCmd(OP_SET, v ? 1 : 0));
  });
  // Countdown in Sekunden, 0 bricht ab
  xhOn(server, "/api/countdown", HTTP_POST, [](XhReq *req) {
    AUTH_OR_RETURN(req);
    const long v = argInt(req, "s", -1);
    if (v < 0 || v > 86400) return sendErr(req, 400, "s");
    queued(req, queueCmd(OP_COUNT, v));
  });
  // Testeingabe wie beim 16-Kanal-Eingang: v=1 gedrückt, v=0 losgelassen, v=x zurück auf den echten Taster
  xhOn(server, "/api/input", HTTP_POST, [](XhReq *req) {
    AUTH_OR_RETURN(req);
    const String v = argStr(req, "v");
    if (argInt(req, "ch", 1) != 1 || !v.length()) return sendErr(req, 400, "ch");
    if (req->hasParam("n")) {  // Klickfolge: v = Beginn in ms, n = Anzahl, on/off = Zeiten in ms
      pulse.on = clampU(argInt(req, "on", 130), 10, 10000);
      pulse.off = clampU(argInt(req, "off", 100), 10, 10000);
      pulse.start = millis() + clampU(v.toInt(), 0, 60000);
      pulse.n = clampU(argInt(req, "n", 1), 1, 10);
      return sendOk(req);
    }
    simBtn = v == "1" ? 1 : v == "0" ? 0 : -1;
    sendOk(req);
  });
#ifdef XHS60_SIM
  xhOn(server, "/api/sim", HTTP_POST, [](XhReq *req) {
    if (req->hasParam("p")) simLoad = argInt(req, "p", 0);
    if (req->hasParam("dead")) simDead = argInt(req, "dead", 0);
    if (req->hasParam("day")) energy.day = argInt(req, "day", 0);  // so tun, als wäre zuletzt an diesem Tag gezählt worden
    if (req->hasParam("crash")) abort();
    sendOk(req);
  });
#endif
}
