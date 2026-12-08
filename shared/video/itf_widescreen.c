/* itf_widescreen.c – eingebautes Mod-Plugin itf.widescreen.
 *
 * Schaltet beim Spielstart 16:9, 16:10 oder die Fensteranpassung ein
 * (docs/DECISIONS.md, „Widescreen als experimentelles Mod, zuerst ITF 1“). psxrecomp rendert dann nativ breit;
 * die Rand-Culls des Spiels weitet [widescreen.cull] in game.toml. Ohne das
 * Feature bleibt alles bei 4:3 und unverändert. Nur Darstellung: Spiellogik
 * und Timing bleiben gleich.
 */
#include "cpu_state.h"
#include "gpu.h"
#include "mod_plugins.h"

#include <SDL3/SDL_log.h>
#include <string.h>

/* ITF_WS_GAME setzt das CMakeLists.txt des Spiels (1996 = ITF 1, 2000 =
 * ITF 2). Die Haken unten gelten nur für das jeweilige EXE. */
#if !defined(ITF_WS_GAME) || (ITF_WS_GAME != 1996 && ITF_WS_GAME != 2000)
#error "ITF_WS_GAME muss 1996 oder 2000 sein"
#endif

#if ITF_WS_GAME == 1996
/* SLES-00333: Unter jede Rennszene legt das Spiel eine flache Bodenfläche
 * (GP0 0x28) von genau 512 Pixeln Breite. 0x80054720 hängt sie per
 * `jal 0x8006EA4C` in die Ordnungstabelle; das Paket liegt bei
 * $a1 + $v0 (0x80104C54 bzw. +0x18 im zweiten Puffer, $a1 wird erst im
 * Verzögerungsslot addiert). Als Hintergrund markiert zieht psxrecomp sie
 * im breiten Bild über die volle Breite; ohne Markierung bleiben an den
 * Rändern schwarze Flächen, wo keine Geometrie liegt. Die Stelle steht in
 * game.toml unter [recompiler] mod_instruction_sites. */
#define ITF1_BACKGROUND_ADDPRIM 0x80054720u
#define ITF1_BACKGROUND_ADDPRIM_WORD 0x0C01BA93u /* jal 0x8006EA4C */

static void widescreen_tag_background(struct CPUState* cpu, uint32_t address) {
    (void)address;
    gpu_ws_tag_background_prim(cpu->gpr[5] + cpu->gpr[2]);
}
#endif

/* Option "aspect" des Features (manifest.toml): "16:9" (Standard), "16:10"
 * oder "auto" (passt sich dem Fenster an, höchstens 16:9). Unbekannte oder
 * fehlende Werte gelten als 16:9. */
static void widescreen_activate(void) {
    char aspect[16];
    if (!psx_mod_option_value("itf.enhancement.widescreen", "widescreen", "aspect",
                              aspect, sizeof aspect))
        aspect[0] = '\0';
    const int is_1610 = strcmp(aspect, "16:10") == 0;
    const uint32_t num = 16, den = is_1610 ? 10 : 9;
    if (!psx_mod_set_fixed_display_aspect(num, den)) {
        SDL_Log("itf_widescreen: %u:%u abgelehnt, bleibt 4:3", (unsigned)num, (unsigned)den);
        return;
    }
    if (strcmp(aspect, "auto") == 0) {
        /* Das feste 16:9 bestimmt nur das erste Fenster; danach folgt das
         * Bild der Fenstergröße zwischen 4:3 und 16:9. */
        if (psx_mod_set_adaptive_display_aspect(16, 9))
            SDL_Log("itf_widescreen: automatisch, höchstens 16:9");
        else
            SDL_Log("itf_widescreen: Automatik abgelehnt, bleibt 16:9");
        return;
    }
    SDL_Log("itf_widescreen: %u:%u aktiv", (unsigned)num, (unsigned)den);
}

PSX_MOD_CONSTRUCTOR(itf_register_widescreen_plugin) {
    (void)psx_mod_register_activation_plugin("itf.widescreen", widescreen_activate);
#if ITF_WS_GAME == 1996
    (void)psx_mod_register_instruction_plugin("itf.widescreen", ITF1_BACKGROUND_ADDPRIM,
                                              ITF1_BACKGROUND_ADDPRIM_WORD,
                                              widescreen_tag_background);
#endif
}
