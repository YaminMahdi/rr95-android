#include <windows.h>

#include "touch_controls.h"
#include "../app/display_strings.h"

static const char *const words[6][RR_TOUCH_TEXTS] = {
    {"GAS", "BRAKE", "PUNCH", "KICK", "BACKHAND", "NITRO", "TAUNT", "GET OFF", "RESUME", "CONTROLS", "QUIT RACE", "DONE",
     "RESET", "Drag the buttons where you want them", "TOUCH CONTROLS", "Steering", "Steering sensitivity",
     "Automatic gas", "Button size", "Opacity", "Vibration", "Left-handed", "STICK", "BUTTONS", "TILT", "MOVE BUTTONS",
     "DEFAULTS", "EXIT ROAD RASH?", "CANCEL", "EXIT"},
    {"GAS", "BREMSE", "SCHLAG", "TRITT", "RÜCKHAND", "NITRO", "SPOTT", "ABSTEIGEN", "WEITER", "STEUERUNG", "AUFGEBEN",
     "FERTIG", "ZURÜCKSETZEN", "Ziehe die Tasten dorthin, wo du sie haben willst", "TOUCH-STEUERUNG", "Lenkung",
     "Lenkempfindlichkeit", "Automatisch Gas geben", "Tastengröße", "Deckkraft", "Vibration", "Linkshändig", "STICK",
     "TASTEN", "NEIGEN", "TASTEN VERSCHIEBEN", "STANDARD", "ROAD RASH BEENDEN?", "ABBRECHEN", "BEENDEN"},
    {"GAZ", "FREIN", "POING", "PIED", "REVERS", "NITRO", "PROVOC", "DESCENDRE", "REPRENDRE", "COMMANDES", "QUITTER",
     "TERMINÉ", "RÉTABLIR", "Faites glisser les boutons où vous voulez", "COMMANDES TACTILES", "Direction",
     "Sensibilité de la direction", "Gaz automatique", "Taille des boutons", "Opacité", "Vibrations", "Gaucher", "STICK",
     "BOUTONS", "INCLINER", "DÉPLACER LES BOUTONS", "PAR DÉFAUT", "QUITTER ROAD RASH ?", "ANNULER", "QUITTER"},
    {"GAS", "FRENO", "PUGNO", "CALCIO", "ROVESCIO", "NITRO", "SFOTTI", "SCENDI", "RIPRENDI", "COMANDI", "ESCI", "FATTO",
     "RIPRISTINA", "Trascina i pulsanti dove vuoi", "COMANDI TOUCH", "Sterzo", "Sensibilità dello sterzo",
     "Gas automatico", "Dimensione dei pulsanti", "Opacità", "Vibrazione", "Mancino", "LEVA", "PULSANTI", "INCLINA",
     "SPOSTA I PULSANTI", "PREDEFINITI", "USCIRE DA ROAD RASH?", "ANNULLA", "ESCI"},
    {"GAS", "FRENO", "GOLPE", "PATADA", "REVÉS", "NITRO", "BURLA", "BAJARSE", "CONTINUAR", "CONTROLES", "SALIR", "LISTO",
     "RESTABLECER", "Arrastra los botones a donde quieras", "CONTROLES TÁCTILES", "Dirección",
     "Sensibilidad de la dirección", "Acelerar automáticamente", "Tamaño de los botones", "Opacidad", "Vibración",
     "Zurdo", "PALANCA", "BOTONES", "INCLINAR", "MOVER BOTONES", "ORIGINAL", "¿SALIR DE ROAD RASH?", "CANCELAR", "SALIR"},
    {"KAASU", "JARRU", "LYÖNTI", "POTKU", "RYSTY", "NITRO", "PILKKA", "ALAS", "JATKA", "OHJAIMET", "LOPETA", "VALMIS",
     "PALAUTA", "Vedä painikkeet haluamiisi paikkoihin", "KOSKETUSOHJAUS", "Ohjaus", "Ohjauksen herkkyys",
     "Automaattikaasu", "Painikkeiden koko", "Peittävyys", "Värinä", "Vasenkätinen", "TATTI", "PAINIKKEET", "KALLISTUS",
     "SIIRRÄ PAINIKKEITA", "OLETUKSET", "LOPETETAANKO ROAD RASH?", "PERUUTA", "LOPETA"},
};
static char converted[RR_TOUCH_TEXTS][96];

const char *rr95_touch_text(RRTouchText text)
{
    if ((int)text < 0 || text >= RR_TOUCH_TEXTS) return "";
    unsigned language = rr_display_language();
    if (language >= 6) language = 0;
    rr_display_ansi(words[language][text], converted[text], sizeof converted[text]);
    return converted[text];
}
