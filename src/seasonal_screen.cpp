#include "seasonal_screen.h"
#include "config.h"
#include "touch_input.h"
#include "ui_theme.h"
#include "i18n.h"
#include "menu_screen.h"
#include <Arduino.h>
#include <Preferences.h>
#include <esp_system.h>
#include <math.h>
#include <time.h>

// Alles hier wird ausschliesslich aus einfachen Formen gezeichnet (Dreiecke,
// Kreise, Rechtecke, Punkte) - keine Bilddaten im Flash oder auf der SD-Karte.
// Der Netzwerk-Task (Core 0) wird von den Screens nicht beruehrt: sie laufen
// wie jedes andere Vollbild-Menue als blockierende Schleife auf Core 1, mit
// delay() zwischen den Bildern (der Watchdog wird dadurch normal bedient).

namespace SeasonalScreen {

namespace {

constexpr int16_t W = Config::SCREEN_WIDTH;
constexpr int16_t H = Config::SCREEN_HEIGHT;

// OK-Button: gezeichnete Flaeche und etwas groesseres Tipp-Ziel.
constexpr int16_t BTN_X = 60, BTN_Y = 276, BTN_W = 120, BTN_H = 34;
constexpr int16_t HIT_X = 30, HIT_Y = 262, HIT_W = 180, HIT_H = 58;
// Kurze Totzeit nach dem Oeffnen, damit ein noch nachlaufender Tipp den
// Screen nicht sofort wieder schliesst.
constexpr uint32_t IGNORE_TAPS_MS = 600;

uint16_t gold(TFT_eSPI& tft) { return tft.color565(255, 224, 102); }

float frand(float a, float b) {
    return a + (b - a) * ((float)esp_random() / 4294967296.0f);
}

uint16_t scaled(TFT_eSPI& tft, uint8_t r, uint8_t g, uint8_t b, float f) {
    if (f < 0.0f) f = 0.0f;
    if (f > 1.0f) f = 1.0f;
    return tft.color565((uint8_t)(r * f), (uint8_t)(g * f), (uint8_t)(b * f));
}

// Gruss-Text oben: wortweiser Umbruch ueber den gemeinsamen Titel-Mechanismus
// (MenuScreen::layoutTitleLines), danach pro Zeile erneut auf echte Pixel-
// breite geprueft - passt eine Zeile trotzdem nicht, wird alles in Groesse 1
// neu umbrochen. Gibt die Unterkante des Textblocks zurueck.
int16_t drawCaption(TFT_eSPI& tft, const char* text) {
    constexpr int16_t MAX_W = W - 16;
    constexpr int MAX_LINES = 3;
    String lines[MAX_LINES];
    uint8_t size = 2;
    int n = 0;
    for (;;) {
        tft.setTextSize(size);
        n = MenuScreen::layoutTitleLines(tft, String(text), MAX_W, lines, MAX_LINES);
        bool fits = true;
        for (int i = 0; i < n; i++) {
            if (tft.textWidth(lines[i]) > MAX_W) fits = false;
        }
        if (fits || size == 1) break;
        size = 1;
    }
    const int16_t pitch = (size == 2) ? 28 : 16;
    const int16_t firstY = (size == 2) ? 20 : 14;
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(gold(tft), TFT_BLACK);
    for (int i = 0; i < n; i++) {
        tft.drawString(lines[i], W / 2, firstY + i * pitch);
    }
    tft.setTextDatum(TL_DATUM);
    tft.setTextSize(1);
    return (int16_t)(firstY + (n - 1) * pitch + (size == 2 ? 14 : 8));
}

void drawOkButton(TFT_eSPI& tft) {
    uint16_t accent = UiTheme::accentColor(tft);
    tft.fillRoundRect(BTN_X, BTN_Y, BTN_W, BTN_H, 4, TFT_BLACK);
    tft.drawRoundRect(BTN_X, BTN_Y, BTN_W, BTN_H, 4, accent);
    tft.setTextSize(1);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(accent, TFT_BLACK);
    tft.drawString(I18n::t(StringId::OK), BTN_X + BTN_W / 2, BTN_Y + BTN_H / 2);
    tft.setTextDatum(TL_DATUM);
}

bool okTapped() {
    TouchInput::Point tap;
    if (!TouchInput::wasTapped(tap)) return false;
    return tap.x >= HIT_X && tap.x < HIT_X + HIT_W && tap.y >= HIT_Y && tap.y < HIT_Y + HIT_H;
}

// ---------------------------------------------------------------- Screen A

struct Light {
    int16_t x, y;
    uint8_t colorIdx;
    int8_t lastLevel;
    float phase, speed;
};
constexpr uint8_t LIGHT_COUNT = 5 + 7 + 9 + 11; // pro Etage 5,7,9,11

const uint8_t LIGHT_COLORS[5][3] = {
    {255, 85, 85}, {91, 209, 255}, {255, 224, 102}, {124, 255, 138}, {255, 138, 209},
};

void runTree(TFT_eSPI& tft) {
    // Lichter-Zustand nur lokal (Stack, ~400 Byte) - KEINE statische Variable:
    // der statische RAM-Bereich (DRAM) ist fast voll.
    Light lights[LIGHT_COUNT];
    tft.fillScreen(TFT_BLACK);
    int16_t capBottom = drawCaption(tft, I18n::t(StringId::SEASONAL_GREETING_A));

    // Baum-Geometrie in "Vorlagen-Einheiten" (Etagen: Spitze/Basis/Halbbreite),
    // horizontal und vertikal getrennt auf den Bildschirm abgebildet. Der
    // vertikale Massstab richtet sich nach dem Platz unter dem Text, damit
    // auch ein dreizeiliger Gruss den Baum nicht verdraengt.
    struct Tier { int16_t apex, base, halfW; };
    static const Tier TIERS[4] = {{80, 180, 55}, {150, 260, 95}, {230, 340, 135}, {310, 420, 175}};
    const float sx = 0.58f;
    const int16_t treeTop = capBottom + 8;
    float sy = (float)(BTN_Y - 8 - treeTop) / 408.0f;
    if (sy > 0.52f) sy = 0.52f;
    auto X = [&](float u) { return (int16_t)(W / 2 + (u - 320.0f) * sx); };
    auto Y = [&](float v) { return (int16_t)(treeTop + (v - 48.0f) * sy); };
    const int16_t treeBottom = Y(456);

    // Dezente, statische Hintergrundsterne ausserhalb des Baumes.
    for (uint8_t i = 0; i < 18; i++) {
        int16_t x = (int16_t)frand(4, W - 4);
        int16_t y = (int16_t)frand(capBottom + 2, BTN_Y - 8);
        float cone = (y >= treeTop - 14) ? ((float)(y - treeTop) / (float)(treeBottom - treeTop)) * 104.0f + 10.0f : 0.0f;
        if (fabsf((float)(x - W / 2)) < cone) continue;
        uint8_t v = (uint8_t)frand(90, 170);
        tft.drawPixel(x, y, tft.color565(v, v, (uint8_t)(v + 20 > 255 ? 255 : v + 20)));
    }

    // Etagen (von oben nach unten, die untere ueberdeckt den Rand der oberen).
    static const uint8_t GREENS[4][3] = {{18, 100, 40}, {22, 115, 48}, {26, 130, 55}, {30, 145, 62}};
    for (uint8_t i = 0; i < 4; i++) {
        uint16_t c = tft.color565(GREENS[i][0], GREENS[i][1], GREENS[i][2]);
        tft.fillTriangle(X(320), Y(TIERS[i].apex),
                         X(320 - TIERS[i].halfW), Y(TIERS[i].base),
                         X(320 + TIERS[i].halfW), Y(TIERS[i].base), c);
    }
    // Stamm
    tft.fillRect(X(302), Y(420), X(338) - X(302), Y(456) - Y(420), tft.color565(110, 70, 35));

    // Stern auf der Spitze (10-zackig, aus Dreiecken)
    {
        const float cx = X(320), cy = Y(70), R = 14.0f;
        int16_t vx[10], vy[10];
        for (uint8_t i = 0; i < 10; i++) {
            float a = -1.5707963f + i * 0.6283185f;
            float r = (i % 2 == 0) ? R : R * 0.45f;
            vx[i] = (int16_t)(cx + cosf(a) * r);
            vy[i] = (int16_t)(cy + sinf(a) * r);
        }
        uint16_t sc = gold(tft);
        for (uint8_t i = 0; i < 10; i++) {
            tft.fillTriangle((int16_t)cx, (int16_t)cy, vx[i], vy[i], vx[(i + 1) % 10], vy[(i + 1) % 10], sc);
        }
    }

    // Lichter zufaellig auf den Etagen verteilen, jedes mit eigener Phase/
    // Geschwindigkeit -> unregelmaessiges, unabhaengiges Blinken.
    uint8_t idx = 0;
    for (uint8_t ti = 0; ti < 4; ti++) {
        uint8_t count = 5 + 2 * ti;
        for (uint8_t k = 0; k < count && idx < LIGHT_COUNT; k++, idx++) {
            float t = frand(0.25f, 0.92f);
            float yU = TIERS[ti].apex + t * (TIERS[ti].base - TIERS[ti].apex);
            float xU = 320.0f + frand(-0.8f, 0.8f) * TIERS[ti].halfW * t;
            lights[idx].x = X(xU);
            lights[idx].y = Y(yU);
            lights[idx].colorIdx = (uint8_t)(esp_random() % 5);
            lights[idx].lastLevel = -1;
            lights[idx].phase = frand(0.0f, 6.2831853f);
            lights[idx].speed = frand(1.2f, 4.0f);
        }
    }

    drawOkButton(tft);

    uint32_t startMs = millis();
    for (;;) {
        uint32_t t0 = millis();
        if (t0 - startMs > IGNORE_TAPS_MS) {
            if (okTapped()) return;
        } else {
            TouchInput::Point drop;
            TouchInput::wasTapped(drop);
        }
        float tSec = (float)(t0 - startMs) / 1000.0f;
        for (uint8_t i = 0; i < LIGHT_COUNT; i++) {
            Light& L = lights[i];
            float f = 0.25f + 0.75f * (0.5f + 0.5f * sinf(L.phase + tSec * L.speed));
            int8_t level = (int8_t)(f * 7.0f);
            if (level == L.lastLevel) continue;
            L.lastLevel = level;
            const uint8_t* c = LIGHT_COLORS[L.colorIdx];
            tft.fillCircle(L.x, L.y, 3, scaled(tft, c[0], c[1], c[2], f));
        }
        uint32_t el = millis() - t0;
        delay(el < 40 ? 40 - el : 1);
    }
}

// ---------------------------------------------------------------- Screen B

constexpr uint8_t BURSTS = 3;
constexpr uint8_t PARTS = 32;
constexpr int16_t SKY_BOTTOM = 232;  // darunter beginnt die Haeuser-Silhouette
constexpr int16_t SKYLINE_BASE = 268;

struct Particle {
    float x, y, vx, vy;
    int16_t px, py; // zuletzt gezeichnete Position (-1000 = keine)
};
struct Burst {
    uint8_t state; // 0 frei, 1 steigt auf, 2 explodiert
    float x, y, targetY;
    int16_t rpx, rpy;
    uint8_t colorIdx, age, life;
    Particle p[PARTS];
};

const uint8_t FW_COLORS[6][3] = {
    {255, 107, 107}, {255, 217, 61}, {107, 203, 239}, {157, 124, 255}, {124, 255, 138}, {255, 138, 209},
};

// Rakete im Aufstieg: heller Kopf in der Farbe des spaeteren Feuerwerks und
// ein kurzer, nach unten verblassender Schweif. Alles wird auf den freien
// Himmelsbereich (clipTop .. SKY_BOTTOM) begrenzt.
constexpr int16_t ROCKET_TRAIL = 9;

void drawRocket(TFT_eSPI& tft, int16_t x, int16_t y, const uint8_t* c, int16_t clipTop) {
    static const float TRAIL_F[3] = {1.0f, 0.55f, 0.25f};
    for (uint8_t i = 0; i < 3; i++) {
        int16_t yy = y + i * 3;
        if (x < 0 || x > W - 2 || yy < clipTop || yy > SKY_BOTTOM - 2) continue;
        tft.fillRect(x, yy, 2, 2, scaled(tft, c[0], c[1], c[2], TRAIL_F[i]));
    }
}

void eraseRocket(TFT_eSPI& tft, int16_t x, int16_t y, int16_t clipTop) {
    if (x < 0 || x > W - 2) return;
    int16_t y0 = y < clipTop ? clipTop : y;
    int16_t y1 = y + ROCKET_TRAIL;
    if (y1 > SKY_BOTTOM) y1 = SKY_BOTTOM;
    if (y1 > y0) tft.fillRect(x, y0, 2, y1 - y0, TFT_BLACK);
}

// Der Raketen-/Partikel-Zustand (~2 KB) liegt nur fuer die Dauer des Screens
// auf dem Heap, nicht im knappen statischen RAM.
void runFireworksImpl(TFT_eSPI& tft, Burst* bursts) {
    tft.fillScreen(TFT_BLACK);
    int16_t capBottom = drawCaption(tft, I18n::t(StringId::SEASONAL_GREETING_B));
    const int16_t clipTop = capBottom + 2;

    // Haeuser-Silhouette unten (statisch) mit ein paar beleuchteten Fenstern.
    {
        uint16_t houseC = tft.color565(16, 20, 34);
        int16_t x = 0;
        while (x < W) {
            int16_t bw = (int16_t)frand(14, 30);
            int16_t bh = (int16_t)frand(10, 36);
            if (x + bw > W) bw = W - x;
            tft.fillRect(x, SKYLINE_BASE - bh, bw, bh, houseC);
            for (int16_t wy = SKYLINE_BASE - bh + 4; wy < SKYLINE_BASE - 3; wy += 7) {
                for (int16_t wx = x + 3; wx < x + bw - 3; wx += 6) {
                    if ((esp_random() & 7) == 0) tft.fillRect(wx, wy, 2, 2, tft.color565(200, 170, 70));
                }
            }
            x += bw + 1;
        }
    }
    drawOkButton(tft);

    for (uint8_t b = 0; b < BURSTS; b++) bursts[b].state = 0;
    int16_t framesToNext = 0;
    uint8_t lastColorIdx = 255;

    auto inClip = [&](int16_t x, int16_t y) {
        return x >= 0 && x <= W - 2 && y >= clipTop && y <= SKY_BOTTOM - 2;
    };

    uint32_t startMs = millis();
    for (;;) {
        uint32_t t0 = millis();
        if (t0 - startMs > IGNORE_TAPS_MS) {
            if (okTapped()) return;
        } else {
            TouchInput::Point drop;
            TouchInput::wasTapped(drop);
        }

        // Neue Rakete starten
        if (--framesToNext <= 0) {
            for (uint8_t b = 0; b < BURSTS; b++) {
                if (bursts[b].state != 0) continue;
                Burst& B = bursts[b];
                B.state = 1;
                B.x = frand(40, W - 40);
                B.y = SKY_BOTTOM - 2;
                B.targetY = frand((float)(clipTop + 30), 140.0f);
                B.rpx = B.rpy = -1000;
                // Nie zweimal hintereinander dieselbe Farbe.
                do { B.colorIdx = (uint8_t)(esp_random() % 6); } while (B.colorIdx == lastColorIdx);
                lastColorIdx = B.colorIdx;
                B.age = 0;
                B.life = (uint8_t)frand(55, 75);
                break;
            }
            framesToNext = (int16_t)frand(40, 70);
        }

        for (uint8_t b = 0; b < BURSTS; b++) {
            Burst& B = bursts[b];
            if (B.state == 1) {
                eraseRocket(tft, B.rpx, B.rpy, clipTop);
                B.y -= 4.5f;
                if (B.y <= B.targetY) {
                    B.state = 2;
                    B.rpx = B.rpy = -1000;
                    for (uint8_t i = 0; i < PARTS; i++) {
                        float a = (6.2831853f * i / PARTS) + frand(-0.1f, 0.1f);
                        float sp = frand(0.7f, 1.8f);
                        B.p[i].x = B.x;
                        B.p[i].y = B.y;
                        B.p[i].vx = cosf(a) * sp;
                        B.p[i].vy = sinf(a) * sp;
                        B.p[i].px = B.p[i].py = -1000;
                    }
                } else {
                    B.rpx = (int16_t)B.x;
                    B.rpy = (int16_t)B.y;
                    drawRocket(tft, B.rpx, B.rpy, FW_COLORS[B.colorIdx], clipTop);
                }
            } else if (B.state == 2) {
                B.age++;
                bool done = B.age >= B.life;
                float fade = 1.0f - (float)B.age / (float)B.life;
                const uint8_t* c = FW_COLORS[B.colorIdx];
                uint16_t col = scaled(tft, c[0], c[1], c[2], fade);
                for (uint8_t i = 0; i < PARTS; i++) {
                    Particle& P = B.p[i];
                    if (inClip(P.px, P.py)) tft.fillRect(P.px, P.py, 2, 2, TFT_BLACK);
                    P.px = P.py = -1000;
                    if (done) continue;
                    P.vx *= 0.975f;
                    P.vy = P.vy * 0.975f + 0.012f;
                    P.x += P.vx;
                    P.y += P.vy;
                    int16_t nx = (int16_t)P.x, ny = (int16_t)P.y;
                    if (!inClip(nx, ny)) continue;
                    if (fade > 0.35f) tft.fillRect(nx, ny, 2, 2, col);
                    else tft.drawPixel(nx, ny, col);
                    P.px = nx;
                    P.py = ny;
                }
                if (done) B.state = 0;
            }
        }

        uint32_t el = millis() - t0;
        delay(el < 33 ? 33 - el : 1);
    }
}

void runFireworks(TFT_eSPI& tft) {
    Burst* bursts = (Burst*)malloc(sizeof(Burst) * BURSTS);
    if (!bursts) return;
    runFireworksImpl(tft, bursts);
    free(bursts);
}

// ------------------------------------------------------------ Zeitfenster

// which: 0 = erstes Fenster (25.12. ab 18:00), 1 = zweites (01.01. ganztags).
bool activeWindow(uint8_t& which, uint16_t& year) {
    time_t now = time(nullptr);
    if (now < 8 * 3600 * 2) return false; // Uhr noch nicht synchronisiert
    struct tm t;
    localtime_r(&now, &t);
    year = (uint16_t)(t.tm_year + 1900);
    if (year < 2025) return false;
    if (t.tm_mon == 11 && t.tm_mday == 25 && t.tm_hour >= 18) { which = 0; return true; }
    if (t.tm_mon == 0 && t.tm_mday == 1) { which = 1; return true; }
    return false;
}

const char* keyFor(uint8_t which) { return which == 0 ? "a" : "b"; }

} // namespace

bool checkAndShow(TFT_eSPI& tft) {
    uint8_t which = 0;
    uint16_t year = 0;
    if (!activeWindow(which, year)) return false;

    Preferences prefs;
    if (!prefs.begin("seasonal", true)) return false;
    uint16_t doneYear = prefs.getUShort(keyFor(which), 0);
    prefs.end();
    if (doneYear == year) return false;

    if (which == 0) runTree(tft);
    else runFireworks(tft);

    // Erst nach dem OK-Tipp merken - bei einem Neustart vor dem Tippen
    // erscheint der Screen erneut.
    if (prefs.begin("seasonal", false)) {
        prefs.putUShort(keyFor(which), year);
        prefs.end();
    }
    tft.setTextSize(1);
    tft.setTextDatum(TL_DATUM);
    return true;
}

} // namespace SeasonalScreen
