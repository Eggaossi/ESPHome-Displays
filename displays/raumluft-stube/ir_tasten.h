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
