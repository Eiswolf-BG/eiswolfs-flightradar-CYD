#include "changelog.h"
#include "settings_store.h"

namespace Config {

namespace {
    // Reihenfolge MUSS zu I18n::TABLES (i18n.cpp) und damit zu
    // SettingsStore::language() passen: EN, DE, FR, TR, ES, IT, PT, NL.
    constexpr uint8_t CHANGELOG_LANG_COUNT = 8;

    const char* const CHANGELOG_EN =
        "- New: The distance rings on the radar are now labeled "
        "with their distance (km or nm), so you can read the range "
        "at a glance.";

    const char* const CHANGELOG_DE =
        "- Neu: Die Entfernungsringe im Radar sind jetzt mit ihrer "
        "Distanz (km bzw. nm) beschriftet - so lässt sich die "
        "Reichweite auf einen Blick ablesen.";

    const char* const CHANGELOG_FR =
        "- Nouveau : Les cercles de distance du radar affichent "
        "désormais leur distance (km ou nm), pour lire la portée "
        "au premier coup d'œil.";

    const char* const CHANGELOG_TR =
        "- Yeni: Radardaki mesafe halkaları artık mesafelerini "
        "(km veya nm) gösteriyor; menzil tek bakışta "
        "okunabiliyor.";

    const char* const CHANGELOG_ES =
        "- Novedad: Los anillos de distancia del radar ahora "
        "muestran su distancia (km o nm), para ver el alcance de "
        "un vistazo.";

    const char* const CHANGELOG_IT =
        "- Novità: Gli anelli di distanza del radar ora riportano "
        "la loro distanza (km o nm), per leggere la portata a "
        "colpo d'occhio.";

    const char* const CHANGELOG_PT =
        "- Novo: Os anéis de distância do radar agora mostram a "
        "sua distância (km ou nm), para ler o alcance de "
        "relance.";

    const char* const CHANGELOG_NL =
        "- Nieuw: De afstandsringen op de radar tonen nu hun "
        "afstand (km of nm), zodat je het bereik in één "
        "oogopslag afleest.";

    const char* const TABLE[CHANGELOG_LANG_COUNT] = {
        CHANGELOG_EN, CHANGELOG_DE, CHANGELOG_FR, CHANGELOG_TR, CHANGELOG_ES, CHANGELOG_IT, CHANGELOG_PT, CHANGELOG_NL
    };
}

const char* changelogLatest() {
    uint8_t lang = SettingsStore::language();
    if (lang >= CHANGELOG_LANG_COUNT) lang = 0;
    return TABLE[lang];
}

}
