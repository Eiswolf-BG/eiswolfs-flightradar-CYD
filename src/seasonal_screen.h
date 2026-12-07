#pragma once
#include <TFT_eSPI.h>

// Saisonale Gruss-Screens (nur gezeichnete Formen, keine Bilddaten).
// Wird einmal pro Sekunde aus main.cpp::loop() aufgerufen und zeigt - nur
// innerhalb der jeweiligen Zeitfenster und nur einmal pro Jahr - einen
// Vollbild-Gruss, der bis zum Antippen von "OK" stehen bleibt.
namespace SeasonalScreen {
    // Prueft die aktuelle Ortszeit gegen die Zeitfenster und den dauerhaft
    // gespeicherten "schon bestaetigt"-Stand. Zeigt bei Treffer den Screen
    // (blockierend, bis OK getippt wurde - der Netzwerk-Task auf Core 0
    // laeuft dabei unberuehrt weiter) und gibt dann true zurueck, damit der
    // Aufrufer seinen Bildschirm neu aufbauen kann. Sonst false.
    bool checkAndShow(TFT_eSPI& tft);
}
