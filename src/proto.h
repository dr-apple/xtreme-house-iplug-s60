// Protocol-Buffers-Nachrichten der ESPHome-Schnittstelle, nur was ein Bluetooth-Proxy braucht.
// Beschreibung: github.com/esphome/aioesphomeapi (api.proto). Frei von Arduino-Aufrufen, damit am Rechner testbar.
#pragma once
#include <stdint.h>
#include <string>

struct PbOut {
  std::string s;
  void varint(uint64_t v) {
    while (v >= 0x80) {
      s += (char)(v | 0x80);
      v >>= 7;
    }
    s += (char)v;
  }
  void num(uint8_t field, uint64_t v) {
    if (!v) return;  // Vorgabewerte werden nicht übertragen
    varint(field << 3);
    varint(v);
  }
  // Feld einer Liste: auch 0 übertragen
  void item(uint8_t field, uint64_t v) {
    varint(field << 3);
    varint(v);
  }
  void i32(uint8_t field, int32_t v) { num(field, (uint64_t)(int64_t)v); }
  void s32(uint8_t field, int32_t v) { num(field, ((uint32_t)v << 1) ^ (uint32_t)(v >> 31)); }
  void bytes(uint8_t field, const void *d, size_t n) {
    varint((field << 3) | 2);
    varint(n);
    s.append((const char *)d, n);
  }
  void str(uint8_t field, const std::string &v) {
    if (!v.empty()) bytes(field, v.data(), v.size());
  }
};

// Liest Feld für Feld: while (in.next()) switch (in.field) …
struct PbIn {
  const uint8_t *p, *end;
  uint32_t field = 0;
  uint64_t v = 0;
  const uint8_t *d = nullptr;
  size_t n = 0;
  bool bad = false;
  PbIn(const uint8_t *b, size_t len) : p(b), end(b + len) {}

  bool varint(uint64_t &out) {
    out = 0;
    for (uint8_t sh = 0; sh < 64 && p < end; sh += 7) {
      const uint8_t b = *p++;
      out |= (uint64_t)(b & 0x7F) << sh;
      if (!(b & 0x80)) return true;
    }
    return !(bad = true);
  }
  bool next() {
    if (bad || p >= end) return false;
    uint64_t t;
    if (!varint(t)) return false;
    field = t >> 3;
    v = 0;
    d = nullptr;
    n = 0;
    uint64_t len;
    switch (t & 7) {
      case 0: return varint(v);
      case 1: len = 8; break;
      case 5: len = 4; break;
      case 2:
        if (!varint(len)) return false;
        break;
      default: return !(bad = true);
    }
    if (len > (uint64_t)(end - p)) return !(bad = true);
    d = p;
    n = len;
    p += len;
    return true;
  }
};

// Rahmen: 0x00, Länge, Typ, Inhalt
inline std::string pbFrame(uint32_t type, const std::string &body) {
  PbOut o;
  o.s.reserve(body.size() + 8);
  o.s += '\0';
  o.varint(body.size());
  o.varint(type);
  o.s += body;
  return std::move(o.s);
}

static const size_t PB_MAX_FRAME = 4096;
enum : int { PB_BAD = -1, PB_MORE = 0 };
// Eine Nachricht am Anfang von b: Rückgabe = verbrauchte Bytes, PB_MORE = noch nicht vollständig, PB_BAD = trennen
inline int pbParse(const uint8_t *b, size_t len, uint32_t &type, const uint8_t *&body, size_t &n) {
  if (!len) return PB_MORE;
  if (b[0] != 0) return PB_BAD;  // 0x01 = verschlüsselt, wird nicht unterstützt
  size_t i = 1;
  uint32_t f[2];
  for (uint8_t k = 0; k < 2; k++) {
    f[k] = 0;
    for (uint8_t sh = 0;; sh += 7) {
      if (i >= len) return PB_MORE;
      if (sh > 21) return PB_BAD;
      const uint8_t c = b[i++];
      f[k] |= (uint32_t)(c & 0x7F) << sh;
      if (!(c & 0x80)) break;
    }
  }
  if (f[0] > PB_MAX_FRAME) return PB_BAD;
  if (len - i < f[0]) return PB_MORE;
  type = f[1];
  body = b + i;
  n = f[0];
  return (int)(i + n);
}

// MAC wie in der Schnittstelle: 0xAABBCCDDEEFF. NimBLE speichert sie rückwärts
inline uint64_t macToU64(const uint8_t *le) {
  uint64_t v = 0;
  for (int i = 5; i >= 0; i--) v = (v << 8) | le[i];
  return v;
}
inline void u64ToMac(uint64_t v, uint8_t *le) {
  for (int i = 0; i < 6; i++, v >>= 8) le[i] = (uint8_t)v;
}

// UUID als zwei 64-Bit-Zahlen (Feld 1). Kurze UUIDs werden mit der Bluetooth-Basis ergänzt
inline void pbUuid(PbOut &o, uint32_t shortUuid, const uint8_t *le128) {
  uint64_t hi = 0, lo = 0;
  if (le128) {
    for (int i = 15; i >= 8; i--) hi = (hi << 8) | le128[i];
    for (int i = 7; i >= 0; i--) lo = (lo << 8) | le128[i];
  } else {
    hi = ((uint64_t)shortUuid << 32) | 0x00001000ULL;
    lo = 0x800000805F9B34FBULL;
  }
  o.item(1, hi);
  o.item(1, lo);
}
