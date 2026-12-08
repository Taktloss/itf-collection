/* itf_widescreen.c – eingebautes Mod-Plugin itf.widescreen.
 *
 * Schaltet beim Spielstart 16:9 ein (docs/DECISIONS.md, „Widescreen als
 * experimentelles Mod, zuerst ITF 1“). psxrecomp rendert dann nativ breit;
 * die Rand-Culls des Spiels weitet [widescreen.cull] in game.toml. Ohne das
 * Feature bleibt alles bei 4:3 und unverändert. Nur Darstellung: Spiellogik
 * und Timing bleiben gleich.
 */
#include "cpu_state.h"
#include "gpu.h"
#include "mod_plugins.h"

#include <SDL3/SDL_log.h>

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

static void widescreen_activate(void) {
    if (psx_mod_set_fixed_display_aspect(16, 9) != 0)
        SDL_Log("itf_widescreen: 16:9 aktiv");
    else
        SDL_Log("itf_widescreen: 16:9 abgelehnt, bleibt 4:3");
}

PSX_MOD_CONSTRUCTOR(itf_register_widescreen_plugin) {
    (void)psx_mod_register_activation_plugin("itf.widescreen", widescreen_activate);
    (void)psx_mod_register_instruction_plugin("itf.widescreen", ITF1_BACKGROUND_ADDPRIM,
                                              ITF1_BACKGROUND_ADDPRIM_WORD,
                                              widescreen_tag_background);
}
