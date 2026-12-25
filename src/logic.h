// Ablauflogik ohne Hardware: Tastenmuster, Messchip CSE7766, Werkskalibrierung, Überlast, Zeiträume der Zähler.
// Frei von Arduino-Aufrufen, damit sie am Rechner testbar ist (test/).
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// ---------------------------------------------------------------- Taster (Verfahren vom 16-Kanal-Eingang)
static const uint32_t GESTURE_GAP_MS = 500;  // so lange auf den nächsten Druck warten

struct Key {
  bool enabled = true, multi = false, longRelease = false;
  uint16_t holdMs = 800;
  bool on = false;  // entprellter Zustand

  void (*edge)(bool active) = nullptr;
  void (*gesture)(const char *ev) = nullptr;

  // Beim Start den vorhandenen Pegel übernehmen: ein festgehaltener Taster ist kein Druck
  void init(bool active) {
    on = consumed = active;
    cnt = clicks = 0;
    holding = false;
  }
  // Alle 10 ms mit dem gelesenen Pegel aufrufen. 3 gleiche Werte hintereinander gelten als stabil
  void step(bool active, uint32_t now) {
    if (active != on) {
      if (++cnt >= 3) {
        cnt = 0;
        on = active;
        if (active) press(now);
        else release(now);
      }
    } else {
      cnt = 0;
    }
    if (!enabled || !multi || consumed) return;
    if (on && !holding && now - pressAt >= holdMs) {
      holding = true;
      clicks = 0;
      if (!longRelease) gesture("long");
    }
    if (!on && clicks && now - releaseAt >= GESTURE_GAP_MS) {
      const uint8_t c = clicks;
      clicks = 0;
      gesture(c == 1 ? "single" : c == 2 ? "double" : "triple");
    }
  }

 private:
  uint8_t cnt = 0, clicks = 0;
  uint32_t pressAt = 0, releaseAt = 0;
  bool holding = false, consumed = false;

  void press(uint32_t now) {
    pressAt = now;
    holding = consumed = false;
    if (enabled) edge(true);
  }
  void release(uint32_t now) {
    releaseAt = now;
    if (enabled) edge(false);
    if (holding) {
      holding = false;
      if (longRelease) gesture("long");
    } else if (enabled && !consumed) {
      if (multi) clicks++;
      else gesture("single");
    }
    consumed = false;
  }
};

// Zeitpunkt merken, bei dem 0 „keiner“ heißt. Er darf nie in der Zukunft liegen: millis() minus Zeitpunkt
// liefe sonst über und sähe wie 49 Tage aus. Statt 0 deshalb eine Millisekunde früher
static inline uint32_t stamp(uint32_t ms) { return ms ? ms : UINT32_MAX; }

// ---------------------------------------------------------------- Messchip CSE7766
// Sendet alle rund 50 ms 24 Byte mit 4800 Baud: Kopf, 0x5A, je 3 Byte Beiwert und Periode für Spannung, Strom und
// Leistung, Statusbits, 2 Byte Impulszähler, Prüfsumme über Byte 2 bis 22
struct Cse7766 {
  float v = 0, a = 0, p = 0;  // ohne Kalibrierung
  double wh = 0;              // Energie seit dem letzten Abholen, ohne Kalibrierung
  bool fault = false;         // der Chip meldet einen Fehler

  // true = neue Messwerte
  bool feed(uint8_t b) {
    if (n == sizeof(buf)) {
      memmove(buf, buf + 1, sizeof(buf) - 1);
      n--;
    }
    buf[n++] = b;
    while (n >= 2 && !(head(buf[0]) && buf[1] == 0x5A)) drop(1);
    if (n < sizeof(buf)) return false;
    uint8_t sum = 0;
    for (uint8_t k = 2; k < 23; k++) sum += buf[k];
    if (sum != buf[23]) {
      drop(1);  // 0x5A stand mitten in den Daten: beim nächsten möglichen Anfang weitersuchen
      while (n >= 2 && !(head(buf[0]) && buf[1] == 0x5A)) drop(1);
      return false;
    }
    n = 0;
    return parse();
  }
  // Nach einer Lücke im Datenstrom neu beginnen
  void gap() { n = 0; }

 private:
  uint8_t buf[24], n = 0;
  uint16_t pulses = 0;
  bool havePulses = false;
  uint32_t lastCycle = 0;

  static bool head(uint8_t b) { return b == 0x55 || b == 0xAA || (b >> 4) == 0xF; }
  void drop(uint8_t k) {
    n -= k;
    memmove(buf, buf + k, n);
  }
  uint32_t u24(uint8_t i) const { return ((uint32_t)buf[i] << 16) | ((uint32_t)buf[i + 1] << 8) | buf[i + 2]; }

  bool parse() {
    const uint8_t h = buf[0];
    // 0xF.: Bit 0 Beiwerte ungültig, Bit 1 Leistung, Bit 2 Strom, Bit 3 Spannung außerhalb des Bereichs
    fault = h == 0xAA || ((h >> 4) == 0xF && (h & 0x0D));
    if (fault) return false;
    const uint32_t cv = u24(2), tv = u24(5), ci = u24(8), ti = u24(11), cp = u24(14), tp = u24(17);
    const uint8_t adj = buf[20];
    const uint16_t cf = ((uint16_t)buf[21] << 8) | buf[22];

    if (havePulses) wh += (uint16_t)(cf - pulses) * (double)cp / 3.6e9;
    pulses = cf;
    havePulses = true;

    if ((adj & 0x40) && tv) v = (float)cv / tv;
    if ((h >> 4) == 0xF && (h & 0x02)) {
      p = 0;
      lastCycle = 0;
    } else if ((adj & 0x10) && tp) {
      p = (float)cp / tp;
      lastCycle = tp;
    } else if (!lastCycle || tp > 2 * (uint64_t)lastCycle) {
      p = 0;  // der nächste Impuls ist überfällig: die Last ist weg
      lastCycle = 0;
    }
    // Unter 50 mA misst der Chip den Strom nicht mehr zuverlässig
    if (p <= 0.05f * v) a = 0;
    else if ((adj & 0x20) && ti) a = (float)ci / ti;
    return true;
  }
};

// ---------------------------------------------------------------- Kalibrierung
// Sonoff misst jedes Gerät im Werk aus. Je drei Werte für Strom, Spannung und Leistung, einmal unter und einmal ab 300 W:
// y = a*1e-4*x² + b*1e-6*x + c*1e-9
struct Calib {
  enum What : uint8_t { AMP = 0, VOLT = 3, WATT = 6 };
  double c[18];
  float factor = 1.0f;  // je nach Platinenausführung 1,00 oder 1,02
  bool factory = false;

  Calib() {
    for (uint8_t i = 0; i < 18; i++) c[i] = i % 3 == 1 ? 1e6 : 0;
  }
  float apply(What w, float x, float rawP) const {
    const double *k = c + (rawP < 300.0f ? 0 : 9) + w;
    return (float)(k[0] * 1e-4 * x * x + k[1] * 1e-6 * x + k[2] * 1e-9);
  }
  // Text aus dem Werksspeicher: "calib_coefficient0":"[..],[..],…" mit 20 Zahlen, die ersten beiden sind unbenutzt
  bool parse(const char *text) {
    static const char KEY[] = "\"calib_coefficient0\":\"";
    const char *s = strstr(text, KEY);
    if (!s) return false;
    s += sizeof(KEY) - 1;
    double v[20];
    uint8_t n = 0;
    while (*s && *s != '"') {
      if (*s == ',' || *s == '[' || *s == ']' || *s == ' ') {
        s++;
        continue;
      }
      char *e;
      const double x = strtod(s, &e);
      if (e == s || n >= 20) return false;
      v[n++] = x;
      s = e;
    }
    if (n != 20) return false;
    for (uint8_t i = 0; i < 18; i++)
      if (!isfinite(v[i + 2])) return false;
    // Unbrauchbare Werte nicht übernehmen: 230 V, 4 A und 100 W bzw. 1000 W müssen ungefähr so herauskommen
    Calib t;
    memcpy(t.c, v + 2, sizeof(t.c));
    for (const float w : {100.0f, 1000.0f}) {
      const float x[] = {4.0f, 230.0f, w};
      for (uint8_t k = 0; k < 3; k++) {
        const float y = t.apply((What)(k * 3), x[k], w);
        if (!(y > 0.7f * x[k] && y < 1.3f * x[k])) return false;
      }
    }
    memcpy(c, t.c, sizeof(c));
    factory = true;
    return true;
  }
};

// ---------------------------------------------------------------- Überlast: erst nach 5 s am Stück abschalten
struct Overload {
  static const uint32_t HOLD_MS = 5000;
  bool over = false;
  uint32_t since = 0;
  // true = jetzt abschalten
  bool tick(float w, float limit, bool on, uint32_t now) {
    if (!on || !(w > limit)) {
      over = false;
      return false;
    }
    if (!over) {
      over = true;
      since = now;
    }
    if (now - since < HOLD_MS) return false;
    over = false;
    return true;
  }
};

// ---------------------------------------------------------------- Countdown: schaltet nach Ablauf um
struct Countdown {
  uint32_t until = 0, secs = 0;
  bool active = false;
  void set(uint32_t s, uint32_t now) {
    secs = s;
    active = s > 0;
    until = now + s * 1000UL;
  }
  bool tick(uint32_t now) {
    if (!active || (int32_t)(now - until) < 0) return false;
    active = false;
    secs = 0;
    return true;
  }
  uint32_t left(uint32_t now) const { return active ? (until - now + 999) / 1000 : 0; }
};

// ---------------------------------------------------------------- Zeiträume der Energiezähler
// Ein Tag ist als (Jahr % 100) * 366 + Tag im Jahr (ab 1) gespeichert, 0 = Uhrzeit unbekannt
enum : uint8_t { PER_DAY = 0, PER_WEEK, PER_MONTH, PER_YEAR, NUM_PER };
inline uint16_t dayNumber(int year, int yday) { return (uint16_t)((year % 100) * 366 + yday + 1); }

struct DayInfo {
  uint16_t year, week, month;  // week zählt durchgehend, Beginn Montag
};
inline DayInfo dayInfo(uint16_t no) {
  static const uint16_t START[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
  DayInfo d;
  d.year = (no - 1) / 366;
  const uint16_t yday = (no - 1) % 366, leap = d.year % 4 == 0;
  const uint32_t days = d.year * 365UL + (d.year + 3) / 4 + yday;  // seit 1.1.2000, einem Samstag
  d.week = (days + 5) / 7;
  d.month = 11;
  while (d.month && yday < START[d.month] + (d.month > 1 ? leap : 0)) d.month--;
  return d;
}

// Welche Zähler beginnen beim Wechsel von Tag a auf Tag b neu? Bit je Zeitraum.
// Springt die Uhr zurück, bleibt alles stehen
inline uint8_t periodsOver(uint16_t a, uint16_t b) {
  if (!a || !b || b <= a) return 0;
  const DayInfo x = dayInfo(a), y = dayInfo(b);
  uint8_t m = 1 << PER_DAY;
  if (x.week != y.week) m |= 1 << PER_WEEK;
  if (x.year != y.year || x.month != y.month) m |= 1 << PER_MONTH;
  if (x.year != y.year) m |= 1 << PER_YEAR;
  return m;
}
