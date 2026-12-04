// =====================================================================
//  ir_tasten.h - Raumluft Stube by Ossi: IR-Empfaenger (TSOP4838 an GPIO39)
//  1) Tastennamen der Seki-Fernbedienung (fuer die Einblendung am Display
//     und das Ereignis in HA). Unbekannte Tasten zeigt das Display mit
//     Protokoll + Adresse + Code an -> hier eintragen, fertig.
//  2) IrZugriff: schickt den Bildspeicher sofort ans Display, ohne die
//     Design-lambda zu zeichnen (fuer die Vollbild-Einblendung).
// =====================================================================
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>
#include "esphome/components/ili9xxx/ili9xxx_display.h"

struct IrTaste {
  const char *protokoll;  // "NEC", "SAMSUNG", "LG", "RC5", "RC6", "SONY", "PANASONIC"
  uint32_t adresse;       // bei SAMSUNG/LG/SONY immer 0
  uint32_t befehl;        // bei SAMSUNG/LG/SONY: der ganze Code (data)
  const char *name;       // Text auf dem Display (ohne Umlaute, kurz: max. ca. 9 Zeichen)
};

// ---- Seki-Tasten hier eintragen (Werte stehen bei unbekannten Tasten auf dem Display) ----
// Beispiel:  {"NEC", 0x00F7, 0x1A, "KANAL +"},
static const IrTaste IR_TASTEN[] = {
    // 04.12.2026 fest (gehen vor die gelernten, Einlernen kann sie nicht mehr vertauschen):
    // LG (Seki rote TV / schwarze Ein-Aus, VOL +/-) - Codes aus dem Verlauf des Nutzers
    {"NEC", 0xFB04, 0xF708, "TV EIN"},
    {"NEC", 0xFB04, 0xFD02, "LAUTER"},
    {"NEC", 0xFB04, 0xFC03, "LEISER"},
    // VU+ (RC6A, Adresse 0x8052, Toggle schon entfernt): PRG und Ziffern, wie von der Seki kopiert
    {"RC6A", 0x8052, 0x1020, "KANAL +"},
    {"RC6A", 0x8052, 0x1021, "KANAL -"},
    {"RC6A", 0x8052, 0x1000, "0"}, {"RC6A", 0x8052, 0x1001, "1"}, {"RC6A", 0x8052, 0x1002, "2"},
    {"RC6A", 0x8052, 0x1003, "3"}, {"RC6A", 0x8052, 0x1004, "4"}, {"RC6A", 0x8052, 0x1005, "5"},
    {"RC6A", 0x8052, 0x1006, "6"}, {"RC6A", 0x8052, 0x1007, "7"}, {"RC6A", 0x8052, 0x1008, "8"},
    {"RC6A", 0x8052, 0x1009, "9"},
    {nullptr, 0, 0, nullptr}  // Ende der Liste - muss bleiben
};

// Name einer Taste oder nullptr, wenn (noch) unbekannt
inline const char *ir_name(const char *protokoll, uint32_t adresse, uint32_t befehl) {
  for (const IrTaste *t = IR_TASTEN; t->protokoll != nullptr; t++) {
    if (strcmp(t->protokoll, protokoll) == 0 && t->adresse == adresse && t->befehl == befehl) return t->name;
  }
  return nullptr;
}

// display_() ist in ESPHome "protected". Ueber einen Zeiger auf die Member-Funktion,
// gebildet in einer abgeleiteten Klasse, darf man sie trotzdem regelkonform aufrufen.
struct IrZugriff : esphome::ili9xxx::ILI9XXXDisplay {
  static void senden(esphome::ili9xxx::ILI9XXXDisplay *d) {
    void (esphome::ili9xxx::ILI9XXXDisplay::*f)() = &IrZugriff::display_;
    (d->*f)();
  }
};

// ---- Seki Easy Plus: Tasten fuer den Einlern-Modus (HA-Knopf "IR-Tasten einlernen") ----
// Reihenfolge = Reihenfolge auf dem Display beim Einlernen (von oben nach unten).
// Die gelernten Codes stehen im Geraet (Flash), nicht hier.
static const int IR_SEKI_ANZAHL = 20;
static const char *const IR_SEKI_NAMEN[IR_SEKI_ANZAHL] = {
    "TV EIN", "AV", "EIN/AUS", "STUMM", "LAUTER", "KANAL +", "LEISER", "KANAL -",
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "TXT", "0", "STERN"};

// 04.12.2026: Einlernen nur Muttis Tasten (Stellen in IR_SEKI_NAMEN, Reihenfolge wie auf der Seki:
// rote TV, Ein/Aus, VOL +, PRG ^, VOL -, PRG v, dann die Ziffern 1-9 und 0). AV, STUMM, TXT, STERN werden
// nicht abgefragt; ihre gelernten Codes bleiben beim Einlernen unveraendert.
static const int IR_LERN_ANZAHL = 16;
static const int IR_LERN_FOLGE[IR_LERN_ANZAHL] = {0, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 18};

// Name einer gelernten Seki-Taste (Code = Adresse<<16 | Befehl) oder nullptr
template<typename T> inline const char *ir_seki_name(const T &gelernt, uint32_t code) {
  for (int i = 0; i < IR_SEKI_ANZAHL; i++)
    if (gelernt[i] != 0 && gelernt[i] == code) return IR_SEKI_NAMEN[i];
  return nullptr;
}

// ---- Alle Fernbedienungen: einheitlicher 32-bit-Code je Taste ----
// NEC wie bisher (Adresse<<16 | Befehl, passt zu schon gelernten Codes), alle anderen Protokolle: FNV-1a-Hash
inline uint32_t ir_fnv(uint32_t h, uint32_t v) {
  for (int i = 0; i < 4; i++) { h ^= (v >> (8 * i)) & 0xFF; h *= 16777619u; }
  return h;
}
inline uint32_t ir_code(const std::string &protokoll, int adresse, int befehl) {
  if (protokoll == "NEC") return (((uint32_t) adresse & 0xFFFF) << 16) | ((uint32_t) befehl & 0xFFFF);
  uint32_t h = 2166136261u;
  for (char c : protokoll) h = ir_fnv(h, (uint8_t) c);
  h = ir_fnv(ir_fnv(h, (uint32_t) adresse), (uint32_t) befehl);
  return h == 0 ? 1 : h;
}

// Unbekanntes Protokoll (z.B. Sat-Receiver): Rohzeiten in Bits umsetzen und hashen.
// Pulsabstand (meiste FBs): langer Abstand = 1; Pulsbreite (Sony-artig): langer Puls = 1;
// sonst (Manchester, RC5/RC6-artig): Dauer in Grundeinheiten. Nur der erste Rahmen. 0 = zu kurz/unbrauchbar.
inline uint32_t ir_roh_code(const std::vector<int32_t> &t) {
  if (t.size() < 20) return 0;
  size_t start = 0;
  int32_t minP = 100000, minS = 100000, maxP = 0, maxS = 0;
  for (size_t i = 2; i < t.size(); i++) {
    int32_t v = t[i];
    if (v < -5000) break;   // Pause = Ende des ersten Rahmens
    if (v > 0) { minP = std::min(minP, v); maxP = std::max(maxP, v); }
    else { minS = std::min(minS, -v); maxS = std::max(maxS, -v); }
  }
  if (minP == 100000 || minS == 100000) return 0;
  // Kopf ueberspringen (erster Puls deutlich laenger als die Datenpulse)
  if (t[0] > 3 * minP) start = 2;
  uint32_t h = 2166136261u; int bits = 0;
  bool abstand = maxS > minS * 16 / 10, breite = maxP > minP * 16 / 10;
  int32_t einheit = std::min(minP, minS);
  for (size_t i = start; i < t.size(); i++) {
    int32_t v = t[i];
    if (v < -5000) break;
    uint32_t bit;
    if (abstand) { if (v > 0) continue; bit = (-v > minS * 15 / 10) ? 1 : 0; }
    else if (breite) { if (v < 0) continue; bit = (v > minP * 15 / 10) ? 1 : 0; }
    else { int32_t a = v < 0 ? -v : v; bit = (uint32_t) std::min<int32_t>(3, (a + einheit / 2) / einheit) | (v < 0 ? 4 : 0); }
    h = ir_fnv(h, bit); bits++;
  }
  if (bits < 8) return 0;
  return h == 0 ? 1 : h;
}

// ---- Eigene Decoder fuer Rohsignale (wenn ESPHome nichts erkannt hat) ----
// RC6 Modus 6A (z.B. VU+, Microsoft MCE): Kopf 6T an / 2T aus, Startbit, 3 Modusbits, Trailer (2T), dann 16-32 Datenbits,
// Manchester mit T = 444 us. Ergebnis: daten (z.B. 0x8052 9 00C), bits. Toggle (Bit 15 bei 32 Bit) macht der Aufrufer weg.
// 04.12.2026: grund = warum es nicht ging (fuer den Sensor IR Rohdaten): 1 kein Kopf, 2 Startbit, 3 Modusbit, 4 Modus,
// 5 Trailer, 6 zu wenig Datenbits (bits sagt wie viele). 0 = ok.
static int ir_rc6a_grund = 0;
inline bool ir_rc6a(const std::vector<int32_t> &t, uint32_t &daten, int &bits) {
  const int32_t T = 444;
  ir_rc6a_grund = 1; bits = 0;
  size_t i = 0;
  while (i + 1 < t.size() && !(t[i] > 4 * T && t[i] < 8 * T && t[i + 1] < 0 && -t[i + 1] > T * 3 / 2 && -t[i + 1] < 3 * T)) i++;
  if (i + 1 >= t.size()) return false;
  std::vector<uint8_t> lv;   // Halbbits: 1 = Licht
  for (size_t k = i + 2; k < t.size(); k++) {
    int32_t a = t[k] < 0 ? -t[k] : t[k];
    if (t[k] < -5000) break;
    int n = (a + T / 2) / T;
    if (n < 1 || n > 4) break;
    for (int j = 0; j < n; j++) lv.push_back(t[k] > 0 ? 1 : 0);
  }
  // 04.12.2026: NICHT "bit" nennen - im ESP-Framework ist bit(n) ein Makro (1 << n): bit(1) war immer 2 -> nie erkannt
  size_t p = 0;
  auto rc6_halb = [&](int w) -> int {
    if (p + 2 * w > lv.size()) { if (p + w <= lv.size() && lv[p] == 1) { p += 2 * w; return 1; } return -1; }
    bool a1 = true, a0 = true, b1 = true, b0 = true;
    for (int j = 0; j < w; j++) { a1 &= lv[p + j] == 1; a0 &= lv[p + j] == 0; b1 &= lv[p + w + j] == 1; b0 &= lv[p + w + j] == 0; }
    p += 2 * w;
    if (a1 && b0) return 1;
    if (a0 && b1) return 0;
    return -2;
  };
  ir_rc6a_grund = 2;
  if (rc6_halb(1) != 1) return false;                       // Startbit
  ir_rc6a_grund = 3;
  int modus = 0;
  for (int j = 0; j < 3; j++) { int b = rc6_halb(1); if (b < 0) return false; modus = (modus << 1) | b; }
  ir_rc6a_grund = 4;
  if (modus != 6) return false;
  ir_rc6a_grund = 5;
  if (rc6_halb(2) < 0) return false;                        // Trailer
  ir_rc6a_grund = 6;
  daten = 0; bits = 0;
  while (bits < 32) { int b = rc6_halb(1); if (b < 0) break; daten = (daten << 1) | (uint32_t) b; bits++; }
  bool ok = bits == 32 || bits == 24 || bits == 20;   // nur volle Laengen, abgeschnittene Rahmen ergeben sonst falsche Codes
  if (ok) ir_rc6a_grund = 0;
  return ok;
}

// NEC tolerant (Stoerung vor dem Kopf erlaubt): Kopf ~9 ms an / ~4,5 ms aus, 32 Bit, LSB zuerst.
// adresse/befehl wie ESPHome (erste/zweite 16 Bit, z.B. LG 0xFB04 / 0xF708).
inline bool ir_nec_tolerant(const std::vector<int32_t> &t, uint16_t &adresse, uint16_t &befehl) {
  size_t i = 0;
  while (i + 1 < t.size() && !(t[i] > 7000 && t[i] < 11000 && t[i + 1] < -3500 && t[i + 1] > -5500)) i++;
  if (i + 1 + 64 >= t.size()) return false;
  uint32_t d = 0;
  for (int b = 0; b < 32; b++) {
    int32_t m = t[i + 2 + 2 * b], s = -t[i + 3 + 2 * b];
    if (m < 300 || m > 900 || s < 300 || s > 2200) return false;
    if (s > 1100) d |= (1u << b);
  }
  adresse = d & 0xFFFF; befehl = d >> 16;
  return true;
}
