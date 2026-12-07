#pragma once
#include <Arduino.h>

enum class StringId : uint16_t {
    OK = 0,
    CANCEL,
    BACK,
    BACK_ARROW,
    LOADING,
    ADD,

    ON,
    OFF,
    NEVER,

    SPLASH_SD_OK,
    SPLASH_CONNECTING_WIFI,
    SPLASH_WIFI_OK_PREFIX,
    SPLASH_WIFI_FAILED,
    SPLASH_GETTING_LOCATION,
    SPLASH_READY,

    SD_REQUIRED_LINE1,
    SD_REQUIRED_LINE2,
    SD_REQUIRED_LINE3,
    SD_REQUIRED_HINT,

    CALIB_TITLE,
    CALIB_PROMPT,
    CALIB_TOP_LEFT,
    CALIB_TOP_RIGHT,
    CALIB_BOTTOM_RIGHT,
    CALIB_BOTTOM_LEFT,
    CALIB_SAVED,

    WIFI_SCANNING,
    WIFI_NO_NETWORKS,
    WIFI_SELECT,
    WIFI_CONNECTED_BANG,
    WIFI_CONNECTION_FAILED,
    WIFI_BACK_TO_LIST_MSG,
    WIFI_PASSWORD_LABEL,
    WIFI_SPACE,
    WIFI_CONNECT,
    WIFI_BACK_TO_LIST_BTN,
    WIFI_ALREADY_3,
    WIFI_REMOVE_ONE_FIRST,
    WIFI_CONNECTING,
    WIFI_LABEL_PREFIX,

    MENU_SETTINGS,
    MENU_SETTINGS_PAGE2,
    MENU_CALIBRATE,
    MENU_DISPLAY_INVERTED,
    MENU_DISPLAY_NORMAL,
    MENU_MANAGE_WIFI,
    MENU_LOCATION_PRESETS,
    MENU_SCREEN_TIMEOUT_PREFIX,
    // Button-Label auf der System > Anzeige-Seite fuer den neuen
    // Menue-Timeout-Regler (menu_timeout_screen.cpp) - direkt neben dem
    // Bildschirm-Timeout-Button (MENU_SCREEN_TIMEOUT_PREFIX oben), da beide
    // thematisch zusammengehoeren.
    MENU_MENU_TIMEOUT_PREFIX,
    MENU_NIGHT_DIMMING,
    MENU_STATISTICS,
    MENU_STATS_HISTORY,
    MENU_LOGBOOK_FILES,
    MENU_MORE_SETTINGS,
    MENU_EMERGENCY_ALERT,
    MENU_PROXIMITY_LED,
    MENU_LED_HEARTBEAT,
    MENU_FLIGHT_LOGBOOK,
    MENU_HIDE_GROUND,
    MENU_AIRLINE_FILTER,
    MENU_WATCHLIST,
    MENU_BACKUP,
    MENU_RESTORE,
    MENU_BACKUP_SAVED,
    MENU_BACKUP_FAILED,
    MENU_RESTORED,
    MENU_RESTORE_FAILED,
    MENU_LANGUAGE,
    MENU_UNITS,

    AIRLINE_FILTER_TITLE,
    AIRLINE_FILTER_DESC1,
    AIRLINE_FILTER_DESC2,
    AIRLINE_FILTER_ADD,
    AIRLINE_ADD_TITLE,

    WATCHLIST_TITLE,
    WATCHLIST_DESC1,
    WATCHLIST_DESC2,
    WATCHLIST_ADD,
    WATCHLIST_ADD_TITLE,
    WATCHLIST_EMPTY,
    WATCHLIST_INFO_TITLE,
    WATCHLIST_INFO_PARA1,
    WATCHLIST_INFO_PARA2,

    LOCATION_TITLE,
    LOCATION_AUTO,
    LOCATION_PRESET,
    LOCATION_PRESET_EMPTY,
    LOCATION_ADD,
    LOCATION_LAT_PROMPT,
    LOCATION_LON_PROMPT,
    LOCATION_NEAREST_AIRPORT_PREFIX,
    LOCATION_INFO_TITLE,
    LOCATION_INFO_PARA1,
    LOCATION_INFO_PARA2,
    LOCATION_INFO_PARA3,
    LOCATION_INFO_PARA4,

    STATS_TITLE,
    STATS_TODAY,
    STATS_ALLTIME,
    STATS_DAYS,
    STATS_AVG,
    STATS_RESET_BTN,
    STATS_RESET_CONFIRM,
    STATS_RESET_DONE,
    STATS_UPTIME_PREFIX,
    STATS_TOP_ALTITUDE_PREFIX,
    STATS_HISTORY_TITLE,
    STATS_HISTORY_EMPTY,
    STATS_HISTORY_INFO_TITLE,
    STATS_HISTORY_INFO_PARA1,

    LOGFILES_TITLE,
    LOGFILES_EMPTY,
    LOGFILES_SHOWING_PREFIX,
    LOGFILES_OF,
    LOGFILES_DAYS_SUFFIX,
    LOGFILES_AIRCRAFT_SUFFIX,
    LOGFILES_INFO_TITLE,
    LOGFILES_INFO_PARA1,
    LOGFILES_INFO_PARA2,

    RADAR_TAP_FOR_DETAILS,
    RADAR_EMPTY_SKY_PREFIX,

    // Offline-/Stale-Data-Modus (radar_screen.cpp, InfoMsgKind::Offline) -
    // ersetzt die normale Infozeile (RADAR_TAP_FOR_DETAILS/
    // RADAR_EMPTY_SKY_PREFIX), sobald der letzte ADS-B-Abruf laenger als
    // Config::STALE_DATA_OFFLINE_THRESHOLD_MS zurueckliegt (AircraftTable::
    // msSinceLastSuccessfulFetch()) - macht sichtbar, dass die gerade
    // angezeigten Flugzeuge (ausgegraut, siehe drawTypedMarker()-Aufrufer
    // in tick()) keine Live-Positionen mehr sind, sondern der zuletzt
    // bekannte Stand.
    RADAR_OFFLINE_STALE_HINT,

    // Anzahl aktuell sichtbarer Flugzeuge, der Hinweiszeile RADAR_TAP_FOR_DETAILS
    // vorangestellt (radar_screen.cpp, "kind == TapForDetails"-Zweig) - z.B.
    // "5 Flugzeuge - Für mehr Details ein Flugzeug antippen". SINGULAR ist der
    // komplette Text fuer genau 1 Flugzeug, PLURAL_SUFFIX wird an die Zahl
    // angehaengt (String(count) + PLURAL_SUFFIX) fuer 0 oder mehr als 1.
    RADAR_AIRCRAFT_COUNT_SINGULAR,
    RADAR_AIRCRAFT_COUNT_PLURAL_SUFFIX,

    DETAIL_MODEL,
    DETAIL_TYPE,
    DETAIL_LOADING_DOTS,
    DETAIL_UNKNOWN,
    DETAIL_ALT,
    DETAIL_SPEED,
    DETAIL_DIST,
    DETAIL_HDG,
    DETAIL_SEATS_EST,
    DETAIL_SEATS_UNKNOWN,
    DETAIL_TAP_CLOSE,
    DETAIL_CLIMB,
    DETAIL_DESCENT,
    DETAIL_LEVEL,
    DETAIL_SQUAWK,

    UNITS_TITLE,
    UNITS_AUTO,
    UNITS_METRIC,
    UNITS_IMPERIAL,

    LANGUAGE_TITLE,

    MENU_CATEGORY_REGION,
    MENU_CATEGORY_WIFI,
    MENU_CATEGORY_SYSTEM,
    MENU_CATEGORY_FLIGHT,

    WIFI_NETWORKS_TITLE,
    WIFI_ADD_NETWORK,
    WIFI_EMPTY_SLOT,
    WIFI_INFO_TITLE,
    WIFI_INFO_PARA1,
    WIFI_INFO_PARA2,
    WIFI_INFO_PARA3,

    MENU_AIRCRAFT_LIST,
    AIRCRAFT_LIST_TITLE,
    AIRCRAFT_LIST_EMPTY,
    AIRCRAFT_LIST_SORT_PREFIX,
    AIRCRAFT_LIST_SORT_DISTANCE,
    AIRCRAFT_LIST_SORT_ALTITUDE,
    AIRCRAFT_LIST_SORT_CALLSIGN,

    // Eigener "Info"-Screen (about_screen.cpp) entfernt - der einzige
    // wirklich relevante Inhalt dort war die Versionsnummer. Die steht
    // jetzt als erste von zwei Zeilen direkt auf dem vergroesserten "Nach
    // Update suchen"-Button im System-Menue (siehe menu_screen.cpp,
    // Page::System), der den freigewordenen Platz des alten "Info"-Buttons
    // mit uebernommen hat - Zeile 2 ist der bereits vorhandene
    // MENU_CHECK_UPDATE-Text, eine eigene neue "Antippen, um..."-Zeile war
    // nicht noetig.
    CHECK_UPDATE_VERSION_PREFIX,

    MENU_BRIGHTNESS_PREFIX,
    BRIGHTNESS_TITLE,

    // Grosse Warn-Ueberlage beim Einschalten des Flugbuchs (Menue >
    // Flugoptionen > Flugbuch), erklaert die 24h-Sicherheitsabschaltung.
    MENU_LOGBOOK_WARNING_TITLE,
    MENU_LOGBOOK_WARNING_BODY,

    // Preset-Name beim Anlegen (optional), "Presets voll"-Hinweis beim
    // Antippen der Naechster-Flughafen-Laufschrift, sowie ein zusaetzlicher
    // Info-Absatz dazu (Menue > Flugoptionen > Standort-Presets > "?").
    LOCATION_NAME_PROMPT,
    LOCATION_NAME_SKIP,
    LOCATION_PRESETS_FULL,
    LOCATION_INFO_PARA5,

    // Neuer, direkt im System-Menue erreichbarer Punkt "Logbuch/WebUI"
    // (statt nur ueber das versteckte "?" im Logbuch-Dateien-Screen) -
    // zeigt IP + Erklaerung der Weboberflaeche (Flugbuch
    // ansehen/herunterladen/loeschen). Die urspruenglich hier mit
    // enthaltene Screenshot-Verwaltung wurde wieder entfernt, siehe
    // Entfernung von SCREENSHOT_SAVED_PREFIX/SCREENSHOT_FAILED oben - das
    // Bildschirm-Auslesen (SPI-Readback) funktioniert auf diesem
    // CYD-Board hardwareseitig nicht (TFT_MISO nicht angebunden).
    MENU_LOGBOOK_WEBUI,
    WEBUI_TITLE,
    WEBUI_INFO_PARA1,
    WEBUI_INFO_PARA2,

    // Kleines Info-Fenster, das beim Antippen des Wetter-Icons im Header
    // erscheint (siehe main.cpp/showWeatherInfo()) - erklaert, dass das
    // Wetter zum aktuell aktiven Standort (bzw. aktivem Standort-Preset)
    // gehoert.
    WEATHER_INFO_TITLE,
    WEATHER_INFO_BODY,

    // Adresssuche (AddressSearchScreen) - Standort per Adresseingabe statt
    // manueller Koordinaten, per kostenlosem Nominatim-Geokodierungsdienst.
    // Erreichbar sowohl beim Ersteinrichten (nach der Sprachauswahl) als
    // auch jederzeit ueber Standort-Presets > "+".
    LOCATION_ADD_CHOICE_TITLE,
    LOCATION_ADD_BY_COORDS,
    LOCATION_ADD_BY_ADDRESS,
    ADDRESS_SEARCH_TITLE,
    ADDRESS_SEARCH_SEARCHING,
    ADDRESS_SEARCH_NO_RESULTS,
    ADDRESS_SEARCH_ERROR,
    ADDRESS_SEARCH_CONFIRM_TITLE,
    ADDRESS_SEARCH_USE_THIS,
    ADDRESS_SEARCH_TRY_AGAIN,
    ADDRESS_SEARCH_CANCEL,
    // Titel des neuen Auswahl-Screens (address_search_screen.cpp::
    // runCandidatePickScreen()), der erscheint, wenn Nominatim mehrere
    // moegliche Orte fuer dieselbe Sucheingabe liefert (z.B. "Cambridge" -
    // UK, Massachusetts, Ontario, ...) - vorher wurde immer blind der
    // erste/best bewertete Treffer uebernommen.
    ADDRESS_SEARCH_MULTIPLE_TITLE,

    // Grosser Hinweis-Screen beim allerersten Start (nur einmalig, nach der
    // Sprachauswahl) - erklaert den Genauigkeitsvorteil eines per Adresse
    // gesetzten Standorts gegenueber der automatischen IP-Standort-
    // bestimmung, mit direktem Einstieg in die Adresssuche. Ueberspringbar.
    FIRST_RUN_LOCATION_TITLE,
    FIRST_RUN_LOCATION_BODY,
    FIRST_RUN_LOCATION_SET_BTN,
    FIRST_RUN_LOCATION_SKIP_BTN,

    // Zusaetzlicher Info-Absatz im Standort-Presets-Screen (Menue >
    // Flugoptionen > Standort-Presets > "?") - weist auf den "Per Adresse
    // suchen"-Weg beim "+"-Button hin (deutlich genauer als die
    // automatische IP-Standortbestimmung). Ergaenzt die knappe Erwaehnung
    // in LOCATION_INFO_PARA3 um denselben anschaulichen Vergleich wie im
    // Ersteinrichtungs-Screen (FIRST_RUN_LOCATION_BODY) und im README.
    LOCATION_INFO_PARA6,

    // Format-Hinweis unter dem Titel der Adresssuche (AddressSearchScreen)
    // - ein Beispiel im lokalen Format (Strasse Hausnr., PLZ Ort), da das
    // einzelne Freitextfeld sonst ohne jeden Hinweis war und Nutzer nicht
    // wussten, was/in welcher Reihenfolge sie eingeben sollen.
    ADDRESS_SEARCH_HINT,

    // Letzter Screen der Ersteinrichtung (nach der Standort-Adresssuche,
    // main.cpp) - bestaetigt den Abschluss der Einrichtung, nennt den
    // SD-Karten-Ordner, in dem alle Daten liegen, und weist darauf hin,
    // dass sich das WLAN ab dem naechsten Start automatisch verbindet.
    FIRST_RUN_COMPLETE_TITLE,
    FIRST_RUN_COMPLETE_BODY1,
    FIRST_RUN_COMPLETE_BODY2,

    // Hinweis mit Beispielnamen unter dem Titel der Namens-Tastatur
    // (location_presets_screen.cpp::runPresetNameKeypad UND
    // address_search_screen.cpp::runNameKeypad, beide spiegeln sich) -
    // ohne jeden Hinweis wussten Einsteiger nicht, was fuer ein Name hier
    // gemeint ist (Preset-Name wie "Zuhause", nicht z.B. ein Ort/Adresse).
    LOCATION_NAME_HINT,

    // Legenden-Eintrag auf dem Radar-Screen (radar_screen.cpp::drawLegend)
    // fuer die blauen Quadrat-Marker der Bodenfahrzeuge - nur sichtbar,
    // wenn "Bodenfahrzeuge ausblenden" AUS ist (Flugoptionen), da die
    // Fahrzeuge dann als eigene Legenden-Zeile unter den drei
    // Hoehen-Farbstufen erscheinen.
    LEGEND_GROUND_VEHICLE,

    // Neue "Sicherung & Reset"-Unterseite im System-Menue (fasst die
    // bisher einzeln im System-Menue stehenden Backup/Restore-Buttons
    // zusammen und ergaenzt einen dritten Punkt "Einstellungen
    // zuruecksetzen" - ein kompletter Werksreset fuer Entwickler/Tester,
    // der den gesamten Flightradar-Ordner von der SD-Karte loescht und
    // neu startet, siehe settings_backup.cpp::factoryReset()). Titel und
    // Button-Label teilen sich MENU_BACKUP_RESET, genau wie
    // MENU_CATEGORY_SYSTEM sowohl fuer den Menue-Button als auch den
    // Bildschirmtitel der System-Seite verwendet wird.
    MENU_BACKUP_RESET,
    MENU_FACTORY_RESET,
    MENU_FACTORY_RESET_WARNING_BODY,
    MENU_FACTORY_RESET_DELETING,
    MENU_FACTORY_RESET_FAILED,

    // Small, centered hint below the countdown button on the "Setup
    // complete" screen (first_run_complete_screen.cpp) - makes it visible
    // that tapping the button skips the 7-second countdown immediately
    // instead of waiting it out.
    FIRST_RUN_COMPLETE_TAP_TO_SKIP,

    // Zeilenpraefix im Radar-Detailpanel (radar_screen.cpp::drawDetailPanel)
    // fuer die Flugroute (Start- -> Zielflughafen, ICAO-Code), abgefragt
    // ueber AircraftDetails per Rufzeichen. Faellt wie MODEL/TYPE/SQUAWK auf
    // DETAIL_UNKNOWN zurueck, wenn kein Rufzeichen bekannt ist oder keine
    // Route gefunden wurde.
    DETAIL_ROUTE,

    // Hinweiszeile ueber dem QR-Code auf dem neuen QR-Unterscreen der
    // Logbuch/WebUI-Seite (webui_screen.cpp::runQrScreen) - der WEBUI_TITLE-
    // String wird fuer die Kopfzeile wiederverwendet, kein eigener Titel
    // noetig.
    WEBUI_QR_HINT,

    // Ruhebildschirm bei Inaktivitaets-Timeout (Menue > System >
    // "Ruhebildschirm", siehe SettingsStore::screensaverEnabled() und
    // main.cpp).
    MENU_SCREENSAVER,

    // OTA-Firmware-Update ueber WLAN (Menue > System > "Nach Update
    // suchen", siehe menu_screen.cpp::runOtaUpdateScreen() und
    // ota_update.h/.cpp).
    MENU_CHECK_UPDATE,
    OTA_CHECKING,
    OTA_CHECK_FAILED,
    OTA_UP_TO_DATE_PREFIX,
    OTA_UPDATE_AVAILABLE_PREFIX,
    OTA_CONFIRM_BODY,
    // OTA_INSTALLING_PREFIX ist trotz des Namens (historisch gewachsen,
    // bewusst nicht umbenannt) mittlerweile ein vollstaendiger Satz statt
    // eines kurzen Praefix-Fragments - wird als grosse Ueberschrift oben auf
    // dem Fortschritts-Screen gezeichnet (menu_screen.cpp::
    // drawOtaProgress()), zeilenumbruchsicher ueber layoutWrapped(), da er
    // in manchen Sprachen nicht in eine Zeile passt. OTA_INSTALLING_HINT ist
    // der kleine, dezente Warnhinweis ganz unten auf demselben Screen
    // ("Geraet nicht ausstecken/ausschalten") - ebenfalls zeilenumbruchsicher.
    OTA_INSTALLING_PREFIX,
    OTA_INSTALLING_HINT,
    OTA_UPDATE_FAILED,
    OTA_UPDATE_SUCCESS,

    // Erfolgs-Ergebnis nach Download+Flash wird kurz angezeigt, dann
    // startet das Geraet automatisch neu (siehe menu_screen.cpp::
    // runOtaUpdateScreen()) - KEIN Bestaetigen-Button mehr noetig. Frueher
    // gab es hier einen "Jetzt neu starten"-Button mit einer Warteschleife,
    // die bei Erreichen des (mittlerweile einstellbaren) Menue-Timeouts
    // denselben Screen immer wieder komplett neu zeichnete, wenn seit dem
    // letzten ECHTEN Tap (z.B. dem Antippen von "Nach Update suchen" ganz
    // am Anfang) schon laenger nichts mehr angetippt wurde - das erzeugte
    // ein sichtbares Dauer-Flackern (Alex' Meldung). Automatischer Neustart
    // nach einer kurzen, fest bemessenen Lesepause umgeht dieses Problem
    // grundsaetzlich, siehe OTA_AUTO_RESTART_HINT unten.
    OTA_SUCCESS_BODY,
    // Dezenter, zusaetzlicher Absatz auf demselben Erfolgs-Screen (siehe
    // menu_screen.cpp) - bittet um einen GitHub-Stern, ohne den
    // Haupttext zu verdraengen (per "\n\n" als eigener Absatz angehaengt,
    // gleiches Muster wie main.cpp::showWeatherInfo()).
    OTA_GITHUB_STAR_HINT,
    // Hinweis, dass das Geraet jetzt automatisch neu startet (kein Tap
    // mehr noetig) - zwischen OTA_SUCCESS_BODY und OTA_GITHUB_STAR_HINT
    // eingeblendet, siehe menu_screen.cpp::runOtaUpdateScreen().
    OTA_AUTO_RESTART_HINT,
    // Feste Beschriftung ueber dem Changelog-Text auf dem Erfolgs-Screen
    // (Config::CHANGELOG_LATEST, siehe changelog.h) - bewusst regulaer
    // mehrsprachig, da sich NUR dieses Label nie aendert, anders als der
    // Changelog-Inhalt selbst (siehe Kommentar in changelog.h).
    OTA_CHANGELOG_LABEL,
    OTA_FAILED_BODY,

    // Eigener Bildschirm-Timeout-Screen (Menue > System > Bildschirm-
    // Timeout, siehe timeout_screen.cpp) mit Schieberegler statt des
    // vorherigen Durchklickens per wiederholtem Antippen - der
    // Ruhebildschirm-Umschalter (vorher eigene Zeile im System-Menue,
    // MENU_SCREENSAVER) zieht mit auf diesen Screen um, da er inhaltlich
    // eng mit dem Timeout zusammenhaengt und hier genug Platz fuer eine
    // kurze Erklaerung ist.
    TIMEOUT_SCREEN_TITLE,
    TIMEOUT_SCREENSAVER_DESC,

    // Neuer Menue-Timeout-Screen (menu_timeout_screen.cpp, Menue > System >
    // Anzeige) - eigener Schieberegler fuer den Inaktivitaets-Timeout
    // INNERHALB von Vollbild-Menues (Config::MENU_IDLE_TIMEOUT_MIN/
    // MAX_SECONDS), bisher fest auf 2 Minuten einprogrammiert
    // (Config::MENU_IDLE_TIMEOUT_MS). Gleicher Aufbau wie TIMEOUT_SCREEN_
    // TITLE/_DESC oben, nur ohne den Ruhebildschirm-Umschalter (der gehoert
    // inhaltlich zum Bildschirm-Timeout, nicht zu diesem Screen).
    MENU_TIMEOUT_SCREEN_TITLE,
    MENU_TIMEOUT_SCREEN_DESC,

    // Dezente "naechstes Flugzeug"-Distanzanzeige - genutzt sowohl auf dem
    // Ruhebildschirm (main.cpp::drawScreensaverNearestAircraft()) als auch
    // als feste Eckzeile auf dem Radarscreen selbst
    // (radar_screen.cpp::drawNearestAircraftCorner()) - rein aus der
    // ohnehin im Hintergrund weiterlaufenden AircraftTable abgeleitet,
    // keine neue Abfrage. Bewusst kein Flugzeug-Symbol als Font-Glyph
    // (Font deckt nur U+0020-U+015F ab, siehe CLAUDE.md) - kurzes
    // Text-Praefix vor der Distanz, ein Icon wird ggf. separat gezeichnet
    // (kein Font-Zeichen).
    NEAREST_AIRCRAFT_PREFIX,

    MENU_RADAR_THEME,
    RADAR_THEME_TITLE,
    RADAR_THEME_GREEN,
    RADAR_THEME_AMBER,
    RADAR_THEME_BLUE,

    STATS_TOP_AIRCRAFT_BTN,
    TOP_AIRCRAFT_TITLE,
    TOP_AIRCRAFT_EMPTY,
    TOP_AIRCRAFT_SIGHTINGS_SUFFIX,

    WEATHER_METAR_PREFIX,

    DETAIL_QR_HINT,

    // Sonnenauf-/untergang fuer den aktuell aktiven Standort, im Wetter-
    // Info-Fenster (main.cpp::showWeatherInfo()) unterhalb von METAR
    // angezeigt - nutzt die bereits vorhandene SunTimes::compute()-Logik
    // (bisher nur intern fuer die Nachtdimmung verwendet, siehe
    // isNightDimHours()).
    WEATHER_SUNRISE_PREFIX,
    WEATHER_SUNSET_PREFIX,
    WEATHER_POLAR_DAY,
    WEATHER_POLAR_NIGHT,

    // Kurzfristige Wettervorhersage (main.cpp::showWeatherInfo(), unterhalb
    // von METAR/Sonnenauf-untergang) - Open-Meteo liefert dafuer einen
    // einzelnen stuendlichen Datenpunkt fuer "jetzt + 3 Stunden" (siehe
    // Weather::currentForecast()). WEATHER_FORECAST_PREFIX hat die "3
    // Stunden" bereits fest eingebaut (kein Platzhalter-Mechanismus fuer
    // Zahlen in I18n vorhanden, gleiche Konvention wie bei den uebrigen
    // *_PREFIX-Strings).
    WEATHER_FORECAST_PREFIX,

    // Textuelle Namen der von Weather::Condition zugeordneten Wetterlagen -
    // bisher nur als Icon gezeichnet (main.cpp::drawWeatherIcon()), jetzt
    // zusaetzlich als Text fuer die Kurzvorhersage gebraucht.
    WEATHER_CONDITION_CLEAR,
    WEATHER_CONDITION_PARTLY_CLOUDY,
    WEATHER_CONDITION_CLOUDY,
    WEATHER_CONDITION_RAIN,
    WEATHER_CONDITION_SNOW,
    WEATHER_CONDITION_THUNDERSTORM,

    // Peilung (Kompassrichtung vom eigenen Standort zum ausgewaehlten
    // Flugzeug, NICHT zu verwechseln mit dessen eigenem Kurs/HDG) als Text
    // in der Distanz/Kurs-Zeile des Detail-Panels (radar_screen.cpp::
    // drawDetailPanel()) - ergaenzt die bereits vorhandene grafische
    // Peilungsanzeige auf dem Radar selbst (drawBearingIndicator()) um eine
    // leicht lesbare Himmelsrichtung, bevor man ueberhaupt nach draussen
    // schaut. DETAIL_BEARING_PREFIX steht vor der Gradzahl, die acht
    // COMPASS_*-Werte sind die uebliche 8-Punkte-Kompass-Abkuerzung (in
    // jeder Sprache anders, z.B. Ost="O" auf Deutsch/Franzoesisch/
    // Spanisch/Italienisch, aber "E" auf Englisch, "D" auf Tuerkisch).
    DETAIL_BEARING_PREFIX,
    // Naeherungs-/Entfernungs-Trend, angehaengt an dieselbe Distanz/Kurs-
    // Zeile (radar_screen.cpp::drawDetailPanel()) - rein aus der bereits
    // vorhandenen Distanz-Historie abgeleitet (aircraft.h::distanceTrend,
    // aircraft_table.cpp::postFetchUpdate()), keine neue Abfrage. Kurzes
    // ASCII-Symbol (kein Unicode-Pfeil, siehe CLAUDE.md - der eigene Font
    // deckt nur U+0020-U+015F ab) plus dieses Wort.
    DETAIL_APPROACHING,
    DETAIL_DEPARTING,
    DETAIL_PASSING,
    COMPASS_N,
    COMPASS_NE,
    COMPASS_E,
    COMPASS_SE,
    COMPASS_S,
    COMPASS_SW,
    COMPASS_W,
    COMPASS_NW,

    // Ersetzt kurzzeitig den Text des Neustart-Buttons auf dem OTA-Erfolgs-
    // Screen (menu_screen.cpp::runOtaUpdateScreen()), SOBALD er angetippt
    // wurde - ESP.restart() braucht spuerbar einen Moment, bis das Geraet
    // tatsaechlich neu startet, und ohne diese Rueckmeldung wurde in dieser
    // Zeit oft mehrfach frustriert auf den (schon "erledigten") Button
    // getippt (Alex' Testbericht). Siehe infoScreen()'s tappedLabel-Parameter
    // in menu_screen.cpp.
    OTA_RESTARTING,

    // Ankreuzbares Kaestchen im Radar-Darstellung-Menue (radar_theme_screen.cpp,
    // SettingsStore::crtPhosphorEnabled()) - unabhaengig von den drei
    // Farbschema-Buttons, faedet niedrig fliegende Flugzeuge wie ein alter
    // Roehrenradarschirm aus, in der jeweils gewaehlten Theme-Farbe.
    RADAR_THEME_CRT,

    // Zweites ankreuzbares Kaestchen im selben Menue
    // (SettingsStore::radarPulseEnabled()) - ein auslaufender Ring vom
    // Radar-Zentrum aus bei jedem frischen ADS-B-Datenabruf.
    RADAR_PULSE_TOGGLE,

    // Schalter im Flugoptionen-Menue (Menue > Flugoptionen), neben "Boden-
    // fahrzeuge ausblenden" - filtert Radar/Flugzeugliste/Web-Livekarte auf
    // Helikopter (ADS-B-Emitter-Kategorie "A7").
    MENU_ONLY_HELICOPTERS,

    // Neue Kategorie-Untermenues, entstanden beim Aufteilen der Flugoptionen-/
    // System-Seiten in grosse Kategorie-Buttons statt langer Einzelzeilen-
    // Listen (siehe menu_screen.cpp, Page::SystemDisplay/SystemTools/
    // FlightStatsLogbook/FlightLed).
    MENU_CATEGORY_DISPLAY,
    MENU_CATEGORY_SYSTEM_TOOLS,
    MENU_CATEGORY_STATS_LOGBOOK,
    MENU_CATEGORY_LED,

    // Siebter Info-Absatz im Standort-Presets-Screen (Menue > Flugoptionen >
    // Standort-Presets > "?"), erklaert den neuen "GPS"-Knopf neben
    // "Automatisch" sowie die Verkabelung eines physischen GPS-Moduls -
    // siehe location_presets_screen.cpp und LocationManager::setGpsEnabled().
    // Ans Ende angehaengt, gleicher Grund wie oben.
    LOCATION_INFO_PARA7,

    // Schalter fuer die 180-Grad-Bildschirmdrehung (Menue > System >
    // Anzeige, siehe menu_screen.cpp::Page::SystemDisplay und
    // SettingsStore::displayRotated180()) - hilft bei Tischmontage, wo das
    // TFT-Panel von oben betrachtet sonst ausgewaschen wirkt (GitHub-
    // Meldung eines Nutzers). Text wird wie bei MENU_HIDE_GROUND mit
    // onOff() kombiniert, daher ohne AN/AUS im String selbst. Ans Ende
    // angehaengt, gleicher Grund wie oben.
    MENU_DISPLAY_ROTATE,

    // Zeile im Einheiten-Screen (Menue > Land/Region > Einheiten), schaltet
    // die Flughafencodes in der Routenanzeige des Detail-Panels zwischen
    // ICAO und IATA um - siehe SettingsStore::useIataAirportCodes() und
    // radar_screen.cpp. "ICAO"/"IATA" selbst sind international einheitliche
    // Abkuerzungen und werden NICHT uebersetzt, nur dieser Praefix.
    UNITS_AIRPORT_CODE_FORMAT,

    // Zeile in Menue > Flugoptionen > Tools (gleiche Stelle wie
    // MENU_ONLY_HELICOPTERS), schaltet den Filter "nur niedrig fliegende
    // Flugzeuge" (< Config::COLOR_LOW_ALT_THRESHOLD_FT, dieselbe Schwelle
    // wie die gruene Hoehen-Einfaerbung) um - siehe
    // SettingsStore::onlyLowAltitude() und radar_screen.cpp. Text wird wie
    // bei MENU_ONLY_HELICOPTERS mit onOff() kombiniert, daher ohne AN/AUS
    // im String selbst.
    MENU_ONLY_LOW_ALTITUDE,

    // Filter-Hinweis in der unteren Info-Zeile des Radarscreens: erscheint
    // IMMER (unabhaengig von aircraftCount/"Leerer Himmel", haengt sich an
    // die jeweils aktive Info-Zeile an - "Leerer Himmel" ODER "X Flugzeuge
    // - ..."), sobald mindestens ein Filter (Nur Helikopter/Nur
    // Niedrigflieger/Airline-Filter) aktiv ist - macht sichtbar, dass
    // Flugzeuge unsichtbar bleiben KOENNTEN, auch wenn gerade welche
    // sichtbar sind (Alex' Meldung: vorher verschwand der Hinweis, sobald
    // trotz aktivem Filter zufaellig ein Flugzeug sichtbar war). Das Wort
    // RADAR_FILTER_HINT_WORD ("Hinweis") wird ROT hervorgehoben, der Rest
    // (RADAR_FILTER_ACTIVE_PREFIX + Filternamen) in normaler Farbe -
    // radar_screen.cpp::drawInfoMarquee() zeichnet dafuer die Zeile in
    // farbigen Abschnitten statt als ein einzelner tft.print()-Aufruf.
    RADAR_FILTER_HINT_WORD,
    RADAR_FILTER_ACTIVE_PREFIX,
    RADAR_FILTER_NAME_HELICOPTERS,
    RADAR_FILTER_NAME_LOW_ALTITUDE,
    RADAR_FILTER_NAME_GROUND_HIDDEN,
    RADAR_FILTER_NAME_AIRLINE,

    // Menue-Umbau (Flugoptionen-Kategorie-Seite, siehe menu_screen.cpp):
    // Flugzeugliste/Beobachtungsliste wanderten in ein neues "Listen"-
    // Untermenue, die reinen Sichtbarkeitsfilter (Airline/Bodenfahrzeuge/
    // Helikopter/Niedrigflieger) in ein neues "Anzeigefilter"-Untermenue.
    // Das fruehere "Werkzeuge"-Untermenue (MENU_CATEGORY_TOOLS) wurde
    // wieder aufgeloest, da nach Entfernung des Beobachtungsalarm-Schalters
    // nur noch Standort-Presets uebrig blieb - dieser Punkt sitzt seitdem
    // direkt in der Flugoptionen-Hauptseite. Beide neuen Kategorie-Titel:
    MENU_CATEGORY_LISTS,
    MENU_CATEGORY_FILTERS,

    // Zeigt sich im OTA-Screen (menu_screen.cpp::runOtaUpdateScreen()),
    // wenn NetTask::pause() innerhalb ihres Timeouts nicht in einen sicher
    // pausierbaren Zustand kommt (siehe net_task.h/.cpp) - verhindert, dass
    // der OTA-Vorgang trotzdem startet und bei 0% haengen bleibt, weil eine
    // ADS-B-Anfrage noch aktiv war/ist.
    OTA_NETWORK_BUSY,

    // Squawk-Wachliste (siehe squawk_watchlist.h/.cpp,
    // squawk_watchlist_screen.cpp) - wie die Rufzeichen-Beobachtungsliste
    // (AircraftWatchlist), aber fuer benutzerdefinierte Squawk-Codes statt
    // Rufzeichen. Loest denselben Mode::WatchlistBlue-Alarm aus wie ein
    // Beobachtungslisten-Treffer (siehe radar_screen.cpp::
    // updateProximityAlert()) - kein eigener Alarm-Modus, da inhaltlich
    // dieselbe Bedeutung ("ein Flugzeug, das mich interessiert, ist da").
    // Notfall-Squawks (7500/7600/7700) bleiben unveraendert dem separaten,
    // fest codierten EmergencyRed-Mechanismus vorbehalten (siehe
    // isEmergencySquawk() in radar_screen.cpp) - diese Liste ist ein
    // zusaetzlicher, rein benutzerdefinierter Mechanismus, kein Ersatz.
    MENU_SQUAWK_WATCHLIST,
    SQUAWK_WATCH_TITLE,
    SQUAWK_WATCH_DESC1,
    SQUAWK_WATCH_DESC2,
    SQUAWK_WATCH_ADD,
    SQUAWK_WATCH_ADD_TITLE,
    SQUAWK_WATCH_EMPTY,
    SQUAWK_WATCH_INFO_TITLE,
    SQUAWK_WATCH_INFO_PARA1,
    SQUAWK_WATCH_INFO_PARA2,

    // Terminal-Stil-Boot-Sequenz, immer aktiv (kein Schalter), spielt vor
    // dem eigentlichen Splash-Screen ab (siehe SplashScreen::
    // playBootSequence() in splash_screen.cpp) - rein kosmetischer
    // Flavour-Text im Stil eines alten Radarsystems, keine echten
    // Statusmeldungen (die bestehenden SPLASH_*-Strings oben bleiben
    // unveraendert die tatsaechlichen Boot-Status-Anzeigen).
    BOOT_TITLE,
    BOOT_SEQ_1,
    BOOT_SEQ_2,
    BOOT_SEQ_3,
    BOOT_SEQ_4,
    BOOT_SEQ_5,
    BOOT_SEQ_6,

    // "Klassik-Radar" (System > Radar-Darstellung, siehe
    // SettingsStore::classicRadarEnabled()) - Kometenschweif-Sweep +
    // zusaetzliche Rasterspeichen alle 30 Grad, siehe radar_screen.cpp.
    MENU_CLASSIC_RADAR,

    // Kleine "?"-Info-Buttons rechts in den drei Schalter-Zeilen auf der
    // "Radar-Darstellung"-Seite (radar_theme_screen.cpp) - CRT-Phosphor/
    // Radar-Puls/Klassik-Radar, jeweils eigener kurzer Erklaertext ueber
    // MenuScreen::showInfoScreen(). RADAR_CLASSIC_INFO_BODY deckt bewusst ALLE Klassik-Radar-
    // Teileffekte ab (Kometenschweif, Rasterspeichen, Sonar-Ping,
    // Signal-Rauschen), nicht nur den Namen des Schalters.
    RADAR_THEME_CRT_INFO_TITLE,
    RADAR_THEME_CRT_INFO_BODY,
    RADAR_PULSE_INFO_TITLE,
    RADAR_PULSE_INFO_BODY,
    RADAR_CLASSIC_INFO_TITLE,
    RADAR_CLASSIC_INFO_BODY,

    // Vierter Schalter auf der "Radar-Darstellung"-Seite (System > Radar-
    // Darstellung, radar_theme_screen.cpp, SettingsStore::
    // militarySquawkDetectionEnabled(), AUS per Default) - markiert
    // Flugzeuge mit Squawk-Codes aus bekannten Militaer-/Behoerden-/
    // Sonderflug-Bereichen (siehe MILITARY_SQUAWK_RANGES in
    // radar_screen.cpp) mit einem oranger Ring, rein visuell, kein Alarm.
    // MILITARY_SQUAWK_INFO_BODY kommuniziert explizit die Best-Effort-Natur
    // (keine offizielle/vollstaendige/weltweit gueltige Quelle) - Alex'
    // ausdruecklicher Wunsch, damit das nicht als verlaessliche
    // Militaer-Erkennung missverstanden wird.
    MENU_MILITARY_SQUAWK,
    MILITARY_SQUAWK_INFO_TITLE,
    MILITARY_SQUAWK_INFO_BODY,

    // Manuelle SSID-Eingabe fuer versteckte/nicht ausgestrahlte WLAN-
    // Netzwerke (wifi_setup_screen.cpp) - zusaetzlicher Button auf der
    // Scan-Ergebnisliste, fuehrt zur selben QWERTY-Texttastatur, die sonst
    // fuer die Passwort-Eingabe genutzt wird (siehe activeTextBuf/
    // switchActiveText() dort). Erreichbar sowohl beim Ersteinrichtungs-
    // Assistenten als auch ueber "WLAN-Netzwerk hinzufuegen" in den
    // bestehenden WLAN-Einstellungen (WifiManageScreen ruft intern
    // WifiSetupScreen::run() auf, kein zweiter Eingabeweg noetig).
    WIFI_MANUAL_SSID,
    WIFI_ENTER_SSID_LABEL,
    WIFI_NEXT,

    // "Auto-Helligkeit" (Menue > System > Anzeige > Helligkeit, siehe
    // brightness_screen.cpp, SettingsStore::autoBrightnessEnabled(), AUS
    // per Default) - nutzt den eingebauten Lichtsensor (LDR an
    // Config::LDR_PIN) statt der manuellen Prozent-Einstellung, siehe
    // auto_brightness.h. AUTO_BRIGHTNESS_INFO_BODY weist explizit auf die
    // unkalibrierten ADC-Schwellwerte hin (siehe Config::
    // AUTO_BRIGHTNESS_ADC_MIN/MAX-Kommentar) - kein Hardware-Zugriff
    // meinerseits zur Verifikation/Kalibrierung moeglich.
    MENU_AUTO_BRIGHTNESS,
    AUTO_BRIGHTNESS_INFO_TITLE,
    AUTO_BRIGHTNESS_INFO_BODY,

    // Fuenfter Schalter auf der "Radar-Darstellung"-Seite (System > Radar-
    // Darstellung, radar_theme_screen.cpp, SettingsStore::
    // rainEffectEnabled(), AN per Default) - urspruenglich nur der
    // animierte Regen-Effekt (radar_screen.cpp), mittlerweile auf
    // "Wetter anzeigen" umbenannt und steuert ZUSAETZLICH den
    // Ruhebildschirm-Schneeeffekt (main.cpp::ScreensaverSnow) mit -
    // beide Effekte (Regen auf Radarscreen+Ruhebildschirm, Schnee NUR auf
    // dem Ruhebildschirm) haengen jetzt an genau diesem einen Schalter.
    // Die StringId-Namen (MENU_RAIN_EFFECT/RAIN_EFFECT_INFO_*) blieben
    // bewusst unveraendert (nur die Anzeigetexte wurden angepasst), um
    // keine Enum-Positionsverschiebung ueber alle 7 Sprachdateien
    // hinweg riskieren zu muessen. RAIN_EFFECT_INFO_BODY erklaert
    // weiterhin explizit, dass Regentropfen der TATSAECHLICHEN
    // Windrichtung folgen und das je nach Windrichtung wie "nach oben
    // regnen" aussehen kann (physikalisch korrekt, kein Fehler).
    MENU_RAIN_EFFECT,
    RAIN_EFFECT_INFO_TITLE,
    RAIN_EFFECT_INFO_BODY,

    // Optionale MQTT-Schnittstelle (mqtt_client.h/mqtt_screen.cpp) - AUS
    // per Default, Menue-Eintrag bei System > Werkzeuge (Page::
    // SystemTools, menu_screen.cpp), neben Kalibrierung/Web-Livekarte/
    // Sicherung & Reset.
    MENU_MQTT,
    MQTT_TITLE,
    MQTT_ENABLE,
    // BUGFIX (Alex' Auftrag, nach Live-Test: Eingabefeld lief bei langen
    // "Host:Port"-Werten visuell ueber) - vormals EIN kombiniertes
    // "Broker (Host:Port)"-Feld, jetzt getrennte Host-/Port-Felder (siehe
    // mqtt_screen.cpp). MQTT_BROKER_LABEL/_PROMPT dafuer umbenannt in
    // MQTT_HOST_LABEL/_PROMPT (gleiche Position im Array, nur neuer Name
    // + neuer Text), MQTT_PORT_LABEL/_PROMPT sind neu.
    MQTT_HOST_LABEL,
    MQTT_HOST_PROMPT,
    MQTT_USERNAME_LABEL,
    MQTT_USERNAME_PROMPT,
    MQTT_PASSWORD_LABEL,
    MQTT_PASSWORD_PROMPT,
    MQTT_NOT_SET,
    MQTT_INFO_TITLE,
    MQTT_INFO_BODY,
    MQTT_PORT_LABEL,
    MQTT_PORT_PROMPT,

    // Kurze Legenden-Zeile im Detail-Panel (drawDetailPanel(), letzte
    // Zeile - ersetzt dort den "Antippen zum Schliessen"-Hinweis, siehe
    // Kommentar dort) fuer als Militaer-/Behoerdenflug erkannte Flugzeuge
    // (isNotableCallsign()/isMilitaryGovSquawk(), gleicher Best-Effort-
    // Charakter wie MILITARY_SQUAWK_INFO_BODY) - Mini-Ring-Symbol in
    // TFT_ORANGE (wie der Marker-Ring auf dem Radar) plus dieser kurze
    // Text, im "Punkt + Beschriftung"-Legendenstil wie die bestehende
    // Hoehen-Legende.
    DETAIL_MILITARY_LEGEND,

    // Anflug-Erkennung (Best-Effort, rein geometrisch aus Live-Daten
    // abgeleitet, siehe aircraft_table.cpp::postFetchUpdate() und
    // Aircraft::approachLikely/approachEtaMin in aircraft.h) - teilt sich
    // dieselbe letzte Panel-Zeile mit DETAIL_MILITARY_LEGEND/
    // DETAIL_TAP_CLOSE (drawDetailPanel(), radar_screen.cpp): Prioritaet
    // Militaer-/Behoerden-Legende > Anflug-Hinweis > "Antippen zum
    // Schliessen", da fuer eine echte zwoelfte Zeile im 286px hohen Panel
    // kein Platz mehr ist (siehe Kommentar bei DETAIL_MILITARY_LEGEND
    // oben). Drei Teile statt einem einzigen Format-String, damit Distanz-
    // Code (dynamisch, kommt aus Weather::currentNearestAirport()) und
    // ETA-Minutenzahl (per snprintf %d eingefuegt, siehe drawDetailPanel())
    // dazwischen passen - Einheit "min" bleibt bewusst wie ueberall sonst
    // im Projekt (ft/min, km/h etc.) unuebersetzt, nur die umgebenden
    // Woerter werden uebersetzt. DETAIL_APPROACH_PREFIX endet mit einem
    // Leerzeichen (direkt gefolgt vom Flughafencode), DETAIL_APPROACH_ETA
    // beginnt/endet ebenfalls mit Leerzeichen (umschliesst die Zahl).
    DETAIL_APPROACH_PREFIX,
    DETAIL_APPROACH_ETA,
    DETAIL_APPROACH_SUFFIX,

    // Schalter auf der System-Seite (Page::System, menu_screen.cpp),
    // direkt unter dem "Nach Update suchen"-Button - steuert NUR das
    // LED-Blinken bei verfuegbarem Update (dreimal kurz Magenta, siehe
    // radar_screen.cpp), AN per Default. Der rote Punkt am Button selbst
    // bleibt bei AUS unveraendert bestehen (siehe SettingsStore::
    // updateLedSignalEnabled()).
    MENU_UPDATE_LED_SIGNAL,
    // Gemeinsamer "?"-Infoscreen fuer den kombinierten Update-Button
    // (Version/Update-Suche oben, LED-Schalter unten - EIN "?"-Button oben
    // rechts in der Ecke des Buttons statt zwei getrennter, siehe
    // Page::System) - deckt BEIDE Themen ab: UPDATE_CHECK_INFO_BODY
    // erklaert die Update-Suche selbst, UPDATE_LED_SIGNAL_INFO_BODY (siehe
    // unten) weiterhin den LED-Schalter, getrennt durch einen dezenten
    // Trennstrich (twoPartInfoScreen() in menu_screen.cpp).
    UPDATE_BUTTON_INFO_TITLE,
    UPDATE_CHECK_INFO_BODY,
    UPDATE_LED_SIGNAL_INFO_BODY,

    // Antippbare Hoehen-Farb-Legende am unteren Radarschirmrand (siehe
    // drawLegend()/handleTap() in radar_screen.cpp) - oeffnet einen
    // eigenen Vollbild-Info-Screen (showAltitudeLegendScreen()), der die
    // Legende nochmal groesser in Farbe zeigt (inkl. Bodenfahrzeug-
    // Quadrat, falls sichtbar) plus eine kurze Erklaerung, was die
    // Farben bedeuten. LEGEND_GROUND_VEHICLE (oben) wird fuer die
    // Bodenfahrzeug-Zeile dort wiederverwendet, kein eigener String noetig.
    LEGEND_INFO_TITLE,
    LEGEND_INFO_INTRO,

    // Gedimmtes 3h-Wettervorschau-Symbol in der oberen rechten Ecke
    // ausserhalb des Radarkreises (siehe drawForecastCorner()/tick() in
    // radar_screen.cpp) - erscheint NUR, wenn sich Weather::currentForecast()
    // von Weather::current() unterscheidet. Kurz gehalten, damit es in
    // jeder Sprache neben dem kleinen Symbol in die Ecke passt.
    FORECAST_CORNER_LABEL,

    // Neuer, eigener Info-Screen beim Antippen der 3h-Wettervorschau-Ecke
    // (radar_screen.cpp::showForecastTimelineInfo()) - zeigt einen kurzen
    // Stundenverlauf (jetzt/+3h/+6h/+9h, aus denselben bereits
    // abgefragten Open-Meteo-Daten wie die bestehende Kurzvorhersage,
    // keine zusaetzliche Netzwerkanfrage) plus Zusatzdetails (Wind,
    // Niederschlagswahrscheinlichkeit) zum aktuellen Zeitpunkt. Gleicher
    // visueller Stil wie showAltitudeLegendScreen() (Vollbild, kein
    // Boxed-Overlay), mit "OK"-Button zum Schliessen.
    WEATHER_FORECAST_INFO_TITLE,
    // Ersetzt die Uhrzeit-Spalte fuer den allerersten (aktuellen)
    // Zeitpunkt im Stundenverlauf - die uebrigen drei Spalten zeigen
    // stattdessen eine grobe, auf volle Stunden gerundete Uhrzeit
    // (z.B. "17:00", unuebersetzte Ziffern, kein eigener StringId noetig).
    WEATHER_FORECAST_INFO_NOW_LABEL,
    // Vorangestellt vor Windrichtung (Himmelsrichtungs-Kuerzel, siehe
    // compassLabel()) + -geschwindigkeit, z.B. "Wind: NE, 14 km/h".
    WEATHER_FORECAST_INFO_WIND_PREFIX,
    // Vorangestellt vor der Niederschlagswahrscheinlichkeit in Prozent
    // fuer die aktuelle Stunde, z.B. "Rain chance: 40%".
    WEATHER_FORECAST_INFO_PRECIP_PREFIX,
    // Angezeigt anstelle des Stundenverlaufs/der Zusatzdetails, solange
    // noch keine erfolgreiche Wetterabfrage vorliegt (z.B. kurz nach dem
    // Boot, bevor NTP-Zeit und erster Open-Meteo-Abruf durch sind).
    WEATHER_FORECAST_INFO_UNAVAILABLE,

    // Schalter im "Mode"-Menue (radar_theme_screen.cpp, dort wo bereits
    // Klassik-Radar/CRT-Phosphor/Radar-Puls/Regen-Effekt liegen) fuer die
    // neue Ereignis-Ecke unten rechts (Militaer/Squawk-Wachposten/
    // Watchlist/Airline-Filter, siehe radar_screen.cpp::
    // drawEventCorner()) - AN per Default. Betrifft NICHT den Update-
    // Indikator (andere Ecke, eigener, nicht abschaltbarer Mechanismus).
    MENU_EVENT_CORNER_OVERLAY,
    EVENT_CORNER_OVERLAY_INFO_TITLE,
    EVENT_CORNER_OVERLAY_INFO_BODY,

    // Zwei fehlende Eintraege in der antippbaren Hoehen-Farb-Legende
    // (showAltitudeLegendScreen() in radar_screen.cpp) ergaenzt - Militaer-/
    // Behoerden-Ring (oranger Kreis, siehe isNotable-Zweig in render()) und
    // Heavy-Flugzeug-Symbol (groessere Marker-Silhouette, siehe
    // drawTypedMarker()/heavy-Parameter) fehlten dort bisher komplett.
    LEGEND_MILITARY_GOV,
    LEGEND_HEAVY,

    // Menue-Umbau Radar-Darstellung: die drei einzelnen Farbschema-Buttons
    // (RADAR_THEME_GREEN/AMBER/BLUE oben) wurden durch einen einzelnen
    // "Farben"-Button ersetzt, der einen neuen Unterscreen mit ALLEN
    // Farboptionen oeffnet (jetzt fuenf statt drei, siehe
    // radar_theme_screen.cpp::runColorsScreen()) - RADAR_COLORS_BUTTON ist
    // das Button-Label im Hauptscreen, RADAR_COLORS_TITLE der Titel des
    // Unterscreens. RADAR_THEME_RED/PURPLE sind die beiden neuen
    // Farboptionen darin.
    RADAR_COLORS_BUTTON,
    RADAR_COLORS_TITLE,
    RADAR_THEME_RED,
    RADAR_THEME_PURPLE,

    // Neuer Menuepunkt unter System > Werkzeuge, der den bis dahin
    // verwaisten GitHub-QR-Screen (main.cpp::runGithubQrScreen(), frueher
    // ueber den inzwischen entfernten Header-Titel "Eiswolfs FR"
    // erreichbar) wieder zugaenglich macht.
    MENU_ABOUT,

    // Hinweis-Info-Screen (kleiner roter Punkt + "?"-Button an der
    // Flugbuch-Zeile, siehe menu_screen.cpp), der NUR erscheint, wenn die
    // 24h-Sicherheitsabschaltung das Flugbuch automatisch ausgeschaltet
    // hat (nicht bei bewusstem manuellem Ausschalten), siehe
    // SettingsStore::flightLogbookAutoOffTriggered().
    FLIGHT_LOGBOOK_AUTO_OFF_TITLE,
    FLIGHT_LOGBOOK_AUTO_OFF_BODY,

    // "Intelligenter" Naeherungsalarm (SettingsStore::
    // proximityAlertSmartMode(), siehe radar_screen.cpp::
    // updateProximityAlert()) - alternative Auswertungslogik zum
    // bestehenden einfachen Naeherungsalarm, waehlbar per Umschalter im
    // "LED-Alarme"-Untermenue (Page::FlightLed in menu_screen.cpp).
    MENU_PROXIMITY_ALERT_MODE,
    PROXIMITY_ALERT_MODE_SIMPLE,
    PROXIMITY_ALERT_MODE_SMART,
    PROXIMITY_SMART_INFO_TITLE,
    PROXIMITY_SMART_INFO_BODY,

    // "Ueberflug"-CPA-ETA (Closest Point of Approach, siehe aircraft.h::
    // cpaRelevant/cpaEtaMin, Berechnung in aircraft_table.cpp::
    // postFetchUpdate(), Anzeige an die Peilung/Distanz/Trend-Zeile in
    // drawDetailPanel() angehaengt) - "min"/"s" bleiben wie ueberall sonst
    // im Projekt unuebersetzt (siehe DETAIL_APPROACH_ETA-Kommentar oben),
    // nur Praefix ("Ueberflug in ~") und Suffix (" (ca.)") werden
    // uebersetzt. Der "(ca.)"-Zusatz ist Pflicht (Alex' Vorgabe) - das
    // Flugzeug kann seinen Kurs jederzeit aendern, die Formel extrapoliert
    // nur den aktuellen Bewegungsvektor.
    DETAIL_OVERFLIGHT_PREFIX,
    DETAIL_OVERFLIGHT_SUFFIX,

    // Proaktiver Hinweis-Screen (MenuScreen::showInfoScreen(), siehe
    // main.cpp::loop()/FlightLogbook::consumeAutoOffNotice()), der
    // automatisch aufpoppt, sobald die 24h-Sicherheitsabschaltung das
    // Flugbuch tatsaechlich abgeschaltet hat - deckt sowohl den Fall "greift
    // waehrend des laufenden Betriebs" als auch "Geraet war laenger als 24h
    // vom Strom getrennt, Zeitstempel war beim Booten schon abgelaufen" ab
    // (beide laufen ueber denselben checkAutoOff()-Codepfad in
    // flight_logbook.cpp). Bewusst EIGENE, kuerzere Strings statt
    // Wiederverwendung von FLIGHT_LOGBOOK_AUTO_OFF_TITLE/_BODY oben - jener
    // Text verweist auf einen Schalter "oben" im Menue-Kontext, was in
    // diesem eigenstaendigen Popup (kann von JEDEM Screen aus aufploppen)
    // keinen Sinn ergeben wuerde.
    FLIGHT_LOGBOOK_AUTO_OFF_POPUP_TITLE,
    FLIGHT_LOGBOOK_AUTO_OFF_POPUP_BODY,

    // "First Seen"/"Seen For" im Detail-Panel (aircraft.h::firstSeenMs,
    // haengt an dieselbe Peilung/Distanz/Trend/CPA-Zeile an wie oben, siehe
    // drawDetailPanel()) - rein session-lokal (RAM, kein SD-/Logbuch-
    // Zugriff). "Erstmals gesehen" und "Sichtbar seit" sind bewusst als
    // klar unterscheidbare Saetze formuliert (nicht mehr zwei fast
    // gleich aussehende "Label: HH:MM:SS"-Paare) - eine echte Uhrzeit vs.
    // eine Dauer sehen sich sonst zum Verwechseln aehnlich.
    // DETAIL_FIRST_SEEN_PREFIX + HH:MM:SS-Uhrzeit + DETAIL_FIRST_SEEN_SUFFIX
    // ergeben zusammen einen vollstaendigen Satz (z.B. Deutsch "Erstmals
    // gesehen um 16:40:25 Uhr") - SUFFIX ist in den meisten Sprachen
    // bewusst leer, nur wo ein nachgestelltes Wort wie "Uhr" natuerlich
    // klingt (siehe jeweilige i18n_XX.h) wird es gefuellt, nie woertlich
    // durchuebersetzt. DETAIL_SEEN_FOR_PREFIX endet mit einem Leerzeichen,
    // direkt gefolgt von einer beschrifteten Dauer ("Xmin Ys" bzw. bei
    // ueber einer Stunde "Xh Ymin Zs") - gleiches "min"/"s"-bleibt-
    // unuebersetzt-Muster wie bei DETAIL_OVERFLIGHT_PREFIX/SUFFIX oben,
    // siehe formatDurationLabeled() in radar_screen.cpp.
    DETAIL_FIRST_SEEN_PREFIX,
    DETAIL_FIRST_SEEN_SUFFIX,
    DETAIL_SEEN_FOR_PREFIX,

    // "Previously Seen" (echter Logbuch-Abgleich, siehe previously_seen.h/
    // flight_logbook.h::countPreviousSightings()) - haengt ebenfalls an die
    // Peilung/Distanz/Trend/CPA/First-Seen-Zeile in drawDetailPanel() an.
    // Der SD-Kartenscan laeuft asynchron im Hintergrund (Core 0/NetTask,
    // exakt nach dem AircraftDetails::request()/get()-Muster) - waehrenddessen
    // zeigt DETAIL_PREVIOUSLY_SEEN_LOADING einen "wird geprueft..."-Hinweis
    // (analog zum bestehenden "laedt..."-Zustand bei Modell/Route). Danach:
    // DETAIL_PREVIOUSLY_SEEN_PREFIX + Anzahl + "x" (bewusst unuebersetztes,
    // international verstaendliches Multiplikator-Kuerzel) +
    // DETAIL_PREVIOUSLY_SEEN_MIDDLE + Datum im festen "DD.MM."-Format (siehe
    // drawDetailPanel(), Jahr fuer "zuletzt gesehen" nicht relevant). Bei
    // einem komplett neuen Flugzeug (keine fruehere Sichtung) wird dieser
    // gesamte Teil der Zeile einfach weggelassen.
    DETAIL_PREVIOUSLY_SEEN_LOADING,
    DETAIL_PREVIOUSLY_SEEN_PREFIX,
    DETAIL_PREVIOUSLY_SEEN_MIDDLE,

    // "Peak Traffic" (Tages-Hoechstwert gleichzeitig sichtbarer Flugzeuge,
    // siehe flight_logbook.h::updatePeakTraffic()/todayPeakTraffic()) - im
    // 7-Tage-Verlauf-Screen (stats_history_screen.cpp) angezeigt. Aufbau:
    // PEAK_TRAFFIC_PREFIX + Anzahl + PEAK_TRAFFIC_UNIT + (PEAK_TRAFFIC_AT_TIME
    // + "HH:MM", NUR wenn die Uhrzeit beim Erreichen des Hoechstwerts schon
    // NTP-synchronisiert war - siehe PeakTraffic::hasTime). Bei count==0
    // (heute noch kein Wert ermittelt) wird die gesamte Zeile weggelassen.
    PEAK_TRAFFIC_PREFIX,
    PEAK_TRAFFIC_UNIT,
    PEAK_TRAFFIC_AT_TIME,

    // Wird an das Ende des scrollenden "Naechster Flughafen"-Marquee-Texts
    // auf dem Standort-Presets-Screen angehaengt (location_presets_screen.cpp),
    // damit beim Durchlaufen sichtbar wird, dass ein Tap auf die Zeile den
    // Flughafen als neuen Preset uebernimmt.
    LOCATION_NEAREST_AIRPORT_TAP_HINT,

    // Countdown bis zur 24h-Sicherheitsabschaltung des Flugbuchs (siehe
    // FlightLogbook::secondsUntilAutoOff()), als zweite Zeile direkt unter
    // dem Flugbuch-Ein/Aus-Button, NUR solange das Flugbuch an ist. Aufbau:
    // FLIGHT_LOGBOOK_COUNTDOWN_PREFIX + "18h 42min" bzw. nur "34min" unter
    // einer Stunde (die Einheiten "h"/"min" selbst bleiben bewusst
    // unuebersetzt, gleiches Prinzip wie bei der Ueberflug-ETA in
    // radar_screen.cpp).
    FLIGHT_LOGBOOK_COUNTDOWN_PREFIX,

    // "Smart Aircraft Recognition" - einfaches Zeitmuster (Uhrzeit-Bereich +
    // Hoehen-Bereich der bisherigen Sichtungen laut Logbuch, siehe
    // FlightLogbook::PreviousSighting::hasPattern), an dieselbe Detail-
    // Panel-Zeile wie DETAIL_PREVIOUSLY_SEEN_* angehaengt, NUR wenn
    // mindestens 3 fruehere Sichtungen vorliegen. Aufbau:
    // DETAIL_TYPICAL_PATTERN_PREFIX + "07-09h, 2000-8000ft" (Einheiten "h"/
    // "ft" bewusst unuebersetzt, gleiches Prinzip wie ueberall sonst in der
    // App).
    DETAIL_TYPICAL_PATTERN_PREFIX,

    // "Live Traffic Dashboard" (Feature 9) - kompakte Zusammenfassung des
    // aktuellen Verkehrs, reine Aggregation der bereits vorhandenen
    // AircraftTable (live_traffic_screen.cpp), kein zusaetzlicher
    // Netzwerk-/SD-Zugriff. MENU_LIVE_TRAFFIC dient sowohl als Menue-
    // Button-Label als auch als Bildschirm-Titel (identischer Text an
    // beiden Stellen verwendet, spart eine zusaetzliche *_TITLE-ID). Die
    // vier *_PREFIX-IDs fuer die Extremwerte werden zur Laufzeit per
    // tft.textWidth() geprueft (siehe printFittingLine() in
    // live_traffic_screen.cpp) - laengere Uebersetzungen sind hier bewusst
    // NICHT auf eine feste Zeichenzahl zusammengekuerzt, da der Fallback-
    // Mechanismus (Einheit weglassen, notfalls hart kuerzen) das ohnehin
    // in jeder Sprache sicher innerhalb der Bildschirmbreite haelt.
    MENU_LIVE_TRAFFIC,
    LIVE_TRAFFIC_TOTAL_PREFIX,
    LIVE_TRAFFIC_TYPE_AIRLINER,
    LIVE_TRAFFIC_TYPE_PRIVATE_JET,
    LIVE_TRAFFIC_TYPE_TURBOPROP,
    LIVE_TRAFFIC_TYPE_UNKNOWN,
    LIVE_TRAFFIC_NEAREST_PREFIX,
    LIVE_TRAFFIC_HIGHEST_PREFIX,
    LIVE_TRAFFIC_LOWEST_PREFIX,
    LIVE_TRAFFIC_FASTEST_PREFIX,

    // Feature 5 "ADS-B-Verbindungsqualitaet-Uebersicht"
    // (connection_status_screen.cpp) - reine Diagnose-Anzeige, liest nur
    // bereits vorhandene Werte (AircraftTable::validCount()/
    // msSinceLastSuccessfulFetch()/lastFetchOutcome()), kein neuer
    // Netzwerk-Zugriff. MENU_CONNECTION_STATUS dient wieder sowohl als
    // Menue-Label als auch als Bildschirm-Titel (gleiches Prinzip wie
    // MENU_LIVE_TRAFFIC).
    MENU_CONNECTION_STATUS,
    CONNECTION_STATUS_TRACKED_PREFIX,
    CONNECTION_STATUS_LAST_FETCH_PREFIX,
    CONNECTION_STATUS_RESULT_PREFIX,
    CONNECTION_STATUS_RESULT_SUCCESS,
    CONNECTION_STATUS_RESULT_TIMEOUT,
    CONNECTION_STATUS_RESULT_ERROR_PREFIX,
    CONNECTION_STATUS_RESULT_NONE,
    CONNECTION_STATUS_QUALITY_PREFIX,
    CONNECTION_STATUS_QUALITY_GOOD,
    CONNECTION_STATUS_QUALITY_FAIR,
    CONNECTION_STATUS_QUALITY_POOR,

    // Detail-Panel: Hoehenwinkel (rein aus a.altBaroFt/a.distanceKm
    // berechnet, siehe radar_screen.cpp), haengt an die bestehende Peil-
    // Zeile an ("327° NW · 21° hoch") - kurzes Wort, kein ganzer Satz,
    // wegen des ohnehin schon vollen Detail-Panels.
    DETAIL_ELEVATION_SUFFIX,
    // Detail-Panel: "Flugzeug-Steckbrief" (kuerzeste je gemessene Distanz/
    // hoechste je gemessene Geschwindigkeit ueber alle Logbuch-Eintraege
    // dieses Flugzeugs, siehe FlightLogbook::countPreviousSightings()) -
    // haengt an die bestehende hasPattern-Zeile an. Bewusst kurze
    // Abkuerzungen ("Min"/"Max"), gleiches Prinzip wie "Dist:"/"Hdg:".
    DETAIL_MIN_DIST_PREFIX,
    DETAIL_MAX_SPEED_PREFIX,

    // SD-Karte-fehlt-Bildschirm (main.cpp::haltWithSdRequiredScreen()) -
    // zusaetzlicher Troubleshooting-Hinweis (haeufigste zwei Ursachen laut
    // Facebook-Rueckmeldungen: falsches Formatierungstool des Betriebs-
    // systems erzeugt eine Partitionstabelle, die die einfache Arduino-SD-
    // Bibliothek nicht lesen kann, sowie inkompatible/nicht vertrauens-
    // wuerdige Karten). Wird ueber den projektweiten layoutWrapped()-
    // Mechanismus gerendert, nicht als feste Zeile - siehe dort.
    SD_REQUIRED_TROUBLESHOOTING,

    // Live-Radar-WebUI (web_export_server.cpp) - war bisher komplett hart
    // auf Englisch codiert, laeuft aber als normaler C++-Code auf dem
    // Geraet und kann daher genau wie jeder andere Screen I18n::t()
    // aufrufen (serverseitig zum Zeitpunkt des Seitenaufbaus aufgeloest -
    // ein Sprachwechsel am Geraet wird erst beim naechsten Laden der Seite
    // sichtbar, genau wie beim bestehenden Einheiten-Flag). Bereits
    // vorhandene, inhaltlich passende StringIds (DETAIL_*, WEATHER_*,
    // AIRLINE_FILTER_*, WATCHLIST_*, AIRCRAFT_LIST_SORT_CALLSIGN,
    // LOGFILES_EMPTY, RADAR_AIRCRAFT_COUNT_*) werden dafuer 1:1
    // wiederverwendet, siehe dortige Einsatzstellen - diese WEB_*-Gruppe
    // deckt nur die verbleibenden, rein webseiten-eigenen Texte ab, fuer
    // die es kein Geraete-Aequivalent gibt.
    WEB_CLOSE,
    // Steht vor dem FlightAware-Link, das "-> " kommt als fester,
    // nicht uebersetzter Pfeil dahinter (siehe web_export_server.cpp).
    WEB_TRACK_LINK,
    WEB_OPENING_PLEASE_WAIT,
    WEB_CHECKING,
    WEB_CONNECTED,
    WEB_NO_CONNECTION,
    WEB_WAITING_FIRST_UPDATE,
    WEB_UPDATED_JUST_NOW,
    // WEB_UPDATED_PREFIX + Sekundenzahl + WEB_SECONDS_AGO_SUFFIX (Zahl+"s"
    // bleibt wie ueberall sonst im Projekt unuebersetzt, siehe
    // DETAIL_OVERFLIGHT_*-Kommentar weiter oben) fuer den Fall, dass die
    // letzte Aktualisierung laenger als 1s zurueckliegt.
    WEB_UPDATED_PREFIX,
    WEB_SECONDS_AGO_SUFFIX,
    WEB_CONNECTION_LOST,
    // Zwischen Flugzeuganzahl (RADAR_AIRCRAFT_COUNT_SINGULAR/_PLURAL_SUFFIX,
    // wiederverwendet) und der Reichweite in der Statuszeile.
    WEB_STATUS_RANGE_PREFIX,
    WEB_WATCHLIST_MATCH,
    WEB_PWA_HINT_IOS,
    WEB_PWA_HINT_OTHER,
    // Arrow ("->") kommt fest/unuebersetzt dahinter, wie bei WEB_TRACK_LINK.
    WEB_MANAGE_LISTS_LINK,
    WEB_LOGBOOK_HEADING,
    WEB_DELETING,
    WEB_PREPARING,
    WEB_SEARCH_PLACEHOLDER,
    WEB_DOWNLOAD_CSV_LINK,
    WEB_DATE_HEADER,
    WEB_AIRCRAFT_HEADER,
    WEB_DOWNLOAD,
    WEB_DELETE,
    WEB_REMOVE,
    WEB_AIRLINE_FILTER_EMPTY,
    WEB_ICAO_PREFIX_HEADER,
    WEB_BACK_TO_LOGBOOK,
    WEB_ICAO_PLACEHOLDER,
    WEB_CALLSIGN_PLACEHOLDER,
    // Registrierungs-Praefix im Flugzeug-Popup (kein Geraete-Aequivalent -
    // DETAIL_TYPE gibt es schon fuers Typcode-Label direkt daneben, wird
    // wiederverwendet, siehe web_export_server.cpp).
    WEB_REG_PREFIX,
    WEB_LIVE_RADAR_HEADING,
    // Tooltip des Leaflet-Standort-Markers in der Kartenansicht.
    WEB_HOME_TOOLTIP,

    // Neuer Toggle auf dem LED-Alerts-Screen (Menu > Flight Options > LED
    // Alerts) - schaltet den Web-Alarmton bei Watchlist-/Notfall-Treffern
    // auf der Live-Radar-Webseite ein/aus (Alex' Wunsch: der CYD selbst hat
    // keinen brauchbaren Lautsprecher, der Ton laeuft stattdessen per Web
    // Audio API im Browser jedes Betrachters, siehe web_export_server.cpp).
    MENU_WEB_AUDIO_ALERT,
    WEB_AUDIO_ALERT_INFO_TITLE,
    WEB_AUDIO_ALERT_INFO_BODY,
    // Tooltip-Titel des Lautsprecher-Icons auf der Live-Radar-Webseite
    // (appendRadarSection()) - Mute-Zustand ist rein lokal pro Browser.
    WEB_AUDIO_ICON_ON_TITLE,
    WEB_AUDIO_ICON_MUTED_TITLE,

    // Wind-Zeile im Wetter-Info-Popup (Geraet: main.cpp::showWeatherInfo(),
    // WebUI: web_export_server.cpp) - Praefix "Wind: " wird bewusst NICHT
    // neu angelegt, sondern die bereits bestehende
    // WEATHER_FORECAST_INFO_WIND_PREFIX wiederverwendet (identischer Text,
    // andere Quelle: METAR statt Open-Meteo current_weather). Diese beiden
    // hier decken die Sonderfaelle ab, die reine Gradzahl+Kompass-Kuerzel
    // nicht abdecken koennen (siehe Weather::ParsedWind in weather.h).
    WEATHER_WIND_CALM,
    WEATHER_WIND_VARIABLE,

    // Neuer 7. Kaestchen-Eintrag im Radar-Darstellung-Screen (Menue >
    // System > Anzeige > Radar-Darstellung, radar_theme_screen.cpp) -
    // schaltet den Weltkarten-Punktraster-Hintergrund unter dem Radarkreis
    // (radar_screen.cpp::drawWorldMap()) an/aus, gleiches Namensmuster wie
    // RADAR_THEME_CRT/_INFO_TITLE/_INFO_BODY.
    RADAR_THEME_WORLD_MAP,
    RADAR_THEME_WORLD_MAP_INFO_TITLE,
    RADAR_THEME_WORLD_MAP_INFO_BODY,

    // Bidirektionaler Airline-Filter (airline_filter_screen.cpp,
    // web_export_server.cpp /lists-Seite) - Modus-Umschalter-Labels,
    // Info-Text dazu, sowie die Beschreibung fuer den neuen "Nur
    // anzeigen"-Modus (der bestehende "Ausblenden"-Modus behaelt seine
    // bisherige AIRLINE_FILTER_DESC1/DESC2-Beschreibung unveraendert).
    AIRLINE_FILTER_MODE_HIDE,
    AIRLINE_FILTER_MODE_SHOW_ONLY,
    AIRLINE_FILTER_MODE_INFO_TITLE,
    AIRLINE_FILTER_MODE_INFO_BODY,
    AIRLINE_FILTER_DESC_SHOWONLY,

    // System-Status/Diagnose-Screen (Menue > System > Werkzeuge, neben
    // "Ueber" einsortiert) - system_status_screen.cpp. Reine Anzeige
    // (WLAN-Signal, freier Heap, groesster freier Speicherblock, Dauer des
    // letzten ADS-B-Abrufs), live aktualisiert waehrend der Screen offen
    // ist. Info-Button erklaert kurz, was "groesster freier
    // Speicherblock" bedeutet (Alex' Wunsch: dieser Wert war in der
    // Vergangenheit mehrfach die eigentliche Ursache fuer Bugs, waehrend
    // der einfache "freier Heap"-Wert dabei unauffaellig blieb).
    MENU_SYSTEM_STATUS,
    SYSTEM_STATUS_TITLE,
    SYSTEM_STATUS_WIFI_PREFIX,
    SYSTEM_STATUS_FREE_HEAP_PREFIX,
    SYSTEM_STATUS_MAX_ALLOC_PREFIX,
    SYSTEM_STATUS_FETCH_DURATION_PREFIX,
    SYSTEM_STATUS_INFO_TITLE,
    SYSTEM_STATUS_INFO_BODY,

    // Optionale ntfy.sh-Push-Benachrichtigung (Menue > System > Werkzeuge >
    // "ntfy.sh Push", ntfy_push_screen.cpp/ntfy_push.h) bei Notfall-Squawk
    // oder Watchlist-Treffer - wiederverwendet dieselbe Erkennung wie die
    // bestehenden LED-Alerts (radar_screen.cpp::updateProximityAlert()).
    // MSG_EMERGENCY_PREFIX/MSG_WATCHLIST_PREFIX/TEST_MESSAGE sind der
    // eigentliche, an ntfy.sh gesendete Benachrichtigungstext (nicht nur
    // UI-Beschriftung).
    MENU_NTFY_PUSH,
    NTFY_PUSH_TITLE,
    NTFY_PUSH_ENABLE,
    NTFY_PUSH_TOPIC_LABEL,
    NTFY_PUSH_TOPIC_PROMPT,
    NTFY_PUSH_TEST_BUTTON,
    NTFY_PUSH_TEST_SENT,
    NTFY_PUSH_INFO_TITLE,
    NTFY_PUSH_INFO_BODY,
    NTFY_PUSH_MSG_EMERGENCY_PREFIX,
    NTFY_PUSH_MSG_WATCHLIST_PREFIX,
    NTFY_PUSH_TEST_MESSAGE,

    // Sitzungsstatistik-Screen (Menue > Flugoptionen > Statistik & Logbuch,
    // neben "Flugbuch" einsortiert, session_stats_screen.cpp/
    // session_stats.h) - reine In-RAM-Werte seit dem letzten Neustart,
    // NICHT persistiert (anders als das bestehende, SD-gestuetzte
    // "Statistiken"). SINCE_BOOT_NOTE macht das auf dem Screen selbst klar,
    // damit niemand nach einem Reboot verwirrt ist, warum die Zahlen wieder
    // bei null anfangen. NO_DATA ist der gemeinsame Platzhalter fuer alle
    // vier optionalen Werte, solange noch kein einziges Flugzeug erfasst
    // wurde.
    MENU_SESSION_STATS,
    SESSION_STATS_TITLE,
    SESSION_STATS_SINCE_BOOT_NOTE,
    SESSION_STATS_UNIQUE_AIRCRAFT_PREFIX,
    SESSION_STATS_CLOSEST_PREFIX,
    SESSION_STATS_MAX_SPEED_PREFIX,
    SESSION_STATS_MAX_ALT_PREFIX,
    SESSION_STATS_TOP_TYPE_PREFIX,
    SESSION_STATS_NO_DATA,

    // Flugphasen-Erkennung im Detail-Panel (radar_screen.cpp::
    // computeFlightPhase()/drawDetailPanel(), Alex' Wunsch) - haengt aus
    // Platzgruenden (Panel randvoll, siehe dortiger Kommentar) an die
    // bestehende Steig-/Sinkflug-Zeile an, KEINE eigene neue Panel-Zeile.
    // Nur dieses Label wird uebersetzt ("Phase:"/"Flugphase:" etc.) - die
    // Phasennamen selbst (TAKEOFF/CLIMB/CRUISE/...) bleiben in allen
    // Sprachen als englisches Luftfahrt-Fachvokabular stehen, siehe
    // flightPhaseLabel() in radar_screen.cpp.
    DETAIL_PHASE_PREFIX,

    // ADS-B-Datenqualitaet im Detail-Panel (radar_screen.cpp::
    // computeDataQuality()/drawDetailPanel(), Alex' Wunsch) - haengt aus
    // Platzgruenden an die bestehende Hoehen-Zeile an. Nur dieses Label
    // wird uebersetzt - "GOOD"/"PARTIAL" bleiben in allen Sprachen als
    // feststehendes Fachvokabular stehen, siehe dataQualityLabel() in
    // radar_screen.cpp.
    DETAIL_DATA_QUALITY_PREFIX,

    // Kombinierte Peilung+Hoehenwinkel-Kurzanzeige im Detail-Panel
    // (radar_screen.cpp::drawDetailPanel(), Alex' Wunsch), z.B.
    // "Look: NE 21°" - ersetzt die vorherige, laengere "Bearing: 45° NE -
    // 21° up"-Formatierung DERSELBEN beiden bereits vorhandenen Werte
    // (Himmelsrichtung/compassLabel() und Hoehenwinkel/elevDeg), keine
    // neue Berechnung. Ersetzt DETAIL_BEARING_PREFIX/
    // DETAIL_ELEVATION_SUFFIX an dieser Stelle (beide StringIds bleiben
    // aus Kompatibilitaetsgruenden bestehen, um nicht alle nachfolgenden
    // Indizes in allen 8 Sprachdateien verschieben zu muessen, werden ab
    // sofort aber nicht mehr verwendet).
    DETAIL_LOOK_PREFIX,

    // Flugzeugtyp-Wachliste (type_watchlist.h/type_watchlist_screen.cpp,
    // Alex' Wunsch) - spiegelt 1:1 die bestehende Rufzeichen-Wachliste
    // (WATCHLIST_*) und die Squawk-Wachliste (SQUAWK_WATCH_*), nur fuer
    // Flugzeugtyp-Codes (z.B. "A380", "B747", "C17") statt Rufzeichen/
    // Squawk-Codes. Loest ueber WatchlistAlert::isHit() denselben Alarm
    // aus wie die beiden anderen Listen.
    MENU_TYPE_WATCHLIST,
    TYPE_WATCH_TITLE,
    TYPE_WATCH_DESC1,
    TYPE_WATCH_DESC2,
    TYPE_WATCH_ADD,
    TYPE_WATCH_ADD_TITLE,
    TYPE_WATCH_EMPTY,
    TYPE_WATCH_INFO_TITLE,
    TYPE_WATCH_INFO_PARA1,
    TYPE_WATCH_INFO_PARA2,

    // Herkunftsland aus dem ICAO-24-Bit-Hex-Code (hex_country.h,
    // radar_screen.cpp::drawDetailPanel(), Alex' Wunsch) - haengt aus
    // Platzgruenden an die bestehende Typ-Zeile an, KEINE eigene neue
    // Panel-Zeile. Der Laendername selbst (z.B. "Germany") kommt direkt
    // aus der Tabelle in hex_country.cpp, nur dieses Label wird uebersetzt.
    DETAIL_COUNTRY_PREFIX,

    // Titel fuer den vollwertigen "Geraet startet fuers Update neu"-
    // Statusbildschirm (menu_screen.cpp::runOtaUpdateScreen()/
    // runPendingOtaInstall(), Alex' Meldung: der vorherige kleine
    // Einzeiler wirkte gequetscht) - wird zusammen mit dem bereits
    // bestehenden OTA_RESTARTING als Titel+Text ueber
    // drawOtaSuccessMessage() angezeigt.
    OTA_RESTART_TITLE,

    // "Follow-Me Modus" (Menue > System > Anzeige > Radar-Darstellung,
    // radar_theme_screen.cpp, AUS per Default) - fuer mobile Nutzung mit
    // GPS-Modul: dreht das Radarbild auf die aktuelle Fahrtrichtung statt
    // fest auf Norden und zoomt bei hoeherer Geschwindigkeit automatisch
    // weiter heraus. Die eigentliche Live-Zentrierung auf die GPS-Position
    // passiert unabhaengig davon bereits ueber "Automatisch"-Standort + GPS
    // (LocationManager::getHomeLocation()). Gleiches Namensmuster wie
    // MENU_MILITARY_SQUAWK/MILITARY_SQUAWK_INFO_TITLE/_INFO_BODY oben.
    MENU_FOLLOW_ME_MODE,
    FOLLOW_ME_MODE_INFO_TITLE,
    FOLLOW_ME_MODE_INFO_BODY,

    // "Performance-Auto-Tuning" (Menue > System > Anzeige > Radar-
    // Darstellung, radar_theme_screen.cpp, AN per Default) - siehe
    // PerfTuner (perf_tuner.h/.cpp) und SettingsStore::
    // perfAutoTuningEnabled(). Gleiches Namensmuster wie
    // MENU_FOLLOW_ME_MODE/FOLLOW_ME_MODE_INFO_TITLE/_INFO_BODY oben.
    MENU_PERF_AUTO_TUNING,
    PERF_AUTO_TUNING_INFO_TITLE,
    PERF_AUTO_TUNING_INFO_BODY,

    // Zusaetzliche Zeile im System-Status-Screen (system_status_screen.cpp) -
    // zeigt die aktuelle PerfTuner-Stufe an (SYSTEM_STATUS_PERF_NORMAL bei
    // Stufe 0, sonst SYSTEM_STATUS_PERF_REDUCED mit eingesetzter Stufenzahl
    // ueber snprintf, "%d" Platzhalter MUSS in jeder Uebersetzung enthalten
    // bleiben).
    SYSTEM_STATUS_PERF_PREFIX,
    SYSTEM_STATUS_PERF_NORMAL,
    SYSTEM_STATUS_PERF_REDUCED,


    // Zwei neue Anzeigen auf dem Live-Traffic-Screen (Alex' Auftrag,
    // live_traffic_screen.cpp) - Verkehrsrichtung (8-Sektoren-Aufschluesse-
    // lung nach Aircraft::headingDeg, gefolgt von einer kompakten Haupt-
    // flussrichtungs-Zeile, z.B. "SW -> NE") und Hoehenverteilung (dieselben
    // drei Bereiche wie die Hoehen-Farblegende). Nutzen zusaetzlich die
    // bereits bestehenden COMPASS_N..COMPASS_NW fuer die 8 Richtungs-Chips
    // selbst - hier nur die drei neuen Kopf-/Praefix-Texte.
    LIVE_TRAFFIC_DIRECTION_HEADER,
    LIVE_TRAFFIC_DOMINANT_PREFIX,
    LIVE_TRAFFIC_ALTITUDE_HEADER,

    // "Anflug-Alarm" fuer bereits per Watchlist (Rufzeichen/Squawk/Typ)
    // erkannte Flugzeuge (Alex' Wunsch) - eigener ntfy.sh-Push, sobald ein
    // beobachtetes Flugzeug NEU in die Anflugphase wechselt (FlightPhase::
    // Approach/::Landing, radar_screen.cpp::computeFlightPhase(), bereits
    // bestehende Erkennung). Eigener Schalter auf dem ntfy.sh-Push-Screen
    // (ntfy_push_screen.cpp), analog zum bestehenden Flight-Stories-
    // Schalter dort.
    NTFY_APPROACH_ALERT_LABEL,
    NTFY_APPROACH_ALERT_INFO_TITLE,
    NTFY_APPROACH_ALERT_INFO_BODY,

    // Die eigentlichen ntfy-Push-NACHRICHTENTEXTE fuer Flight Stories und
    // den Anflug-Alarm (radar_screen.cpp::updateProximityAlert()) - vorher
    // fest auf Englisch einprogrammiert, jetzt wie Notfall/Watchlist oben
    // (NTFY_PUSH_MSG_EMERGENCY_PREFIX/_WATCHLIST_PREFIX) sprachabhaengig
    // ueber I18n::t(). ALLE Platzhalter sind "%s" (Callsign/Hex, sowie bei
    // Militaer/Hubschrauber/Tiefflug ein bereits fertig formatierter
    // Distanz-/Hoehen-Textbaustein MIT Einheit, z.B. "42km"/"23nm" bzw.
    // "9144m"/"30000ft" - je nach Metrisch/Imperial-Einstellung, siehe
    // LocationManager::useMetricUnits() in radar_screen.cpp) - MUESSEN in
    // JEDER Uebersetzung in der GLEICHEN Reihenfolge (erst Name, dann
    // Distanz/Hoehe) enthalten bleiben, da hier bewusst keine positionellen
    // %1$s/%2$s-Spezifizierer verwendet werden. Der Feature-Name "Flight
    // Stories" selbst bleibt bewusst Englisch (Alex' Vorgabe) - nur diese
    // vier Ereignistexte werden uebersetzt.
    NTFY_FLIGHT_STORY_MILITARY_FMT,
    NTFY_FLIGHT_STORY_HELICOPTER_FMT,
    NTFY_FLIGHT_STORY_LOWALT_FMT,
    NTFY_APPROACH_ALERT_MSG_FMT,

    // Vierte Watchlist-Art (Alex' Wunsch): Route (Start-/Zielflughafen ICAO,
    // beide optional) - route_watchlist.h/.cpp, route_watchlist_screen.cpp.
    // Gleiches Namensmuster wie TYPE_WATCH_* oben (Menue > Flugoptionen >
    // Listen). MENU_ROUTE_WATCHLIST ist der Menue-Button-Text, alle
    // weiteren fuer den eigenen Screen.
    MENU_ROUTE_WATCHLIST,
    ROUTE_WATCH_TITLE,
    ROUTE_WATCH_DESC1,
    ROUTE_WATCH_DESC2,
    ROUTE_WATCH_ADD,
    ROUTE_WATCH_ADD_ORIGIN_TITLE,
    ROUTE_WATCH_ADD_DEST_TITLE,
    ROUTE_WATCH_SKIP,
    ROUTE_WATCH_EMPTY,
    // Eigener Ein/Aus-Schalter (anders als die anderen drei Listen, die
    // keinen haben) - die Route erfordert einen Hintergrund-HTTPS-Lookup
    // pro Flugzeug statt direkt im ADS-B-Signal zu stecken, siehe
    // route_watchlist.h. AUS per Default.
    ROUTE_WATCH_ENABLE_LABEL,
    ROUTE_WATCH_ENABLE_INFO_TITLE,
    ROUTE_WATCH_ENABLE_INFO_BODY,
    ROUTE_WATCH_INFO_TITLE,
    ROUTE_WATCH_INFO_PARA1,
    ROUTE_WATCH_INFO_PARA2,

    // Neuer Anzeigefilter "Nur Interessantes" (Alex' Wunsch, Menue >
    // Flugoptionen > Anzeigefilter, gleiche Stelle wie MENU_ONLY_HELICOPTERS/
    // MENU_ONLY_LOW_ALTITUDE) - kombiniert AUSSCHLIESSLICH bereits
    // bestehende Erkennungen per ODER (radar_screen.cpp::
    // isInterestingAircraft()): Militaer-/Behoerdenflug, Notfall-Squawk,
    // Treffer auf einer der vier Watchlists, oder "Heavy" (ADS-B-Emitter-
    // Kategorie "A5", bereits bestehende isHeavyCategory()). Text wird wie
    // bei den Geschwistern mit onOff() kombiniert, daher ohne AN/AUS im
    // String selbst. Bekommt (anders als die beiden Geschwister) einen
    // eigenen "?"-Info-Button, da "interessant" mehrere kombinierte
    // Kriterien zusammenfasst, die kurz erklaert werden sollten (CLAUDE.md-
    // Pflicht fuer jeden neuen Toggle).
    MENU_ONLY_INTERESTING,
    MENU_ONLY_INTERESTING_INFO_TITLE,
    MENU_ONLY_INTERESTING_INFO_BODY,

    // Filter "Nullhoehe/-geschwindigkeit ausblenden" (GitHub-Discussion #15,
    // "Include option to filter out aircraft at 0 altitude and/or 0 knots") -
    // Menue > Flugoptionen > Anzeigefilter, gleiche Stelle wie
    // MENU_ONLY_HELICOPTERS/MENU_ONLY_LOW_ALTITUDE/MENU_ONLY_INTERESTING.
    // Blendet Flugzeuge aus, deren Hoehe (alt_baro) GLEICH 0 ODER deren
    // Geschwindigkeit (gs) GLEICH 0 ist (radar_screen.cpp::
    // isAircraftVisibleOnRadar(), gleiche Filterung auch in
    // aircraft_list_screen.cpp und web_export_server.cpp) - deckt sowohl
    // stehende/geparkte Maschinen am Boden als auch Bodenstationen ab. AUS
    // per Default, bestehendes Verhalten bleibt unveraendert, bis man den
    // Schalter aktiv einschaltet. Eigener "?"-Info-Button (CLAUDE.md-Pflicht
    // fuer jeden neuen Toggle).
    MENU_HIDE_ZERO_ALT_SPEED,
    MENU_HIDE_ZERO_ALT_SPEED_INFO_TITLE,
    MENU_HIDE_ZERO_ALT_SPEED_INFO_BODY,

    // Kurzer Name fuer den "aktive Filter"-Hinweis auf dem Radarscreen
    // selbst (radar_screen.cpp, gleiche Liste wie RADAR_FILTER_NAME_
    // HELICOPTERS/_LOW_ALTITUDE/_AIRLINE), wenn "Nur Interessantes" aktiv
    // ist - kurzes Substantiv statt des vollen Menue-Texts, gleiches Muster
    // wie die drei bestehenden Eintraege dort.
    RADAR_FILTER_NAME_INTERESTING,

    // Gleiches Prinzip wie RADAR_FILTER_NAME_INTERESTING oben, fuer den
    // neuen Nullhoehe/-geschwindigkeit-Filter (MENU_HIDE_ZERO_ALT_SPEED).
    RADAR_FILTER_NAME_ZERO_ALT_SPEED,

    // Ruhezeiten fuer ntfy-Push (Alex' Wunsch, "alles kann, nichts muss",
    // Menue > System > "ntfy.sh Push") - eigener Ein/Aus-Schalter (AUS per
    // Default, siehe SettingsStore::ntfyQuietHoursEnabled()), unterdrueckt
    // bei Aktivierung ALLE ntfy-Push-Typen (Notfall/Watchlist, Flight
    // Stories, Anflug-Alarm) innerhalb eines frei waehlbaren Stunden-
    // Fensters (volle Stunden, ueber Mitternacht hinweg moeglich, siehe
    // NtfyPush::isQuietHoursActive()). NTFY_QUIET_HOURS_LABEL dient sowohl
    // als Checkbox-Beschriftung als auch als Titel/Praefix des kleinen
    // Start-/End-Stunden-Editors (ntfy_push_screen.cpp).
    NTFY_QUIET_HOURS_LABEL,
    NTFY_QUIET_HOURS_INFO_TITLE,
    NTFY_QUIET_HOURS_INFO_BODY,
    NTFY_QUIET_HOURS_START_LABEL,
    NTFY_QUIET_HOURS_END_LABEL,

    // Aktuelles Datum + Platzhalter fuer "Sonnenauf-/untergang noch nicht
    // berechenbar" im Wetter-Info-Fenster (main.cpp::showWeatherInfo(),
    // Alex' Wunsch) - ergaenzt die bereits bestehenden WEATHER_SUNRISE_
    // PREFIX/WEATHER_SUNSET_PREFIX/WEATHER_POLAR_DAY/WEATHER_POLAR_NIGHT
    // um zwei fehlende Stuecke: bisher wurde die Sonnenauf-/untergangs-
    // Zeile bei fehlendem GPS-Fix bzw. noch nicht synchronisierter NTP-Zeit
    // STILL weggelassen - jetzt zeigt WEATHER_SUN_UNAVAILABLE stattdessen
    // einen neutralen Platzhalter (Alex' ausdruecklicher Wunsch: "keine
    // falschen oder erfundenen Werte", aber auch kein kommentarloses
    // Fehlen der Zeile).
    WEATHER_DATE_PREFIX,
    WEATHER_SUN_UNAVAILABLE,

    // Drei weitere Live-Traffic-Statistiken (Alex' Auftrag): Durchschnitts-
    // hoehe/-geschwindigkeit (als Chip-Paar, siehe live_traffic_screen.cpp),
    // ein Verkehrsdichte-Index (LOW/MED/HIGH, normiert auf Flugzeuge pro
    // 100km Radar-Reichweite - Schwellwerte dort kommentiert) und ein
    // Verkehrstrend (Entwicklung der Gesamtzahl ueber die letzten bis zu
    // ~25-30 Minuten anhand eines In-RAM-Ringpuffers, alle 5 Minuten ein
    // Sample, siehe LiveTrafficScreen::recordTrendSample()).
    LIVE_TRAFFIC_AVG_ALT_PREFIX,
    LIVE_TRAFFIC_AVG_SPEED_PREFIX,
    LIVE_TRAFFIC_DENSITY_PREFIX,
    LIVE_TRAFFIC_DENSITY_LOW,
    LIVE_TRAFFIC_DENSITY_MED,
    LIVE_TRAFFIC_DENSITY_HIGH,
    LIVE_TRAFFIC_TREND_PREFIX,

    // Drei neue Detail-Panel-Features (Alex' Auftrag, radar_screen.cpp::
    // drawDetailPanel()) - Overhead-Erkennung (haengt an die bestehende
    // "Look: NE 21°"-Zeile an, nutzt den dort schon berechneten elevDeg),
    // Flugrichtung relativ zum Standort (Naehert sich/Entfernt sich nutzen
    // bewusst die BEREITS VORHANDENEN DETAIL_APPROACHING/DETAIL_DEPARTING
    // von oben wieder - nur fuer "zieht rechts/links vorbei" sind die zwei
    // folgenden StringIds neu) und Radar-Exit-ETA (haengt an die
    // bestehende CPA-Zeile an, nutzt DETAIL_OVERFLIGHT_SUFFIX fuer das
    // abschliessende " (ca.)" wieder).
    DETAIL_OVERHEAD,
    DETAIL_PASSING_LEFT,
    DETAIL_PASSING_RIGHT,
    DETAIL_RANGE_EXIT_PREFIX,

    // Laerm-/Hoerbarkeits-Schaetzung (Alex' Auftrag, radar_screen.cpp::
    // drawDetailPanel()) - haengt an die Geschwindigkeits-Zeile an, reine
    // Faustregel-Einstufung (siehe dortiger Kommentar fuer die Schwellwerte).
    DETAIL_AUDIBLE_LIKELY,
    DETAIL_AUDIBLE_MAYBE,
    DETAIL_AUDIBLE_UNLIKELY,

    // Vier neue ntfy-Push-Events (Alex' Auftrag, net_task.cpp) - gleiches
    // Prinzip wie NTFY_PUSH_MSG_EMERGENCY_PREFIX/_WATCHLIST_PREFIX oben
    // (dort vor COMPASS_N einsortiert, hier bewusst am Ende angehaengt, um
    // keine bestehende Position zu verschieben).
    NTFY_PUSH_MSG_PEAK_TRAFFIC_PREFIX,
    NTFY_PUSH_MSG_FIRST_MILITARY,
    NTFY_PUSH_MSG_FIRST_HEAVY,
    NTFY_PUSH_MSG_LOGBOOK_AUTO_OFF,

    // Session-Highlights-Erweiterung (Alex' Auftrag, session_stats_screen.cpp) -
    // neue, TAGESBEZOGENE Zeilen unterhalb der bestehenden "seit Neustart"-
    // Zeilen (siehe SESSION_STATS_SINCE_BOOT_NOTE oben).
    SESSION_STATS_TODAY_NOTE,
    SESSION_STATS_LONGEST_TRACKED_PREFIX,
    SESSION_STATS_MAX_CLIMB_PREFIX,
    SESSION_STATS_MAX_DESCENT_PREFIX,
    SESSION_STATS_FIRST_SEEN_TODAY_PREFIX,
    SESSION_STATS_LAST_SEEN_TODAY_PREFIX,
    SESSION_STATS_PASS_BY_PREFIX,

    // "Was war das gerade?"-Rueckblick (Alex' Auftrag, main.cpp) - zeigt
    // einen Tap auf die Ruhebildschirm-Flugzeugzeile den eingefrorenen
    // Schnappschuss des zuletzt naechstgelegenen Flugzeugs. Fuer "noch
    // keine Daten" wird bewusst die bestehende SESSION_STATS_NO_DATA
    // wiederverwendet statt eines eigenen, praktisch gleichbedeutenden
    // Strings.
    SCREENSAVER_RECALL_PREFIX,

    // Auftrag "Fallback-Server" (Menue > System > Werkzeuge >
    // Verbindungsstatus) - manuell waehlbare ADS-B-Datenquelle. Die
    // Quellennamen selbst (adsb.lol/airplanes.live/adsb.fi, siehe
    // Config::ADSB_SOURCE_NAMES) sind Eigennamen und werden NICHT
    // uebersetzt.
    CONNECTION_STATUS_SOURCE_PREFIX,

    // Saisonale Gruss-Screens (seasonal_screen.cpp).
    SEASONAL_GREETING_A,
    SEASONAL_GREETING_B,

    COUNT
};

namespace I18n {
    constexpr uint8_t LANG_COUNT = 8;
    const char* t(StringId id);
    const char* languageName(uint8_t index);
}