// Prüft Logik und Protokoll am Rechner: c++ -std=c++17 -Wall -Wextra test/test_logic.cpp -o /tmp/t && /tmp/t
#include <cmath>
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>
#include "../src/logic.h"
#include "../src/proto.h"

static int fails = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FEHLER %s:%d: %s\n", __func__, __LINE__, #c); } } while (0)
#define NEAR(a, b, d) do { checks++; if (fabs((double)(a) - (double)(b)) > (d)) { fails++; printf("FEHLER %s:%d: %s = %.4f, erwartet %.4f\n", __func__, __LINE__, #a, (double)(a), (double)(b)); } } while (0)

// ------------------------------------------------------------ Taster
static std::string log_;
static uint32_t now;
static void edge(bool a) { log_ += a ? "+" : "-"; }
static void gest(const char *g) { log_ += std::string("[") + g + "]"; }
struct Rig {
  Key k;
  Rig(bool multi) {
    log_.clear();
    now = 1000;
    k.multi = multi;
    k.edge = edge;
    k.gesture = gest;
    k.init(false);
  }
  void run(bool down, uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 10) k.step(down, now += 10);
  }
};
static void testKey() {
  { Rig r(false); r.run(true, 100); CHECK(log_ == "+"); r.run(false, 100); CHECK(log_ == "+-[single]"); }
  { Rig r(false); r.run(true, 5000); r.run(false, 100); CHECK(log_ == "+-[single]"); }
  { Rig r(false); r.run(true, 20); r.run(false, 500); CHECK(log_ == ""); }  // Prellen
  { Rig r(true); r.run(true, 100); r.run(false, 700); CHECK(log_ == "+-[single]"); }
  { Rig r(true); r.run(true, 100); r.run(false, 100); r.run(true, 100); r.run(false, 700); CHECK(log_ == "+-+-[double]"); }
  { Rig r(true); for (int i = 0; i < 3; i++) { r.run(true, 100); r.run(false, 100); } r.run(false, 700); CHECK(log_ == "+-+-+-[triple]"); }
  { Rig r(true); r.run(true, 700); CHECK(log_ == "+"); r.run(true, 200); CHECK(log_ == "+[long]"); r.run(false, 700); CHECK(log_ == "+[long]-"); }
  { Rig r(true); r.k.longRelease = true; r.run(true, 2000); CHECK(log_ == "+"); r.run(false, 700); CHECK(log_ == "+-[long]"); }
  { Rig r(true); r.k.init(true); r.run(true, 3000); r.run(false, 1000); CHECK(log_ == "-"); }  // beim Start festgehalten
  { Rig r(true); r.k.enabled = false; r.run(true, 2000); r.run(false, 1000); CHECK(log_ == ""); }
}

// ------------------------------------------------------------ Messchip
struct Frame {
  uint8_t head = 0x55;
  uint32_t cv = 0x02E5A8, tv = 0, ci = 0x003E30, ti = 0, cp = 0x4F5A60, tp = 0;
  uint8_t adj = 0x71;
  uint16_t cf = 0;
  Frame(double v, double a, double p) {
    cv = 190000; ci = 16000; cp = 5200000;
    tv = lround(cv / v);
    ti = a ? lround(ci / a) : 0xFFFFFF;
    tp = p ? lround(cp / p) : 0xFFFFFF;
  }
  std::vector<uint8_t> bytes() const {
    std::vector<uint8_t> b{head, 0x5A};
    for (uint32_t x : {cv, tv, ci, ti, cp, tp}) { b.push_back(x >> 16); b.push_back(x >> 8); b.push_back(x); }
    b.push_back(adj); b.push_back(cf >> 8); b.push_back(cf);
    uint8_t s = 0;
    for (size_t i = 2; i < b.size(); i++) s += b[i];
    b.push_back(s);
    return b;
  }
};
static int feed(Cse7766 &c, const std::vector<uint8_t> &b) { int n = 0; for (uint8_t x : b) n += c.feed(x); return n; }
static void testMeter() {
  Cse7766 c;
  Frame f(230, 2, 460);
  CHECK(f.bytes().size() == 24);
  CHECK(feed(c, f.bytes()) == 1);
  NEAR(c.v, 230, 0.3); NEAR(c.a, 2, 0.01); NEAR(c.p, 460, 0.1); NEAR(c.wh, 0, 0);
  // Impulse: Energie je Impuls = Beiwert / 3,6e9 Wh
  f.cf = 1000; feed(c, f.bytes()); NEAR(c.wh, 1000 * 5200000.0 / 3.6e9, 1e-6);
  c.wh = 0; f.cf = 65530; feed(c, f.bytes()); c.wh = 0; f.cf = 4; feed(c, f.bytes()); NEAR(c.wh, 10 * 5200000.0 / 3.6e9, 1e-9);  // Überlauf
  // falsche Prüfsumme und Müll davor
  auto b = f.bytes(); b[5] ^= 1; CHECK(feed(c, b) == 0); CHECK(feed(c, f.bytes()) == 1);
  CHECK(feed(c, {0x55, 0x00, 0x5A, 0x55, 0xF2, 0x01}) == 0); CHECK(feed(c, f.bytes()) == 1);
  // mitten im Paket eingestiegen, danach zwei ganze
  b = f.bytes(); std::vector<uint8_t> s(b.begin() + 9, b.end()); for (int i = 0; i < 2; i++) s.insert(s.end(), b.begin(), b.end());
  CHECK(feed(c, s) >= 1);
  // Leistung unter der Messgrenze
  f.head = 0xF2; CHECK(feed(c, f.bytes()) == 1); NEAR(c.p, 0, 0); NEAR(c.a, 0, 0); NEAR(c.v, 230, 0.3); CHECK(!c.fault);
  // Fehler des Chips
  f.head = 0xAA; CHECK(feed(c, f.bytes()) == 0); CHECK(c.fault);
  f.head = 0xF8; CHECK(feed(c, f.bytes()) == 0); CHECK(c.fault);
  f.head = 0x55; CHECK(feed(c, f.bytes()) == 1); CHECK(!c.fault); NEAR(c.p, 460, 0.1);
  // kleine Last: zwischen den Impulsen (Bit 0x10 fehlt) Wert halten, bei überfälligem Impuls 0
  Frame k(230, 0.05, 10); feed(c, k.bytes()); NEAR(c.p, 10, 0.05);
  k.adj = 0x61; k.tp = lround(k.tp * 1.5); feed(c, k.bytes()); NEAR(c.p, 10, 0.05);
  k.tp *= 2; feed(c, k.bytes()); NEAR(c.p, 0, 0); NEAR(c.a, 0, 0);
}

// ------------------------------------------------------------ Kalibrierung
static void testCalib() {
  Calib c;
  CHECK(!c.factory); NEAR(c.apply(Calib::WATT, 1234, 1234), 1234, 0.01); NEAR(c.apply(Calib::VOLT, 230, 5), 230, 0.01);
  CHECK(!c.parse("")); CHECK(!c.parse("{\"calib_coefficient0\":\"1,2,3\"}")); CHECK(!c.parse("{\"calib_coefficient0\":\"\"}"));
  CHECK(!c.parse("{\"calib_coefficient0\":\"1,x\"}")); CHECK(!c.factory);
  const char *good = "{\"a\":\"1\",\"calib_coefficient0\":\"9,9,0,990000,0,0.001,1010000,-1,0,1005000,2000000,0,995000,0,0,1000000,0,0.0001,998000,3\",\"b\":2}";
  CHECK(c.parse(good)); CHECK(c.factory);
  NEAR(c.apply(Calib::AMP, 2, 100), 1.98, 1e-5);
  NEAR(c.apply(Calib::VOLT, 230, 100), 0.001 * 1e-4 * 230 * 230 + 1.01 * 230 - 1e-9, 1e-3);
  NEAR(c.apply(Calib::WATT, 100, 100), 1.005 * 100 + 0.002, 1e-4);
  NEAR(c.apply(Calib::AMP, 5, 1000), 0.995 * 5, 1e-5);
  NEAR(c.apply(Calib::WATT, 1000, 1000), 0.0001 * 1e-4 * 1e6 + 998, 1e-3);
  Calib d;
  CHECK(!d.parse("{\"calib_coefficient0\":\"0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0\"}")); CHECK(!d.factory);  // unbrauchbar
  CHECK(!d.parse("{\"calib_coefficient0\":\"0,0,0,nan,0,0,1000000,0,0,1000000,0,0,1000000,0,0,1000000,0,0,1000000,0\"}"));
  NEAR(d.apply(Calib::WATT, 50, 50), 50, 1e-4);
}

static void testTimers() {
  Overload o;
  CHECK(!o.tick(4000, 3500, true, 1000)); CHECK(!o.tick(4000, 3500, true, 5900)); CHECK(o.tick(4000, 3500, true, 6000));
  CHECK(!o.tick(4000, 3500, true, 7000)); CHECK(!o.tick(3000, 3500, true, 9000)); CHECK(!o.tick(4000, 3500, true, 12500));  // Lücke beginnt neu
  CHECK(!o.tick(4000, 3500, false, 30000)); CHECK(!o.tick(3500, 3500, true, 50000));
  Countdown c;
  const uint32_t t0 = 0xFFFFF000;  // über den Überlauf von millis()
  c.set(10, t0); CHECK(c.active); CHECK(c.left(t0) == 10); CHECK(!c.tick(t0 + 9999)); CHECK(c.left(t0 + 9500) == 1); CHECK(c.tick(t0 + 10000)); CHECK(!c.active); CHECK(!c.tick(t0 + 20000)); CHECK(c.left(t0) == 0);
  c.set(86400, 5); CHECK(!c.tick(86399000)); CHECK(c.tick(86400005)); c.set(5, 0); c.set(0, 1); CHECK(!c.tick(99999));
}

static uint16_t dayOf(int y, int m, int d) {
  struct tm t = {}; t.tm_year = y - 1900; t.tm_mon = m - 1; t.tm_mday = d; t.tm_hour = 12; mktime(&t); return dayNumber(t.tm_year, t.tm_yday);
}
static void testPeriods() {
  auto has = [](uint8_t v, int p) { return (v >> p) & 1; };
  uint8_t v = periodsOver(dayOf(2026, 12, 24), dayOf(2026, 12, 25)); CHECK(has(v, PER_DAY) && !has(v, PER_WEEK) && !has(v, PER_MONTH) && !has(v, PER_YEAR));
  v = periodsOver(dayOf(2026, 12, 27), dayOf(2026, 12, 28)); CHECK(has(v, PER_WEEK) && !has(v, PER_MONTH));  // Sonntag auf Montag
  v = periodsOver(dayOf(2026, 12, 31), dayOf(2027, 1, 1)); CHECK(has(v, PER_DAY) && !has(v, PER_WEEK) && has(v, PER_MONTH) && has(v, PER_YEAR));
}

// ------------------------------------------------------------ Protokoll
static void testProto() {
  PbOut o;
  o.num(1, 0); CHECK(o.s.empty());
  o.num(1, 300); CHECK(o.s == std::string("\x08\xAC\x02", 3));
  o.s.clear(); o.s32(2, -60); CHECK(o.s == std::string("\x10\x77", 2));
  o.s.clear(); o.i32(4, -1); CHECK(o.s.size() == 11);
  o.s.clear(); o.num(1, 0xAABBCCDDEEFFULL); o.str(3, "hallo"); o.str(4, ""); o.num(200 & 0x1F, 7);
  PbIn in((const uint8_t *)o.s.data(), o.s.size());
  CHECK(in.next() && in.field == 1 && in.v == 0xAABBCCDDEEFFULL);
  CHECK(in.next() && in.field == 3 && std::string((const char *)in.d, in.n) == "hallo");
  CHECK(in.next() && in.field == 8 && in.v == 7); CHECK(!in.next() && !in.bad);
  { const uint8_t b[] = {0x1A, 0x7F, 1}; PbIn x(b, 3); CHECK(!x.next() && x.bad); }              // Länge über das Ende
  { const uint8_t b[] = {0x08, 0xFF, 0xFF}; PbIn x(b, 3); CHECK(!x.next() && x.bad); }
  { const uint8_t b[] = {0x1A, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x7F}; PbIn x(b, 10); CHECK(!x.next() && x.bad); }
  uint32_t t; const uint8_t *body; size_t n;
  std::string f = pbFrame(93, std::string(200, 'x')) + pbFrame(7, "");
  for (size_t k = 0; k < 204; k++) CHECK(pbParse((const uint8_t *)f.data(), k, t, body, n) == PB_MORE);
  int used = pbParse((const uint8_t *)f.data(), f.size(), t, body, n); CHECK(used == 204 && t == 93 && n == 200 && body[0] == 'x');
  CHECK(pbParse((const uint8_t *)f.data() + used, f.size() - used, t, body, n) == 3 && t == 7 && n == 0);
  { const uint8_t b[] = {1, 0, 0}; CHECK(pbParse(b, 3, t, body, n) == PB_BAD); }
  { const uint8_t b[] = {0, 0xFF, 0xFF, 0x7F, 1}; CHECK(pbParse(b, 5, t, body, n) == PB_BAD); }
  { const uint8_t b[] = {0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}; CHECK(pbParse(b, 6, t, body, n) == PB_BAD); }
  // Zufallsdaten dürfen nur "mehr", "trennen" oder einen gültigen Bereich liefern
  uint32_t r = 1; auto rnd = [&] { r = r * 1103515245u + 12345u; return (uint8_t)(r >> 16); };
  for (int k = 0; k < 200000; k++) {
    uint8_t b[24]; const size_t len = rnd() % 24; for (size_t i = 0; i < len; i++) b[i] = rnd(); if (len) b[0] = 0;
    const int u = pbParse(b, len, t, body, n);
    if (u > 0 && !(body >= b && body + n <= b + len)) { CHECK(false); break; }
    PbIn x(b, len); while (x.next()) if (x.d && !(x.d >= b && x.d + x.n <= b + len)) { CHECK(false); break; }
  }
  uint8_t le[6]; u64ToMac(0x3C1122334455ULL, le); CHECK(le[5] == 0x3C && le[0] == 0x55); CHECK(macToU64(le) == 0x3C1122334455ULL);
  o.s.clear(); pbUuid(o, 0x180F, nullptr);
  PbIn u((const uint8_t *)o.s.data(), o.s.size()); u.next(); CHECK(u.v == 0x0000180F00001000ULL); u.next(); CHECK(u.v == 0x800000805F9B34FBULL);
  uint8_t id[16] = {0xFB, 0x34, 0x9B, 0x5F, 0x80, 0, 0, 0x80, 0, 0x10, 0, 0, 0x0F, 0x18, 0, 0};
  PbOut p; pbUuid(p, 0, id); CHECK(p.s == o.s);
}

int main() {
  // Zeitpunkte: nie in der Zukunft, nie 0, auch beim Überlauf nach 49 Tagen
  for (uint32_t t : {0u, 1u, 2u, 3u, 1000u, 1001u, UINT32_MAX - 1, UINT32_MAX}) {
    CHECK(stamp(t) != 0);
    CHECK(t - stamp(t) <= 1);
  }

  testKey(); testMeter(); testCalib(); testTimers(); testPeriods(); testProto();
  printf("%d Prüfungen, %d Fehler\n", checks, fails);
  return fails != 0;
}
