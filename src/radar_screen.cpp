#include "radar_screen.h"
#include "config.h"
#include "aircraft.h"
#include "aircraft_table.h"
#include "airline_lookup.h"
#include "aircraft_details.h"
#include "previously_seen.h"
#include "radar_math.h"
#include "units.h"
#include "settings_store.h"
#include "led_alert.h"
#include "speaker_alert.h"
#include "ntfy_push.h"
#include "ota_update.h"
#include "location_manager.h"
#include "sun_times.h"
#include "world_map.h"
#include "airline_filter.h"
#include "aircraft_watchlist.h"
#include "squawk_watchlist.h"
#include "type_watchlist.h"
#include "watchlist_alert.h"
#include "hex_country.h"
#include "daily_sightings.h"
#include "perf_tuner.h"
#include "aircraft_watchlist_screen.h"
#include "squawk_watchlist_screen.h"
#include "airline_filter_screen.h"
#include "i18n.h"
#include "touch_input.h"
#include "menu_stars.h"
#include "menu_screen.h"
#include "live_traffic_screen.h"
#include "location_presets_screen.h"
#include "weather.h"
#include "ui_theme.h"
#include <qrcode.h>
#include <math.h>
#include <time.h>
#include <cctype>

namespace RadarScreen {

namespace {
    struct Rect {
        int16_t x, y, w, h;
        bool contains(int16_t px, int16_t py) const {
            return px >= x && px < x + w && py >= y && py < y + h;
        }
    };

    struct Layout {
        int16_t cx, cy, radius;
        Rect rangeBtn;
        int16_t infoTop;
    };

    constexpr int16_t INFO_BAR_H = 64;
    // Zusaetzliche Hoehe fuer die zweite Legenden-Zeile (Bodenfahrzeug-
    // Marker-Erklaerung), nur reserviert, wenn Bodenfahrzeuge tatsaechlich
    // angezeigt werden (SettingsStore::hideGroundVehicles() == false) -
    // ansonsten bleibt die Infoleiste genau so hoch wie bisher und der
    // Radarkreis behaelt seine gewohnte Groesse.
    constexpr int16_t INFO_BAR_GROUND_ROW_H = 18;

    // Zusaetzliche Zeile fuer die rohe GPS-Position (Paul/pronti99's
    // GitHub-Discussion-Wunsch #6) - nur reserviert, wenn tatsaechlich ein
    // externes GPS-Modul aktiv ist UND einen Fix hat (dieselbe Bedingung
    // wie drawGpsPositionRow() unten in drawLegend()), analog zur bereits
    // bestehenden INFO_BAR_GROUND_ROW_H-Erweiterung fuer die Bodenfahrzeug-
    // Legende - ohne aktives GPS bleibt die Infoleiste genau so hoch wie
    // bisher.
    constexpr int16_t INFO_BAR_GPS_ROW_H = 18;

    bool gpsPositionRowVisible() {
        return LocationManager::isGpsEnabled() && LocationManager::hasGpsFix();
    }

    int16_t infoBarHeight() {
        int16_t h = SettingsStore::hideGroundVehicles() ? INFO_BAR_H : (int16_t)(INFO_BAR_H + INFO_BAR_GROUND_ROW_H);
        if (gpsPositionRowVisible()) h = (int16_t)(h + INFO_BAR_GPS_ROW_H);
        return h;
    }

    Layout computeLayout(int16_t top) {
        Layout L;
        L.infoTop = Config::SCREEN_HEIGHT - infoBarHeight();
        // BUGFIX (Alex' Meldung: farbige Rufzeichen-Reste blieben knapp
        // UNTER der Kopfzeile stehen, sichtbar bis zu mehreren Sekunden,
        // selbst nach dem contentTop-Clear-Fix im Detail-Panel). Ursache
        // per TFT_eSPI-Quellcode bestaetigt (TFT_eSPI.cpp::setFreeFont()/
        // drawString(), BC_DATUM-Zweig): Bei einem GFX-Freefont wird die
        // Zeilenhoehe fuer die vertikale Textverankerung NICHT aus der
        // Hoehe des tatsaechlich gezeichneten Zeichens berechnet, sondern
        // aus glyph_ab/glyph_bb - dem groessten Ascent/Descent-Wert UEBER
        // ALLE Glyphen des kompletten Fonts (einmalig bei setFreeFont()
        // ermittelt). Unser Font (ui_font.h, deckt U+0020-U+015F fuer alle
        // 8 Sprachen ab) hat glyph_ab=12/glyph_bb=3 (worst-case durch
        // hohe Akzent-Glyphen wie Ğ/İ) - macht 15px reservierte Hoehe,
        // deutlich mehr als die ~8px, die ein reines Grossbuchstaben-
        // Rufzeichen wie "DEUAD" eigentlich braucht. Der bisherige
        // TOP_LABEL_MARGIN=10 ging faelschlich von einer Hoehe nahe der
        // sichtbaren Zeichenhoehe aus - das Rufzeichen-Label (BC_DATUM,
        // Anker bei y=Markerposition-8) reichte dadurch real bis zu 7px
        // UEBER "top" hinaus in den Kopfzeilenbereich, wo es kein
        // render()/tick()-Pfad je mitloescht (weder der normale
        // Sweep-Vollclear noch das Detail-Panel raeumen jemals y<top auf -
        // das ist bewusst alleiniges Terrain der Kopfzeile). Jetzt auf 20
        // erhoeht (>= 17 rechnerisch noetig, plus Sicherheitspuffer), damit
        // JEDES Rufzeichen-Label - unabhaengig von Zeichen, Marker-Position
        // am Kreisrand, und ob das Detail-Panel offen ist oder nicht -
        // immer vollstaendig unterhalb von "top" bleibt und nie mehr in die
        // Kopfzeile hineinreicht.
        constexpr int16_t TOP_LABEL_MARGIN = 20;
        int16_t maxRadiusByWidth = Config::SCREEN_WIDTH / 2 - 6;
        int16_t maxRadiusByHeight = (L.infoTop - top - TOP_LABEL_MARGIN) / 2 - 6;
        L.radius = min(maxRadiusByWidth, maxRadiusByHeight);
        L.cx = Config::SCREEN_WIDTH / 2;
        L.cy = top + L.radius + 6 + TOP_LABEL_MARGIN;
        L.rangeBtn = {(int16_t)(Config::SCREEN_WIDTH - 70), (int16_t)(L.infoTop + 4), 62, 22};
        return L;
    }

    // +22px gegenueber frueher (264) fuer die neue Route-Zeile (siehe
    // drawDetailPanel()) - beeinflusst NUR die Groesse des Detail-Panel-
    // Overlays, nicht das normale Radar-Layout (computeLayout() oben
    // richtet sich ausschliesslich nach infoBarHeight(), nicht nach
    // DETAIL_PANEL_H).
    constexpr int16_t DETAIL_PANEL_H = 286;

    // Flugzeugtyp-Silhouette nach ICAO-Typcode - Deklaration bewusst hier
    // vorgezogen (die eigentliche Zuordnungstabelle/classifyTypeSilhouette()
    // stehen weiter unten bei isHeavyCategory()), da HitPoint (gleich
    // darunter) diesen Typ bereits als Feld braucht.
    enum class TypeSilhouette { Unknown, Airliner, PrivateJet, Turboprop };

    struct HitPoint {
        int16_t x, y;
        bool valid;
        char hex[7];
        char callsign[9];
        uint16_t color;
        float headingDeg;
        float distanceKm;
        bool isEmergency;
        bool isWatched;
        // Militaer-/Behoerdenflug-Erkennung (isMilitaryGovSquawk()) bzw.
        // Rufzeichen-Praefix (isNotableCallsign()) - oranger Ring, siehe
        // tick()-Redraw-Block unten (gleiches Fortlauf-Prinzip wie
        // isEmergency/isWatched, sonst wuerde der Ring nur einen einzigen
        // render()-Aufruf lang sichtbar bleiben und dann durch den
        // naechsten tick()-Sweep-Restore wieder verschwinden).
        bool isNotable;
        bool isGroundVehicle;
        bool isRotorcraft;
        bool isHeavy;
        // Nur relevant, wenn keiner der drei Faelle oben zutrifft (siehe
        // drawTypedMarker()) - Flugzeugtyp-Silhouette aus dem ICAO-Typcode.
        TypeSilhouette typeSilhouette;
        // Steig-/Sinkflug-Trend (Alex' Wunsch) - +1 Steigflug (>+300ft/min),
        // -1 Sinkflug (<-300ft/min), 0 dazwischen/keine Vertikalrate
        // gemeldet (Aircraft::vertRateFtMin defaultet ohnehin auf 0, faellt
        // damit automatisch in den "kein Pfeil"-Fall). Siehe
        // computeVertTrend()/drawVertTrendArrow() unten.
        int8_t vertTrend;
        // Fuer den CRT-Phosphor-Effekt (siehe crtPhosphorColor() unten) -
        // bearingDeg wird fuer die Sweep-Treffer-Erkennung in tick()
        // gebraucht, crtFadeEligible ist jetzt fuer JEDE Kategorie true
        // (frueher nur fuer niedrig fliegende, gruene Flugzeuge). baseColor
        // ist die kategorie-eigene, UNGEFAEDETE Farbe (Gruen/Gelb/Rot/Blau) -
        // tick() braucht sie als Fade-Ziel, da "color" zwischenzeitlich
        // bereits eine gefaedete Zwischenfarbe enthalten kann.
        float bearingDeg;
        bool crtFadeEligible;
        uint16_t baseColor;
        // Fuer den Offline-/Stale-Data-Modus (siehe tick()-Redraw-Block
        // unten) - derselbe "letzten bekannten Wert merken"-Zeitstempel wie
        // Aircraft::lastSeenMs (aircraft.h), hier zusaetzlich in hitPoints[]
        // gespiegelt, damit tick() ihn auch dann noch lesen kann, wenn
        // render() (und damit ein frischer AircraftTable-Zugriff) wegen
        // eines fehlgeschlagenen ADS-B-Abrufs gerade gar nicht mehr laeuft.
        uint32_t lastSeenMs;
        // Zuletzt tatsaechlich gezeichneter Label-Text (Rufzeichen, ggf. mit
        // angehaengter "vor Xs"-Sekundenzahl waehrend des Offline-/Stale-
        // Data-Modus) - noetig, um bei einer Aenderung (z.B. "42s" ->
        // "43s", unterschiedliche Textbreite) den ALTEN Text an derselben
        // Stelle sauber schwarz zu uebermalen, bevor der neue gezeichnet
        // wird (siehe tick()-Redraw-Block unten). Leer = noch nichts
        // gezeichnet (frisch aus render() uebernommen).
        char staleLabelCache[20];
        // Circle-Crossing-Puls (siehe Aircraft::ringCrossedAtMs) - aus
        // AircraftTable::raw() uebernommen, damit tick() (laeuft viel
        // haeufiger als render()) die 1-2s-Pulsdauer rein zeitbasiert
        // auswerten kann, ohne selbst auf die AircraftTable zuzugreifen.
        // pulseDrawn merkt sich, ob der weisse Ring GERADE sichtbar auf dem
        // Schirm steht, damit tick() ihn beim Ablaufen der Pulsdauer gezielt
        // wieder schwarz uebermalen kann (sonst bliebe ein Ring-Rest
        // stehen) - gleiches Prinzip wie staleLabelCache oben.
        uint32_t ringCrossedAtMs;
        bool pulseDrawn;
    };
    constexpr uint8_t MAX_HIT_POINTS = Config::MAX_TRACKED_AIRCRAFT;
    HitPoint hitPoints[MAX_HIT_POINTS];

    // Phosphor-Nachleucht-Zustand fuer den CRT-Phosphor-Effekt, hex-basiert
    // statt ueber den hitPoints-Index verknuepft - der Index aendert sich bei
    // jedem render() durch die entfernungsbasierte Neusortierung in
    // AircraftTable::postFetchUpdate(), ein Flugzeug muesste sonst bei jeder
    // Neusortierung seinen Nachleucht-Fortschritt verlieren. Laeuft
    // kontinuierlich im Hintergrund mit (unabhaengig vom aktiven
    // Farbschema), damit beim Umschalten mitten im Betrieb sofort ein
    // konsistenter Zustand vorliegt - siehe render()/tick().
    struct PhosphorEntry {
        char hex[7] = {0};
        bool used = false;
        bool seenThisRender = false;
        bool everSwept = false;
        uint32_t lastSweptMs = 0;
    };
    PhosphorEntry phosphorEntries[MAX_HIT_POINTS];

    PhosphorEntry* findOrCreatePhosphor(const char* hex) {
        for (uint8_t i = 0; i < MAX_HIT_POINTS; i++) {
            if (phosphorEntries[i].used && strcmp(phosphorEntries[i].hex, hex) == 0) {
                return &phosphorEntries[i];
            }
        }
        for (uint8_t i = 0; i < MAX_HIT_POINTS; i++) {
            if (!phosphorEntries[i].used) {
                phosphorEntries[i] = PhosphorEntry{};
                phosphorEntries[i].used = true;
                strncpy(phosphorEntries[i].hex, hex, sizeof(phosphorEntries[i].hex) - 1);
                return &phosphorEntries[i];
            }
        }
        return nullptr; // sollte nie vorkommen, gleiche Kapazitaet wie hitPoints[]
    }

    char selectedHex[7] = {0};

    // Zustand fuer die neue "Ereignis-Ecke" unten rechts (siehe
    // drawEventCorner()/render() weiter unten) - waehrend des periodischen
    // Aircraft-Scans in render() (nicht bei jedem 80ms-Tick, siehe
    // Kommentar dort) neu ermittelt, danach von tick()/render() gleichermassen
    // zum Zeichnen gelesen (gleiches Persistenz-Prinzip wie hitPoints[]).
    struct EventCornerState {
        bool squawkWatchActive = false;
        bool callsignWatchActive = false;
        bool airlineFilterActive = false;
        // Nur EIN Rufzeichen/Airline-Kuerzel gespeichert (das zuletzt in
        // dieser render()-Runde gefundene) - bei mehreren gleichzeitigen
        // Treffern desselben Ereignistyps reicht ein Beispielwert fuer die
        // kleine Eckenanzeige voellig aus, ein Zaehler waere hier
        // ueberdimensioniert.
        char watchlistCallsign[9] = {0};
        char airlinePrefix[4] = {0};
    };
    EventCornerState eventCorner;

    // Zeigt "Leerer Himmel"-Zeile gerade einen Filter-Hinweis an (siehe
    // render())? Von handleTap() geprueft, um die Zeile nur dann antippbar
    // zu machen und direkt ins "Anzeigefilter"-Menue springen zu lassen -
    // sonst wuerde ein Tap auf die normale "Leerer Himmel"-Zeile (ohne
    // aktiven Filter) unerwartet das Menue oeffnen.
    bool infoTextHasFilterHint = false;

    uint32_t lastEmptyTapMs = 0;
    int16_t lastEmptyTapX = -1000;
    int16_t lastEmptyTapY = -1000;
    constexpr uint32_t DOUBLE_TAP_MS = 400;
    constexpr int16_t DOUBLE_TAP_RADIUS = 25;

    bool ledBlinkOn = true;

    // "Leerer Himmel"-Timer: merkt sich, wann zuletzt mindestens ein
    // Flugzeug sichtbar war (nach allen Filtern) - namespace-weit statt
    // lokal in render(), da tick() (siehe dort) den Wert bei jedem Tick
    // (alle 80ms) braucht, um den Sekundenzaehler fluessig hochzuzaehlen,
    // statt nur alle paar Sekunden bei einem render()-Aufruf.
    uint32_t lastAircraftSeenMs = millis();

    // Laufschrift fuer die Info-Zeile unten (Tap-Hinweis bzw. "Leerer
    // Himmel"-Timer) - gleiches Grundprinzip wie der Naechster-Flughafen-
    // Text in location_presets_screen.cpp (bewusst dupliziert, kein
    // gemeinsames Modul, siehe CLAUDE.md-Konvention "jeder Screen
    // unabhaengig lauffaehig"). Wird bei jedem tick()-Aufruf (alle 80ms)
    // statt nur bei Aenderung neu gezeichnet, damit der Text fluessig und
    // endlos durchlaeuft.
    struct InfoMarquee {
        String text;
        String ring;          // text + Luecke, doppelt aneinandergehaengt
        bool needsScroll = false;
        int32_t charOffset = 0;
        uint32_t lastStepMs = 0;
        // Roter Abschnitt innerhalb von "text" (z.B. das Wort "Hinweis" im
        // Filter-Hinweis, siehe RADAR_FILTER_HINT_WORD) - redLen<=0 heisst
        // "kein roter Abschnitt, ganze Zeile normalfarbig" (bisheriges
        // Verhalten). Position statt nur Laenge, da das rote Wort NICHT
        // zwingend am Zeilenanfang steht (z.B. nach "X Flugzeuge - ...").
        int32_t redStart = 0;
        int32_t redLen = 0;
    };
    InfoMarquee infoMarquee;

    enum class InfoMsgKind { None, TapForDetails, EmptySky, Offline };
    InfoMsgKind infoMarqueeKind = InfoMsgKind::None;

    constexpr uint32_t INFO_MARQUEE_STEP_MS = 200; // alle 200ms ein Zeichen weiter

    // Baut Text + Ring-Puffer neu auf und setzt den Scroll-Fortschritt
    // zurueck - nur aufrufen, wenn sich die ART der Nachricht aendert
    // (Tap-Hinweis <-> Leerer-Himmel-Timer), siehe updateInfoMarqueeText()
    // fuer den Fall, dass sich nur der Sekundenwert aendert. redStart/
    // redLen: siehe InfoMarquee oben, Default 0/0 = keine Rotfaerbung.
    void setupInfoMarquee(TFT_eSPI& tft, const String& text, int16_t viewportW,
                           int32_t redStart = 0, int32_t redLen = 0) {
        tft.setTextSize(1);
        infoMarquee.text = text;
        infoMarquee.needsScroll = tft.textWidth(text) > viewportW;
        String withGap = text + "   "; // 3 Leerzeichen Luecke vor der Wiederholung
        infoMarquee.ring = withGap + withGap;
        infoMarquee.charOffset = 0;
        infoMarquee.lastStepMs = millis();
        infoMarquee.redStart = redStart;
        infoMarquee.redLen = redLen;
    }

    // Aktualisiert nur den angezeigten Text (z.B. weil die Sekundenzahl des
    // "Leerer Himmel"-Timers weitergezaehlt hat), OHNE den Scroll-
    // Fortschritt zurueckzusetzen - so laeuft die Laufschrift trotz des
    // sich staendig aendernden Zaehlers fluessig weiter, statt bei jedem
    // Tick neu am Anfang zu beginnen. needsScroll wird trotzdem bei JEDEM
    // Aufruf neu bestimmt (nicht nur einmalig in setupInfoMarquee) - sonst
    // blieb der "Leerer Himmel"-Timer dauerhaft ohne Scrollen stehen, weil
    // der allererste Text ("...seit 0s") noch kurz genug war und die
    // Laufschrift-Funktion spaeter (z.B. bei "...seit 5min") nie erneut
    // geprueft hat, ob der inzwischen laengere Text nun doch scrollen muss.
    void updateInfoMarqueeText(TFT_eSPI& tft, const String& text, int16_t viewportW,
                                int32_t redStart = 0, int32_t redLen = 0) {
        tft.setTextSize(1);
        infoMarquee.text = text;
        infoMarquee.needsScroll = tft.textWidth(text) > viewportW;
        String withGap = text + "   ";
        infoMarquee.ring = withGap + withGap;
        infoMarquee.redStart = redStart;
        infoMarquee.redLen = redLen;
    }

    // Liefert den laengsten Ausschnitt ab startIdx, der noch in maxWidth
    // passt - OHNE "..." anzuhaengen.
    String infoMarqueeWindow(TFT_eSPI& tft, const String& src, int32_t startIdx, int16_t maxWidth) {
        String s = src.substring(startIdx);
        while (s.length() > 1 && tft.textWidth(s) > maxWidth) {
            s.remove(s.length() - 1);
        }
        return s;
    }

    // Zeichnet einen (Teil-)Text der Info-Zeile in nach Rot/Normal
    // getrennten Abschnitten - "display" ist der gerade sichtbare String
    // (entweder infoMarquee.text komplett, oder das aktuelle Scroll-
    // Fenster daraus), "baseOffset" die Position des ersten Zeichens von
    // "display" innerhalb des periodischen Textes (0 im Nicht-Scroll-Fall,
    // infoMarquee.charOffset beim Scrollen) und "periodLen" die Laenge
    // einer vollen Wiederholung (text.length() bzw. text.length()+3 fuer
    // die Luecke). Ohne roten Abschnitt (redLen<=0) einfach alles normal.
    void printColoredSegment(TFT_eSPI& tft, const String& display, int32_t baseOffset,
                              int32_t periodLen) {
        if (infoMarquee.redLen <= 0 || periodLen <= 0) {
            tft.setTextColor(TFT_WHITE, TFT_BLACK);
            tft.print(display);
            return;
        }

        int32_t n = (int32_t)display.length();
        int32_t i = 0;
        while (i < n) {
            int32_t g = (baseOffset + i) % periodLen;
            bool red = g >= infoMarquee.redStart && g < infoMarquee.redStart + infoMarquee.redLen;
            int32_t j = i;
            while (j < n) {
                int32_t gg = (baseOffset + j) % periodLen;
                bool r = gg >= infoMarquee.redStart && gg < infoMarquee.redStart + infoMarquee.redLen;
                if (r != red) break;
                j++;
            }
            tft.setTextColor(red ? TFT_RED : TFT_WHITE, TFT_BLACK);
            tft.print(display.substring(i, j));
            i = j;
        }
    }

    // Zeichnet die Info-Zeile neu - wenn der Text nicht scrollen muss, wird
    // er einfach normal (fest) angezeigt.
    void drawInfoMarquee(TFT_eSPI& tft, int16_t x, int16_t y, int16_t w) {
        if (infoMarquee.text.length() == 0) return;

        constexpr int16_t CLEAR_TOP = 16;
        constexpr int16_t CLEAR_H = 20;
        tft.fillRect(x, y - CLEAR_TOP, w, CLEAR_H, TFT_BLACK);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.setTextSize(1);
        tft.setCursor(x, y);

        if (!infoMarquee.needsScroll) {
            printColoredSegment(tft, infoMarquee.text, 0, (int32_t)infoMarquee.text.length());
            return;
        }

        uint32_t now = millis();
        if (now - infoMarquee.lastStepMs >= INFO_MARQUEE_STEP_MS) {
            infoMarquee.lastStepMs = now;
            infoMarquee.charOffset++;
            // Zurueck an den Anfang, sobald der erste (nicht doppelte)
            // Text+Luecke-Block durchgelaufen ist - so entsteht die
            // Endlosschleife.
            int32_t singleLen = (int32_t)infoMarquee.text.length() + 3;
            if (infoMarquee.charOffset >= singleLen) infoMarquee.charOffset = 0;
        }

        String window = infoMarqueeWindow(tft, infoMarquee.ring, infoMarquee.charOffset, w);
        printColoredSegment(tft, window, infoMarquee.charOffset, (int32_t)infoMarquee.text.length() + 3);
    }

    bool isEmergencySquawk(const char* squawk) {
        if (!squawk[0]) return false;
        for (uint8_t i = 0; i < Config::EMERGENCY_SQUAWK_COUNT; i++) {
            if (strcmp(squawk, Config::EMERGENCY_SQUAWKS[i]) == 0) return true;
        }
        return false;
    }

    // Gemeinsame "wird dieses Flugzeug gerade tatsaechlich auf dem Radar
    // gezeichnet"-Pruefung - von render() (Zeichnen, siehe dort) UND
    // updateProximityAlert() (einfacher/intelligenter Naeherungsalarm)
    // genutzt, damit die LED nur noch auf Flugzeuge reagiert, die auch
    // wirklich sichtbar waeren (Alex' Meldung: der Alarm ignorierte bisher
    // sowohl die eingestellte Radar-Reichweite als auch alle drei
    // Anzeigefilter, weil er unabhaengig von render() direkt die rohe
    // AircraftTable scannte). Bewusst OHNE den Airline-Filter-Check - der
    // hat in render() einen zusaetzlichen Seiteneffekt (Ereignis-Ecke-
    // Praefix merken), deshalb bleibt er dort als eigener Schritt stehen;
    // updateProximityAlert() ruft AirlineFilter::isHidden() separat mit auf
    // (siehe dort). Notfall-Squawk und Watchlist-Treffer nutzen diese
    // Funktion bewusst NICHT - die sollen wie bisher immer erkannt werden,
    // auch ausserhalb der Reichweite oder hinter einem aktiven Filter.
    // Vorwaertsdeklarationen - beide Funktionen sind erst weiter unten in
    // dieser Datei vollstaendig definiert (isMilitaryGovSquawk() bei der
    // Militaer-/Behoerdenflug-Erkennung, isHeavyCategory() bei der
    // Marker-Groessen-Logik), werden aber hier schon fuer
    // isInterestingAircraft() gebraucht.
    bool isMilitaryGovSquawk(const char* squawk);
    bool isHeavyCategory(const char* category);

    // Filter "Nur Interessantes" (Alex' Wunsch) - reiner ODER-Verbund
    // bereits bestehender Erkennungen, KEINE neue Datenerkennung:
    // Militaer-/Behoerdenflug (isMilitaryGovSquawk(), respektiert denselben
    // An/Aus-Schalter wie ueberall sonst im Projekt), Notfall-Squawk
    // (isEmergencySquawk(), ebenso), ein Treffer auf irgendeiner der vier
    // Watchlists (WatchlistAlert::isHit() - Callsign/Squawk/Typ/Route,
    // kein eigener Schalter noetig, die Listen sind immer aktiv), oder
    // "Heavy" (ADS-B-Emitter-Kategorie "A5", isHeavyCategory() - das ist
    // die einzige im Projekt bereits vorhandene "Heavy"/Wake-Turbulence-
    // artige Kennzeichnung; ein separates, echtes Wake-Turbulence-Feld
    // liefert adsb.lol nicht, daher wird ausdruecklich NICHTS Neues dafuer
    // erfunden).
    bool isInterestingAircraft(const Aircraft& a) {
        bool military = SettingsStore::militarySquawkDetectionEnabled() && isMilitaryGovSquawk(a.squawk);
        bool emergency = SettingsStore::emergencyAlertEnabled() && isEmergencySquawk(a.squawk);
        bool watched = WatchlistAlert::isHit(a);
        bool heavy = isHeavyCategory(a.category);
        return military || emergency || watched || heavy;
    }

    bool isAircraftVisibleOnRadar(const Aircraft& a, float rangeKm) {
        if (a.distanceKm > rangeKm * 1.05f) return false;
        if (SettingsStore::hideGroundVehicles() && a.category[0] == 'C') return false;
        if (SettingsStore::onlyHelicopters() && !(a.category[0] == 'A' && a.category[1] == '7')) return false;
        if (SettingsStore::onlyLowAltitude() &&
            (a.category[0] == 'C' || a.altBaroFt >= Config::COLOR_LOW_ALT_THRESHOLD_FT)) return false;
        if (SettingsStore::onlyInteresting() && !isInterestingAircraft(a)) return false;
        // Nullhoehe/-geschwindigkeit ausblenden (GitHub-Discussion #15) -
        // deckt sowohl stehende/geparkte Maschinen am Boden als auch
        // Bodenstationen ab, unabhaengig von der Emitter-Kategorie.
        if (SettingsStore::hideZeroAltSpeed() && (a.altBaroFt == 0 || a.groundSpeedKt == 0)) return false;
        return true;
    }

    // "Auffaellige Flugzeuge" (oranger Ring) - fuer Militaer-/Regierungs-
    // Rufzeichen-Praefixe gedacht. Bleibt aktuell IMMER false: es gibt
    // nirgends im Projekt eine Config::NOTABLE_CALLSIGN_PREFIXES-Liste -
    // dieses Feature wurde nie tatsaechlich spezifiziert/geliefert (mehrfach
    // in verschiedenen Aenderungswuenschen referenziert, aber die
    // eigentliche Praefixliste kam nie an). "Heavy"-Flugzeuge (ADS-B-
    // Emitter-Kategorie "A5", siehe isHeavyCategory() unten) bekommen bereits
    // eine groessere/fettere Version ihrer Typ-Silhouette (siehe
    // drawTypedMarker()) und sind NICHT von diesem Ring betroffen. Sobald
    // eine echte Praefixliste geliefert wird, hier
    // den Vergleich analog zu isEmergencySquawk() ergaenzen.
    bool isNotableCallsign(const char* callsign) {
        (void)callsign;
        return false;
    }

    // "Militaer-/Behoerdenflug-Erkennung" (SettingsStore::
    // militarySquawkDetectionEnabled(), Menue > System > Radar-Darstellung,
    // AUS per Default) - Bereiche recherchiert (WebSearch, siehe Chat-
    // Verlauf) primaer aus der oeffentlich einsehbaren Wikipedia-Seite
    // "List of transponder codes" sowie einschlaegigen Flugsicherungs-/
    // Hobbyisten-Quellen. AUSDRUECKLICH Best-Effort, NICHT offiziell/
    // vollstaendig/weltweit gueltig - stark US-/NORAD-lastig, da dort am
    // besten oeffentlich dokumentiert:
    //   4400-4477: USA - SR-71/U-2/B-57/Hoehenfluege >FL600, NORAD/ADIZ,
    //              Bundes-Strafverfolgungsbehoerden (FAA Order JO 7110.67)
    //   5000:      NORAD (USA/Kanada) bzw. Australien - militaerische
    //              Einsaetze
    //   5400:      NORAD (USA/Kanada)
    //   6000:      Australien - Militaerfluege im Luftraum G
    //   6100:      NORAD (USA/Kanada)
    //   6400:      NORAD (USA/Kanada)
    //   7501-7577: USA - reserviert fuer die Continental NORAD Region (CONR)
    // Bewusst NICHT enthalten: 7500/7600/7700 (echte Notfall-Squawks, siehe
    // Config::EMERGENCY_SQUAWKS/isEmergencySquawk() oben) - beide Bereiche
    // ueberschneiden sich nicht. Der Hilfetext (MILITARY_SQUAWK_INFO_BODY)
    // kommuniziert die Best-Effort-Natur explizit an den Nutzer.
    struct SquawkRange { uint16_t lo, hi; };
    constexpr SquawkRange MILITARY_SQUAWK_RANGES[] = {
        {4400, 4477},
        {5000, 5000},
        {5400, 5400},
        {6000, 6000},
        {6100, 6100},
        {6400, 6400},
        {7501, 7577},
    };
    constexpr uint8_t MILITARY_SQUAWK_RANGE_COUNT =
        sizeof(MILITARY_SQUAWK_RANGES) / sizeof(MILITARY_SQUAWK_RANGES[0]);

    bool isMilitaryGovSquawk(const char* squawk) {
        if (!squawk[0]) return false;
        // Squawk-Code ist ein 4-stelliger String mit Ziffern 0-7 - fuer den
        // Bereichsvergleich reicht die normale Dezimalinterpretation (die
        // Bereichsgrenzen oben nutzen dieselbe 4-stellige Anzeige-Schreib-
        // weise wie Config::EMERGENCY_SQUAWKS, kein echtes Oktalsystem
        // noetig, da nie eine Ziffer > 7 vorkommt).
        uint16_t val = (uint16_t)atoi(squawk);
        for (uint8_t i = 0; i < MILITARY_SQUAWK_RANGE_COUNT; i++) {
            if (val >= MILITARY_SQUAWK_RANGES[i].lo && val <= MILITARY_SQUAWK_RANGES[i].hi) return true;
        }
        return false;
    }

    bool isHeavyCategory(const char* category) {
        return category[0] == 'A' && category[1] == '5';
    }

    // Flugzeugtyp-Silhouette nach ICAO-Typcode (Aircraft::typeCode, kommt
    // direkt aus dem "t"-Feld von adsb.lol, siehe adsb_client.cpp - wird
    // schon seit Projektbeginn abgefragt/gespeichert, aber bisher nirgends
    // fuer die Radar-Darstellung ausgewertet). Grobe Kategorisierung in
    // Airliner/Privatjet/Turboprop fuer ein eigenes Symbol statt der
    // generischen Pfeilform (siehe drawAirlinerMarker()/
    // drawPrivateJetMarker()/drawTurbopropMarker() und drawTypedMarker()
    // unten). AUSDRUECKLICH Best-Effort, gleiches Prinzip wie die Militaer-/
    // Behoerdenflug-Erkennung (isMilitaryGovSquawk() oben): die Liste deckt
    // die gaengigsten Linienflugzeug-/Business-Jet-/Turboprop-Familien ab
    // (aus oeffentlich bekannten ICAO-Typcode-Referenzen), erhebt aber
    // keinen Anspruch auf Vollstaendigkeit - ein unbekannter/neuer Typcode
    // liefert einfach Unknown und faellt in render()/tick() auf die
    // bisherige generische Pfeilform zurueck (kein Symbol-Zwang). Kostet nur
    // wenige hundert Bytes Flash (kleine Praefix-Tabelle, keine RAM-
    // Belastung), bei aktuell 72% Flash-Auslastung also unkritisch.
    // (TypeSilhouette selbst ist bereits weiter oben bei HitPoint deklariert.)
    struct TypePrefixEntry {
        const char* prefix;
        TypeSilhouette cls;
    };

    // Praefix-Vergleich statt exaktem Vergleich, da eine Herstellerfamilie
    // meist einen gemeinsamen Wortstamm teilt (z.B. alle Boeing-
    // Linienflugzeuge 707-787 beginnen mit "B7", alle Airbus A300-A380 mit
    // "A3") - deutlich kompakter als jede einzelne Variante aufzufuehren.
    // Die Praefixe in dieser Tabelle ueberschneiden sich bewusst NICHT
    // ueber Kategorie-Grenzen hinweg (z.B. Beechcraft-Turboprops "BE20"/
    // "BE30"/"B350" vs. der Beechjet-Privatjet "BE40" - unterscheiden sich
    // bereits an Position 3, kein Ueberlappungsrisiko), die Reihenfolge in
    // der Tabelle ist daher nicht sicherheitsrelevant.
    constexpr TypePrefixEntry TYPE_SILHOUETTE_TABLE[] = {
        // -- Privatjets --
        {"LJ",   TypeSilhouette::PrivateJet},   // Learjet
        {"C25",  TypeSilhouette::PrivateJet},   // Citation CJ1/CJ2/CJ3/CJ4
        {"C5",   TypeSilhouette::PrivateJet},   // Citation 500er-Reihe
        {"C6",   TypeSilhouette::PrivateJet},   // Citation 600er-Reihe
        {"C7",   TypeSilhouette::PrivateJet},   // Citation 700er-Reihe
        {"GLF",  TypeSilhouette::PrivateJet},   // Gulfstream GLF2-GLF6
        {"G280", TypeSilhouette::PrivateJet},
        {"G650", TypeSilhouette::PrivateJet},
        {"H25",  TypeSilhouette::PrivateJet},   // Hawker
        {"BE40", TypeSilhouette::PrivateJet},   // Beechjet 400 / Hawker 400
        {"FA7",  TypeSilhouette::PrivateJet},   // Falcon 7X
        {"FA8",  TypeSilhouette::PrivateJet},   // Falcon 8X
        {"F900", TypeSilhouette::PrivateJet},   // Falcon 900
        {"F2TH", TypeSilhouette::PrivateJet},   // Falcon 2000
        {"CL30", TypeSilhouette::PrivateJet},   // Challenger 300/350
        {"CL60", TypeSilhouette::PrivateJet},   // Challenger 600/604/605/650
        {"GLEX", TypeSilhouette::PrivateJet},   // Global Express
        {"GL5T", TypeSilhouette::PrivateJet},
        {"GL6T", TypeSilhouette::PrivateJet},
        {"E50P", TypeSilhouette::PrivateJet},   // Embraer Phenom 100
        {"E55P", TypeSilhouette::PrivateJet},   // Embraer Phenom 300
        {"PC24", TypeSilhouette::PrivateJet},   // Pilatus PC-24 (Jet, siehe PC12 unten)

        // -- Turboprops --
        {"AT4",  TypeSilhouette::Turboprop},    // ATR 42
        {"AT7",  TypeSilhouette::Turboprop},    // ATR 72
        {"DH8",  TypeSilhouette::Turboprop},    // Dash 8 / Q400
        {"SF34", TypeSilhouette::Turboprop},    // Saab 340
        {"SB20", TypeSilhouette::Turboprop},    // Saab 2000
        {"BE20", TypeSilhouette::Turboprop},    // King Air 200
        {"BE30", TypeSilhouette::Turboprop},    // King Air 300
        {"BE9L", TypeSilhouette::Turboprop},    // King Air 90
        {"B350", TypeSilhouette::Turboprop},    // King Air 350
        {"C208", TypeSilhouette::Turboprop},    // Cessna Caravan
        {"PC12", TypeSilhouette::Turboprop},    // Pilatus PC-12 (Turboprop, siehe PC24 oben)
        {"DHC6", TypeSilhouette::Turboprop},    // De Havilland Twin Otter
        {"SW4",  TypeSilhouette::Turboprop},    // Fairchild Metroliner
        {"F50",  TypeSilhouette::Turboprop},    // Fokker 50
        {"L410", TypeSilhouette::Turboprop},    // Let L-410

        // -- Airliner --
        {"A3",   TypeSilhouette::Airliner},     // Airbus A300-A380
        {"B7",   TypeSilhouette::Airliner},     // Boeing 707-787
        {"MD",   TypeSilhouette::Airliner},     // McDonnell Douglas MD-80/-90
        {"CRJ",  TypeSilhouette::Airliner},     // Bombardier CRJ
        {"E1",   TypeSilhouette::Airliner},     // Embraer E170/175/190/195
        {"E29",  TypeSilhouette::Airliner},     // Embraer E190-E2/E195-E2
        {"SU9",  TypeSilhouette::Airliner},     // Sukhoi Superjet 100
        {"BCS",  TypeSilhouette::Airliner},     // Airbus A220 (ex-Bombardier CSeries)
    };
    constexpr uint8_t TYPE_SILHOUETTE_COUNT =
        sizeof(TYPE_SILHOUETTE_TABLE) / sizeof(TYPE_SILHOUETTE_TABLE[0]);

    // Airbus "Neo"-Familie (New Engine Option) - A319neo/A320neo/A321neo
    // haben eigene ICAO-Typcodes A19N/A20N/A21N (NICHT A319/A320/A321 wie
    // die klassische Generation, siehe TYPE_SILHOUETTE_TABLE-Praefix "A3"
    // oben) - reines Praefix-Matching kann dieses Suffix-Muster nicht
    // abbilden (Befund: fehlten bisher komplett, dadurch faelschlich
    // Unknown/Pfeilform trotz 122 Vorkommen allein im 13.08.-Flugbuch).
    // Deshalb ein eigener, generalisierter Check statt sechs fest
    // eingetragener Einzelcodes: "A" + zwei Ziffern (1x/2x/3x, der
    // realistische Airbus-Einstrahlbereich) + "N" - deckt automatisch auch
    // noch nicht existierende kuenftige Neo-Varianten derselben Systematik
    // ab (z.B. ein hypothetisches "A22N"), ohne beliebige andere
    // vierstellige "...N"-Codes zu treffen (kein bekannter Turboprop-/
    // Privatjet-/Helikopter-Code in dieser Tabelle endet auf "N").
    bool isAirbusNeoCode(const char* t) {
        return t[0] == 'A' && t[1] >= '1' && t[1] <= '3' &&
               t[2] >= '0' && t[2] <= '9' && t[3] == 'N' && t[4] == '\0';
    }

    // Boeing 737-MAX-Familie - B37M/B38M/B39M (Ziffer = Baureihe -7/-8/-9,
    // Suffix "M" fuer "MAX", analog zur Neo-Systematik oben - die
    // klassische 737-Generation nutzt weiterhin B737/B738/B739, gedeckt
    // durch den bestehenden Praefix "B7"). "B3" + eine Ziffer + "M" deckt
    // ebenfalls kuenftige Baureihen derselben Systematik ab, ohne z.B. den
    // Turboprop "B350" (King Air 350, siehe TYPE_SILHOUETTE_TABLE oben) zu
    // treffen - der endet auf "0", nicht auf "M".
    bool isBoeingMaxCode(const char* t) {
        return t[0] == 'B' && t[1] == '3' && t[2] >= '0' && t[2] <= '9' &&
               t[3] == 'M' && t[4] == '\0';
    }

    TypeSilhouette classifyTypeSilhouette(const char* typeCode) {
        if (!typeCode[0]) return TypeSilhouette::Unknown;
        size_t len = strlen(typeCode);
        // Neo/MAX-Sondercheck zuerst - beide sind eindeutig 4-stellige
        // Codes mit eigenem Suffix-Muster, ueberschneiden sich nicht mit
        // der Praefix-Tabelle unten (siehe Kommentare bei den beiden
        // Funktionen oben).
        if (len == 4 && (isAirbusNeoCode(typeCode) || isBoeingMaxCode(typeCode))) {
            return TypeSilhouette::Airliner;
        }
        for (uint8_t i = 0; i < TYPE_SILHOUETTE_COUNT; i++) {
            size_t plen = strlen(TYPE_SILHOUETTE_TABLE[i].prefix);
            if (len >= plen && strncmp(typeCode, TYPE_SILHOUETTE_TABLE[i].prefix, plen) == 0) {
                return TYPE_SILHOUETTE_TABLE[i].cls;
            }
        }
        return TypeSilhouette::Unknown;
    }

    // Rotorcraft-Emitter-Kategorie "A7" (siehe drawTypedMarker()/
    // isHeavyCategory() oben fuer das gleiche Muster bei "A5") - bisher nur
    // inline an den paar Stellen geprueft, die es brauchten (render()/tick(),
    // web_export_server.cpp). Eigene kleine Funktion, damit
    // RadarScreen::isRotorcraftCategory() (siehe radar_screen.h) unten
    // einfach durchreichen kann, statt die Bedingung ein drittes Mal zu
    // duplizieren.
    bool isRotorcraftCategoryInternal(const char* category) {
        return category[0] == 'A' && category[1] == '7';
    }

    float sweepAngleDeg = 0.0f;
    float prevSweepAngleDeg = -1.0f;
    constexpr float SWEEP_DEGREES_PER_SEC = 45.0f;

    // "Follow-Me Modus" (SettingsStore::followMeModeEnabled(), Alex' Wunsch
    // fuer mobile Nutzung mit GPS-Modul) - die eigentliche Live-Zentrierung
    // auf die GPS-Position passiert bereits von selbst ueber
    // LocationManager::getHomeLocation() (nutzt bei aktivem GPS-Fix und
    // "Automatisch"-Standort schon immer die aktuelle Position, siehe dort)
    // - hier kommt nur noch die Drehung ("oben" = Fahrtrichtung statt
    // Norden) und die geschwindigkeitsabhaengige automatische Zoomstufe
    // dazu, beides rein in der Darstellung, ohne SettingsStore::rangeIndex()
    // selbst zu veraendern.
    //
    // Geglaetteter Kurs statt des rohen GPS-Heading direkt: TinyGPSPlus'
    // course-Wert schwankt besonders bei langsamer Fahrt/schlechtem Fix
    // spuerbar von einem Fix zum naechsten - ein einfacher exponentieller
    // Glaettungsfilter (IIR-Tiefpass) ueber mehrere Fixes hinweg verhindert
    // ruckartige Sprung-Drehungen des ganzen Radarbilds. Kreisförmige
    // Mittelung (kuerzester Winkel-Weg ueber die 0/360-Grad-Naht) noetig,
    // da ein normaler linearer Mittelwert bei z.B. 350 Grad und 10 Grad
    // faelschlich auf 180 Grad statt auf 0 Grad glaetten wuerde.
    float smoothedHeadingDeg = 0.0f;
    bool haveSmoothedHeading = false;
    constexpr float HEADING_SMOOTHING_ALPHA = 0.35f;

    // Unterhalb dieser Geschwindigkeit ist der GPS-Kurs praktisch nur noch
    // Rauschen (kein echter Bewegungsvektor mehr messbar, v.a. bei
    // Fussgaenger-Tempo/Stillstand) - Follow-Me faellt dann bewusst auf die
    // normale Nordausrichtung zurueck, statt sich staendig zufaellig zu
    // drehen. Deckt gleichzeitig Anforderung 5 (kein/verlorener GPS-Fix)
    // mit ab, da hasGpsCourse()/hasGpsSpeed() dann ohnehin false liefern.
    constexpr float FOLLOW_ME_MIN_HEADING_SPEED_KMH = 5.0f;

    // Geschwindigkeitsschwellen fuer die automatische Zoomstufe (Anforderung
    // 3) - bewusst grobe, plausible Groessenordnungen (Alex' Vorgabe: "muss
    // nicht exakt sein"), keine feste Geschwindigkeits-Messung/Referenz.
    // Erweitert die Reichweite nur nach OBEN gegenueber der manuell
    // eingestellten Reichweite (siehe followMeEffectiveRangeIndex() unten) -
    // ein bewusst enger gewaehlter manueller Zoom wird also nie automatisch
    // WEITER hineingezoomt, nur ggf. weiter herausgezoomt.
    struct FollowMeZoomStep { float minSpeedKmh; uint8_t minRangeIndex; };
    constexpr FollowMeZoomStep FOLLOW_ME_ZOOM_STEPS[] = {
        {30.0f, 1},  // Stadt-/Landstrassentempo -> mindestens 25km
        {80.0f, 2},  // zuegige Landstrasse/Autobahn-Beginn -> mindestens 50km
        {150.0f, 3}, // hohes Autobahntempo -> mindestens 100km
    };
    constexpr uint8_t FOLLOW_ME_ZOOM_STEP_COUNT =
        sizeof(FOLLOW_ME_ZOOM_STEPS) / sizeof(FOLLOW_ME_ZOOM_STEPS[0]);

    // Liefert 0.0f (= keine Drehung, normales Nord-oben-Verhalten), wenn der
    // Modus aus ist oder aktuell kein brauchbarer GPS-Kurs vorliegt (deckt
    // Anforderung 5 ab - sauberer Fallback statt Fehler/Absturz). Aktualisiert
    // bei jedem Aufruf den geglaetteten Kurs weiter - wird nur aus render()
    // aufgerufen (nicht aus dem haeufigeren tick()), die Drehung aktualisiert
    // sich also im selben ~8s-Rhythmus wie neue ADS-B-Daten/GPS-Fixes.
    float followMeRotationOffsetDeg() {
        if (!SettingsStore::followMeModeEnabled()) { haveSmoothedHeading = false; return 0.0f; }
        if (!LocationManager::hasGpsCourse() || !LocationManager::hasGpsSpeed()) {
            haveSmoothedHeading = false;
            return 0.0f;
        }
        float speedKmh = LocationManager::gpsSpeedKmh();
        if (speedKmh < FOLLOW_ME_MIN_HEADING_SPEED_KMH) {
            // Zu langsam fuer einen verlaesslichen Kurs - letzten
            // geglaetteten Wert einfach beibehalten (kein Zurueckspringen
            // auf Norden bei kurzem Ampelstopp), aber erst nach dem ersten
            // brauchbaren Fix ueberhaupt.
            return haveSmoothedHeading ? smoothedHeadingDeg : 0.0f;
        }
        float rawHeading = LocationManager::gpsCourseDeg();
        if (!haveSmoothedHeading) {
            smoothedHeadingDeg = rawHeading;
            haveSmoothedHeading = true;
        } else {
            float diff = fmodf(rawHeading - smoothedHeadingDeg + 540.0f, 360.0f) - 180.0f;
            smoothedHeadingDeg = fmodf(smoothedHeadingDeg + diff * HEADING_SMOOTHING_ALPHA + 360.0f, 360.0f);
        }
        return smoothedHeadingDeg;
    }

    // Liefert den tatsaechlich zu verwendenden Range-Wert in km - identisch
    // zur manuell eingestellten Reichweite, ausser Follow-Me ist aktiv UND
    // liefert eine brauchbare Geschwindigkeit oberhalb der niedrigsten
    // Zoom-Schwelle (siehe FOLLOW_ME_ZOOM_STEPS oben).
    float followMeEffectiveRangeKm(uint8_t manualRangeIndex) {
        float manualKm = Config::RANGE_STEPS_KM[manualRangeIndex];
        if (!SettingsStore::followMeModeEnabled() || !LocationManager::hasGpsSpeed()) return manualKm;

        float speedKmh = LocationManager::gpsSpeedKmh();
        uint8_t boostedIndex = manualRangeIndex;
        for (uint8_t i = 0; i < FOLLOW_ME_ZOOM_STEP_COUNT; i++) {
            if (speedKmh >= FOLLOW_ME_ZOOM_STEPS[i].minSpeedKmh && FOLLOW_ME_ZOOM_STEPS[i].minRangeIndex > boostedIndex) {
                boostedIndex = FOLLOW_ME_ZOOM_STEPS[i].minRangeIndex;
            }
        }
        return Config::RANGE_STEPS_KM[boostedIndex];
    }

    // Volle Umdrehung in ms - Fade-Dauer des CRT-Phosphor-Effekts (siehe
    // crtPhosphorColor() unten), an SWEEP_DEGREES_PER_SEC gekoppelt statt
    // fest verdrahtet, damit beides zwangslaeufig synchron bleibt.
    constexpr uint32_t CRT_FADE_MS = (uint32_t)(360.0f / SWEEP_DEGREES_PER_SEC * 1000.0f);

    // Ankreuzbares Extra "Radar-Puls" (SettingsStore::radarPulseEnabled(),
    // siehe radar_theme_screen.cpp) - ein auslaufender Ring vom Radar-
    // Zentrum aus bei jedem frischen ADS-B-Datenabruf, ausgeloest in
    // render() ueber einen Versionsvergleich (siehe lastPulseVersion dort)
    // und animiert in tick() ueber PULSE_DURATION_MS.
    bool pulseActive = false;
    uint32_t pulseStartMs = 0;
    // -1 = im letzten Tick kein Ring gezeichnet, nichts zu loeschen.
    int16_t prevPulseRadius = -1;
    constexpr uint32_t PULSE_DURATION_MS = 1400;
    // Reicht ueber den reinen Radar-Kreis hinaus Richtung Bildschirmrand,
    // ohne die exakten Bildschirmecken auszurechnen (Alex' Wunsch: "ca. das
    // 1.4-fache des Radar-Kreis-Radius").
    constexpr float PULSE_MAX_RADIUS_FACTOR = 1.4f;

    // Merkt sich die zuletzt in render() gesehene AircraftTable::version() -
    // NICHT bei jedem render()-Aufruf pulsen, da viele Aufrufe nur durch
    // UI-bedingtes forceRedraw kommen (siehe main.cpp), nicht durch echte
    // neue Daten. Startwert absichtlich 0xFFFFFFFF (statt UINT32_MAX, um
    // nicht von <cstdint> abhaengig zu sein), damit der allererste
    // render()-Aufruf ebenfalls als "neue Daten" zaehlt.
    uint32_t lastPulseVersion = 0xFFFFFFFFu;

    // "Klassik-Radar", Teil 3: Sonar-Ping bei neuem Kontakt - ein heller
    // Ring, der LOKAL an der Bildschirmposition eines Flugzeugs expandiert
    // und ausfadet, sobald dessen hex-ID zum allerersten Mal (bzw. nach
    // laengerer Abwesenheit, siehe SONAR_KNOWN_GRACE_MS unten)
    // erscheint - im Unterschied zum bestehenden Radar-Puls (der immer vom
    // Zentrum aus kommt und bei JEDER Datenaenderung ausgeloest wird, siehe
    // pulseActive oben). Bis zu MAX_SONAR_PINGS gleichzeitige Ringe, falls
    // mehrere Flugzeuge im selben render()-Durchlauf neu auftauchen.
    struct SonarPing {
        bool active = false;
        int16_t cx = 0, cy = 0;
        uint16_t color = TFT_GREEN;
        uint32_t startMs = 0;
        // -1 = im letzten Tick kein Ring gezeichnet, nichts zu loeschen -
        // gleiches Prinzip wie prevPulseRadius oben.
        int16_t prevRadius = -1;
    };
    constexpr uint8_t MAX_SONAR_PINGS = 6;
    SonarPing sonarPings[MAX_SONAR_PINGS];
    constexpr uint32_t SONAR_PING_DURATION_MS = 900;
    // Bewusst klein (lokaler Effekt am Flugzeug, kein bildschirmfuellender
    // Ring wie beim Radar-Puls) - jeder Punkt wird trotzdem zusaetzlich auf
    // den Radar-Kreis geclippt (siehe tick()), damit ein Ping nahe am
    // Kreisrand nicht in Kopf-/Fusszeile hineinmalt.
    constexpr int16_t SONAR_PING_MAX_RADIUS = 18;

    void triggerSonarPing(int16_t cx, int16_t cy, uint16_t color) {
        for (uint8_t i = 0; i < MAX_SONAR_PINGS; i++) {
            if (!sonarPings[i].active) {
                sonarPings[i] = SonarPing{};
                sonarPings[i].active = true;
                sonarPings[i].cx = cx;
                sonarPings[i].cy = cy;
                sonarPings[i].color = color;
                sonarPings[i].startMs = millis();
                return;
            }
        }
        // Alle Slots belegt (in der Praxis kaum je der Fall) - ein einzelner
        // verpasster Ping ist unkritisch, kein Ueberschreiben eines noch
        // laufenden Rings.
    }

    // "Klassik-Radar", Teil 4: Signal-Rauschen bei neuem Kontakt - ein paar
    // zufaellige, kurz aufblitzende Einzelpixel in unmittelbarer Naehe der
    // neuen Flugzeugposition (deutlich kleinerer Streuradius als der
    // Sonar-Ping-Ring, STATIC_NOISE_SPREAD statt SONAR_PING_MAX_RADIUS), die
    // nach sehr kurzer Zeit wieder komplett verschwinden. Ausgeloest vom
    // GLEICHEN "neuer Kontakt"-Ereignis wie der Sonar-Ping (siehe Aufrufer
    // in render()), laeuft aber als eigener, unabhaengiger Effekt daneben -
    // beide koennen gleichzeitig aktiv sein.
    constexpr uint8_t STATIC_NOISE_POINT_COUNT = 6;
    struct StaticNoise {
        bool active = false;
        int16_t cx = 0, cy = 0;
        uint32_t startMs = 0;
        uint16_t color = TFT_WHITE;
        // Tatsaechlich gezeichnete Punkte des LETZTEN Ticks (nach Clipping,
        // siehe tick()) - fuer sauberes Loeschen im naechsten Tick, gleiches
        // Erase/Redraw-Prinzip wie beim Sonar-Ping/Radar-Puls. Punkte werden
        // JEDEN Tick neu zufaellig gewuerfelt (kein starres Muster), fuer
        // einen echten Flacker-/"Static"-Effekt.
        uint8_t prevPointCount = 0;
        int16_t prevPointsX[STATIC_NOISE_POINT_COUNT];
        int16_t prevPointsY[STATIC_NOISE_POINT_COUNT];
    };
    constexpr uint8_t MAX_STATIC_NOISE = 6;
    StaticNoise staticNoises[MAX_STATIC_NOISE];
    // 300ms liegt in der von Alex vorgegebenen Bandbreite (200-400ms).
    constexpr uint32_t STATIC_NOISE_DURATION_MS = 300;
    // Bewusst deutlich kleiner als SONAR_PING_MAX_RADIUS (18px) - "nur
    // wenige Pixel Streuung", wie von Alex gewuenscht.
    constexpr int16_t STATIC_NOISE_SPREAD = 5;

    void triggerStaticNoise(int16_t cx, int16_t cy) {
        for (uint8_t i = 0; i < MAX_STATIC_NOISE; i++) {
            if (!staticNoises[i].active) {
                staticNoises[i] = StaticNoise{};
                staticNoises[i].active = true;
                staticNoises[i].cx = cx;
                staticNoises[i].cy = cy;
                staticNoises[i].startMs = millis();
                return;
            }
        }
        // Alle Slots belegt - ein einzelner verpasster Effekt ist unkritisch.
    }

    // Animierter Regen-Effekt (testweise IMMER aktiv, kein Schalter - Alex'
    // ausdruecklicher Wunsch, ueber ein Ein/Aus wird erst nach diesem Test
    // entschieden) - mehrere kurze, schraege Linien ("Tropfen"), die
    // kontinuierlich als parallele Sehnen ueber den Radarkreis wandern.
    // Neigungswinkel = Weather::currentWindDirectionDeg() (0=Nord, im
    // Uhrzeigersinn - gleiche Konvention wie die Sweep-Linie). Nur aktiv,
    // wenn Weather::current() Regen/Gewitter zeigt.
    struct RainDrop {
        float x = 0, y = 0;
        float vx = 0, vy = 0; // Einheitsvektor der Bewegungsrichtung
        bool active = false;
        // Fuer sauberes Loeschen im naechsten Tick, gleiches Erase/Redraw-
        // Prinzip wie Sonar-Ping/Radar-Puls oben.
        bool hasPrev = false;
        int16_t prevX1 = 0, prevY1 = 0, prevX2 = 0, prevY2 = 0;
    };
    // Tropfenzahl/Fallgeschwindigkeit sind an die tatsaechliche
    // Regenintensitaet gekoppelt (Weather::RainIntensity, siehe weather.h/
    // .cpp - aus dem ohnehin abgefragten WMO-weathercode abgeleitet, keine
    // zusaetzliche API-Anfrage). "Mittel" entspricht den fruheren festen
    // Werten (8 Tropfen/70px/s, "nicht zu viele", Alex' urspruenglicher
    // Wunsch) - "leicht"/"stark" weichen davon spuerbar nach unten/oben ab.
    // Die drei Stufen sind bewusst in allen drei Regen-Implementierungen
    // (hier, ScreensaverRain in main.cpp, WebUI-JS in web_export_server.cpp)
    // mit denselben Werten hinterlegt, damit sie konsistent auf dieselbe
    // Intensitaet reagieren - dupliziert statt geteilt (siehe CLAUDE.md-
    // Konvention), aber bitte bei Aenderungen alle drei synchron halten.
    constexpr uint8_t MAX_RAINDROPS = 13; // Array-Kapazitaet = groesste Stufe ("stark")
    RainDrop rainDrops[MAX_RAINDROPS];
    constexpr int16_t RAIN_DROP_LENGTH = 7;

    struct RainParams {
        uint8_t count;
        float speedPxPerSec;
    };
    RainParams rainParamsForIntensity(Weather::RainIntensity intensity) {
        switch (intensity) {
            case Weather::RainIntensity::Light:    return {4, 45.0f};
            case Weather::RainIntensity::Heavy:    return {13, 100.0f};
            case Weather::RainIntensity::Moderate:
            default:                                return {8, 70.0f};
        }
    }

    // Setzt einen Tropfen an einer zufaelligen Position auf dem Kreisrand
    // neu, gestreut um die Windrichtung-Bearing (±70 Grad) - Bewegung
    // verlaeuft als parallele Sehne quer durch den Kreis in Richtung
    // "windDirDeg + 180". Alle Tropfen bewegen sich parallel (gleicher
    // Bewegungsvektor), nur der Startpunkt auf dem Rand variiert - das
    // ergibt sichtbar "fallenden" Regen statt zufaellig verstreuter Linien.
    void spawnRainDrop(RainDrop& d, const Layout& L, float windDirDeg) {
        double entrySpreadDeg = (double)random(-70, 71);
        double entryAngleRad = ((double)windDirDeg + entrySpreadDeg) * DEG_TO_RAD;
        d.x = L.cx + (float)(L.radius * sin(entryAngleRad));
        d.y = L.cy - (float)(L.radius * cos(entryAngleRad));
        double travelRad = ((double)windDirDeg + 180.0) * DEG_TO_RAD;
        d.vx = (float)sin(travelRad);
        d.vy = -(float)cos(travelRad);
        d.active = true;
        d.hasPrev = false;
    }

    // "Bekannt seit"-Tracking fuer den Sonar-Ping, UNABHAENGIG von
    // phosphorEntries[] oben: phosphorEntries wird bei JEDEM render()-
    // Durchlauf, in dem ein Flugzeug nicht mehr in der Snapshot-Liste
    // auftaucht, sofort freigegeben (siehe Kommentar dort) - ein einziger
    // verpasster Fetch-Zyklus am Rand der Reichweite wuerde dort schon
    // reichen, um beim naechsten Auftauchen faelschlich als "neu" zu gelten.
    // Fuer den Sonar-Ping ist das zu empfindlich (Ping-Spam-Risiko, siehe
    // Alex' Nachfrage) - dieses Array behaelt einen Eintrag stattdessen ueber
    // SONAR_KNOWN_GRACE_MS hinweg, auch wenn das Flugzeug zwischenzeitlich
    // nicht im Snapshot war. Erst wenn seit dem letzten Sichten mehr als die
    // Gnadenfrist vergangen ist, zaehlt ein Wiederauftauchen erneut als
    // "neuer Kontakt".
    struct KnownAircraftEntry {
        char hex[7] = {0};
        bool used = false;
        uint32_t lastSeenMs = 0;
    };
    constexpr uint8_t MAX_KNOWN_AIRCRAFT = MAX_HIT_POINTS;
    KnownAircraftEntry knownAircraft[MAX_KNOWN_AIRCRAFT];
    // 45s = mehrere FETCH_INTERVAL_MS-Zyklen (Config::FETCH_INTERVAL_MS =
    // 10s) Puffer gegen kurze Signalaussetzer/Randschwankungen der
    // Reichweite, ohne ein tatsaechlich abgeflogenes und Stunden spaeter
    // zurueckkehrendes Flugzeug dauerhaft als "schon bekannt" zu behandeln.
    constexpr uint32_t SONAR_KNOWN_GRACE_MS = 45000;

    // Liefert true, wenn "hex" als neuer Kontakt zaehlt (noch nie gesehen,
    // ODER seit mehr als SONAR_KNOWN_GRACE_MS nicht mehr gesehen) - und
    // aktualisiert/erstellt in JEDEM Fall den Eintrag mit dem aktuellen
    // Zeitstempel. Wird bewusst bei JEDEM sichtbaren Flugzeug aufgerufen,
    // unabhaengig vom Klassik-Radar-Schalter (siehe Aufrufer in render()) -
    // sonst wuerde ein Einschalten des Schalters faelschlich fuer bereits
    // laengst bekannte Flugzeuge einen Ping ausloesen.
    bool isNewContactAndTouch(const char* hex, uint32_t nowMs) {
        int8_t freeIdx = -1;
        int8_t staleIdx = -1;
        uint32_t staleAge = 0;
        for (uint8_t i = 0; i < MAX_KNOWN_AIRCRAFT; i++) {
            if (knownAircraft[i].used && strcmp(knownAircraft[i].hex, hex) == 0) {
                bool graceExpired = (nowMs - knownAircraft[i].lastSeenMs) > SONAR_KNOWN_GRACE_MS;
                knownAircraft[i].lastSeenMs = nowMs;
                return graceExpired;
            }
            if (!knownAircraft[i].used) {
                if (freeIdx < 0) freeIdx = i;
                continue;
            }
            uint32_t age = nowMs - knownAircraft[i].lastSeenMs;
            if (age > SONAR_KNOWN_GRACE_MS && age > staleAge) {
                staleAge = age;
                staleIdx = i;
            }
        }
        // Kein bestehender Eintrag gefunden - freien Slot nehmen, sonst den
        // laengst abgelaufenen (aeltesten, > Gnadenfrist) Eintrag wieder
        // verwenden (einfaches LRU), damit das feste Array auch bei vielen
        // unterschiedlichen Flugzeugen ueber eine laengere Sitzung hinweg
        // nicht "voll" bleibt.
        int8_t idx = freeIdx >= 0 ? freeIdx : staleIdx;
        if (idx < 0) return false; // Kapazitaet voll mit aktuell/kuerzlich gesehenen Flugzeugen - kein Ping
        knownAircraft[idx] = KnownAircraftEntry{};
        knownAircraft[idx].used = true;
        strncpy(knownAircraft[idx].hex, hex, sizeof(knownAircraft[idx].hex) - 1);
        knownAircraft[idx].lastSeenMs = nowMs;
        return true;
    }

    // Gleiche Logik wie main.cpp::isNightDimHours() - Nacht = zwischen
    // Sonnenuntergang und Sonnenaufgang am aktiven Standort (siehe
    // sun_times.h), mit Rueckfall auf ein festes 22:00-06:00-Fenster,
    // solange Standort/Uhrzeit noch nicht bekannt sind. Hier bewusst
    // dupliziert statt geteilt, siehe CLAUDE.md-Konvention ("jeder Screen
    // unabhaengig lauffaehig, kein gemeinsames Modul fuer solche
    // Kleinigkeiten").
    bool isNightHours() {
        time_t now = time(nullptr);
        if (now <= 8 * 3600 * 2) return false; // Uhrzeit noch nicht per NTP synchronisiert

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

        int hour = tmNow.tm_hour;
        return (hour >= 22 || hour < 6);
    }

    // Nur aktiv, wenn der Nutzer die Nachtdimmung (Menue > System) eingeschaltet
    // hat UND wir gerade im Nachtfenster sind - dieselbe Einstellung, die sonst
    // nur die Hintergrundbeleuchtung dimmt, dimmt jetzt zusaetzlich auch die
    // Radar-Farben (Flugzeug-Marker + Sweep-Linie), damit das Display nachts
    // insgesamt weniger blendet.
    bool nightDimActiveNow() {
        return SettingsStore::nightDimmingEnabled() && isNightHours();
    }

    // Radar-Farbschema (Menue > System > Radar-Farbschema, siehe
    // radar_theme_screen.cpp / SettingsStore::radarThemeIndex()) - retro
    // Phosphor-Radarschirm-Optik (Gruen/Amber/Blau). Frueher NUR fuer den
    // Radar-Screen selbst gedacht, mittlerweile per UiTheme::accentColor()
    // (ui_theme.h/.cpp) auf das GESAMTE Projekt ausgeweitet (Alex'
    // ausdruecklicher Wunsch) - alle Menues/Buttons/Rahmen/Schriften folgen
    // jetzt demselben Farbschema. themeBaseColor() bleibt als duenner
    // Wrapper bestehen (viele Aufrufer hier in dieser Datei), delegiert
    // aber an dieselbe zentrale Funktion, damit es nur EINE Stelle mit der
    // eigentlichen Gruen/Amber/Blau-Zuordnung gibt.
    //
    // AUSGENOMMEN bleibt weiterhin die niedrigste Hoehenstufe in
    // colorForAltitude() unten - die ist jetzt bewusst IMMER TFT_GREEN,
    // unabhaengig vom Thema (frueher folgte sie themeBaseColor(), siehe
    // Git-Historie - auf Alex' ausdruecklichen Wunsch zurueckgestellt,
    // damit die drei Hoehenfarben als Gruppe immer eindeutig bleiben und
    // nicht mit dem UI-Thema verwechselt werden). Gelb/Rot (mittlere/hohe
    // Flughoehe) waren ohnehin nie themenabhaengig.
    uint16_t themeBaseColor(TFT_eSPI& gfx) {
        return UiTheme::accentColor(gfx);
    }

    // Gedaempfte Variante von themeBaseColor() fuer die Nachtdimmung -
    // gleiches Helligkeitsverhaeltnis wie das bisherige TFT_GREEN->
    // color565(0,160,0) fuer die anderen beiden Farbschemata nachgebildet.
    uint16_t themeDimColor(TFT_eSPI& gfx) {
        switch (SettingsStore::radarThemeIndex()) {
            case 1: return gfx.color565(160, 110, 0);  // Amber, gedaempft
            case 2: return gfx.color565(0, 120, 160);  // Blau, gedaempft
            case 3: return gfx.color565(160, 1, 1);     // Rot, gedaempft
            case 4: return gfx.color565(113, 0, 160);  // Lila, gedaempft
            default: return gfx.color565(0, 160, 0);    // Gruen, gedaempft
        }
    }

    // Farbe je nach Flughoehe - gedaempft (dunklerer Grundton) waehrend der
    // Nachtdimmung.
    //
    // Die rote Hoehenstufe wird bewusst NICHT gedaempft: der bisherige
    // Dimm-Ton (160,30,0) sah auf dem Display eher orange-braun statt rot
    // aus und war dadurch nicht mehr klar von der gelben Stufe zu
    // unterscheiden. Rot bleibt deshalb Tag und Nacht der reine TFT_RED-Ton.
    // Ankreuzbares Extra "CRT-Phosphor" (SettingsStore::crtPhosphorEnabled(),
    // siehe radar_theme_screen.cpp) - faedet JEDEN Marker (alle Hoehen-
    // Farbkategorien plus Bodenfahrzeuge) in seiner eigenen Farbe aus,
    // siehe crtPhosphorColor().
    bool crtModeActive() {
        return SettingsStore::crtPhosphorEnabled();
    }

    // Skaliert eine RGB565-Farbe gleichmaessig auf allen drei Kanälen
    // (0.0 = schwarz, 1.0 = unveraendert) - generischer Helper fuer den
    // CRT-Phosphor-Fade UND den Radar-Puls-Ring (siehe unten), damit beide
    // Effekte die jeweils aktive Themefarbe respektieren statt eine fest
    // codierte Farbe zu verwenden.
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

    // Helligkeit des CRT-Phosphor-Markers zum Zeitpunkt "nowMs": TFT_BLACK
    // (unsichtbar), solange der Sweep-Strahl das Flugzeug noch nie erfasst
    // hat (ph == nullptr oder everSwept == false) - taucht ein Flugzeug neu
    // auf, bleibt es also bis zum naechsten Strahl-Treffer verborgen. Danach
    // faedet die Farbe ueber eine volle Umdrehung (CRT_FADE_MS) linear von
    // "baseColor" (voll) auf ein dunkles Minimum (~40/255 = "fast
    // verblasst") aus. WICHTIG (vorher ein Bug): baseColor ist jetzt die
    // TATSAECHLICHE Marker-Farbe der jeweiligen Kategorie (Gruen/Gelb/Rot
    // per colorForAltitude(), Blau per colorForGroundVehicle()) statt fest
    // der Radar-Theme-Grundfarbe - vorher faedete diese Funktion IMMER nur
    // die Theme-Farbe (Gruen/Amber/Blau je nach Farbschema), was zufaellig
    // wie "nur die gruenen Marker faden" aussah, weil colorForAltitude() bei
    // niedriger Flughoehe ebenfalls die Theme-Farbe liefert - gelbe/rote
    // Flugzeuge und blaue Bodenfahrzeug-Marker wurden dabei schlicht nie mit
    // ihrer EIGENEN Farbe gefaedet.
    // Nahe der Radar-Mitte ist die berechnete Peilung (atan2 aus winzigen
    // dx/dy-Deltas) numerisch instabil - schon minimales GPS-/Positions-
    // rauschen laesst sie zwischen zwei ADS-B-Updates stark springen (z.B.
    // 40 Grad -> 220 Grad -> 95 Grad). Der schmale Sweep-Strahl trifft
    // diesen staendig wandernden Zielwinkel dadurch oft mehrere Umdrehungen
    // lang gar nicht, wodurch ein fast genau ueberfliegendes Flugzeug im
    // CRT-Phosphor-Modus faelschlich fast unsichtbar (auf Mindesthelligkeit
    // verblasst) bleibt, obwohl der Naeherungsalarm laengst korrekt
    // ausloest (Alex' Meldung: LED blinkt, Flugzeug hoerbar, aber kein
    // Marker sichtbar). Radius grosszuegiger als SWEEP_INNER_RADIUS
    // gewaehlt, weil es hier nicht um die Sweep-Linien-Zeichnung, sondern
    // um den ganzen Marker (samt Silhouette-Ausdehnung) geht.
    constexpr int16_t CRT_PHOSPHOR_CENTER_DEADZONE_R = 10;

    uint16_t crtPhosphorColor(uint16_t baseColor, const PhosphorEntry* ph, uint32_t nowMs) {
        if (!ph || !ph->everSwept) return TFT_BLACK;
        uint32_t elapsed = nowMs - ph->lastSweptMs;
        float fraction = (float)elapsed / (float)CRT_FADE_MS;
        if (fraction > 1.0f) fraction = 1.0f;
        constexpr float MIN_BRIGHTNESS_FRACTION = 40.0f / 255.0f;
        float brightnessFraction = 1.0f - fraction * (1.0f - MIN_BRIGHTNESS_FRACTION);
        return scaleColorBrightness(baseColor, brightnessFraction);
    }

    // Bogen-Test mit 360/0-Wrap-Behandlung: ist "target" (eine Peilung in
    // Grad) beim Fortschreiten des Sweep-Strahls von oldAngle zu newAngle
    // ueberstrichen worden? Fuer den CRT-Phosphor-Effekt in tick().
    bool sweepCrossedBearing(float oldAngle, float newAngle, float target) {
        if (newAngle >= oldAngle) {
            return target >= oldAngle && target < newAngle;
        }
        // Sweep ist ueber 360/0 gewrappt (z.B. oldAngle=350, newAngle=8).
        return target >= oldAngle || target < newAngle;
    }

    uint16_t colorForAltitude(TFT_eSPI& gfx, int32_t altFt) {
        bool dim = nightDimActiveNow();
        // Niedrigste Hoehenstufe ist bewusst IMMER Gruen, unabhaengig vom
        // gewaehlten Radar-Farbschema (siehe Kommentar bei themeBaseColor()
        // oben) - Alex' ausdruecklicher Wunsch, damit die drei Hoehenfarben
        // als Gruppe eindeutig bleiben und nicht mit dem UI-Thema
        // verwechselt werden.
        if (altFt < Config::COLOR_LOW_ALT_THRESHOLD_FT)
            return dim ? gfx.color565(0, 160, 0) : TFT_GREEN;
        if (altFt < Config::COLOR_MID_ALT_THRESHOLD_FT)
            return dim ? gfx.color565(160, 160, 0) : TFT_YELLOW;
        return TFT_RED;
    }

    uint16_t sweepLineColor(TFT_eSPI& gfx) {
        return nightDimActiveNow() ? themeDimColor(gfx) : themeBaseColor(gfx);
    }

    // Feste Blau-Farbe fuer Bodenfahrzeug-Marker (ADS-B-Emitter-Kategorie
    // "C*", z.B. Flughafen-Fahrzeuge) - bewusst unabhaengig von
    // colorForAltitude(), da Bodenfahrzeuge praktisch immer auf 0ft stehen
    // und sonst dieselbe Farbe wie niedrig fliegende Flugzeuge haetten,
    // was die optische Unterscheidung (Quadrat vs. Kreis) unnoetig
    // erschweren wuerde. Bei Nachtdimmung gedaempft, gleiches Muster wie
    // colorForAltitude().
    uint16_t colorForGroundVehicle(TFT_eSPI& gfx) {
        return nightDimActiveNow() ? gfx.color565(0, 0, 160) : TFT_BLUE;
    }

    // Offline-/Stale-Data-Modus (siehe tick()-Redraw-Block unten) - bewusst
    // TFT_LIGHTGREY statt TFT_DARKGREY (das bereits fuer das Radar-
    // Hintergrundgitter genutzt wird, siehe drawStaticBackground() - ein
    // gleich dunkles Grau wuerde dort optisch untergehen). Deutlich
    // abgedunkelt gegenueber JEDER normalen Hoehen-/Kategorie-Farbe, aber
    // weiterhin klar auf dem schwarzen Hintergrund erkennbar, wie von
    // Alex gewuenscht. Bei Nachtdimmung zusaetzlich gedaempft, gleiches
    // Muster wie colorForAltitude()/colorForGroundVehicle() oben.
    uint16_t staleMarkerColor(TFT_eSPI& gfx) {
        return nightDimActiveNow() ? gfx.color565(90, 90, 90) : TFT_LIGHTGREY;
    }

    // Zeigt die PEILUNG (nicht zu verwechseln mit der Flugrichtung/heading)
    // zum aktuell ausgewaehlten Flugzeug: eine duenne, gepunktete Linie vom
    // Radar-Zentrum zum Kreisrand in Richtung bearingDeg, plus die Gradzahl
    // direkt ausserhalb des Rings. Hilft dabei, das Flugzeug tatsaechlich am
    // Himmel zu finden ("in diese Richtung schauen"). Nur fuer den Moment
    // des Zeichnens relevant - beim naechsten Sweep-Tick/Redraw wird sie vom
    // normalen Hintergrund-Redraw automatisch mit geloescht und neu gesetzt.
    // rotationOffsetDeg (Default 0) verschiebt nur die GEZEICHNETE Linie um
    // denselben Winkel wie die Marker/den Kompass-Hintergrund (Follow-Me
    // Modus) - die gedruckte Gradzahl bleibt bewusst die echte, unrotierte
    // Kompasspeilung (bearingDeg), sonst wuerde dort ein fuer den Nutzer
    // irrefuehrender, relativer Wert statt der tatsaechlichen Peilung stehen.
    void drawBearingIndicator(TFT_eSPI& gfx, const Layout& L, float bearingDeg, float rotationOffsetDeg = 0.0f) {
        double rad = (bearingDeg - rotationOffsetDeg) * PI / 180.0;
        double s = sin(rad), c = cos(rad);

        // Gepunktete Linie: kurze Segmente statt einer durchgezogenen Linie,
        // damit sie sich optisch von den Kompass-Kreuzlinien und Ringen
        // unterscheidet und nicht wie ein staendiges UI-Element wirkt.
        constexpr uint8_t DOT_COUNT = 10;
        for (uint8_t i = 0; i < DOT_COUNT; i++) {
            if (i % 2 != 0) continue; // nur jedes zweite Segment zeichnen
            float t0 = (float)i / DOT_COUNT;
            float t1 = (float)(i + 1) / DOT_COUNT;
            int16_t x0 = L.cx + (int16_t)lround(t0 * L.radius * s);
            int16_t y0 = L.cy - (int16_t)lround(t0 * L.radius * c);
            int16_t x1 = L.cx + (int16_t)lround(t1 * L.radius * s);
            int16_t y1 = L.cy - (int16_t)lround(t1 * L.radius * c);
            gfx.drawLine(x0, y0, x1, y1, TFT_WHITE);
        }

        // Gradzahl knapp ausserhalb des Rings, an der Stelle wo die Peilung
        // den Kreisrand durchstoesst. Der Radius-Kreis nutzt fast die volle
        // Bildschirmbreite (siehe computeLayout(): nur 6px Rand) - ein Label
        // ausserhalb des Rings wuerde bei Ost/West-Peilungen ueber den
        // sichtbaren Bereich hinausragen. Deshalb: Label-Position an die
        // Bildschirmgrenzen clampen statt stur dem Winkel zu folgen.
        int16_t labelX = L.cx + (int16_t)lround((L.radius + 10) * s);
        int16_t labelY = L.cy - (int16_t)lround((L.radius + 10) * c);
        labelX = constrain(labelX, (int16_t)14, (int16_t)(Config::SCREEN_WIDTH - 14));
        labelY = constrain(labelY, (int16_t)10, (int16_t)(L.cy + L.radius + 8));
        char buf[6];
        snprintf(buf, sizeof(buf), "%.0f", bearingDeg);
        gfx.setTextDatum(MC_DATUM);
        gfx.setTextColor(TFT_WHITE, TFT_BLACK);
        gfx.drawString(buf, labelX, labelY);
        gfx.setTextDatum(TL_DATUM);
    }

    // Ordnet eine Peilung (0-360, 0=Nord, im Uhrzeigersinn, siehe
    // RadarMath::PolarCoord) der ueblichen 8-Punkte-Kompass-Abkuerzung zu
    // (N/NO/O/SO/S/SW/W/NW im Deutschen, siehe COMPASS_*-Eintraege in
    // i18n.h - jede Sprache hat eigene Abkuerzungen). Fuer die textuelle
    // Peilungsanzeige im Detail-Panel (siehe drawDetailPanel() unten) -
    // ergaenzt die bereits vorhandene grafische Anzeige (drawBearingIndicator()
    // oben) um eine auf einen Blick lesbare Himmelsrichtung.
    // Formatiert eine millis()-Dauer als beschriftete Zeitspanne fuer
    // "Sichtbar seit" ("Xmin Ys", bzw. bei einer vollen Stunde oder mehr
    // erweitert um die Stunden: "Xh Ymin Zs") - gleiches "min"/"s"-bleibt-
    // unuebersetzt-Muster wie beim Ueberflug-Hinweis (siehe
    // DETAIL_OVERFLIGHT_PREFIX/SUFFIX oben). Ersetzt die vorherige reine
    // "MM:SS"-Ziffernanzeige, die sich neben der echten Uhrzeit bei
    // "Erstmals gesehen" kaum unterscheiden liess (Alex' Vorgabe: eindeutig
    // lesbar statt zum Verwechseln aehnlich).
    void formatDurationLabeled(uint32_t ms, char* out, size_t outSize) {
        uint32_t totalSec = ms / 1000;
        uint32_t hh = totalSec / 3600;
        uint32_t mm = (totalSec % 3600) / 60;
        uint32_t ss = totalSec % 60;
        if (hh > 0) {
            snprintf(out, outSize, "%uh %02umin %02us", (unsigned)hh, (unsigned)mm, (unsigned)ss);
        } else if (mm > 0) {
            snprintf(out, outSize, "%umin %02us", (unsigned)mm, (unsigned)ss);
        } else {
            snprintf(out, outSize, "%us", (unsigned)ss);
        }
    }

    const char* compassLabel(float bearingDeg) {
        // Jeder der 8 Sektoren ist 45 Grad breit, zentriert auf die jeweilige
        // Haupt-/Zwischenrichtung (z.B. Nord = 337.5-22.5 Grad) - +22.5 und
        // Ganzzahldivision durch 45 bildet das ohne Sonderfall fuer den
        // Nord-Uebergang bei 0/360 Grad ab.
        int sector = ((int)lround(bearingDeg + 22.5f) / 45) % 8;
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

    // Zeichnet eine Linie "fett" durch zusaetzliche, um je 1px versetzte
    // Parallel-Linien (halfWidth Stufen auf JEDER Seite der Mittellinie,
    // also insgesamt (2*halfWidth+1) Linien, effektive Breite ca.
    // (2*halfWidth+1)px) - bewusst NICHT TFT_eSPI::drawWideLine() (das
    // arbeitet mit Anti-Aliasing/Hintergrundmischung, was beim bestehenden
    // Loesch-per-TFT_BLACK-Ueberschreiben-Muster dieser Datei helle
    // Restpixel haette hinterlassen koennen, siehe tick()) - stattdessen
    // dieselbe einfache, AA-freie drawLine()-Technik wie ueberall sonst in
    // dieser Datei, nur additiv mehrfach versetzt. Fuer ALLE Typ-
    // Silhouetten genutzt (siehe drawTypedMarker() unten, halfWidth=1 im
    // Normalfall, halfWidth=2 bei "Heavy") - Alex' Wunsch nach spuerbar
    // kraeftigeren Linien ("von 1px auf 2px") galt fuer alle Kategorien,
    // nicht nur Heavy.
    void drawThickLine(TFT_eSPI& gfx, int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint16_t color,
                        uint8_t halfWidth) {
        gfx.drawLine(x1, y1, x2, y2, color);
        if (halfWidth == 0) return;
        float ldx = (float)(x2 - x1);
        float ldy = (float)(y2 - y1);
        float len = sqrtf(ldx * ldx + ldy * ldy);
        if (len < 0.5f) return;
        float ux = -ldy / len;
        float uy = ldx / len;
        for (uint8_t i = 1; i <= halfWidth; i++) {
            int16_t ox = (int16_t)lroundf(ux * i);
            int16_t oy = (int16_t)lroundf(uy * i);
            if (ox == 0 && oy == 0) continue;
            gfx.drawLine((int16_t)(x1 + ox), (int16_t)(y1 + oy), (int16_t)(x2 + ox), (int16_t)(y2 + oy), color);
            gfx.drawLine((int16_t)(x1 - ox), (int16_t)(y1 - oy), (int16_t)(x2 - ox), (int16_t)(y2 - oy), color);
        }
    }

    // Einheitliche Chevron-Farbe (Alex' Meldung: bei rot dargestellten
    // Flugzeugen - Hoehe >9100m - war der duenne Chevron auf dem kleinen
    // CYD-Display kaum erkennbar, Rot wirkt fuer filigrane Details zu
    // dunkel/kontrastarm) - bewusst IMMER Gelb, unabhaengig von der
    // Hoehenkategorie-Farbe des jeweiligen Markers (die Silhouette selbst
    // behaelt ihre normale Gruen/Gelb/Rot-Faerbung, NUR der Chevron ist
    // jetzt fest). Bei Nachtdimmung gedaempft, gleiches Muster/derselbe
    // gedaempfte Gelbton wie die mittlere Hoehenstufe in colorForAltitude().
    uint16_t chevronColor(TFT_eSPI& gfx) {
        return nightDimActiveNow() ? gfx.color565(160, 160, 0) : TFT_YELLOW;
    }

    // Kleiner, einfarbiger Richtungs-Chevron VOR der Nase jeder Flugzeug-
    // Silhouette (Airliner/Privatjet/Turboprop/Unknown-Fallback, siehe
    // die vier Aufrufer unten) - seit der Umstellung von einfachen Punkten
    // (mit Pfeilkopf-Indikator) auf die Typ-Silhouetten war die
    // Flugrichtung bei dichtem Verkehr (Alex sieht oft 30+ Flugzeuge
    // gleichzeitig) nicht mehr auf den ersten Blick erkennbar. Ergaenzt
    // die Silhouette, ERSETZT sie NICHT - freistehender Chevron mit
    // kleinem Abstand vor der Nasenspitze, in einheitlichem Gelb statt
    // (wie fruehers) in der Farbe des Markers selbst (siehe
    // chevronColor() oben - kein bunter Schweif wie beim verworfenen
    // Trail-Feature). "rad" ist der bereits in Bogenmass umgerechnete
    // Headingwinkel (dieselbe Variable, die jede Aufrufer-Funktion für
    // die Rumpflinie berechnet), "noseLen" die dortige Nasenlaenge -
    // beide werden hier nicht neu berechnet, um Rundungsabweichungen
    // zwischen Rumpf und Chevron zu vermeiden. Nimmt die Marker-eigene
    // Farbe bewusst NICHT mehr als Parameter entgegen (siehe
    // chevronColor() oben) - die vier Aufrufer unten reichen weiterhin
    // ihre eigene "color" fuer die Silhouette selbst durch, nur eben
    // nicht mehr an diese Funktion hier.
    void drawHeadingChevron(TFT_eSPI& gfx, int16_t x, int16_t y, double rad,
                             int16_t noseLen, bool heavy) {
        uint16_t color = chevronColor(gfx);
        int16_t gap = heavy ? 4 : 3;
        int16_t armLen = heavy ? 5 : 4;
        int16_t armWidth = heavy ? 4 : 3;
        int16_t baseLen = (int16_t)(noseLen + gap);
        int16_t tipLen = (int16_t)(baseLen + armLen);
        int16_t tipX = x + (int16_t)(sin(rad) * tipLen);
        int16_t tipY = y - (int16_t)(cos(rad) * tipLen);
        int16_t baseX = x + (int16_t)(sin(rad) * baseLen);
        int16_t baseY = y - (int16_t)(cos(rad) * baseLen);
        double wingRad = rad + PI / 2.0;
        int16_t leftX = baseX + (int16_t)(sin(wingRad) * armWidth);
        int16_t leftY = baseY - (int16_t)(cos(wingRad) * armWidth);
        int16_t rightX = baseX - (int16_t)(sin(wingRad) * armWidth);
        int16_t rightY = baseY + (int16_t)(cos(wingRad) * armWidth);

        gfx.drawLine(tipX, tipY, leftX, leftY, color);
        gfx.drawLine(tipX, tipY, rightX, rightY, color);
    }

    // Steig-/Sinkflug-Trend-Pfeilchen (Alex' Wunsch) - dieselbe bereits
    // vorhandene Vertikalrate wie die Climb/Descent-Anzeige im Detail-Panel
    // (drawDetailPanel() unten) und im Web-Popup (web_export_server.cpp),
    // hier nur zusaetzlich als kleines Symbol direkt am Marker ausgewertet -
    // kein neuer Datenwert, keine erneute API-Auswertung. +300/-300 ft/min
    // Schwelle wie vom Auftrag vorgegeben; dazwischen (inkl. fehlender
    // Vertikalrate, die als 0 ankommt) bewusst KEIN Pfeil, um das Radar bei
    // vielen Flugzeugen nicht zu ueberladen (aehnliche Ueberlegung wie beim
    // bewussten Verzicht auf Flugspuren/Tracer).
    int8_t computeVertTrend(int16_t vertRateFtMin) {
        if (vertRateFtMin > 300) return 1;
        if (vertRateFtMin < -300) return -1;
        return 0;
    }

    // Winziges ausgefuelltes Dreieck statt eines Text-Glyphs (der eigene
    // Font deckt keine Pfeil-Unicode-Zeichen ab, siehe ui_font.h) - bewusst
    // klein und leicht versetzt zur unteren rechten Marker-Ecke platziert:
    // dort ueberschneidet es sich weder mit dem Richtungs-Chevron (liegt
    // IMMER in Flugrichtung, kann aber theoretisch auch nach unten-rechts
    // zeigen - seltener Fall, minimale optische Ueberschneidung dort
    // akzeptiert, gleiche Kompromiss-Klasse wie die bereits dichte
    // Marker-Darstellung mit Ringen/Silhouette) noch mit dem Rufzeichen-
    // Label (computeLabelAnchor() waehlt nie eine untere Position, siehe
    // dortiger Kommentar).
    void drawVertTrendArrow(TFT_eSPI& gfx, int16_t x, int16_t y, int8_t trend, uint16_t color) {
        if (trend == 0) return;
        constexpr int16_t OFFSET = 7;
        constexpr int16_t HALF_W = 3;
        constexpr int16_t H = 4;
        int16_t cx = (int16_t)(x + OFFSET);
        int16_t cy = (int16_t)(y + OFFSET);
        if (trend > 0) {
            gfx.fillTriangle(cx, (int16_t)(cy - H / 2), (int16_t)(cx - HALF_W), (int16_t)(cy + H / 2),
                              (int16_t)(cx + HALF_W), (int16_t)(cy + H / 2), color);
        } else {
            gfx.fillTriangle(cx, (int16_t)(cy + H / 2), (int16_t)(cx - HALF_W), (int16_t)(cy - H / 2),
                              (int16_t)(cx + HALF_W), (int16_t)(cy - H / 2), color);
        }
    }

    // Flugphasen-Erkennung fuers Detail-Panel (Alex' Wunsch) - ausschliesslich
    // aus bereits vorhandenen Werten abgeleitet, KEINE neue Datenquelle:
    // computeVertTrend() (s.o., dieselbe +/-300ft/min-Schwelle wie die
    // Radar-Trendpfeile), a.altBaroFt, a.firstSeenMs (Session-Erstsichtung,
    // siehe aircraft.h) und a.approachLikely (bereits bestehende Best-
    // Effort-Anflug-Erkennung, siehe aircraft_table.cpp::postFetchUpdate()).
    // Kein Bezug zur tatsaechlichen Flughafenhoehe verfuegbar (nur
    // barometrische Hoehe uber Meeresspiegel) - PHASE_LOW_ALT_FT ist daher
    // bewusst grosszuegig gewaehlt (deutlich ueber typischen Flugplatz-
    // hoehen in Mitteleuropa), keine Praezisionsangabe, nur ein grober
    // Anhaltspunkt fuer "in Bodennaehe".
    enum class FlightPhase : uint8_t {
        None = 0, Takeoff, Climb, Cruise, Descent, Approach, LowPass, Landing
    };

    FlightPhase computeFlightPhase(const Aircraft& a) {
        // Keine verwertbaren Daten (z.B. ganz frisch in die Tabelle
        // aufgenommen, noch kein einziger vollstaendiger ADS-B-Datensatz) -
        // lieber gar keine Phase zeigen als eine geratene.
        if (a.altBaroFt <= 0 && a.groundSpeedKt <= 0) return FlightPhase::None;

        int8_t trend = computeVertTrend(a.vertRateFtMin);
        bool lowAlt = a.altBaroFt < Config::PHASE_LOW_ALT_FT;
        bool recentlyAppeared = a.firstSeenMs > 0 &&
                                 (millis() - a.firstSeenMs) < Config::PHASE_TAKEOFF_RECENT_MS;

        // Anflug-Faelle zuerst (a.approachLikely deckt bereits Sinkflug,
        // plausible Geschwindigkeit/Hoehe und sinkende Flughafendistanz ab,
        // siehe aircraft_table.cpp) - LANDING nur die verfeinerte,
        // bodennahe Untermenge davon.
        if (a.approachLikely) {
            return lowAlt ? FlightPhase::Landing : FlightPhase::Approach;
        }
        if (lowAlt && trend > 0 && recentlyAppeared) return FlightPhase::Takeoff;
        if (trend > 0) return FlightPhase::Climb;
        if (trend < 0) return FlightPhase::Descent;
        // Nahezu horizontal (trend == 0): bodennah ohne erkannten Anflug
        // ist am ehesten ein Tiefflug/Ueberflug (Militaer, Sichtflug-
        // Platzrunde etc.), alles andere regulaerer Reiseflug.
        return lowAlt ? FlightPhase::LowPass : FlightPhase::Cruise;
    }

    // Die Phasennamen selbst bleiben bewusst in ALLEN Sprachen identisch
    // englisches Luftfahrt-Fachvokabular (Alex' Vorgabe) - gleiches Prinzip
    // wie "min"/"s" bei der Ueberflug-ETA weiter unten in dieser Datei:
    // feste literale ASCII-Woerter statt eigener StringIds pro Sprache.
    // Nur das Label davor (StringId::DETAIL_PHASE_PREFIX) wird uebersetzt.
    const char* flightPhaseLabel(FlightPhase phase) {
        switch (phase) {
            case FlightPhase::Takeoff:  return "TAKEOFF";
            case FlightPhase::Climb:    return "CLIMB";
            case FlightPhase::Cruise:   return "CRUISE";
            case FlightPhase::Descent:  return "DESCENT";
            case FlightPhase::Approach: return "APPROACH";
            case FlightPhase::LowPass:  return "LOW PASS";
            case FlightPhase::Landing:  return "LANDING";
            case FlightPhase::None:
            default:                    return "";
        }
    }

    // ADS-B-Datenqualitaet fuers Detail-Panel (Alex' Wunsch) - prueft, wie
    // viele der fuenf fachlich wichtigsten Felder fuer das aktuell
    // ausgewaehlte Flugzeug im JUENGSTEN Abrufzyklus tatsaechlich befuellt
    // waren: Position (lat/lon), Geschwindigkeit, Kurs, Flughoehe,
    // Rufzeichen. Da adsb_client.cpp jeden Zyklus mit "a = Aircraft{}"
    // zurueck-/neu befuellt (siehe dortiger Kommentar zu prevDistanceKm
    // etc.), spiegeln Default-Werte (0 bzw. leerer String) zuverlaessig
    // "dieses Feld war in der aktuellsten ADS-B-Nachricht nicht enthalten"
    // wider - dasselbe "a.feld[0]"/"a.feld > 0"-Praesenzmuster, das im
    // restlichen Panel bereits ueberall genutzt wird (Squawk, Sitzplaetze,
    // Rufzeichen usw.), keine neue Heuristik.
    enum class DataQuality : uint8_t { None = 0, Partial, Good };

    DataQuality computeDataQuality(const Aircraft& a) {
        uint8_t present = 0;
        if (a.lat != 0.0f || a.lon != 0.0f) present++;
        if (a.groundSpeedKt > 0.0f) present++;
        if (a.headingDeg != 0.0f) present++;
        if (a.altBaroFt != 0) present++;
        if (a.callsign[0]) present++;

        // Schwellen (Alex' Vorgabe, Feinjustierung Karl ueberlassen): GOOD
        // ab 4/5 Feldern ("alle oder fast alle"), PARTIAL ab 2/5 - bei
        // hoechstens 1 von 5 Feldern liefert das Flugzeug ohnehin kaum
        // nutzbare Daten, dann lieber gar keine Einordnung zeigen statt
        // eine wenig aussagekraeftige "PARTIAL"-Anzeige.
        if (present >= 4) return DataQuality::Good;
        if (present >= 2) return DataQuality::Partial;
        return DataQuality::None;
    }

    // Gleiches Prinzip wie flightPhaseLabel() oben - "GOOD"/"PARTIAL"
    // bleiben als kurzes, feststehendes Fachvokabular in allen Sprachen
    // unuebersetzt, nur das Label davor (DETAIL_DATA_QUALITY_PREFIX) wird
    // uebersetzt.
    const char* dataQualityLabel(DataQuality q) {
        switch (q) {
            case DataQuality::Good:    return "GOOD";
            case DataQuality::Partial: return "PARTIAL";
            case DataQuality::None:
            default:                   return "";
        }
    }

    // Position/Verankerung des Rufzeichen-Labels neben einem Marker -
    // frueher IMMER 8px senkrecht ueber dem Marker-Zentrum (BC_DATUM,
    // feste Position unabhaengig von der Flugrichtung). Bei Flugzeugen,
    // deren Heading zufaellig "nach oben" zeigte, geriet das Label dadurch
    // genau in den Bereich des Richtungs-Chevrons (drawHeadingChevron()
    // oben) und verdeckte ihn komplett (Alex' Bugmeldung - sah aus wie ein
    // fehlender Chevron, war tatsaechlich nur eine Ueberdeckung; bei allen
    // anderen Flugrichtungen fiel es dagegen nicht auf, wirkte dadurch wie
    // eine "zufaellige" Positionierung).
    //
    // Neue Regel: die Label-Position wird aus fuenf bildschirmrelativen
    // Kandidatenrichtungen gewaehlt (oben, oben-links, oben-rechts, links,
    // rechts - in dieser Prioritaet), die erste, die ausserhalb des
    // "Nasenkegels" um die Flugrichtung liegt (NOSE_EXCLUSION_DEG, deutlich
    // grosszuegiger als der optisch schmale Chevron selbst, deckt auch die
    // Marker-Silhouette mit ab), gewinnt. "Unten" bzw. untere Diagonalen
    // sind bewusst KEIN Kandidat: computeLayout()/TOP_LABEL_MARGIN rechnet
    // nur fuer "Label oben" einen vollen 20px-Randpuffer durch, unten
    // steht dafuer nur ein knapper 6px-Puffer zur Verfuegung (siehe
    // dortiger Kommentar) - alle fuenf Kandidaten hier haben deshalb
    // bewusst einen Y-Versatz <= 0 (nie nach unten), damit die bestehende,
    // fuer den oberen Rand durchgerechnete Sicherheitsmarge unveraendert
    // gueltig bleibt. Da mindestens einer der fuenf Kandidaten IMMER
    // ausserhalb eines bis zu 60 Grad breiten Ausschlusskegels liegt
    // (die fuenf Kandidaten decken zusammen 180 Grad um "oben" ab, siehe
    // Kommentar unten bei NOSE_EXCLUSION_DEG), gibt es fuer jede denkbare
    // Flugrichtung mindestens eine gueltige Wahl.
    struct LabelAnchor { int16_t x, y; uint8_t datum; };

    LabelAnchor computeLabelAnchor(TFT_eSPI& gfx, int16_t markerX, int16_t markerY, float headingDeg, const char* label) {
        // War vorher 50 Grad (100-Grad-Ausschlusskegel) - das war Alex'
        // Meldung nach spuerbar zu grosszuegig: der real nur ~15-20 Grad
        // breite Chevron zwang dadurch schon bei Kursen bis zu 50 Grad
        // neben "oben" auf die seitlichen/diagonalen Kandidaten (dx/dy
        // unten) aus, obwohl der Chevron dort laengst keine Ueberdeckung
        // mehr riskiert hatte - das Label wich dadurch fuer einen grossen
        // Teil aller Flugrichtungen unnoetig weit vom engsten "oben"-
        // Kandidaten ab und wirkte isoliert vom Marker. 30 Grad deckt den
        // Chevron weiterhin mit klarer Marge ab, laesst die engste Position
        // aber fuer deutlich mehr Kurse zu.
        constexpr float NOSE_EXCLUSION_DEG = 30.0f;

        // Bei den seitlichen/diagonalen Kandidaten (MR_DATUM/ML_DATUM/
        // BR_DATUM/BL_DATUM) verankert TFT_eSPI den Text an GENAU EINER
        // Kante (die dem Marker zugewandte) - die GEGENUEBERLIEGENDE Kante
        // waechst mit der Textlaenge vom Anker weg. Bei kurzen Rufzeichen
        // fiel das kaum auf, bei langen (z.B. "DEWZ", "DEUAD", siehe Alex'
        // Screenshot) machte der dadurch insgesamt viel breitere,
        // einseitig vom Marker wegwachsende Textblock den Bezug zum Marker
        // optisch kaum noch erkennbar, obwohl die Marker-zugewandte Kante
        // selbst technisch immer exakt am Anker blieb. Gegenmittel: der
        // Kantenabstand selbst haengt jetzt von der ueber tft.textWidth()
        // ermittelten tatsaechlichen Breite ab - bei kurzen Rufzeichen
        // bleibt er wie zuvor (4px), bei laengeren wird er nochmal auf 2px
        // verkleinert. Das verschiebt die GESAMTE, dem Marker zugewandte
        // Kante ein Stueck naeher an den Marker heran und mildert so den
        // Laengeneffekt spuerbar ab, ohne die Kandidaten-Auswahl (Winkel-
        // Ausschluss) oder die Y-Positionierung anzutasten.
        int16_t textW = gfx.textWidth(label);
        constexpr int16_t LONG_LABEL_THRESHOLD_PX = 40;
        constexpr int16_t SIDE_GAP_SHORT = 4;
        constexpr int16_t SIDE_GAP_LONG = 2;
        int16_t sideGap = (textW > LONG_LABEL_THRESHOLD_PX) ? SIDE_GAP_LONG : SIDE_GAP_SHORT;

        struct Candidate { float angleDeg; int16_t dx, dy; uint8_t datum; };
        // Reihenfolge = Prioritaet. "Oben" zuerst (einzige Variante mit
        // vollstaendig durchgerechnetem Randpuffer, siehe Funktions-
        // kommentar). Links/rechts als naechstes (Y-Versatz leicht nach
        // oben gezogen, bleibt also innerhalb derselben Marge). Die beiden
        // oberen Diagonalen zuletzt (seltener gebraucht, decken nur die
        // Faelle ab, in denen sowohl "oben" als auch eine Seite durch den
        // Ausschlusskegel blockiert sind).
        //
        // dx der seitlichen/diagonalen Kandidaten kommt jetzt aus sideGap
        // (s.o.) statt aus festen Literalen - dieselbe Grundidee wie vorher
        // (so nah wie moeglich an der alten, einheitlichen 8px-"immer
        // oben"-Position, siehe Funktionskommentar), nur jetzt zusaetzlich
        // an die tatsaechliche Textbreite angepasst. Der kleine Y-Versatz
        // bei den seitlichen Kandidaten bleibt bewusst erhalten, sonst
        // wuerde das Label bei Kursen nahe Nord/Sued genau auf der
        // Fluegelspitze des Markers landen (Fluegel stehen quer zum Kurs).
        const Candidate candidates[] = {
            {0.0f,   0,  -8, BC_DATUM},
            {270.0f, (int16_t)(-sideGap),     -3, MR_DATUM},
            {90.0f,  sideGap,                 -3, ML_DATUM},
            {315.0f, (int16_t)(-sideGap - 1), -5, BR_DATUM},
            {45.0f,  (int16_t)(sideGap + 1),  -5, BL_DATUM},
        };

        for (const auto& cand : candidates) {
            float diff = fabsf(headingDeg - cand.angleDeg);
            if (diff > 180.0f) diff = 360.0f - diff;
            if (diff > NOSE_EXCLUSION_DEG) {
                // Horizontal an den Bildschirmrand geklemmt - Marge bewusst
                // NUR 2px (nicht die 16px, die hier frueher analog zum
                // Peilungs-Label in drawBearingIndicator() verwendet
                // wurden). Der Radarkreis (computeLayout()) laesst Marker
                // bis auf 6px an den Bildschirmrand heran - eine 16px-Marge
                // konnte den Anker bei einem Marker nahe des Kreisrands
                // dadurch nicht nur ueber den beabsichtigten dx-Versatz
                // hinaus verschieben, sondern regelrecht auf die
                // GEGENUEBERLIEGENDE Seite des Markers zwingen (Alex'
                // Meldung: Label "EWG1EV" nahe dem linken Kreisrand wirkte
                // dadurch isoliert vom Marker, weil der Anker von der
                // beabsichtigten linken Seite auf die rechte Seite
                // "gesprungen" war, waehrend der Text ueber sein Datum -
                // MR_DATUM bei diesem Kandidaten - weiterhin nach links
                // ausgerichtet blieb). 2px liegt sicher unter der minimal
                // moeglichen Marker-Position (6px), der Anker bleibt damit
                // in jedem Fall auf derselben Seite des Markers wie vom
                // gewaehlten Kandidaten beabsichtigt - hoechstens minimal
                // naeher am Marker als der volle dx-Versatz, nie weiter weg
                // oder auf der falschen Seite. Die reine "oben"-Variante
                // (dx=0) bleibt davon ohnehin unberuehrt.
                int16_t x = constrain((int16_t)(markerX + cand.dx), (int16_t)2, (int16_t)(Config::SCREEN_WIDTH - 2));
                int16_t y = (int16_t)(markerY + cand.dy);
                return {x, y, cand.datum};
            }
        }
        // Kann rechnerisch nie erreicht werden (siehe Funktionskommentar),
        // Fallback nur zur Sicherheit: alte, immer-oben-Position.
        return {(int16_t)(markerX), (int16_t)(markerY - 8), BC_DATUM};
    }

    // Generische Flugzeug-Silhouette - Fallback, wenn der ICAO-Typcode
    // unbekannt/nicht zuordenbar ist (classifyTypeSilhouette() liefert
    // Unknown, siehe drawTypedMarker() unten). Gleicher Aufbau wie
    // drawAirlinerMarker() (Rumpflinie + durchgehender Tragflaechenstrich),
    // bewusst NEUTRAL gehalten, da der genaue Typ ja nicht bekannt ist -
    // ersetzt die fruehere Kreis+Pfeilkopf-Form, die laut Karls Analyse bei
    // der kleinen Displaygroesse selbst wie ein Blob wirkte (keine
    // Kreisfuellung mehr, konsequent nur noch Linien wie bei den anderen
    // Typ-Silhouetten). Masse (Stand nach Alex' "deutlich groesser/
    // kraeftiger"-Wunsch): normal 9/7/8px (Nase/Heck/Fluegel), halfWidth=1
    // (~3px Linienstaerke); heavy=true (Heavy-Kategorie mit unbekanntem
    // Typcode) 12/9/10px, halfWidth=2 (~5px Linienstaerke).
    void drawAircraftMarker(TFT_eSPI& gfx, int16_t x, int16_t y, float headingDeg, uint16_t color, bool heavy) {
        double rad = headingDeg * PI / 180.0;
        int16_t noseLen = heavy ? 12 : 9;
        int16_t tailLen = heavy ? 9 : 7;
        int16_t wingLen = heavy ? 10 : 8;
        uint8_t halfWidth = heavy ? 2 : 1;
        int16_t noseX = x + (int16_t)(sin(rad) * noseLen);
        int16_t noseY = y - (int16_t)(cos(rad) * noseLen);
        int16_t tailX = x - (int16_t)(sin(rad) * tailLen);
        int16_t tailY = y + (int16_t)(cos(rad) * tailLen);
        drawThickLine(gfx, tailX, tailY, noseX, noseY, color, halfWidth);

        double wingRad = rad + PI / 2.0;
        int16_t w1x = x + (int16_t)(sin(wingRad) * wingLen);
        int16_t w1y = y - (int16_t)(cos(wingRad) * wingLen);
        int16_t w2x = x - (int16_t)(sin(wingRad) * wingLen);
        int16_t w2y = y + (int16_t)(cos(wingRad) * wingLen);
        drawThickLine(gfx, w1x, w1y, w2x, w2y, color, halfWidth);

        drawHeadingChevron(gfx, x, y, rad, noseLen, heavy);
    }

    // Eigener Marker fuer Bodenfahrzeuge (ADS-B-Kategorie "C*") - ein
    // gefuelltes Quadrat statt Kreis+Pfeilkopf, damit sie auf dem Radar
    // klar von echten Flugzeugen zu unterscheiden sind (Heading/Kurs ist
    // bei Bodenfahrzeugen ausserdem meist nicht aussagekraeftig).
    void drawGroundVehicleMarker(TFT_eSPI& gfx, int16_t x, int16_t y, uint16_t color) {
        constexpr int16_t HALF = 4;
        gfx.fillRect((int16_t)(x - HALF), (int16_t)(y - HALF), (int16_t)(2 * HALF), (int16_t)(2 * HALF), color);
    }

    // Eigener Marker fuer Hubschrauber (ADS-B-Emitter-Kategorie "A7" =
    // Rotorcraft) - ein gefuellter Kreis mit durchgehendem Rotorkreuz statt
    // Pfeilkopf, da Hubschrauber im Schwebeflug keinen aussagekraeftigen
    // "nach vorne"-Kurs wie ein Flugzeug haben (gleiche Ueberlegung wie beim
    // Bodenfahrzeug-Marker, der aus demselben Grund ebenfalls ohne
    // Kurslinie auskommt).
    void drawHelicopterMarker(TFT_eSPI& gfx, int16_t x, int16_t y, uint16_t color) {
        constexpr int16_t ROTOR_LEN = 8;
        gfx.fillCircle(x, y, 4, color);
        gfx.drawLine((int16_t)(x - ROTOR_LEN), y, (int16_t)(x + ROTOR_LEN), y, color);
        gfx.drawLine(x, (int16_t)(y - ROTOR_LEN), x, (int16_t)(y + ROTOR_LEN), color);
    }

    // Airliner-Silhouette (siehe classifyTypeSilhouette() oben) - gerade
    // Rumpflinie (Bug/Heck) plus ein durchgehender Tragflaechenstrich
    // mittig, quer zur Flugrichtung. Ersetzt drawAircraftMarker() NUR, wenn
    // der Typcode einer Kategorie zugeordnet werden konnte (siehe
    // drawTypedMarker() unten). Masse (Stand nach Alex' "deutlich groesser/
    // kraeftiger"-Wunsch, vorher 7/5/6px bei 1px Linienstaerke): normal
    // 9/7/8px (Nase/Heck/Fluegel), halfWidth=1 (~3px Linienstaerke) - das
    // entspricht +29%/+40%/+33% gegenueber der vorherigen Groesse. heavy=true
    // (ADS-B-Emitter-Kategorie "A5", siehe isHeavyCategory()) 12/9/10px,
    // halfWidth=2 (~5px Linienstaerke) - ersetzt den frueheren separaten
    // Kreis-Marker drawHeavyMarker(), der laut Alex' Wunsch ("Alles oder
    // nichts", kein Kreis/Blob mehr) komplett entfallen ist.
    void drawAirlinerMarker(TFT_eSPI& gfx, int16_t x, int16_t y, float headingDeg, uint16_t color, bool heavy) {
        double rad = headingDeg * PI / 180.0;
        int16_t noseLen = heavy ? 12 : 9;
        int16_t tailLen = heavy ? 9 : 7;
        int16_t wingLen = heavy ? 10 : 8;
        uint8_t halfWidth = heavy ? 2 : 1;
        int16_t noseX = x + (int16_t)(sin(rad) * noseLen);
        int16_t noseY = y - (int16_t)(cos(rad) * noseLen);
        int16_t tailX = x - (int16_t)(sin(rad) * tailLen);
        int16_t tailY = y + (int16_t)(cos(rad) * tailLen);
        drawThickLine(gfx, tailX, tailY, noseX, noseY, color, halfWidth);

        double wingRad = rad + PI / 2.0;
        int16_t w1x = x + (int16_t)(sin(wingRad) * wingLen);
        int16_t w1y = y - (int16_t)(cos(wingRad) * wingLen);
        int16_t w2x = x - (int16_t)(sin(wingRad) * wingLen);
        int16_t w2y = y + (int16_t)(cos(wingRad) * wingLen);
        drawThickLine(gfx, w1x, w1y, w2x, w2y, color, halfWidth);

        drawHeadingChevron(gfx, x, y, rad, noseLen, heavy);
    }

    // Privatjet-Silhouette - gleicher Aufbau wie drawAirlinerMarker(), aber
    // kompakter/kuerzer proportioniert (kleinere Rumpf-/Tragflaechenlaenge),
    // wie von Alex gewuenscht. Masse: normal 7/5/6px (vorher 5/3/4px,
    // +40%/+67%/+50%), halfWidth=1 - bleibt damit bewusst durchgehend
    // kleiner als der neue Airliner-Normalwert (9/7/8px), die relative
    // Groessenordnung zwischen den Kategorien bleibt erhalten. heavy=true
    // 10/7/8px, halfWidth=2 (in der Praxis selten, da echte Privatjets kaum
    // je die "A5"-Heavy-Gewichtsklasse erreichen - der Vollstaendigkeit
    // halber trotzdem unterstuetzt, damit auch hier nie auf den alten
    // Kreis-Marker zurueckgefallen wird).
    void drawPrivateJetMarker(TFT_eSPI& gfx, int16_t x, int16_t y, float headingDeg, uint16_t color, bool heavy) {
        double rad = headingDeg * PI / 180.0;
        int16_t noseLen = heavy ? 10 : 7;
        int16_t tailLen = heavy ? 7 : 5;
        int16_t wingLen = heavy ? 8 : 6;
        uint8_t halfWidth = heavy ? 2 : 1;
        int16_t noseX = x + (int16_t)(sin(rad) * noseLen);
        int16_t noseY = y - (int16_t)(cos(rad) * noseLen);
        int16_t tailX = x - (int16_t)(sin(rad) * tailLen);
        int16_t tailY = y + (int16_t)(cos(rad) * tailLen);
        drawThickLine(gfx, tailX, tailY, noseX, noseY, color, halfWidth);

        double wingRad = rad + PI / 2.0;
        int16_t w1x = x + (int16_t)(sin(wingRad) * wingLen);
        int16_t w1y = y - (int16_t)(cos(wingRad) * wingLen);
        int16_t w2x = x - (int16_t)(sin(wingRad) * wingLen);
        int16_t w2y = y + (int16_t)(cos(wingRad) * wingLen);
        drawThickLine(gfx, w1x, w1y, w2x, w2y, color, halfWidth);

        drawHeadingChevron(gfx, x, y, rad, noseLen, heavy);
    }

    // Turboprop-Silhouette - gleicher Aufbau wie drawAirlinerMarker()
    // (gleiche Rumpf-/Tragflaechenlaenge: normal 9/7/8px, heavy 12/9/10px),
    // zusaetzlich zwei kleine Punkte auf den Tragflaechen (Triebwerke) -
    // typisch fuer zweimotorige Turboprops wie ATR/Dash 8/Saab 340.
    // heavy=true (in der Praxis selten - grosse Turboprops wie die C-130
    // erreichen zwar Heavy-Gewicht, sind aber kaum je per ADS-B im zivilen
    // Luftraum sichtbar; der Vollstaendigkeit halber trotzdem unterstuetzt).
    void drawTurbopropMarker(TFT_eSPI& gfx, int16_t x, int16_t y, float headingDeg, uint16_t color, bool heavy) {
        double rad = headingDeg * PI / 180.0;
        int16_t noseLen = heavy ? 12 : 9;
        int16_t tailLen = heavy ? 9 : 7;
        int16_t wingLen = heavy ? 10 : 8;
        uint8_t halfWidth = heavy ? 2 : 1;
        int16_t noseX = x + (int16_t)(sin(rad) * noseLen);
        int16_t noseY = y - (int16_t)(cos(rad) * noseLen);
        int16_t tailX = x - (int16_t)(sin(rad) * tailLen);
        int16_t tailY = y + (int16_t)(cos(rad) * tailLen);
        drawThickLine(gfx, tailX, tailY, noseX, noseY, color, halfWidth);

        double wingRad = rad + PI / 2.0;
        int16_t w1x = x + (int16_t)(sin(wingRad) * wingLen);
        int16_t w1y = y - (int16_t)(cos(wingRad) * wingLen);
        int16_t w2x = x - (int16_t)(sin(wingRad) * wingLen);
        int16_t w2y = y + (int16_t)(cos(wingRad) * wingLen);
        drawThickLine(gfx, w1x, w1y, w2x, w2y, color, halfWidth);

        // Triebwerks-Punkte: normal Radius 2 (vorher 1), heavy Radius 3 -
        // proportional zur groesseren Fluegelspannweite mitskaliert.
        int16_t engineOffset = heavy ? 7 : 5;
        uint8_t engineRadius = heavy ? 3 : 2;
        int16_t e1x = x + (int16_t)(sin(wingRad) * engineOffset);
        int16_t e1y = y - (int16_t)(cos(wingRad) * engineOffset);
        int16_t e2x = x - (int16_t)(sin(wingRad) * engineOffset);
        int16_t e2y = y + (int16_t)(cos(wingRad) * engineOffset);
        gfx.fillCircle(e1x, e1y, engineRadius, color);
        gfx.fillCircle(e2x, e2y, engineRadius, color);

        drawHeadingChevron(gfx, x, y, rad, noseLen, heavy);
    }

    // Dispatcher fuer den generischen Marker-Zweig in render()/tick() (dort
    // je dreifach fuer Zeichnen/Loeschen/Neuzeichnen aufgerufen, siehe
    // hp.isGroundVehicle/isRotorcraft-Ketten) - kapselt die Fallunterscheidung
    // an einer einzigen Stelle, damit dort nicht dreimal derselbe
    // Silhouette-switch dupliziert werden muss. Unknown faellt auf die
    // generische Fluzeug-Silhouette zurueck (drawAircraftMarker() oben,
    // KEIN Kreis mehr). "heavy" (ADS-B-Emitter-Kategorie "A5") wird an ALLE
    // vier Formen durchgereicht (siehe dortige heavy-Parameter) - es gibt
    // dadurch keinen eigenen Kreis-Marker fuer Heavy-Flugzeuge mehr, jede
    // Kategorie bekommt konsequent eine groessere/fettere Version ihrer
    // eigenen Silhouette (Alex' Wunsch: "Alles oder nichts", kein Kreis/Blob
    // mehr bei irgendeinem Flugzeug-Marker - nur Rotorcraft/Bodenfahrzeug
    // bleiben eigenstaendige, bereits silhouettenartige Formen).
    void drawTypedMarker(TFT_eSPI& gfx, int16_t x, int16_t y, float headingDeg, uint16_t color,
                          TypeSilhouette sil, bool heavy) {
        // PerfTuner::silhouetteDetailReduced() (Stufe >= 3, teuerste/am
        // spaetesten gezogene Massnahme) erzwingt bei vielen sichtbaren
        // Flugzeugen die guenstigste Marker-Form (einfacher Pfeil statt der
        // mehrteiligen Typ-Silhouetten) - normalisiert sich automatisch
        // wieder, sobald PerfTuner zurueckstuft.
        if (PerfTuner::silhouetteDetailReduced()) {
            drawAircraftMarker(gfx, x, y, headingDeg, color, heavy);
            return;
        }
        switch (sil) {
            case TypeSilhouette::Airliner:   drawAirlinerMarker(gfx, x, y, headingDeg, color, heavy); break;
            case TypeSilhouette::PrivateJet: drawPrivateJetMarker(gfx, x, y, headingDeg, color, heavy); break;
            case TypeSilhouette::Turboprop:  drawTurbopropMarker(gfx, x, y, headingDeg, color, heavy); break;
            default:                         drawAircraftMarker(gfx, x, y, headingDeg, color, heavy); break;
        }
    }

    void printLineTruncated(TFT_eSPI& gfx, int16_t x, int16_t y, int16_t maxWidth, const String& text) {
        String s = text;
        if (gfx.textWidth(s) > maxWidth) {
            while (s.length() > 1 && gfx.textWidth(s + "...") > maxWidth) {
                s.remove(s.length() - 1);
            }
            s += "...";
        }
        gfx.setCursor(x, y);
        gfx.print(s);
    }

    void drawButton(TFT_eSPI& gfx, const Rect& r, const String& label) {
        gfx.fillRoundRect(r.x, r.y, r.w, r.h, 4, TFT_BLACK);
        gfx.drawRoundRect(r.x, r.y, r.w, r.h, 4, themeBaseColor(gfx));
        gfx.setTextDatum(MC_DATUM);
        gfx.setTextColor(themeBaseColor(gfx), TFT_BLACK);
        gfx.drawString(label, r.x + r.w / 2, r.y + r.h / 2);
        gfx.setTextDatum(TL_DATUM);
    }

    // Gemeinsame Hoehen-Label-Berechnung (Meter/Fuss je nach
    // LocationManager::useMetricUnits()) - von drawLegend() (kompakte
    // Infoleisten-Zeile) UND showAltitudeLegendScreen() (grosser Info-
    // Screen, siehe handleTap()) genutzt, damit beide garantiert dieselben
    // Werte/Rundung zeigen statt zweier unabhaengiger Implementierungen.
    void altitudeLegendLabels(char* lowLabel, size_t lowSz, char* midLabel, size_t midSz,
                               char* highLabel, size_t highSz) {
        bool metric = LocationManager::useMetricUnits();
        if (metric) {
            int lowM = (int)(Units::feetToMeters(Config::COLOR_LOW_ALT_THRESHOLD_FT) / 100) * 100;
            int midM = (int)(Units::feetToMeters(Config::COLOR_MID_ALT_THRESHOLD_FT) / 100) * 100;
            snprintf(lowLabel, lowSz, "<%dm", lowM);
            snprintf(midLabel, midSz, "%d-%dm", lowM, midM);
            snprintf(highLabel, highSz, ">%dm", midM);
        } else {
            snprintf(lowLabel, lowSz, "<10k ft");
            snprintf(midLabel, midSz, "10-30k");
            snprintf(highLabel, highSz, ">30k ft");
        }
    }

    void drawLegend(TFT_eSPI& gfx, int16_t y) {
        char lowLabel[10], midLabel[10], highLabel[10];
        altitudeLegendLabels(lowLabel, sizeof(lowLabel), midLabel, sizeof(midLabel), highLabel, sizeof(highLabel));

        // Dieselbe colorForAltitude()-Funktion wie fuer die Flugzeug-Marker
        // selbst verwenden (mit einer typischen Hoehe je Band) - sonst zeigt
        // die Legende bei aktiver Nachtdimmung (Sonnenunter- bis -aufgang) die HELLEN Farben,
        // waehrend die Marker/Beschriftungen auf dem Radar bereits gedaempft
        // sind. Das fuehrte dazu, dass z.B. ein rotes Flugzeug nachts eher
        // dunkelorange wirkte, obwohl die Legende noch reines Rot zeigte.
        struct { uint16_t color; const char* label; } items[3] = {
            {colorForAltitude(gfx, 0),                                   lowLabel},
            {colorForAltitude(gfx, Config::COLOR_LOW_ALT_THRESHOLD_FT),  midLabel},
            {colorForAltitude(gfx, Config::COLOR_MID_ALT_THRESHOLD_FT),  highLabel},
        };
        int16_t segW = Config::SCREEN_WIDTH / 3;
        gfx.setTextColor(TFT_WHITE, TFT_BLACK);

        // Aussenspalten (gruen/rot) bleiben auf ihrer festen 1/3-Raster-
        // Position (x0 = i*segW+6). Die mittlere (gelbe) Spalte wurde
        // bisher genauso starr positioniert, sass dadurch aber optisch zu
        // weit rechts: ihr Label ("3000-9100") ist deutlich laenger als
        // die Aussenlabels, wodurch rechts kaum noch Luft zum roten
        // Eintrag blieb, waehrend links viel Freiraum zum kurzen gruenen
        // Label uebrig war. Jetzt wird die gelbe Spalte stattdessen mittig
        // in die Luecke zwischen Ende des gruenen Textes und Anfang des
        // roten Punkts gesetzt.
        int16_t x0Low = 0 * segW + 6;
        int16_t x0High = 2 * segW + 6;

        gfx.fillCircle(x0Low, y - 5, 3, items[0].color);
        gfx.setCursor(x0Low + 7, y);
        gfx.print(items[0].label);

        gfx.fillCircle(x0High, y - 5, 3, items[2].color);
        gfx.setCursor(x0High + 7, y);
        gfx.print(items[2].label);

        int16_t lowTextEndX = x0Low + 7 + gfx.textWidth(items[0].label);
        int16_t highDotStartX = x0High - 3;
        int16_t midBlockW = 10 + gfx.textWidth(items[1].label); // Punktdurchmesser (6) + 4px Abstand + Textbreite
        int16_t gap = highDotStartX - lowTextEndX;
        int16_t x0Mid = lowTextEndX + 3 + (gap > midBlockW ? (gap - midBlockW) / 2 : 0);

        gfx.fillCircle(x0Mid, y - 5, 3, items[1].color);
        gfx.setCursor(x0Mid + 7, y);
        gfx.print(items[1].label);

        // Zweite Legenden-Zeile fuer die blauen Bodenfahrzeug-Quadrate - nur
        // wenn sie ueberhaupt sichtbar sind (Flugoptionen >
        // "Bodenfahrzeuge ausblenden" == aus). infoBarHeight() reserviert
        // den dafuer noetigen zusaetzlichen Platz nur in diesem Fall, siehe
        // computeLayout().
        int16_t nextRowY = y;
        if (!SettingsStore::hideGroundVehicles()) {
            nextRowY = (int16_t)(y + INFO_BAR_GROUND_ROW_H);
            gfx.fillRect(3, (int16_t)(nextRowY - 8), 6, 6, colorForGroundVehicle(gfx));
            gfx.setCursor(13, nextRowY);
            gfx.print(I18n::t(StringId::LEGEND_GROUND_VEHICLE));
        }

        // Rohe GPS-Position (Paul/pronti99's GitHub-Discussion-Wunsch #6) -
        // NUR sichtbar, wenn ein externes GPS-Modul aktiv ist UND einen Fix
        // hat (siehe gpsPositionRowVisible() oben, dieselbe Bedingung, die
        // infoBarHeight() fuer die Platzreservierung nutzt). Rein
        // numerisch/Kompassbuchstaben (N/S/E/W) statt uebersetztem Text -
        // dadurch automatisch in allen 8 Sprachen gleich breit, keine
        // gesonderte Breitenpruefung pro Sprache noetig. Hoehe fehlt
        // manchmal kurz nach dem ersten Fix noch (TinyGPSPlus liefert sie
        // separat validiert) - dann nur Lat/Lon ohne Hoehenteil.
        if (gpsPositionRowVisible()) {
            nextRowY = (int16_t)(nextRowY + INFO_BAR_GPS_ROW_H);
            double lat = 0, lon = 0;
            if (LocationManager::currentGpsPosition(lat, lon)) {
                char gpsLine[40];
                char altPart[12] = "";
                if (LocationManager::hasGpsAltitude()) {
                    double altM = LocationManager::gpsAltitudeMeters();
                    if (LocationManager::useMetricUnits()) {
                        snprintf(altPart, sizeof(altPart), " %.0fm", altM);
                    } else {
                        snprintf(altPart, sizeof(altPart), " %.0fft", altM / Units::FT_TO_M);
                    }
                }
                snprintf(gpsLine, sizeof(gpsLine), "%.5f%c %.5f%c%s",
                          fabs(lat), lat >= 0 ? 'N' : 'S', fabs(lon), lon >= 0 ? 'E' : 'W', altPart);
                gfx.setTextDatum(MC_DATUM);
                gfx.setTextColor(TFT_WHITE, TFT_BLACK);
                gfx.drawString(gpsLine, Config::SCREEN_WIDTH / 2, nextRowY);
                gfx.setTextDatum(TL_DATUM);
            }
        }
    }

    void drawWorldMap(TFT_eSPI& gfx, const Layout& L) {
        uint16_t dim = UiTheme::accentColorDimmed(gfx, 0.4f);
        float scaleX = (2.0f * L.radius) / WorldMap::GRID_W;
        float scaleY = (2.0f * L.radius) / WorldMap::GRID_H;
        int32_t radiusSq = (int32_t)(L.radius - 2) * (L.radius - 2);

        for (uint8_t row = 0; row < WorldMap::GRID_H; row++) {
            uint64_t bits = WorldMap::ROWS[row];
            if (bits == 0) continue;
            for (uint8_t col = 0; col < WorldMap::GRID_W; col++) {
                if (!(bits & (1ULL << (WorldMap::GRID_W - 1 - col)))) continue;

                int16_t px = L.cx - L.radius + (int16_t)((col + 0.5f) * scaleX);
                int16_t py = L.cy - L.radius + (int16_t)((row + 0.5f) * scaleY);

                int16_t dx = px - L.cx;
                int16_t dy = py - L.cy;
                if ((int32_t)dx * dx + (int32_t)dy * dy > radiusSq) continue;

                gfx.drawPixel(px, py, dim);
            }
        }
    }

    // Startpunkt bewusst NICHT (L.cx,L.cy) selbst, sondern ein paar Pixel
    // weiter aussen (INNER_RADIUS) - sonst zeichnet/loescht die Sweep-Linie
    // bei JEDEM Tick (alle 80ms, unabhaengig vom aktuellen Winkel) exakt
    // durch den Mittelpunkt. Ein Flugzeug direkt ueber dem eigenen Standort
    // (Distanz nahe 0) faellt mit seinem Marker praktisch auf genau diesen
    // Punkt - die Sweep-Linie ueberschrieb ihn dadurch bei jedem einzelnen
    // Tick kurz, bevor die spaeter im selben tick()-Aufruf laufende
    // Marker-Neuzeichnung ihn wiederherstellte. Da alle Zeichenschritte
    // sofort per SPI geschrieben werden (kein Framebuffer), war dieser
    // kurze Zwischenzustand als staendiges Blinken statt einer stabilen
    // Silhouette sichtbar (Alex' Meldung) - bei Flugzeugen ausserhalb des
    // Zentrums faellt das nicht auf, weil die Sweep-Linie ihre Position nur
    // einmal pro Umdrehung kurz kreuzt. INNER_RADIUS=4 liegt knapp
    // ausserhalb des 3px-weissen Mittelpunkt-Markers (siehe
    // tft.fillCircle(L.cx, L.cy, 3, TFT_WHITE) in render()/tick()), der
    // optische Uebergang bleibt dadurch nahtlos.
    constexpr int16_t SWEEP_INNER_RADIUS = 4;

    void drawSweepLine(TFT_eSPI& gfx, const Layout& L, float angleDeg, uint16_t color) {
        double rad = angleDeg * DEG_TO_RAD;
        int16_t x1 = L.cx + (int16_t)(SWEEP_INNER_RADIUS * sin(rad));
        int16_t y1 = L.cy - (int16_t)(SWEEP_INNER_RADIUS * cos(rad));
        int16_t x2 = L.cx + (int16_t)(L.radius * sin(rad));
        int16_t y2 = L.cy - (int16_t)(L.radius * cos(rad));
        gfx.drawLine(x1, y1, x2, y2, color);
    }

    // "Klassik-Radar", Teil 1: Kometenschweif hinter der Sweep-Linie
    // (SettingsStore::classicRadarEnabled()). Erweitert die bestehende
    // drawSweepLine() um mehrere zusaetzliche, blasser werdende Segmente
    // HINTER der aktuellen Sweep-Position - ruft dafuer drawSweepLine()
    // in einer Schleife bei mehreren Winkeln auf, anstatt eine eigene,
    // unabhaengige Zeichenroutine zu erfinden. Nutzt exakt denselben
    // Rotationsmechanismus/dieselbe Winkelgeschwindigkeit wie die normale
    // Sweep-Linie (der Aufrufer uebergibt einfach sweepAngleDeg bzw.
    // prevSweepAngleDeg wie gehabt) - es gibt keine zweite, unabhaengige
    // Animation. Jedes Segment nutzt intern denselben L.radius-Bezug wie
    // drawSweepLine() selbst, bleibt also strukturell garantiert innerhalb
    // der Kreisflaeche, exakt wie die normale Sweep-Linie.
    constexpr uint8_t SWEEP_TAIL_SEGMENTS = 8;
    constexpr float SWEEP_TAIL_SPAN_DEG = 24.0f;

    void drawSweepTail(TFT_eSPI& gfx, const Layout& L, float tipAngleDeg, uint16_t baseColor) {
        for (uint8_t i = 0; i < SWEEP_TAIL_SEGMENTS; i++) {
            float t = (float)i / (float)(SWEEP_TAIL_SEGMENTS - 1);
            float segAngle = tipAngleDeg - t * SWEEP_TAIL_SPAN_DEG;
            uint16_t segColor = (i == 0) ? baseColor : scaleColorBrightness(baseColor, 1.0f - t);
            drawSweepLine(gfx, L, segAngle, segColor);
        }
    }

    // Loescht denselben Winkelbereich, den drawSweepTail() fuer dieselbe
    // Spitzenposition gezeichnet haette - aufgerufen mit der ALTEN
    // Sweep-Position, symmetrisch zum bisherigen Erase-Aufruf von
    // drawSweepLine(..., TFT_BLACK) bei der einfachen Linie.
    void eraseSweepTail(TFT_eSPI& gfx, const Layout& L, float tipAngleDeg) {
        for (uint8_t i = 0; i < SWEEP_TAIL_SEGMENTS; i++) {
            float t = (float)i / (float)(SWEEP_TAIL_SEGMENTS - 1);
            float segAngle = tipAngleDeg - t * SWEEP_TAIL_SPAN_DEG;
            drawSweepLine(gfx, L, segAngle, TFT_BLACK);
        }
    }

    // rotationOffsetDeg (Default 0 = bisheriges Verhalten) dreht Kreuzlinien/
    // Speichen/N-S-E-W-Beschriftung gemeinsam um
    // denselben Winkel wie die Flugzeug-Marker (siehe RadarMath::toScreen())
    // - fuer den "Follow-Me Modus", der das ganze Radarbild auf die aktuelle
    // Fahrtrichtung ausrichtet statt fest auf Norden. Bei 0 Grad IDENTISCH
    // zum vorherigen, rein achsenparallelen Kreuz (dort weiterhin
    // drawFastHLine/VLine statt der rotierten drawLine()-Variante, minimal
    // schneller/schaerfer - kein Grund, den unrotierten Standardfall
    // unnoetig zu verlangsamen). Die vier Himmelsrichtungs-Labels sitzen bei
    // Rotation absichtlich ALLE auf demselben Innenradius wie bisher nur E/W
    // (radius-10, statt N aussen/S+E+W innen wie im urspruenglichen
    // unrotierten Layout) - bei beliebigem Drehwinkel koennte sonst jedes
    // der vier Labels je nach aktueller Fahrtrichtung mal aussen, mal innen
    // landen und mit Kopf-/Infozeile kollidieren.
    void drawStaticBackground(TFT_eSPI& gfx, const Layout& L, float rangeKm, float rotationOffsetDeg = 0.0f) {
        gfx.drawCircle(L.cx, L.cy, L.radius, TFT_DARKGREY);
        gfx.drawCircle(L.cx, L.cy, L.radius * 2 / 3, TFT_DARKGREY);
        gfx.drawCircle(L.cx, L.cy, L.radius / 3, TFT_DARKGREY);

        if (rotationOffsetDeg == 0.0f) {
            gfx.drawFastHLine(L.cx - L.radius, L.cy, L.radius * 2, TFT_DARKGREY);
            gfx.drawFastVLine(L.cx, L.cy - L.radius, L.radius * 2, TFT_DARKGREY);
        } else {
            constexpr int16_t CROSS_ANGLES_DEG[4] = {0, 90, 180, 270};
            for (uint8_t i = 0; i < 4; i++) {
                double rad = (double)(CROSS_ANGLES_DEG[i] - rotationOffsetDeg) * DEG_TO_RAD;
                int16_t x2 = L.cx + (int16_t)(L.radius * sin(rad));
                int16_t y2 = L.cy - (int16_t)(L.radius * cos(rad));
                gfx.drawLine(L.cx, L.cy, x2, y2, TFT_DARKGREY);
            }
        }

        // "Klassik-Radar", Teil 2: zusaetzliche Rasterspeichen alle 30 Grad
        // (SettingsStore::classicRadarEnabled()) - die 4 Hauptrichtungen
        // (0/90/180/270 Grad, N/S/E/W) sind bereits durch die Kreuzlinien
        // oben abgedeckt, hier nur die 8 dazwischenliegenden Winkel
        // (30/60/120/150/210/240/300/330). Deutlich dezenter als die
        // Hauptlinie (gedaempftes Grau statt TFT_DARKGREY, TFT_eSPI kennt
        // keine variable Linienstaerke). Statisch (keine Animation) -
        // deshalb hier in drawStaticBackground() statt in tick(), laeuft
        // aber trotzdem jeden 80ms-Tick mit, da diese Funktion ohnehin bei
        // jedem Sweep-Restore neu aufgerufen wird (siehe tick() unten).
        // Gleicher Radius-Bezug (L.radius) wie die Sweep-Linie/Kreuzlinien
        // - dadurch strukturell auf die Kreisflaeche begrenzt, kein
        // separater Clip-Check noetig.
        if (SettingsStore::classicRadarEnabled()) {
            uint16_t spokeColor = scaleColorBrightness(TFT_DARKGREY, 0.45f);
            constexpr int16_t SPOKE_ANGLES_DEG[8] = {30, 60, 120, 150, 210, 240, 300, 330};
            for (uint8_t i = 0; i < 8; i++) {
                double rad = (double)(SPOKE_ANGLES_DEG[i] - rotationOffsetDeg) * DEG_TO_RAD;
                int16_t x2 = L.cx + (int16_t)(L.radius * sin(rad));
                int16_t y2 = L.cy - (int16_t)(L.radius * cos(rad));
                gfx.drawLine(L.cx, L.cy, x2, y2, spokeColor);
            }
        }

        gfx.setTextColor(TFT_DARKGREY, TFT_BLACK);
        gfx.setTextDatum(MC_DATUM);
        if (rotationOffsetDeg == 0.0f) {
            gfx.drawString("N", L.cx, L.cy - L.radius - 8);
            gfx.drawString("S", L.cx, L.cy + L.radius - 10);
            gfx.drawString("E", L.cx + L.radius - 10, L.cy);
            gfx.drawString("W", L.cx - L.radius + 10, L.cy);
        } else {
            constexpr const char* COMPASS_LABELS[4] = {"N", "E", "S", "W"};
            for (uint8_t i = 0; i < 4; i++) {
                double rad = (double)(i * 90 - rotationOffsetDeg) * DEG_TO_RAD;
                int16_t lx = L.cx + (int16_t)((L.radius - 10) * sin(rad));
                int16_t ly = L.cy - (int16_t)((L.radius - 10) * cos(rad));
                gfx.drawString(COMPASS_LABELS[i], lx, ly);
            }
        }

        // Ring-Beschriftungen: JEDER der drei Entfernungsringe (1/3, 2/3, Aussenrand) zeigt seine Distanz
        // MIT Einheit direkt neben dem Ring ("17km" / "33km" / "50km" bzw. "nm"). Einheit und Umrechnung
        // exakt wie beim Range-Button unten und der Legende: Menue > Einheiten (LocationManager::
        // useMetricUnits()), metrisch km, sonst Units::kmToNm() mit "nm" (nicht mi - sonst stuende am
        // Aussenring etwas anderes als auf dem Range-Button). Format "%.0f" + Einheit wie dort, keine
        // neuen Texte. Die Zahlen sitzen FEST senkrecht ueber dem Ringscheitel (Bildschirm-oben, auch im
        // Follow-Me-Modus nicht mitgedreht), knapp ueber der Ringlinie und rechts neben der Nord-/Kreuz-
        // Linie (x + 8, so ueberdeckt weder die Linie noch das "N" am Aussenring etwas); dezente Schrift
        // (TFT_DARKGREY, Standardgroesse wie die Himmelsrichtungen). Gezeichnet wird im statischen
        // Hintergrund, Flugzeug-Symbole kommen danach und liegen immer darueber.
        bool metric = LocationManager::useMetricUnits();
        const float ringKm[3] = { rangeKm / 3.0f, rangeKm * 2.0f / 3.0f, rangeKm };
        const int16_t ringR[3] = { (int16_t)(L.radius / 3), (int16_t)(L.radius * 2 / 3), L.radius };
        for (uint8_t i = 0; i < 3; i++) {
            char ringLabel[10];
            if (metric) snprintf(ringLabel, sizeof(ringLabel), "%.0fkm", ringKm[i]);
            else snprintf(ringLabel, sizeof(ringLabel), "%.0fnm", Units::kmToNm(ringKm[i]));
            const int16_t tw = gfx.textWidth(ringLabel);
            gfx.drawString(ringLabel, (int16_t)(L.cx + 8 + tw / 2), (int16_t)(L.cy - ringR[i] - 8));   // y wie das "N" am Aussenring
        }
        gfx.setTextDatum(TL_DATUM);
    }

    // Scanlinien-Overlay: immer aktiv, kein Schalter. Rein optisch,
    // angelehnt an alte CRT-/Radarmonitore. WICHTIGER FIX: die erste Fassung zeichnete
    // ueber den GESAMTEN Bildschirm (y=0 bis SCREEN_HEIGHT, volle Breite) -
    // dadurch wurden auch der "Menu"-Button in der Kopfzeile und die
    // Reichweiten-Anzeige/Info-Zeile unten von den Scanlinien-Punkten
    // durchloechert, sichtbar als optisch "kaputter"/unterbrochener Text
    // (von Alex per Screenshot gemeldet). Das Overlay soll aber laut
    // Auftrag NUR ueber der eigentlichen Radarkreis-Flaeche liegen - jetzt
    // per Distanz-Check (dx^2+dy^2 <= radius^2) strikt auf den Kreis
    // begrenzt, Buttons/Kopfzeile/Info-Zeile liegen alle AUSSERHALB des
    // Kreises und werden dadurch nie mehr beruehrt. TFT_eSPI kann auf
    // diesem Board keine Pixel zuverlaessig zuruecklesen (readPixel/
    // readRect setzt funktionierendes MISO voraus, was auf den meisten
    // CYD-Boards nicht verlaesslich verdrahtet ist) - deshalb KEIN echtes
    // Alpha-Blending, sondern ein gestreutes Punktmuster (nur jeder 2. Pixel
    // in jeder 3. Zeile wird schwarz uebermalt, mit zeilenweise
    // wechselndem Versatz gegen ein starres Streifenmuster/Moire). Wird
    // bewusst nur am ENDE von render() aufgerufen (voller Redraw bei
    // echter Datenaenderung/Tap), NICHT in tick() (80ms-Takt) - ein neuer
    // Durchlauf nach jedem vollen render() reicht fuer den gewuenschten
    // "immer sichtbaren" Eindruck, ohne den schnellen Tick zusaetzlich zu
    // belasten.
    void drawScanlines(TFT_eSPI& gfx, const Layout& L) {
        int16_t y0 = L.cy - L.radius;
        int16_t y1 = L.cy + L.radius;
        int32_t radiusSq = (int32_t)L.radius * L.radius;
        for (int16_t y = y0; y <= y1; y += 3) {
            int16_t xOffset = ((y - y0) / 3) % 2;
            for (int16_t x = L.cx - L.radius + xOffset; x <= L.cx + L.radius; x += 2) {
                int32_t dx = x - L.cx, dy = y - L.cy;
                if (dx * dx + dy * dy > radiusSq) continue;
                gfx.drawPixel(x, y, TFT_BLACK);
            }
        }
    }

    // Laufschrift-Zustand fuer EINE Detail-Panel-Zeile - gleiches
    // Grundprinzip wie InfoMarquee oben, aber das Detail-Panel hat bis zu
    // neun solcher Zeilen gleichzeitig (Airline, Modell, Typ, Hoehe,
    // Geschw., Steig-/Sinkrate, Distanz/Peilung, Squawk, Sitzplaetze),
    // deshalb ein eigener Zustand pro Zeile statt einer einzigen globalen
    // Instanz. y/h/maxWidth/fg merken sich die Zeilen-Geometrie, damit
    // tickDetailPanelMarquees() (siehe unten) ohne Zusatzparameter weiss,
    // wo/wie jede Zeile neu zu zeichnen ist.
    struct LineMarquee {
        String text;
        String ring;
        bool needsScroll = false;
        int32_t charOffset = 0;
        uint32_t lastStepMs = 0;
        int16_t y = 0, h = 0, maxWidth = 0;
        uint16_t fg = TFT_GREEN;
    };

    // Die drei moeglichen Inhalte der letzten Panel-Zeile (siehe
    // drawDetailPanel()) - als uint8_t in PanelState::lastLineKind
    // gespeichert statt als Enum-Member direkt, um die Struct-Definition
    // nicht von dieser Enum-Deklaration abhaengig zu machen.
    enum class LastLineKind : uint8_t { Notable, Approach, TapClose };

    struct PanelState {
        bool valid = false;
        char hex[7] = {0};
        String callsignText;
        // Rohes Rufzeichen (nicht der ggf. auf den Hex-Code zurueckfallende
        // Anzeigetext callsignText oben) - vom QR-Button gebraucht (siehe
        // qrButtonRect()/runFlightQrScreen() weiter unten), da handleTap()
        // keinen direkten Zugriff auf das aktuell ausgewaehlte Aircraft-
        // Objekt hat, sondern nur auf diesen zwischengespeicherten Zustand.
        char callsign[9] = {0};
        char reg[9] = {0};
        LineMarquee airline, model, type, route, alt, speed, climb, distHeading, squawk, seats;
        // Marquee-Zustand fuer den Best-Effort-Anflug-Hinweis (siehe
        // drawDetailPanel(), LastLineKind::Approach) - eigenes Feld statt
        // Wiederverwendung eines der zehn Felder oben, da diese Zeile eine
        // von DREI moeglichen Inhalten derselben letzten Panel-Zeile ist
        // (Militaer-/Behoerden-Legende > Anflug-Hinweis > "Antippen zum
        // Schliessen", siehe dortiger Kommentar) und ihr eigenes
        // Marquee-Timing braucht, unabhaengig davon, ob sie gerade aktiv
        // ist.
        LineMarquee approach;
        // Verfolgt den zuletzt gezeichneten Zustand der letzten Panel-Zeile
        // (jetzt drei statt zwei moegliche Inhalte, siehe LastLineKind in
        // drawDetailPanel()) - ermoeglicht ein Neuzeichnen dieser einen
        // Zeile, wenn sich z.B. der Squawk waehrend der Anzeige aendert,
        // ohne bei JEDEM Aufruf pauschal neu zu zeichnen (gleiches
        // Sparsamkeits-Prinzip wie bei den LineMarquee-Feldern oben).
        uint8_t lastLineKind = 0xFF; // Sentinel: noch nie gezeichnet
        bool notableInitialized = false;
    };
    PanelState lastPanel;

    // Zuletzt bekannte Live-Daten (Hoehe, Speed, Squawk, Peilung usw.) des
    // aktuell ausgewaehlten Flugzeugs - bleibt bestehen, auch wenn das
    // Flugzeug die AircraftTable verlaesst (z.B. aus der eingestellten
    // Reichweite herausfliegt). Das Detail-Panel soll sich NUR noch durch
    // manuelles Antippen schliessen lassen, nicht mehr automatisch, sobald
    // das Flugzeug im Hintergrund nicht mehr getrackt wird (Alex'
    // Bugmeldung: das Panel schloss sich vorher waehrend des Lesens bzw.
    // waehrend der 8-11s dauernden Modell-/Routenaufloesung). Ohne frische
    // Daten (Flugzeug nicht mehr in der Tabelle) werden diese eingefrorenen
    // Werte einfach weiterverwendet, siehe render() unten.
    Aircraft lastKnownAircraft{};

    // Siehe consumeHeaderRedrawFlag()/qrButtonRect()-Zweig in handleTap()
    // unten - true, solange der Flug-QR-Code-Screen die Kopfzeile
    // ueberschrieben hat und noch niemand drawHeader()/updateStatusLine()
    // deswegen erneut aufgerufen hat.
    bool headerRedrawNeeded = false;

    // Kleiner "QR"-Button oben rechts im Detail-Panel (siehe
    // drawDetailPanel()/handleTap() weiter unten) - oeffnet einen
    // Vollbild-QR-Code mit einem Live-Tracking-Link fuer den aktuell
    // angezeigten Flug. Eigene Funktion, da sowohl beim Zeichnen als auch
    // beim Antippen exakt dieselbe Flaeche gebraucht wird.
    Rect qrButtonRect(int16_t panelTop) {
        return {(int16_t)(Config::SCREEN_WIDTH - 42), (int16_t)(panelTop + 4), 38, 24};
    }

    // Kleiner "+WL"/"-WL"-Button direkt links neben dem QR-Button (siehe
    // drawDetailPanel()/handleTap() weiter unten) - fuegt das aktuell
    // angezeigte Flugzeug per einem Tipp zur Beobachtungsliste
    // (AircraftWatchlist) hinzu bzw. entfernt es wieder, statt den Umweg
    // ueber Menue > Flugoptionen > Beobachtungsliste mit manueller
    // Rufzeichen-Eingabe zu gehen. Gleiche Hoehe/Breite wie der QR-Button,
    // 4px Abstand dazwischen.
    Rect watchlistButtonRect(int16_t panelTop) {
        Rect qr = qrButtonRect(panelTop);
        return {(int16_t)(qr.x - 4 - 38), qr.y, 38, 24};
    }

    // Trefferflaeche der Route-Zeile im Detail-Panel (Herkunft/Ziel) - macht
    // sie antippbar, um ICAO/IATA-Flughafencodes direkt umzuschalten
    // (SettingsStore::useIataAirportCodes()), als schnellerer Weg neben dem
    // Menuepfad Land/Region > Einheiten, der Alex zu verschachtelt war.
    // Beide Wege schalten dieselbe gespeicherte Einstellung um. Geometrie
    // folgt exakt dem festen Zeilen-Layout in drawDetailPanel(): Callsign
    // bei panelTop+26 (+30 Abstand danach), dann Airline/Modell/Typ je
    // LINE_H=22 vor der Route-Zeile.
    Rect routeRowRect(int16_t panelTop) {
        constexpr int16_t LINE_H = 22;
        int16_t routeY = (int16_t)(panelTop + 26 + 30 + LINE_H * 3);
        return {0, (int16_t)(routeY - 14), Config::SCREEN_WIDTH, LINE_H};
    }

    // Zeichnet eine Detail-Panel-Zeile NEU, wenn sich ihr Text geaendert
    // hat (oder das Panel komplett neu aufgebaut wird) - merkt sich dabei
    // auch, ob der Text zu breit fuer die verfuegbare Breite ist
    // (needsScroll) und baut bei Bedarf den Ring-Puffer fuer die
    // Laufschrift auf (gleiches Muster wie infoMarqueeWindow() oben).
    // Passt zu breite Zeilen ("Modell: ...", "Distanz: ...") NICHT mehr
    // mit "..." ab, sondern laesst sie horizontal durchscrollen - siehe
    // tickDetailPanelMarquees() weiter unten fuer den Teil, der das
    // tatsaechliche Weiterscrollen zwischen zwei Datenaktualisierungen
    // uebernimmt (render() liefert i.d.R. nur alle ~300ms neue Werte,
    // das waere fuer eine fluessige Laufschrift viel zu selten).
    void updateMarqueeLine(TFT_eSPI& gfx, int16_t y, int16_t h, int16_t maxWidth,
                            uint16_t fg, LineMarquee& m, const String& newText, bool forceFull) {
        // Geometrie/Farbe IMMER aktualisieren (auch ohne Textaenderung) -
        // tickDetailPanelMarquees() braucht diese Werte, um beim naechsten
        // Scroll-Schritt an der richtigen Stelle neu zu zeichnen.
        m.y = y;
        m.h = h;
        m.maxWidth = maxWidth;
        m.fg = fg;

        if (!forceFull && m.text == newText) return;

        // Scroll-Fortschritt NICHT bei jeder Textaenderung auf 0
        // zuruecksetzen (Alex' Meldung: die Distanz/Kurs/Peilungs-Zeile
        // aendert sich durch die Fliesskomma-Werte praktisch bei JEDEM
        // ADS-B-Update - alle ~10s, FETCH_INTERVAL_MS - obwohl eine
        // komplette Scroll-Runde bei 200ms/Zeichen (INFO_MARQUEE_STEP_MS)
        // und ueber 70 Zeichen Laenge ca. 15s braucht. Der bisherige
        // bedingungslose Reset unterbrach die Runde dadurch systematisch
        // immer an praktisch derselben fruehen Stelle, bevor der Distanz-
        // Wert bzw. der Rest der Zeile je sichtbar wurde. Reset bleibt nur
        // fuer die Faelle sinnvoll/noetig, in denen der bisherige
        // Fortschritt gar nicht mehr zur neuen Zeile passt: komplett neu
        // aufgebautes Panel (forceFull), eine Zeile, die vorher NICHT
        // scrollen musste (kein sinnvoller Fortschritt vorhanden), oder ein
        // Fortschritt, der wegen einer jetzt kuerzeren Zeile ausserhalb des
        // gueltigen Bereichs laege.
        bool wasScrolling = m.needsScroll;
        int32_t preservedOffset = m.charOffset;

        m.text = newText;
        m.needsScroll = gfx.textWidth(newText) > maxWidth;
        String withGap = newText + "   "; // 3 Leerzeichen Luecke vor der Wiederholung
        m.ring = withGap + withGap;
        m.lastStepMs = millis();

        if (forceFull || !wasScrolling || !m.needsScroll) {
            m.charOffset = 0;
        } else {
            int32_t singleLen = (int32_t)m.text.length() + 3;
            m.charOffset = (preservedOffset < singleLen) ? preservedOffset : 0;
        }

        gfx.fillRect(0, y - 14, Config::SCREEN_WIDTH, h, TFT_BLACK);
        gfx.setTextColor(fg, TFT_BLACK);
        gfx.setCursor(8, y);
        gfx.print(m.needsScroll ? infoMarqueeWindow(gfx, m.ring, m.charOffset, maxWidth) : newText);
    }

    // Laesst eine einzelne Detail-Panel-Zeile weiterscrollen, falls sie zu
    // breit ist (needsScroll) und genug Zeit seit dem letzten Schritt
    // vergangen ist - sonst passiert nichts (kein unnoetiges Neuzeichnen
    // fuer Zeilen, die ohnehin komplett passen). Wird von
    // tickDetailPanelMarquees() fuer alle neun Zeilen aufgerufen.
    void advanceAndDrawMarqueeLine(TFT_eSPI& gfx, LineMarquee& m) {
        if (!m.needsScroll) return;

        uint32_t now = millis();
        if (now - m.lastStepMs < INFO_MARQUEE_STEP_MS) return;
        m.lastStepMs = now;

        m.charOffset++;
        int32_t singleLen = (int32_t)m.text.length() + 3;
        if (m.charOffset >= singleLen) m.charOffset = 0;

        gfx.fillRect(0, m.y - 14, Config::SCREEN_WIDTH, m.h, TFT_BLACK);
        gfx.setTextColor(m.fg, TFT_BLACK);
        gfx.setCursor(8, m.y);
        gfx.print(infoMarqueeWindow(gfx, m.ring, m.charOffset, m.maxWidth));
    }

    // Laesst alle Detail-Panel-Zeilen weiterscrollen - waehrend das Panel
    // offen ist, ruft tick() (alle ~80ms) das hier auf, DAZWISCHEN also
    // viel oefter als render() (das nur bei neuen Flugzeug-Daten,
    // ~alle 300ms, feuert) neue Werte liefert. Ohne diesen zusaetzlichen
    // Aufruf wuerde eine lange Zeile bei jedem render()-Aufruf zwar einen
    // Schritt weiterspringen, aber nicht fluessig durchlaufen.
    void tickDetailPanelMarquees(TFT_eSPI& gfx) {
        if (!lastPanel.valid) return;
        advanceAndDrawMarqueeLine(gfx, lastPanel.airline);
        advanceAndDrawMarqueeLine(gfx, lastPanel.model);
        advanceAndDrawMarqueeLine(gfx, lastPanel.type);
        advanceAndDrawMarqueeLine(gfx, lastPanel.route);
        advanceAndDrawMarqueeLine(gfx, lastPanel.alt);
        advanceAndDrawMarqueeLine(gfx, lastPanel.speed);
        advanceAndDrawMarqueeLine(gfx, lastPanel.climb);
        advanceAndDrawMarqueeLine(gfx, lastPanel.distHeading);
        advanceAndDrawMarqueeLine(gfx, lastPanel.squawk);
        advanceAndDrawMarqueeLine(gfx, lastPanel.seats);
        advanceAndDrawMarqueeLine(gfx, lastPanel.approach);
    }

    void drawDetailPanel(TFT_eSPI& gfx, Aircraft& a, int16_t contentTop) {
        AirlineLookup::resolve(a);
        AircraftDetails::Info details = AircraftDetails::get(a.hex);

        int16_t panelTop = Config::SCREEN_HEIGHT - DETAIL_PANEL_H;
        constexpr int16_t textMaxWidth = Config::SCREEN_WIDTH - 16;
        constexpr int16_t LINE_H = 22;

        bool forceFull = !lastPanel.valid || strcmp(lastPanel.hex, a.hex) != 0;
        if (forceFull) {
            // BUGFIX (Alex' Meldung, sichtbar seit das Panel dauerhaft offen
            // bleibt statt automatisch zu schliessen): ein Flugzeug-Label
            // nahe des oberen Radarkreis-Rands reicht laut TOP_LABEL_MARGIN
            // in computeLayout() bis knapp an contentTop heran - der
            // schmale Streifen zwischen contentTop und panelTop wurde
            // bisher NICHT mitgeloescht (nur panelTop.. abwaerts), ein dort
            // zuvor gezeichnetes Rufzeichen blieb deshalb als Rest sichtbar.
            // Jetzt wird der GESAMTE Inhaltsbereich ab contentTop
            // geschwaerzt, der sichtbare Rahmen bleibt trotzdem exakt auf
            // die Panel-Box (panelTop..) begrenzt.
            gfx.fillRect(0, contentTop, Config::SCREEN_WIDTH, (int16_t)(Config::SCREEN_HEIGHT - contentTop), TFT_BLACK);
            gfx.drawRect(0, panelTop, Config::SCREEN_WIDTH, DETAIL_PANEL_H, themeBaseColor(gfx));
            lastPanel = PanelState{};
            strncpy(lastPanel.hex, a.hex, sizeof(lastPanel.hex) - 1);
        }

        int16_t y = panelTop + 26;

        {
            // Reserviert rechts Platz fuer QR- UND Beobachtungslisten-Button
            // (siehe qrButtonRect()/watchlistButtonRect()) frei, damit ein
            // langes Rufzeichen nicht darunter/dahinter verschwindet -
            // direkt aus watchlistButtonRect(panelTop).x berechnet (statt
            // eines fest verdrahteten Breitenwerts), da dieser Button jetzt
            // die linke Kante der reservierten Flaeche markiert.
            String txt = a.callsign[0] ? a.callsign : a.hex;
            bool callsignChanged = forceFull || lastPanel.callsignText != txt;
            if (callsignChanged) {
                gfx.fillRect(0, y - 22, Config::SCREEN_WIDTH, 28, TFT_BLACK);
                gfx.setTextColor(themeBaseColor(gfx), TFT_BLACK);
                gfx.setTextSize(2);
                int16_t callsignMaxW = a.callsign[0] ? (int16_t)(watchlistButtonRect(panelTop).x - 14) : textMaxWidth;
                printLineTruncated(gfx, 8, y, callsignMaxW, txt);
                gfx.setTextSize(1);
                lastPanel.callsignText = txt;
                strncpy(lastPanel.callsign, a.callsign, sizeof(lastPanel.callsign) - 1);
                lastPanel.callsign[sizeof(lastPanel.callsign) - 1] = 0;
                strncpy(lastPanel.reg, a.reg, sizeof(lastPanel.reg) - 1);
                lastPanel.reg[sizeof(lastPanel.reg) - 1] = 0;

                // QR-Button neu zeichnen, wann immer diese Zeile neu
                // gezeichnet wird (nicht nur bei forceFull) - sonst koennte
                // ein spaeteres Aendern NUR des Rufzeichens (z.B. ADS-B
                // liefert es live nach) den Button versehentlich
                // ueberschreiben, ohne ihn wieder herzustellen. Nur
                // sichtbar, wenn ueberhaupt ein Rufzeichen bekannt ist -
                // ohne Rufzeichen liesse sich kein sinnvoller
                // Live-Tracking-Link bilden (z.B. bei manchen
                // Sichtflug-Maschinen).
                if (a.callsign[0]) {
                    // Voll gefuellter Button (statt nur eines duennen
                    // Rahmens wie vorher) - der reine Umriss ging im
                    // sonstigen grafischen "Rauschen" des Panels (Sterne,
                    // Rahmenlinien) fast unter und wurde kaum bemerkt.
                    // Gefuellter Hintergrund in der Themenfarbe + schwarze
                    // Schrift sorgt fuer deutlich mehr Kontrast/Auffaelligkeit.
                    Rect qrBtn = qrButtonRect(panelTop);
                    gfx.fillRoundRect(qrBtn.x, qrBtn.y, qrBtn.w, qrBtn.h, 4, themeBaseColor(gfx));
                    gfx.setTextDatum(MC_DATUM);
                    gfx.setTextColor(TFT_BLACK, themeBaseColor(gfx));
                    gfx.drawString("QR", qrBtn.x + qrBtn.w / 2, qrBtn.y + qrBtn.h / 2);
                    gfx.setTextDatum(TL_DATUM);

                    // Beobachtungslisten-Button direkt links daneben - zeigt
                    // "+" oder "-" je nach Beobachtungsstatus, ABER das ist
                    // rein informativ (nur das Symbol aendert sich).
                    // Antippen bleibt in handleTap() unveraendert: fuegt ueber
                    // AircraftWatchlist::addWatched() hinzu, falls noch nicht
                    // drauf, und springt danach immer in den
                    // Beobachtungslisten-Screen - kein direktes Entfernen ueber
                    // diesen Button (frueherer Ansatz hatte einen Bug: das
                    // rohe Rufzeichen aus dem Detail-Panel stimmte oft nicht
                    // exakt mit der intern normalisierten Version in
                    // AircraftWatchlist ueberein, siehe normalize() in
                    // aircraft_watchlist.cpp - dadurch schlug das direkte
                    // Entfernen oft fehl). Entfernen geschieht weiterhin nur
                    // im Beobachtungslisten-Screen selbst ueber das
                    // vorhandene "X". Gleicher visueller Stil wie der
                    // QR-Button.
                    Rect wlBtn = watchlistButtonRect(panelTop);
                    gfx.fillRoundRect(wlBtn.x, wlBtn.y, wlBtn.w, wlBtn.h, 4, themeBaseColor(gfx));
                    gfx.setTextDatum(MC_DATUM);
                    gfx.setTextColor(TFT_BLACK, themeBaseColor(gfx));
                    const char* wlSymbol = AircraftWatchlist::isWatched(a.callsign) ? "-" : "+";
                    gfx.drawString(wlSymbol, wlBtn.x + wlBtn.w / 2, wlBtn.y + wlBtn.h / 2);
                    gfx.setTextDatum(TL_DATUM);
                }
            }
        }
        y += 30;

        updateMarqueeLine(gfx, y, LINE_H, textMaxWidth, themeBaseColor(gfx), lastPanel.airline,
                   String(a.airlineName), forceFull);
        y += LINE_H;

        String modelLine = details.loading
            ? String(I18n::t(StringId::DETAIL_MODEL)) + I18n::t(StringId::DETAIL_LOADING_DOTS)
            : String(I18n::t(StringId::DETAIL_MODEL)) + (details.model[0] ? details.model : I18n::t(StringId::DETAIL_UNKNOWN));
        updateMarqueeLine(gfx, y, LINE_H, textMaxWidth, themeBaseColor(gfx), lastPanel.model, modelLine, forceFull);
        y += LINE_H;

        String typeLine = String(I18n::t(StringId::DETAIL_TYPE)) + (a.typeCode[0] ? a.typeCode : I18n::t(StringId::DETAIL_UNKNOWN));
        // Herkunftsland aus dem ICAO-24-Bit-Hex-Bereich (hex_country.h,
        // Alex' Wunsch) haengt aus demselben Platzgrund wie Phase/
        // Datenqualitaet an eine bestehende Zeile an - hier an die Typ-
        // Zeile (beides kurze, statische Identitaets-Angaben). Registrierung
        // (a.reg) wird bislang nirgends im Panel angezeigt, deshalb NUR das
        // Land angehaengt, kein "REG:"-Zusatz. Nichts angehaengt, wenn der
        // Hex-Code keinem der hinterlegten Bereiche zugeordnet werden kann
        // (siehe HexCountry::lookup()) - keine geratene Angabe.
        const char* country = HexCountry::lookup(a.hex);
        if (country) {
            typeLine += "  ";
            typeLine += I18n::t(StringId::DETAIL_COUNTRY_PREFIX);
            typeLine += country;
        }
        updateMarqueeLine(gfx, y, LINE_H, textMaxWidth, themeBaseColor(gfx), lastPanel.type, typeLine, forceFull);
        y += LINE_H;

        // Start-/Zielflughafen (ICAO-Code) ueber AircraftDetails::get() -
        // wird zusammen mit dem Modell abgefragt (siehe aircraft_details.cpp),
        // aber ueber das Rufzeichen statt den Hex-Code aufgeloest. Ohne
        // Rufzeichen (z.B. manche Sichtflug-Maschinen) bleibt die Route
        // grundsaetzlich unbekannt, kein Abruf noetig.
        String routeLine;
        if (!a.callsign[0]) {
            routeLine = String(I18n::t(StringId::DETAIL_ROUTE)) + I18n::t(StringId::DETAIL_UNKNOWN);
        } else if (details.loading) {
            routeLine = String(I18n::t(StringId::DETAIL_ROUTE)) + I18n::t(StringId::DETAIL_LOADING_DOTS);
        } else if (details.routeOrigin[0] && details.routeDest[0]) {
            // IATA-Anzeige (Menue > Land/Region > Einheiten) nur, wenn die
            // Lookup-Kette fuer BEIDE Flughaefen einen IATA-Code geliefert
            // hat (siehe routeOriginIata/routeDestIata in
            // aircraft_details.h) - sonst sauberer Rueckfall auf ICAO,
            // statt einen halb-ICAO/halb-IATA-Mix oder Leerstring zu zeigen.
            bool useIata = SettingsStore::useIataAirportCodes() &&
                           details.routeOriginIata[0] && details.routeDestIata[0];
            const char* origin = useIata ? details.routeOriginIata : details.routeOrigin;
            const char* dest = useIata ? details.routeDestIata : details.routeDest;
            // Kurzes Label dahinter, welches Format gerade angezeigt wird
            // (nicht der jeweils andere Code-Wert) - reine Lesehilfe beim
            // Umschalten per Antippen der Zeile.
            routeLine = String(I18n::t(StringId::DETAIL_ROUTE)) + origin + " -> " + dest +
                        (useIata ? " (IATA)" : " (ICAO)");
        } else {
            routeLine = String(I18n::t(StringId::DETAIL_ROUTE)) + I18n::t(StringId::DETAIL_UNKNOWN);
        }
        updateMarqueeLine(gfx, y, LINE_H, textMaxWidth, themeBaseColor(gfx), lastPanel.route, routeLine, forceFull);
        // Dezente Umrandung zeigt, dass diese Zeile antippbar ist (siehe
        // routeRowRect()/handleTap() - ICAO/IATA-Umschaltung). Jeden
        // Frame neu gezeichnet statt nur bei Textaenderung, da
        // updateMarqueeLine() bei unveraendertem Text (z.B. "unbekannt")
        // gar nichts zeichnet und die Umrandung sonst nach einem Toggle
        // verschwinden wuerde.
        {
            Rect routeRow = routeRowRect(panelTop);
            gfx.drawRoundRect(routeRow.x + 3, routeRow.y + 1, routeRow.w - 6, routeRow.h - 2, 4, themeBaseColor(gfx));
        }
        y += LINE_H;

        // Nur noch EINE Einheit statt beider gleichzeitig, abhaengig vom
        // eingestellten Modus (Menue > Region > Einheiten, siehe
        // SettingsStore::unitsMode() ueber LocationManager::
        // useMetricUnits()) - gleiches Muster wie an anderen
        // Einzel-Einheiten-Stellen im Projekt (z.B. "Naechster Flughafen").
        char buf[48];
        bool metricPanel = LocationManager::useMetricUnits();
        if (metricPanel) {
            snprintf(buf, sizeof(buf), "%s%.0fm", I18n::t(StringId::DETAIL_ALT),
                     Units::feetToMeters((float)a.altBaroFt));
        } else {
            snprintf(buf, sizeof(buf), "%s%.0fft", I18n::t(StringId::DETAIL_ALT), (float)a.altBaroFt);
        }
        String altLine = buf;
        // ADS-B-Datenqualitaet (Alex' Wunsch, computeDataQuality() oben)
        // haengt aus demselben Platzgrund wie die Flugphase an eine
        // bestehende Zeile an - hier an die Hoehen-Zeile statt an die
        // Distanz-/Peilungs-Mega-Zeile weiter unten: die Hoehe ist selbst
        // eines der fuenf geprueften Felder, UND die Hoehen-Zeile ist die
        // kuerzeste bestehende Zeile im Panel, haelt also am ehesten die
        // Chance offen, ohne Scrollen auszukommen (die Distanz-Zeile ist
        // dagegen ohnehin schon die laengste Zeile im Panel). Nur
        // angehaengt, wenn ueberhaupt eine Einordnung sinnvoll ist
        // (DataQuality::None sonst, siehe dortiger Kommentar).
        DataQuality quality = computeDataQuality(a);
        if (quality != DataQuality::None) {
            altLine += "  ";
            altLine += I18n::t(StringId::DETAIL_DATA_QUALITY_PREFIX);
            altLine += dataQualityLabel(quality);
        }
        updateMarqueeLine(gfx, y, LINE_H, textMaxWidth, themeBaseColor(gfx), lastPanel.alt, altLine, forceFull);
        y += LINE_H;

        if (metricPanel) {
            snprintf(buf, sizeof(buf), "%s%.0fkm/h", I18n::t(StringId::DETAIL_SPEED),
                     Units::ktToKmh(a.groundSpeedKt));
        } else {
            snprintf(buf, sizeof(buf), "%s%.0fkt", I18n::t(StringId::DETAIL_SPEED), a.groundSpeedKt);
        }
        String speedLine = buf;

        // Laerm-/Hoerbarkeits-Schaetzung (Alex' Auftrag) - reine
        // Faustregel, KEINE echte Akustik-Simulation. Nutzt die schraege
        // Entfernung (Hypotenuse aus Horizontal-Distanz und Hoehe, nicht
        // nur die horizontale a.distanceKm) als Naeherung fuer den
        // tatsaechlichen Schallweg. Je nach Flugzeugtyp unterschiedliche
        // Hoerbarkeits-Radien: Hubschrauber traditionell am lautesten
        // relativ zur Groesse (daher trotz kleinerer Maschine groesserer
        // Radius als bei normalen Jets), Heavy am lautesten absolut
        // (groesste Triebwerke), Turboprops am leisesten (kein Strahltriebwerk).
        // An die Geschwindigkeits-Zeile angehaengt, da beides Momentaufnahme-
        // Werte des aktuellen Flugs sind - ueber dieselbe robuste Marquee-
        // Pipeline wie jede andere Zeile hier, kein Abschneide-Risiko.
        {
            float altKm = Units::feetToMeters((float)a.altBaroFt) / 1000.0f;
            float slantKm = sqrtf(a.distanceKm * a.distanceKm + altKm * altKm);
            bool rotor = RadarScreen::isRotorcraftCategory(a.category);
            bool heavy = RadarScreen::isHeavyAircraftCategory(a.category);
            float audibleKm, maybeKm;
            if (rotor) { audibleKm = 3.0f; maybeKm = 6.0f; }
            else if (heavy) { audibleKm = 5.0f; maybeKm = 10.0f; }
            else {
                switch (RadarScreen::classifyAircraftType(a.typeCode)) {
                    case RadarScreen::AircraftCategory::Turboprop: audibleKm = 2.0f; maybeKm = 4.0f; break;
                    case RadarScreen::AircraftCategory::PrivateJet: audibleKm = 3.0f; maybeKm = 6.0f; break;
                    case RadarScreen::AircraftCategory::Airliner: audibleKm = 3.5f; maybeKm = 7.0f; break;
                    default: audibleKm = 2.5f; maybeKm = 5.0f; break;
                }
            }
            StringId audibilityId = slantKm <= audibleKm ? StringId::DETAIL_AUDIBLE_LIKELY
                                   : slantKm <= maybeKm   ? StringId::DETAIL_AUDIBLE_MAYBE
                                                           : StringId::DETAIL_AUDIBLE_UNLIKELY;
            speedLine += "  ";
            speedLine += I18n::t(audibilityId);
        }
        updateMarqueeLine(gfx, y, LINE_H, textMaxWidth, themeBaseColor(gfx), lastPanel.speed, speedLine, forceFull);
        y += LINE_H;

        String squawkLine = String(I18n::t(StringId::DETAIL_SQUAWK)) + (a.squawk[0] ? a.squawk : I18n::t(StringId::DETAIL_UNKNOWN));
        updateMarqueeLine(gfx, y, LINE_H, textMaxWidth, themeBaseColor(gfx), lastPanel.squawk, squawkLine, forceFull);
        y += LINE_H;

        String seatsLine = a.estSeats > 0
            ? String(I18n::t(StringId::DETAIL_SEATS_EST)) + a.estSeats
            : String(I18n::t(StringId::DETAIL_SEATS_UNKNOWN));
        updateMarqueeLine(gfx, y, LINE_H, textMaxWidth, themeBaseColor(gfx), lastPanel.seats, seatsLine, forceFull);
        y += LINE_H;

        // Ab hier die beiden Zeilen, die regelmaessig per Marquee scrollen
        // (Alex' Wunsch: statische Zeilen oben zusammen, scrollende Zeilen
        // unten zusammen, direkt vor der letzten Panel-Zeile) - bisher
        // standen sie mitten im Panel zwischen den kurzen, meist
        // unveraenderten Zeilen. Reine Reihenfolge-Aenderung, keine neuen
        // Inhalte.
        String climbLine;
        if (a.vertRateFtMin > 100) {
            snprintf(buf, sizeof(buf), "%s+%dft/min", I18n::t(StringId::DETAIL_CLIMB), a.vertRateFtMin);
            climbLine = buf;
        } else if (a.vertRateFtMin < -100) {
            snprintf(buf, sizeof(buf), "%s%dft/min", I18n::t(StringId::DETAIL_DESCENT), a.vertRateFtMin);
            climbLine = buf;
        } else {
            climbLine = I18n::t(StringId::DETAIL_LEVEL);
        }
        // Flugphase (Alex' Wunsch, computeFlightPhase() oben) haengt aus
        // demselben Platzgrund wie Peilung/Trend/CPA/First-Seen weiter
        // unten an eine bestehende Zeile an, statt eine eigene, zwoelfte
        // Zeile zu bekommen - hier an die Steig-/Sinkflug-Zeile, da
        // inhaltlich am naechsten verwandt (beide leiten sich aus
        // derselben Vertikalrate ab). Nur angehaengt, wenn ueberhaupt eine
        // Phase bestimmbar ist (FlightPhase::None sonst, siehe dortiger
        // Kommentar) - keine geratene Angabe bei zu duennen Daten.
        FlightPhase phase = computeFlightPhase(a);
        if (phase != FlightPhase::None) {
            climbLine += "  ";
            climbLine += I18n::t(StringId::DETAIL_PHASE_PREFIX);
            climbLine += flightPhaseLabel(phase);
        }
        updateMarqueeLine(gfx, y, LINE_H, textMaxWidth, themeBaseColor(gfx), lastPanel.climb, climbLine, forceFull);
        y += LINE_H;

        // Zusaetzlich zu km/nm auch Meilen (mi) - nm allein war fuer
        // Laien-Nutzer aus Ländern mit imperialen Einheiten (v.a. USA)
        // nicht selbsterklaerend, "Meilen" sind dort die gebraeuchlichere
        // Alltags-Distanzeinheit (nm bleibt trotzdem stehen, da es zur
        // Geschwindigkeit in kt passt: 1 kt = 1 nm/h). Peilung (Richtung vom
        // eigenen Standort zum Flugzeug, siehe compassLabel() oben) haengt
        // bewusst hier an dieselbe Zeile an statt eine eigene zu bekommen -
        // im Detail-Panel ist praktisch kein Platz mehr uebrig (286px Hoehe,
        // schon jetzt bis auf ein paar Pixel mit den zehn bestehenden Zeilen
        // ausgefuellt). Wird die Zeile dadurch zu breit fuer die Panel-
        // Breite, scrollt sie automatisch wie jede andere lange Zeile hier
        // (siehe updateMarqueeLine()) - kein Abschneiden noetig. Eigener,
        // groesserer lokaler Puffer statt des sonst hier wiederverwendeten
        // "buf" (nur 48 Byte, reicht fuer die laengeren Uebersetzungen mit
        // allen drei Werten nicht mehr aus).
        // Naeherungs-/Entfernungs-Trend (a.distanceTrend, siehe aircraft.h/
        // aircraft_table.cpp::postFetchUpdate()) haengt aus demselben
        // Platzgrund wie die Peilung oben an dieser Zeile an, statt eine
        // eigene, zwoelfte Zeile zu bekommen - das Panel ist bereits jetzt
        // randvoll (siehe Kommentar bei der letzten Panel-Zeile weiter
        // unten). Bewusst KEIN Unicode-Pfeil (Font deckt nur U+0020-U+015F
        // ab, siehe CLAUDE.md) - stattdessen dieselben einfachen ASCII-
        // Symbole, die im Projekt bereits an anderer Stelle fuer Richtung
        // stehen ("v"/"^" wie die Scroll-Pfeile in menu_screen.cpp,
        // "->" wie im Routen-Text oben). Bei "Unknown" (erster Zyklus
        // dieses Flugzeugs, noch keine Vorwert-Messung) wird nichts
        // angehaengt, statt einen falschen Zustand zu suggerieren.
        // Flugrichtung relativ zum Standort (Alex' Auftrag) - rein
        // geometrisch aus dem AKTUELLEN Kurs (a.headingDeg) gegen die
        // Peilung zum eigenen Standort berechnet, UNABHAENGIG vom
        // empirischen distanceTrend oben (das vergleicht tatsaechliche
        // Distanzen ueber mehrere Zyklen, hier zaehlt nur die Momentaufnahme
        // dieses einen Zyklus). a.bearingDeg ist die Peilung VOM Standort
        // ZUM Flugzeug (siehe compassLabel()-Kommentar oben) - die Peilung
        // IN DIE ANDERE RICHTUNG (vom Flugzeug zum Standort) ist deren
        // Gegenrichtung, also +180°. relAngle > 0 bedeutet, der Kurs ist im
        // Uhrzeigersinn gegenueber "direkt zum Standort" verdreht (zieht
        // rechts vorbei), < 0 entsprechend links. Gleiche Vorsichtsschwelle
        // wie bei CPA/Exit-ETA (Config::CPA_MIN_SPEED_KT) - bei zu geringer
        // Geschwindigkeit ist der gemeldete Kurs oft Rauschen, dann bleibt
        // die Zeile lieber ganz leer statt einer falschen Einstufung.
        // "Naehert sich"/"Entfernt sich" nutzen bewusst dieselben
        // StringIds wie trendText unten (DETAIL_APPROACHING/_DEPARTING) -
        // identische Bedeutung, kein Grund fuer doppelte Uebersetzungen.
        const char* relDirText = "";
        if (a.groundSpeedKt >= Config::CPA_MIN_SPEED_KT) {
            float bearingToUs = fmodf(a.bearingDeg + 180.0f, 360.0f);
            float relAngle = fmodf(a.headingDeg - bearingToUs + 540.0f, 360.0f) - 180.0f;
            float absRel = fabsf(relAngle);
            if (absRel < 30.0f) {
                relDirText = I18n::t(StringId::DETAIL_APPROACHING);
            } else if (absRel > 150.0f) {
                relDirText = I18n::t(StringId::DETAIL_DEPARTING);
            } else if (relAngle > 0.0f) {
                relDirText = I18n::t(StringId::DETAIL_PASSING_RIGHT);
            } else {
                relDirText = I18n::t(StringId::DETAIL_PASSING_LEFT);
            }
        }

        const char* trendSymbol = "";
        const char* trendText = "";
        switch (a.distanceTrend) {
            case Aircraft::DistanceTrend::Approaching:
                trendSymbol = "v"; trendText = I18n::t(StringId::DETAIL_APPROACHING); break;
            case Aircraft::DistanceTrend::Departing:
                trendSymbol = "^"; trendText = I18n::t(StringId::DETAIL_DEPARTING); break;
            case Aircraft::DistanceTrend::Passing:
                trendSymbol = "->"; trendText = I18n::t(StringId::DETAIL_PASSING); break;
            case Aircraft::DistanceTrend::Unknown:
            default:
                break;
        }

        // "Ueberflug"-CPA-ETA (aircraft.h::cpaRelevant/cpaEtaMin, Berechnung
        // in aircraft_table.cpp::postFetchUpdate()) haengt aus demselben
        // Platzgrund wie Peilung/Trend oben ebenfalls an dieser Zeile an,
        // statt eine eigene Zeile zu bekommen. cpaRelevant ist bereits so
        // definiert, dass es NUR bei distanceTrend==Approaching gesetzt
        // werden kann (siehe dort) - kein zusaetzlicher Check hier noetig.
        // "(ca.)"-Zusatz ist Pflicht (Alex' Vorgabe): das Flugzeug kann
        // seinen Kurs jederzeit aendern, die Formel extrapoliert nur den
        // AKTUELLEN Bewegungsvektor. "min"/"s" bleiben wie ueberall sonst
        // im Projekt unuebersetzt (siehe DETAIL_APPROACH_* oben), nur
        // Praefix/Suffix werden uebersetzt.
        char cpaBuf[40] = {0};
        if (a.cpaRelevant) {
            int totalSec = (int)(a.cpaEtaMin * 60.0f + 0.5f);
            if (totalSec < 0) totalSec = 0;
            int mins = totalSec / 60;
            int secs = totalSec % 60;
            if (mins > 0) {
                snprintf(cpaBuf, sizeof(cpaBuf), "%s%dmin %02ds%s",
                         I18n::t(StringId::DETAIL_OVERFLIGHT_PREFIX), mins, secs,
                         I18n::t(StringId::DETAIL_OVERFLIGHT_SUFFIX));
            } else {
                snprintf(cpaBuf, sizeof(cpaBuf), "%s%ds%s",
                         I18n::t(StringId::DETAIL_OVERFLIGHT_PREFIX), secs,
                         I18n::t(StringId::DETAIL_OVERFLIGHT_SUFFIX));
            }
        }

        // "Radar-Exit-ETA" (Alex' Auftrag) - Erweiterung derselben
        // Ueberflug-ETA-Zeile um die umgekehrte Frage: wann verlaesst das
        // Flugzeug bei gleichbleibendem Kurs/Geschwindigkeit die aktuell
        // eingestellte Radar-Reichweite? Bewusst HIER lokal berechnet statt
        // wie CPA als eigenes Aircraft-Feld in aircraft_table.cpp (erster
        // Versuch: fuehrte zu einem DRAM-Ueberlauf, da die Aircraft-Struktur
        // in SECHS verschiedenen statischen Aircraft[40]-Arrays dupliziert
        // wird - aircraft_table.cpp, net_task.cpp, flight_logbook.cpp
        // (zweimal), aircraft_list_screen.cpp, radar_screen.cpp selbst -
        // zwei zusaetzliche Felder dort hatten sich dadurch mit Faktor 6x40
        // multipliziert. Hier dagegen nur EINE einzelne Berechnung fuer das
        // GERADE angezeigte Flugzeug, kein zusaetzlicher Speicher noetig.
        // Nur relevant, wenn sich das Flugzeug ueberhaupt entfernt
        // (distanceTrend==Departing) - ein sich annaeherndes Flugzeug zeigt
        // diese Zeile also nie (Alex' ausdrueckliche Vorgabe: lieber
        // weglassen als eine falsche ETA). Nutzt DETAIL_OVERFLIGHT_SUFFIX
        // (" (ca.)") wieder - identischer "Naeherungswert, Kurs kann sich
        // aendern"-Hinweis wie bei der Ueberflug-ETA oben.
        char rangeExitBuf[48] = {0};
        if (a.distanceTrend == Aircraft::DistanceTrend::Departing &&
            a.category[0] != 'C' &&
            a.groundSpeedKt >= Config::CPA_MIN_SPEED_KT) {
            constexpr double DEG2RAD = M_PI / 180.0;
            double bearingRad = a.bearingDeg * DEG2RAD;
            double rx = a.distanceKm * sin(bearingRad);
            double ry = a.distanceKm * cos(bearingRad);
            double headingRad = a.headingDeg * DEG2RAD;
            double speedKmPerMin = Units::ktToKmh(a.groundSpeedKt) / 60.0;
            double vx = speedKmPerMin * sin(headingRad);
            double vy = speedKmPerMin * cos(headingRad);

            double rangeKmNow = (double)Config::RANGE_STEPS_KM[SettingsStore::rangeIndex()];

            // |r + v*t| = rangeKmNow aufgeloest nach t (quadratische
            // Gleichung a2*t^2 + b2*t + c2 = 0). Das Flugzeug ist aktuell
            // INNERHALB der Reichweite sichtbar (a.distanceKm < rangeKmNow,
            // sonst waere das Detail-Panel gar nicht offen), c2 ist also
            // immer negativ - das Produkt der beiden Nullstellen (c2/a2)
            // ist damit immer negativ, es gibt also garantiert genau eine
            // positive und eine negative Nullstelle. Die positive ist der
            // gesuchte Austrittszeitpunkt.
            double rv = rx * vx + ry * vy;
            double vv = vx * vx + vy * vy;
            double a2 = vv;
            double b2 = 2.0 * rv;
            double c2 = (rx * rx + ry * ry) - rangeKmNow * rangeKmNow;
            double tExit = -1.0;
            if (a2 > 0.0001) {
                double disc = b2 * b2 - 4.0 * a2 * c2;
                if (disc >= 0.0) {
                    double sq = sqrt(disc);
                    double t1 = (-b2 + sq) / (2.0 * a2);
                    double t2 = (-b2 - sq) / (2.0 * a2);
                    if (t1 > 0.0 && t2 > 0.0) tExit = (t1 < t2) ? t1 : t2;
                    else if (t1 > 0.0) tExit = t1;
                    else if (t2 > 0.0) tExit = t2;
                }
            }
            if (tExit > 0.0 && tExit <= (double)Config::RANGE_EXIT_MAX_TIME_MIN) {
                int totalSec = (int)(tExit * 60.0 + 0.5);
                int mins = totalSec / 60;
                int secs = totalSec % 60;
                if (mins > 0) {
                    snprintf(rangeExitBuf, sizeof(rangeExitBuf), "%s%dmin %02ds%s",
                             I18n::t(StringId::DETAIL_RANGE_EXIT_PREFIX), mins, secs,
                             I18n::t(StringId::DETAIL_OVERFLIGHT_SUFFIX));
                } else {
                    snprintf(rangeExitBuf, sizeof(rangeExitBuf), "%s%ds%s",
                             I18n::t(StringId::DETAIL_RANGE_EXIT_PREFIX), secs,
                             I18n::t(StringId::DETAIL_OVERFLIGHT_SUFFIX));
                }
            }
        }

        // "First Seen"/"Seen For" (aircraft.h::firstSeenMs/firstSeenEpoch) -
        // haengt aus demselben Platzgrund wie Trend/CPA oben ebenfalls an
        // dieser Zeile an. "Erstmals gesehen" zeigt die ECHTE Wanduhrzeit
        // (firstSeenEpoch, NTP-synchronisiert) statt einer boot-relativen
        // Laufzeit (Alex' Wunsch) - fehlt sie (noch nicht synchronisiert
        // gewesen, als das Flugzeug zum ersten Mal gesehen wurde), wird
        // dieser Teil bewusst KOMPLETT weggelassen statt eine falsche/
        // unsinnige Uhrzeit zu zeigen. Beide Werte sind bewusst als klar
        // unterscheidbare Saetze formuliert statt zweier fast gleich
        // aussehender "Label: HH:MM:SS"-Paare (eine echte Uhrzeit vs. eine
        // Dauer sehen sich sonst zum Verwechseln aehnlich, siehe
        // DETAIL_FIRST_SEEN_PREFIX/_SUFFIX-Kommentar in i18n.h) - "Sichtbar
        // seit" nutzt dafuer formatDurationLabeled() oben statt der
        // frueheren reinen "MM:SS"-Ziffernanzeige.
        char seenForBuf[24];
        uint32_t seenForMs = (a.firstSeenMs > 0 && millis() >= a.firstSeenMs) ? (millis() - a.firstSeenMs) : 0;
        formatDurationLabeled(seenForMs, seenForBuf, sizeof(seenForBuf));
        char firstSeenBuf[80];
        if (a.firstSeenEpoch > 0) {
            time_t firstSeenTime = (time_t)a.firstSeenEpoch;
            struct tm firstSeenTm;
            localtime_r(&firstSeenTime, &firstSeenTm);
            // 12h mit AM/PM bei Imperial, 24h bei Metrisch - gleiche
            // Einheiten-Einstellung und Umrechnung wie bei der Kopfzeilen-
            // Uhr (main.cpp::updateStatusLine()), damit beide Uhrzeiten im
            // selben Modus synchron dasselbe Format zeigen.
            char clockBuf[12];
            if (LocationManager::useMetricUnits()) {
                snprintf(clockBuf, sizeof(clockBuf), "%02d:%02d:%02d",
                         firstSeenTm.tm_hour, firstSeenTm.tm_min, firstSeenTm.tm_sec);
            } else {
                int hour12 = firstSeenTm.tm_hour % 12;
                if (hour12 == 0) hour12 = 12;
                snprintf(clockBuf, sizeof(clockBuf), "%d:%02d:%02d%s", hour12, firstSeenTm.tm_min, firstSeenTm.tm_sec,
                         firstSeenTm.tm_hour < 12 ? "AM" : "PM");
            }
            snprintf(firstSeenBuf, sizeof(firstSeenBuf), "%s%s%s  %s%s",
                     I18n::t(StringId::DETAIL_FIRST_SEEN_PREFIX), clockBuf, I18n::t(StringId::DETAIL_FIRST_SEEN_SUFFIX),
                     I18n::t(StringId::DETAIL_SEEN_FOR_PREFIX), seenForBuf);
        } else {
            snprintf(firstSeenBuf, sizeof(firstSeenBuf), "%s%s",
                     I18n::t(StringId::DETAIL_SEEN_FOR_PREFIX), seenForBuf);
        }

        // Taeglicher Sichtungsstatus (Alex' Wunsch, daily_sightings.h)
        // haengt aus demselben Platzgrund wie First-Seen/Previously-Seen
        // ebenfalls an dieser Zeile an, direkt nach "Sichtbar seit" - beides
        // "wann/wie oft heute gesehen"-Angaben. Feste englische Status-
        // texte (kein StringId, gleiches Prinzip wie PHASE/DATA weiter
        // oben) - NEW TODAY (erste Sichtung heute), SEEN Nx TODAY (schon
        // mehrfach heute, aktuell durchgehend sichtbar) oder RETURNED
        // AFTER Xh Ym (nach einer Pause von mehr als RETURN_GAP_MS wieder
        // aufgetaucht, siehe daily_sightings.cpp). Nichts angehaengt, wenn
        // noch kein Tages-Eintrag existiert (z.B. Systemzeit noch nicht
        // NTP-synchronisiert) - keine geratene Angabe.
        char dailyBuf[32] = {0};
        DailySightings::Info daily = DailySightings::get(a.hex);
        if (daily.available) {
            switch (daily.state) {
                case DailySightings::State::NewToday:
                    strncpy(dailyBuf, "NEW TODAY", sizeof(dailyBuf) - 1);
                    break;
                case DailySightings::State::SeenToday:
                    snprintf(dailyBuf, sizeof(dailyBuf), "SEEN %ux TODAY", (unsigned)daily.count);
                    break;
                case DailySightings::State::Returning: {
                    uint32_t totalMin = daily.gapMs / 60000;
                    uint32_t hh = totalMin / 60;
                    uint32_t mm = totalMin % 60;
                    if (hh > 0) {
                        snprintf(dailyBuf, sizeof(dailyBuf), "RETURNED AFTER %uh %02um", (unsigned)hh, (unsigned)mm);
                    } else {
                        snprintf(dailyBuf, sizeof(dailyBuf), "RETURNED AFTER %um", (unsigned)mm);
                    }
                    break;
                }
                default:
                    break;
            }
        }

        // "Previously Seen" (echter Logbuch-Abgleich, siehe previously_seen.h/
        // flight_logbook.h::countPreviousSightings()) - haengt aus demselben
        // Platzgrund wie Trend/CPA/First-Seen oben ebenfalls an dieser Zeile
        // an. Der eigentliche SD-Kartenscan laeuft asynchron im Hintergrund
        // (Core 0/NetTask) - dieser Aufruf hier liest nur das (evtl. noch
        // nicht fertige) Zwischenergebnis, blockiert also nie. Waehrend des
        // Scans "wird geprueft..." (analog zum "laedt..."-Zustand bei
        // Modell/Route), danach entweder "Bereits Nx gesehen, zuletzt am
        // DD.MM." ODER (komplett neues Flugzeug, count==0) GAR NICHTS - kein
        // dauerhaft haengendes "wird geprueft...", wenn es einfach nichts zu
        // finden gab.
        char previouslySeenBuf[160] = {0};
        PreviouslySeen::Info previouslySeen = PreviouslySeen::get(a.hex);
        if (previouslySeen.loading) {
            strncpy(previouslySeenBuf, I18n::t(StringId::DETAIL_PREVIOUSLY_SEEN_LOADING), sizeof(previouslySeenBuf) - 1);
        } else if (previouslySeen.found) {
            // lastDate liegt als "YYYY-MM-DD" vor (siehe
            // FlightLogbook::countPreviousSightings()) - fuer die Anzeige
            // auf "DD.MM." gekuerzt (Alex' Vorgabe, Jahr ist fuer "zuletzt
            // gesehen" nicht relevant).
            int yy = 0, mm = 0, dd = 0;
            sscanf(previouslySeen.lastDate, "%d-%d-%d", &yy, &mm, &dd);
            // Uhrzeit der letzten fruehreren Sichtung (Alex' Wunsch: "wie
            // oft insgesamt gesehen, plus Zeitpunkt der letzten Sichtung")
            // direkt an DIESE bestehende Zeile angehaengt statt eine neue
            // "LOCAL OVERFLIGHTS"-Zeile zu erzwingen - sie zeigt inhaltlich
            // bereits GENAU dieselbe Kern-Information (Gesamtzahl fruehrer
            // Sichtungen + Zeitpunkt der letzten), nur bisher ohne Uhrzeit.
            // Eine zweite, separate Zeile mit im Kern denselben Zahlen
            // waere reine Redundanz in einem ohnehin randvollen Panel.
            // FlightLogbook::countPreviousSightings() liefert Stunde/Minute
            // bereits aus demselben Scan-Durchlauf/derselben CSV-Zeile wie
            // das Datum (siehe flight_logbook.cpp::fileFindHexRow()) - kein
            // zusaetzlicher SD-Zugriff.
            snprintf(previouslySeenBuf, sizeof(previouslySeenBuf), "%s%u%s%02d.%02d. %02u:%02u",
                     I18n::t(StringId::DETAIL_PREVIOUSLY_SEEN_PREFIX), previouslySeen.count,
                     I18n::t(StringId::DETAIL_PREVIOUSLY_SEEN_MIDDLE), dd, mm,
                     (unsigned)previouslySeen.lastHour, (unsigned)previouslySeen.lastMinute);

            // "Smart Aircraft Recognition" - einfaches Zeitmuster (Uhrzeit-
            // und Hoehen-Spanne der bisherigen Sichtungen), direkt an die
            // "Previously Seen"-Angabe angehaengt, NUR wenn genug fruehere
            // Sichtungen vorliegen (siehe PreviousSighting::hasPattern,
            // MIN_SIGHTINGS_FOR_PATTERN=3 in flight_logbook.cpp). Kommt aus
            // demselben Hintergrund-Scan wie previouslySeen oben - kein
            // zusaetzlicher SD-Zugriff.
            if (previouslySeen.hasPattern) {
                size_t used = strlen(previouslySeenBuf);
                snprintf(previouslySeenBuf + used, sizeof(previouslySeenBuf) - used,
                         "  %s%02u-%02uh, %ld-%ldft",
                         I18n::t(StringId::DETAIL_TYPICAL_PATTERN_PREFIX),
                         previouslySeen.minHour, previouslySeen.maxHour,
                         (long)previouslySeen.minAltitudeFt, (long)previouslySeen.maxAltitudeFt);
            }

            // "Flugzeug-Steckbrief" (kuerzeste je geloggte Distanz/hoechste
            // je geloggte Geschwindigkeit, siehe PreviouslySeen::Info::
            // hasProfile/FlightLogbook::countPreviousSightings()) - direkt
            // an die hasPattern-Zeile angehaengt, aus demselben Grund/
            // demselben Hintergrund-Scan wie diese. NUR wenn mindestens ein
            // historischer Logbuch-Eintrag mit den beiden neuen Spalten
            // existiert (alte Dateien ohne sie liefern hasProfile=false,
            // gleiches "nur anzeigen wenn vorhanden"-Prinzip wie
            // hasPattern/cpaRelevant/showApproach).
            if (previouslySeen.hasProfile) {
                size_t used = strlen(previouslySeenBuf);
                snprintf(previouslySeenBuf + used, sizeof(previouslySeenBuf) - used,
                         "  %s%.0fkm %s%.0fkt",
                         I18n::t(StringId::DETAIL_MIN_DIST_PREFIX), previouslySeen.minDistanceKm,
                         I18n::t(StringId::DETAIL_MAX_SPEED_PREFIX), previouslySeen.maxSpeedKt);
            }
        }

        // Hoehenwinkel (rein aus a.altBaroFt/a.distanceKm berechnet, keine
        // neue Datenquelle) - Standard-Trigonometrie atan2(Hoehe_m,
        // Distanz_m). Bewusste Vereinfachung: die eigene Standort-Hoehe
        // ueber Meeresspiegel wird NICHT beruecksichtigt (praktisch als 0m
        // angenommen) - fuer dieses Hobby-Feature ausreichend genau, keine
        // neue Einstellung dafuer noetig. atan2() deckt auch den (seltenen)
        // Fall "Flugzeug fast senkrecht ueber einem" (Distanz nahe 0) korrekt
        // ab, liefert dann nahe 90°, statt eine Division durch 0 zu riskieren.
        float elevDeg = degrees(atan2f(a.altBaroFt * 0.3048f, a.distanceKm * 1000.0f));

        // Distanz-Teil auf den eingestellten Einheiten-Modus umgestellt
        // (siehe Teil 1/Teil 2 des Auftrags): metrisch zeigt nur "Xkm",
        // imperial bleibt bei der bisherigen "Xnm / Ymi"-Kombination (NM
        // allein ist fuer Laien aus imperialen Laendern nicht
        // selbsterklaerend, daher bewusst als Duo belassen - siehe
        // Units.h-Kommentar zu kmToMi()).
        char distValBuf[32];
        if (LocationManager::useMetricUnits()) {
            snprintf(distValBuf, sizeof(distValBuf), "%.0fkm", a.distanceKm);
        } else {
            snprintf(distValBuf, sizeof(distValBuf), "%.0fnm / %.0fmi",
                     Units::kmToNm(a.distanceKm), Units::kmToMi(a.distanceKm));
        }

        // Peilung (Himmelsrichtung) und Hoehenwinkel zu einer kompakten
        // "LOOK: NE 21°"-Angabe zusammengefasst (Alex' Wunsch) - beide
        // Werte standen vorher bereits in DIESER selben Zeile (nur
        // umstaendlicher als "Bearing: 45° NE - 21° up" formatiert), es
        // wird also NICHTS neu berechnet und KEINE zusaetzliche Zeile
        // verbraucht. Bewusst OHNE Unicode-Pfeil (Font deckt nur
        // U+0020-U+015F ab, siehe CLAUDE.md) und OHNE das rohe
        // Peilungs-Gradmass (a.bearingDeg) - die Himmelsrichtung allein
        // reicht zum Hinschauen, die genaue Gradzahl war ohnehin nur eine
        // Verfeinerung derselben Info wie compassLabel().
        char lookBuf[64];
        snprintf(lookBuf, sizeof(lookBuf), "%s%s %.0f°",
                 I18n::t(StringId::DETAIL_LOOK_PREFIX), compassLabel(a.bearingDeg), elevDeg);

        // Overhead-Erkennung (Alex' Auftrag) - nutzt den oben bereits
        // berechneten Hoehenwinkel (elevDeg) wieder, keine neue
        // Trigonometrie noetig. Haengt aus demselben Platzgrund wie alles
        // andere hier an eine bestehende Zeile an (die Look-Zeile passt
        // inhaltlich am besten, da beides "wo am Himmel"-Angaben sind). Nur
        // ab >70° - darunter bleibt die Zeile unveraendert wie bisher.
        if (elevDeg > 70.0f) {
            size_t used = strlen(lookBuf);
            snprintf(lookBuf + used, sizeof(lookBuf) - used, "  %s", I18n::t(StringId::DETAIL_OVERHEAD));
        }

        char distBuf[700]; // vergroessert (vorher 560) fuer relDirText/rangeExitBuf (Alex' Auftrag)
        snprintf(distBuf, sizeof(distBuf), "%s%s  %s%.0f  %s  %s  %s %s  %s  %s  %s  %s  %s",
                 I18n::t(StringId::DETAIL_DIST), distValBuf,
                 I18n::t(StringId::DETAIL_HDG), a.headingDeg,
                 lookBuf, relDirText,
                 trendSymbol, trendText, cpaBuf, rangeExitBuf, firstSeenBuf, dailyBuf, previouslySeenBuf);
        updateMarqueeLine(gfx, y, LINE_H, textMaxWidth, themeBaseColor(gfx), lastPanel.distHeading, String(distBuf), forceFull);
        y += LINE_H;

        // Letzte Panel-Zeile: DREI moegliche Inhalte, strikt gegenseitig
        // ausschliessend (Prioritaet Militaer-/Behoerden-Legende > Best-
        // Effort-Anflug-Hinweis > "Antippen zum Schliessen"-Hinweis) statt
        // einer zusaetzlichen zwoelften Zeile: das Panel ist bereits jetzt
        // bis auf wenige Pixel randvoll (DETAIL_PANEL_H=286 reicht bis
        // exakt zum unteren Bildschirmrand, y=310 fuer die letzte Zeile
        // liegt schon nur 10px vor Config::SCREEN_HEIGHT=320) - eine echte
        // zusaetzliche Zeile wuerde ueber den Bildschirmrand hinauslaufen.
        // Militaer-Erkennung wie bisher (isNotableCallsign()/
        // isMilitaryGovSquawk(), derselbe Zustand, der auf dem Radar selbst
        // den orangen Ring ergibt, siehe render()/tick()). Der Anflug-
        // Hinweis (a.approachLikely, siehe aircraft_table.cpp::
        // postFetchUpdate()) tritt nur an die Stelle des "Antippen zum
        // Schliessen"-Hinweises, NIE an die der wichtigeren Militaer-
        // Legende - beide entfallen dadurch fuer den jeweils
        // niedrigerprioren Fall, was unkritisch ist (das Panel schliesst
        // sich weiterhin per Antippen).
        bool notable = isNotableCallsign(a.callsign) ||
                       (SettingsStore::militarySquawkDetectionEnabled() && isMilitaryGovSquawk(a.squawk));
        bool showApproach = !notable && a.approachLikely && a.approachEtaMin > 0;
        LastLineKind kind = notable ? LastLineKind::Notable
                           : showApproach ? LastLineKind::Approach
                                          : LastLineKind::TapClose;

        // Anflug-Text vorab bilden (fuer den Vergleich UND fuer
        // updateMarqueeLine() unten) - Flughafencode im eingestellten
        // IATA/ICAO-Format (SettingsStore::useIataAirportCodes()), Fallback
        // auf ICAO ohne ermittelten IATA-Code - exakt dieselbe Logik/
        // Referenz wie die "Naechster Flughafen"-Eckanzeige
        // (drawNearestAirportCorner() oben).
        String approachText;
        if (kind == LastLineKind::Approach) {
            Weather::NearestAirport na = Weather::currentNearestAirport();
            bool useIata = SettingsStore::useIataAirportCodes() && na.iata[0];
            const char* code = useIata ? na.iata : na.icao;
            char apBuf[80];
            snprintf(apBuf, sizeof(apBuf), "%s%s%s%u%s",
                     I18n::t(StringId::DETAIL_APPROACH_PREFIX), code,
                     I18n::t(StringId::DETAIL_APPROACH_ETA), (unsigned)a.approachEtaMin,
                     I18n::t(StringId::DETAIL_APPROACH_SUFFIX));
            approachText = apBuf;
        }

        bool kindChanged = forceFull || !lastPanel.notableInitialized || lastPanel.lastLineKind != (uint8_t)kind;

        if (kind == LastLineKind::Approach) {
            // updateMarqueeLine() uebernimmt Loeschen/Scrollen selbst (auch
            // fuer laengere Uebersetzungen/lange Flughafennamen-Codes, siehe
            // CLAUDE.md Textbreiten-Pflichtpruefung) - kein manuelles
            // fillRect noetig.
            updateMarqueeLine(gfx, y, 20, textMaxWidth, themeBaseColor(gfx), lastPanel.approach, approachText, kindChanged);
        } else {
            if (lastPanel.lastLineKind == (uint8_t)LastLineKind::Approach) {
                // Verlaesst den Anflug-Zustand - Marquee-Timer zuruecksetzen,
                // sonst wuerde tickDetailPanelMarquees() diese Zeile weiter
                // ueberschreiben, obwohl sie jetzt Militaer-Legende/Tap-
                // Close-Hinweis zeigt.
                lastPanel.approach = LineMarquee{};
            }
            if (kindChanged) {
                // Zeile komplett loeschen, bevor sie neu gezeichnet wird -
                // sonst koennte beim Wechsel zwischen unterschiedlich
                // langen Texten ein Textrest des vorherigen Inhalts stehen
                // bleiben.
                gfx.fillRect(0, (int16_t)(y - 16), Config::SCREEN_WIDTH, 20, TFT_BLACK);
                if (kind == LastLineKind::Notable) {
                    // Mini-Ring in derselben Farbe/Form wie der Marker-Ring
                    // auf dem Radar selbst (siehe isNotable-Zweig in
                    // render()/tick(), dort Radius 12, TFT_ORANGE) - hier
                    // deutlich kleiner, da reines Legenden-Symbol, kein
                    // echter Marker.
                    constexpr int16_t RING_R = 4;
                    int16_t ringCx = 8 + RING_R;
                    int16_t ringCy = (int16_t)(y - 5);
                    gfx.drawCircle(ringCx, ringCy, RING_R, TFT_ORANGE);
                    gfx.setTextColor(TFT_ORANGE, TFT_BLACK);
                    gfx.setCursor((int16_t)(ringCx + RING_R + 6), y);
                    gfx.print(I18n::t(StringId::DETAIL_MILITARY_LEGEND));
                } else {
                    gfx.setTextColor(themeDimColor(gfx), TFT_BLACK);
                    gfx.setCursor(8, y);
                    gfx.print(I18n::t(StringId::DETAIL_TAP_CLOSE));
                }
            }
        }
        lastPanel.lastLineKind = (uint8_t)kind;
        lastPanel.notableInitialized = true;

        lastPanel.valid = true;
    }

    // Kurzer Zeilenumbruch (hoechstens 2 Zeilen) fuer die Hinweiszeile unter
    // dem QR-Code - noetig, da manche Uebersetzungen (z.B. Italienisch/
    // Spanisch) bei Textgroesse 1 breiter als der Bildschirm waeren (gleiche
    // Grundidee wie menu_screen.cpp::wrapTitleLines(), hier aber bewusst
    // einfacher gehalten, da nur EINE kurze Hinweiszeile betroffen ist).
    void drawWrappedCenteredHint(TFT_eSPI& gfx, const String& text, int16_t centerX, int16_t startY,
                                  int16_t maxWidth, int16_t lineH) {
        String line1 = text;
        String line2;
        if (gfx.textWidth(line1) > maxWidth) {
            int32_t breakAt = -1;
            for (int32_t i = 0; i < (int32_t)line1.length(); i++) {
                if (line1[i] == ' ' && gfx.textWidth(line1.substring(0, i)) <= maxWidth) {
                    breakAt = i;
                }
            }
            if (breakAt > 0) {
                line2 = line1.substring(breakAt + 1);
                line1 = line1.substring(0, breakAt);
            }
        }
        gfx.setTextDatum(MC_DATUM);
        gfx.setTextColor(TFT_WHITE, TFT_BLACK);
        gfx.drawString(line1, centerX, startY);
        if (line2.length() > 0) {
            gfx.drawString(line2, centerX, (int16_t)(startY + lineH));
        }
        gfx.setTextDatum(TL_DATUM);
    }

    // Echter wortweiser Zeilenumbruch anhand tatsaechlicher Pixel-Breite,
    // BELIEBIG viele Zeilen (kein hartes 2-Zeilen-Limit wie
    // drawWrappedCenteredHint() oben) - gleiches Prinzip wie
    // layoutWrapped() in location_presets_screen.cpp/wifi_manage_screen.cpp,
    // hier dupliziert statt geteilt (CLAUDE.md-Konvention). Fuer
    // showAltitudeLegendScreen() eingefuehrt, nachdem
    // drawWrappedCenteredHint() dort bei einem laengeren deutschen
    // Einleitungstext (LEGEND_INFO_INTRO) mangels Breitenpruefung der
    // finalen Zeilen links UND rechts ueber den Bildschirmrand hinaus
    // gemalt hat (2 Zeilen reichten nicht, eine dritte waere noetig
    // gewesen). Zeichnet LINKSBUENDIG ab x (kein MC_DATUM), liefert die
    // naechste freie Y-Position zurueck, damit nachfolgende Elemente
    // dynamisch statt mit fest verdrahtetem Y-Offset positioniert werden
    // koennen - CLAUDE.md-Pflicht: jeder neue/geaenderte Text muss in
    // allen 6 Sprachen ohne Ueberlauf bleiben, siehe dortiger Abschnitt.
    int16_t layoutWrapped(TFT_eSPI& gfx, int16_t x, int16_t startY, int16_t maxWidth, int16_t lineH,
                           const String& text) {
        int16_t y = startY;
        int32_t start = 0;
        int32_t len = text.length();
        while (start < len) {
            while (start < len && text[start] == ' ') start++;
            if (start >= len) break;

            String line = text.substring(start, len);
            while (gfx.textWidth(line) > maxWidth) {
                int32_t lastSpace = line.lastIndexOf(' ');
                if (lastSpace <= 0) break;
                line = line.substring(0, lastSpace);
            }

            gfx.setCursor(x, y);
            gfx.print(line);
            y = (int16_t)(y + lineH);
            start += line.length();
        }
        return y;
    }

    // Vollbild-Info-Screen fuer die antippbare Hoehen-Farb-Legende in der
    // unteren Infoleiste (siehe drawLegend()/handleTap() - legendRowRect()
    // unten deckt die ganze Zeile ab, unabhaengig davon, welchen der drei
    // Eintraege man konkret trifft). Zeigt dieselben Werte wie die
    // kompakte Leisten-Legende (altitudeLegendLabels(), respektiert also
    // die Einheiten-Einstellung), nur groesser/uebersichtlicher plus einer
    // kurzen Erklaerung, was die Farben bedeuten - gleiches Bau-Muster wie
    // runFlightQrScreen() unten (Vollbild, eigene Touch-Schleife, "?"-Info-
    // Screen-Stil aus menu_screen.cpp als Vorbild fuer Rahmen/Button).
    void showAltitudeLegendScreen(TFT_eSPI& gfx) {
        MenuStars::reset();
        gfx.setTextSize(1);

        char lowLabel[10], midLabel[10], highLabel[10];
        altitudeLegendLabels(lowLabel, sizeof(lowLabel), midLabel, sizeof(midLabel), highLabel, sizeof(highLabel));

        // Gleiche colorForAltitude()-Aufrufe (mit einer typischen Hoehe je
        // Band) wie in drawLegend() - siehe dortiger Kommentar zur
        // Nachtdimmung.
        struct { uint16_t color; const char* label; } items[3] = {
            {colorForAltitude(gfx, 0),                                  lowLabel},
            {colorForAltitude(gfx, Config::COLOR_LOW_ALT_THRESHOLD_FT), midLabel},
            {colorForAltitude(gfx, Config::COLOR_MID_ALT_THRESHOLD_FT), highLabel},
        };

        Rect backBtn = {10, (int16_t)(Config::SCREEN_HEIGHT - 50), (int16_t)(Config::SCREEN_WIDTH - 20), 40};

        gfx.fillScreen(TFT_BLACK);
        gfx.setTextColor(themeBaseColor(gfx), TFT_BLACK);
        gfx.setCursor(10, 14);
        gfx.println(I18n::t(StringId::LEGEND_INFO_TITLE));

        // layoutWrapped() statt der frueheren drawWrappedCenteredHint()
        // (siehe dortiger Kommentar) - die war auf hoechstens 2 Zeilen
        // begrenzt und pruefte die finale Zeile nicht erneut auf Breite;
        // bei einem laengeren deutschen LEGEND_INFO_INTRO-Text (3 Zeilen
        // noetig) lief der Text dadurch links UND rechts ueber den
        // Bildschirmrand hinaus. Der Rueckgabewert (naechste freie
        // Y-Position) bestimmt jetzt dynamisch, wo die Farb-Zeilen
        // beginnen, statt eines fest verdrahteten Offsets, der bei mehr
        // als 2 Zeilen nicht mehr gereicht haette.
        constexpr int16_t INTRO_Y = 34;
        gfx.setTextColor(TFT_WHITE, TFT_BLACK);
        int16_t afterIntroY = layoutWrapped(gfx, 10, INTRO_Y, (int16_t)(Config::SCREEN_WIDTH - 20), 16,
                                             I18n::t(StringId::LEGEND_INFO_INTRO));

        constexpr int16_t DOT_X = 30;
        constexpr int16_t LABEL_X = 50;
        constexpr int16_t ROW_H = 30;
        int16_t rowY = (int16_t)(afterIntroY + 14);
        gfx.setTextColor(TFT_WHITE, TFT_BLACK);
        for (uint8_t i = 0; i < 3; i++) {
            gfx.fillCircle(DOT_X, rowY, 6, items[i].color);
            gfx.setCursor(LABEL_X, (int16_t)(rowY + 5));
            gfx.print(items[i].label);
            rowY = (int16_t)(rowY + ROW_H);
        }

        // Bodenfahrzeug-Quadrat ebenfalls Teil der Legende - nur wenn
        // ueberhaupt sichtbar (gleiche Bedingung wie in drawLegend()).
        if (!SettingsStore::hideGroundVehicles()) {
            gfx.fillRect((int16_t)(DOT_X - 6), (int16_t)(rowY - 6), 12, 12, colorForGroundVehicle(gfx));
            gfx.setCursor(LABEL_X, (int16_t)(rowY + 5));
            gfx.print(I18n::t(StringId::LEGEND_GROUND_VEHICLE));
            rowY = (int16_t)(rowY + ROW_H);
        }

        // Militaer-/Behoerden-Ring - gleicher Stil wie am echten Marker
        // (tft.drawCircle(hp.x, hp.y, 12, TFT_ORANGE), siehe render()),
        // hier nur kleiner (Legenden-Radius wie die Farb-Punkte oben) da
        // reines Legenden-Symbol, kein echter Marker.
        gfx.drawCircle(DOT_X, rowY, 6, TFT_ORANGE);
        gfx.setCursor(LABEL_X, (int16_t)(rowY + 5));
        gfx.print(I18n::t(StringId::LEGEND_MILITARY_GOV));
        rowY = (int16_t)(rowY + ROW_H);

        // Heavy-Flugzeug-Symbol - dieselbe drawTypedMarker()-Silhouette
        // (heavy=true) wie am echten Marker, hier stellvertretend als
        // Airliner-Form mit fester Ausrichtung nach oben, in Weiss (neutral,
        // nicht an eine Hoehenfarbe gebunden - dies ist eine Formen-, keine
        // Farb-Legende).
        drawTypedMarker(gfx, DOT_X, rowY, 0.0f, TFT_WHITE, TypeSilhouette::Airliner, true);
        gfx.setCursor(LABEL_X, (int16_t)(rowY + 5));
        gfx.print(I18n::t(StringId::LEGEND_HEAVY));

        drawButton(gfx, backBtn, I18n::t(StringId::OK));

        while (true) {
            TouchInput::Point tap;
            if (TouchInput::wasTapped(tap)) {
                if (backBtn.contains(tap.x, tap.y)) return;
            }
            // Inaktivitaets-Timeout - siehe SettingsStore::menuIdleTimeoutMs().
            if (TouchInput::msSinceLastTap() >= SettingsStore::menuIdleTimeoutMs()) return;
            MenuStars::update(gfx);
            delay(20);
        }
    }

    // Vollbild-QR-Code mit einem FlightAware-Live-Tracking-Link fuer das
    // uebergebene Rufzeichen - erreichbar ueber den "QR"-Button oben rechts
    // im Detail-Panel (siehe drawDetailPanel()/qrButtonRect()). Gleiches
    // QRCode-Bibliotheks-Muster (Version 4, ECC_LOW, 4px-Module) wie der
    // bestehende WebUI-QR-Code in webui_screen.cpp.
    void runFlightQrScreen(TFT_eSPI& gfx, const char* callsign) {
        MenuStars::reset();
        // Explizit setzen statt vom Aufrufer geerbt anzunehmen - die
        // Breitenberechnung in drawWrappedCenteredHint() unten haengt vom
        // aktuellen textSize-Zustand ab, siehe dortiger Kommentar.
        gfx.setTextSize(1);

        String cs = String(callsign);
        cs.trim();
        cs.toUpperCase();

        // FlightAware statt z.B. Flightradar24 gewaehlt, da deren
        // "/live/flight/<Rufzeichen>"-URL-Schema direkt mit dem rohen
        // ADS-B-Rufzeichen funktioniert, ohne zusaetzliche Aufloesung ueber
        // einen anderen Dienst.
        String url = "https://flightaware.com/live/flight/" + cs;

        constexpr uint8_t QR_VERSION = 4;
        constexpr int16_t QR_SIZE_MODULES = 33; // Version 4: 4*4+17 = 33
        constexpr int16_t QR_BLOCK = 4;
        constexpr int16_t QR_QUIET = 2;
        constexpr int16_t QR_PIXEL_SIZE = (QR_SIZE_MODULES + 2 * QR_QUIET) * QR_BLOCK;
        constexpr int16_t QR_X = (Config::SCREEN_WIDTH - QR_PIXEL_SIZE) / 2;
        constexpr int16_t QR_Y = 40;

        uint8_t qrData[qrcode_getBufferSize(QR_VERSION)];
        QRCode qrcode;
        qrcode_initText(&qrcode, qrData, QR_VERSION, ECC_LOW, url.c_str());

        Rect backBtn = {10, (int16_t)(Config::SCREEN_HEIGHT - 50), (int16_t)(Config::SCREEN_WIDTH - 20), 40};

        gfx.fillScreen(TFT_BLACK);
        gfx.setTextColor(themeBaseColor(gfx), TFT_BLACK);
        gfx.setCursor(10, 14);
        gfx.println(cs);

        gfx.fillRect(QR_X, QR_Y, QR_PIXEL_SIZE, QR_PIXEL_SIZE, TFT_WHITE);
        for (uint8_t my = 0; my < qrcode.size; my++) {
            for (uint8_t mx = 0; mx < qrcode.size; mx++) {
                if (qrcode_getModule(&qrcode, mx, my)) {
                    int16_t px = (int16_t)(QR_X + (QR_QUIET + mx) * QR_BLOCK);
                    int16_t py = (int16_t)(QR_Y + (QR_QUIET + my) * QR_BLOCK);
                    gfx.fillRect(px, py, QR_BLOCK, QR_BLOCK, TFT_BLACK);
                }
            }
        }

        drawWrappedCenteredHint(gfx, I18n::t(StringId::DETAIL_QR_HINT), Config::SCREEN_WIDTH / 2,
                                (int16_t)(QR_Y + QR_PIXEL_SIZE + 14), (int16_t)(Config::SCREEN_WIDTH - 20), 16);

        drawButton(gfx, backBtn, I18n::t(StringId::BACK));

        while (true) {
            TouchInput::Point tap;
            if (TouchInput::wasTapped(tap)) {
                if (backBtn.contains(tap.x, tap.y)) return;
            }
            // Inaktivitaets-Timeout - siehe SettingsStore::menuIdleTimeoutMs().
            if (TouchInput::msSinceLastTap() >= SettingsStore::menuIdleTimeoutMs()) return;
            MenuStars::update(gfx);
            delay(20);
        }
    }

    constexpr uint8_t STAR_COUNT = 28;
    struct Star {
        int16_t x, y;
        uint8_t phase;
        uint8_t speed;
    };
    Star stars[STAR_COUNT];
    bool starsInitialized = false;

    void initStarsIfNeeded() {
        if (starsInitialized) return;
        int16_t panelTop = Config::SCREEN_HEIGHT - DETAIL_PANEL_H;
        randomSeed((uint32_t)esp_random());
        for (uint8_t i = 0; i < STAR_COUNT; i++) {
            stars[i].x = 6 + random(0, Config::SCREEN_WIDTH - 12);
            stars[i].y = panelTop + 10 + random(0, DETAIL_PANEL_H - 20);
            stars[i].phase = (uint8_t)random(0, 256);
            stars[i].speed = 1 + random(0, 3);
        }
        starsInitialized = true;
    }

    void updateDetailPanelStars(TFT_eSPI& gfx) {
        initStarsIfNeeded();
        for (uint8_t i = 0; i < STAR_COUNT; i++) {
            stars[i].phase += stars[i].speed;
            uint8_t bright = (stars[i].phase < 128)
                ? (uint8_t)(stars[i].phase * 2)
                : (uint8_t)((255 - stars[i].phase) * 2);
            uint16_t color = UiTheme::accentColorDimmed(gfx, bright / 255.0f);
            gfx.drawPixel(stars[i].x, stars[i].y, color);
        }
    }

    // Hintergrund-Sterne AUSSERHALB des Radarkreises (auf Wunsch: dasselbe
    // dekorative Sternenfunkeln wie im Detail-Panel/Menue, aber ohne mit
    // dem staendig neu gezeichneten Kreisinhalt zu kollidieren - genau DAS
    // wuerde "ruckeln" verursachen, da Sweep-Linie/Blips/Ringe innerhalb
    // des Kreises bei jedem tick() sowieso neu gezeichnet werden und dabei
    // die Sterne dort staendig wieder verschlucken wuerden). Ausserhalb
    // des Kreises bleibt der Hintergrund dauerhaft schwarz und wird von
    // sonst niemandem angefasst - dort koennen die Sterne frei vor sich
    // hin twinkeln, voellig unabhaengig von Sweep-Linie/Blip-Redraws.
    constexpr uint8_t BG_STAR_COUNT = 20;
    struct BgStar {
        int16_t x, y;
        uint8_t phase;
        uint8_t speed;
    };
    BgStar bgStars[BG_STAR_COUNT];
    bool bgStarsInitialized = false;

    // Platziert jeden Stern per Rejection-Sampling irgendwo im Bereich
    // [top..L.infoTop) x [0..SCREEN_WIDTH), aber nur wenn der Punkt
    // ausserhalb von Radius+MARGIN um den Kreismittelpunkt liegt (MARGIN
    // haelt zusaetzlich Abstand zum Ring und zum "N"-Kompasslabel knapp
    // ausserhalb des Kreises). Findet ein Versuch nach 25 Anlaeufen keinen
    // passenden Punkt (praktisch nie, da links/rechts vom Kreis immer
    // reichlich Platz ist), wird einfach der letzte Versuchspunkt
    // uebernommen - rein kosmetisches Feature, kein Grund fuer eine
    // Endlosschleife.
    void initBgStarsIfNeeded(const Layout& L, int16_t top) {
        if (bgStarsInitialized) return;
        randomSeed((uint32_t)esp_random());
        constexpr int16_t MARGIN = 6;
        int32_t minDist = L.radius + MARGIN;
        int32_t minDistSq = minDist * minDist;
        for (uint8_t i = 0; i < BG_STAR_COUNT; i++) {
            int16_t x = 0, y = 0;
            for (uint8_t attempt = 0; attempt < 25; attempt++) {
                x = (int16_t)random(2, Config::SCREEN_WIDTH - 2);
                y = (int16_t)random(top + 2, L.infoTop - 2);
                int32_t dx = x - L.cx, dy = y - L.cy;
                if (dx * dx + dy * dy > minDistSq) break;
            }
            bgStars[i].x = x;
            bgStars[i].y = y;
            bgStars[i].phase = (uint8_t)random(0, 256);
            bgStars[i].speed = (uint8_t)(1 + random(0, 3));
        }
        bgStarsInitialized = true;
    }

    void updateBgStars(TFT_eSPI& gfx, const Layout& L, int16_t top) {
        initBgStarsIfNeeded(L, top);
        for (uint8_t i = 0; i < BG_STAR_COUNT; i++) {
            bgStars[i].phase += bgStars[i].speed;
            uint8_t bright = (bgStars[i].phase < 128)
                ? (uint8_t)(bgStars[i].phase * 2)
                : (uint8_t)((255 - bgStars[i].phase) * 2);
            uint16_t color = UiTheme::accentColorDimmed(gfx, bright / 255.0f);
            gfx.drawPixel(bgStars[i].x, bgStars[i].y, color);
        }
    }

    // Gedimmtes 3h-Wettervorschau-Symbol in der oberen rechten Ecke
    // ausserhalb des Radarkreises (Alex' Wunsch) - gleiche Symbol-Formen
    // wie das bestehende Header-Wetter-Icon (drawCloudShape()/
    // drawSunShape() in main.cpp), hier aber lokal dupliziert (gfx-
    // parametrisiert statt an main.cpp's globales tft gebunden, siehe
    // CLAUDE.md "jeder Screen unabhaengig lauffaehig") UND in der
    // Themenfarbe statt der festen Wetter-Icon-Farben (Gelb/Grau/Blau).
    // Fester Anker-Punkt statt dynamischer Positionierung relativ zu L -
    // rechnerisch geprueft: selbst beim maximal moeglichen Radius
    // (SCREEN_WIDTH/2-6, durch die Breite begrenzt) bleibt dieser Punkt
    // mit deutlichem Abstand (>15px) ausserhalb des Kreises, unabhaengig
    // von der gewaehlten Radar-Reichweite.
    // Naeher an die tatsaechliche Bildschirmecke geschoben (war vorher
    // SCREEN_WIDTH-28 / top+22) - sass dort noch zu nah am Kreisrand und
    // kollidierte mit der Nordost-Rasterspeiche bei aktivem "Klassik-
    // Radar" (30/60-Grad-Speichen, siehe drawStaticBackground()). Rechnerisch
    // bleibt auch dieser Punkt bei jedem moeglichen Radius (maximal
    // SCREEN_WIDTH/2-6, siehe computeLayout()) klar ausserhalb des Kreises,
    // aber mit spuerbar mehr Puffer als vorher.
    // Feinjustierung: 1px nach links, 3px nach oben (Alex' Wunsch) - war
    // vorher SCREEN_WIDTH-20 / 16 / 40.
    constexpr int16_t FORECAST_ICON_CX = Config::SCREEN_WIDTH - 21;
    constexpr int16_t FORECAST_ICON_CY_OFFSET = 13; // relativ zu "top"
    constexpr int16_t FORECAST_TEXT_Y_OFFSET = 37;  // relativ zu "top"

    void drawForecastCloudShape(TFT_eSPI& gfx, int16_t cx, int16_t cy, uint16_t color) {
        gfx.fillCircle((int16_t)(cx - 7), (int16_t)(cy + 1), 4, color);
        gfx.fillCircle((int16_t)(cx - 1), (int16_t)(cy - 3), 5, color);
        gfx.fillCircle((int16_t)(cx + 6), cy, 5, color);
        gfx.fillRect((int16_t)(cx - 11), cy, 18, 4, color);
    }

    void drawForecastSunShape(TFT_eSPI& gfx, int16_t cx, int16_t cy, int16_t r, uint16_t color) {
        gfx.fillCircle(cx, cy, r, color);
        for (uint8_t i = 0; i < 8; i++) {
            float angle = i * (PI / 4.0f);
            int16_t x1 = (int16_t)(cx + (r + 3) * cosf(angle));
            int16_t y1 = (int16_t)(cy + (r + 3) * sinf(angle));
            int16_t x2 = (int16_t)(cx + (r + 6) * cosf(angle));
            int16_t y2 = (int16_t)(cy + (r + 6) * sinf(angle));
            gfx.drawLine(x1, y1, x2, y2, color);
        }
    }

    // Eine der sechs Wetterlagen als kleines Symbol - urspruenglich nur
    // Teil von drawForecastCorner() unten, jetzt als eigene Funktion
    // herausgezogen, damit showForecastTimelineInfo() (neuer Info-Screen
    // beim Antippen der Wettervorschau-Ecke, siehe dort) dieselben Formen
    // fuer die vier Zeitpunkte des Stundenverlaufs wiederverwenden kann,
    // statt die Formen ein zweites Mal nachzubauen - beide Aufrufer sind
    // im selben File, kein Bruch der sonstigen Pro-Screen-Unabhaengigkeit
    // (die betrifft nur getrennte Screen-Dateien, siehe CLAUDE.md).
    // colorful=true verwendet fuer Sonne/Wolke/Regen/Schnee/Blitz dieselben
    // festen Farben wie das bereits bestehende bunte Wetter-Icon in
    // main.cpp (drawWeatherIcon()/drawCloudShape()/drawSunShape(), z.B. auf
    // dem Ruhebildschirm) statt der uebergebenen "color" - Alex' Wunsch fuer
    // den grossen Vollbild-Stundenverlauf-Screen (showForecastTimelineInfo()
    // unten). Die kleine, bewusst gedimmte Eckanzeige (drawForecastCorner())
    // bleibt beim Default false, also weiterhin einfarbig/gedimmt.
    void drawWeatherConditionIcon(TFT_eSPI& gfx, int16_t cx, int16_t cy, Weather::Condition condition, uint16_t color, bool colorful = false) {
        uint16_t sunColor = colorful ? TFT_YELLOW : color;
        uint16_t cloudColor = colorful ? TFT_LIGHTGREY : color;
        uint16_t rainColor = colorful ? TFT_SKYBLUE : color;
        uint16_t snowColor = colorful ? TFT_WHITE : color;
        uint16_t boltColor = colorful ? TFT_YELLOW : color;

        switch (condition) {
            case Weather::Condition::Clear:
                drawForecastSunShape(gfx, cx, cy, 9, sunColor);
                break;
            case Weather::Condition::PartlyCloudy:
                drawForecastSunShape(gfx, (int16_t)(cx - 6), (int16_t)(cy - 4), 6, sunColor);
                drawForecastCloudShape(gfx, (int16_t)(cx + 5), (int16_t)(cy + 3), cloudColor);
                break;
            case Weather::Condition::Cloudy:
                drawForecastCloudShape(gfx, cx, cy, cloudColor);
                break;
            case Weather::Condition::Rain:
                drawForecastCloudShape(gfx, cx, (int16_t)(cy - 4), cloudColor);
                gfx.drawLine((int16_t)(cx - 6), (int16_t)(cy + 6), (int16_t)(cx - 9), (int16_t)(cy + 12), rainColor);
                gfx.drawLine(cx,                (int16_t)(cy + 6), (int16_t)(cx - 3), (int16_t)(cy + 12), rainColor);
                gfx.drawLine((int16_t)(cx + 6), (int16_t)(cy + 6), (int16_t)(cx + 3), (int16_t)(cy + 12), rainColor);
                break;
            case Weather::Condition::Snow:
                drawForecastCloudShape(gfx, cx, (int16_t)(cy - 4), cloudColor);
                gfx.drawPixel((int16_t)(cx - 6), (int16_t)(cy + 9), snowColor);
                gfx.drawPixel(cx,                (int16_t)(cy + 11), snowColor);
                gfx.drawPixel((int16_t)(cx + 6), (int16_t)(cy + 9), snowColor);
                break;
            case Weather::Condition::Thunderstorm:
                drawForecastCloudShape(gfx, cx, (int16_t)(cy - 4), cloudColor);
                gfx.drawLine(cx,                (int16_t)(cy + 4),  (int16_t)(cx - 4), (int16_t)(cy + 10), boltColor);
                gfx.drawLine((int16_t)(cx - 4), (int16_t)(cy + 10), (int16_t)(cx + 1), (int16_t)(cy + 10), boltColor);
                gfx.drawLine((int16_t)(cx + 1), (int16_t)(cy + 10), (int16_t)(cx - 3), (int16_t)(cy + 16), boltColor);
                break;
            default:
                break;
        }
    }

    // Nur sichtbar, wenn eine 3h-Vorhersage vorliegt UND sie sich vom
    // AKTUELLEN Wetter unterscheidet (Alex' ausdruecklicher Wunsch - bei
    // gleichbleibender Lage keine Anzeige). Wird wie updateBgStars() aus
    // tick() heraus im 80ms-Takt neu gezeichnet (siehe dortiger
    // Kommentar), damit es das render()-Vollclear ueberlebt, ohne bis zu
    // 80ms lang zu verschwinden/zu flackern.
    void drawForecastCorner(TFT_eSPI& gfx, int16_t top) {
        // Teil des gemeinsamen "Overlay"-Schalters (Menue > System > Radar-
        // Darstellung, SettingsStore::eventCornerOverlayEnabled()) - steuert
        // zusammen mit der Flughafen-Anzeige und der Ereignis-Ecke alle drei
        // optionalen Eckanzeigen. Das Live-Verkehr-Icon (andere Funktion,
        // drawLiveTrafficCornerButton()) haengt bewusst NICHT an diesem
        // Schalter - es ist immer sichtbar, kein optionales Overlay.
        if (!SettingsStore::eventCornerOverlayEnabled()) return;
        Weather::Forecast fc = Weather::currentForecast();
        Weather::Condition cur = Weather::current();
        if (!fc.available) return;
        if (cur == Weather::Condition::Unknown || fc.condition == Weather::Condition::Unknown) return;
        if (fc.condition == cur) return;

        int16_t cx = FORECAST_ICON_CX;
        int16_t cy = (int16_t)(top + FORECAST_ICON_CY_OFFSET);
        // Deutlich gedimmt statt volle Themenfarbe (Alex' Wunsch: "kaum
        // sichtbar/sehr dezent" - 0.45 war noch genauso kraeftig wie
        // normale UI-Elemente, jetzt auf ~18% reduziert) - gleicher Dimm-
        // Mechanismus wie drawWorldMap()/updateBgStars() oben.
        uint16_t color = UiTheme::accentColorDimmed(gfx, 0.18f);

        drawWeatherConditionIcon(gfx, cx, cy, fc.condition, color);

        // "in 3h" fett (1px-Offset-Technik, gleiches Muster wie
        // drawCenteredWrappedBold() in first_run_welcome_screen.cpp).
        int16_t textY = (int16_t)(top + FORECAST_TEXT_Y_OFFSET);
        gfx.setTextDatum(MC_DATUM);
        gfx.setTextColor(color, TFT_BLACK);
        gfx.drawString(I18n::t(StringId::FORECAST_CORNER_LABEL), cx, textY);
        gfx.drawString(I18n::t(StringId::FORECAST_CORNER_LABEL), (int16_t)(cx + 1), textY);
        gfx.setTextDatum(TL_DATUM);
    }

    // Antippbare Flaeche fuer die 3h-Wettervorschau-Ecke (Icon + Text,
    // siehe drawForecastCorner() oben) - grosszuegig bemessen, deckt beide
    // Elemente plus etwas Rand ab, damit ein Tap nicht pixelgenau treffen
    // muss (gleiches Prinzip wie nearestAirportCornerRect()/eventCornerRect()).
    Rect forecastCornerRect(int16_t top) {
        int16_t x0 = (int16_t)(FORECAST_ICON_CX - 24);
        return {x0, top, (int16_t)(Config::SCREEN_WIDTH - x0), 48};
    }

    // Eigener Info-Screen beim Antippen der 3h-Wettervorschau-Ecke (siehe
    // forecastCornerRect()/drawForecastCorner() oben) - zeigt einen kurzen
    // Stundenverlauf (jetzt/+3h/+6h/+9h) plus Zusatzdetails (Wind,
    // Niederschlagswahrscheinlichkeit) zum aktuellen Zeitpunkt, alles aus
    // denselben bereits abgefragten Open-Meteo-Daten wie die bestehende
    // Kurzvorhersage (Weather::currentHourlyTimeline(), siehe dortiger
    // Kommentar in weather.h/.cpp - keine zusaetzliche Netzwerkanfrage).
    // Vollbild-Stil wie showAltitudeLegendScreen() oben (kein Boxed-
    // Overlay wie MenuScreen::showInfoScreen(), da hier zusaetzlich zum
    // Text noch die vier Wetter-Icons Platz brauchen, die
    // showInfoScreen() nicht kennt - siehe CLAUDE.md-Ausnahmeregel dazu).
    void showForecastTimelineInfo(TFT_eSPI& gfx) {
        MenuStars::reset();
        gfx.setTextSize(1);

        constexpr int16_t textMaxWidth = Config::SCREEN_WIDTH - 20;
        constexpr int16_t LINE_H = 16;
        constexpr int16_t TITLE_Y = 14;
        constexpr int MAX_TITLE_LINES = 2;
        String titleLines[MAX_TITLE_LINES];
        int titleLineCount = MenuScreen::layoutTitleLines(gfx, I18n::t(StringId::WEATHER_FORECAST_INFO_TITLE),
                                                            textMaxWidth, titleLines, MAX_TITLE_LINES);

        Rect backBtn = {10, (int16_t)(Config::SCREEN_HEIGHT - 50), (int16_t)(Config::SCREEN_WIDTH - 20), 40};

        gfx.fillScreen(TFT_BLACK);
        gfx.setTextDatum(MC_DATUM);
        gfx.setTextColor(themeBaseColor(gfx), TFT_BLACK);
        for (int i = 0; i < titleLineCount; i++) {
            gfx.drawString(titleLines[i], Config::SCREEN_WIDTH / 2, (int16_t)(TITLE_Y + i * LINE_H));
        }
        gfx.setTextDatum(TL_DATUM);

        int16_t y = (int16_t)(TITLE_Y + titleLineCount * LINE_H + 10);

        Weather::HourlyTimeline timeline = Weather::currentHourlyTimeline();
        bool anyAvailable = false;
        for (uint8_t i = 0; i < Weather::HOURLY_TIMELINE_COUNT; i++) {
            if (timeline.points[i].available) anyAvailable = true;
        }

        if (!anyAvailable) {
            // Noch keine erfolgreiche Wetterabfrage (z.B. kurz nach dem
            // Boot) - Hinweistext statt leerer Flaeche, ueber layoutWrapped()
            // statt eines ungeprueften println() (CLAUDE.md-Pflicht).
            gfx.setTextColor(TFT_WHITE, TFT_BLACK);
            layoutWrapped(gfx, 10, (int16_t)(y + 6), textMaxWidth, LINE_H,
                           I18n::t(StringId::WEATHER_FORECAST_INFO_UNAVAILABLE));
        } else {
            // Stundenverlauf: vier gleich breite Spalten (Icon, grobe
            // Uhrzeit bzw. "Jetzt" fuer die erste Spalte, Temperatur in der
            // eingestellten Einheit - LocationManager::useMetricUnits(),
            // gleiche Umschaltung wie ueberall sonst im Projekt).
            constexpr int16_t COL_W = Config::SCREEN_WIDTH / Weather::HOURLY_TIMELINE_COUNT;
            int16_t iconCy = (int16_t)(y + 16);
            int16_t timeCy = (int16_t)(iconCy + 20);
            int16_t tempCy = (int16_t)(timeCy + 16);
            bool metric = LocationManager::useMetricUnits();

            gfx.setTextDatum(MC_DATUM);
            for (uint8_t i = 0; i < Weather::HOURLY_TIMELINE_COUNT; i++) {
                const Weather::HourlyPoint& p = timeline.points[i];
                if (!p.available) continue;
                int16_t cx = (int16_t)(COL_W * i + COL_W / 2);

                drawWeatherConditionIcon(gfx, cx, iconCy, p.condition, themeBaseColor(gfx), true);

                gfx.setTextColor(themeBaseColor(gfx), TFT_BLACK);
                if (i == 0) {
                    gfx.drawString(I18n::t(StringId::WEATHER_FORECAST_INFO_NOW_LABEL), cx, timeCy);
                } else {
                    char timeBuf[8];
                    snprintf(timeBuf, sizeof(timeBuf), "%02u:00", (unsigned)p.localHour);
                    gfx.drawString(timeBuf, cx, timeCy);
                }

                float displayTemp = metric ? p.temperatureC : (p.temperatureC * 9.0f / 5.0f + 32.0f);
                char tempBuf[10];
                snprintf(tempBuf, sizeof(tempBuf), "%.0f°%s", displayTemp, metric ? "C" : "F");
                gfx.setTextColor(TFT_WHITE, TFT_BLACK);
                gfx.drawString(tempBuf, cx, tempCy);
            }
            gfx.setTextDatum(TL_DATUM);

            // Zusatzdetails zum aktuellen Zeitpunkt: Windrichtung (Kompass-
            // Kuerzel, dieselbe compassLabel()-Funktion wie beim
            // Peilungs-Label) + -geschwindigkeit, sowie Niederschlags-
            // wahrscheinlichkeit - beide nur, wenn tatsaechlich verfuegbar
            // (Wind ist Teil derselben current_weather-Antwort wie die
            // Regen-Effekt-Windrichtung, Niederschlagswahrscheinlichkeit
            // ein neu ergaenztes hourly-Feld, siehe weather.cpp). Aktuelle
            // Temperatur bewusst nicht nochmal wiederholt - steht bereits
            // gut sichtbar in der "Jetzt"-Spalte oben.
            int16_t detailY = (int16_t)(tempCy + 24);
            gfx.setTextColor(TFT_WHITE, TFT_BLACK);

            float windSpeed = Weather::currentWindSpeedKmh();
            float windDir = Weather::currentWindDirectionDeg();
            if (windSpeed >= 0.0f && windDir >= 0.0f) {
                String windLine = String(I18n::t(StringId::WEATHER_FORECAST_INFO_WIND_PREFIX)) +
                                   compassLabel(windDir) + ", " + String(windSpeed, 0) + " km/h";
                detailY = layoutWrapped(gfx, 10, detailY, textMaxWidth, LINE_H, windLine);
                detailY += 4;
            }

            int8_t precipProb = Weather::currentPrecipitationProbabilityPercent();
            if (precipProb >= 0) {
                String precipLine = String(I18n::t(StringId::WEATHER_FORECAST_INFO_PRECIP_PREFIX)) +
                                     String(precipProb) + "%";
                layoutWrapped(gfx, 10, detailY, textMaxWidth, LINE_H, precipLine);
            }
        }

        drawButton(gfx, backBtn, I18n::t(StringId::OK));

        while (true) {
            TouchInput::Point tap;
            if (TouchInput::wasTapped(tap)) {
                if (backBtn.contains(tap.x, tap.y)) return;
            }
            // Inaktivitaets-Timeout - siehe SettingsStore::menuIdleTimeoutMs().
            if (TouchInput::msSinceLastTap() >= SettingsStore::menuIdleTimeoutMs()) return;
            MenuStars::update(gfx);
            delay(20);
        }
    }

    // Antippbares Radar-Icon in der unteren linken Radarecke - IMMER
    // sichtbar (nicht mehr an OtaUpdate::isUpdateAvailable() gekoppelt),
    // oeffnet direkt LiveTrafficScreen::run(). Frueher zeigte diese Ecke
    // ein pulsierendes "!"-Icon, NUR bei verfuegbarem Update (siehe Git-
    // Historie) - der Update-Hinweis ist auf den roten, jetzt pulsierenden
    // Punkt am Menu-Button umgezogen (main.cpp::drawMenuButton()), damit
    // diese Ecke dauerhaft als Live-Verkehr-Zugang dienen kann (der
    // Live-Verkehr-Screen war vorher nur tief im Menue erreichbar und
    // wurde praktisch nie gefunden).
    //
    // Geometrie (Kreisflaeche/Position) UNVERAENDERT gegenueber dem
    // frueheren Update-Icon uebernommen - bereits sorgfaeltig gegen
    // Sweep-Kreis und Trennlinie abgestimmt (siehe Git-Historie fuer die
    // urspruengliche Herleitungsrechnung, an der Geometrie selbst hat sich
    // nichts geaendert). EIN einziger fillCircle()-Aufruf als
    // Hintergrundflaeche (garantiert luecklos, siehe Git-Historie: zwei
    // ueberlagerte drawCircle()-Aufrufe zeigten bei diesem kleinen Radius
    // Luecken an den Kardinalpunkten) - das Symbol wird darauf als
    // Aussparung in TFT_BLACK gezeichnet (Zielmarkierung: ein Ring in der
    // Mitte, vier kurze achsenparallele Striche an den vier
    // Himmelsrichtungen, ein Mittelpunkt-Punkt). Ersetzt das fruehere
    // Radarschirm-Icon (zwei Ringe + diagonaler Peilstrahl + Blip-Punkt,
    // siehe Git-Historie) - bei dieser kleinen Groesse wirkte das zu
    // detailreich/"matschig" und die diagonale Linie rasterte unsauber.
    constexpr int16_t LIVE_TRAFFIC_ICON_CX = 22;
    constexpr int16_t LIVE_TRAFFIC_ICON_R = 12;
    constexpr int16_t LIVE_TRAFFIC_ICON_CY_OFFSET_FROM_LINE = 31;

    Rect liveTrafficCornerButtonRect() {
        int16_t cy = (int16_t)(Config::SCREEN_HEIGHT - infoBarHeight() - LIVE_TRAFFIC_ICON_CY_OFFSET_FROM_LINE);
        return {(int16_t)(LIVE_TRAFFIC_ICON_CX - LIVE_TRAFFIC_ICON_R), (int16_t)(cy - LIVE_TRAFFIC_ICON_R),
                (int16_t)(LIVE_TRAFFIC_ICON_R * 2), (int16_t)(LIVE_TRAFFIC_ICON_R * 2)};
    }

    void drawLiveTrafficCornerButton(TFT_eSPI& gfx) {
        Rect box = liveTrafficCornerButtonRect();
        int16_t cx = (int16_t)(box.x + LIVE_TRAFFIC_ICON_R);
        int16_t cy = (int16_t)(box.y + LIVE_TRAFFIC_ICON_R);

        // Dezente, NICHT pulsierende Helligkeit - gleicher gedimmter Stil
        // wie das Wetter-Vorschau-Symbol oben rechts (drawForecastCorner(),
        // 0.18 Helligkeitsfaktor) - dieses Icon soll ruhig/dauerhaft dort
        // sitzen, das Pulsieren ist jetzt Sache des Update-Hinweises am
        // Menu-Button (main.cpp).
        uint16_t color = UiTheme::accentColorDimmed(gfx, 0.18f);

        // EIN einziger fillCircle()-Aufruf - garantiert geschlossen, keine
        // Umriss-Luecken (siehe Kommentar oben).
        gfx.fillCircle(cx, cy, LIVE_TRAFFIC_ICON_R, color);

        // Zielmarkierung als Aussparung in TFT_BLACK (Kontrastfarbe zur
        // gefuellten Kreisflaeche) - bewusst rein achsenparallel (keine
        // Diagonalen), damit nichts unsauber rastert: ein Ring in der
        // Mitte, vier kurze Striche an den vier Himmelsrichtungen, ein
        // Mittelpunkt-Punkt. Alles klein genug, um mit Rand in den
        // 24px-Kreisdurchmesser (R=12) zu passen.
        //
        // Der Ring wird NICHT als Linien-Umriss gezeichnet (zwei
        // ueberlagerte drawCircle()-Aufrufe fuer Aussen-/Innenradius
        // zeigen bei diesem kleinen Radius Luecken an den Kardinalpunkten,
        // siehe Kommentar oben) - stattdessen "gestanzt": zuerst ein
        // fillCircle() mit dem Aussenradius in TFT_BLACK, danach ein
        // zweiter fillCircle() mit dem Innenradius in der gedimmten
        // Themenfarbe darueber. Das stanzt die Ringform luecklos aus.
        constexpr int16_t RING_OUTER_R = 6;
        constexpr int16_t RING_INNER_R = 4;
        constexpr int16_t CENTER_DOT_R = 1;
        constexpr int16_t TICK_INNER = 8;  // Abstand Tick-Anfang zum Mittelpunkt
        constexpr int16_t TICK_OUTER = 11; // Abstand Tick-Ende zum Mittelpunkt (1px Rand zu R=12)
        constexpr int16_t TICK_LEN = TICK_OUTER - TICK_INNER;
        constexpr int16_t TICK_W = 2; // Strichbreite in px

        gfx.fillCircle(cx, cy, RING_OUTER_R, TFT_BLACK);
        gfx.fillCircle(cx, cy, RING_INNER_R, color);

        // Vier Striche als fillRect() (statt drawLine()), je knapp
        // ausserhalb des Rings beginnend und mit sichtbarem Rand zum
        // aeusseren Kreisrand endend.
        gfx.fillRect((int16_t)(cx - TICK_W / 2), (int16_t)(cy - TICK_OUTER), TICK_W, TICK_LEN, TFT_BLACK); // oben
        gfx.fillRect((int16_t)(cx - TICK_W / 2), (int16_t)(cy + TICK_INNER), TICK_W, TICK_LEN, TFT_BLACK); // unten
        gfx.fillRect((int16_t)(cx - TICK_OUTER), (int16_t)(cy - TICK_W / 2), TICK_LEN, TICK_W, TFT_BLACK); // links
        gfx.fillRect((int16_t)(cx + TICK_INNER), (int16_t)(cy - TICK_W / 2), TICK_LEN, TICK_W, TFT_BLACK); // rechts

        gfx.fillCircle(cx, cy, CENTER_DOT_R, TFT_BLACK);
    }

    // "Naechster Flughafen"-Anzeige in der oberen linken Radarecke -
    // IMMER sichtbar (kein Ereignis-getriggertes Ein-/Ausblenden wie bei
    // Wetter-Symbol/Update-Icon), Daten aus Weather::currentNearestAirport()
    // (dort ermittelt, um die AirportLookup-SD-Abfrage nicht zusaetzlich
    // hier zu wiederholen, siehe weather.h). Gleicher gedimmter Stil wie
    // das Wetter-Symbol (0.18 Helligkeitsfaktor).
    //
    // Ueberarbeitet auf DREI linksbuendige Zeilen (Code / Distanz /
    // Peilung) statt vorher zwei ZENTRIERTE Zeilen - bei einem
    // dreistelligen km-Wert plus Peilung (z.B. "999km SW", getestet per
    // Simulation) haette die zentrierte Variante zur HAELFTE nach LINKS
    // ueber den Bildschirmrand hinaus gemalt (MC_DATUM zentriert um
    // cx=20, ein 8-Zeichen-String reicht dabei bis x=-12). Linksbuendig
    // (ML_DATUM) ab einem festen Anker waechst der Text stattdessen immer
    // nach RECHTS, also kontrolliert in Richtung Kreis statt unkontrolliert
    // ueber den Bildschirmrand - UND jede Zeile ist durch die Aufteilung
    // auf drei kurze Zeilen ohnehin viel kuerzer (max. 5 Zeichen: "999km").
    //
    // Kreisrand-Check fuer die UNTERSTE (= dem Kreis am naechsten liegende)
    // Zeile, Standardfall (Radius=102, L.cx=120/L.cy=147, top=29):
    //   line3Y (Peilung)  = top + CY_OFFSET(18) + GAP(13)   = 60
    //   dy = 60 - 147 = -87, dx_max = sqrt(102^2-87^2) = 53.2
    //   Kreisrand an dieser Hoehe: x = 120 - 53.2            = 66.8
    //   Laengste Zeile ("999km", 5 Zeichen, ~9px/Zeichen)    = ~45px
    //   Textrechte Kante = ANKER_X(6) + 45                   = 51
    //   Puffer zum Kreisrand: 66.8 - 51                      = ~16px
    // Alle drei Zeilen bleiben damit sicher innerhalb des Eckbereichs,
    // unabhaengig von der tatsaechlichen Distanz (max. 3-stellig + "km").
    constexpr int16_t AIRPORT_INFO_X = 6;
    constexpr int16_t AIRPORT_INFO_CY_OFFSET = 18; // relativ zu "top"
    constexpr int16_t AIRPORT_INFO_LINE_GAP = 13;

    // Antippbare Flaeche fuer alle drei Zeilen (siehe handleTap()) - grosszuegig
    // bemessen (deckt auch etwas Rand um den Text ab), damit ein Tap nicht
    // pixelgenau treffen muss.
    Rect nearestAirportCornerRect(int16_t top) {
        int16_t y0 = (int16_t)(top + AIRPORT_INFO_CY_OFFSET - AIRPORT_INFO_LINE_GAP - 8);
        return {0, y0, 90, (int16_t)(2 * AIRPORT_INFO_LINE_GAP + 16)};
    }

    void drawNearestAirportCorner(TFT_eSPI& gfx, int16_t top) {
        // Teil des gemeinsamen "Overlay"-Schalters, siehe Kommentar in
        // drawForecastCorner() oben.
        if (!SettingsStore::eventCornerOverlayEnabled()) return;
        Weather::NearestAirport na = Weather::currentNearestAirport();
        if (!na.available) return;

        // Respektiert dieselbe zentrale IATA/ICAO-Einstellung wie das
        // Detail-Panel (SettingsStore::useIataAirportCodes()) - faellt auf
        // ICAO zurueck, wenn IATA gewuenscht, aber (noch) nicht ermittelt
        // werden konnte (siehe fetchAirportIata() in weather.cpp).
        bool useIata = SettingsStore::useIataAirportCodes() && na.iata[0];
        const char* code = useIata ? na.iata : na.icao;

        char distLine[12];
        if (LocationManager::useMetricUnits()) {
            snprintf(distLine, sizeof(distLine), "%.0fkm", na.distanceKm);
        } else {
            snprintf(distLine, sizeof(distLine), "%.0fnm", Units::kmToNm(na.distanceKm));
        }
        const char* bearingLine = compassLabel(na.bearingDeg);

        int16_t x = AIRPORT_INFO_X;
        int16_t line1Y = (int16_t)(top + AIRPORT_INFO_CY_OFFSET - AIRPORT_INFO_LINE_GAP);
        int16_t line2Y = (int16_t)(top + AIRPORT_INFO_CY_OFFSET);
        int16_t line3Y = (int16_t)(top + AIRPORT_INFO_CY_OFFSET + AIRPORT_INFO_LINE_GAP);
        uint16_t color = UiTheme::accentColorDimmed(gfx, 0.18f);

        gfx.setTextDatum(ML_DATUM);
        gfx.setTextColor(color, TFT_BLACK);
        gfx.drawString(code, x, line1Y);
        gfx.drawString(code, (int16_t)(x + 1), line1Y); // fett, gleiche 1px-Offset-Technik wie oben
        gfx.drawString(distLine, x, line2Y);
        gfx.drawString(bearingLine, x, line3Y);
        gfx.setTextDatum(TL_DATUM);
    }

    // Ereignis-Ecke unten rechts (Alex' Wunsch) - zeigt an, ob GERADE ein
    // Militaer-/Behoerdenflug, ein Squawk-Wachposten-Treffer, ein
    // Rufzeichen-Watchlist-Treffer oder ein Airline-Filter-Treffer aktiv
    // ist (eventCorner-Zustand, siehe render()-Aufbau oben). NUR
    // Ereignisse, die der Nutzer selbst in einer Liste/einem Filter
    // eingerichtet hat (Alex' ausdruecklicher Wunsch) - die Militaer-/
    // Behoerdenflug-Erkennung war hier frueher ebenfalls Teil der
    // Rotation, wurde aber wieder entfernt: sie wird bereits am
    // Radar-Marker selbst (oranger Ring) UND in der Detail-Panel-Zeile
    // angezeigt, ein zusaetzliches Symbol in dieser Ecke war redundant.
    // Bei mehreren gleichzeitig aktiven Ereignissen rotieren Symbol/Text
    // alle 3s durch, in fester Prioritaet Squawk-Wachposten > Watchlist >
    // Airline-Filter. currentEventCornerType() ist die EINZIGE Stelle, die
    // "welches Ereignis wird gerade gezeigt" berechnet - sowohl
    // drawEventCorner() als auch der Tap-Handler in handleTap() nutzen
    // exakt diese Funktion, damit ein Tap IMMER zum aktuell sichtbaren
    // Symbol passt, auch waehrend der Rotation.
    enum class EventCornerType { None, SquawkWatch, CallsignWatch, AirlineFilter };

    constexpr uint32_t EVENT_CORNER_ROTATE_MS = 3000;

    EventCornerType currentEventCornerType() {
        EventCornerType active[3];
        uint8_t n = 0;
        if (eventCorner.squawkWatchActive) active[n++] = EventCornerType::SquawkWatch;
        if (eventCorner.callsignWatchActive) active[n++] = EventCornerType::CallsignWatch;
        if (eventCorner.airlineFilterActive) active[n++] = EventCornerType::AirlineFilter;
        if (n == 0) return EventCornerType::None;
        if (n == 1) return active[0];
        uint32_t idx = (millis() / EVENT_CORNER_ROTATE_MS) % n;
        return active[idx];
    }

    // Position spiegelbildlich zum Live-Verkehr-Icon (untere linke Ecke,
    // dort bereits rechnerisch mit 11.25-19px Puffer bestaetigt, siehe
    // drawLiveTrafficCornerButton()) - hier cx von rechts statt links gemessen,
    // gleiche cy-Formel. Fuer Text (Callsign/Airline-Kuerzel) zusaetzlich
    // eine per tft.textWidth() ABGESICHERTE Kuerzung (siehe
    // drawEventCorner() unten) - anders als beim vorherigen Update-Button-
    // Layoutproblem verlassen wir uns hier NICHT allein auf eine
    // rechnerische Abschaetzung der Zeichenbreite, sondern messen die
    // tatsaechliche Pixelbreite zur Laufzeit und kuerzen bei Bedarf, damit
    // JEDE Callsign-/Airline-Kuerzel-Laenge garantiert in den verfuegbaren
    // Platz passt.
    constexpr int16_t EVENT_CORNER_CX = Config::SCREEN_WIDTH - 22;
    constexpr int16_t EVENT_CORNER_CY_OFFSET_FROM_LINE = 31;
    // War vorher 12 - verkleinert (Alex' Wunsch), um Platz fuer die neue,
    // feste "naechstes Flugzeug"-Zeile direkt darunter zu schaffen (siehe
    // drawNearestAircraftCorner() weiter unten). Wirkt sich auf die
    // Clear-/Tap-Flaeche (eventCornerRect()) aus - NICHT auf die
    // tatsaechliche Groesse des SquawkWatch-Symbols selbst: das ist die
    // normale drawAircraftMarker(heavy=true)-Silhouette mit fest
    // verdrahteter Nase/Heck-Laenge (12/9px), unabhaengig von diesem
    // Radius hier. Deren Heck (9px nach unten von cy) landet zufaellig
    // exakt bei derselben Position wie dieser verkleinerte Radius - die
    // tatsaechliche untere Kante des sichtbaren Symbols bleibt also bei
    // cy+9, unveraendert gegenueber vorher (die vorherige Faellzeichnung
    // "vorher 19px, jetzt 22px" bezog sich faelschlich auf diesen Radius
    // statt auf die tatsaechliche Silhouette - siehe Geometrie-Kommentar
    // bei drawNearestAircraftCorner() fuer die korrekte, an der echten
    // Silhouette gemessene Rechnung).
    constexpr int16_t EVENT_CORNER_R = 9;
    // Textbereich: linker Rand rechnerisch geprueft (siehe unten), rechter
    // Rand kurz vor dem Bildschirmrand - zeichenweise Kuerzung zur
    // Laufzeit (drawTruncatedLeft()) haelt sich an diese Breite, egal wie
    // lang der Ausgangstext (Callsign bis 8 Zeichen) ist, es gibt also
    // KEIN Ueberlaufrisiko unabhaengig von der genauen Zeichenbreiten-
    // Schaetzung.
    //
    // Linke Kante rechnerisch (Standardfall, Radius=102, L.cx=120/
    // L.cy=147, top=29, cy=225 wie beim Update-Icon):
    //   Text-GLYPH ragt bei MC/ML_DATUM ca. 9px ueber cy hinaus (unser
    //   Font ist zwar baseline-verankert, TFT_eSPI zentriert bei
    //   Datum-Nutzung aber korrekt um die Glyphenbox, siehe CLAUDE.md-
    //   Fontkommentar) - oberste Glyphen-Kante also bei cy-9=216.
    //   dy = 216-147 = 69, dx_max = sqrt(102^2-69^2) = 75.1
    //   Kreisrand an dieser Hoehe: x = 120+75.1 = 195.1
    //   + 6px Sicherheitsabstand -> linke Textkante bei x=201
    // Alternativfall (Bodenfahrzeuge sichtbar, Radius=93, L.cy=138,
    // cy=207): Glyphenkante bei 198, dy=60, dx_max=71.1, Kreisrand=191.1
    // - x=201 liegt dort mit ~10px Puffer sogar noch sicherer.
    constexpr int16_t EVENT_CORNER_TEXT_X = 201;
    constexpr int16_t EVENT_CORNER_TEXT_MAX_W = 35; // bis x=236, 4px vor dem Bildschirmrand (240)

    Rect eventCornerRect(int16_t top) {
        int16_t cy = (int16_t)(Config::SCREEN_HEIGHT - infoBarHeight() - EVENT_CORNER_CY_OFFSET_FROM_LINE);
        // Grosszuegige, gemeinsame Tap-Flaeche fuer Icon- UND Text-Faelle
        // (deckt beide moeglichen Positionen ab, praezises Pixel-Treffen
        // nicht noetig).
        return {(int16_t)(EVENT_CORNER_TEXT_X - 6), (int16_t)(cy - EVENT_CORNER_R - 4),
                (int16_t)(Config::SCREEN_WIDTH - (EVENT_CORNER_TEXT_X - 6)), (int16_t)(2 * EVENT_CORNER_R + 8)};
    }

    // Zeichnet "text", zur Laufzeit per tft.textWidth() auf maxWidth
    // gekuerzt (zeichenweise von hinten, kein "...", da bei so kurzen
    // Kuerzeln/Callsigns kein Platz fuer drei zusaetzliche Punkte bleibt) -
    // linksbuendig ab x, waechst also nach RECHTS (weg vom Radarkreis, zum
    // Bildschirmrand hin), siehe Geometrie-Kommentar oben.
    void drawTruncatedLeft(TFT_eSPI& gfx, const char* text, int16_t x, int16_t y, int16_t maxWidth) {
        String s = text;
        while (s.length() > 1 && gfx.textWidth(s) > maxWidth) {
            s.remove(s.length() - 1);
        }
        gfx.drawString(s, x, y);
    }

    void drawEventCorner(TFT_eSPI& gfx, int16_t top) {
        if (!SettingsStore::eventCornerOverlayEnabled()) return;
        EventCornerType type = currentEventCornerType();
        if (type == EventCornerType::None) return;

        // Vorheriges Symbol IMMER erst vollstaendig loeschen, bevor das
        // aktuelle gezeichnet wird - sonst blieb beim Rotationswechsel
        // (z.B. Flugzeug-Symbol -> Militaer-Ring) das alte Symbol stehen
        // und beide ueberlagerten sich sichtbar (Alex' Screenshot-
        // Meldung). eventCornerRect() deckt sowohl die Icon- als auch die
        // Text-Zeichenflaeche ab, ein einziges fillRect() genuegt daher
        // fuer alle vier Ereignistypen.
        Rect clearArea = eventCornerRect(top);
        gfx.fillRect(clearArea.x, clearArea.y, clearArea.w, clearArea.h, TFT_BLACK);

        int16_t cy = (int16_t)(Config::SCREEN_HEIGHT - infoBarHeight() - EVENT_CORNER_CY_OFFSET_FROM_LINE);
        int16_t cx = EVENT_CORNER_CX;
        // Fetter/praesenter als das rein dekorative Wetter-/Flughafen-Duo
        // (0.18) - dies hier ist ein tatsaechlicher Hinweis-/Alarm-artiger
        // Zustand, soll also deutlicher auffallen, bleibt aber weiterhin
        // klar gedimmt gegenueber normalen UI-Elementen (Alex' Wunsch:
        // "gedimmtes, fettes Symbol").
        uint16_t color = UiTheme::accentColorDimmed(gfx, 0.4f);

        gfx.setTextDatum(ML_DATUM);
        gfx.setTextColor(color, TFT_BLACK);

        switch (type) {
            case EventCornerType::SquawkWatch: {
                // Generische Flugzeug-Silhouette - dieselbe Funktion wie
                // fuer normale Flugzeug-Marker auf dem Radar (heading fest
                // "nach oben", heavy=true fuer volle/fette Optik).
                drawAircraftMarker(gfx, cx, cy, 0.0f, color, true);
                break;
            }
            case EventCornerType::CallsignWatch: {
                drawTruncatedLeft(gfx, eventCorner.watchlistCallsign, EVENT_CORNER_TEXT_X, cy, EVENT_CORNER_TEXT_MAX_W);
                drawTruncatedLeft(gfx, eventCorner.watchlistCallsign, (int16_t)(EVENT_CORNER_TEXT_X + 1), cy, EVENT_CORNER_TEXT_MAX_W); // fett
                break;
            }
            case EventCornerType::AirlineFilter: {
                drawTruncatedLeft(gfx, eventCorner.airlinePrefix, EVENT_CORNER_TEXT_X, cy, EVENT_CORNER_TEXT_MAX_W);
                drawTruncatedLeft(gfx, eventCorner.airlinePrefix, (int16_t)(EVENT_CORNER_TEXT_X + 1), cy, EVENT_CORNER_TEXT_MAX_W); // fett
                break;
            }
            default:
                break;
        }

        gfx.setTextDatum(TL_DATUM);
    }

    // Feste, NICHT ueber SettingsStore::eventCornerOverlayEnabled()
    // abschaltbare "naechstes Flugzeug"-Zeile direkt ueber der Trennlinie
    // zur Info-/Legenden-Leiste (Alex' Wunsch: gehoert fest zum
    // Radarscreen, nicht zum optionalen Overlay-Bereich wie
    // drawEventCorner()/drawForecastCorner() oben). Nutzt dieselbe, nach
    // Distanz sortierte AircraftTable wie ueberall sonst im Projekt (Index
    // 0 = naechstes Flugzeug, siehe aircraft_table.cpp::postFetchUpdate())
    // - keine neue Distanzberechnung. Bewusst KEIN Flugzeug-Symbol als
    // Font-Zeichen (Font deckt nur U+0020-U+015F ab, siehe CLAUDE.md) -
    // stattdessen ein kleines, selbst gezeichnetes Symbol, siehe
    // drawMiniAircraftIcon() unten.
    //
    // BEWUSST OHNE Text-Label ("Naechstes:") - anders als im Ruhebildschirm
    // (main.cpp::drawScreensaverNearestAircraft()) konkurriert der
    // Radarkreis hier um denselben Platz: per Live-Diagnose auf echter
    // Hardware gemessen, passte das kuerzeste der 8 Uebersetzungen
    // ("Nearest: ", 57px) nicht einmal ansatzweise in die verfuegbaren
    // ~17px zwischen Icon und sicherer Kreisrand-Grenze (siehe Rechnung
    // unten) - Icon+Distanz allein bleiben dagegen in jedem Fall sichtbar
    // und kollisionsfrei.
    //
    // Geometrie (Standardfall, Bodenfahrzeuge ausgeblendet ->
    // infoBarHeight()=64, L.cy=147, Radius=102, top=29 -> infoTop=256):
    //   lineY = infoTop - CY_OFFSET(9)                         = 247
    //   Text-/Icon-Oberkante ca. 9px ueber lineY (siehe
    //   EVENT_CORNER_TEXT_X-Kommentar oben fuer dieselbe Annahme) = 238
    //     dy = 238-147 = 91, dx_max = sqrt(102^2-91^2)          = 46.1
    //     Kreisrand an dieser Hoehe: x = 120+46.1               = 166.1
    //     + 6px Sicherheitsabstand -> sichere linke Grenze      = 172
    // Alternativfall (Bodenfahrzeuge sichtbar -> infoBarHeight()=82,
    // Radius=93, L.cy=138): lineY=229, Text-Oberkante=220, dy=82,
    // dx_max=43.9, Kreisrand=163.9+6=170 - liegt INNERHALB der 172 des
    // Standardfalls, 172 ist also fuer beide Faelle sicher. Icon+Distanz
    // brauchen zusammen nur ca. 40px (deutlich weniger als die
    // verfuegbaren 236-172=64px), Kollision damit ausgeschlossen.
    constexpr int16_t NEAREST_AIRCRAFT_CY_OFFSET_FROM_LINE = 9;
    constexpr int16_t NEAREST_AIRCRAFT_RIGHT_X = 236; // 4px vor dem Bildschirmrand
    constexpr int16_t NEAREST_AIRCRAFT_SAFE_LEFT_X = 172; // siehe Rechnung oben, nur noch fuer die Clear-Flaeche genutzt
    // Fuer Platzberechnungen (Icon-Breite) - der tatsaechliche Umriss ist
    // asymmetrisch, siehe drawMiniAircraftIcon() unten.
    constexpr int16_t NEAREST_AIRCRAFT_ICON_ARM = 4;

    // Kleine Flugzeug-Silhouette: Rumpf mit laengerer Nase als Heck (wie
    // bei der "grossen" generischen Silhouette drawAircraftMarker() unten,
    // nur passend fuer diesen winzigen Eckbereich verkleinert) plus kurze
    // Fluegel. Ein rein symmetrisches Kreuz (fruehere Version) sah auf dem
    // Display wie ein einfaches Plus-Zeichen aus, nicht wie ein Flugzeug
    // (Alex' Meldung) - die Asymmetrie Nase/Heck macht den Unterschied.
    // Feste Ausrichtung "nach oben", Heading spielt fuer dieses generische
    // Symbol keine Rolle.
    void drawMiniAircraftIcon(TFT_eSPI& gfx, int16_t cx, int16_t cy, uint16_t color) {
        constexpr int16_t NOSE = 5, TAIL = 3, WING = 4;
        gfx.drawLine(cx, (int16_t)(cy + TAIL), cx, (int16_t)(cy - NOSE), color);
        gfx.drawLine((int16_t)(cx - WING), cy, (int16_t)(cx + WING), cy, color);
    }

    void drawNearestAircraftCorner(TFT_eSPI& gfx, int16_t top) {
        AircraftTable::lock();
        Aircraft* table = AircraftTable::raw();
        bool haveAircraft = table[0].valid;
        float distKm = table[0].distanceKm;
        AircraftTable::unlock();

        int16_t lineY = (int16_t)(Config::SCREEN_HEIGHT - infoBarHeight() - NEAREST_AIRCRAFT_CY_OFFSET_FROM_LINE);

        // Bereich immer erst loeschen (Distanzwert aendert sich praktisch
        // jeden Zyklus) - deckt Icon+Text+Label-Bereich komplett ab.
        gfx.fillRect(NEAREST_AIRCRAFT_SAFE_LEFT_X, (int16_t)(lineY - 13),
                     (int16_t)(Config::SCREEN_WIDTH - NEAREST_AIRCRAFT_SAFE_LEFT_X), 18, TFT_BLACK);

        if (!haveAircraft) return;

        uint16_t color = UiTheme::accentColorDimmed(gfx, 0.4f);
        char distBuf[16];
        if (LocationManager::useMetricUnits()) {
            snprintf(distBuf, sizeof(distBuf), "%.0fkm", distKm);
        } else {
            snprintf(distBuf, sizeof(distBuf), "%.0fnm", Units::kmToNm(distKm));
        }

        gfx.setTextColor(color, TFT_BLACK);
        gfx.setTextDatum(MR_DATUM);
        gfx.drawString(distBuf, NEAREST_AIRCRAFT_RIGHT_X, lineY);
        int16_t distW = gfx.textWidth(distBuf);

        int16_t iconCx = (int16_t)(NEAREST_AIRCRAFT_RIGHT_X - distW - 6 - NEAREST_AIRCRAFT_ICON_ARM);
        drawMiniAircraftIcon(gfx, iconCx, lineY, color);
        gfx.setTextDatum(TL_DATUM);
    }
}

uint16_t themeColor(TFT_eSPI& gfx) {
    return themeBaseColor(gfx);
}

void invalidatePanel() {
    lastPanel.valid = false;
}

bool consumeHeaderRedrawFlag() {
    bool v = headerRedrawNeeded;
    headerRedrawNeeded = false;
    return v;
}

void render(TFT_eSPI& tft, int16_t top) {
    Layout L = computeLayout(top);
    float rangeKm = followMeEffectiveRangeKm(SettingsStore::rangeIndex());
    float followMeRotDeg = followMeRotationOffsetDeg();

    // Radar-Puls-Trigger: NUR bei echter Datenaenderung (Versionsvergleich),
    // nicht bei jedem render()-Aufruf - siehe Kommentar bei lastPulseVersion
    // oben. Laeuft unabhaengig davon, ob gerade ein Detail-Panel offen ist,
    // damit kein Datenwechsel waehrend eines geoeffneten Panels verloren geht.
    uint32_t currentDataVersion = AircraftTable::version();
    if (currentDataVersion != lastPulseVersion) {
        lastPulseVersion = currentDataVersion;
        if (SettingsStore::radarPulseEnabled()) {
            pulseActive = true;
            pulseStartMs = millis();
        }
    }

    bool panelAlreadyOpen = selectedHex[0] && lastPanel.valid &&
                            strcmp(lastPanel.hex, selectedHex) == 0;

    if (panelAlreadyOpen) {
        AircraftTable::lock();
        Aircraft* table = AircraftTable::raw();
        for (uint8_t i = 0; i < AircraftTable::capacity(); i++) {
            if (table[i].valid && strcmp(table[i].hex, selectedHex) == 0) {
                lastKnownAircraft = table[i];
                break;
            }
        }
        AircraftTable::unlock();

        // Panel bleibt IMMER offen, sobald es einmal angetippt wurde -
        // unabhaengig davon, ob das Flugzeug noch in der AircraftTable
        // steht oder innerhalb der eingestellten Reichweite liegt (siehe
        // Kommentar bei lastKnownAircraft oben). Ohne frische Daten oben
        // (Flugzeug nicht mehr gefunden) bleiben einfach die zuletzt
        // bekannten Werte in lastKnownAircraft stehen. Schliessen
        // funktioniert ab jetzt ausschliesslich ueber den manuellen
        // Schliessen-Tap (siehe handleTap()).
        //
        // Kein drawScanlines() hier: das Detail-Panel ersetzt den
        // Radarkreis komplett durch eine eigene Text-Ansicht - das
        // Scanlinien-Overlay ist explizit auf die Radarkreis-Flaeche
        // begrenzt (siehe drawScanlines()) und haette hier nichts
        // Sinnvolles zum Ueberlagern.
        tft.startWrite();
        drawDetailPanel(tft, lastKnownAircraft, top);
        tft.endWrite();
        return;
    }

    tft.startWrite();

    tft.fillRect(0, top, Config::SCREEN_WIDTH, Config::SCREEN_HEIGHT - top, TFT_BLACK);

    // Sofort hier neu zeichnen statt nur auf den naechsten tick()
    // (80ms-Takt, siehe dort) zu warten - bei den einzelnen Hintergrund-
    // Sternen-PIXELN faellt eine kurze Luecke nach diesem Vollclear nicht
    // auf, bei diesem deutlich groesseren Symbol schon (sichtbares
    // Flackern bei jedem Datenupdate, von Alex gemeldet). tick() zieht es
    // danach weiterhin im 80ms-Takt mit, hier nur die Luecke unmittelbar
    // NACH einem render()-Vollclear geschlossen.
    drawForecastCorner(tft, top);
    drawLiveTrafficCornerButton(tft);
    drawEventCorner(tft, top);
    drawNearestAirportCorner(tft, top);
    drawNearestAircraftCorner(tft, top);

    if (SettingsStore::worldMapBackgroundEnabled()) drawWorldMap(tft, L);
    drawStaticBackground(tft, L, rangeKm, followMeRotDeg);

    float drawnSweepAngleDeg = sweepAngleDeg - followMeRotDeg;
    // PerfTuner::sweepSimplified() (Stufe >= 2) erzwingt die einfache
    // Sweep-Linie statt des Kometenschweifs (8 statt 1 Liniensegment pro
    // Tick), unabhaengig von SettingsStore::classicRadarEnabled() selbst.
    if (SettingsStore::classicRadarEnabled() && !PerfTuner::sweepSimplified()) {
        drawSweepTail(tft, L, drawnSweepAngleDeg, sweepLineColor(tft));
    } else {
        drawSweepLine(tft, L, drawnSweepAngleDeg, sweepLineColor(tft));
    }
    prevSweepAngleDeg = sweepAngleDeg;

    tft.fillCircle(L.cx, L.cy, 3, TFT_WHITE);

    static Aircraft snapshot[Config::MAX_TRACKED_AIRCRAFT];
    uint8_t count = 0;

    AircraftTable::lock();
    Aircraft* table = AircraftTable::raw();
    for (uint8_t i = 0; i < AircraftTable::capacity(); i++) {
        if (table[i].valid) snapshot[count++] = table[i];
    }
    AircraftTable::unlock();

    uint8_t visibleCount = 0; // nach allen Filtern (Reichweite, Bodenfahrzeuge, Airline-Filter)

    for (uint8_t i = 0; i < MAX_HIT_POINTS; i++) hitPoints[i].valid = false;
    for (uint8_t i = 0; i < MAX_HIT_POINTS; i++) phosphorEntries[i].seenThisRender = false;

    // Frisch ermitteln bei jedem render()-Durchlauf (Ereignis-Ecke unten
    // rechts, siehe drawEventCorner()) - genau wie hitPoints[] oben, damit
    // ein Ereignis, das nicht mehr zutrifft, auch wieder verschwindet.
    eventCorner = EventCornerState{};

    for (uint8_t i = 0; i < count && i < MAX_HIT_POINTS; i++) {
        Aircraft& a = snapshot[i];
        // Reichweite + die drei Anzeigefilter (Bodenfahrzeuge/Nur-Heli/Nur-
        // Niedrigflieger) - siehe isAircraftVisibleOnRadar() oben, jetzt
        // dieselbe Pruefung wie im Naeherungsalarm (updateProximityAlert()).
        if (!isAircraftVisibleOnRadar(a, rangeKm)) continue;

        if (AirlineFilter::isHidden(a.callsign)) {
            // Fuer die Ereignis-Ecke festhalten, BEVOR das Flugzeug hier
            // uebersprungen wird (es wird ja bewusst NICHT auf dem Radar
            // gezeichnet, siehe Airline-Filter-Feature) - gleiche
            // Praefix-Extraktion wie AirlineFilter::isHidden() intern
            // nutzt (extractPrefix() in airline_filter.cpp), hier lokal
            // dupliziert statt die interne Funktion zu exportieren (siehe
            // CLAUDE.md "jeder Screen unabhaengig lauffaehig").
            eventCorner.airlineFilterActive = true;
            int pfxLen = 0;
            for (; pfxLen < 3 && a.callsign[pfxLen] && isalpha((unsigned char)a.callsign[pfxLen]); pfxLen++) {
                eventCorner.airlinePrefix[pfxLen] = (char)toupper((unsigned char)a.callsign[pfxLen]);
            }
            eventCorner.airlinePrefix[pfxLen] = 0;
            continue;
        }

        visibleCount++;

        RadarMath::PolarCoord polar{a.distanceKm, a.bearingDeg};
        RadarMath::ScreenPoint pt = RadarMath::toScreen(polar, L.cx, L.cy, L.radius, rangeKm, followMeRotDeg);

        // ADS-B-Emitter-Kategorie "C*" = Bodenfahrzeug (nur ueberhaupt
        // sichtbar, wenn "Bodenfahrzeuge ausblenden" aus ist, siehe Filter
        // oben) - eigene Farbe/Marker statt der hoehenbasierten Flugzeug-
        // Darstellung, siehe drawGroundVehicleMarker()/colorForGroundVehicle().
        bool isGroundVehicle = a.category[0] == 'C';
        // ADS-B-Emitter-Kategorie "A7" = Rotorcraft (Hubschrauber) - eigenes
        // Symbol statt des Pfeilkopf-Markers, siehe drawHelicopterMarker().
        bool isRotorcraft = a.category[0] == 'A' && a.category[1] == '7';
        // ADS-B-Emitter-Kategorie "A5" = "Heavy" - bekommt dieselbe Typ-
        // Silhouette wie sonst auch, nur groesser/fetter (siehe
        // drawTypedMarker()/heavy-Parameter), unabhaengig vom oranger-Ring-
        // Status (isNotable unten), der jetzt ausschliesslich fuer Militaer-/
        // Regierungs-Rufzeichen reserviert ist.
        bool isHeavy = isHeavyCategory(a.category);
        // Nur relevant fuer den generischen Marker-Fall unten (siehe
        // drawTypedMarker()) - Bodenfahrzeug/Rotorcraft behalten wie
        // gehabt Vorrang vor der Typcode-Silhouette.
        TypeSilhouette typeSilhouette = classifyTypeSilhouette(a.typeCode);

        // Der CRT-Phosphor-Effekt betrifft jetzt ALLE Marker-Kategorien
        // gleichermassen (Alex' ausdruecklicher Wunsch - vorher waren nur
        // niedrig fliegende, gruene Flugzeuge betroffen, siehe Kommentar bei
        // crtPhosphorColor() oben). "ownColor" ist die normale,
        // kategorie-eigene Farbe (Gruen/Gelb/Rot nach Hoehe, Blau fuer
        // Bodenfahrzeuge) - genau DIESE Farbe faedet crtPhosphorColor() aus,
        // statt wie vorher immer die Theme-Grundfarbe. Der Phosphor-Zustand
        // wird unabhaengig vom aktiven Farbschema kontinuierlich mitgetrackt
        // (siehe PhosphorEntry oben), nur die tatsaechliche Farbe wird
        // ausschliesslich im CRT-Modus ueberschrieben.
        bool crtFadeEligible = true;
        uint16_t ownColor = isGroundVehicle ? colorForGroundVehicle(tft) : colorForAltitude(tft, a.altBaroFt);
        uint16_t color;
        PhosphorEntry* ph = findOrCreatePhosphor(a.hex);
        if (ph) ph->seenThisRender = true;
        // Center-Totzone (siehe CRT_PHOSPHOR_CENTER_DEADZONE_R) auch hier
        // beim initialen Zeichnen anwenden - sonst waere ein neu
        // ausgewaehlter/neu aufgetauchter, fast genau ueberfliegender
        // Marker schon im allerersten render()-Durchlauf unsichtbar
        // (everSwept noch false), statt erst nach mehreren Sweep-
        // Umdrehungen in tick() nachtraeglich "gerettet" zu werden.
        if (ph) {
            int32_t ddxC = pt.x - L.cx;
            int32_t ddyC = pt.y - L.cy;
            if (ddxC * ddxC + ddyC * ddyC <= (int32_t)CRT_PHOSPHOR_CENTER_DEADZONE_R * CRT_PHOSPHOR_CENTER_DEADZONE_R) {
                ph->everSwept = true;
                ph->lastSweptMs = millis();
            }
        }
        color = crtModeActive() ? crtPhosphorColor(ownColor, ph, millis()) : ownColor;

        // "Klassik-Radar", Teil 3+4: Sonar-Ping UND Signal-Rauschen bei
        // neuem Kontakt - Tracking (isNewContactAndTouch()) laeuft bewusst
        // IMMER, die sichtbaren Effekte nur bei eingeschaltetem
        // Klassik-Radar (siehe Kommentar bei isNewContactAndTouch() oben).
        // Beide Effekte werden vom selben Ereignis ausgeloest und laufen
        // unabhaengig voneinander gleichzeitig.
        bool isNewContact = isNewContactAndTouch(a.hex, millis());
        if (isNewContact && SettingsStore::classicRadarEnabled()) {
            triggerSonarPing(pt.x, pt.y, ownColor);
            triggerStaticNoise(pt.x, pt.y);
        }

        bool isSelected = selectedHex[0] && strcmp(a.hex, selectedHex) == 0;
        bool isEmergency = SettingsStore::emergencyAlertEnabled() && isEmergencySquawk(a.squawk);
        // Squawk- UND Typ-Wachliste (siehe squawk_watchlist.h/
        // type_watchlist.h) zaehlen als derselbe "isWatched"-Zustand wie
        // die Rufzeichen-Beobachtungsliste - alle drei bedeuten inhaltlich
        // dasselbe ("ein Flugzeug, das mich interessiert, ist da"), daher
        // ein gemeinsames Flag statt eines eigenen Alarm-Modus pro Liste
        // (siehe WatchlistAlert::isHit()).
        bool isWatched = WatchlistAlert::isHit(a);
        // Niedrigste Prioritaet der drei Ring-Markierungen (siehe unten) -
        // rein informativ, kein Alarm wie Notfall/Beobachtungsliste. Deckt
        // jetzt zwei unabhaengige Kriterien ab: Militaer-/Regierungs-
        // Rufzeichen-Praefixe (isNotableCallsign(), aktuell immer false,
        // siehe dortiger Kommentar) UND die neue, per Schalter aktivierbare
        // Squawk-basierte Militaer-/Behoerdenflug-Erkennung
        // (isMilitaryGovSquawk(), SettingsStore::
        // militarySquawkDetectionEnabled()).
        bool isNotable = isNotableCallsign(a.callsign) ||
                          (SettingsStore::militarySquawkDetectionEnabled() && isMilitaryGovSquawk(a.squawk));

        // Fuer die Ereignis-Ecke unten rechts (siehe drawEventCorner()) -
        // getrennt von "isWatched"/"isNotable" oben erfasst, weil die Ecke
        // Squawk-Wachposten und Rufzeichen-Watchlist als ZWEI eigene
        // Ereignistypen unterscheiden soll (Alex' Wunsch), waehrend der
        // bestehende Ring auf dem Radar sie bewusst zu einem gemeinsamen
        // "isWatched"-Zustand zusammenfasst.
        if (SquawkWatchlist::isWatched(a.squawk)) {
            eventCorner.squawkWatchActive = true;
        }
        if (AircraftWatchlist::isWatched(a.callsign)) {
            eventCorner.callsignWatchActive = true;
            strncpy(eventCorner.watchlistCallsign, a.callsign, sizeof(eventCorner.watchlistCallsign) - 1);
        }

        // Rotierte Fassung des Flugzeug-eigenen Kurses fuer die Marker-Form
        // selbst (Nase/Chevron zeigen sonst in eine falsche Richtung relativ
        // zum jetzt evtl. gedrehten Kompass-Hintergrund) - a.headingDeg
        // bleibt an allen anderen Stellen (Detail-Panel-Textanzeige) unangetastet.
        float markerHeadingDeg = a.headingDeg - followMeRotDeg;

        if (isSelected) {
            tft.drawCircle(pt.x, pt.y, 9, TFT_WHITE);
            lastKnownAircraft = a;
            drawBearingIndicator(tft, L, a.bearingDeg, followMeRotDeg);
        }
        if (isGroundVehicle) {
            drawGroundVehicleMarker(tft, pt.x, pt.y, color);
        } else if (isRotorcraft) {
            drawHelicopterMarker(tft, pt.x, pt.y, color);
        } else {
            drawTypedMarker(tft, pt.x, pt.y, markerHeadingDeg, color, typeSilhouette, isHeavy);
        }
        drawVertTrendArrow(tft, pt.x, pt.y, computeVertTrend(a.vertRateFtMin), color);

        if (isEmergency) {
            tft.drawCircle(pt.x, pt.y, 12, TFT_RED);
        } else if (isWatched) {
            tft.drawCircle(pt.x, pt.y, 12, TFT_CYAN);
        } else if (isNotable) {
            tft.drawCircle(pt.x, pt.y, 12, TFT_ORANGE);
        }

        // Circle-Crossing-Puls (siehe Aircraft::ringCrossedAtMs) - bewusst
        // ein groesserer, separater Ring-Radius (15 statt 12) statt der
        // Notfall-/Beobachtungs-/Auffaellig-Ringe oben, damit beide
        // Ringe gleichzeitig sichtbar bleiben koennen, statt sich
        // gegenseitig zu ueberzeichnen.
        bool ringPulseActive = a.ringCrossedAtMs != 0 &&
                                (millis() - a.ringCrossedAtMs) < Config::RING_CROSS_PULSE_MS;
        if (ringPulseActive) {
            tft.drawCircle(pt.x, pt.y, 15, TFT_WHITE);
        }

        // Bodenfahrzeuge/Hubschrauber haben keinen Richtungs-Chevron
        // (siehe drawGroundVehicleMarker()/drawHelicopterMarker() - kein
        // aussagekraeftiger Kurs), die neue Ausweichlogik ist fuer sie
        // gegenstandslos und bleibt bei der bewaehrten festen
        // "oben"-Position.
        const char* label = a.callsign[0] ? a.callsign : a.hex;
        LabelAnchor labelAnchor = (isGroundVehicle || isRotorcraft)
            ? LabelAnchor{pt.x, (int16_t)(pt.y - 8), BC_DATUM}
            : computeLabelAnchor(tft, pt.x, pt.y, markerHeadingDeg, label);
        tft.setTextColor(color);
        tft.setTextDatum(labelAnchor.datum);
        tft.drawString(label, labelAnchor.x, labelAnchor.y);
        tft.setTextDatum(TL_DATUM);

        hitPoints[i].x = pt.x;
        hitPoints[i].y = pt.y;
        hitPoints[i].valid = true;
        hitPoints[i].color = color;
        hitPoints[i].headingDeg = markerHeadingDeg;
        hitPoints[i].distanceKm = a.distanceKm;
        hitPoints[i].isEmergency = isEmergency;
        hitPoints[i].isWatched = isWatched;
        hitPoints[i].isNotable = isNotable;
        hitPoints[i].isGroundVehicle = isGroundVehicle;
        hitPoints[i].isRotorcraft = isRotorcraft;
        hitPoints[i].isHeavy = isHeavy;
        hitPoints[i].typeSilhouette = typeSilhouette;
        hitPoints[i].vertTrend = computeVertTrend(a.vertRateFtMin);
        hitPoints[i].bearingDeg = a.bearingDeg;
        hitPoints[i].crtFadeEligible = crtFadeEligible;
        hitPoints[i].baseColor = ownColor;
        hitPoints[i].lastSeenMs = a.lastSeenMs;
        hitPoints[i].ringCrossedAtMs = a.ringCrossedAtMs;
        hitPoints[i].pulseDrawn = ringPulseActive;
        // Frisch aus AircraftTable uebernommen - noch kein Stale-Label
        // gezeichnet, siehe Kommentar bei HitPoint::staleLabelCache.
        hitPoints[i].staleLabelCache[0] = 0;
        strncpy(hitPoints[i].hex, a.hex, sizeof(hitPoints[i].hex) - 1);
        strncpy(hitPoints[i].callsign, a.callsign, sizeof(hitPoints[i].callsign) - 1);
    }

    // PhosphorEntry-Eintraege freigeben, die in diesem Durchlauf nicht
    // gebraucht wurden (Flugzeug ausser Reichweite geraten oder ganz
    // verschwunden) - sonst wuerde die feste Kapazitaet (gleiche Groesse wie
    // hitPoints[]) irgendwann von "toten" Eintraegen belegt bleiben.
    for (uint8_t i = 0; i < MAX_HIT_POINTS; i++) {
        if (phosphorEntries[i].used && !phosphorEntries[i].seenThisRender) {
            phosphorEntries[i].used = false;
        }
    }

    if (visibleCount > 0) lastAircraftSeenMs = millis();

    // selectedHex[0] statt eines "wurde dieses Flugzeug in diesem
    // Durchlauf gefunden"-Flags: das Panel bleibt offen, auch wenn das
    // ausgewaehlte Flugzeug in DIESEM Durchlauf nicht (mehr) in der
    // AircraftTable steht - siehe lastKnownAircraft oben, das in diesem
    // Fall einfach die zuletzt bekannten Werte behaelt. Dieser Zweig
    // laeuft ohnehin nur beim ALLERERSTEN Zeichnen eines frisch
    // ausgewaehlten Flugzeugs (jeder weitere Durchlauf nimmt den
    // panelAlreadyOpen-Fast-Path weiter oben) - deckt aber zusaetzlich den
    // theoretischen Sonderfall ab, dass das Flugzeug schon im allerersten
    // Durchlauf nicht mehr gefunden wird (z.B. verschwindet es exakt
    // zwischen Antippen und diesem Rendern).
    if (selectedHex[0]) {
        tft.endWrite();
        drawDetailPanel(tft, lastKnownAircraft, top);
        // FIX (Alex' Meldung: Scanlinien durchloechern "Modell:
        // unbekannt"/"Typ: unbekannt" im Detail-Panel): hier fehlte ein
        // return - die Ausfuehrung lief bisher ungebremst weiter bis zu
        // drawScanlines(tft, L) weiter unten, die dann direkt ueber das
        // gerade gezeichnete Panel hinwegzeichnete (Panel-Flaeche und
        // Scanlinien-Bounding-Box ueberlappen vollstaendig). Kein erneutes
        // tft.startWrite() mehr noetig, da direkt zurueckgekehrt wird -
        // gleiches Prinzip wie im bereits korrekten panelAlreadyOpen-
        // Fast-Path weiter oben (tft.endWrite() + return direkt nach
        // drawDetailPanel()).
        return;
    } else {
        lastPanel.valid = false;
        int16_t infoTop = L.infoTop;
        tft.drawFastHLine(0, infoTop, Config::SCREEN_WIDTH, TFT_DARKGREY);
        // Der eigentliche Text/Scroll-Fortschritt der Info-Zeile (Tap-
        // Hinweis bzw. "Leerer Himmel"-Timer) wird weiterhin laufend in
        // tick() aktualisiert (siehe dort) - HIER aber trotzdem sofort mit
        // dem aktuellen Stand neu gezeichnet (statt bis zum naechsten
        // tick() zu warten). Der obige fillRect() ganz oben in render()
        // hat die Zeile naemlich gerade erst geloescht, und render() laeuft
        // nur bei jedem Fetch-Zyklus (ca. alle 8s, zeitgleich mit dem
        // Heartbeat-Blinken) - ohne dieses sofortige Nachzeichnen blieb die
        // Zeile bis zu 80ms lang leer, sichtbar als kurzes Blinken im
        // Heartbeat-Takt.
        constexpr int16_t INFO_TEXT_X = 8;
        constexpr int16_t INFO_TEXT_GAP = 6;
        int16_t infoTextY = infoTop + 20;
        int16_t infoTextW = L.rangeBtn.x - INFO_TEXT_X - INFO_TEXT_GAP;
        drawInfoMarquee(tft, INFO_TEXT_X, infoTextY, infoTextW);

        // Respektiert jetzt die Einheiten-Einstellung (Menue > Einheiten) -
        // vorher immer "XXkm", auch bei Imperial (dort jetzt "XXnm").
        char rangeLabel[8];
        bool rangeMetric = LocationManager::useMetricUnits();
        if (rangeMetric) {
            snprintf(rangeLabel, sizeof(rangeLabel), "%.0fkm", rangeKm);
        } else {
            snprintf(rangeLabel, sizeof(rangeLabel), "%.0fnm", Units::kmToNm(rangeKm));
        }
        drawButton(tft, L.rangeBtn, rangeLabel);

        drawLegend(tft, infoTop + 44);
    }

    drawScanlines(tft, L);

    tft.endWrite();
}

void tick(TFT_eSPI& tft, int16_t top, uint32_t deltaMs) {
    if (selectedHex[0]) {
        tft.startWrite();
        updateDetailPanelStars(tft);
        // Laesst zu breite Detail-Panel-Zeilen (z.B. "Modell: ..." oder
        // "Distanz: ...") weiterscrollen, statt wie zuvor mit "..." starr
        // abgeschnitten zu bleiben - render() liefert neue Werte nur alle
        // ~300ms, das reicht fuer eine fluessige Laufschrift nicht aus,
        // deshalb hier zusaetzlich im 80ms-Tick weiterschieben.
        tickDetailPanelMarquees(tft);
        tft.endWrite();
        return;
    }

    Layout L = computeLayout(top);
    float rangeKm = followMeEffectiveRangeKm(SettingsStore::rangeIndex());
    float followMeRotDeg = followMeRotationOffsetDeg();

    tft.startWrite();

    // Twinkeln ausserhalb des Radarkreises - laeuft im selben 80ms-Takt wie
    // die Sweep-Linie, damit es fluessig wirkt. render() (bei jedem Aircraft-
    // Update, alle ~300ms) loescht den kompletten Inhaltsbereich per fillRect
    // und zeichnet ihn neu, OHNE die Sterne erneut zu setzen - das ist
    // bewusst so (wie beim Detail-Panel-Sternenfeld auch): die naechste
    // tick()-Runde (spaetestens 80ms spaeter) laesst sie einfach wieder
    // aufblitzen, das ist zu kurz, um als Ruckeln wahrgenommen zu werden.
    updateBgStars(tft, L, top);
    drawForecastCorner(tft, top);
    drawLiveTrafficCornerButton(tft);
    drawEventCorner(tft, top);
    drawNearestAirportCorner(tft, top);
    drawNearestAircraftCorner(tft, top);

    if (prevSweepAngleDeg >= 0.0f) {
        float drawnPrevSweepAngleDeg = prevSweepAngleDeg - followMeRotDeg;
        if (SettingsStore::classicRadarEnabled() && !PerfTuner::sweepSimplified()) {
            eraseSweepTail(tft, L, drawnPrevSweepAngleDeg);
        } else {
            drawSweepLine(tft, L, drawnPrevSweepAngleDeg, TFT_BLACK);
        }
        // Alten Radar-Puls-Ring (falls im letzten Tick gezeichnet) ebenfalls
        // erst schwarz uebermalen, BEVOR der statische Hintergrund
        // wiederhergestellt wird - gleiches Prinzip wie bei der Sweep-Linie.
        // Gleiches Clipping wie beim Zeichnen des Rings unten - sonst
        // erzeugt gerade dieser Loeschschritt die vom Nutzer gemeldeten
        // schwarzen Unterbrechungen in den Button-Rahmen (ein
        // ungeclipptes tft.drawCircle() haette hier munter in die
        // Kopf-/Fusszeile hinein schwarze Pixel gemalt).
        if (prevPulseRadius >= 0) {
            for (int16_t angleDeg = 0; angleDeg < 360; angleDeg++) {
                double rad = angleDeg * DEG_TO_RAD;
                int16_t px = L.cx + (int16_t)(prevPulseRadius * sin(rad));
                int16_t py = L.cy - (int16_t)(prevPulseRadius * cos(rad));
                if (py < top || py >= L.infoTop) continue;
                tft.drawPixel(px, py, TFT_BLACK);
            }
        }
        // Alte Sonar-Ping-Ringe (Klassik-Radar Teil 3) ebenfalls loeschen,
        // gleiches Prinzip/gleiche Reihenfolge wie beim Radar-Puls oben.
        // Doppeltes Clipping (Radar-Kreis UND top/L.infoTop) - ein Ping in
        // Randnaehe des Kreises koennte sonst trotz des kleinen Radius in
        // Kopf-/Fusszeile hineinmalen, genau der Fehler, der beim Radar-Puls
        // (siehe ACHTER FIX oben) und bei drawScanlines() bereits einmal
        // real aufgetreten ist.
        for (uint8_t i = 0; i < MAX_SONAR_PINGS; i++) {
            if (sonarPings[i].prevRadius < 0) continue;
            for (int16_t angleDeg = 0; angleDeg < 360; angleDeg++) {
                double rad = angleDeg * DEG_TO_RAD;
                int16_t px = sonarPings[i].cx + (int16_t)(sonarPings[i].prevRadius * sin(rad));
                int16_t py = sonarPings[i].cy - (int16_t)(sonarPings[i].prevRadius * cos(rad));
                int16_t dx = px - L.cx;
                int16_t dy = py - L.cy;
                if ((int32_t)dx * dx + (int32_t)dy * dy > (int32_t)L.radius * L.radius) continue;
                if (py < top || py >= L.infoTop) continue;
                tft.drawPixel(px, py, TFT_BLACK);
            }
        }
        // Altes Signal-Rauschen (Klassik-Radar Teil 4) ebenfalls loeschen -
        // hier reicht ein einfaches Nachzeichnen der zuletzt TATSAECHLICH
        // gezeichneten Punkte (prevPointCount/prevPointsX/Y, siehe unten),
        // die beim Zeichnen bereits geclippt wurden - kein erneuter
        // Clip-Check noetig.
        for (uint8_t i = 0; i < MAX_STATIC_NOISE; i++) {
            for (uint8_t p = 0; p < staticNoises[i].prevPointCount; p++) {
                tft.drawPixel(staticNoises[i].prevPointsX[p], staticNoises[i].prevPointsY[p], TFT_BLACK);
            }
        }
        // Alte Regentropfen-Linien ebenfalls loeschen - laeuft UNABHAENGIG
        // vom aktuellen Wetterstatus (haengt nur von hasPrev ab), damit ein
        // Tropfen, der noch sichtbar war, als der Regen gerade aufgehoert
        // hat, sauber verschwindet statt stehen zu bleiben.
        for (uint8_t i = 0; i < MAX_RAINDROPS; i++) {
            if (!rainDrops[i].hasPrev) continue;
            tft.drawLine(rainDrops[i].prevX1, rainDrops[i].prevY1,
                         rainDrops[i].prevX2, rainDrops[i].prevY2, TFT_BLACK);
        }
        drawStaticBackground(tft, L, rangeKm, followMeRotDeg);
        tft.fillCircle(L.cx, L.cy, 3, TFT_WHITE);
    }

    float oldSweepAngle = sweepAngleDeg;
    sweepAngleDeg += SWEEP_DEGREES_PER_SEC * (deltaMs / 1000.0f);
    if (sweepAngleDeg >= 360.0f) sweepAngleDeg -= 360.0f;

    float drawnSweepAngleDeg = sweepAngleDeg - followMeRotDeg;
    // PerfTuner::sweepSimplified() (Stufe >= 2) erzwingt die einfache
    // Sweep-Linie statt des Kometenschweifs (8 statt 1 Liniensegment pro
    // Tick), unabhaengig von SettingsStore::classicRadarEnabled() selbst.
    if (SettingsStore::classicRadarEnabled() && !PerfTuner::sweepSimplified()) {
        drawSweepTail(tft, L, drawnSweepAngleDeg, sweepLineColor(tft));
    } else {
        drawSweepLine(tft, L, drawnSweepAngleDeg, sweepLineColor(tft));
    }
    prevSweepAngleDeg = sweepAngleDeg;

    // Radar-Puls (SettingsStore::radarPulseEnabled(), ausgeloest in
    // render() bei echter Datenaenderung) - Ring waechst linear ueber
    // PULSE_DURATION_MS von 0 auf PULSE_MAX_RADIUS_FACTOR * L.radius, dabei
    // faedet die Helligkeit gleichzeitig von voll auf 0. Die weiter unten
    // folgende Flugzeug-Marker-Schleife zeichnet eventuell vom Ring
    // ueberdeckte Marker automatisch wieder her (laeuft bei jedem Tick neu).
    // ACHTER FIX (Alex' Meldung: der Ring schnitt die untere Kante der
    // Mode-/Menu-Button-Rahmen ab): PULSE_MAX_RADIUS_FACTOR=1.4 laesst den
    // Ring bewusst ueber L.radius hinauswachsen (Teil des Effekts), bisher
    // per tft.drawCircle() - eine Bibliotheksfunktion, die NUR an den
    // physischen Displaygrenzen clippt, nicht an unserer eigenen
    // Kopf-/Fusszeilen-Grenze (top/L.infoTop). Bei radius=96 erreicht der
    // Ring am Maximalpunkt bis zu top-22px, deutlich in die Kopfzeile
    // hinein. Jetzt durch eine winkelbasierte, selbst geclippte Zeichnung
    // ersetzt (gleiches Prinzip wie drawScanlines() oben) - jeder Punkt
    // wird nur gezeichnet, wenn er innerhalb
    // [top, L.infoTop) liegt.
    uint32_t nowMs = millis();
    if (pulseActive) {
        uint32_t elapsed = nowMs - pulseStartMs;
        if (elapsed >= PULSE_DURATION_MS) {
            pulseActive = false;
            prevPulseRadius = -1;
        } else {
            float fraction = (float)elapsed / (float)PULSE_DURATION_MS;
            int16_t pulseRadius = (int16_t)(fraction * L.radius * PULSE_MAX_RADIUS_FACTOR);
            float brightnessFraction = 1.0f - fraction;
            uint16_t pulseColor = scaleColorBrightness(sweepLineColor(tft), brightnessFraction);
            for (int16_t angleDeg = 0; angleDeg < 360; angleDeg++) {
                double rad = angleDeg * DEG_TO_RAD;
                int16_t px = L.cx + (int16_t)(pulseRadius * sin(rad));
                int16_t py = L.cy - (int16_t)(pulseRadius * cos(rad));
                if (py < top || py >= L.infoTop) continue;
                tft.drawPixel(px, py, pulseColor);
            }
            prevPulseRadius = pulseRadius;
        }
    }

    // Sonar-Ping (Klassik-Radar Teil 3, ausgeloest in render() bei neuem
    // Kontakt ueber isNewContactAndTouch()/triggerSonarPing()) - LOKALER
    // Ring an der Flugzeugposition statt vom Zentrum aus (Unterschied zum
    // Radar-Puls oben), waechst linear ueber SONAR_PING_DURATION_MS von 0
    // auf SONAR_PING_MAX_RADIUS, faedet dabei gleichzeitig aus. Jeder Punkt
    // wird zusaetzlich auf den Radar-Kreis geclippt (siehe Kommentar beim
    // Loesch-Block oben) - ein Flugzeug knapp am Kreisrand darf den Ring
    // nicht darueber hinausmalen lassen. Die weiter unten folgende
    // Flugzeug-Marker-Schleife zeichnet eventuell vom Ring ueberdeckte
    // Marker automatisch wieder her, exakt wie beim Radar-Puls.
    for (uint8_t i = 0; i < MAX_SONAR_PINGS; i++) {
        if (!sonarPings[i].active) continue;
        uint32_t elapsed = nowMs - sonarPings[i].startMs;
        if (elapsed >= SONAR_PING_DURATION_MS) {
            sonarPings[i].active = false;
            sonarPings[i].prevRadius = -1;
            continue;
        }
        float fraction = (float)elapsed / (float)SONAR_PING_DURATION_MS;
        int16_t ringRadius = (int16_t)(fraction * SONAR_PING_MAX_RADIUS);
        float brightnessFraction = 1.0f - fraction;
        uint16_t ringColor = scaleColorBrightness(sonarPings[i].color, brightnessFraction);
        for (int16_t angleDeg = 0; angleDeg < 360; angleDeg++) {
            double rad = angleDeg * DEG_TO_RAD;
            int16_t px = sonarPings[i].cx + (int16_t)(ringRadius * sin(rad));
            int16_t py = sonarPings[i].cy - (int16_t)(ringRadius * cos(rad));
            int16_t dx = px - L.cx;
            int16_t dy = py - L.cy;
            if ((int32_t)dx * dx + (int32_t)dy * dy > (int32_t)L.radius * L.radius) continue;
            if (py < top || py >= L.infoTop) continue;
            tft.drawPixel(px, py, ringColor);
        }
        sonarPings[i].prevRadius = ringRadius;
    }

    // Signal-Rauschen (Klassik-Radar Teil 4, ausgeloest zusammen mit dem
    // Sonar-Ping oben) - ein paar zufaellige Einzelpixel dicht um die
    // Flugzeugposition (STATIC_NOISE_SPREAD, deutlich kleiner als der
    // Sonar-Ping-Radius), JEDEN Tick neu ausgewuerfelt fuer einen echten
    // Flacker-Effekt, verschwindet nach STATIC_NOISE_DURATION_MS komplett.
    // Gleiches doppeltes Clipping (Radar-Kreis + top/L.infoTop) wie beim
    // Sonar-Ping - ein Flugzeug direkt am Kreisrand darf keine Pixel
    // ausserhalb malen.
    for (uint8_t i = 0; i < MAX_STATIC_NOISE; i++) {
        if (!staticNoises[i].active) continue;
        uint32_t elapsed = nowMs - staticNoises[i].startMs;
        if (elapsed >= STATIC_NOISE_DURATION_MS) {
            staticNoises[i].active = false;
            staticNoises[i].prevPointCount = 0;
            continue;
        }
        uint8_t count = 0;
        for (uint8_t p = 0; p < STATIC_NOISE_POINT_COUNT; p++) {
            int16_t ox = (int16_t)random(-STATIC_NOISE_SPREAD, STATIC_NOISE_SPREAD + 1);
            int16_t oy = (int16_t)random(-STATIC_NOISE_SPREAD, STATIC_NOISE_SPREAD + 1);
            int16_t px = (int16_t)(staticNoises[i].cx + ox);
            int16_t py = (int16_t)(staticNoises[i].cy + oy);
            int16_t dx = px - L.cx;
            int16_t dy = py - L.cy;
            if ((int32_t)dx * dx + (int32_t)dy * dy > (int32_t)L.radius * L.radius) continue;
            if (py < top || py >= L.infoTop) continue;
            tft.drawPixel(px, py, staticNoises[i].color);
            staticNoises[i].prevPointsX[count] = px;
            staticNoises[i].prevPointsY[count] = py;
            count++;
        }
        staticNoises[i].prevPointCount = count;
    }

    // Animierter Regen-Effekt (SettingsStore::rainEffectEnabled(), Menue >
    // System > Radar-Darstellung, AN per Default) - nur aktiv, wenn der
    // Schalter an ist UND Weather::current() Regen/Gewitter zeigt UND eine
    // Windrichtung bekannt ist (sonst bleibt rainDrops[] einfach untaetig/
    // inaktiv - der Erase-Block oben raeumt dann noch sichtbare Tropfen von
    // einem vorherigen "es regnet"-Zustand sauber weg, auch wenn der
    // Schalter waehrenddessen ausgeschaltet wird). Jeder Tropfen wird
    // einzeln auf den Radar-Kreis geclippt (Distanz-Check beider Linien-
    // Endpunkte zum Zentrum, gleiches Prinzip wie Sonar-Ping/Signal-
    // Rauschen oben) - ein Tropfen nahe am Kreisrand darf keine Pixel
    // ausserhalb malen.
    {
        Weather::Condition cond = Weather::current();
        float windDir = Weather::currentWindDirectionDeg();
        // PerfTuner::weatherEffectsSuppressed() (Stufe >= 1, guenstigste
        // Massnahme zuerst) unterdrueckt den Effekt zusaetzlich zur eigenen
        // SettingsStore::rainEffectEnabled()-Einstellung, OHNE diese
        // Einstellung selbst zu veraendern - normalisiert sich also von
        // selbst wieder, sobald PerfTuner zurueckstuft.
        bool rainy = SettingsStore::rainEffectEnabled() && !PerfTuner::weatherEffectsSuppressed() &&
                     (cond == Weather::Condition::Rain || cond == Weather::Condition::Thunderstorm) && windDir >= 0.0f;
        RainParams params = rainParamsForIntensity(Weather::currentRainIntensity());
        float step = params.speedPxPerSec * (deltaMs / 1000.0f);
        uint16_t dropColor = scaleColorBrightness(TFT_SKYBLUE, 0.45f);

        for (uint8_t i = 0; i < MAX_RAINDROPS; i++) {
            RainDrop& d = rainDrops[i];
            // Nur die ersten "params.count" Slots sind bei der aktuellen
            // Intensitaetsstufe aktiv - der Rest des (auf die groesste Stufe
            // dimensionierten) Arrays bleibt schlicht untaetig.
            if (!rainy || i >= params.count) {
                d.active = false;
                d.hasPrev = false;
                continue;
            }
            if (!d.active) {
                spawnRainDrop(d, L, windDir);
            }

            d.x += d.vx * step;
            d.y += d.vy * step;

            float dx = d.x - L.cx;
            float dy = d.y - L.cy;
            if (dx * dx + dy * dy > (float)L.radius * (float)L.radius) {
                // Kreis verlassen - sofort an neuer Randposition neu starten,
                // damit staendig eine aehnliche Tropfenzahl sichtbar bleibt.
                spawnRainDrop(d, L, windDir);
            }

            int16_t x1 = (int16_t)d.x;
            int16_t y1 = (int16_t)d.y;
            int16_t x2 = (int16_t)(d.x - d.vx * RAIN_DROP_LENGTH);
            int16_t y2 = (int16_t)(d.y - d.vy * RAIN_DROP_LENGTH);

            auto inBounds = [&](int16_t px, int16_t py) {
                int32_t ddx = px - L.cx;
                int32_t ddy = py - L.cy;
                return ddx * ddx + ddy * ddy <= (int32_t)L.radius * L.radius &&
                       py >= top && py < L.infoTop && px >= 0 && px < Config::SCREEN_WIDTH;
            };
            if (inBounds(x1, y1) && inBounds(x2, y2)) {
                tft.drawLine(x1, y1, x2, y2, dropColor);
                d.prevX1 = x1; d.prevY1 = y1; d.prevX2 = x2; d.prevY2 = y2;
                d.hasPrev = true;
            } else {
                d.hasPrev = false;
            }
        }
    }

    for (uint8_t i = 0; i < MAX_HIT_POINTS; i++) {
        if (!hitPoints[i].valid) continue;
        HitPoint& hp = hitPoints[i];

        // CRT-Phosphor-Effekt: Sweep-Treffer-Erkennung laeuft unabhaengig
        // vom aktiven Farbschema kontinuierlich mit (siehe Kommentar bei
        // crtFadeEligible in render()), die Marker-Farbe wird aber nur im
        // CRT-Modus tatsaechlich ueberschrieben. Jetzt fuer ALLE Kategorien
        // (hp.baseColor haelt die jeweils eigene, ungefaedete Farbe fest -
        // Gruen/Gelb/Rot/Blau), nicht mehr nur fuer niedrig fliegende,
        // gruene Flugzeuge.
        if (hp.crtFadeEligible) {
            if (sweepCrossedBearing(oldSweepAngle, sweepAngleDeg, hp.bearingDeg)) {
                PhosphorEntry* ph = findOrCreatePhosphor(hp.hex);
                if (ph) {
                    ph->everSwept = true;
                    ph->lastSweptMs = nowMs;
                }
            }
            // Center-Totzone (siehe CRT_PHOSPHOR_CENTER_DEADZONE_R oben):
            // dicht an der Mitte den Phosphor-Zustand unabhaengig vom
            // tatsaechlichen Sweep-Treffer "frisch" halten, statt auf eine
            // durch Peilungs-Jitter oft verpasste sweepCrossedBearing()-
            // Erkennung zu warten. Sobald der Marker die Zone wieder
            // verlaesst, faedet er ganz normal weiter (lastSweptMs ist ja
            // gerade erst gesetzt worden, kein abrupter Sprung auf Schwarz).
            int32_t ddxC = hp.x - L.cx;
            int32_t ddyC = hp.y - L.cy;
            if (ddxC * ddxC + ddyC * ddyC <= (int32_t)CRT_PHOSPHOR_CENTER_DEADZONE_R * CRT_PHOSPHOR_CENTER_DEADZONE_R) {
                PhosphorEntry* ph = findOrCreatePhosphor(hp.hex);
                if (ph) {
                    ph->everSwept = true;
                    ph->lastSweptMs = nowMs;
                }
            }
            if (crtModeActive()) {
                PhosphorEntry* ph = findOrCreatePhosphor(hp.hex);
                hp.color = crtPhosphorColor(hp.baseColor, ph, nowMs);
            }
        }

        // Offline-/Stale-Data-Modus (Config::STALE_DATA_OFFLINE_THRESHOLD_MS/
        // STALE_DATA_REMOVAL_MS) - reine Rendering-Entscheidung hier in
        // tick(), OHNE AircraftTable::raw() anzufassen: laeuft (anders als
        // render(), das nur bei einem erfolgreichen Abruf/neuer
        // AircraftTable::version() aufgerufen wird) kontinuierlich weiter,
        // auch waehrend der ADS-B-Abruf selbst fehlschlaegt. Nutzt dafuer
        // denselben "letzten bekannten Wert merken"-Zeitstempel wie die
        // Anflug-Erkennung/der intelligente Naeherungsalarm
        // (Aircraft::lastSeenMs, hier als hp.lastSeenMs gespiegelt, siehe
        // HitPoint-Kommentar oben) - keine neue Datenstruktur noetig.
        uint32_t ageMs = nowMs - hp.lastSeenMs;
        if (ageMs > Config::STALE_DATA_REMOVAL_MS) {
            // Endgueltig entfernen: alles schwarz uebermalen, was hier
            // zuletzt sichtbar war (Marker, Ring, Label inkl. ggf. noch
            // angezeigtem "vor Xs"-Text), dann den Slot deaktivieren -
            // ab dem naechsten Tick wird er oben per "if (!valid) continue"
            // uebersprungen. Kehrt die Verbindung zwischenzeitlich zurueck
            // und meldet der naechste erfolgreiche Abruf dieses Flugzeug
            // erneut, legt render() ganz normal einen frischen Eintrag an.
            if (hp.isGroundVehicle) {
                drawGroundVehicleMarker(tft, hp.x, hp.y, TFT_BLACK);
            } else if (hp.isRotorcraft) {
                drawHelicopterMarker(tft, hp.x, hp.y, TFT_BLACK);
            } else {
                drawTypedMarker(tft, hp.x, hp.y, hp.headingDeg, TFT_BLACK, hp.typeSilhouette, hp.isHeavy);
            }
            drawVertTrendArrow(tft, hp.x, hp.y, hp.vertTrend, TFT_BLACK);
            if (hp.isEmergency || hp.isWatched || hp.isNotable) {
                tft.drawCircle(hp.x, hp.y, 12, TFT_BLACK);
            }
            if (hp.pulseDrawn) {
                tft.drawCircle(hp.x, hp.y, 15, TFT_BLACK);
            }
            const char* eraseLabel = hp.staleLabelCache[0] ? hp.staleLabelCache : (hp.callsign[0] ? hp.callsign : hp.hex);
            LabelAnchor eraseAnchor = (hp.isGroundVehicle || hp.isRotorcraft)
                ? LabelAnchor{hp.x, (int16_t)(hp.y - 8), BC_DATUM}
                : computeLabelAnchor(tft, hp.x, hp.y, hp.headingDeg, eraseLabel);
            tft.setTextColor(TFT_BLACK);
            tft.setTextDatum(eraseAnchor.datum);
            tft.drawString(eraseLabel, eraseAnchor.x, eraseAnchor.y);
            tft.setTextDatum(TL_DATUM);
            hp.valid = false;
            continue;
        }

        // "offline" gilt einheitlich fuer ALLE gerade angezeigten Flugzeuge
        // gemeinsam (nicht pro Flugzeug per ageMs) - sobald der letzte
        // ADS-B-Abruf insgesamt zu lange her ist, ist per Definition KEINE
        // der aktuell angezeigten Positionen mehr live, unabhaengig davon,
        // wie lange das jeweilige Flugzeug schon nicht mehr gemeldet wurde.
        bool stale = AircraftTable::msSinceLastSuccessfulFetch(nowMs) > Config::STALE_DATA_OFFLINE_THRESHOLD_MS;
        uint16_t effectiveColor = stale ? staleMarkerColor(tft) : hp.color;

        // Label-Text: bei Stale-Zustand die "vor Xs"-Sekundenzahl anhaengen
        // (Alex' Wunsch) - Einheit bewusst wie ueberall sonst im Projekt
        // unuebersetzt (ft/min, km/h etc., siehe CLAUDE.md Code-Stil).
        char labelBuf[20];
        const char* baseLabel = hp.callsign[0] ? hp.callsign : hp.hex;
        if (stale) {
            snprintf(labelBuf, sizeof(labelBuf), "%s %lus", baseLabel, (unsigned long)(ageMs / 1000));
        } else {
            strncpy(labelBuf, baseLabel, sizeof(labelBuf) - 1);
            labelBuf[sizeof(labelBuf) - 1] = 0;
        }

        LabelAnchor anchor = (hp.isGroundVehicle || hp.isRotorcraft)
            ? LabelAnchor{hp.x, (int16_t)(hp.y - 8), BC_DATUM}
            : computeLabelAnchor(tft, hp.x, hp.y, hp.headingDeg, labelBuf);

        // Falls sich der Label-Text seit dem letzten Tick geaendert hat
        // (z.B. "42s" -> "43s", je nach Textbreite unterschiedlich lang),
        // zuerst den ALTEN Text an genau derselben Stelle schwarz
        // uebermalen - sonst blieben Ziffern-Reste stehen. Der Anker haengt
        // jetzt (siehe computeLabelAnchor()) auch von der Textbreite ab -
        // fuer den ALTEN Text wird deshalb bewusst ein SEPARATER Anker aus
        // hp.staleLabelCache berechnet statt einfach den neuen "anchor"
        // wiederzuverwenden, sonst wuerde bei einem Laengenwechsel (z.B.
        // Uebergang in den Stale-Zustand, der die " Xs"-Sekundenzahl
        // anhaengt) am FALSCHEN Ort geloescht und Reste blieben stehen.
        if (hp.staleLabelCache[0] && strcmp(hp.staleLabelCache, labelBuf) != 0) {
            LabelAnchor oldAnchor = (hp.isGroundVehicle || hp.isRotorcraft)
                ? LabelAnchor{hp.x, (int16_t)(hp.y - 8), BC_DATUM}
                : computeLabelAnchor(tft, hp.x, hp.y, hp.headingDeg, hp.staleLabelCache);
            tft.setTextColor(TFT_BLACK);
            tft.setTextDatum(oldAnchor.datum);
            tft.drawString(hp.staleLabelCache, oldAnchor.x, oldAnchor.y);
            tft.setTextDatum(TL_DATUM);
        }
        strncpy(hp.staleLabelCache, labelBuf, sizeof(hp.staleLabelCache) - 1);
        hp.staleLabelCache[sizeof(hp.staleLabelCache) - 1] = 0;

        bool inAlertRange = hp.distanceKm <= Config::LED_ALERT_RADIUS_KM;
        if (inAlertRange && !ledBlinkOn) {
            if (hp.isGroundVehicle) {
                drawGroundVehicleMarker(tft, hp.x, hp.y, TFT_BLACK);
            } else if (hp.isRotorcraft) {
                drawHelicopterMarker(tft, hp.x, hp.y, TFT_BLACK);
            } else {
                drawTypedMarker(tft, hp.x, hp.y, hp.headingDeg, TFT_BLACK, hp.typeSilhouette, hp.isHeavy);
            }
            drawVertTrendArrow(tft, hp.x, hp.y, hp.vertTrend, TFT_BLACK);
            if (hp.isEmergency || hp.isWatched || hp.isNotable) {
                tft.drawCircle(hp.x, hp.y, 12, TFT_BLACK);
            }
            if (hp.pulseDrawn) {
                tft.drawCircle(hp.x, hp.y, 15, TFT_BLACK);
            }
            // Muss exakt dieselbe Position/denselben Text wie beim
            // urspruenglichen Zeichnen treffen (siehe oben), sonst bleibt
            // hier ein farbiger Rest stehen statt sauber geloescht zu
            // werden.
            tft.setTextColor(TFT_BLACK);
            tft.setTextDatum(anchor.datum);
            tft.drawString(labelBuf, anchor.x, anchor.y);
            tft.setTextDatum(TL_DATUM);
            continue;
        }

        if (hp.isGroundVehicle) {
            drawGroundVehicleMarker(tft, hp.x, hp.y, effectiveColor);
        } else if (hp.isRotorcraft) {
            drawHelicopterMarker(tft, hp.x, hp.y, effectiveColor);
        } else {
            drawTypedMarker(tft, hp.x, hp.y, hp.headingDeg, effectiveColor, hp.typeSilhouette, hp.isHeavy);
        }
        drawVertTrendArrow(tft, hp.x, hp.y, hp.vertTrend, effectiveColor);

        if (hp.isEmergency) {
            tft.drawCircle(hp.x, hp.y, 12, TFT_RED);
        } else if (hp.isWatched) {
            tft.drawCircle(hp.x, hp.y, 12, TFT_CYAN);
        } else if (hp.isNotable) {
            tft.drawCircle(hp.x, hp.y, 12, TFT_ORANGE);
        }

        // Circle-Crossing-Puls (siehe Aircraft::ringCrossedAtMs) - rein
        // zeitbasiert ausgewertet (kein erneuter AircraftTable-Zugriff
        // noetig, hp.ringCrossedAtMs kommt aus dem letzten render()).
        // pulseDrawn merkt sich den zuletzt tatsaechlich gezeichneten
        // Zustand, damit der Ring beim Ablaufen der Pulsdauer gezielt
        // wieder schwarz uebermalt wird, statt stehen zu bleiben.
        bool pulseActiveNow = hp.ringCrossedAtMs != 0 &&
                               (nowMs - hp.ringCrossedAtMs) < Config::RING_CROSS_PULSE_MS;
        if (pulseActiveNow) {
            tft.drawCircle(hp.x, hp.y, 15, TFT_WHITE);
            hp.pulseDrawn = true;
        } else if (hp.pulseDrawn) {
            tft.drawCircle(hp.x, hp.y, 15, TFT_BLACK);
            hp.pulseDrawn = false;
        }

        tft.setTextColor(effectiveColor);
        tft.setTextDatum(anchor.datum);
        tft.drawString(labelBuf, anchor.x, anchor.y);
        tft.setTextDatum(TL_DATUM);
    }

    uint8_t visibleCountNow = 0;
    for (uint8_t i = 0; i < MAX_HIT_POINTS; i++) {
        if (hitPoints[i].valid) visibleCountNow++;
    }
    if (visibleCountNow > 0) lastAircraftSeenMs = millis();

    // Filter-Hinweis: erscheint jetzt IMMER (unabhaengig von aircraftCount),
    // sobald mindestens einer der Sichtbarkeitsfilter aktiv ist - macht
    // sichtbar, dass weitere Flugzeuge unsichtbar bleiben KOENNTEN, auch
    // wenn gerade zufaellig welche sichtbar sind (Alex' Meldung: vorher
    // verschwand der Hinweis, sobald trotz aktivem Niedrigflieger-Filter
    // ein passendes Flugzeug da war). Deshalb hier VOR der
    // EmptySky/TapForDetails-Verzweigung berechnet, statt nur im
    // EmptySky-Zweig. hideGroundVehicles() bewusst NICHT in dieser Liste -
    // ist werksseitig standardmaessig AN, wuerde also bei den meisten
    // Nutzern praktisch immer auftauchen und den Hinweis unnoetig
    // "geschwaetzig" machen, obwohl es nur der Normalzustand ist (Alex'
    // Rueckmeldung). Nur die Filter, die man eher vergisst.
    String activeFilters;
    if (SettingsStore::onlyHelicopters()) {
        activeFilters += I18n::t(StringId::RADAR_FILTER_NAME_HELICOPTERS);
    }
    if (SettingsStore::onlyLowAltitude()) {
        if (activeFilters.length()) activeFilters += ", ";
        activeFilters += I18n::t(StringId::RADAR_FILTER_NAME_LOW_ALTITUDE);
    }
    if (SettingsStore::onlyInteresting()) {
        if (activeFilters.length()) activeFilters += ", ";
        activeFilters += I18n::t(StringId::RADAR_FILTER_NAME_INTERESTING);
    }
    if (SettingsStore::hideZeroAltSpeed()) {
        if (activeFilters.length()) activeFilters += ", ";
        activeFilters += I18n::t(StringId::RADAR_FILTER_NAME_ZERO_ALT_SPEED);
    }
    if (AirlineFilter::count() > 0) {
        if (activeFilters.length()) activeFilters += ", ";
        activeFilters += I18n::t(StringId::RADAR_FILTER_NAME_AIRLINE);
    }
    infoTextHasFilterHint = activeFilters.length() > 0;

    String infoText;
    InfoMsgKind kind;
    // Offline-/Stale-Data-Modus (siehe Config::STALE_DATA_OFFLINE_THRESHOLD_MS) -
    // hat Vorrang vor EmptySky/TapForDetails: macht sichtbar, dass die
    // gerade angezeigten (ausgegrauten, siehe tick()-Redraw-Block weiter
    // unten) Flugzeuge keine Live-Positionen mehr sind, egal ob gerade
    // zufaellig welche sichtbar sind oder nicht.
    bool offlineNow = AircraftTable::msSinceLastSuccessfulFetch(millis()) > Config::STALE_DATA_OFFLINE_THRESHOLD_MS;
    if (offlineNow) {
        kind = InfoMsgKind::Offline;
        infoText = I18n::t(StringId::RADAR_OFFLINE_STALE_HINT);
    } else if (visibleCountNow == 0) {
        kind = InfoMsgKind::EmptySky;
        uint32_t emptySec = (millis() - lastAircraftSeenMs) / 1000;
        char buf[16];
        if (emptySec < 60) {
            snprintf(buf, sizeof(buf), "%lus", (unsigned long)emptySec);
        } else {
            unsigned long minutes = emptySec / 60;
            snprintf(buf, sizeof(buf), "%lumin", minutes);
        }
        infoText = String(I18n::t(StringId::RADAR_EMPTY_SKY_PREFIX)) + buf;
    } else {
        kind = InfoMsgKind::TapForDetails;
        // Anzahl sichtbarer Flugzeuge der Hinweiszeile voranstellen (z.B.
        // "5 Flugzeuge - Für mehr Details ein Flugzeug antippen") - auf
        // einen Blick sichtbar, ohne dass man erst tippen oder zaehlen
        // muss. visibleCountNow ist oben ohnehin schon berechnet.
        String countText = (visibleCountNow == 1)
            ? I18n::t(StringId::RADAR_AIRCRAFT_COUNT_SINGULAR)
            : String(visibleCountNow) + I18n::t(StringId::RADAR_AIRCRAFT_COUNT_PLURAL_SUFFIX);
        infoText = countText + " - " + I18n::t(StringId::RADAR_TAP_FOR_DETAILS);
    }

    // Filter-Hinweis an die jeweils aktive Zeile anhaengen (scrollt bei
    // Bedarf mit, wie der Rest der Info-Zeile) - das Wort
    // RADAR_FILTER_HINT_WORD ("Hinweis") wird rot hervorgehoben, der Rest
    // in normaler Farbe (siehe printColoredSegment()). redStart markiert,
    // wo genau das Wort innerhalb von infoText beginnt - NICHT zwingend am
    // Anfang, da es hinter dem jeweiligen Haupttext angehaengt wird.
    int32_t redStart = 0;
    int32_t redLen = 0;
    // Im Offline-Zustand bewusst KEIN Filter-Hinweis angehaengt - waere an
    // dieser Stelle nur verwirrend ("keine Verbindung" + "Filter aktiv" in
    // einer Zeile), der Filter-Hinweis kommt ohnehin zurueck, sobald die
    // Verbindung wiederhergestellt ist und die normale Infozeile greift.
    if (infoTextHasFilterHint && kind != InfoMsgKind::Offline) {
        String hintWord = I18n::t(StringId::RADAR_FILTER_HINT_WORD);
        redStart = (int32_t)infoText.length() + 3; // " - " davor, siehe unten
        redLen = (int32_t)hintWord.length();
        infoText += " - " + hintWord + String(I18n::t(StringId::RADAR_FILTER_ACTIVE_PREFIX)) + activeFilters;
    }

    constexpr int16_t INFO_TEXT_X = 8;
    constexpr int16_t INFO_TEXT_GAP = 6;
    int16_t infoTextY = L.infoTop + 20;
    int16_t infoTextW = L.rangeBtn.x - INFO_TEXT_X - INFO_TEXT_GAP;

    if (kind != infoMarqueeKind) {
        infoMarqueeKind = kind;
        setupInfoMarquee(tft, infoText, infoTextW, redStart, redLen);
    } else {
        updateInfoMarqueeText(tft, infoText, infoTextW, redStart, redLen);
    }
    drawInfoMarquee(tft, INFO_TEXT_X, infoTextY, infoTextW);

    tft.endWrite();
}

bool handleTap(TFT_eSPI& tft, int16_t x, int16_t y, int16_t top) {
    Layout L = computeLayout(top);

    if (selectedHex[0]) {
        int16_t panelTop = Config::SCREEN_HEIGHT - DETAIL_PANEL_H;
        Rect qrBtn = qrButtonRect(panelTop);
        if (lastPanel.callsign[0] && qrBtn.contains(x, y)) {
            runFlightQrScreen(tft, lastPanel.callsign);
            lastPanel.valid = false;
            headerRedrawNeeded = true;
            return true;
        }

        Rect wlBtn = watchlistButtonRect(panelTop);
        if (lastPanel.callsign[0] && wlBtn.contains(x, y)) {
            // Ignoriert stillschweigend, falls das Flugzeug schon drauf
            // steht oder die Liste voll ist - kein Problem, der
            // Beobachtungslisten-Screen zeigt danach ohnehin den
            // tatsaechlichen Stand.
            AircraftWatchlist::addWatched(lastPanel.callsign);
            AircraftWatchlistScreen::run(tft);
            // Vollbild-Overlay wie der QR-Code-Screen - gleiches Muster wie
            // beim QR-Button oben (Panel-Neuaufbau + Kopfzeile erneuern).
            lastPanel.valid = false;
            headerRedrawNeeded = true;
            return true;
        }

        Rect routeRow = routeRowRect(panelTop);
        if (routeRow.contains(x, y)) {
            SettingsStore::setUseIataAirportCodes(!SettingsStore::useIataAirportCodes());
            return true;
        }

        for (uint8_t i = 0; i < MAX_HIT_POINTS; i++) {
            if (!hitPoints[i].valid) continue;
            int16_t dx = x - hitPoints[i].x;
            int16_t dy = y - hitPoints[i].y;
            if (dx * dx + dy * dy <= 12 * 12) {
                strncpy(selectedHex, hitPoints[i].hex, sizeof(selectedHex) - 1);
                {
                    TouchInput::RawSample rs = TouchInput::lastRawSample();
                    Serial.printf("[AUTOSELECT-DIAG] caller=1 ms=%lu rawX=%d rawY=%d rawZ=%d\n",
                                  (unsigned long)millis(), rs.x, rs.y, rs.z);
                }
                AircraftDetails::request(hitPoints[i].hex, hitPoints[i].callsign);
                PreviouslySeen::request(hitPoints[i].hex);
                return true;
            }
        }
        selectedHex[0] = 0;
        lastPanel.valid = false;
        return true;
    }

    if (L.rangeBtn.contains(x, y)) {
        uint8_t idx = (SettingsStore::rangeIndex() + 1) % Config::RANGE_STEP_COUNT;
        SettingsStore::setRangeIndex(idx);
        return true;
    }

    // Antippbarer Filter-Hinweis in der unteren Info-Zeile (siehe render())
    // - erscheint dort jetzt unabhaengig von aircraftCount, sobald
    // mindestens ein Filter aktiv ist (also auch neben der normalen
    // "X Flugzeuge - ..."-Zeile, nicht nur bei "Leerer Himmel"). Nur aktiv,
    // wenn dort gerade tatsaechlich ein Filter-Hinweis angezeigt wird
    // (infoTextHasFilterHint), sonst wuerde ein Tap auf die normale
    // Info-Zeile ungewollt das Menue oeffnen. Springt direkt ins
    // "Anzeigefilter"-Menue, damit sich der Filter ohne eigene Navigation
    // sofort abstellen laesst (Alex' Wunsch nach der langen Fehlersuche).
    // Gleiches Muster wie runFlightQrScreen()/AircraftWatchlistScreen::run()
    // oben: blockierender Vollbild-Aufruf direkt aus handleTap(), danach
    // Panel/Kopfzeile ueber headerRedrawNeeded neu aufbauen lassen.
    if (infoTextHasFilterHint) {
        Rect infoTextRow = {0, L.infoTop, (int16_t)(L.rangeBtn.x - 2), (int16_t)(L.rangeBtn.h + 8)};
        if (infoTextRow.contains(x, y)) {
            MenuScreen::run(tft, true);
            lastPanel.valid = false;
            headerRedrawNeeded = true;
            return true;
        }
    }

    // Antippbare Hoehen-Farb-Legende (drawLegend(), siehe render()) - die
    // GANZE Zeile ist antippbar, unabhaengig davon, welchen der drei
    // Eintraege (oder das Bodenfahrzeug-Quadrat darunter) man konkret
    // trifft. Deckt beide moeglichen Legenden-Zeilen ab (infoBarHeight()
    // reserviert die zweite nur, wenn Bodenfahrzeuge sichtbar sind) und
    // beginnt bewusst ERST unterhalb von rangeBtn/infoTextRow (die enden
    // bei infoTop+30), damit sich die Tap-Flaechen nicht ueberschneiden.
    Rect legendRow = {0, (int16_t)(L.infoTop + 30), Config::SCREEN_WIDTH, (int16_t)(infoBarHeight() - 30)};
    if (legendRow.contains(x, y)) {
        showAltitudeLegendScreen(tft);
        lastPanel.valid = false;
        headerRedrawNeeded = true;
        return true;
    }

    // Antippbares Live-Verkehr-Icon in der unteren linken Radarecke (siehe
    // drawLiveTrafficCornerButton() oben) - IMMER aktiv (nicht mehr an
    // OtaUpdate::isUpdateAvailable() gekoppelt, das Icon ist jetzt ein
    // dauerhafter Zugang, kein Update-Hinweis mehr). Oeffnet direkt den
    // Live-Verkehr-Dashboard-Screen (LiveTrafficScreen::run()) - vorher
    // nur tief im Menue erreichbar (Flugoptionen > Listen), siehe
    // menu_screen.cpp::MENU_LIVE_TRAFFIC.
    if (liveTrafficCornerButtonRect().contains(x, y)) {
        LiveTrafficScreen::run(tft);
        lastPanel.valid = false;
        headerRedrawNeeded = true;
        return true;
    }

    // Antippbare 3h-Wettervorschau-Ecke oben rechts (siehe
    // drawForecastCorner()/forecastCornerRect() oben) - oeffnet den neuen
    // Stundenverlauf-Info-Screen (showForecastTimelineInfo()). Dieselbe
    // Sichtbarkeitsbedingung wie drawForecastCorner() selbst (nur wenn das
    // Symbol dort auch tatsaechlich gezeichnet wird), damit kein Tap auf
    // eine unsichtbare Flaeche reagiert.
    {
        Weather::Forecast fc = Weather::currentForecast();
        Weather::Condition cur = Weather::current();
        bool forecastIconVisible = SettingsStore::eventCornerOverlayEnabled() && fc.available &&
                                    cur != Weather::Condition::Unknown && fc.condition != Weather::Condition::Unknown &&
                                    fc.condition != cur;
        if (forecastIconVisible && forecastCornerRect(top).contains(x, y)) {
            showForecastTimelineInfo(tft);
            lastPanel.valid = false;
            headerRedrawNeeded = true;
            return true;
        }
    }

    // Antippbare "Naechster Flughafen"-Anzeige in der oberen linken
    // Radarecke (siehe drawNearestAirportCorner() oben) - springt direkt
    // zum Standort-Presets-Screen, wo die dortige (bereits bestehende)
    // antippbare Flughafen-Zeile denselben naechsten Flughafen sofort als
    // neuen Preset anlegen kann (LocationPresetsScreen::run() ->
    // airportRect-Handler, siehe location_presets_screen.cpp) - keine
    // neue/doppelte "Preset anlegen"-Logik hier noetig, der bestehende
    // Ein-Tipp-Weg dort deckt "vorausgefuellt, nur noch bestaetigen"
    // bereits ab (Name/Koordinaten kommen direkt aus AirportLookup, kein
    // manuelles Eintippen).
    if (SettingsStore::eventCornerOverlayEnabled() && Weather::currentNearestAirport().available && nearestAirportCornerRect(top).contains(x, y)) {
        LocationPresetsScreen::run(tft);
        lastPanel.valid = false;
        headerRedrawNeeded = true;
        return true;
    }

    // Antippbare Ereignis-Ecke unten rechts (siehe drawEventCorner() oben)
    // - springt je nach AKTUELL gezeigtem Symbol (currentEventCornerType(),
    // dieselbe Funktion, die auch drawEventCorner() fuer die Rotation
    // nutzt - garantiert, dass ein Tap waehrend der Rotation immer zum
    // gerade sichtbaren Symbol passt) zur passenden Verwaltungsseite.
    if (SettingsStore::eventCornerOverlayEnabled() && eventCornerRect(top).contains(x, y)) {
        EventCornerType tappedType = currentEventCornerType();
        if (tappedType != EventCornerType::None) {
            switch (tappedType) {
                case EventCornerType::SquawkWatch:
                    SquawkWatchlistScreen::run(tft);
                    break;
                case EventCornerType::CallsignWatch:
                    AircraftWatchlistScreen::run(tft);
                    break;
                case EventCornerType::AirlineFilter:
                    AirlineFilterScreen::run(tft);
                    break;
                default:
                    break;
            }
            lastPanel.valid = false;
            headerRedrawNeeded = true;
            return true;
        }
    }

    for (uint8_t i = 0; i < MAX_HIT_POINTS; i++) {
        if (!hitPoints[i].valid) continue;
        int16_t dx = x - hitPoints[i].x;
        int16_t dy = y - hitPoints[i].y;
        if (dx * dx + dy * dy <= 12 * 12) {
            strncpy(selectedHex, hitPoints[i].hex, sizeof(selectedHex) - 1);
            {
                TouchInput::RawSample rs = TouchInput::lastRawSample();
                Serial.printf("[AUTOSELECT-DIAG] caller=2 ms=%lu rawX=%d rawY=%d rawZ=%d\n",
                              (unsigned long)millis(), rs.x, rs.y, rs.z);
            }
            AircraftDetails::request(hitPoints[i].hex, hitPoints[i].callsign);
            PreviouslySeen::request(hitPoints[i].hex);
            return true;
        }
    }

    uint32_t nowMs = millis();
    bool isDoubleTap = (nowMs - lastEmptyTapMs <= DOUBLE_TAP_MS) &&
                       (abs((int)x - (int)lastEmptyTapX) <= DOUBLE_TAP_RADIUS) &&
                       (abs((int)y - (int)lastEmptyTapY) <= DOUBLE_TAP_RADIUS);
    lastEmptyTapMs = nowMs;
    lastEmptyTapX = x;
    lastEmptyTapY = y;

    if (isDoubleTap) {
        uint8_t idx = SettingsStore::rangeIndex();
        idx = (idx == 0) ? (Config::RANGE_STEP_COUNT - 1) : (idx - 1);
        SettingsStore::setRangeIndex(idx);
        lastEmptyTapMs = 0;
    }

    return true;
}

void selectAircraft(const char* hex, const char* callsign) {
    strncpy(selectedHex, hex, sizeof(selectedHex) - 1);
    {
        TouchInput::RawSample rs = TouchInput::lastRawSample();
        Serial.printf("[AUTOSELECT-DIAG] caller=3 ms=%lu rawX=%d rawY=%d rawZ=%d\n",
                      (unsigned long)millis(), rs.x, rs.y, rs.z);
    }
    AircraftDetails::request(hex, callsign);
    PreviouslySeen::request(hex);
    lastPanel.valid = false;
}

// Ordnet eine Distanz einer der drei "Intelligenten" Naeherungsalarm-Zonen
// zu (0=keine, 1=Gelb, 2=Orange, 3=Rot - siehe Config::SMART_PROXIMITY_*_KM).
// Hoehere Zahl = naeher/dringlicher, damit sich "aktuelle Zone > zuletzt
// bekannte Zone" (siehe updateProximityAlert() unten) direkt als einfacher
// Zahlenvergleich fuer "hat sich angenaehert" auswerten laesst.
uint8_t smartProximityZone(float distanceKm) {
    if (distanceKm < Config::SMART_PROXIMITY_RED_KM) return 3;
    if (distanceKm < Config::SMART_PROXIMITY_ORANGE_KM) return 2;
    if (distanceKm < Config::SMART_PROXIMITY_YELLOW_KM) return 1;
    return 0;
}

void updateProximityAlert(uint32_t nowMs) {
    bool anyClose = false;
    bool anyEmergency = false;
    bool anyWatched = false;
    // Wird true, wenn in DIESEM Zyklus mindestens ein Flugzeug frisch in
    // den Watchlist-Zustand gewechselt ist (false->true, siehe
    // Aircraft::wasWatched in aircraft.h) - loest den kurzen Einzelton des
    // SPK-Lautsprecher-Alarms aus (speaker_alert.h), analog zu
    // playWatchedAlert() im Web-Pendant.
    bool newWatchHit = false;
    // Gleiches Uebergangs-Prinzip fuer Notfall-Squawks (Aircraft::
    // wasEmergency, siehe aircraft.h) - loest die optionale ntfy.sh-Push-
    // Benachrichtigung aus (ntfy_push.h). pushCallsign/pushSquawk/
    // pushIsEmergency merken sich das ZUERST in diesem Zyklus neu
    // aufgetretene Ereignis (Notfall hat Vorrang vor Watchlist, gleiche
    // Prioritaet wie beim LED-Alarm oben) - bei mehreren gleichzeitigen
    // neuen Treffern wird bewusst nur einer gepusht, nicht mehrere
    // Nachrichten in einem Zyklus.
    bool newEmergencyHit = false;
    char pushCallsign[9] = {0};
    char pushSquawk[5] = {0};
    bool pushIsEmergency = false;

    // "Flight Stories" (Alex' Wunsch) - automatische Ereignis-Meldungen
    // (Militaer-/Hubschrauber-Sichtung, Tiefflug) per ntfy-Push.
    // flightStoryMsg merkt sich das ZUERST in diesem Zyklus gefundene
    // Ereignis (gleiches "nur eins pro Zyklus"-Prinzip wie pushCallsign
    // oben) - bei mehreren gleichzeitigen Kandidaten im selben Zyklus wird
    // bewusst nur einer verschickt.
    bool flightStoriesOn = SettingsStore::ntfyFlightStoriesEnabled();
    char flightStoryMsg[160] = {0};

    // "Anflug-Alarm" (Alex' Wunsch) - eigene ntfy-Push-Nachricht, sobald ein
    // bereits per Watchlist (Rufzeichen/Squawk/Typ) erkanntes Flugzeug NEU
    // in die Landeanflugphase wechselt (FlightPhase::Approach/::Landing).
    // Anders als flightStoryMsg oben (niedrigere Prioritaet, siehe
    // Sende-Prioritaet weiter unten) liegt dieses Ereignis auf derselben
    // Stufe wie ein gewoehnlicher Watchlist-Treffer - beide werden deshalb
    // OBEN im filterunabhaengigen Teil der Schleife erkannt, nicht erst
    // nach dem Sichtbarkeits-Filter wie Flight Stories.
    bool approachAlertOn = SettingsStore::ntfyApproachAlertEnabled();
    char approachMsg[160] = {0};

    bool proximityOn = SettingsStore::proximityAlertEnabled();
    bool smartOn = SettingsStore::proximityAlertSmartMode();
    bool emergencyOn = SettingsStore::emergencyAlertEnabled();
    bool militaryOn = SettingsStore::militarySquawkDetectionEnabled();
    // Fuer isAircraftVisibleOnRadar() unten - dieselbe Reichweite, die
    // render() gerade tatsaechlich zum Zeichnen benutzt.
    float rangeKm = Config::RANGE_STEPS_KM[SettingsStore::rangeIndex()];

    // Haelt die zuletzt ausgeloeste Zonen-Eskalation fest (0=keine), damit
    // sie fuer Config::SMART_PROXIMITY_BURST_MS auf der LED sichtbar
    // bleibt, statt wie der einfache Alarm dauerhaft zu leuchten, solange
    // ein Flugzeug in Reichweite ist (siehe Kommentar bei proximityZone in
    // aircraft.h - das ist bewusst ein einmaliges "hat sich gerade
    // angenaehert"-Ereignis, kein Dauerzustand). Function-static statt
    // eines Namensraum-Members, da dieser Zustand ausschliesslich hier
    // gebraucht wird.
    static uint8_t smartAlertZone = 0;
    static uint32_t smartAlertStartMs = 0;

    // Die Schleife laeuft immer (nicht mehr an proximityOn/emergencyOn
    // gebunden), da ein Watchlist-Treffer seit Entfernung des frueheren
    // watchlistAlertEnabled()-Schalters immer geprueft werden muss.
    {
        AircraftTable::lock();
        Aircraft* table = AircraftTable::raw();
        for (uint8_t i = 0; i < AircraftTable::capacity(); i++) {
            if (!table[i].valid) continue;

            // Notfall-Squawk und Watchlist-Treffer bewusst OHNE
            // Sichtbarkeits-Einschraenkung (siehe Kommentar bei
            // isAircraftVisibleOnRadar() oben) - sollen weiterhin IMMER
            // erkannt werden, auch ausserhalb der eingestellten Reichweite
            // oder hinter einem aktiven Anzeigefilter.
            bool isEmergencyNow = emergencyOn && isEmergencySquawk(table[i].squawk);
            if (isEmergencyNow) {
                anyEmergency = true;
                if (!table[i].wasEmergency && !pushIsEmergency && pushCallsign[0] == 0) {
                    newEmergencyHit = true;
                    pushIsEmergency = true;
                    strncpy(pushCallsign, table[i].callsign, sizeof(pushCallsign) - 1);
                    strncpy(pushSquawk, table[i].squawk, sizeof(pushSquawk) - 1);
                }
            }
            table[i].wasEmergency = isEmergencyNow;

            // Squawk- UND Typ-Wachliste loesen denselben WatchlistBlue-Alarm
            // aus wie die Rufzeichen-Beobachtungsliste (siehe
            // squawk_watchlist.h/type_watchlist.h, gebuendelt in
            // WatchlistAlert::isHit()) - ein Treffer auf irgendeiner der
            // drei loest den Alarm immer aus, kein Ein/Aus dafuer (der
            // fruehere watchlistAlertEnabled()-Schalter wurde entfernt).
            bool isWatchedNow = WatchlistAlert::isHit(table[i]);
            if (isWatchedNow) {
                anyWatched = true;
                if (!table[i].wasWatched) newWatchHit = true;
                if (!table[i].wasWatched && !pushIsEmergency && pushCallsign[0] == 0) {
                    strncpy(pushCallsign, table[i].callsign, sizeof(pushCallsign) - 1);
                }
            }
            table[i].wasWatched = isWatchedNow;

            // "Anflug-Alarm" - nur fuer Flugzeuge, die GERADE JETZT auf
            // einer der drei Watchlisten stehen (isWatchedNow), unabhaengig
            // davon, ob der Watchlist-Treffer selbst neu ist oder schon
            // laenger besteht - ein bereits seit Minuten beobachtetes
            // Flugzeug soll den Alarm genauso ausloesen, sobald es in den
            // Anflug geht. computeFlightPhase() ist dieselbe, bereits
            // bestehende Flugphasen-Erkennung wie bei Flight Stories/dem
            // Detail-Panel (siehe oben in dieser Datei) - Approach UND
            // Landing zaehlen beide als "im Anflug" (Landing ist nur die
            // bodennahe Verfeinerung desselben approachLikely-Falls).
            if (isWatchedNow && approachAlertOn) {
                FlightPhase phase = computeFlightPhase(table[i]);
                bool isApproachingNow = (phase == FlightPhase::Approach || phase == FlightPhase::Landing);
                if (isApproachingNow && !table[i].wasApproachPhase && approachMsg[0] == 0) {
                    const char* name = table[i].callsign[0] ? table[i].callsign : table[i].hex;
                    snprintf(approachMsg, sizeof(approachMsg), I18n::t(StringId::NTFY_APPROACH_ALERT_MSG_FMT), name);
                }
                table[i].wasApproachPhase = isApproachingNow;
            }

            // Einfacher UND intelligenter Naeherungsalarm dagegen NUR fuer
            // Flugzeuge, die auch tatsaechlich auf dem Radar sichtbar waeren
            // (Alex' Meldung: der Alarm ignorierte bisher die eingestellte
            // Reichweite und alle Anzeigefilter). AirlineFilter::isHidden()
            // wird hier zusaetzlich zur gemeinsamen Funktion geprueft (siehe
            // Kommentar dort).
            if (!isAircraftVisibleOnRadar(table[i], rangeKm) || AirlineFilter::isHidden(table[i].callsign)) continue;

            // "Flight Stories" - Erkennung fuer NUR tatsaechlich sichtbare
            // (Reichweite/Filter) Flugzeuge, anders als Notfall/Watchlist
            // oben bewusst NICHT filterunabhaengig (eine Meldung ueber ein
            // Flugzeug ausserhalb der eingestellten Reichweite waere
            // verwirrend). Knuepft an bereits vorhandene Erkennungslogik an:
            // isMilitaryGovSquawk() (derselbe Ring wie auf der Web-Seite,
            // ebenso hinter militaryOn), isRotorcraftCategoryInternal()
            // (Hubschrauber-Kategorie "A7") und computeFlightPhase()==LowPass
            // (bereits bestehende Flugphasen-Erkennung - LowPass bedeutet
            // bereits "niedrig UND weder An-/Abflug noch Start", genau der
            // vom Auftrag gemeinte "ungewoehnliche Tiefflug"-Fall). Pro
            // Flugzeug hoechstens EINE Meldung alle Config::
            // FLIGHT_STORY_REPEAT_SUPPRESS_MS (10 Minuten), unabhaengig
            // davon, wie oft/lange es weiter in Reichweite bleibt.
            if (flightStoriesOn && flightStoryMsg[0] == 0 &&
                (table[i].lastFlightStoryMs == 0 ||
                 nowMs - table[i].lastFlightStoryMs > Config::FLIGHT_STORY_REPEAT_SUPPRESS_MS)) {
                const char* name = table[i].callsign[0] ? table[i].callsign : table[i].hex;
                // Distanz/Hoehe respektieren die zentrale Metrisch/Imperial-
                // Einstellung statt fest auf km/ft zu stehen - gleiche
                // Umrechnung/Formatierung wie an anderen Stellen im Projekt
                // (LocationManager::useMetricUnits() + Units::kmToNm()/
                // feetToMeters()). Der fertige, einheitenbehaftete
                // Textbaustein wird per "%s" in den uebersetzten Satz
                // eingesetzt statt die Einheit im Format-String selbst
                // fest zu verdrahten.
                bool metric = LocationManager::useMetricUnits();
                char distStr[16];
                if (metric) {
                    snprintf(distStr, sizeof(distStr), "%.0fkm", table[i].distanceKm);
                } else {
                    snprintf(distStr, sizeof(distStr), "%.0fnm", Units::kmToNm(table[i].distanceKm));
                }
                if (militaryOn && isMilitaryGovSquawk(table[i].squawk)) {
                    snprintf(flightStoryMsg, sizeof(flightStoryMsg),
                             I18n::t(StringId::NTFY_FLIGHT_STORY_MILITARY_FMT), name, distStr);
                    table[i].lastFlightStoryMs = nowMs;
                } else if (isRotorcraftCategoryInternal(table[i].category)) {
                    snprintf(flightStoryMsg, sizeof(flightStoryMsg),
                             I18n::t(StringId::NTFY_FLIGHT_STORY_HELICOPTER_FMT), name, distStr);
                    table[i].lastFlightStoryMs = nowMs;
                } else if (computeFlightPhase(table[i]) == FlightPhase::LowPass) {
                    char altStr[16];
                    if (metric) {
                        snprintf(altStr, sizeof(altStr), "%.0fm", Units::feetToMeters((float)table[i].altBaroFt));
                    } else {
                        snprintf(altStr, sizeof(altStr), "%.0fft", (float)table[i].altBaroFt);
                    }
                    snprintf(flightStoryMsg, sizeof(flightStoryMsg),
                             I18n::t(StringId::NTFY_FLIGHT_STORY_LOWALT_FMT), name, altStr);
                    table[i].lastFlightStoryMs = nowMs;
                }
            }

            if (proximityOn && !smartOn && table[i].distanceKm <= Config::LED_ALERT_RADIUS_KM) anyClose = true;

            if (!proximityOn || !smartOn) continue;

            // "Intelligenter" Alarm: Der Alarm loest aus, wenn die Zone
            // GESTIEGEN ist (= von aussen nach innen durchquert, nicht nur
            // "immer noch drin" oder "wieder raus"). Frueher gab es hier
            // zusaetzlich einen Hoehenfilter (nur Flugzeuge unterhalb einer
            // festen barometrischen Hoehe loesten aus, um Fehlalarme durch
            // hoch ueberfliegende Langstreckenfluege zu vermeiden) - auf
            // Alex' Wunsch entfernt, da er in der Praxis auch tatsaechlich
            // wahrgenommene (hoerbare) Flugzeuge stumm blieben liess, was
            // wie ein Defekt statt einer bewussten Filterung wirkte.
            // Konsistenz (jedes Flugzeug in einer Zone loest aus) wiegt
            // schwerer als die Vermeidung einzelner Fehlalarme.
            uint8_t zone = smartProximityZone(table[i].distanceKm);
            bool climbedIntoZone = zone > table[i].proximityZone;
            table[i].proximityZone = zone;
            if (!climbedIntoZone || zone == 0) continue;

            // Bei mehreren gleichzeitigen Ereignissen gewinnt die
            // schwerwiegendere (oder eine gleich schwere neue) Zone -
            // verhindert, dass ein neu hereinkommendes Gelb-Ereignis einen
            // bereits laufenden, dringlicheren Rot-Alarm-Burst vorzeitig
            // "herunterstuft".
            if (zone >= smartAlertZone) {
                smartAlertZone = zone;
                smartAlertStartMs = nowMs;
            }
        }
        AircraftTable::unlock();
    }

    // Optionale ntfy.sh-Push-Benachrichtigung (SettingsStore::
    // ntfyPushEnabled(), AUS per Default, siehe ntfy_push.h/
    // ntfy_push_screen.cpp) - wiederverwendet dieselbe Notfall-/Watchlist-
    // Erkennung wie der LED-Alarm oben, kein zweiter Erkennungsweg. Nur
    // beim UEBERGANG (newEmergencyHit/newWatchHit, siehe Kommentar bei
    // deren Deklaration oben) ausgeloest, nicht bei jedem Zyklus, solange
    // dasselbe Flugzeug weiter sichtbar bleibt - request() selbst merkt nur
    // vor, die eigentliche HTTPS-Anfrage laeuft asynchron auf Core 0
    // (net_task.cpp::NtfyPush::update()). Der "Anflug-Alarm" (approachMsg)
    // liegt auf DERSELBEN Prioritaetsstufe wie ein normaler Watchlist-
    // Treffer (newWatchHit) - beide konkurrieren hier um denselben
    // Ein-Platz-Sendeplatz. Grenzfall: taucht ein Flugzeug im selben
    // Zyklus gleichzeitig NEU auf der Watchlist auf UND befindet sich
    // schon im Anflug, gewinnt bewusst die einfache Watchlist-Meldung
    // (newWatchHit zuerst geprueft) - table[i].wasApproachPhase wurde oben
    // in der Schleife trotzdem bereits korrekt auf true gesetzt, es gibt
    // also keinen verwaisten Zustand, nur die Meldung selbst entfaellt fuer
    // diesen einen Zyklus.
    // Ruhezeiten (SettingsStore::ntfyQuietHoursEnabled(), Alex' Wunsch,
    // "alles kann, nichts muss") - unterdrueckt ALLE ntfy-Push-Typen
    // gleichermassen, siehe NtfyPush::isQuietHoursActive(). Betrifft NUR
    // die Push-Benachrichtigung aufs Handy, die LED-/Display-Alarme oben
    // (updateProximityAlert()) laufen unveraendert weiter.
    bool ntfyQuiet = NtfyPush::isQuietHoursActive();
    if ((newEmergencyHit || newWatchHit || approachMsg[0] != 0) && SettingsStore::ntfyPushEnabled() && !ntfyQuiet) {
        char msg[160];
        if (pushIsEmergency) {
            snprintf(msg, sizeof(msg), "%s%s: %s", I18n::t(StringId::NTFY_PUSH_MSG_EMERGENCY_PREFIX),
                      pushSquawk, pushCallsign);
        } else if (newWatchHit) {
            snprintf(msg, sizeof(msg), "%s%s", I18n::t(StringId::NTFY_PUSH_MSG_WATCHLIST_PREFIX), pushCallsign);
        } else {
            strncpy(msg, approachMsg, sizeof(msg) - 1);
            msg[sizeof(msg) - 1] = 0;
        }
        NtfyPush::request(msg);
    }

    // "Flight Stories" - Versand ueber den bereits bestehenden ntfy-
    // Mechanismus (keine neue Versand-Infrastruktur, Alex' ausdruecklicher
    // Wunsch). Nutzt DIESELBE Ein-Platz-Warteschlange wie der Notfall-/
    // Watchlist-Push oben - ein Notfall/Watchlist-Treffer im selben Zyklus
    // hat deshalb IMMER Vorrang (echte Sicherheitsmeldung vor einer
    // blossen Sichtung); die Wiederholungssperre (lastFlightStoryMs,
    // bereits oben in der Schleife gesetzt) greift in diesem Fall trotzdem -
    // ein knapp verpasster ntfy-Slot fuehrt also NICHT zu einem sofortigen
    // zweiten Versuch im naechsten Zyklus, sondern erst wieder nach der
    // vollen Sperrzeit (bewusst einfach gehalten, kein Nachhol-Mechanismus
    // fuer dieses "nice to have"-Feature).
    if (flightStoryMsg[0] != 0 && !newEmergencyHit && !newWatchHit && SettingsStore::ntfyPushEnabled() && !ntfyQuiet) {
        NtfyPush::request(flightStoryMsg);
    }

    // Aktiver Zonen-Alarm-Burst nur fuer Config::SMART_PROXIMITY_BURST_MS
    // sichtbar, siehe Kommentar bei smartAlertZone oben - danach faellt er
    // von selbst wieder auf "keine Zone" zurueck (kein manuelles
    // Zuruecksetzen noetig, rein zeitbasiert wie die uebrigen Burst-Muster
    // in led_alert.cpp).
    bool smartBurstActive = smartOn && smartAlertZone > 0 && (nowMs - smartAlertStartMs) < Config::SMART_PROXIMITY_BURST_MS;
    LedAlert::Mode smartMode = smartAlertZone == 3 ? LedAlert::Mode::ProximitySmartRed
                              : smartAlertZone == 2 ? LedAlert::Mode::ProximitySmartOrange
                                                     : LedAlert::Mode::ProximitySmartYellow;

    LedAlert::Mode mode = anyEmergency ? LedAlert::Mode::EmergencyRed
                         : anyWatched  ? LedAlert::Mode::WatchlistBlue
                         : smartBurstActive ? smartMode
                         : anyClose    ? LedAlert::Mode::ProximityGreen
                                       : LedAlert::Mode::Off;

    // Update-Verfuegbar-Signal (dreimal kurz Magenta, alle 10s) laeuft
    // unabhaengig von proximityOn/emergencyOn immer mit, sofern
    // OtaUpdate::isUpdateAvailable() true liefert UND der Nutzer das per
    // SettingsStore::updateLedSignalEnabled() nicht abgeschaltet hat (Menue
    // > System) - LedAlert::update() unterdrueckt es zusaetzlich selbst
    // automatisch waehrend mode == EmergencyRed. Der rote Punkt am
    // "Nach Update suchen"-Button (siehe main.cpp) bleibt davon unberuehrt.
    bool updateBlinkWanted = SettingsStore::updateLedSignalEnabled() && OtaUpdate::isUpdateAvailable();
    ledBlinkOn = LedAlert::update(mode, nowMs, updateBlinkWanted);

    // Optionaler Alarmton ueber den SPK-Steckverbinder (Alex' Wunsch, siehe
    // speaker_alert.h) - wiederverwendet denselben Schalter wie der
    // Browser-Alarmton (SettingsStore::webAudioAlertEnabled()), laeuft
    // unabhaengig vom LedAlert::update()-Aufruf direkt darueber - beide
    // duerfen gleichzeitig aktiv sein. Notfall-Squawk loest die durchgehende
    // Sirene aus, ein NEUER Watchlist-Treffer (newWatchHit) einen kurzen
    // Einzelton - analog zum Browser-Alarmton (Dauer-Sirene vs. einmaliger
    // Beep). Treffen beide im selben Zyklus zusammen, hat die Sirene
    // Vorrang (siehe speaker_alert.cpp) - kein Sonderfall noetig, ein
    // PWM-Kanal kann ohnehin nur einen Ton gleichzeitig ausgeben.
    bool speakerOn = SettingsStore::webAudioAlertEnabled();
    SpeakerAlert::update(anyEmergency && speakerOn, newWatchHit && speakerOn);
}

EmergencyInfo checkEmergency() {
    EmergencyInfo info;
    if (!SettingsStore::emergencyAlertEnabled()) return info;

    AircraftTable::lock();
    Aircraft* table = AircraftTable::raw();
    for (uint8_t i = 0; i < AircraftTable::capacity(); i++) {
        if (table[i].valid && isEmergencySquawk(table[i].squawk)) {
            info.active = true;
            strncpy(info.callsign, table[i].callsign[0] ? table[i].callsign : table[i].hex,
                    sizeof(info.callsign) - 1);
            strncpy(info.squawk, table[i].squawk, sizeof(info.squawk) - 1);
            break;
        }
    }
    AircraftTable::unlock();

    return info;
}

AircraftCategory classifyAircraftType(const char* typeCode) {
    switch (classifyTypeSilhouette(typeCode)) {
        case TypeSilhouette::Airliner:   return AircraftCategory::Airliner;
        case TypeSilhouette::PrivateJet: return AircraftCategory::PrivateJet;
        case TypeSilhouette::Turboprop:  return AircraftCategory::Turboprop;
        default:                         return AircraftCategory::Unknown;
    }
}

bool isHeavyAircraftCategory(const char* category) {
    return isHeavyCategory(category);
}

bool isRotorcraftCategory(const char* category) {
    return isRotorcraftCategoryInternal(category);
}

bool isEmergencySquawkCode(const char* squawk) {
    return isEmergencySquawk(squawk);
}

bool isMilitaryGovSquawkCode(const char* squawk) {
    return isMilitaryGovSquawk(squawk);
}

const char* flightPhaseLabelFor(const Aircraft& a) {
    return flightPhaseLabel(computeFlightPhase(a));
}

bool isAircraftCurrentlyVisible(const Aircraft& a) {
    float rangeKm = Config::RANGE_STEPS_KM[SettingsStore::rangeIndex()];
    return isAircraftVisibleOnRadar(a, rangeKm) && !AirlineFilter::isHidden(a.callsign);
}

}
