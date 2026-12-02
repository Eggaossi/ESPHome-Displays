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
