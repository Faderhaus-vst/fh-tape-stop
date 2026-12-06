// FH Tape Stop: Wörterbuch Englisch/Deutsch (Schlüssel, Englisch, Deutsch). Anleitung: FH Kit\I18N.md.
// Preset-Namen: Schlüssel = bisheriger deutscher Name (steht so in gespeicherten Projekten), nie ändern.
#include "PbI18n.h"

const pb::i18n::Table& pb::i18n::pluginStrings()
{
    static const Table table {
        // Parameter
        { "param.stop",      "Stop",        "Stop" },
        { "param.stopTime",  "Stop Time",   "Stop-Zeit" },
        { "param.startTime", "Start Time",  "Start-Zeit" },
        { "param.curve",     "Curve",       "Kurve" },

        // Preset-Kategorien
        { "Schnell", "Fast", "Schnell" },
        { "Langsam", "Slow", "Langsam" },

        // Werks-Presets
        { "Sofort-Stopp",   "Instant Stop",   "Sofort-Stopp" },
        { "Kurzer Bremser", "Short Brake",    "Kurzer Bremser" },
        { "Platte aus",     "Record Off",     "Platte aus" },
        { "Auslaufen",      "Wind Down",      "Auslaufen" },
        { "Langer Anlauf",  "Long Spin-Up",   "Langer Anlauf" },
        { "Aus und an",     "Off and On",     "Aus und an" },
        { "Ganz langsam",   "Very Slow",      "Ganz langsam" },
    };
    return table;
}
