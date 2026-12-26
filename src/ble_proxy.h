// Bluetooth-Proxy für Home Assistant. Home Assistant bindet Proxys über die ESPHome-Schnittstelle ein (TCP 6053), davon
// ist hier nur der Bluetooth-Teil enthalten: Werbepakete weiterreichen und bis zu drei Geräte verbinden.
// Läuft in einer eigenen Task. NimBLE ruft aus seiner Task zurück, gemeinsame Daten schützt bl.
#pragma once
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <WiFi.h>
#include <esp_mac.h>
#include <freertos/queue.h>
#include <lwip/sockets.h>
#include <algorithm>
#include <vector>
#include "proto.h"

struct BleProxy {
  static const uint8_t MAX_CONN = 3, MAX_CLIENTS = 3, BATCH = 16;
  static const uint16_t PORT = 6053;
  static const size_t OUT_MAX = 16384;
  static const size_t ADV_MAX = 3072;  // mehr Werbepakete stauen sich nicht an, sonst reicht bei stockendem WLAN der Speicher nicht
  // Merkmale laut ESPHome: Empfang, Verbindungen, Zwischenspeicher in HA, Koppeln, Speicher leeren, Rohdaten, Suchart
  static const uint32_t FEATURES = 1 | 2 | 4 | 8 | 16 | 32 | 64;

  // Angaben zum Gerät, vor begin() setzen
  std::string host, friendly, model, version, room;

  // Zahlen für die Weboberfläche
  volatile bool running = false;
  volatile bool quiet = false;  // Empfang ruht, solange die Weboberfläche WLANs sucht
  volatile uint32_t advSeen = 0;
  volatile uint8_t subscribed = 0, connected = 0;

  // ------------------------------------------------------------ Nachrichten
  enum Msg : uint16_t {
    HELLO = 1, HELLO_R, AUTH, AUTH_R, DISC, DISC_R, PING, PING_R, INFO, INFO_R, LIST = 11, LIST_DONE = 19,
    SUB_ADV = 66, DEV_REQ = 68, DEV_CONN, GET_SVC, SVC, SVC_DONE, READ, READ_R, WRITE, READ_DSC, WRITE_DSC, NOTIFY, NOTIFY_DATA,
    SUB_FREE = 80, FREE, GATT_ERR, WRITE_R, NOTIFY_R, PAIR_R, UNPAIR_R, UNSUB_ADV, CLEAR_R, ADV_RAW = 93,
    SCAN_STATE = 126, SCAN_MODE = 127,
  };

  struct Client {
    int fd = -1;
    std::vector<uint8_t> in;
    std::string out;
    uint32_t heard = 0;
    bool hello = false, adv = false, freeSub = false, closing = false;
  };
  struct Adv {
    uint8_t addr[6];
    uint8_t type;
    int8_t rssi;
    uint8_t len;
    uint8_t data[31];
  };
  struct Dsc { uint16_t handle; ble_uuid_any_t uuid; };
  struct Chr { uint16_t def, val; uint8_t props; ble_uuid_any_t uuid; std::vector<Dsc> dsc; };
  struct Svc { uint16_t start, end; ble_uuid_any_t uuid; };
  enum State : uint8_t { FREE_SLOT = 0, WANT, CONNECTING, READY };
  struct Conn {
    State st = FREE_SLOT;
    uint64_t addr = 0;
    uint8_t type = 0;
    uint16_t h = BLE_HS_CONN_HANDLE_NONE, mtu = 23;
    std::vector<uint16_t> notify;
    bool pairing = false, cancel = false;
    // Dienste lesen
    bool reading = false;
    std::vector<Svc> svc;
    std::vector<Chr> chr;
    size_t si = 0, ci = 0;
  };
  // Eine laufende GATT-Anfrage
  struct Op { uint64_t addr; uint16_t handle; bool write; std::string data; };

  Client cl[MAX_CLIENTS];
  Conn cn[MAX_CONN];
  SemaphoreHandle_t bl = nullptr;
  QueueHandle_t advQ = nullptr, msgQ = nullptr;
  volatile bool scanActive = true, scanDirty = true, synced = false;
  int listenFd = -1;
  uint8_t ownType = 0;

  struct Lock {
    SemaphoreHandle_t m;
    explicit Lock(SemaphoreHandle_t s) : m(s) { xSemaphoreTakeRecursive(m, portMAX_DELAY); }
    ~Lock() { xSemaphoreGiveRecursive(m); }
  };

  static BleProxy &self() {
    static BleProxy p;
    return p;
  }

  // ------------------------------------------------------------ Start
  bool begin() {
    bl = xSemaphoreCreateRecursiveMutex();
    advQ = xQueueCreate(64, sizeof(Adv));
    msgQ = xQueueCreate(48, sizeof(std::string *));
    if (!bl || !advQ || !msgQ) return false;
    NimBLEDevice::init("");
    NimBLEDevice::setMTU(255);
    // Ohne Ein- und Ausgabe koppeln, Schlüssel bleiben gespeichert
    NimBLEDevice::setSecurityAuth(true, false, true);
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
    if (ble_hs_id_infer_auto(0, &ownType)) return false;
    if (xTaskCreate([](void *) { self().task(); }, "bleproxy", 6144, nullptr, 2, nullptr) != pdPASS) return false;
    running = true;
    return true;
  }

  static std::string macText(esp_mac_type_t t) {
    uint8_t m[6];
    char s[18];
    esp_read_mac(m, t);
    snprintf(s, sizeof(s), "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
    return s;
  }

  // ------------------------------------------------------------ Senden
  static void push(Client &c, uint16_t type, const std::string &body) {
    if (c.fd < 0) return;
    if (c.out.size() + body.size() > (type == ADV_RAW ? ADV_MAX : OUT_MAX)) {
      if (type != ADV_RAW) c.closing = true;  // Gegenstelle nimmt nichts mehr an. Werbepakete dürfen verloren gehen
      return;
    }
    c.out += pbFrame(type, body);
  }
  // Aus den NimBLE-Rückrufen: die Task schickt es an den angemeldeten Client
  void post(uint16_t type, const PbOut &o) {
    auto *m = new (std::nothrow) std::string(pbFrame(type, o.s));
    if (m && xQueueSend(msgQ, &m, pdMS_TO_TICKS(200)) != pdTRUE) {
      delete m;
      Client *c = owner();
      if (c) c->closing = true;  // verlorene Antworten ließen HA hängen, dann lieber neu verbinden
    }
  }
  Client *owner() {
    for (Client &c : cl)
      if (c.fd >= 0 && c.adv) return &c;
    return nullptr;
  }
  static void addr(PbOut &o, uint64_t a) { o.num(1, a); }

  void postConn(uint64_t a, bool up, uint16_t mtu, int err) {
    PbOut o;
    addr(o, a);
    o.num(2, up);
    o.num(3, up ? mtu : 0);
    o.i32(4, err);
    post(DEV_CONN, o);
    postFree();
  }
  void postFree() {
    PbOut o;
    uint8_t used = 0;
    {
      Lock l(bl);
      for (const Conn &c : cn) used += c.st != FREE_SLOT;
      o.item(1, MAX_CONN - used);
      o.item(2, MAX_CONN);
      for (const Conn &c : cn)
        if (c.st != FREE_SLOT) o.item(3, c.addr);
    }
    connected = used;
    post(FREE, o);
  }
  void postErr(uint64_t a, uint16_t handle, int err) {
    PbOut o;
    addr(o, a);
    o.num(2, handle);
    o.i32(3, err);
    post(GATT_ERR, o);
  }
  // Fehlernummern von NimBLE auf die des Bluetooth-Standards zurückführen
  static int err(int rc) {
    if (rc >= BLE_HS_ERR_ATT_BASE && rc < BLE_HS_ERR_ATT_BASE + 0x100) return rc - BLE_HS_ERR_ATT_BASE;
    if (rc >= BLE_HS_ERR_HCI_BASE && rc < BLE_HS_ERR_HCI_BASE + 0x100) return rc - BLE_HS_ERR_HCI_BASE;
    return rc == 0 ? 0 : -1;
  }

  // ------------------------------------------------------------ Suche
  static int onScan(ble_gap_event *e, void *) {
    BleProxy &s = self();
    if (e->type == BLE_GAP_EVENT_DISC) {
      Adv a;
      memcpy(a.addr, e->disc.addr.val, 6);
      a.type = e->disc.addr.type & 1;
      a.rssi = e->disc.rssi;
      a.len = e->disc.length_data > 31 ? 31 : e->disc.length_data;
      memcpy(a.data, e->disc.data, a.len);
      s.advSeen = s.advSeen + 1;
      if (s.subscribed) xQueueSend(s.advQ, &a, 0);
    } else if (e->type == BLE_GAP_EVENT_DISC_COMPLETE) {
      s.scanDirty = true;
    }
    return 0;
  }
  void scanState(uint8_t state) {
    PbOut o;
    o.num(1, state);
    o.num(2, scanActive);
    o.num(3, 1);  // Grundeinstellung, nicht der gerade verlangte Modus: HA merkt sich beim ersten Verbinden sonst dauerhaft „passiv“
    post(SCAN_STATE, o);
  }
  bool connecting() {
    Lock l(bl);
    for (const Conn &c : cn)
      if (c.st == CONNECTING) return true;
    return false;
  }
  void scanTick() {
    static uint32_t retry = 0;
    if (!ble_hs_synced() || connecting()) return;
    if (quiet) {
      if (ble_gap_disc_active()) ble_gap_disc_cancel();
      scanDirty = true;
      return;
    }
    if (scanDirty && ble_gap_disc_active()) ble_gap_disc_cancel();
    if (ble_gap_disc_active() || millis() - retry < 300) return;
    retry = millis();
    ble_gap_disc_params p;
    memset(&p, 0, sizeof(p));
    p.passive = scanActive ? 0 : 1;
    p.itvl = 512;                       // 320 ms
    p.window = connected ? 48 : 480;    // mit Verbindung nur 30 ms, sonst fehlt die Zeit für deren Daten
    scanDirty = false;
    const int rc = ble_gap_disc(ownType, BLE_HS_FOREVER, &p, onScan, nullptr);
    if (rc) scanDirty = true;
    scanState(rc ? 3 : 2);
  }

  // ------------------------------------------------------------ Verbindungen
  Conn *byAddr(uint64_t a) {
    for (Conn &c : cn)
      if (c.st != FREE_SLOT && c.addr == a) return &c;
    return nullptr;
  }
  Conn *byHandle(uint16_t h) {
    for (Conn &c : cn)
      if (c.st != FREE_SLOT && c.h == h) return &c;
    return nullptr;
  }
  static void freeSlot(Conn &c) { c = Conn(); }

  void connectTick() {
    ble_addr_t peer;
    int slot = -1;
    {
      Lock l(bl);
      for (int i = 0; i < MAX_CONN; i++) {
        if (cn[i].st == CONNECTING) return;
        if (cn[i].st == WANT && slot < 0) slot = i;
      }
      if (slot < 0) return;
      peer.type = cn[slot].type;
      u64ToMac(cn[slot].addr, peer.val);
      cn[slot].st = CONNECTING;
    }
    if (ble_gap_disc_active()) ble_gap_disc_cancel();
    ble_gap_conn_params p;
    memset(&p, 0, sizeof(p));
    p.scan_itvl = p.scan_window = 96;
    p.itvl_min = 12;  // 15 bis 30 ms
    p.itvl_max = 24;
    p.supervision_timeout = 600;
    // HA wartet 20 s. Kürzer, damit es noch eine klare Absage bekommt
    const int rc = ble_gap_connect(ownType, &peer, 18000, &p, onGap, nullptr);
    scanDirty = true;
    if (!rc) return;
    uint64_t a;
    {
      Lock l(bl);
      a = cn[slot].addr;
      freeSlot(cn[slot]);
    }
    postConn(a, false, 0, err(rc));
  }

  // Sicherheitsnetz: Plätze freigeben, zu denen es keine Verbindung und keinen Aufbau mehr gibt.
  // Ein vergessener Aufbau hielte sonst die Suche für immer an
  void reapTick() {
    static uint32_t at = 0;
    static uint8_t miss[MAX_CONN] = {};
    if (millis() - at < 1000) return;
    at = millis();
    for (int i = 0; i < MAX_CONN; i++) {
      uint64_t a;
      uint16_t h;
      State st;
      {
        Lock l(bl);
        a = cn[i].addr;
        h = cn[i].h;
        st = cn[i].st;
      }
      const bool alive = st == FREE_SLOT || st == WANT ||
                         (h != BLE_HS_CONN_HANDLE_NONE ? ble_gap_conn_find(h, nullptr) == 0 : ble_gap_conn_active() != 0);
      if (alive) {
        miss[i] = 0;
        continue;
      }
      if (++miss[i] < 3) continue;  // die Meldung kann noch unterwegs sein
      miss[i] = 0;
      {
        Lock l(bl);
        if (cn[i].addr != a || cn[i].h != h || cn[i].st != st) continue;
        freeSlot(cn[i]);
      }
      scanDirty = true;
      postConn(a, false, 0, -1);
    }
  }

  static int onGap(ble_gap_event *e, void *) { return self().gap(e); }
  int gap(ble_gap_event *e) {
    switch (e->type) {
      case BLE_GAP_EVENT_CONNECT: {
        uint64_t a = 0;
        bool drop = false;
        {
          Lock l(bl);
          for (Conn &c : cn) {
            if (c.st != CONNECTING) continue;
            a = c.addr;
            drop = c.cancel;
            if (e->connect.status) freeSlot(c);
            else c.h = e->connect.conn_handle;
            break;
          }
        }
        if (e->connect.status) {
          if (a) postConn(a, false, 0, err(e->connect.status));
          return 0;
        }
        if (!a || drop) {
          ble_gap_terminate(e->connect.conn_handle, BLE_ERR_REM_USER_CONN_TERM);
          return 0;
        }
        if (ble_gattc_exchange_mtu(e->connect.conn_handle, onMtu, nullptr)) ready(e->connect.conn_handle, 23);
        return 0;
      }
      case BLE_GAP_EVENT_DISCONNECT: {
        uint64_t a = 0;
        {
          Lock l(bl);
          Conn *c = byHandle(e->disconnect.conn.conn_handle);
          if (c) {
            a = c->addr;
            freeSlot(*c);
          }
        }
        scanDirty = true;
        if (a) postConn(a, false, 0, err(e->disconnect.reason));
        return 0;
      }
      case BLE_GAP_EVENT_NOTIFY_RX: {
        PbOut o;
        {
          Lock l(bl);
          Conn *c = byHandle(e->notify_rx.conn_handle);
          if (!c || std::find(c->notify.begin(), c->notify.end(), e->notify_rx.attr_handle) == c->notify.end()) return 0;
          addr(o, c->addr);
        }
        o.num(2, e->notify_rx.attr_handle);
        const std::string d = flat(e->notify_rx.om);
        o.str(3, d);
        post(NOTIFY_DATA, o);
        return 0;
      }
      case BLE_GAP_EVENT_ENC_CHANGE: {
        uint64_t a = 0;
        {
          Lock l(bl);
          Conn *c = byHandle(e->enc_change.conn_handle);
          if (c && c->pairing) {
            c->pairing = false;
            a = c->addr;
          }
        }
        if (a) paired(a, e->enc_change.status);
        return 0;
      }
      case BLE_GAP_EVENT_REPEAT_PAIRING: {
        ble_gap_conn_desc d;
        if (!ble_gap_conn_find(e->repeat_pairing.conn_handle, &d)) ble_store_util_delete_peer(&d.peer_id_addr);
        return BLE_GAP_REPEAT_PAIRING_RETRY;
      }
      default: return 0;
    }
  }
  static int onMtu(uint16_t h, const ble_gatt_error *er, uint16_t mtu, void *) {
    if (er && er->status == BLE_HS_ENOTCONN) return 0;  // schon wieder getrennt, das meldet BLE_GAP_EVENT_DISCONNECT
    self().ready(h, mtu < 23 ? 23 : mtu);
    return 0;
  }
  void ready(uint16_t h, uint16_t mtu) {
    uint64_t a = 0;
    {
      Lock l(bl);
      Conn *c = byHandle(h);
      if (!c || c->st != CONNECTING) return;
      c->st = READY;
      c->mtu = mtu;
      a = c->addr;
    }
    scanDirty = true;
    postConn(a, true, mtu, 0);
  }
  void paired(uint64_t a, int rc) {
    PbOut o;
    addr(o, a);
    o.num(2, rc == 0);
    o.i32(3, err(rc));
    post(PAIR_R, o);
  }
  static std::string flat(const os_mbuf *om) {
    std::string s;
    const uint16_t n = om ? OS_MBUF_PKTLEN(om) : 0;
    s.resize(n);
    if (n) os_mbuf_copydata(om, 0, n, &s[0]);
    return s;
  }

  // ------------------------------------------------------------ Dienste lesen: Dienst, Merkmale, Beschreibungen
  static void uuid(PbOut &o, const ble_uuid_any_t &u) {
    if (u.u.type == BLE_UUID_TYPE_128) pbUuid(o, 0, u.u128.value);
    else pbUuid(o, u.u.type == BLE_UUID_TYPE_16 ? u.u16.value : u.u32.value, nullptr);
  }
  void svcFail(Conn &c, int rc) {
    c.reading = false;
    c.svc.clear();
    c.chr.clear();
    postErr(c.addr, 0, err(rc));
  }
  static int onSvc(uint16_t h, const ble_gatt_error *er, const ble_gatt_svc *s, void *) {
    BleProxy &p = self();
    Lock l(p.bl);
    Conn *c = p.byHandle(h);
    if (!c || !c->reading) return BLE_HS_EDONE;
    if (er->status == 0 && s) {
      c->svc.push_back({s->start_handle, s->end_handle, s->uuid});
    } else if (er->status == BLE_HS_EDONE) {
      c->si = 0;
      p.nextSvc(*c);
    } else {
      p.svcFail(*c, er->status);
    }
    return 0;
  }
  void nextSvc(Conn &c) {
    c.chr.clear();
    if (c.si >= c.svc.size()) {
      c.reading = false;
      c.svc.clear();
      PbOut o;
      addr(o, c.addr);
      post(SVC_DONE, o);
      return;
    }
    const int rc = ble_gattc_disc_all_chrs(c.h, c.svc[c.si].start, c.svc[c.si].end, onChr, nullptr);
    if (rc) svcFail(c, rc);
  }
  static int onChr(uint16_t h, const ble_gatt_error *er, const ble_gatt_chr *x, void *) {
    BleProxy &p = self();
    Lock l(p.bl);
    Conn *c = p.byHandle(h);
    if (!c || !c->reading) return BLE_HS_EDONE;
    if (er->status == 0 && x) {
      c->chr.push_back({x->def_handle, x->val_handle, x->properties, x->uuid, {}});
    } else if (er->status == BLE_HS_EDONE) {
      c->ci = 0;
      p.nextChr(*c);
    } else {
      p.svcFail(*c, er->status);
    }
    return 0;
  }
  void nextChr(Conn &c) {
    for (; c.ci < c.chr.size(); c.ci++) {
      const uint16_t end = c.ci + 1 < c.chr.size() ? c.chr[c.ci + 1].def - 1 : c.svc[c.si].end;
      if (end <= c.chr[c.ci].val) continue;
      const int rc = ble_gattc_disc_all_dscs(c.h, c.chr[c.ci].val, end, onDsc, nullptr);
      if (rc) svcFail(c, rc);
      return;
    }
    sendSvc(c);
    c.si++;
    nextSvc(c);
  }
  static int onDsc(uint16_t h, const ble_gatt_error *er, uint16_t, const ble_gatt_dsc *d, void *) {
    BleProxy &p = self();
    Lock l(p.bl);
    Conn *c = p.byHandle(h);
    if (!c || !c->reading) return BLE_HS_EDONE;
    if (er->status == 0 && d) {
      c->chr[c->ci].dsc.push_back({d->handle, d->uuid});
    } else if (er->status == BLE_HS_EDONE) {
      c->ci++;
      p.nextChr(*c);
    } else {
      p.svcFail(*c, er->status);
    }
    return 0;
  }
  void sendSvc(const Conn &c) {
    const Svc &s = c.svc[c.si];
    PbOut so;
    uuid(so, s.uuid);
    so.num(2, s.start);
    for (const Chr &x : c.chr) {
      PbOut xo;
      uuid(xo, x.uuid);
      xo.num(2, x.val);
      xo.num(3, x.props);
      for (const Dsc &d : x.dsc) {
        PbOut o;
        uuid(o, d.uuid);
        o.num(2, d.handle);
        xo.bytes(4, o.s.data(), o.s.size());
      }
      so.bytes(3, xo.s.data(), xo.s.size());
    }
    PbOut o;
    addr(o, c.addr);
    o.bytes(2, so.s.data(), so.s.size());
    post(SVC, o);
  }

  // ------------------------------------------------------------ Lesen und Schreiben
  static void opDone(Op *op, int status) {
    BleProxy &p = self();
    if (status && status != BLE_HS_EDONE) {
      p.postErr(op->addr, op->handle, err(status));
    } else {
      PbOut o;
      addr(o, op->addr);
      o.num(2, op->handle);
      if (!op->write) o.str(3, op->data);
      p.post(op->write ? WRITE_R : READ_R, o);
    }
    delete op;
  }
  static int onRead(uint16_t, const ble_gatt_error *er, ble_gatt_attr *at, void *arg) {
    Op *op = (Op *)arg;
    if (er->status == 0 && at) {
      op->data += flat(at->om);
      return 0;
    }
    opDone(op, er->status);
    return 0;
  }
  static int onWrite(uint16_t, const ble_gatt_error *er, ble_gatt_attr *, void *arg) {
    opDone((Op *)arg, er->status);
    return 0;
  }
  void gattOp(uint64_t a, uint16_t handle, bool write, bool resp, const std::string &data) {
    uint16_t h, mtu;
    {
      Lock l(bl);
      const Conn *c = byAddr(a);
      if (!c || c->st != READY) {
        postErr(a, handle, -1);
        return;
      }
      h = c->h;
      mtu = c->mtu;
    }
    if (write && !resp) {
      const int rc = ble_gattc_write_no_rsp_flat(h, handle, data.data(), data.size());
      if (rc) postErr(a, handle, err(rc));
      else {
        PbOut o;
        addr(o, a);
        o.num(2, handle);
        post(WRITE_R, o);
      }
      return;
    }
    Op *op = new (std::nothrow) Op{a, handle, write, {}};
    int rc = BLE_HS_ENOMEM;
    if (op) {
      if (!write) {
        rc = ble_gattc_read_long(h, handle, 0, onRead, op);
      } else if (data.size() + 3 <= mtu) {
        rc = ble_gattc_write_flat(h, handle, data.data(), data.size(), onWrite, op);
      } else {
        os_mbuf *om = ble_hs_mbuf_from_flat(data.data(), data.size());
        if (om) rc = ble_gattc_write_long(h, handle, 0, om, onWrite, op);
      }
    }
    if (rc) {
      delete op;
      postErr(a, handle, err(rc));
    }
  }

  // ------------------------------------------------------------ Anfragen von Home Assistant
  void drop(uint64_t a, bool all) {
    std::vector<uint16_t> h;
    std::vector<uint64_t> gone;
    bool cancel = false;
    {
      Lock l(bl);
      for (Conn &c : cn) {
        if (c.st == FREE_SLOT || (!all && c.addr != a)) continue;
        if (c.st == WANT) {
          gone.push_back(c.addr);
          freeSlot(c);
        } else if (c.h != BLE_HS_CONN_HANDLE_NONE) {
          h.push_back(c.h);
        } else {
          c.cancel = cancel = true;
        }
      }
    }
    if (cancel) ble_gap_conn_cancel();
    for (const uint16_t x : h) ble_gap_terminate(x, BLE_ERR_REM_USER_CONN_TERM);
    for (const uint64_t x : gone) postConn(x, false, 0, 0);
    if (!all && !cancel && h.empty() && gone.empty()) postConn(a, false, 0, 0);
  }

  void devReq(uint64_t a, uint32_t req, uint32_t type) {
    PbOut o;
    ble_addr_t peer;
    peer.type = type & 1;
    u64ToMac(a, peer.val);
    switch (req) {
      case 0: case 4: case 5: {  // verbinden
        bool full = true, again = false;
        uint16_t mtu = 0;
        {
          Lock l(bl);
          if (Conn *c = byAddr(a)) {
            full = false;
            again = c->st == READY;
            mtu = c->mtu;
          } else {
            for (Conn &c : cn) {
              if (c.st != FREE_SLOT) continue;
              c.addr = a;
              c.type = peer.type;
              c.st = WANT;
              full = false;
              break;
            }
          }
        }
        if (full) postConn(a, false, 0, -1);
        else if (again) postConn(a, true, mtu, 0);
        else postFree();
        return;
      }
      case 1: drop(a, false); return;
      case 2: {  // koppeln
        uint16_t h = BLE_HS_CONN_HANDLE_NONE;
        {
          Lock l(bl);
          Conn *c = byAddr(a);
          if (c && c->st == READY) {
            h = c->h;
            c->pairing = true;
          }
        }
        const int rc = h == BLE_HS_CONN_HANDLE_NONE ? BLE_HS_ENOTCONN : ble_gap_security_initiate(h);
        if (rc) paired(a, rc);
        return;
      }
      case 3: {  // Kopplung löschen
        const int rc = ble_gap_unpair(&peer);
        addr(o, a);
        o.num(2, rc == 0);
        o.i32(3, err(rc));
        post(UNPAIR_R, o);
        return;
      }
      case 6:  // hier wird nichts zwischengespeichert
        addr(o, a);
        o.num(2, 1);
        post(CLEAR_R, o);
        return;
      default: return;
    }
  }

  void info(Client &c) {
    PbOut o;
    o.str(2, host);
    o.str(3, macText(ESP_MAC_WIFI_STA));
    o.str(4, "2026.12.0");  // Stand der ESPHome-Schnittstelle, nach dem HA die Fähigkeiten beurteilt
    o.str(5, __DATE__);
    o.str(6, model);
    o.str(8, "xtreme house." + model);
    o.str(9, version);
    o.num(10, 80);
    o.str(12, "xtreme house");
    o.str(13, friendly);
    o.num(15, FEATURES);
    o.str(16, room);
    o.str(18, macText(ESP_MAC_BT));
    push(c, INFO_R, o.s);
  }

  void handle(Client &c, uint32_t type, const uint8_t *b, size_t n) {
    PbIn in(b, n);
    uint64_t a = 0;
    uint32_t v2 = 0, v3 = 0, v4 = 0;
    std::string data;
    if (type >= DEV_REQ && type <= NOTIFY) {
      while (in.next()) {
        if (in.d) data.assign((const char *)in.d, in.n);
        else if (in.field == 1) a = in.v & 0xFFFFFFFFFFFFULL;
        else if (in.field == 2) v2 = in.v;
        else if (in.field == 3) v3 = in.v;
        else if (in.field == 4) v4 = in.v;
      }
      if (in.bad || !c.adv) return;  // Verbindungen nur für den angemeldeten Client
    }
    switch (type) {
      case HELLO: {
        PbOut o;
        o.num(1, 1);
        o.num(2, 14);
        o.str(3, model + " " + version);
        o.str(4, host);
        push(c, HELLO_R, o.s);
        c.hello = true;
        return;
      }
      case AUTH: push(c, AUTH_R, ""); return;
      case DISC:
        push(c, DISC_R, "");
        c.closing = true;
        return;
      case DISC_R: c.closing = true; return;
      case PING: push(c, PING_R, ""); return;
      case INFO: info(c); return;
      case LIST: push(c, LIST_DONE, ""); return;
      case SUB_ADV:
        for (Client &x : cl)
          if (&x != &c && x.adv) {  // der neueste gewinnt, sonst hinge HA nach einem Abriss an der alten Verbindung
            x.closing = true;
            x.adv = false;
          }
        c.adv = true;
        subscribed = 1;
        scanDirty = true;
        return;
      case UNSUB_ADV:
        c.adv = false;
        subscribed = 0;
        drop(0, true);
        return;
      case SUB_FREE: postFree(); return;
      case SCAN_MODE: {
        bool active = false;
        while (in.next())
          if (in.field == 1) active = in.v == 1;
        if (active != scanActive) {
          scanActive = active;
          scanDirty = true;
        } else {
          scanState(2);
        }
        return;
      }
      case DEV_REQ: devReq(a, v2, v4); return;
      case GET_SVC: {
        Lock l(bl);
        Conn *x = byAddr(a);
        if (!x || x->st != READY) {
          postErr(a, 0, -1);
        } else if (!x->reading) {
          x->reading = true;
          x->svc.clear();
          const int rc = ble_gattc_disc_all_svcs(x->h, onSvc, nullptr);
          if (rc) svcFail(*x, rc);
        }
        return;
      }
      case READ: case READ_DSC: gattOp(a, v2, false, true, ""); return;
      case WRITE: gattOp(a, v2, true, v3 != 0, data); return;
      case WRITE_DSC: gattOp(a, v2, true, true, data); return;
      case NOTIFY: {  // den Schalter dafür im Gerät (CCCD) schreibt Home Assistant selbst
        bool ok = false;
        {
          Lock l(bl);
          Conn *x = byAddr(a);
          if (x && x->st == READY) {
            ok = true;
            auto it = std::find(x->notify.begin(), x->notify.end(), (uint16_t)v2);
            if (v3 && it == x->notify.end()) x->notify.push_back(v2);
            if (!v3 && it != x->notify.end()) x->notify.erase(it);
          }
        }
        if (!ok) {
          postErr(a, v2, -1);
          return;
        }
        PbOut o;
        addr(o, a);
        o.num(2, v2);
        post(NOTIFY_R, o);
        return;
      }
      default: return;  // Zustände, Protokoll usw. gibt es hier nicht
    }
  }

  // ------------------------------------------------------------ Netzwerk
  void closeClient(Client &c) {
    if (c.fd >= 0) close(c.fd);
    const bool was = c.adv;
    c = Client();
    if (was) {
      subscribed = 0;
      xQueueReset(advQ);
      drop(0, true);
    }
  }
  void openPort() {
    listenFd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listenFd < 0) return;
    const int yes = 1;
    setsockopt(listenFd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(PORT);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(listenFd, (sockaddr *)&a, sizeof(a)) || listen(listenFd, 2)) {
      close(listenFd);
      listenFd = -1;
      return;
    }
    fcntl(listenFd, F_SETFL, O_NONBLOCK);
  }
  void acceptTick() {
    const int fd = accept(listenFd, nullptr, nullptr);
    if (fd < 0) return;
    for (Client &c : cl) {
      if (c.fd >= 0) continue;
      const int yes = 1;
      fcntl(fd, F_SETFL, O_NONBLOCK);
      setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));
      c.fd = fd;
      c.heard = millis();
      return;
    }
    close(fd);
  }
  void readClient(Client &c) {
    uint8_t buf[512];
    for (uint8_t k = 0; k < 4; k++) {
      const int n = recv(c.fd, buf, sizeof(buf), 0);
      if (n == 0) return closeClient(c);
      if (n < 0) {
        if (errno != EAGAIN && errno != EWOULDBLOCK) return closeClient(c);
        break;
      }
      c.heard = millis();
      c.in.insert(c.in.end(), buf, buf + n);
      size_t at = 0;
      while (!c.closing) {
        uint32_t type;
        const uint8_t *body;
        size_t len;
        const int used = pbParse(c.in.data() + at, c.in.size() - at, type, body, len);
        if (used == PB_BAD) return closeClient(c);
        if (used == PB_MORE) break;
        if (!c.hello && type != HELLO) return closeClient(c);
        handle(c, type, body, len);
        at += used;
      }
      c.in.erase(c.in.begin(), c.in.begin() + at);
    }
    // Home Assistant fragt alle 20 s nach
    if (millis() - c.heard > 90000) closeClient(c);
  }
  void writeClient(Client &c) {
    if (!c.out.empty()) {
      const int n = send(c.fd, c.out.data(), c.out.size(), 0);
      if (n > 0) c.out.erase(0, n);
      if (c.out.empty() && c.out.capacity() > ADV_MAX) std::string().swap(c.out);  // nach einem Stau den Speicher zurückgeben
      else if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK) return closeClient(c);
    }
    if (c.closing) closeClient(c);
  }

  void task() {
    uint32_t advAt = 0;
    for (;;) {
      if (WiFi.status() == WL_CONNECTED && listenFd < 0) openPort();
      if (listenFd >= 0) acceptTick();
      for (Client &c : cl)
        if (c.fd >= 0) readClient(c);
      reapTick();
      connectTick();
      scanTick();

      std::string *m;
      while (xQueueReceive(msgQ, &m, 0) == pdTRUE) {
        if (Client *c = owner()) {
          if (c->out.size() + m->size() > OUT_MAX) c->closing = true;
          else c->out += *m;
        }
        delete m;
      }
      const UBaseType_t waiting = uxQueueMessagesWaiting(advQ);
      if (waiting >= BATCH || (waiting && millis() - advAt >= 100)) {
        advAt = millis();
        PbOut all;
        Adv a;
        for (uint8_t k = 0; k < BATCH && xQueueReceive(advQ, &a, 0) == pdTRUE; k++) {
          PbOut o;
          o.item(1, macToU64(a.addr));
          o.s32(2, a.rssi);
          o.num(3, a.type);
          o.bytes(4, a.data, a.len);
          all.bytes(1, o.s.data(), o.s.size());
        }
        if (Client *c = owner()) push(*c, ADV_RAW, all.s);
      }
      for (Client &c : cl)
        if (c.fd >= 0) writeClient(c);
      vTaskDelay(pdMS_TO_TICKS(10));
    }
  }
};
