#include <Arduino.h>
#include <esp_task_wdt.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <SD.h>
#include <WiFi.h>
#include <time.h>
#include <qrcode.h>
#include "ui_theme.h"

#include "config.h"
#include "aircraft.h"
#include "radar_math.h"
#include "aircraft_table.h"
#include "airline_lookup.h"
#include "airline_filter.h"
#include "aircraft_watchlist.h"
#include "squawk_watchlist.h"
#include "type_watchlist.h"
#include "route_watchlist.h"
#include "sd_storage.h"
#include "wifi_manager.h"
#include "location_manager.h"
#include "location_presets.h"
#include "units.h"
#include "sun_times.h"
#include "adsb_client.h"
#include "touch_input.h"
#include "calibration_screen.h"
#include "wifi_setup_screen.h"
#include "wifi_manage_screen.h"
#include "menu_screen.h"
#include "radar_theme_screen.h"
#include "timeout_screen.h"
#include "settings_store.h"
#include "net_task.h"
#include "radar_screen.h"
#include "perf_tuner.h"
#include "splash_screen.h"
#include "led_alert.h"
#include "speaker_alert.h"
#include "flight_logbook.h"
#include "weather.h"
#include "i18n.h"
#include "first_run_welcome_screen.h"
#include "first_run_language_screen.h"
#include "first_run_location_screen.h"
#include "first_run_complete_screen.h"
#include "menu_stars.h"
#include "radar_logo.h"
#include "dev_file_manager_screen.h"
#include "seasonal_screen.h"
#include "ui_font.h"
#include "changelog.h"
#include "ota_update.h"
#include "auto_brightness.h"
#include "web_export_server.h"
#include <math.h>

TFT_eSPI tft = TFT_eSPI();

// Nur noch EINE Kopfzeile (siehe HEADER_ROW_Y/HEADER_ROW_H weiter unten,
// wo Uhrzeit/Mode/Wetter/Menu/WLAN jetzt alle nebeneinander sitzen) -
// CONTENT_TOP dementsprechend kleiner als frueher (vorher zwei Zeilen,
// 42px), jetzt knapp unterhalb der einzigen Zeile (endet bei y=25).
constexpr int16_t CONTENT_TOP = 29;
constexpr uint32_t POLL_INTERVAL_MS = 300;
constexpr uint32_t SWEEP_TICK_MS = 80;
constexpr uint32_t STATUS_LINE_UPDATE_MS = 1000;
uint32_t lastPollMs = 0;
uint32_t lastSweepMs = 0;
uint32_t lastStatusLineMs = 0;
uint32_t lastRenderedVersion = 0xFFFFFFFF;
Weather::Condition lastRenderedWeather = Weather::Condition::Unknown;
bool lastRenderedUpdateAvailable = false;
// Zuletzt fuer die Kopfzeilen-Buttons (Menu/Mode/Augen-Icon) tatsaechlich
// gezeichnetes Farbschema (SettingsStore::radarThemeIndex()) - siehe
// updateStatusLine(). Bug (Alex' Meldung): ein Farbschema-Wechsel ueber
// die neue Web-Fernsteuerung (/control/theme), waehrend niemand das
// Geraet antippt, wurde vorher gar nicht erkannt, weil diese drei Buttons
// nur bei einem Update-Verfuegbar-Zustandswechsel oder beim einmaligen
// drawHeader() neu gezeichnet wurden - reines "hat sich der ANGEZEIGTE
// INHALT geaendert"-Gating, nie auf die Themenfarbe selbst geprueft.
// 0xFF als Startwert stellt sicher, dass der allererste drawHeader()-
// Aufruf/updateStatusLine()-Tick den Wert sicher als "neu" erkennt.
uint8_t lastRenderedThemeIndex = 0xFF;
bool forceRedraw = false;
bool wasEmergency = false;
bool bannerBlinkOn = false;

constexpr uint8_t BACKLIGHT_FULL = 255;
constexpr uint8_t BACKLIGHT_PWM_CHANNEL = 0;
uint32_t lastInteractionMs = 0;
bool screenDimmed = false;
bool nightDimActive = false;

// Ruhebildschirm (Menue > System > Ruhebildschirm, siehe SettingsStore::
// screensaverEnabled()) - true, waehrend statt des komplett dunklen
// Backlights ein gedimmter Sternenhimmel mit Uhrzeit angezeigt wird.
// Getrennt von screenDimmed, da NICHT jeder Timeout automatisch ein
// Ruhebildschirm ist (Default bleibt: Backlight komplett aus) - siehe
// loop() weiter unten.
bool screensaverShowing = false;
uint32_t lastScreensaverClockMs = 0;

// "Was war das gerade?"-Rueckblick (Alex' Auftrag) - Schnappschuss des
// zuletzt naechstgelegenen Flugzeugs, eingefroren GENAU beim Eintritt in
// den Ruhe-/Dimm-Zustand (siehe loop() weiter unten) - bewusst NICHT der
// live weiterlaufende Wert aus drawScreensaverNearestAircraft() (der
// aktualisiert sich automatisch weiter und zeigt bei leerem Himmel gar
// nichts mehr an). "Noch keine Daten" (eigener i18n-String), falls seit
// dem letzten Boot noch kein Flugzeug erfasst wurde.
bool lastKnownNearestValid = false;
char lastKnownNearestCallsign[9] = {0};
char lastKnownNearestType[9] = {0};
float lastKnownNearestDistanceKm = 0;
// Zeigt den Schnappschuss fuer ein paar Sekunden an (statt dauerhaft) -
// danach faellt die Zeile automatisch auf die normale, live weiterlaufende
// Anzeige zurueck (lastScreensaverAircraftText-Cache erzwingt dafuer kein
// Sonderverhalten, siehe showNearestRecall() unten).
uint32_t nearestRecallShownUntilMs = 0;

// Wandelt die Nutzer-Helligkeit (Menue > System > Helligkeit, 10-100%) in
// einen PWM-Wert 0-255 um - ersetzt das bisher fest verdrahtete
// BACKLIGHT_FULL als "normale" Helligkeit ueberall unten. Bei aktiver
// Auto-Helligkeit (SettingsStore::autoBrightnessEnabled()) wird der
// gespeicherte manuelle Prozentwert durch den zuletzt vom Lichtsensor
// abgeleiteten, geglaetteten Wert ersetzt (siehe auto_brightness.h) - ALLE
// Aufrufer dieser Funktion (Nachtmodus, Ruhebildschirm-Dimmung, normaler
// Boot-Wert) profitieren dadurch automatisch mit, ohne selbst etwas ueber
// Auto-Helligkeit wissen zu muessen.
uint8_t normalBacklightPwm() {
    uint8_t percent = SettingsStore::autoBrightnessEnabled()
        ? AutoBrightness::currentPercent()
        : SettingsStore::brightnessPercent();
    return (uint8_t)((uint16_t)percent * 255 / 100);
}

// Nachtmodus-Helligkeit RELATIV zur normalen Helligkeit (siehe
// Config::NIGHT_DIM_REDUCTION_PERCENT) statt eines festen Absolutwerts -
// so bleibt der Dimm-Effekt bei JEDER eingestellten Normalhelligkeit
// spuerbar, auch bei schon niedrig eingestellter Helligkeit.
uint8_t nightDimBacklightPwm() {
    uint32_t normal = normalBacklightPwm();
    return (uint8_t)(normal * (100 - Config::NIGHT_DIM_REDUCTION_PERCENT) / 100);
}

// Eigene, deutlich staerkere Dimmstufe fuer den Ruhebildschirm (siehe
// Config::SCREENSAVER_DIM_REDUCTION_PERCENT) - die normale Nachtabsenkung
// war dafuer zu hell, da der Ruhebildschirm den ganzen Bildschirminhalt
// ersetzt und oft laengere Zeit laeuft.
uint8_t screensaverBacklightPwm() {
    uint32_t normal = normalBacklightPwm();
    return (uint8_t)(normal * (100 - Config::SCREENSAVER_DIM_REDUCTION_PERCENT) / 100);
}

struct Rect {
    int16_t x, y, w, h;
    bool contains(int16_t px, int16_t py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};

// Kopfzeile: SIEBTER FIX (Alex' Wunsch, ganz genau nach Beschreibung) -
// jetzt EINE einzige Zeile statt zwei (vorher Icon-Zeile + separate
// Uhr-Zeile darunter). Reihenfolge links nach rechts: Uhrzeit, Mode-
// Button, Wetter-Icon, Menu-Button, WLAN-Balken. Das Wetter-Icon sitzt
// exakt bei SCREEN_WIDTH/2 zentriert, Mode/Menu symmetrisch (gleicher
// GAP, gleiche Boxbreite) links/rechts davon, Uhrzeit ganz links, WLAN
// ganz rechts. Boxbreiten von Mode/Menu und die Uhr-Reservebreite werden
// per tft.textWidth() zur Laufzeit gemessen (nicht geschaetzt) - siehe
// layoutHeaderOnce() weiter unten, einmalig beim ersten drawHeader()-
// Aufruf berechnet, da erst dann der Font sicher gesetzt ist. Deshalb
// hier nur Platzhalter-Werte (x/w=0) fuer die zur Laufzeit berechneten
// Felder - siehe layoutHeaderOnce().
constexpr int16_t HEADER_ROW_Y = 3;
constexpr int16_t HEADER_ROW_H = 22;
constexpr int16_t HEADER_GAP = 6;

// Vorgezogen aus dem urspruenglichen Standort weiter unten (bei
// updateWifiIcon()) - wird jetzt auch in layoutHeaderOnce() gebraucht, um
// die sichtbare WLAN-Icon-Flaeche (fix an SCREEN_WIDTH-WIFI_ICON_W-2, siehe
// updateWifiIcon()) fuer die Positionierung des neuen eyeIconRect zu kennen.
constexpr int16_t WIFI_ICON_W = 22;
constexpr int16_t WIFI_ICON_H = 14;

// Platz, an dem frueher der Cam-Button war (siehe entfernte Screenshot-
// Funktion) - zeigt jetzt stattdessen ein kleines Wetter-Icon fuer den
// aktuell aktiven Standort (siehe weather.cpp/Weather::update()). Feste
// Breite (Icon-Groesse), x wird in layoutHeaderOnce() auf SCREEN_WIDTH/2
// zentriert.
Rect weatherIconRect = {0, HEADER_ROW_Y, 42, HEADER_ROW_H};

// "Mode"-Button - Direktzugriff auf das "Radar-Darstellung"-Untermenue
// (CRT-Phosphor/Radar-Puls, siehe radar_theme_screen.cpp).
// x/w werden in layoutHeaderOnce() bestimmt: symmetrisch links vom
// zentrierten Wetter-Icon, Breite = gemessene Textbreite von "Mode" +
// Padding.
Rect modesBtn = {0, HEADER_ROW_Y, 0, HEADER_ROW_H};

// x/w werden in layoutHeaderOnce() bestimmt: symmetrisch rechts vom
// zentrierten Wetter-Icon (gleicher GAP wie bei modesBtn), Breite =
// gemessene Textbreite von "Menu" + Padding.
Rect menuBtn = {0, HEADER_ROW_Y, 0, HEADER_ROW_H};

// Tippbereich fuer die WLAN-Balken ganz rechts (siehe updateWifiIcon()/
// drawWifiIcon() unten, WIFI_ICON_W/H dort) - das sichtbare Icon sitzt
// fest an SCREEN_WIDTH-WIFI_ICON_W-2. x/w werden in layoutHeaderOnce() auf
// GENAU diese sichtbare Icon-Flaeche gesetzt (frueher grosszuegiger bis
// direkt an den Menu-Button heran, das wuerde aber jetzt den neuen
// eyeIconRect-Tippbereich dazwischen ueberlappen, siehe dort).
Rect wifiIconRect = {0, HEADER_ROW_Y, 0, HEADER_ROW_H};

// Augen-Icon zwischen Menu-Button und WLAN-Anzeige - Direktzugriff auf den
// "Anzeigefilter"-Screen (Bodenfahrzeuge/Helikopter/Niedrigflieger-Filter,
// MenuScreen::run(tft, true)), Alex' Wunsch fuer schnelleren Zugriff ohne
// erst durchs Menue zu muessen. x/w werden in layoutHeaderOnce() zentriert
// im verbleibenden Zwischenraum bestimmt (siehe dortiger Kommentar fuer die
// exakte Positionsrechnung).
Rect eyeIconRect = {0, HEADER_ROW_Y, 0, HEADER_ROW_H};

// Tippbereich fuer die Kopfzeilen-Uhr (siehe updateStatusLine()) - oeffnet
// den Bildschirm-Timeout-Screen (Menue > System > Bildschirm-Timeout).
// Rueckt jetzt an die Stelle, wo vorher das Wetter-Icon sass (ganz links
// in DERSELBEN Zeile, keine eigene Uhr-Zeile mehr). Breite = gemessene
// Breite des laengstmoeglichen Zeit-Strings ("12:59PM", 12h-Format mit
// AM/PM), damit die Tippzone/Loeschbreite bei JEDER Zeiteinstellung
// ausreicht - siehe layoutHeaderOnce().
Rect clockRect = {2, HEADER_ROW_Y, 0, HEADER_ROW_H};

// Einmalige Kopfzeilen-Vermessung/-Platzierung (Alex' expliziter Wunsch:
// "die exakte X-Position jedes Elements" - deshalb zur Laufzeit per
// tft.textWidth() gemessen statt geschaetzt, gleiches Prinzip wie zuvor
// bei der frueheren Mode-Button-Positionierung). Wird ganz am Anfang von
// drawHeader() aufgerufen (dort ist der globale Font bereits per
// setFreeFont() in setup() gesetzt), einmalig dank static-Guard.
void layoutHeaderOnce() {
    static bool done = false;
    if (done) return;
    done = true;

    tft.setTextSize(1);
    constexpr int16_t BTN_PAD = 14; // 7px Innenabstand links/rechts vom Text
    int16_t modeTextW = tft.textWidth("Mode");
    int16_t menuTextW = tft.textWidth("Menu");
    modesBtn.w = (int16_t)(modeTextW + BTN_PAD);
    menuBtn.w = (int16_t)(menuTextW + BTN_PAD);

    // Alex' Wunsch: Mode/Menu jeweils 5px naeher ans Wetter-Icon heran als
    // der sonstige HEADER_GAP (6px) - eigener, kleinerer Abstand nur fuer
    // diese beiden Nachbarn des zentrierten Wetter-Icons, der allgemeine
    // HEADER_GAP (WLAN-Zone unten) bleibt unveraendert.
    constexpr int16_t WEATHER_NEIGHBOR_GAP = HEADER_GAP - 5;
    weatherIconRect.x = (int16_t)(Config::SCREEN_WIDTH / 2 - weatherIconRect.w / 2);
    modesBtn.x = (int16_t)(weatherIconRect.x - WEATHER_NEIGHBOR_GAP - modesBtn.w);
    menuBtn.x = (int16_t)(weatherIconRect.x + weatherIconRect.w + WEATHER_NEIGHBOR_GAP);

    // Breitester moeglicher Zeit-String (12h-Format mit AM/PM) - siehe
    // Kommentar bei clockRect oben.
    clockRect.w = tft.textWidth("12:59PM");

    // WLAN-Zone: vom rechten Bildschirmrand bis kurz nach dem Ende von
    // menuBtn (mit GAP), damit garantiert keine Ueberlappung entsteht,
    // unabhaengig von der gemessenen menuBtn-Breite.
    // wifiIconRect deckt jetzt GENAU die sichtbare WLAN-Balken-Flaeche ab
    // (fix an SCREEN_WIDTH-WIFI_ICON_W-2, siehe updateWifiIcon()) statt wie
    // frueher grosszuegig bis direkt an menuBtn heranzureichen - der
    // Zwischenraum gehoert jetzt dem neuen Augen-Icon (eyeIconRect unten).
    wifiIconRect.x = (int16_t)(Config::SCREEN_WIDTH - WIFI_ICON_W - 2);
    wifiIconRect.w = WIFI_ICON_W;

    // Augen-Icon: zentriert im verbleibenden Zwischenraum zwischen
    // menuBtn-Ende und dem sichtbaren WLAN-Icon, mit 3px Sicherheitsabstand
    // zu beiden Tippzonen (menuBtn bzw. wifiIconRect) - siehe drawEyeFilterIcon()
    // fuer die eigentliche Zeichnung (Radius 6 + Iris-Punkt, mittig in
    // eyeIconRect platziert). Bei der gemessenen Standard-Kopfzeile
    // (menuBtn.w mit "Menu"+Padding, SCREEN_WIDTH=240) ergibt das eine
    // Tippzone von 27px Breite bei je 10px sichtbarem Icon-Abstand zu den
    // Nachbarn (Positionsplanung im Auftrags-Chat dokumentiert).
    constexpr int16_t EYE_SAFETY_GAP = 3;
    int16_t eyeZoneStart = (int16_t)(menuBtn.x + menuBtn.w + EYE_SAFETY_GAP);
    int16_t eyeZoneEnd = (int16_t)(wifiIconRect.x - EYE_SAFETY_GAP);
    eyeIconRect.x = eyeZoneStart;
    eyeIconRect.w = (int16_t)(eyeZoneEnd - eyeZoneStart);
}

// Zeichnet NUR den pulsierenden roten Update-Punkt oben rechts am Menu-
// Button (ohne Rahmen/"Menu"-Text) - ausgelagert aus drawMenuButton(),
// damit updateStatusLine() den Punkt bei JEDEM Tick neu zeichnen kann,
// ohne jedesmal auch Rahmen+Text unnoetig mitzuzeichnen (siehe Aufrufer
// unten). Muss vom Aufrufer selbst mit OtaUpdate::isUpdateAvailable()
// abgesichert werden, ruft hier bewusst nicht selbst ab, um bei
// drawMenuButton() nicht doppelt zu pruefen.
void drawMenuUpdateDot() {
    // Kleiner roter Punkt oben rechts am Menu-Button - "es gibt etwas
    // Neues zu sehen", analog zu App-Badges auf dem Smartphone. Bewusst
    // rein optisch (keine Zahl/kein Text), da hier ohnehin nur GENAU
    // EIN Zustand angezeigt werden muss (Update verfuegbar oder nicht).
    // Gleiche Bedingung wird auch fuer die Badges auf der "System"-
    // Kachel (menu_screen.cpp) und dem Live-Verkehr-Icon in der unteren
    // linken Radarecke (radar_screen.cpp, VOR dem Umzug hierher)
    // benutzt.
    //
    // Pulsiert sanft (Alex' Wunsch): der Update-Hinweis ist von der
    // Radarecke hierher umgezogen (siehe radar_screen.cpp::
    // drawLiveTrafficCornerButton(), die Ecke ist jetzt ein dauerhafter,
    // NICHT pulsierender Live-Verkehr-Zugang) - gleiche Sinus-Berechnung/
    // Periode wie das dortige, jetzt entfernte "!"-Icon als Vorlage.
    // Muss bei JEDEM updateStatusLine()-Tick (jede Sekunde) neu gezeichnet
    // werden, nicht nur bei einer Zustandsaenderung von isUpdateAvailable()
    // - sonst bliebe der Punkt dauerhaft bei der Helligkeit stehen, die er
    // im einen Frame des Zustandswechsels zufaellig hatte, statt sichtbar
    // weiterzupulsieren.
    constexpr uint32_t UPDATE_DOT_PULSE_PERIOD_MS = 2600;
    uint32_t phase = millis() % UPDATE_DOT_PULSE_PERIOD_MS;
    float t = (float)phase / (float)UPDATE_DOT_PULSE_PERIOD_MS;
    float breathe = (sinf(t * 2.0f * PI) + 1.0f) / 2.0f; // 0..1
    // Reiner Rot-Kanal-Wechsel (G/B sind bei TFT_RED ohnehin 0) zwischen
    // gedimmtem und vollem Rot - kein generischer Farb-Dimm-Helfer
    // noetig, da nur der eine 5-Bit-Kanal betroffen ist.
    uint8_t r5 = (uint8_t)(10.0f + (31.0f - 10.0f) * breathe + 0.5f); // ~32%..100% Rot
    uint16_t color = (uint16_t)(r5 << 11);
    tft.fillCircle((int16_t)(menuBtn.x + menuBtn.w - 3), (int16_t)(menuBtn.y + 3), 3, color);
    tft.drawCircle((int16_t)(menuBtn.x + menuBtn.w - 3), (int16_t)(menuBtn.y + 3), 3, TFT_BLACK);
}

void drawMenuButton() {
    // Folgt dem gewaehlten Radar-Farbschema (Menue > System > Radar-
    // Darstellung) - mittlerweile wie JEDER Button im Projekt, siehe
    // ui_theme.h. RadarScreen::themeColor() bleibt als bestehender,
    // duenner Wrapper um UiTheme::accentColor() erhalten.
    uint16_t color = RadarScreen::themeColor(tft);
    tft.fillRoundRect(menuBtn.x, menuBtn.y, menuBtn.w, menuBtn.h, 4, TFT_BLACK);
    tft.drawRoundRect(menuBtn.x, menuBtn.y, menuBtn.w, menuBtn.h, 4, color);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(color, TFT_BLACK);
    tft.drawString("Menu", menuBtn.x + menuBtn.w / 2, menuBtn.y + menuBtn.h / 2);
    tft.setTextDatum(TL_DATUM);

    if (OtaUpdate::isUpdateAvailable()) {
        drawMenuUpdateDot();
    }
}

// Direktzugriff auf RadarThemeScreen (siehe modesBtn oben) - im selben
// Stil wie drawMenuButton() (fillRoundRect/drawRoundRect + MC_DATUM-
// zentrierter Text), inzwischen auch in derselben Farbe (frueher fest
// Gelb, unabhaengig vom Farbthema - Alex' ausdruecklicher Wunsch, das an
// den Rest der UI anzugleichen). Sitzt in der Icon-Zeile (zweites
// Viertel, siehe modesBtn oben), deshalb keine dynamische x-Berechnung
// relativ zur Uhr mehr noetig - modesBtn.x ist ein fester Wert wie bei
// menuBtn/weatherIconRect.
void drawModesButton() {
    uint16_t color = RadarScreen::themeColor(tft);
    tft.fillRoundRect(modesBtn.x, modesBtn.y, modesBtn.w, modesBtn.h, 4, TFT_BLACK);
    tft.drawRoundRect(modesBtn.x, modesBtn.y, modesBtn.w, modesBtn.h, 4, color);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(color, TFT_BLACK);
    tft.drawString("Mode", (int16_t)(modesBtn.x + modesBtn.w / 2), (int16_t)(modesBtn.y + modesBtn.h / 2));
    tft.setTextDatum(TL_DATUM);
}

// Augen-Icon (eyeIconRect) - Direktzugriff auf den "Anzeigefilter"-Screen
// (Bodenfahrzeuge/Helikopter/Niedrigflieger, siehe Tap-Handler weiter
// unten). Bewusst KEIN Rahmen/Button-Kasten wie bei Mode/Menu und KEIN
// Textlabel (Alex' ausdruecklicher Wunsch) - nur das reine Symbol: ein
// Kreis (Aussenlinie) mit einem kleinen ausgefuellten Punkt (Iris) in der
// Mitte. Mittig in eyeIconRect platziert (siehe layoutHeaderOnce() fuer die
// Positionsrechnung), Radius bewusst klein (6px) gewaehlt, damit beidseitig
// sichtbarer Abstand zu Menu-Button und WLAN-Anzeige bleibt.
void drawEyeFilterIcon() {
    int16_t cx = (int16_t)(eyeIconRect.x + eyeIconRect.w / 2);
    int16_t cy = (int16_t)(eyeIconRect.y + eyeIconRect.h / 2);
    tft.fillRect(eyeIconRect.x, eyeIconRect.y, eyeIconRect.w, eyeIconRect.h, TFT_BLACK);
    tft.drawCircle(cx, cy, 6, UiTheme::accentColor(tft));
    tft.fillCircle(cx, cy, 2, UiTheme::accentColor(tft));
}

// Kleine, mit einfachen TFT_eSPI-Grundformen gezeichnete Wolke (kein
// Bild/Font noetig) - Basis fuer die Regen/Schnee/Gewitter-Varianten.
void drawCloudShape(int16_t cx, int16_t cy, uint16_t color) {
    tft.fillCircle(cx - 5, cy + 1, 3, color);
    tft.fillCircle(cx - 1, cy - 2, 4, color);
    tft.fillCircle(cx + 4, cy, 4, color);
    tft.fillRect(cx - 8, cy, 13, 3, color);
}

// Sonne mit ein paar Strahlen ringsum, ebenfalls nur aus Grundformen.
void drawSunShape(int16_t cx, int16_t cy, int16_t r, uint16_t color) {
    tft.fillCircle(cx, cy, r, color);
    for (uint8_t i = 0; i < 8; i++) {
        float angle = i * (PI / 4.0f);
        int16_t x1 = cx + (int16_t)((r + 2) * cosf(angle));
        int16_t y1 = cy + (int16_t)((r + 2) * sinf(angle));
        int16_t x2 = cx + (int16_t)((r + 4) * cosf(angle));
        int16_t y2 = cy + (int16_t)((r + 4) * sinf(angle));
        tft.drawLine(x1, y1, x2, y2, color);
    }
}

// Zeichnet das Wetter-Icon passend zur zuletzt abgefragten Wetterlage
// (Weather::current()) - bei Weather::Condition::Unknown (noch keine
// erfolgreiche Abfrage, z.B. kurz nach dem Booten) bleibt die Flaeche
// einfach leer, statt einen Platzhalter anzuzeigen.
void drawWeatherIcon() {
    int16_t cx = weatherIconRect.x + weatherIconRect.w / 2;
    int16_t cy = weatherIconRect.y + weatherIconRect.h / 2;

    tft.fillRect(weatherIconRect.x, weatherIconRect.y, weatherIconRect.w, weatherIconRect.h, TFT_BLACK);

    switch (Weather::current()) {
        case Weather::Condition::Clear:
            drawSunShape(cx, cy, 6, TFT_YELLOW);
            break;
        case Weather::Condition::PartlyCloudy:
            drawSunShape((int16_t)(cx - 4), (int16_t)(cy - 3), 4, TFT_YELLOW);
            drawCloudShape((int16_t)(cx + 3), (int16_t)(cy + 2), TFT_LIGHTGREY);
            break;
        case Weather::Condition::Cloudy:
            drawCloudShape(cx, cy, TFT_LIGHTGREY);
            break;
        case Weather::Condition::Rain:
            drawCloudShape(cx, (int16_t)(cy - 3), TFT_LIGHTGREY);
            tft.drawLine(cx - 4, cy + 4, cx - 6, cy + 8, TFT_SKYBLUE);
            tft.drawLine(cx,     cy + 4, cx - 2, cy + 8, TFT_SKYBLUE);
            tft.drawLine(cx + 4, cy + 4, cx + 2, cy + 8, TFT_SKYBLUE);
            break;
        case Weather::Condition::Snow:
            drawCloudShape(cx, (int16_t)(cy - 3), TFT_LIGHTGREY);
            tft.drawPixel(cx - 4, cy + 6, TFT_WHITE);
            tft.drawPixel(cx,     cy + 7, TFT_WHITE);
            tft.drawPixel(cx + 4, cy + 6, TFT_WHITE);
            break;
        case Weather::Condition::Thunderstorm:
            drawCloudShape(cx, (int16_t)(cy - 3), TFT_LIGHTGREY);
            tft.drawLine(cx,     cy + 3, cx - 3, cy + 7, TFT_YELLOW);
            tft.drawLine(cx - 3, cy + 7, cx + 1, cy + 7, TFT_YELLOW);
            tft.drawLine(cx + 1, cy + 7, cx - 2, cy + 11, TFT_YELLOW);
            break;
        case Weather::Condition::Unknown:
        default:
            break;
    }
}

// Textform von Weather::Condition (bisher nur als Icon gezeichnet, siehe
// drawWeatherIcon() oben) - fuer die Kurzvorhersage im Wetter-Info-Screen
// (showWeatherInfo() unten) gebraucht, wo ein kleines Icon keinen Platz hat.
const char* conditionLabel(Weather::Condition c) {
    switch (c) {
        case Weather::Condition::Clear:        return I18n::t(StringId::WEATHER_CONDITION_CLEAR);
        case Weather::Condition::PartlyCloudy:  return I18n::t(StringId::WEATHER_CONDITION_PARTLY_CLOUDY);
        case Weather::Condition::Cloudy:        return I18n::t(StringId::WEATHER_CONDITION_CLOUDY);
        case Weather::Condition::Rain:          return I18n::t(StringId::WEATHER_CONDITION_RAIN);
        case Weather::Condition::Snow:           return I18n::t(StringId::WEATHER_CONDITION_SNOW);
        case Weather::Condition::Thunderstorm:  return I18n::t(StringId::WEATHER_CONDITION_THUNDERSTORM);
        case Weather::Condition::Unknown:
        default:
            return "";
    }
}

// Kleines Info-Fenster beim Antippen des Wetter-Icons im Header - erklaert,
// dass das angezeigte Wetter immer zum aktuell aktiven Standort (bzw.
// aktivem Standort-Preset, siehe LocationManager::getHomeLocation())
// gehoert, gefolgt vom aktuellen Flugwetterbericht (METAR) und Sonnenauf-/
// -untergang. Nutzt den gemeinsamen, automatisch scrollbaren Info-Screen aus
// menu_screen.cpp (MenuScreen::showInfoScreen(), gleiches Muster wie z.B.
// beim OTA-Erfolgs-Screen) statt einer eigenen, fest positionierten Anzeige -
// die fruehere Annahme, der Text passe immer ohne Scrollen in die Box,
// stimmte nicht mehr, sobald ein laengerer METAR-Bericht (siehe
// Weather::currentMetar()) den Zurueck-Button ueberlappte (Alex'
// Fotomeldung). showInfoScreen() blendet bei Bedarf automatisch Pfeil-
// Buttons zum Scrollen ein, siehe dortiger Kommentar.
// Gleiches 8-Sektoren-Kompass-Prinzip wie compassLabel() in radar_screen.cpp
// (dort lokal in dessen eigener anonymer Namespace, hier fuer die neue
// Wind-Zeile in showWeatherInfo() unten dupliziert - Projekt-Konvention,
// siehe CLAUDE.md "jeder Screen dupliziert seine eigenen kleinen Helfer").
const char* windCompassLabel(int16_t bearingDeg) {
    int sector = ((int)lround((float)bearingDeg + 22.5f) / 45) % 8;
    if (sector < 0) sector += 8;
    switch (sector) {
        case 0: return I18n::t(StringId::COMPASS_N);
        case 1: return I18n::t(StringId::COMPASS_NE);
        case 2: return I18n::t(StringId::COMPASS_E);
        case 3: return I18n::t(StringId::COMPASS_SE);
        case 4: return I18n::t(StringId::COMPASS_S);
        case 5: return I18n::t(StringId::COMPASS_SW);
        case 6: return I18n::t(StringId::COMPASS_W);
        default: return I18n::t(StringId::COMPASS_NW);
    }
}

void showWeatherInfo(TFT_eSPI& tftRef) {
    String body = I18n::t(StringId::WEATHER_INFO_BODY);

    // METAR-Flugwetterbericht (siehe weather.cpp::currentMetar()) als
    // zusaetzlicher Absatz - "\n\n" erzeugt eine echte Leerzeile (siehe
    // menu_screen.cpp::layoutWrapped()), "\n" einen einfachen Zeilenumbruch
    // zwischen ICAO-Kennung und Rohtext.
    Weather::Metar metar = Weather::currentMetar();
    if (metar.available) {
        body += "\n\n";
        // IATA/ICAO-Anzeige-Einstellung (SettingsStore::useIataAirportCodes())
        // beachten, gleiches Muster wie an den anderen drei Stellen im
        // Projekt (radar_screen.cpp::drawNearestAirportCorner()/Detail-Panel,
        // location_presets_screen.cpp) - der eigentliche METAR-Abruf selbst
        // bleibt unveraendert per ICAO (von aviationweather.gov zwingend
        // verlangt), nur die Anzeige-Beschriftung hier wechselt.
        Weather::NearestAirport na = Weather::currentNearestAirport();
        bool useIata = SettingsStore::useIataAirportCodes() && na.iata[0];
        const char* airportCode = useIata ? na.iata : metar.icao;
        body += String(I18n::t(StringId::WEATHER_METAR_PREFIX)) + airportCode + ":\n";
        body += metar.raw;

        // Windzeile (Alex' Wunsch) - aus demselben METAR-Rohtext geparst
        // (Weather::parseMetarWind()), KEINE eigene Netzwerkabfrage. Bewusst
        // NICHT der Open-Meteo-Wind (Weather::currentWindDirectionDeg()/
        // currentWindSpeedKmh(), steuert den Regen-Effekt) - das hier ist
        // der "echte" Flugwetter-Wind vom naechstgelegenen Flughafen.
        // Peilungs-Konvention wie beim Flugzeug-Detailpanel (Gradzahl +
        // Kompass-Kuerzel) - KEIN grafischer Pfeil hier, der eigene
        // TFT-Font deckt nur U+0020-U+015F ab (siehe CLAUDE.md), Unicode-
        // Pfeilglyphen sind darin nicht enthalten.
        Weather::ParsedWind wind = Weather::parseMetarWind(metar.raw);
        if (wind.available) {
            body += "\n\n";
            body += I18n::t(StringId::WEATHER_FORECAST_INFO_WIND_PREFIX);
            if (wind.calm) {
                body += I18n::t(StringId::WEATHER_WIND_CALM);
            } else {
                bool metric = LocationManager::useMetricUnits();
                float speedDisplay = metric ? wind.speedKt * 1.852f : wind.speedKt;
                char windBuf[40];
                if (wind.variableDirection) {
                    snprintf(windBuf, sizeof(windBuf), "%s, %.0f%s", I18n::t(StringId::WEATHER_WIND_VARIABLE),
                             speedDisplay, metric ? "km/h" : "kt");
                } else {
                    snprintf(windBuf, sizeof(windBuf), "%d° %s, %.0f%s", wind.directionDeg,
                             windCompassLabel(wind.directionDeg), speedDisplay, metric ? "km/h" : "kt");
                }
                body += windBuf;
            }
        }
    }

    // Aktuelles Datum + Sonnenauf-/untergang fuer den aktuell aktiven
    // Standort (Alex' Wunsch) - gleiche Berechnung wie isNightDimHours(),
    // siehe dort, die Rechenlogik existierte bereits (bisher nur intern
    // fuer die Nachtdimmung genutzt). Das Datum braucht NUR eine bekannte
    // Uhrzeit (kein GPS-Fix noetig) - ohne synchronisierte NTP-Zeit gibt es
    // schlicht kein bekanntes Datum, dieser ganze Absatz entfaellt dann wie
    // die anderen bedingten Absaetze oben (METAR/Wind). Die Sonnenauf-/
    // untergangs-Zeile selbst zeigt bei fehlendem GPS-Fix (Standort noch
    // 0,0) ODER falls SunTimes::compute() aus einem anderen Grund kein
    // gueltiges Ergebnis liefert (sun.valid == false) einen neutralen
    // Platzhalter (WEATHER_SUN_UNAVAILABLE) statt die Zeile einfach
    // wegzulassen - Alex' ausdruecklicher Wunsch: "keine falschen oder
    // erfundenen Werte", aber auch keine stillschweigend fehlende Zeile.
    {
        time_t now = time(nullptr);
        if (now > 8 * 3600 * 2) { // NTP-Zeit schon synchronisiert (siehe isNightDimHours())
            struct tm tmNow;
            localtime_r(&now, &tmNow);

            body += "\n\n";
            char dateBuf[16];
            snprintf(dateBuf, sizeof(dateBuf), "%02d.%02d.%04d", tmNow.tm_mday, tmNow.tm_mon + 1,
                     tmNow.tm_year + 1900);
            body += String(I18n::t(StringId::WEATHER_DATE_PREFIX)) + dateBuf;
            body += "\n";

            double lat = 0, lon = 0;
            LocationManager::getHomeLocation(lat, lon);
            bool locationKnown = (lat != 0.0 || lon != 0.0);
            SunTimes::Result sun = locationKnown
                ? SunTimes::compute(lat, lon, tmNow.tm_year + 1900, tmNow.tm_mon + 1, tmNow.tm_mday,
                                     LocationManager::utcOffsetSeconds())
                : SunTimes::Result{};
            if (sun.valid) {
                if (sun.alwaysDay) {
                    body += I18n::t(StringId::WEATHER_POLAR_DAY);
                } else if (sun.alwaysNight) {
                    body += I18n::t(StringId::WEATHER_POLAR_NIGHT);
                } else {
                    char sunriseBuf[6];
                    char sunsetBuf[6];
                    int sunriseMin = (int)roundf(sun.sunriseHour * 60.0f) % (24 * 60);
                    int sunsetMin = (int)roundf(sun.sunsetHour * 60.0f) % (24 * 60);
                    snprintf(sunriseBuf, sizeof(sunriseBuf), "%02d:%02d", sunriseMin / 60, sunriseMin % 60);
                    snprintf(sunsetBuf, sizeof(sunsetBuf), "%02d:%02d", sunsetMin / 60, sunsetMin % 60);
                    body += String(I18n::t(StringId::WEATHER_SUNRISE_PREFIX)) + sunriseBuf + "   " +
                            String(I18n::t(StringId::WEATHER_SUNSET_PREFIX)) + sunsetBuf;
                }
            } else {
                body += I18n::t(StringId::WEATHER_SUN_UNAVAILABLE);
            }
        }
    }

    // Kurzvorhersage (siehe Weather::currentForecast()) als letzter Absatz -
    // Temperatur in der gerade eingestellten Einheit (Celsius/Fahrenheit,
    // gleiche Umschaltung wie sonst im Projekt ueber
    // LocationManager::useMetricUnits()), gefolgt vom Wetterlage-Text
    // (conditionLabel() oben).
    Weather::Forecast forecast = Weather::currentForecast();
    if (forecast.available) {
        bool metric = LocationManager::useMetricUnits();
        float displayTemp = metric ? forecast.temperatureC : (forecast.temperatureC * 9.0f / 5.0f + 32.0f);
        char tempBuf[12];
        snprintf(tempBuf, sizeof(tempBuf), "%.0f°%s", displayTemp, metric ? "C" : "F");

        body += "\n\n";
        body += String(I18n::t(StringId::WEATHER_FORECAST_PREFIX)) + tempBuf + ", " + conditionLabel(forecast.condition);
    }

    MenuScreen::showInfoScreen(tftRef, I18n::t(StringId::WEATHER_INFO_TITLE), body, UiTheme::accentColor(tft), I18n::t(StringId::BACK));
}

void drawWifiIcon(int16_t rightX, int16_t rowTop, int16_t rowH, int8_t rssi) {
    uint8_t level;
    if (rssi >= -55) level = 4;
    else if (rssi >= -65) level = 3;
    else if (rssi >= -75) level = 2;
    else if (rssi >= -85) level = 1;
    else level = 0;

    constexpr uint8_t BAR_W = 3;
    constexpr uint8_t BAR_GAP = 2;
    constexpr uint8_t BAR_COUNT = 4;
    int16_t baseline = rowTop + rowH - 1;
    int16_t x = rightX - BAR_COUNT * (BAR_W + BAR_GAP);

    for (uint8_t i = 0; i < BAR_COUNT; i++) {
        int16_t barH = 3 + i * 2;
        uint16_t color = (i < level) ? UiTheme::accentColor(tft) : TFT_DARKGREY;
        tft.fillRect(x, baseline - barH, BAR_W, barH, color);
        x += BAR_W + BAR_GAP;
    }
}

constexpr int16_t SCREENSAVER_LOGO_CY = 100;
constexpr float SCREENSAVER_LOGO_SCALE = 1.0f;

// Layout darunter, von oben nach unten: kleine graue Versionsnummer direkt
// unter dem Logo, dann - mit etwas Abstand - die grosse Uhrzeit, dann das
// Datum, ganz unten die dezente "naechstes Flugzeug"-Distanzanzeige (siehe
// drawScreensaverNearestAircraft()). Alle vier Y-Positionen sind
// Mittelpunkte (MC_DATUM).
constexpr int16_t SCREENSAVER_VERSION_CY = 192;
// "Naechstes Flugzeug"-Zeile sitzt zwischen Versionsnummer und Uhrzeit
// (Alex' Wunsch: ganz unten sieht man sie nicht mehr, wenn das Geraet
// flach auf dem Tisch liegt und der untere Rand vom Gehaeuse verdeckt
// wird). Verfuegbarer Platz: Versionsnummer endet bei ca. y=201 (Size-1-
// Text um CY=192), die Uhrzeit reserviert ab y=218 ihr eigenes,
// groesseres Hintergrund-Rechteck (CY=236, CLOCK_BAND_H=44, siehe
// drawScreensaverClock()-Kommentar dort) - dazwischen bleiben ca. 17px.
constexpr int16_t SCREENSAVER_AIRCRAFT_CY = 209;
constexpr int16_t SCREENSAVER_CLOCK_CY = 236;
constexpr int16_t SCREENSAVER_DATE_CY = 278;

void drawScreensaverLogo() {
    RadarLogo::draw(tft, Config::SCREEN_WIDTH / 2, SCREENSAVER_LOGO_CY, SCREENSAVER_LOGO_SCALE);
}

// Kleine graue Versionsnummer unter dem Logo - dieselbe Config::APP_VERSION,
// die auch auf dem "Nach Update suchen"-Button im System-Menue steht (siehe
// menu_screen.cpp). Aendert sich nie waehrend der Ruhebildschirm aktiv ist,
// deshalb wie das Logo nur EINMAL beim Betreten gezeichnet, nicht jede
// Sekunde neu.
void drawScreensaverVersion() {
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
    tft.setTextSize(1);
    String versionText = String("v") + Config::APP_VERSION;
    tft.drawString(versionText, Config::SCREEN_WIDTH / 2, SCREENSAVER_VERSION_CY);

    if (OtaUpdate::isUpdateAvailable()) {
        // Gleicher kleiner roter Punkt wie am Menu-Button/der "System"-
        // Kachel (siehe drawMenuButton()) - dezent rechts neben der
        // Versionsnummer platziert statt auf ihr, damit der ruhige
        // Ruhebildschirm nicht zu sehr "aufgeweckt" wird. Wird - wie die
        // Versionsnummer selbst - nur EINMAL beim Betreten des
        // Ruhebildschirms gezeichnet (siehe Kommentar oben); ein waehrend
        // des Ruhebildschirms neu gefundenes Update erscheint hier daher
        // erst beim naechsten Betreten des Ruhebildschirms.
        int16_t textHalfWidth = tft.textWidth(versionText) / 2;
        tft.fillCircle((int16_t)(Config::SCREEN_WIDTH / 2 + textHalfWidth + 8), SCREENSAVER_VERSION_CY, 3, TFT_RED);
    }

    tft.setTextSize(1);
    tft.setTextDatum(TL_DATUM);
}

// Datum GEMAESS DER AKTUELLEN SPRACHE formatiert (nicht der
// Einheiten-Einstellung wie die Uhrzeit unten) - Reihenfolge/Trennzeichen
// unterscheiden sich je Sprachraum: DE/TR mit Punkten TT.MM.JJJJ, FR/ES/IT/PT
// mit Schraegstrichen TT/MM/JJJJ (brasilianisches Portugiesisch faellt
// bewusst mit in den "default"-Zweig, gleiches Format), EN im US-Format
// MM/TT/JJJJ (konsistent zur bereits bestehenden Kopplung "Englisch/
// Imperial -> 12h mit AM/PM" weiter unten sowie in updateStatusLine()).
// SettingsStore::language()-Werte wie in i18n.cpp/changelog.cpp: 0=EN,
// 1=DE, 2=FR, 3=TR, 4=ES, 5=IT, 6=PT.
void formatLocalizedDate(const struct tm& tmNow, char* out, size_t outLen) {
    int day = tmNow.tm_mday;
    int month = tmNow.tm_mon + 1;
    int year = tmNow.tm_year + 1900;

    switch (SettingsStore::language()) {
        case 0: // EN
            snprintf(out, outLen, "%02d/%02d/%04d", month, day, year);
            break;
        case 1: // DE
        case 3: // TR
            snprintf(out, outLen, "%02d.%02d.%04d", day, month, year);
            break;
        default: // FR, ES, IT
            snprintf(out, outLen, "%02d/%02d/%04d", day, month, year);
            break;
    }
}

// Grosse, zentrierte Uhrzeit + Datum fuer den Ruhebildschirm (siehe
// screensaverShowing oben) - eigene, deutlich groessere Variante der
// kleinen Kopfzeilen-Uhr aus updateStatusLine(), da diese bewusst kompakt
// gehalten ist. Loescht bei jedem Aufruf nur die eigenen schmalen Streifen
// um Uhrzeit/Datum (nicht den ganzen Bildschirm), damit die
// Sternenanimation und das Logo/die Versionsnummer darueber ungestoert
// stehen bleiben. Zeichnet nichts, solange die Uhrzeit noch nicht per NTP
// synchronisiert ist (gleiche Pruefung wie updateStatusLine()/
// isNightDimHours()).
// Zuletzt tatsaechlich GEZEICHNETE Uhrzeit/Datum-Strings (nicht nur
// berechnete) - drawScreensaverClock() wird zwar jede Sekunde AUFGERUFEN,
// soll den jeweiligen Streifen aber nur dann loeschen+neu zeichnen, wenn
// sich der Text seit dem letzten Mal wirklich geaendert hat (die Uhrzeit nur
// einmal pro Minute, das Datum quasi nur einmal pro Tag). Vorher wurden
// beide Streifen JEDE Sekunde blind schwarz uebermalt und neu gezeichnet,
// was als sichtbares, abwechselndes Flackern auffiel (siehe Alex' Meldung) -
// gleiches Prinzip wie bei den Detail-Panel-Zeilen in radar_screen.cpp
// (updateMarqueeLine(): "if (!forceFull && m.text == newText) return;").
// Auf leeren String zurueckgesetzt, wann immer der Ruhebildschirm neu
// betreten wird (siehe dortiges "lastScreensaverClockMs = 0;"), damit das
// erste Zeichnen nach dem Betreten immer passiert.
String lastScreensaverTimeText;
String lastScreensaverDateText;
// Gleiches Bug-Muster/gleicher Fix wie lastRenderedThemeIndex oben, nur
// fuer den Ruhebildschirm: Uhrzeit/Datum werden hier nur bei tatsaechlicher
// TEXTaenderung neu gezeichnet (Anti-Flacker-Cache, siehe Kommentar oben
// bei lastScreensaverTimeText) - ein reiner Farbschema-Wechsel aendert den
// Text nicht und wurde deshalb vorher nicht erkannt. 0xFF als Startwert
// wie bei lastRenderedThemeIndex.
uint8_t lastScreensaverThemeIndex = 0xFF;

void drawScreensaverClock() {
    time_t now = time(nullptr);
    if (now <= 8 * 3600 * 2) return;

    struct tm tmNow;
    localtime_r(&now, &tmNow);
    char timeBuf[9];
    if (LocationManager::useMetricUnits()) {
        snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d", tmNow.tm_hour, tmNow.tm_min);
    } else {
        int hour12 = tmNow.tm_hour % 12;
        if (hour12 == 0) hour12 = 12;
        snprintf(timeBuf, sizeof(timeBuf), "%d:%02d%s", hour12, tmNow.tm_min,
                 tmNow.tm_hour < 12 ? "AM" : "PM");
    }

    if (lastScreensaverTimeText != timeBuf) {
        lastScreensaverTimeText = timeBuf;

        // WICHTIG: TFT_eSPI zeichnet bei MC_DATUM + Freefont (UiFont11pt) UND
        // unterschiedlicher Text-/Hintergrundfarbe intern selbst ein
        // Hintergrund-Rechteck vor dem Text (siehe TFT_eSPI.cpp drawString()).
        // Dessen Hoehe basiert NICHT auf den tatsaechlich gezeichneten Ziffern,
        // sondern auf dem groessten Ascent/Descent des GESAMTEN Fonts
        // (glyph_ab/glyph_bb, einmalig von setFreeFont() ueber alle Zeichen
        // berechnet) - bei textSize(5) reicht dieses interne Rechteck bis zu
        // 45px unter SCREENSAVER_CLOCK_CY und ueberschrieb damit unsichtbar
        // einen Teil des darunterliegenden Datums, sobald sich die Uhrzeit
        // (nicht das Datum) aenderte. Das war die Ursache des "zusammen-
        // geschobenen" Datums im Ruhebildschirm. textSize(3) haelt dieses
        // interne Rechteck bei SCREENSAVER_CLOCK_CY=236 auf 218..263, also mit
        // 5px Abstand ueber dem Datums-Streifen (Band beginnt bei 268).
        constexpr int16_t CLOCK_BAND_H = 44;
        tft.fillRect(0, (int16_t)(SCREENSAVER_CLOCK_CY - CLOCK_BAND_H / 2), Config::SCREEN_WIDTH, CLOCK_BAND_H, TFT_BLACK);
        tft.setTextDatum(MC_DATUM);
        tft.setTextColor(UiTheme::accentColorDimmed(tft, 0.5f), TFT_BLACK);
        tft.setTextSize(3);
        tft.drawString(timeBuf, Config::SCREEN_WIDTH / 2, SCREENSAVER_CLOCK_CY);
        tft.setTextSize(1);
        tft.setTextDatum(TL_DATUM);
    }

    char dateBuf[12];
    formatLocalizedDate(tmNow, dateBuf, sizeof(dateBuf));
    if (lastScreensaverDateText != dateBuf) {
        lastScreensaverDateText = dateBuf;

        constexpr int16_t DATE_BAND_H = 20;
        tft.fillRect(0, (int16_t)(SCREENSAVER_DATE_CY - DATE_BAND_H / 2), Config::SCREEN_WIDTH, DATE_BAND_H, TFT_BLACK);
        tft.setTextDatum(MC_DATUM);
        tft.setTextColor(UiTheme::accentColorDimmed(tft, 0.5f), TFT_BLACK);
        tft.setTextSize(2);
        tft.drawString(dateBuf, Config::SCREEN_WIDTH / 2, SCREENSAVER_DATE_CY);
        tft.setTextSize(1);
        tft.setTextDatum(TL_DATUM);
    }
}

// Dezente "naechstes Flugzeug"-Distanzanzeige ganz unten auf dem
// Ruhebildschirm - rein aus der AircraftTable abgeleitet, die im
// Hintergrund (NetTask auf Core 0) unabhaengig vom aktuell angezeigten
// Screen weiterlaeuft (siehe render()-Aufrufe in main.cpp::loop(), die nur
// bei !screensaverShowing das RADARBILD neu zeichnen - der zugrunde
// liegende ADS-B-Abruf selbst kennt den Ruhebildschirm gar nicht). Die
// Tabelle ist bereits nach Distanz aufsteigend sortiert (siehe
// aircraft_table.cpp::postFetchUpdate()), Index 0 ist deshalb - falls
// gueltig - automatisch das naechstgelegene Flugzeug, kein eigener
// Vergleich noetig. Bewusst KEIN Flugzeug-Symbol als Font-Zeichen (Font
// deckt nur U+0020-U+015F ab, siehe CLAUDE.md) - stattdessen ein kleines,
// selbst gezeichnetes Kreuz (dieselbe kompakte Form wie in der neuen
// festen Eckzeile auf dem Radarscreen, siehe radar_screen.cpp::
// drawMiniAircraftIcon()/drawNearestAircraftCorner() - hier lokal
// dupliziert statt geteilt, siehe CLAUDE.md "jeder Screen unabhaengig
// lauffaehig"). Ist gerade kein Flugzeug bekannt, bleibt die ganze Zeile
// (Text UND Icon) weg und die Aenderungserkennung unten loescht sie
// einfach (kein "0 Flugzeuge"-Hinweis, ganz im ambienten Charakter des
// Screens). Gleiches "nur bei tatsaechlicher Textaenderung neu
// zeichnen"-Muster wie bei Uhrzeit/Datum oben - kein Flackern.
String lastScreensaverAircraftText;
constexpr int16_t SCREENSAVER_AIRCRAFT_ICON_ARM = 4;

void drawScreensaverNearestAircraft() {
    AircraftTable::lock();
    Aircraft* table = AircraftTable::raw();
    bool haveAircraft = table[0].valid;
    float distKm = table[0].distanceKm;
    AircraftTable::unlock();

    String label, distText, cacheKey;
    if (haveAircraft) {
        label = I18n::t(StringId::NEAREST_AIRCRAFT_PREFIX);
        char buf[24];
        if (LocationManager::useMetricUnits()) {
            snprintf(buf, sizeof(buf), "%.1fkm", distKm);
        } else {
            snprintf(buf, sizeof(buf), "%.1fnm", Units::kmToNm(distKm));
        }
        distText = buf;
        cacheKey = label + distText;
    }

    if (lastScreensaverAircraftText == cacheKey) return;
    lastScreensaverAircraftText = cacheKey;

    constexpr int16_t AIRCRAFT_BAND_H = 14; // knapper Platz zwischen Versionsnummer und Uhrzeit, siehe CY-Kommentar
    tft.fillRect(0, (int16_t)(SCREENSAVER_AIRCRAFT_CY - AIRCRAFT_BAND_H / 2), Config::SCREEN_WIDTH, AIRCRAFT_BAND_H, TFT_BLACK);
    if (cacheKey.length() == 0) return;

    tft.setTextSize(1);
    uint16_t color = UiTheme::accentColorDimmed(tft, 0.5f);
    tft.setTextColor(color, TFT_BLACK);

    // Label, Icon und Distanz als EINE zentrierte Gruppe - Breiten zur
    // Laufzeit gemessen (tft.textWidth()), damit das in allen 8 Sprachen
    // unterschiedlich lange Praefix die Gruppe korrekt zentriert haelt,
    // statt fest verdrahteter Versatzwerte.
    constexpr int16_t GAP = 6;
    int16_t labelW = tft.textWidth(label);
    int16_t distW = tft.textWidth(distText);
    int16_t iconW = SCREENSAVER_AIRCRAFT_ICON_ARM * 2;
    int16_t totalW = (int16_t)(labelW + GAP + iconW + GAP + distW);
    int16_t leftX = (int16_t)((Config::SCREEN_WIDTH - totalW) / 2);

    tft.setTextDatum(ML_DATUM);
    tft.drawString(label, leftX, SCREENSAVER_AIRCRAFT_CY);

    // Asymmetrische Nase/Heck-Silhouette statt eines symmetrischen Kreuzes
    // (sah wie ein reines Plus-Zeichen aus, nicht wie ein Flugzeug, siehe
    // Alex' Meldung) - gleiche Form wie radar_screen.cpp::
    // drawMiniAircraftIcon(), hier lokal dupliziert (siehe CLAUDE.md "jeder
    // Screen unabhaengig lauffaehig").
    int16_t iconCx = (int16_t)(leftX + labelW + GAP + SCREENSAVER_AIRCRAFT_ICON_ARM);
    tft.drawLine(iconCx, (int16_t)(SCREENSAVER_AIRCRAFT_CY + 3), iconCx, (int16_t)(SCREENSAVER_AIRCRAFT_CY - 5), color);
    tft.drawLine((int16_t)(iconCx - SCREENSAVER_AIRCRAFT_ICON_ARM), SCREENSAVER_AIRCRAFT_CY,
                 (int16_t)(iconCx + SCREENSAVER_AIRCRAFT_ICON_ARM), SCREENSAVER_AIRCRAFT_CY, color);

    tft.drawString(distText, (int16_t)(leftX + labelW + GAP + iconW + GAP), SCREENSAVER_AIRCRAFT_CY);
    tft.setTextDatum(TL_DATUM);
}

// Antippbare Flaeche fuer den "Was war das gerade?"-Rueckblick (Alex'
// Auftrag) - deckt dieselbe Zeile wie drawScreensaverNearestAircraft() ab
// (volle Bildschirmbreite, damit sie ohne Zielgenauigkeit zu treffen ist),
// aber NUR aktiv, waehrend der Ruhebildschirm selbst gezeigt wird (siehe
// loop()-Tap-Abfrage) - beim normalen Radarbild ist dort ohnehin keine
// solche Zeile sichtbar.
Rect screensaverRecallRect = {0, (int16_t)(SCREENSAVER_AIRCRAFT_CY - 10), Config::SCREEN_WIDTH, 20};

// Zeigt den eingefrorenen "zuletzt naechstgelegenes Flugzeug"-Schnappschuss
// fuer ein paar Sekunden an derselben Stelle wie die live weiterlaufende
// Anzeige (gleiche Zeile, kein zusaetzlicher Platzbedarf auf dem ohnehin
// schon knappen Ruhebildschirm). Reines Text-Overlay, KEINE Radar-
// Neuzeichnung (Alex' ausdrueckliche Vorgabe "ressourcenschonend").
void showNearestRecall() {
    constexpr int16_t AIRCRAFT_BAND_H = 14;
    tft.fillRect(0, (int16_t)(SCREENSAVER_AIRCRAFT_CY - AIRCRAFT_BAND_H / 2), Config::SCREEN_WIDTH, AIRCRAFT_BAND_H, TFT_BLACK);

    String text;
    if (lastKnownNearestValid) {
        char buf[48];
        char distBuf[16];
        if (LocationManager::useMetricUnits()) {
            snprintf(distBuf, sizeof(distBuf), "%.1fkm", lastKnownNearestDistanceKm);
        } else {
            snprintf(distBuf, sizeof(distBuf), "%.1fnm", Units::kmToNm(lastKnownNearestDistanceKm));
        }
        snprintf(buf, sizeof(buf), "%s%s %s (%s)", I18n::t(StringId::SCREENSAVER_RECALL_PREFIX),
                 lastKnownNearestCallsign, lastKnownNearestType, distBuf);
        text = buf;
    } else {
        // Wiederverwendet die bestehende SESSION_STATS_NO_DATA (Alex'
        // Auftrag: "noch keine Daten"-Hinweis) statt eines eigenen,
        // praktisch gleichbedeutenden Strings.
        text = I18n::t(StringId::SESSION_STATS_NO_DATA);
    }

    tft.setTextSize(1);
    uint16_t color = UiTheme::accentColorDimmed(tft, 0.5f);
    tft.setTextColor(color, TFT_BLACK);
    tft.setTextDatum(MC_DATUM);
    tft.drawString(text, Config::SCREEN_WIDTH / 2, SCREENSAVER_AIRCRAFT_CY);
    tft.setTextDatum(TL_DATUM);

    // Faellt nach ein paar Sekunden automatisch auf die normale, live
    // weiterlaufende Anzeige zurueck (siehe loop(), 1s-Tick-Block) - "\x01"
    // ist ein Steuerzeichen, das garantiert in KEINEM echten cacheKey von
    // drawScreensaverNearestAircraft() vorkommt (auch nicht im Leerstring-
    // Fall "kein Flugzeug") - erzwingt dort zuverlaessig ein Neuzeichnen,
    // egal ob der live Wert gerade leer oder nichtleer ist.
    lastScreensaverAircraftText = "\x01";
    nearestRecallShownUntilMs = millis() + 4000;
}

// Regen-Effekt fuer den Ruhebildschirm (SettingsStore::rainEffectEnabled(),
// Menue > System > Radar-Darstellung) - aktiv unter derselben Bedingung wie
// beim Radarscreen (Schalter an UND Weather::current() zeigt Regen/Gewitter).
// Tropfenzahl/Fallgeschwindigkeit sind an Weather::RainIntensity gekoppelt,
// siehe ausfuehrlicher Kommentar bei rainParamsForIntensity() in
// radar_screen.cpp - dieselben drei Stufen-Werte hier dupliziert (CLAUDE.md-
// Konvention "jeder Screen unabhaengig lauffaehig"), bitte bei Aenderungen
// synchron halten. Gleicher visueller Stil wie radar_screen.cpp (Farbe/
// Deckkraft/Tropfenlaenge).
//
// BEWUSST OHNE Windrichtung (Alex' ausdruecklicher Wunsch, nach einem
// fehlgeschlagenen Versuch mit geclampter Windneigung, der zu kaputt
// wirkendem Regen fuehrte - siehe Git-Historie): Tropfen fallen hier rein
// senkrecht ueber die GESAMTE Bildschirmbreite, komplett unabhaengig von
// Weather::currentWindDirectionDeg(). Anders als Radarscreen/WebUI (volle
// Windrichtung, dort unproblematisch, weil der Regen quer durch einen KREIS
// faellt) macht das den Ruhebildschirm-Regen bewusst zum einfachsten der
// drei - kein Bewegungsvektor, keine Winkelberechnung, nur eine simple
// Y-Position pro Tropfen.
//
// OBERSTE Ebene, direkt vor Logo/Uhrzeit/Datum: Regen wird im Aufrufer ganz
// bewusst als LETZTES gezeichnet (nach Logo/Uhrzeit/Datum UND den Sternen) -
// er soll sichtbar ueber allem anderen herfallen, wie echter Regen vor einem
// Hintergrund, statt sich davor zu verstecken (Alex' Wunsch). Da ein
// darueberfallender Tropfen beim Loeschen seiner eigenen Vorgaengerposition
// zwangslaeufig auch darunterliegende Logo-/Text-Pixel mit schwarz
// uebermalt, heilt der Aufrufer das Logo/die Versionsnummer zusaetzlich
// einmal pro Sekunde per Neuzeichnen (siehe dortiger Kommentar) - die
// Uhrzeit/das Datum bleiben bewusst bei ihrer bestehenden, flacker-freien
// "nur bei Textaenderung neu zeichnen"-Logik, ein kurzzeitig ueberschriebenes
// Pixel dort heilt spaetestens bei der naechsten echten Textaenderung.
namespace ScreensaverRain {
    struct Drop {
        float x = 0, y = 0; // x bleibt ueber die gesamte Lebensdauer konstant (rein vertikaler Fall)
        bool active = false;
        bool hasPrev = false;
        int16_t prevY1 = 0, prevY2 = 0;
    };
    constexpr uint8_t MAX_DROPS = 19; // Array-Kapazitaet = groesste Stufe ("stark")
    constexpr int16_t DROP_LENGTH = 7; // gleiche Tropfenlaenge wie radar_screen.cpp
    // "Glanzstrich" (Alex' Wunsch): zweite, 1px versetzte Linie in
    // gedaempfter Helligkeit direkt neben der Hauptlinie, statt nur eines
    // einzelnen Strichs - macht den Tropfen optisch etwas plastischer.
    // d.x bleibt ueber die gesamte Lebensdauer eines Tropfens konstant
    // (siehe Drop-Kommentar oben), daher braucht die zweite Linie kein
    // eigenes gespeichertes Feld - ihre X-Position (d.x+1) ist beim
    // Loeschen genauso deterministisch wie beim Zeichnen.
    constexpr int16_t DROP_SECONDARY_OFFSET_X = 1;
    constexpr float DROP_SECONDARY_BRIGHTNESS = 0.4f;
    Drop drops[MAX_DROPS];
    uint32_t lastTickMs = 0;
    constexpr uint32_t TICK_INTERVAL_MS = 60; // gleicher Takt wie MenuStars

    // BUGFIX (Alex' Meldung: Regen-Tropfen ueberdeckten teilweise Uhrzeit/
    // Datum): Regen wird laut Kommentar oben ABSICHTLICH als "oberste
    // Ebene" NACH Uhrzeit/Datum gezeichnet - beim Loeschen der eigenen
    // Vorgaengerposition (siehe d.hasPrev-Block in update()) wurden darunter
    // liegende Uhrzeit-/Datums-Pixel dadurch mit schwarz uebermalt, ohne
    // dass sie (anders als das Logo, siehe drawScreensaverLogo()-Heal-
    // Redraw im Aufrufer) je repariert wurden. Gleiches Prinzip wie der
    // bereits vorhandene, analoge Fix bei ScreensaverSnow weiter unten
    // (dortiges overClockOrDate()) - hier bewusst dupliziert statt geteilt,
    // siehe CLAUDE.md-Konvention "jeder Screen/Effekt unabhaengig
    // lauffaehig". Dieselben Grenzwerte wie dort (deckt sowohl den manuell
    // geleerten Streifen als auch TFT_eSPI's eigenes, groesseres
    // Hintergrund-Rechteck ab).
    constexpr int16_t CLOCK_DATE_EXCLUDE_TOP = 210;
    constexpr int16_t CLOCK_DATE_EXCLUDE_BOTTOM = 292;
    bool overlapsClockOrDate(int16_t yTop, int16_t yBottom) {
        return yBottom >= CLOCK_DATE_EXCLUDE_TOP && yTop <= CLOCK_DATE_EXCLUDE_BOTTOM;
    }

    struct RainParams {
        uint8_t count;
        float speedPxPerSec;
    };
    // Werte gegenueber radar_screen.cpp's Regen-Pendant (dortige eigene
    // Kopie, NICHT betroffen) verstaerkt (Alex' Wunsch) - sowohl
    // Tropfenanzahl als auch Fallgeschwindigkeit in allen 3 Stufen. Erst um
    // 25% erhoeht, danach nochmal um 20% obendrauf (also insgesamt +50%
    // gegenueber dem urspruenglichen Wert: Light 4->6, Moderate 8->12,
    // Heavy 13->19, Geschwindigkeit analog).
    RainParams rainParamsForIntensity(Weather::RainIntensity intensity) {
        switch (intensity) {
            case Weather::RainIntensity::Light:    return {6, 67.5f};
            case Weather::RainIntensity::Heavy:    return {19, 150.0f};
            case Weather::RainIntensity::Moderate:
            default:                                return {12, 105.0f};
        }
    }

    // Gleicher Skalierungs-Helper wie radar_screen.cpp
    // (scaleColorBrightness()) - hier dupliziert statt geteilt, siehe
    // CLAUDE.md-Konvention. Ergibt bei TFT_SKYBLUE/0.45f exakt dieselbe
    // Tropfenfarbe wie beim Radarscreen-Regen.
    uint16_t scaleColorBrightness(uint16_t color565, float fraction) {
        if (fraction < 0.0f) fraction = 0.0f;
        if (fraction > 1.0f) fraction = 1.0f;
        uint16_t r5 = (color565 >> 11) & 0x1F;
        uint16_t g6 = (color565 >> 5) & 0x3F;
        uint16_t b5 = color565 & 0x1F;
        r5 = (uint16_t)(r5 * fraction + 0.5f);
        g6 = (uint16_t)(g6 * fraction + 0.5f);
        b5 = (uint16_t)(b5 * fraction + 0.5f);
        return (uint16_t)((r5 << 11) | (g6 << 5) | b5);
    }

    // Zufaellige X-Position ueber die GESAMTE Bildschirmbreite (Alex'
    // Wunsch: "verteilt wie bei einem normalen Regeneffekt").
    void spawn(Drop& d) {
        d.x = (float)random(0, Config::SCREEN_WIDTH);
        d.y = -(float)random(0, Config::SCREEN_HEIGHT / 2);
        d.active = true;
        d.hasPrev = false;
    }

    // Wird beim Betreten des Ruhebildschirms aufgerufen (zusammen mit
    // MenuStars::reset()) - verhindert, dass beim naechsten Tick ein
    // "Vorgaenger"-Segment auf dem frisch geloeschten (fillScreen)
    // Bildschirm geloescht wird, das dort gar nicht mehr existiert.
    void reset() {
        for (uint8_t i = 0; i < MAX_DROPS; i++) {
            drops[i] = Drop{};
        }
        lastTickMs = 0;
    }

    void update(TFT_eSPI& tft) {
        uint32_t now = millis();
        if (lastTickMs == 0) {
            // Erster Aufruf nach reset() - keinen riesigen deltaMs-Sprung
            // seit Systemstart verwenden, sonst wuerden alle Tropfen beim
            // ersten sichtbaren Tick quer durch den Bildschirm springen.
            lastTickMs = now;
            return;
        }
        if (now - lastTickMs < TICK_INTERVAL_MS) return;
        uint32_t deltaMs = now - lastTickMs;
        lastTickMs = now;

        Weather::Condition cond = Weather::current();
        bool rainy = SettingsStore::rainEffectEnabled() &&
                     (cond == Weather::Condition::Rain || cond == Weather::Condition::Thunderstorm);

        // Gleiche Farbe/Deckkraft wie radar_screen.cpp - Regen folgt bewusst
        // NICHT der Radar-/UI-Akzentfarbe, siehe dortiger Kommentar.
        uint16_t dropColor = scaleColorBrightness(TFT_SKYBLUE, 0.45f);

        RainParams params = rainParamsForIntensity(Weather::currentRainIntensity());
        float step = params.speedPxPerSec * (deltaMs / 1000.0f);

        for (uint8_t i = 0; i < MAX_DROPS; i++) {
            Drop& d = drops[i];

            // Alten sichtbaren Abschnitt IMMER ZUERST loeschen, BEVOR
            // irgendeine Deaktivierungs-/Neustart-Logik hasPrev anfasst -
            // siehe ausfuehrlicher Bugfix-Kommentar in einer frueheren
            // Version dieser Funktion (Git-Historie): sonst bleibt ein
            // "eingefrorenes" Geist-Segment auf dem Bildschirm stehen.
            if (d.hasPrev) {
                int16_t eraseX = (int16_t)d.x;
                int16_t eraseH = (int16_t)(d.prevY1 - d.prevY2 + 1);
                tft.drawFastVLine(eraseX, d.prevY2, eraseH, TFT_BLACK);
                // Zweite Linie (Glanzstrich-Versatz) genauso loeschen wie
                // gezeichnet - sonst bliebe ihr Rest sichtbar stehen.
                int16_t eraseX2 = (int16_t)(eraseX + DROP_SECONDARY_OFFSET_X);
                if (eraseX2 < Config::SCREEN_WIDTH) {
                    tft.drawFastVLine(eraseX2, d.prevY2, eraseH, TFT_BLACK);
                }
                d.hasPrev = false;
            }

            // Nur die ersten "params.count" Slots sind bei der aktuellen
            // Intensitaetsstufe aktiv, siehe radar_screen.cpp-Pendant.
            if (!rainy || i >= params.count) {
                d.active = false;
                continue;
            }
            if (!d.active) spawn(d);

            d.y += step;
            if (d.y - DROP_LENGTH > Config::SCREEN_HEIGHT) {
                // Unten verlassen - sofort oben an neuer zufaelliger
                // X-Position neu starten (kontinuierlicher Regen).
                spawn(d);
                continue;
            }

            int16_t y1 = (int16_t)d.y;               // fuehrendes (unteres) Ende
            int16_t y2 = (int16_t)(d.y - DROP_LENGTH); // hinteres (oberes) Ende
            int16_t x = (int16_t)d.x;

            bool visible = y1 >= 0 && y2 <= Config::SCREEN_HEIGHT - 1 &&
                           !overlapsClockOrDate(y2, y1);
            if (visible) {
                int16_t clipY1 = constrain(y1, (int16_t)0, (int16_t)(Config::SCREEN_HEIGHT - 1));
                int16_t clipY2 = constrain(y2, (int16_t)0, (int16_t)(Config::SCREEN_HEIGHT - 1));
                int16_t segH = (int16_t)(clipY1 - clipY2 + 1);
                tft.drawFastVLine(x, clipY2, segH, dropColor);
                // Glanzstrich: zweite, 1px versetzte Linie in ca. 40%
                // Helligkeit der Hauptlinie - gleiche Laenge, direkt daneben.
                int16_t x2 = (int16_t)(x + DROP_SECONDARY_OFFSET_X);
                if (x2 < Config::SCREEN_WIDTH) {
                    tft.drawFastVLine(x2, clipY2, segH, scaleColorBrightness(dropColor, DROP_SECONDARY_BRIGHTNESS));
                }
                d.prevY1 = clipY1;
                d.prevY2 = clipY2;
                d.hasPrev = true;
            }
        }
    }
}

// Schnee-Effekt fuer den Ruhebildschirm (Alex' Wunsch) - NUR hier, bewusst
// NICHT auf dem Radarscreen (anders als der Regen-Effekt, der auf
// Radarscreen/Ruhebildschirm/WebUI laeuft). Anders als ScreensaverRain oben
// gibt es dafuer auch KEINEN eigenen Ein/Aus-Schalter - der Effekt ist
// unbedingt aktiv, sobald Weather::current() gerade Schneefall zeigt
// (Condition::Snow, siehe conditionFromWmoCode() in weather.cpp), unabhaengig
// vom bestehenden Regen-Schalter (SettingsStore::rainEffectEnabled(), der
// semantisch nur fuer Regen gedacht ist).
//
// Visuell bewusst klar vom Regen unterschieden (Alex' ausdrueckliche
// Vorgabe): kleine weisse PUNKTE statt Linien, deutlich langsamer fallend
// (15/25/35 statt 45/70/100 px/s), UND mit einer sinusfoermigen seitlichen
// Wackel-Bewegung um die eigentliche Fallachse (kein Wind noetig - rein
// optisches Trudeln, im Gegensatz zur geraden Linie beim Regen). Gleiches
// "oberste Ebene"/Erase-zuerst-Redraw-Muster wie ScreensaverRain (siehe
// dortiger Bugfix-Kommentar) und gleiche Intensitaets-Kopplung (Weather::
// currentSnowIntensity(), dieselbe RainIntensity-Stufung wie beim Regen).
namespace ScreensaverSnow {
    struct Flake {
        float baseX = 0, y = 0; // baseX = Mittelpunkt der Wackel-Bewegung, aendert sich nur bei spawn()
        float phase = 0;        // Winkel (rad) fuer die seitliche sinusfoermige Drift
        bool active = false;
        bool hasPrev = false;
        int16_t prevX = 0, prevY = 0;
    };
    constexpr uint8_t MAX_FLAKES = 20; // Array-Kapazitaet = groesste Stufe ("stark")

    // "Dendrit"-Form (Option 3 aus Alex' Eiskristall-Uebersicht) statt
    // eines einfachen Punkts: sechsstrahliger Stern aus 3 geraden
    // Hauptlinien durch die Mitte (0°/60°/120°, ergibt 6 Spitzen bei
    // 0°/60°/120°/180°/240°/300°) mit je einem kurzen, schraeg
    // abzweigenden Aestchen an jeder der 6 Spitzen - 3 lange + 6 kurze
    // Linien pro Flocke. FLAKE_ARM_LEN = Abstand Mitte->Spitze,
    // FLAKE_BRANCH_LEN = Laenge des Aestchens ab der Spitze,
    // FLAKE_BRANCH_ANGLE_OFFSET = Winkel des Aestchens relativ zur
    // Hauptlinien-Richtung (30° nach aussen abgewinkelt statt genau
    // radial, damit es wie ein echtes Verzweigungs-Aestchen aussieht statt
    // die Hauptlinie nur zu verlaengern). Gesamtdurchmesser inkl. Aestchen
    // liegt damit bei ca. 8-9px (Alex' Vorgabe: grob 6-8px).
    constexpr float FLAKE_ARM_LEN = 3.0f;
    constexpr float FLAKE_BRANCH_LEN = 2.0f;
    constexpr float FLAKE_BRANCH_ANGLE_OFFSET = 0.5236f; // 30 Grad in Radiant
    // Radius fuer Sichtbarkeits-Check UND zum vollstaendigen Loeschen der
    // vorherigen Position (siehe update() unten) - deckt den kompletten,
    // jetzt groesseren Umriss inkl. Aestchen ab (rechnerischer maximaler
    // Abstand Mitte->Aestchen-Spitze liegt bei ca. 4,8px, hier grosszuegig
    // aufgerundet), damit keine Geister-Pixel der Aestchen stehen bleiben.
    constexpr int16_t FLAKE_CLEAR_RADIUS = 5;
    Flake flakes[MAX_FLAKES];
    uint32_t lastTickMs = 0;
    constexpr uint32_t TICK_INTERVAL_MS = 60; // gleicher Takt wie ScreensaverRain/MenuStars

    struct SnowParams {
        uint8_t count;
        float speedPxPerSec;
    };
    // Deutlich langsamer als Regen (dort 45/70/100 px/s je Stufe) - Schnee
    // soll erkennbar geruhsamer fallen als Regen. Flocken-ANZAHL (Alex'
    // Wunsch) um 50% erhoeht (4/8/13 -> 6/12/20), Fallgeschwindigkeit
    // dabei bewusst unveraendert gelassen.
    SnowParams snowParamsForIntensity(Weather::RainIntensity intensity) {
        switch (intensity) {
            case Weather::RainIntensity::Light:    return {6, 15.0f};
            case Weather::RainIntensity::Heavy:    return {20, 35.0f};
            case Weather::RainIntensity::Moderate:
            default:                                return {12, 25.0f};
        }
    }

    constexpr float DRIFT_AMPLITUDE_PX = 10.0f; // seitlicher Wackel-Ausschlag
    constexpr float DRIFT_ANGULAR_SPEED = 2.5f; // rad/s - Wackel-Frequenz (ca. 2,5s pro Hin-und-Her)

    // BUGFIX (Alex' Meldung per Foto): Schneeflocken faellten teilweise
    // Pixel der Uhrzeit-Anzeige weg. Ursache: das Logo wird zwar per
    // 1s-Heal-Redraw laufend "repariert" (siehe drawScreensaverLogo()-
    // Aufruf im Aufrufer unten), Uhrzeit/Datum aber bewusst NICHT - die
    // zeichnen sich nur bei tatsaechlicher Textaenderung neu (siehe
    // drawScreensaverClock(), extra so gebaut, um genau das dort
    // ausfuehrlich dokumentierte Flacker-Problem zu vermeiden). Ohne
    // eigenen Heal-Mechanismus blieb ein von einer Flocke ueberschriebenes
    // Uhrzeit-Pixel deshalb bis zu 60s (naechste Minutenaenderung) sichtbar
    // kaputt. Da ein periodischer Zwangs-Redraw der Uhrzeit das Flacker-
    // Problem wieder zurueckbraechte, wird stattdessen der Uhrzeit-/Datums-
    // Bereich beim Zeichnen/Loeschen der Flocken einfach ausgespart (wie
    // urspruenglich beim Regen, bevor der auf "oberste Ebene" umgestellt
    // wurde) - eine Flocke, die diesen Bereich durchquert, wird fuer die
    // betroffenen Frames einfach nicht gezeichnet (faellt optisch
    // "dahinter" durch) und taucht danach wieder normal auf. Der Bereich
    // deckt GROSSZUEGIG sowohl den manuell geleerten CLOCK_BAND_H/
    // DATE_BAND_H-Streifen als auch TFT_eSPI's eigenes, groesseres
    // Hintergrund-Rechteck ab (siehe Kommentar bei drawScreensaverClock():
    // bei textSize(3) reicht es bis 218..263 statt nur 214..258). Das
    // Logo selbst bleibt bewusst NICHT ausgespart (heilt ja ohnehin jede
    // Sekunde von selbst, siehe oben) - Schnee darf weiterhin sichtbar
    // ueber das Logo fallen.
    constexpr int16_t CLOCK_DATE_EXCLUDE_TOP = 210;
    constexpr int16_t CLOCK_DATE_EXCLUDE_BOTTOM = 292;
    // Bereichs-Check statt nur des Mittelpunkts (frueher: bool
    // overClockOrDate(int16_t y)) - noetig, seit die Flocke durch die
    // Dendrit-Form einen echten Radius (FLAKE_CLEAR_RADIUS) hat, nicht mehr
    // nur einen 2px-Punkt. Gleiches Prinzip wie ScreensaverRain::
    // overlapsClockOrDate() oben.
    bool overlapsClockOrDate(int16_t yTop, int16_t yBottom) {
        return yBottom >= CLOCK_DATE_EXCLUDE_TOP && yTop <= CLOCK_DATE_EXCLUDE_BOTTOM;
    }

    // Zeichnet die Dendrit-Flocke: 3 Hauptlinien durch (cx,cy) bei 0°/60°/
    // 120° plus je ein Aestchen an jeder der 6 Spitzen (siehe Konstanten-
    // Kommentar oben). Dieselbe Funktion dient sowohl zum Zeichnen (color=
    // TFT_WHITE) als auch koennte sie theoretisch zum Loeschen genutzt
    // werden - update() unten loescht die alte Position aber bewusst
    // einfacher per fillRect() (siehe dortiger Kommentar), daher wird
    // dieser Pfad hier nur fuers Zeichnen gebraucht.
    void drawFlake(TFT_eSPI& tft, int16_t cx, int16_t cy, uint16_t color) {
        for (int i = 0; i < 3; i++) {
            float angle = i * (PI / 3.0f); // 0°, 60°, 120°
            float dx = cosf(angle) * FLAKE_ARM_LEN;
            float dy = sinf(angle) * FLAKE_ARM_LEN;
            int16_t x1 = (int16_t)lroundf(cx + dx);
            int16_t y1 = (int16_t)lroundf(cy + dy);
            int16_t x2 = (int16_t)lroundf(cx - dx);
            int16_t y2 = (int16_t)lroundf(cy - dy);
            tft.drawLine(x1, y1, x2, y2, color);

            // Aestchen an beiden Spitzen dieser Hauptlinie, je um
            // FLAKE_BRANCH_ANGLE_OFFSET nach aussen abgewinkelt.
            float branchDx1 = cosf(angle + FLAKE_BRANCH_ANGLE_OFFSET) * FLAKE_BRANCH_LEN;
            float branchDy1 = sinf(angle + FLAKE_BRANCH_ANGLE_OFFSET) * FLAKE_BRANCH_LEN;
            tft.drawLine(x1, y1, (int16_t)lroundf(x1 + branchDx1), (int16_t)lroundf(y1 + branchDy1), color);

            float oppositeAngle = angle + PI;
            float branchDx2 = cosf(oppositeAngle + FLAKE_BRANCH_ANGLE_OFFSET) * FLAKE_BRANCH_LEN;
            float branchDy2 = sinf(oppositeAngle + FLAKE_BRANCH_ANGLE_OFFSET) * FLAKE_BRANCH_LEN;
            tft.drawLine(x2, y2, (int16_t)lroundf(x2 + branchDx2), (int16_t)lroundf(y2 + branchDy2), color);
        }
    }

    // Zufaellige X-Position ueber die GESAMTE Bildschirmbreite, gleiches
    // Prinzip wie ScreensaverRain::spawn() - die Wackel-Bewegung erfolgt UM
    // diese Basis-Position herum, nicht als Ersatz dafuer.
    void spawn(Flake& f) {
        f.baseX = (float)random(0, Config::SCREEN_WIDTH);
        f.y = -(float)random(0, Config::SCREEN_HEIGHT / 2);
        f.phase = (float)random(0, 628) / 100.0f; // zufaellig gestreuter Start-Winkel (0..2*PI)
        f.active = true;
        f.hasPrev = false;
    }

    // Wird beim Betreten des Ruhebildschirms aufgerufen (zusammen mit
    // MenuStars::reset()/ScreensaverRain::reset()) - gleicher Grund wie dort.
    void reset() {
        for (uint8_t i = 0; i < MAX_FLAKES; i++) {
            flakes[i] = Flake{};
        }
        lastTickMs = 0;
    }

    void update(TFT_eSPI& tft) {
        uint32_t now = millis();
        if (lastTickMs == 0) {
            lastTickMs = now;
            return;
        }
        if (now - lastTickMs < TICK_INTERVAL_MS) return;
        uint32_t deltaMs = now - lastTickMs;
        lastTickMs = now;

        // Haengt jetzt am selben Schalter wie der Regen-Effekt
        // (SettingsStore::rainEffectEnabled(), inzwischen als "Wetter
        // anzeigen" beschriftet, siehe radar_theme_screen.cpp) - urspruenglich
        // lief Schnee ohne eigenen Schalter immer automatisch, auf Alex'
        // Wunsch aber jetzt gemeinsam mit Regen ueber diesen einen Schalter
        // steuerbar.
        bool snowy = SettingsStore::rainEffectEnabled() &&
                     Weather::current() == Weather::Condition::Snow;

        SnowParams params = snowParamsForIntensity(Weather::currentSnowIntensity());
        float dtSec = deltaMs / 1000.0f;
        float fallStep = params.speedPxPerSec * dtSec;

        for (uint8_t i = 0; i < MAX_FLAKES; i++) {
            Flake& f = flakes[i];

            // Alten sichtbaren Bereich IMMER ZUERST loeschen, BEVOR
            // irgendeine Deaktivierungs-/Neustart-Logik hasPrev anfasst -
            // gleicher Bugfix wie in ScreensaverRain oben (siehe dortiger
            // Kommentar). Loeschen per fillRect() statt fillCircle() -
            // deckt das komplette FLAKE_CLEAR_RADIUS-Quadrat um die alte
            // Position ab und damit sicher auch die Aestchen-Spitzen der
            // Dendrit-Form, statt nur einen einzelnen Punkt.
            if (f.hasPrev) {
                tft.fillRect((int16_t)(f.prevX - FLAKE_CLEAR_RADIUS), (int16_t)(f.prevY - FLAKE_CLEAR_RADIUS),
                             (int16_t)(FLAKE_CLEAR_RADIUS * 2 + 1), (int16_t)(FLAKE_CLEAR_RADIUS * 2 + 1), TFT_BLACK);
                f.hasPrev = false;
            }

            if (!snowy || i >= params.count) {
                f.active = false;
                continue;
            }
            if (!f.active) spawn(f);

            f.y += fallStep;
            f.phase += DRIFT_ANGULAR_SPEED * dtSec;
            if (f.y - FLAKE_CLEAR_RADIUS > Config::SCREEN_HEIGHT) {
                spawn(f);
                continue;
            }

            float xf = f.baseX + DRIFT_AMPLITUDE_PX * sinf(f.phase);
            int16_t x = (int16_t)xf;
            int16_t y = (int16_t)f.y;

            bool visible = x >= FLAKE_CLEAR_RADIUS && x < Config::SCREEN_WIDTH - FLAKE_CLEAR_RADIUS &&
                           y >= FLAKE_CLEAR_RADIUS && y < Config::SCREEN_HEIGHT - FLAKE_CLEAR_RADIUS &&
                           !overlapsClockOrDate((int16_t)(y - FLAKE_CLEAR_RADIUS), (int16_t)(y + FLAKE_CLEAR_RADIUS));
            if (visible) {
                drawFlake(tft, x, y, TFT_WHITE);
                f.prevX = x;
                f.prevY = y;
                f.hasPrev = true;
            }
        }
    }
}

void updateWifiIcon() {
    int16_t iconX = Config::SCREEN_WIDTH - WIFI_ICON_W - 2;
    int16_t iconY = 2;
    tft.fillRect(iconX, iconY, WIFI_ICON_W, WIFI_ICON_H, TFT_BLACK);
    if (WiFi.status() == WL_CONNECTED) {
        drawWifiIcon(Config::SCREEN_WIDTH - 4, iconY, WIFI_ICON_H, WiFi.RSSI());
    }
}

// Vollbild-QR-Code, der auf das GitHub-Repository des Projekts verlinkt.
// FRUEHER erreichbar durch Antippen des Projekt-Titels ("Eiswolfs FR")
// oben links im Header - der Titel wurde entfernt (Kopfzeile jetzt
// gleichmaessig auf Wetter/Mode/Menu/WLAN aufgeteilt, siehe Kommentar bei
// weatherIconRect oben), damit ist diese Funktion aktuell OHNE
// Tipp-Zugang von der UI aus erreichbar - aktuell verwaist, bis ein neuer
// Einstiegspunkt definiert wird. Gleiches Zeichen-/Ablaufmuster wie
// radar_screen.cpp::runFlightQrScreen() (dort
// fuer den Live-Tracking-Link eines konkreten Fluges), hier aber ohne
// dynamischen Inhalt - Titel und Ziel-URL sind fest. Folgt wie mittlerweile
// JEDER Screen im Projekt dem gewaehlten Radar-Farbschema (siehe
// ui_theme.h) - frueher war das nur dem persistenten Menu-Header-Button
// vorbehalten, alle anderen Screens blieben fest gruen; das wurde auf
// Alex' ausdruecklichen Wunsch aufgehoben.
void runGithubQrScreen(TFT_eSPI& tftRef) {
    MenuStars::reset();
    tftRef.setTextSize(1);

    // Logo entfernt (Alex' Wunsch, Flash-Speicher zurueckgewinnen) - der
    // QR-Code steht jetzt allein, dafuer deutlich groesser und mittig
    // statt klein in der Ecke. Die frueher hier stehende
    // drawGithubScreenLogo()-Funktion samt der zugehoerigen ~40-KB-
    // Bilddaten (ehemals github_screen_logo_image.h/.cpp) wurde komplett
    // entfernt - das kleine Logo auf den OTA-Screens (menu_screen.cpp)
    // zeigt inzwischen ebenfalls einen zur Laufzeit erzeugten QR-Code statt
    // eines gespeicherten Fotos, siehe menu_screen.cpp::drawSmallGithubQr().
    constexpr int16_t BACK_BTN_H = 30;
    constexpr int16_t BACK_BTN_TOP = Config::SCREEN_HEIGHT - 40;

    constexpr uint8_t QR_VERSION = 4;
    constexpr int16_t QR_SIZE_MODULES = 33; // Version 4: 4*4+17 = 33
    // Alex' Wunsch: nochmal etwas kleiner, mit mehr Luft an den Seiten -
    // 5px statt 6px pro Modul ergibt 185px (vorher 222px) und damit
    // (240-185)/2 = 27px Rand je Seite statt vorher 9px - deutlich mehr
    // als die gewuenschten mindestens 5px zusaetzlich, aber die naechste
    // "sauber durch die Modulanzahl teilbare" Blockgroesse unterhalb der
    // vorherigen - ein Zwischenwert wie 212px liesse sich mit dieser
    // Block-basierten QR-Zeichentechnik nicht scharf/pixelgenau
    // darstellen. Bei diesem Block-Wert (5px/Modul) bleibt der Code auf
    // dem 240x320-Panel weiterhin bequem mit dem Handy scannbar.
    constexpr int16_t QR_BLOCK = 5;
    constexpr int16_t QR_QUIET = 2;
    constexpr int16_t QR_PIXEL_SIZE = (QR_SIZE_MODULES + 2 * QR_QUIET) * QR_BLOCK;
    // Mittig im Bereich oberhalb des Zurueck-Buttons statt oben links in
    // der Ecke (Alex' Wunsch: "gross und mittig"). TITLE_BASELINE_Y raeumt
    // oben Platz fuer die Ueberschrift "Eiswolfs Github" frei (Alex'
    // Wunsch) - Baseline bei 26px haelt die CLAUDE.md-Faustregel fuer
    // Size 2 (>= ~24-26px) ein, siehe Baseline-Falle-Hinweis dort.
    // Alex' Wunsch: QR-Code mittig zwischen Unterkante der Ueberschrift
    // und Oberkante des Zurueck-Buttons zentrieren (vorher zu dicht an
    // der Ueberschrift geklebt) - TITLE_BOTTOM_Y schaetzt die Unterkante
    // des Ueberschrift-Textes ab (Baseline + Descent, ~6px bei Size 2),
    // der verbleibende Platz bis BACK_BTN_TOP wird dann gleichmaessig
    // ueber und unter dem QR-Code verteilt statt fest an die Ueberschrift
    // anzuschliessen.
    constexpr int16_t QR_X = (Config::SCREEN_WIDTH - QR_PIXEL_SIZE) / 2;
    constexpr int16_t TITLE_BASELINE_Y = 26;
    constexpr int16_t TITLE_BOTTOM_Y = TITLE_BASELINE_Y + 6;
    constexpr int16_t QR_Y = TITLE_BOTTOM_Y + (BACK_BTN_TOP - TITLE_BOTTOM_Y - QR_PIXEL_SIZE) / 2;

    Rect backBtn = {10, BACK_BTN_TOP, (int16_t)(Config::SCREEN_WIDTH - 20), BACK_BTN_H};
    Rect qrRect  = {QR_X, QR_Y, QR_PIXEL_SIZE, QR_PIXEL_SIZE};

    // Feste Projekt-URL (Config::GITHUB_REPO_URL, siehe config.h) - 56
    // Zeichen, komfortabel innerhalb der 78-Byte-Kapazitaet von
    // QR-Version 4 bei ECC_LOW (gleiche Version wie beim Flug-QR-Code
    // oben, dessen URLs aehnlich lang sind).
    uint8_t qrData[qrcode_getBufferSize(QR_VERSION)];
    QRCode qrcode;
    qrcode_initText(&qrcode, qrData, QR_VERSION, ECC_LOW, Config::GITHUB_REPO_URL);

    // Kompletter Bildaufbau in eine lokale Lambda ausgelagert - wird nach
    // der Rueckkehr aus dem Easter-Egg-Dateimanager (der den Bildschirm
    // komplett ueberschreibt) erneut aufgerufen, um diesen Screen wieder
    // sauber herzustellen.
    auto draw = [&]() {
        tftRef.fillScreen(TFT_BLACK);
        // Ueberschrift "Eiswolfs Github" (Alex' Wunsch) - Size 2, zentriert
        // ueber dem QR-Code, in der projektweiten Akzentfarbe wie jeder
        // andere Screen (siehe CLAUDE.md-Farbschema-Konvention).
        tftRef.setTextSize(2);
        tftRef.setTextDatum(MC_DATUM);
        tftRef.setTextColor(UiTheme::accentColor(tftRef), TFT_BLACK);
        tftRef.drawString("Eiswolfs Github", Config::SCREEN_WIDTH / 2, TITLE_BASELINE_Y);
        tftRef.setTextDatum(TL_DATUM);
        tftRef.setTextSize(1);
        tftRef.fillRect(QR_X, QR_Y, QR_PIXEL_SIZE, QR_PIXEL_SIZE, TFT_WHITE);
        for (uint8_t my = 0; my < qrcode.size; my++) {
            for (uint8_t mx = 0; mx < qrcode.size; mx++) {
                if (qrcode_getModule(&qrcode, mx, my)) {
                    int16_t px = (int16_t)(QR_X + (QR_QUIET + mx) * QR_BLOCK);
                    int16_t py = (int16_t)(QR_Y + (QR_QUIET + my) * QR_BLOCK);
                    tftRef.fillRect(px, py, QR_BLOCK, QR_BLOCK, TFT_BLACK);
                }
            }
        }

        // Grauer statt gruener Button (Alex' Wunsch: "Zurueckbutton soll
        // graue Schrift und eine graue Umrandung haben").
        tftRef.fillRoundRect(backBtn.x, backBtn.y, backBtn.w, backBtn.h, 4, TFT_BLACK);
        tftRef.drawRoundRect(backBtn.x, backBtn.y, backBtn.w, backBtn.h, 4, TFT_LIGHTGREY);
        tftRef.setTextDatum(MC_DATUM);
        tftRef.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
        tftRef.drawString(I18n::t(StringId::BACK), backBtn.x + backBtn.w / 2, backBtn.y + backBtn.h / 2);
        tftRef.setTextDatum(TL_DATUM);
    };
    draw();

    // Easter Egg (Alex' Wunsch): 6x den QR-Code hintereinander antippen
    // oeffnet den Entwickler-Dateimanager (dev_file_manager_screen.h) -
    // nirgendwo sonst im Menue verlinkt, bewusst nicht dokumentiert. Ein zu
    // grosser Abstand zwischen zwei Tipps (EASTER_EGG_GAP_MS) setzt den
    // Zaehler zurueck, damit ein normales, einzelnes Antippen (z.B.
    // versehentlich) nichts ausloest.
    constexpr uint8_t EASTER_EGG_TAPS = 6;
    constexpr uint32_t EASTER_EGG_GAP_MS = 2000;
    uint8_t qrTapCount = 0;
    uint32_t lastQrTapMs = 0;

    while (true) {
        TouchInput::Point tap;
        if (TouchInput::wasTapped(tap)) {
            if (backBtn.contains(tap.x, tap.y)) return;
            if (qrRect.contains(tap.x, tap.y)) {
                uint32_t now = millis();
                if (now - lastQrTapMs > EASTER_EGG_GAP_MS) qrTapCount = 0;
                lastQrTapMs = now;
                qrTapCount++;
                if (qrTapCount >= EASTER_EGG_TAPS) {
                    qrTapCount = 0;
                    DevFileManagerScreen::run(tftRef);
                    draw();
                }
            }
        }
        // Inaktivitaets-Timeout - siehe SettingsStore::menuIdleTimeoutMs().
        if (TouchInput::msSinceLastTap() >= SettingsStore::menuIdleTimeoutMs()) return;
        // gray=true - graue statt gruene Sterne (Alex' Wunsch), siehe
        // Kommentar bei MenuStars::update().
        MenuStars::update(tftRef, true);
        delay(20);
    }
}

void drawHeader() {
    layoutHeaderOnce();
    tft.fillRect(0, 0, Config::SCREEN_WIDTH, CONTENT_TOP, TFT_BLACK);
    tft.setTextSize(1);
    drawMenuButton();
    drawModesButton();
    drawEyeFilterIcon();
    updateWifiIcon();
    drawWeatherIcon();
    lastRenderedWeather = Weather::current();
    lastRenderedUpdateAvailable = OtaUpdate::isUpdateAvailable();
    lastRenderedThemeIndex = SettingsStore::radarThemeIndex();
}

void updateStatusLine() {
    if (wasEmergency) return;

    // Uhrzeit jetzt in derselben Kopfzeile wie Mode/Wetter/Menu/WLAN (kein
    // eigenes Zeilenpaar mehr, siehe HEADER_ROW_Y/layoutHeaderOnce()) -
    // eigener, in sich geschlossener Loesch-und-Zeichen-Block wie bei den
    // Buttons: nur clockRect selbst wird geloescht, das ueberlappt nach
    // layoutHeaderOnce()'s Platzierung keinen Nachbarn mehr, daher keine
    // Notwendigkeit mehr, modesBtn danach sicherheitshalber neu zu
    // zeichnen. MC_DATUM statt setCursor()+print() - laut CLAUDE.md-
    // Hinweis zur Baseline-Falle unkritisch, TFT_eSPI zentriert bei
    // datum-basiertem drawString() unabhaengig davon korrekt.
    tft.fillRect(clockRect.x, clockRect.y, clockRect.w, clockRect.h, TFT_BLACK);
    tft.setTextColor(TFT_DARKGREY, TFT_BLACK);

    time_t now = time(nullptr);
    if (now > 8 * 3600 * 2) {
        struct tm tmNow;
        localtime_r(&now, &tmNow);
        char timeBuf[9];
        // 12h mit AM/PM bei Imperial (in den USA ueblich), 24h bei
        // Metrisch - dieselbe Einheiten-Einstellung (Menue > Einheiten),
        // die sonst Distanz/Hoehe steuert. Vorher immer fest 24h.
        if (LocationManager::useMetricUnits()) {
            snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d", tmNow.tm_hour, tmNow.tm_min);
        } else {
            int hour12 = tmNow.tm_hour % 12;
            if (hour12 == 0) hour12 = 12;
            snprintf(timeBuf, sizeof(timeBuf), "%d:%02d%s", hour12, tmNow.tm_min,
                     tmNow.tm_hour < 12 ? "AM" : "PM");
        }
        tft.setTextDatum(MC_DATUM);
        tft.drawString(timeBuf, (int16_t)(clockRect.x + clockRect.w / 2), (int16_t)(clockRect.y + clockRect.h / 2));
        tft.setTextDatum(TL_DATUM);
    }

    updateWifiIcon();

    // Icon nur bei tatsaechlicher Aenderung neu zeichnen (Weather::update()
    // laeuft im Hintergrund auf Core 0 und aktualisiert typischerweise nur
    // alle paar Minuten) - vermeidet unnoetiges Neuzeichnen jede Sekunde.
    Weather::Condition weatherNow = Weather::current();
    if (weatherNow != lastRenderedWeather) {
        lastRenderedWeather = weatherNow;
        drawWeatherIcon();
    }

    // Farbschema-Wechsel (z.B. ueber /control/theme aus der Web-UI, waehrend
    // niemand das Geraet antippt) auf denselben drei themenfarbigen
    // Kopfzeilen-Elementen nachziehen wie ein physischer Themenwechsel im
    // Menue es taete - siehe lastRenderedThemeIndex-Kommentar oben. Kommt
    // VOR der Update-Verfuegbar-Pruefung, da ein Neuzeichnen hier
    // drawMenuButton() (inkl. Punkt, falls verfuegbar) ohnehin schon mit
    // abdeckt - der else-Zweig unten greift dann einfach erst wieder beim
    // naechsten Tick.
    uint8_t themeIdxNow = SettingsStore::radarThemeIndex();
    if (themeIdxNow != lastRenderedThemeIndex) {
        lastRenderedThemeIndex = themeIdxNow;
        drawMenuButton();
        drawModesButton();
        drawEyeFilterIcon();
        lastRenderedUpdateAvailable = OtaUpdate::isUpdateAvailable();
    } else {
        // Bei einer tatsaechlichen Zustandsaenderung (kein Update -> Update
        // verfuegbar oder umgekehrt) den kompletten Button neu zeichnen
        // (Rahmen+Text bleiben unveraendert, muessen aber beim Umschalten des
        // Punkts sauber neu ueberdeckt werden). updateStatusLine() laeuft hier
        // jede Sekunde, unabhaengig vom Ruhebildschirm.
        bool updateAvailableNow = OtaUpdate::isUpdateAvailable();
        if (updateAvailableNow != lastRenderedUpdateAvailable) {
            lastRenderedUpdateAvailable = updateAvailableNow;
            drawMenuButton();
        } else if (updateAvailableNow) {
            // Nur den Punkt (nicht Rahmen/Text) bei JEDEM Tick neu zeichnen,
            // solange ein Update verfuegbar ist - sonst bliebe er nach dem
            // einen Zustandswechsel-Frame oben bei der Helligkeit stehen, die
            // er in genau diesem Frame gerade hatte, und wuerde nie sichtbar
            // weiterpulsieren (siehe drawMenuUpdateDot()-Kommentar).
            drawMenuUpdateDot();
        }
    }
}

// Prueft, ob gerade Nacht ist (fuer die Nachtdimmung). Nutzt den echten
// Sonnenauf-/untergang am aktiven Standort (siehe sun_times.h), NICHT mehr
// ein festes 22:00-06:00-Fenster - im Sommer war das vorher oft noch hell
// draussen, wenn schon gedimmt wurde, und im Winter blieb es nach 6 Uhr noch
// lange dunkel, ohne dass gedimmt wurde. Solange Standort oder Uhrzeit noch
// nicht bekannt sind (z.B. kurz nach dem Start, bevor NTP/GPS/IP-Geolocation
// fertig sind), faellt die Funktion auf das alte feste Fenster zurueck,
// damit die Nachtdimmung nicht komplett ausfaellt.
bool isNightDimHours() {
    time_t now = time(nullptr);
    if (now <= 8 * 3600 * 2) return false;

    struct tm tmNow;
    localtime_r(&now, &tmNow);

    double lat = 0, lon = 0;
    LocationManager::getHomeLocation(lat, lon);
    if (lat != 0.0 || lon != 0.0) {
        SunTimes::Result sun = SunTimes::compute(lat, lon, tmNow.tm_year + 1900, tmNow.tm_mon + 1,
                                                  tmNow.tm_mday, LocationManager::utcOffsetSeconds());
        if (sun.valid) {
            if (sun.alwaysDay) return false;
            if (sun.alwaysNight) return true;
            float hourNow = tmNow.tm_hour + tmNow.tm_min / 60.0f;
            return (hourNow < sun.sunriseHour) || (hourNow >= sun.sunsetHour);
        }
    }

    // Fallback: Standort noch unbekannt.
    int hour = tmNow.tm_hour;
    return (hour >= 22 || hour < 6);
}

// Sanfte Nachtdimmung des Backlights zwischen Sonnenuntergang und
// Sonnenaufgang (siehe isNightDimHours()), sofern in den Einstellungen
// aktiviert. Der Inaktivitaets-Timeout (screenDimmed) hat Vorrang und wird
// hier nicht ueberschrieben.
void updateNightDimming() {
    if (screenDimmed) return;

    bool shouldDim = SettingsStore::nightDimmingEnabled() && isNightDimHours();
    if (shouldDim != nightDimActive) {
        ledcWrite(BACKLIGHT_PWM_CHANNEL, shouldDim ? nightDimBacklightPwm() : normalBacklightPwm());
        nightDimActive = shouldDim;
    }
}

// Letzter tatsaechlich angewendeter Auto-Helligkeits-Prozentwert - anders
// als updateNightDimming() oben (das nur bei einem Tag/Nacht-UEBERGANG neu
// schreibt) muss hier bei JEDEM 1-Sekunden-Takt ein frischer Sensorwert
// verglichen werden, da sich Umgebungshelligkeit kontinuierlich aendern
// kann. -1 sorgt dafuer, dass der allererste Aufruf immer ein ledcWrite()
// ausloest (0 waere ein gueltiger Prozentwert und koennte den allerersten
// Vergleich faelschlich als "keine Aenderung" werten).
int16_t lastAppliedAutoBrightnessPercent = -1;

// Regelmaessige Anwendung der Auto-Helligkeit (Menue > System > Anzeige >
// Helligkeit > "Auto-Helligkeit") - macht nichts, wenn das Feature aus ist
// oder der Bildschirm gerade durch den Inaktivitaets-Timeout abgedunkelt
// ist (screenDimmed hat Vorrang, gleiches Prinzip wie updateNightDimming()
// oben). Respektiert den aktuellen Nachtmodus-Status (nightDimActive), statt
// ihn zu ueberschreiben - beide Dimm-Mechanismen komponieren so sauber
// miteinander (nightDimBacklightPwm() rechnet ohnehin relativ zu
// normalBacklightPwm(), das bereits den Auto-Helligkeits-Wert kennt).
void updateAutoBrightnessBacklight() {
    if (screenDimmed) return;
    if (!SettingsStore::autoBrightnessEnabled()) return;

    AutoBrightness::update();
    uint8_t percent = AutoBrightness::currentPercent();
    if ((int16_t)percent == lastAppliedAutoBrightnessPercent) return;
    lastAppliedAutoBrightnessPercent = percent;
    ledcWrite(BACKLIGHT_PWM_CHANNEL, nightDimActive ? nightDimBacklightPwm() : normalBacklightPwm());
}

// Einfacher, wortweiser Zeilenumbruch anhand der tatsaechlichen
// Pixelbreite (CLAUDE.md-Pflichtpruefung Textbreite/-hoehe) - gleiches
// Grundmuster wie z.B. first_run_complete_screen.cpp, hier bewusst
// dupliziert statt geteilt (CLAUDE.md-Konvention "jeder Screen
// unabhaengig lauffaehig"). setCursor()+print() ist baseline-verankert
// (eigener Font, siehe CLAUDE.md) - startY entsprechend nie kleiner als
// ~14 bei Size 1 waehlen. Gibt die Y-Position direkt NACH der letzten
// gezeichneten Zeile zurueck, damit der Aufrufer nachfolgende Bloecke
// dynamisch danach positionieren kann.
int16_t layoutWrappedSdRequired(TFT_eSPI& tft, int16_t x, int16_t startY, int16_t maxWidth,
                                 int16_t lineHeight, const String& text) {
    int16_t y = startY;
    int32_t start = 0;
    int32_t len = text.length();
    while (start < len) {
        while (start < len && text[start] == ' ') start++;
        if (start >= len) break;
        String line = text.substring(start, len);
        while (tft.textWidth(line) > maxWidth) {
            int32_t lastSpace = line.lastIndexOf(' ');
            if (lastSpace <= 0) break;
            line = line.substring(0, lastSpace);
        }
        tft.setCursor(x, y);
        tft.print(line);
        y += lineHeight;
        start += line.length();
    }
    return y;
}

void haltWithSdRequiredScreen() {
    tft.invertDisplay(true);

    tft.fillScreen(TFT_BLACK);
    tft.setTextDatum(MC_DATUM);
    int16_t cx = Config::SCREEN_WIDTH / 2;

    // Kurzer, fest positionierter Titelblock (unveraendert gegenueber
    // vorher, nur naeher an den oberen Rand gerueckt) - macht unterhalb
    // mehr Platz fuer den neuen, laengeren Troubleshooting-Hinweis frei.
    tft.setTextColor(UiTheme::accentColor(tft), TFT_BLACK);
    tft.setTextSize(2);
    tft.drawString(I18n::t(StringId::SD_REQUIRED_LINE1), cx, 45);
    tft.drawString(I18n::t(StringId::SD_REQUIRED_LINE2), cx, 72);
    tft.drawString(I18n::t(StringId::SD_REQUIRED_LINE3), cx, 99);

    // Bisherige feste "Insert a card..."-Zeile PLUS die neuen zwei
    // Troubleshooting-Tipps (SD-Formatierungstool bei Partitionstabellen-
    // Problemen, alternativ eine andere Karte probieren - haeufigste
    // Ursachen laut Nutzer-Rueckmeldungen) als linksbuendiger Fliesstext
    // mit echtem Wortumbruch statt weiterer fester Zeilen - in mind. einer
    // der 8 Sprachen waere der kombinierte Text sonst abgeschnitten oder
    // wuerde ueberlappen. LINE_H/Startwerte bewusst knapp gewaehlt (per
    // Live-Messung auf dem Geraet abgesichert, siehe Test im Chat) - beim
    // ersten Versuch (LINE_H=16, Start bei 145) liefen DE/FR/PT noch ueber
    // den unteren Bildschirmrand hinaus (329px bei 320px Hoehe).
    tft.setTextDatum(TL_DATUM);
    tft.setTextSize(1);
    tft.setTextColor(UiTheme::accentColor(tft), TFT_BLACK);
    constexpr int16_t TEXT_X = 10;
    constexpr int16_t TEXT_MAX_W = Config::SCREEN_WIDTH - 20;
    constexpr int16_t LINE_H = 14;
    int16_t y = layoutWrappedSdRequired(tft, TEXT_X, 132, TEXT_MAX_W, LINE_H,
                                         I18n::t(StringId::SD_REQUIRED_HINT));
    layoutWrappedSdRequired(tft, TEXT_X, (int16_t)(y + 6), TEXT_MAX_W, LINE_H,
                             I18n::t(StringId::SD_REQUIRED_TROUBLESHOOTING));

    while (true) {
        delay(1000);
    }
}

void updateEmergencyBanner(uint32_t nowMs) {
    RadarScreen::EmergencyInfo emergency = RadarScreen::checkEmergency();

    if (emergency.active) {
        bannerBlinkOn = !bannerBlinkOn;
        uint16_t bg = bannerBlinkOn ? TFT_RED : TFT_BLACK;
        tft.fillRect(0, 0, Config::SCREEN_WIDTH, CONTENT_TOP, bg);
        tft.setTextColor(TFT_WHITE, bg);
        tft.setTextSize(1);
        tft.setCursor(4, 10);
        tft.printf("EMERGENCY %s %s", emergency.squawk, emergency.callsign);
        wasEmergency = true;
    } else if (wasEmergency) {
        wasEmergency = false;
        drawHeader();
        updateStatusLine();
    }
}

// Zeigt einmalig einen "Was ist neu?"-Changelog-Screen, wenn dieser Boot der
// ERSTE nach einem Firmware-Wechsel ist (SettingsStore::lastSeenVersion()
// weicht von der aktuellen Config::APP_VERSION ab) - egal ob der Wechsel per
// OTA-Update oder per USB-Neuflashen passierte. Bewusst NICHT direkt auf dem
// OTA-Erfolgs-Screen (siehe menu_screen.cpp::runOtaUpdateScreen()): dort
// laeuft noch die ALTE Firmware, die den Changelog-Text der neuen Version
// gar nicht kennen kann. Hier dagegen laeuft bereits die neue Firmware
// (dieser Aufruf passiert ja erst nach dem Neustart, in setup()) - ihr
// eigener, korrekt einkompilierter und mehrsprachiger changelogLatest()-Text
// ist deshalb garantiert der richtige.
//
// Der AUFRUF dieser Funktion sitzt bewusst ganz am ENDE von setup() (nach
// WLAN-/Standort-Aufbau, NetTask::begin() und dem allerersten Radarscreen-
// Aufbau), NICHT direkt danach am Anfang: Alex meldete, dass der "OK"-Button
// auf diesem Screen "spaet und ohne Meldung" reagierte und sich anfuehlte,
// als wuerde danach nochmal neu gestartet. Tatsaechlich lag es daran, dass
// der Screen vorher (an dieser fruehen Stelle in setup()) direkt gefolgt
// wurde vom Splash-Screen-Aufbau und dem bis zu 16s langen WLAN-Verbindungs-
// Wartezyklus weiter unten - der Tap auf "OK" wurde zwar sofort erkannt,
// aber danach blieb der Bildschirm durch diese langen Wartezyklen einfach
// unveraendert stehen (kein Feedback), bis der Splash-Screen (ein kompletter
// Bildschirm-Wipe, sieht fast identisch zum eigentlichen Boot-Blackscreen
// aus) auftauchte - das wirkte wie ein zweiter, unerklaerter Neustart.
// Jetzt laeuft dieser Screen ERST NACHDEM WLAN/Standort/NetTask/Radarscreen
// bereits vollstaendig aufgebaut sind - das System "laeuft" also schon, ein
// Tap auf "OK" fuehrt direkt und ohne weitere Wartezyklen dahinter zurueck
// zum (schon fertig gezeichneten) Radarscreen.
void showWhatsNewIfNeeded(TFT_eSPI& tftRef) {
    // otaJustInstalled() sofort konsumieren (auf false zuruecksetzen), egal
    // wie diese Funktion unten entscheidet - so bleibt das Flag garantiert
    // nie ueber diesen einen Boot hinaus "haengen" und kann sich nicht
    // versehentlich auf einen spaeteren, voellig unabhaengigen Neustart
    // auswirken.
    bool otaFlag = SettingsStore::otaJustInstalled();
    if (otaFlag) SettingsStore::setOtaJustInstalled(false);

    String lastSeen = SettingsStore::lastSeenVersion();
    bool versionChanged = (lastSeen != Config::APP_VERSION);
    if (versionChanged) {
        SettingsStore::setLastSeenVersion(Config::APP_VERSION);
    }

    // Nur zeigen, wenn BEIDES zutrifft: die Version hat sich geaendert UND
    // dieser Boot folgt direkt auf ein ueber das Menue ausgeloestes OTA-
    // Update (otaFlag) - ein einfaches Neuflashen per USB mit einer anderen
    // Versionsnummer (z.B. zu Testzwecken) soll den Changelog-Screen
    // AUSDRUECKLICH NICHT zeigen (Alex' Meldung: der Screen erschien nach
    // einem reinen Test-Flash, obwohl gar kein OTA-Update angestossen
    // wurde).
    if (!versionChanged || !otaFlag) return;

    String body = String(I18n::t(StringId::OTA_CHANGELOG_LABEL)) + "\n" + Config::changelogLatest();
    // ignoreIdleTimeout=true (Alex' Wunsch, Bugfix): dieser Screen zeigt
    // den Changelog eines gerade installierten Updates und muss stehen
    // bleiben, bis aktiv bestaetigt wird - unabhaengig vom konfigurierten
    // Menue-Timeout (Menue > System > Anzeige). Ein potenziell kritischer
    // Update-Hinweis darf nicht unbemerkt im Hintergrund wegtimeouten.
    MenuScreen::showInfoScreen(tftRef, I18n::t(StringId::OTA_UPDATE_SUCCESS), body,
                                UiTheme::accentColor(tft), I18n::t(StringId::OK), true);
}

void setup() {
    Serial.begin(115200);
    delay(300);

    // BUGFIX (echter, mehrfach live reproduzierter Boot-Loop beim
    // schnellen Quellenwechsel, siehe CLAUDE.md "Bekannte Probleme"):
    // Ursache war Core-0-Starvation der IDLE0-Task durch die Byte-fuer-
    // Byte-Verarbeitung der ADS-B-JSON-Antwort. Behoben durch zwei
    // gezielte Fixes (nicht durch Abschalten des Watchdogs, siehe unten):
    // 1) yield() alle 32 Aufrufe in den Byte-Scan-Helfern (adsb_client.cpp,
    //    skipToArrayStart/peekNextNonSpace/readNextNonSpace), 2) explizites
    // persistentClient.stop() vor jedem neuen Verbindungsversuch
    // (adsb_client.cpp). Ein disableCore0WDT() wurde als dritte, zunaechst
    // zusaetzlich eingebaute Massnahme erwogen, bewusst wieder verworfen:
    // ein 30-minuetiger Soak-Test mit aktivem Core-0-Watchdog und
    // automatischem Quellenwechsel alle 10s (180 Wechsel) zeigte mit den
    // beiden Fixes allein keinen einzigen Watchdog-Reset und stabilen
    // Heap - der Watchdog bleibt deshalb als Sicherheitsnetz fuer
    // unbekannte, zukuenftige Haenger aktiv (Alex' ausdruecklicher
    // Wunsch: kein dauerhaftes Abschalten ohne nachgewiesene Notwendigkeit).
    //
    // NEUER Bootloop (13.11., siehe Chat-Historie): auf ZWEI unabhaengigen,
    // unveraenderten Geraeten live reproduziert, IDLE0 (Core 0) kam
    // gelegentlich ~5+ Sekunden lang nicht dran. ROOT CAUSE (siehe
    // Config::TASK_WDT_TIMEOUT_SEC in config.h fuer die Details): einzelne
    // http.GET()-Aufrufe zur ADS-B-API brauchten auf dem betroffenen WLAN
    // wiederholt 4,5 bis ueber 16 Sekunden (kein Fehler, nur langsam) - ein
    // einzelner Bibliotheksaufruf, der sich nicht durch eigene Yields
    // absichern laesst. Auf Alex' ausdruecklichen Wunsch (weiterhin KEIN
    // disableCore0WDT(), siehe oben) das Zeitfenster selbst angehoben:
    // esp_task_wdt_init() aktualisiert laut eigener Doku einen BEREITS
    // laufenden Watchdog nachtraeglich (muss deshalb erst NACH dem
    // automatischen Arduino-Core-Start der TWDT aufgerufen werden, daher
    // hier ganz am Anfang von setup(), aber nicht frueher). panic=true
    // bleibt bestehen - ein echter, dauerhafter Hang fuehrt weiterhin zu
    // einem Neustart, nur mit genug Spielraum fuer langsame, aber
    // erfolgreiche Netzwerkantworten.
    esp_task_wdt_init(Config::TASK_WDT_TIMEOUT_SEC, true);

    tft.init();
    tft.setRotation(0);
    tft.setFreeFont(&UiFont11pt);
    tft.invertDisplay(true);
    tft.fillScreen(TFT_BLACK);

    // VOR dem ersten ledcWrite()/normalBacklightPwm()-Aufruf unten - sonst
    // waere AutoBrightness::currentPercent() noch 0 (kein Messwert), falls
    // Auto-Helligkeit aus einer frueheren Sitzung bereits aktiviert
    // gespeichert ist (SettingsStore::load() ist an dieser Stelle zwar noch
    // nicht gelaufen, das ist aber egal - begin() nimmt so oder so bereits
    // einen ersten Messwert, unabhaengig vom Schalterzustand).
    AutoBrightness::begin();

    ledcSetup(BACKLIGHT_PWM_CHANNEL, 5000, 8);
    ledcAttachPin(TFT_BL, BACKLIGHT_PWM_CHANNEL);
    ledcWrite(BACKLIGHT_PWM_CHANNEL, normalBacklightPwm());

    TouchInput::begin();
    LedAlert::begin();
    SpeakerAlert::begin();

    bool sdOk = SdStorage::init();
    if (!sdOk) {
        haltWithSdRequiredScreen();
        return;
    }

    bool isFirstRun = !SD.exists(Config::SD_SETTINGS_FILE);

    // The Flightradar folder structure and default data files are
    // deliberately NOT created yet on a first boot - that happens further
    // down, after the Start button on the Welcome screen has been tapped
    // (the button is "the gate to the app": nothing should exist on the
    // card before that). On every later boot the structure already
    // exists anyway - creating it immediately here is harmless,
    // ensureDir()/writeIfAbsent() are idempotent.
    if (!isFirstRun) {
        SdStorage::createStructure();
        SdStorage::seedDefaultDataFiles();
    }

    SettingsStore::load();
    tft.invertDisplay(SettingsStore::displayInverted());
    // 180-Grad-Drehung fuer Tischmontage (Menue > System > Anzeige) -
    // Rotation 2 ist bei diesem Panel/Treiber das 180-Grad-Gegenstueck zu
    // Rotation 0 (beide Portrait, gleiche 240x320-Aufloesung, nur gespiegelt
    // - siehe SCREEN_WIDTH/SCREEN_HEIGHT in config.h). Touch-Chip muss
    // separat informiert werden, siehe touch_input.cpp.
    tft.setRotation(SettingsStore::displayRotated180() ? 2 : 0);
    TouchInput::setRotated180(SettingsStore::displayRotated180());
    // Der erste ledcWrite() oben (vor SettingsStore::load()) kannte die
    // gespeicherte Helligkeit noch nicht und hat den Default (100%)
    // angewendet - hier mit dem jetzt geladenen Wert korrigieren, gleiches
    // Nachziehen wie bei invertDisplay() direkt drueber.
    ledcWrite(BACKLIGHT_PWM_CHANNEL, normalBacklightPwm());

    // Ausstehende OTA-Installation (Alex' Wunsch, siehe settings_store.h/
    // menu_screen.cpp::runPendingOtaInstall() fuer die ausfuehrliche
    // Begruendung) - bewusst SO FRueH wie moeglich, noch VOR der
    // kosmetischen Boot-Sequenz, dem Splash-Screen, WLAN-Manager,
    // Standort-/Filter-Initialisierung und vor allem NetTask::begin()
    // weiter unten: der Heap soll fuer den Download so unfragmentiert wie
    // nur irgend moeglich sein. Bei einem Fehlschlag (kein WLAN, Download-
    // Fehler) kehrt die Funktion einfach zurueck und der Boot laeuft ab
    // hier ganz normal weiter, als waere nichts gewesen - bei Erfolg endet
    // sie nie normal (ESP.restart()).
    if (SettingsStore::otaPendingInstall()) {
        MenuScreen::runPendingOtaInstall(tft);
    }

    // Rein kosmetische Terminal-Boot-Sequenz (kein eigener Schalter) - erst
    // HIER moeglich, da sie die richtige Sprache braucht (SettingsStore::
    // load() ist gerade eben gelaufen). Laeuft blockierend vor dem
    // eigentlichen Splash-Screen (SplashScreen::begin() unten), siehe
    // splash_screen.cpp. NUR ab dem ersten Boot NACH abgeschlossener
    // Ersteinrichtung (isFirstRun == false, siehe SD_SETTINGS_FILE-Check
    // oben) - beim allerersten Boot eines neuen/zurueckgesetzten Geraets
    // wuerde sie sonst schon auf Englisch vor Sprachauswahl/WLAN-Assistent
    // erscheinen, obwohl der Nutzer noch gar nichts eingerichtet hat.
    if (!isFirstRun) {
        SplashScreen::playBootSequence(tft);
    }

    if (isFirstRun) {
        // Beim allerersten Start gibt es keine "vorherige Version", mit der
        // man einen Changelog sinnvoll vergleichen koennte - der Willkommens-
        // Ablauf weiter unten uebernimmt hier die Einfuehrung. Nur den
        // aktuellen Versionsstand vermerken, damit ab dem naechsten
        // Firmware-Wechsel showWhatsNewIfNeeded() korrekt greift.
        SettingsStore::setLastSeenVersion(Config::APP_VERSION);
    }
    // showWhatsNewIfNeeded() selbst wird bewusst NICHT hier (vor WLAN-/
    // Standort-Aufbau) aufgerufen, sondern erst ganz am Ende von setup(),
    // siehe dort - Begruendung ebenfalls dort.

    WifiMgr::init();
    LocationPresets::init();
    AirlineFilter::init();
    AircraftWatchlist::init();
    SquawkWatchlist::init();
    TypeWatchlist::init();
    RouteWatchlist::init();

    SplashScreen::begin(tft);
    // Sofort einen ersten Sternen-Frame zeichnen, statt erst auf die naechste
    // Warteschleife (WLAN/Standort) zu warten - sonst blieb der Sternenhimmel
    // bei schnellem Boot (gespeichertes WLAN, schnelle Standortermittlung)
    // fast die ganze Splash-Anzeige ueber unsichtbar und "poppte" erst kurz
    // vor dem Radarscreen auf.
    MenuStars::update(tft);
    SplashScreen::setStatusLine(tft, 0, I18n::t(StringId::SPLASH_SD_OK), TFT_WHITE);

    // Willkommens-Screen laeuft nur beim allerersten Start (isFirstRun) und
    // bewusst VOR der Touch-Kalibrierung - der erste Eindruck, bevor man
    // ueberhaupt zum Kalibrieren aufgefordert wird. Englisch hart kodiert,
    // da die Sprachauswahl (FirstRunLanguageScreen) erst danach kommt,
    // siehe first_run_welcome_screen.cpp.
    if (isFirstRun) {
        // Creating the folder structure, seeding default data files, AND
        // showing the loading indicator during those (noticeably slow) SD
        // accesses now all happen directly inside
        // FirstRunWelcomeScreen::run() (triggered by the Start tap) - see
        // there for why (button otherwise looked frozen, repeated tapping
        // let a tap leak into calibration).
        FirstRunWelcomeScreen::run(tft);
    }

    if (!TouchInput::loadCalibration()) {
        CalibrationScreen::run(tft);
    }

    if (WifiMgr::networkCount() == 0) {
        WifiSetupScreen::run(tft);
    } else {
        SplashScreen::setStatusLine(tft, 1, I18n::t(StringId::SPLASH_CONNECTING_WIFI));
        WifiMgr::beginConnect();

        uint32_t waitStart = millis();
        while (WifiMgr::getState() == WifiMgr::State::Connecting && millis() - waitStart < 16000) {
            WifiMgr::update();
            MenuStars::update(tft);
            delay(100);
        }

        if (WifiMgr::getState() == WifiMgr::State::Connected) {
            SplashScreen::setStatusLine(tft, 1, String(I18n::t(StringId::SPLASH_WIFI_OK_PREFIX)) + WifiMgr::getIP());
        } else {
            SplashScreen::setStatusLine(tft, 1, I18n::t(StringId::SPLASH_WIFI_FAILED), TFT_RED);
        }
    }

    if (isFirstRun) {
        FirstRunLanguageScreen::run(tft);
        // Erst NACH der Sprachauswahl (Texte erscheinen dann gleich in der
        // richtigen Sprache) und NACH dem WLAN-Verbindungsversuch weiter
        // oben (die Adresssuche braucht eine Internetverbindung) -
        // ueberspringbar, siehe first_run_location_screen.cpp.
        FirstRunLocationScreen::run(tft);
        // Abschluss-Screen: bestaetigt das Ende der Ersteinrichtung, nennt
        // den SD-Ordner mit allen gespeicherten Daten und weist auf den
        // automatischen WLAN-Verbindungsaufbau ab dem naechsten Start hin.
        FirstRunCompleteScreen::run(tft);
        SplashScreen::begin(tft);
        MenuStars::update(tft);
        SplashScreen::setStatusLine(tft, 0, I18n::t(StringId::SPLASH_SD_OK), TFT_WHITE);
    }

    AdsbClient::primeTime();

    SplashScreen::setStatusLine(tft, 2, I18n::t(StringId::SPLASH_GETTING_LOCATION));
    LocationManager::init();
    uint32_t locStart = millis();
    // Bewusst NICHT nur warten, solange noch GAR KEINE Position bekannt ist:
    // ab dem zweiten Boot ist meistens schon eine gespeicherte Position da
    // (Source::Persisted, siehe LocationManager::init()), wodurch diese
    // Schleife sofort uebersprungen wurde und requestIpLookupIfNeeded() nie
    // wieder lief. Genau die liefert aber auch die UTC-Zeitzonenverschiebung
    // (inkl. Sommer-/Winterzeit) - ohne sie blieb die Uhr dauerhaft auf UTC
    // stehen (in Mitteleuropa je nach Jahreszeit 1-2h falsch).
    while ((LocationManager::currentSource() == LocationManager::Source::None ||
            !LocationManager::hasUtcOffset()) &&
           millis() - locStart < 8000) {
        LocationManager::requestIpLookupIfNeeded();
        MenuStars::update(tft);
        delay(200);
    }
    SplashScreen::setStatusLine(tft, 2, I18n::t(StringId::SPLASH_READY));

    // Sobald die IP-Geolocation einen UTC-Offset geliefert hat, die
    // Zeitzone entsprechend setzen - Zeitstempel (Flugbuch, Log-Dateinamen)
    // zeigen dann die ECHTE Ortszeit statt UTC, automatisch weltweit richtig.
    if (LocationManager::hasUtcOffset()) {
        configTime(LocationManager::utcOffsetSeconds(), 0, "pool.ntp.org", "time.nist.gov");
    }

    AircraftTable::init();
    AirlineLookup::init();
    FlightLogbook::init();

    NetTask::begin();

    SplashScreen::waitRemaining(tft);

    drawHeader();
    updateStatusLine();
    RadarScreen::render(tft, CONTENT_TOP);

    if (!isFirstRun) {
        showWhatsNewIfNeeded(tft);
        // showWhatsNewIfNeeded() zeichnet (falls es etwas anzuzeigen gab)
        // einen Vollbild-Overlay ueber den gerade fertig aufgebauten
        // Radarscreen - genau wie bei jedem anderen Vollbild-Overlay
        // (Menue, Wetter-Info, siehe loop()) muss danach explizit neu
        // gezeichnet werden, sonst haelt RadarScreen::render() faelschlich
        // Panel-Reste des Overlays fuer unveraendert und liesse sie stehen.
        RadarScreen::invalidatePanel();
        drawHeader();
        updateStatusLine();
        RadarScreen::render(tft, CONTENT_TOP);
    }

    lastInteractionMs = millis();

    // TEST DIAG (siehe CLAUDE.md "Bekannte Probleme" - unerklaerte
    // automatische Flugzeug-Auswahl kurz nach Boot ohne Touch-Eingabe) -
    // Zeitmarke, ab der loop() unten Touch-Eingaben entgegennimmt, um
    // einen spaeteren "[AUTOSELECT-DIAG]"-Treffer zeitlich einordnen zu
    // koennen, ohne exakt mitstoppen zu muessen.
    Serial.printf("[AUTOSELECT-DIAG] radar screen active, ms=%lu\n", (unsigned long)millis());
}

void loop() {
    // Bugfix (Alex' Meldung: Farbwechsel aus der Web-UI kam erst nach 2-3
    // Minuten an, Radius-Button blieb dabei haengen) - billige Abfrage
    // jeden Tick: wird nur true, wenn NetTask (Core 0) gerade einen
    // Fernsteuerungsbefehl (Farbschema/Reichweite/Mode-Checkbox) aus der
    // Web-UI tatsaechlich angewendet hat (siehe WebExportServer::
    // consumeRemoteSettingsChanged()). Erzwingt ein sofortiges Redraw,
    // UNABHAENGIG vom naechsten ADS-B-Abruf - vorher haengte die
    // Sichtbarkeit einer Web-Aenderung am Geraet komplett am naechsten
    // ERFOLGREICHEN Abruf (AircraftTable::version()-Aenderung), was bei
    // WLAN-/API-Aussetzern auf bis zu Config::FETCH_BACKOFF_MAX_MS
    // (3 Minuten) anwuchs.
    if (WebExportServer::consumeRemoteSettingsChanged()) {
        forceRedraw = true;
    }

    TouchInput::Point tap;
    bool tapped = TouchInput::wasTapped(tap);

    if (tapped) {
        lastInteractionMs = millis();

        // "Was war das gerade?"-Rueckblick (Alex' Auftrag) - EINZIGE
        // Ausnahme von "jeder Tap waehrend screenDimmed weckt den
        // Bildschirm": ein Tap genau auf diese eine Zeile zeigt statt
        // dessen den eingefrorenen Schnappschuss, OHNE den Ruhebildschirm
        // zu verlassen (muss deshalb VOR dem generischen Weck-Zweig unten
        // geprueft werden). Nur relevant, waehrend der Ruhebildschirm
        // selbst gezeigt wird - beim einfachen Komplett-Dunkel ist der
        // Bildschirm ja aus, ein gezielter Tap auf eine unsichtbare Zeile
        // waere ohnehin nicht moeglich/sinnvoll.
        if (screenDimmed && screensaverShowing && screensaverRecallRect.contains(tap.x, tap.y)) {
            showNearestRecall();
            tapped = false;
        } else if (screenDimmed) {
            bool shouldNightDim = SettingsStore::nightDimmingEnabled() && isNightDimHours();
            ledcWrite(BACKLIGHT_PWM_CHANNEL, shouldNightDim ? nightDimBacklightPwm() : normalBacklightPwm());
            nightDimActive = shouldNightDim;
            screenDimmed = false;
            tapped = false;

            if (screensaverShowing) {
                // Der Ruhebildschirm hat den kompletten Bildschirminhalt
                // ueberschrieben (Sternenhimmel + Uhrzeit) - anders als beim
                // normalen Timeout (nur Backlight aus, Inhalt blieb im
                // TFT-Speicher unveraendert stehen) muss hier explizit neu
                // gezeichnet werden.
                screensaverShowing = false;
                // War beim Eintritt in den Ruhebildschirm noch ein Flugzeug-
                // Detail-Panel offen, hat der Ruhebildschirm es komplett
                // ueberschrieben - forceRedraw allein zeichnet zwar den
                // Radar-Kreis neu, aber RadarScreen::render() wuerde das
                // Panel selbst faelschlich als unveraendert annehmen (gleicher
                // Flugzeug-Hex-Code wie vorher) und nur die Zeilen mit
                // geaendertem Text neu zeichnen - Reste der Ruhebildschirm-
                // Uhr/des Datums blieben dann im Panel-Bereich sichtbar
                // stehen (Alex' Fotomeldung). Gleicher Grund/gleiche Loesung
                // wie beim Menue/Wetter-Info-Overlay weiter unten, siehe
                // RadarScreen::invalidatePanel().
                RadarScreen::invalidatePanel();
                drawHeader();
                updateStatusLine();
                forceRedraw = true;
            }
        }
    }

    if (tapped) {
        if (menuBtn.contains(tap.x, tap.y)) {
            // Bei verfuegbarem Update direkt in die System-Seite springen
            // (startAtSystem=true) statt ins Hauptmenue - dort stehen
            // Versionsnummer/"Nach Update suchen", vorher musste Alex nach
            // dem Antippen des pulsierenden roten Punkts noch manuell auf
            // "System" tippen. Ohne verfuegbares Update unveraendert das
            // normale Hauptmenue.
            MenuScreen::run(tft, false, OtaUpdate::isUpdateAvailable());
            // Menue lief als Vollbild-Screen und kann dabei ein evtl. noch
            // offenes Flugzeug-Detail-Panel komplett ueberschrieben haben -
            // ohne diesen Aufruf wuerde RadarScreen::render() faelschlich
            // annehmen, das Panel sei unveraendert noch da (gleicher Hex-
            // Code) und nur die Zeilen mit geaendertem Text neu zeichnen,
            // wodurch Reste des Menues (Buttons/Text) sichtbar stehen
            // blieben - siehe RadarScreen::invalidatePanel().
            RadarScreen::invalidatePanel();
            drawHeader();
            updateStatusLine();
            forceRedraw = true;
        } else if (weatherIconRect.contains(tap.x, tap.y)) {
            showWeatherInfo(tft);
            // Gleicher Grund wie beim Menue oben - auch der Wetter-Info-
            // Screen ist ein Vollbild-Overlay.
            RadarScreen::invalidatePanel();
            drawHeader();
            updateStatusLine();
            forceRedraw = true;
        } else if (eyeIconRect.contains(tap.x, tap.y)) {
            // Direktzugriff auf den "Anzeigefilter"-Screen (Bodenfahrzeuge/
            // Helikopter/Niedrigflieger, siehe menu_screen.cpp) von der
            // Hauptansicht aus, ohne erst durchs Menue zu muessen - gleiches
            // startAtFilters=true wie beim antippbaren Filter-Hinweis im
            // "Leerer Himmel"-Text (siehe RadarScreen::handleTap()).
            MenuScreen::run(tft, true);
            // Gleicher Grund wie bei den anderen Vollbild-Overlays oben -
            // auch dieser Screen ueberschreibt den kompletten Bildschirm.
            RadarScreen::invalidatePanel();
            drawHeader();
            updateStatusLine();
            forceRedraw = true;
        } else if (wifiIconRect.contains(tap.x, tap.y)) {
            // Gleiche Vollbild-Overlay-WLAN-Einstellungen wie ueber Menue >
            // WLAN erreichbar (siehe menu_screen.cpp) - hier per Antippen
            // der WLAN-Balken direkt vom Radarscreen aus erreichbar, ohne
            // erst durchs Menue zu muessen.
            WifiManageScreen::run(tft);
            // Gleicher Grund wie beim Menue oben - auch dieser Screen ist
            // ein Vollbild-Overlay.
            RadarScreen::invalidatePanel();
            drawHeader();
            updateStatusLine();
            forceRedraw = true;
        } else if (clockRect.contains(tap.x, tap.y)) {
            // Uhr in der Kopfzeile antippen -> direkter Sprung zum
            // Bildschirm-Timeout-Screen (sonst nur ueber Menue > System >
            // Bildschirm-Timeout erreichbar) - macht damit die komplette
            // Kopfzeile reaktiv (Alex' Wunsch).
            TimeoutScreen::run(tft);
            // Gleicher Grund wie bei den anderen Vollbild-Overlays oben -
            // auch dieser Screen ueberschreibt den kompletten Bildschirm.
            RadarScreen::invalidatePanel();
            drawHeader();
            updateStatusLine();
            forceRedraw = true;
        } else if (modesBtn.contains(tap.x, tap.y)) {
            // Direktzugriff auf "Radar-Darstellung" (CRT-Phosphor/Radar-
            // Puls) von der Hauptansicht aus, siehe modesBtn.
            RadarThemeScreen::run(tft);
            // Gleicher Grund wie bei den anderen Vollbild-Overlays oben -
            // auch dieser Screen ueberschreibt den kompletten Bildschirm.
            RadarScreen::invalidatePanel();
            drawHeader();
            updateStatusLine();
            forceRedraw = true;
        } else if (tap.y >= CONTENT_TOP) {
            if (RadarScreen::handleTap(tft, tap.x, tap.y, CONTENT_TOP)) {
                forceRedraw = true;
            }
            if (RadarScreen::consumeHeaderRedrawFlag()) {
                drawHeader();
                updateStatusLine();
            }
        }
    }

    // Waehrend der Ruhebildschirm aktiv ist (screensaverShowing), duerfen
    // Radar-Rendering/Sweep/Statuszeile den Bildschirm NICHT mehr
    // ueberschreiben - sonst wuerde der naechste Aircraft-Update-Zyklus
    // (oder der Sweep-Tick) den gedimmten Sternenhimmel jederzeit wieder mit
    // dem vollen Radarbild uebermalen, waehrend gleichzeitig
    // drawScreensaverClock() im Sekundentakt seinen Streifen drueberzeichnet
    // - das Ergebnis war sichtbares Geflacker zwischen Radarbild und Uhr
    // statt eines ruhigen Sternenhimmels.
    if (!screensaverShowing) {
        if (forceRedraw || millis() - lastPollMs >= POLL_INTERVAL_MS) {
            lastPollMs = millis();
            uint32_t currentVersion = AircraftTable::version();
            if (forceRedraw || currentVersion != lastRenderedVersion) {
                lastRenderedVersion = currentVersion;
                forceRedraw = false;
                RadarScreen::render(tft, CONTENT_TOP);
                lastSweepMs = millis();
            }
        }
    }

    uint32_t nowMs = millis();

    RadarScreen::updateProximityAlert(nowMs);

    // Proaktiver Hinweis-Screen, sobald das Flugbuch durch die 24h-
    // Sicherheitsabschaltung deaktiviert wurde (siehe FlightLogbook::
    // consumeAutoOffNotice()) - deckt BEIDE Ausloeser mit demselben
    // Mechanismus ab: (1) die Abschaltung greift waehrend des laufenden
    // Betriebs (checkAutoOff() auf Core 0 setzt das Flag), UND (2) das
    // Geraet war laenger als 24h vom Strom getrennt und der gespeicherte
    // Aktivierungs-Zeitstempel ist beim Booten bereits abgelaufen - auch
    // dieser Fall laeuft ueber denselben checkAutoOff()-Codepfad (der
    // rein auf Epoch-Zeitstempeln rechnet, nicht auf "wie oft wurde
    // waehrenddessen tatsaechlich geprueft"), sobald NTP nach dem Boot
    // synchronisiert ist - kein zweiter, separater Boot-Check noetig.
    // Bewusst NUR ausserhalb des Ruhebildschirms konsumiert (kurzes
    // Schaltverhalten der && - solange screensaverShowing true ist, wird
    // consumeAutoOffNotice() gar nicht erst aufgerufen), damit das Flag
    // bei aktivem Ruhebildschirm einfach anstehen bleibt, statt dass der
    // Hinweis dort ungesehen verpufft.
    if (!screensaverShowing && FlightLogbook::consumeAutoOffNotice()) {
        MenuScreen::showInfoScreen(tft, I18n::t(StringId::FLIGHT_LOGBOOK_AUTO_OFF_POPUP_TITLE),
                                    I18n::t(StringId::FLIGHT_LOGBOOK_AUTO_OFF_POPUP_BODY),
                                    UiTheme::accentColor(tft), I18n::t(StringId::OK));
        // Vollbild-Overlay wie jeder andere Info-Screen - siehe die
        // gleichartigen Aufrufe weiter unten (Menue, Wetter-Info, etc.).
        RadarScreen::invalidatePanel();
        drawHeader();
        updateStatusLine();
        forceRedraw = true;
    }

    // Datumsabhaengige Gruss-Screens: billige Pruefung hoechstens 1x pro
    // Sekunde, nur bei eingeschaltetem Bildschirm.
    {
        static uint32_t lastSeasonalCheckMs = 0;
        if (!screenDimmed && !screensaverShowing && nowMs - lastSeasonalCheckMs >= 1000) {
            lastSeasonalCheckMs = nowMs;
            if (SeasonalScreen::checkAndShow(tft)) {
                lastInteractionMs = millis();
                RadarScreen::invalidatePanel();
                drawHeader();
                updateStatusLine();
                forceRedraw = true;
            }
        }
    }

    if (!screensaverShowing) {
        if (nowMs - lastSweepMs >= SWEEP_TICK_MS) {
            uint32_t deltaMs = nowMs - lastSweepMs;
            lastSweepMs = nowMs;
            // Performance-Auto-Tuning (perf_tuner.h) - deltaMs ist hier
            // bereits vorhanden (Ziel: SWEEP_TICK_MS=80ms), ein deutlich
            // groesserer Wert zeigt einen haengenden Hauptloop (z.B. durch
            // einen schweren render()-Durchlauf) an, dient als einfacher
            // "Framerate"-Proxy ohne eigene Mess-Infrastruktur. update()
            // ist intern selbst gedrosselt (~alle 2s), kann also bedenkenlos
            // bei jedem Tick aufgerufen werden.
            PerfTuner::recordFrameMs(deltaMs);
            PerfTuner::update();
            RadarScreen::tick(tft, CONTENT_TOP, deltaMs);
            updateEmergencyBanner(nowMs);
        }

        if (nowMs - lastStatusLineMs >= STATUS_LINE_UPDATE_MS) {
            lastStatusLineMs = nowMs;
            updateStatusLine();
            updateNightDimming();
            updateAutoBrightnessBacklight();
        }
    }

    uint8_t timeoutMin = SettingsStore::screenTimeoutMinutes();
    if (!screenDimmed && timeoutMin > 0) {
        uint32_t timeoutMs = (uint32_t)timeoutMin * 60000UL;
        if (nowMs - lastInteractionMs >= timeoutMs) {
            // "Was war das gerade?"-Schnappschuss (Alex' Auftrag) - GENAU
            // beim Eintritt in den Dimm-/Ruhezustand eingefroren, bevor der
            // Bildschirm ueberhaupt dunkel wird. Gilt fuer BEIDE Faelle
            // (Ruhebildschirm UND einfaches Komplett-Dunkel) - abgerufen
            // wird der Schnappschuss zwar aktuell nur im Ruhebildschirm
            // (siehe screensaverRecallRect-Tap-Abfrage), die Erfassung hier
            // kostet aber nichts Zusaetzliches und bleibt so unabhaengig
            // vom jeweils aktiven Dimm-Modus konsistent.
            AircraftTable::lock();
            Aircraft* snapshotTable = AircraftTable::raw();
            lastKnownNearestValid = snapshotTable[0].valid;
            if (lastKnownNearestValid) {
                const char* snapLabel = snapshotTable[0].callsign[0] ? snapshotTable[0].callsign : snapshotTable[0].hex;
                strncpy(lastKnownNearestCallsign, snapLabel, sizeof(lastKnownNearestCallsign) - 1);
                lastKnownNearestCallsign[sizeof(lastKnownNearestCallsign) - 1] = 0;
                strncpy(lastKnownNearestType, snapshotTable[0].typeCode[0] ? snapshotTable[0].typeCode : I18n::t(StringId::DETAIL_UNKNOWN),
                        sizeof(lastKnownNearestType) - 1);
                lastKnownNearestType[sizeof(lastKnownNearestType) - 1] = 0;
                lastKnownNearestDistanceKm = snapshotTable[0].distanceKm;
            }
            AircraftTable::unlock();

            if (SettingsStore::screensaverEnabled()) {
                // Ruhebildschirm statt komplett dunkel (Menue > System >
                // Ruhebildschirm, AUS per Default) - gedimmter
                // Sternenhimmel mit grosser Uhrzeit statt des Backlights
                // ganz aus, fuer alle, die trotz Inaktivitaets-Timeout noch
                // etwas auf dem Display sehen wollen.
                screensaverShowing = true;
                ledcWrite(BACKLIGHT_PWM_CHANNEL, screensaverBacklightPwm());
                tft.fillScreen(TFT_BLACK);
                MenuStars::reset();
                ScreensaverRain::reset();
                ScreensaverSnow::reset();
                drawScreensaverLogo();
                drawScreensaverVersion();
                lastScreensaverTimeText = "";
                lastScreensaverDateText = "";
                lastScreensaverAircraftText = "";
                lastScreensaverThemeIndex = SettingsStore::radarThemeIndex();
                lastScreensaverClockMs = 0; // sofortiges erstes Zeichnen erzwingen
            } else {
                // Bewusst ganz aus (0) statt nur gedimmt - fuer den
                // Bildschirm-Timeout (Menue > System > Timeout). Dimmen
                // uebernimmt bereits der separate Nachtmodus
                // (updateNightDimming()); der Inaktivitaets-Timeout soll das
                // Display wirklich abschalten, z.B. fuer Plane-Spotter, die nur
                // das Flugbuch mitlaufen lassen wollen, ohne den Screen zu
                // brauchen. Ein Antippen weckt ihn ueber den screenDimmed-Zweig
                // oben wieder auf die eingestellte Helligkeit (bzw. Nachtmodus-
                // Helligkeit, falls gerade Nachtstunden sind).
                ledcWrite(BACKLIGHT_PWM_CHANNEL, 0);
            }
            screenDimmed = true;
        }
    }

    if (screenDimmed && screensaverShowing) {
        // Reihenfolge bewusst: erst Logo/Uhrzeit/Datum, dann Sterne, Regen
        // ZULETZT - der Regen soll als oberste Ebene sichtbar ueber allem
        // anderen herfallen (Alex' Wunsch), statt sich davor zu verstecken.
        // Logo+Versionsnummer werden dafuer jetzt zusaetzlich einmal pro
        // Sekunde neu gezeichnet (huckepack auf demselben 1s-Takt wie die
        // Uhrzeit) - heilt kleine Erosion, die ein darueberfallender
        // Tropfen beim Loeschen seiner eigenen Vorgaengerposition sonst
        // dauerhaft ins Logo reissen wuerde (Logo wurde bisher nur EINMAL
        // beim Betreten gezeichnet). Die Uhrzeit/das Datum bleiben bewusst
        // bei ihrer bestehenden "nur bei tatsaechlicher Textaenderung neu
        // zeichnen"-Logik (siehe drawScreensaverClock()) - ein Redraw bei
        // JEDEM Tick wuerde das dort gezielt behobene Flacker-Problem
        // wieder zurueckbringen; ein vom Regen kurzzeitig ueberschriebenes
        // Pixel in der Uhrzeit heilt spaetestens bei der naechsten
        // tatsaechlichen Textaenderung von selbst.
        if (nowMs - lastScreensaverClockMs >= 1000) {
            lastScreensaverClockMs = nowMs;
            // Farbschema-Wechsel (z.B. per Web-Fernsteuerung, siehe
            // lastRenderedThemeIndex-Kommentar weiter oben) auf Uhrzeit/
            // Datum/naechstes-Flugzeug nachziehen: deren Redraw ist auf eine
            // reine TEXTaenderung gegated (Anti-Flacker-Cache), eine reine
            // Farbaenderung wuerde dort sonst nie erkannt. Die drei Caches
            // hier einfach ungueltig machen (leerer String) - die
            // bestehende Diff-Logik in den jeweiligen Funktionen zeichnet
            // dadurch im SELBEN Tick automatisch in der neuen Farbe neu,
            // kein zusaetzlicher paralleler Zeichenaufruf noetig.
            uint8_t screensaverThemeIdxNow = SettingsStore::radarThemeIndex();
            if (screensaverThemeIdxNow != lastScreensaverThemeIndex) {
                lastScreensaverThemeIndex = screensaverThemeIdxNow;
                lastScreensaverTimeText = "";
                lastScreensaverDateText = "";
                lastScreensaverAircraftText = "";
            }
            drawScreensaverLogo();
            drawScreensaverVersion();
            drawScreensaverClock();
            // "Was war das gerade?"-Rueckblick (Alex' Auftrag) - waehrend
            // der Anzeigedauer wird drawScreensaverNearestAircraft() NICHT
            // aufgerufen (sonst wuerde sie die Recall-Zeile schon beim
            // naechsten 1s-Tick wieder ueberschreiben, siehe deren eigene
            // Diff-Logik). Nach Ablauf einmalig mit erzwungenem Mismatch
            // (siehe showNearestRecall()-Kommentar) aufgerufen, danach
            // wieder ganz normal bei jedem Tick.
            if (nearestRecallShownUntilMs > 0) {
                if (nowMs >= nearestRecallShownUntilMs) {
                    nearestRecallShownUntilMs = 0;
                    drawScreensaverNearestAircraft();
                }
            } else {
                drawScreensaverNearestAircraft();
            }
        }
        MenuStars::update(tft);
        ScreensaverRain::update(tft);
        ScreensaverSnow::update(tft);
    }
}