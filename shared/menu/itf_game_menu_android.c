/*
 * itf_game_menu_android.c – großes recomp-ui-Spielmenü für ITF unter Android
 * (Phase 8, docs/DECISIONS.md 2026-12-08). Am Desktop: itf_game_menu.cpp.
 *
 * psxrecomp nimmt das recomp-ui-Menü von selbst nur bei Spielen mit mehreren
 * Discs (recomp-ui psx_menu_provider.cpp, p_attach: default_selection). ITF
 * hat eine Disc und bekäme sonst nur das kleine Ersatzmenü der Runtime. Wählt
 * das Spiel den Anbieter selbst (psx_menu_set_provider), gilt diese Sperre
 * nicht, und die Grafik- und Anzeigeseiten mit Live-Umschaltung stehen
 * bereit. Keine Änderung an psxrecomp oder recomp-ui.
 *
 * Die Runtime verlangt die Anmeldung vor dem Öffnen des Spielfensters; ein
 * statischer Konstruktor läuft vor main.
 */
#include "mod_plugins.h"
#include "psx_menu_host.h"
#include "recomp_ui_psx_menu.h"

PSX_MOD_CONSTRUCTOR(itf_register_game_menu) {
    (void)psx_menu_set_provider(recomp_ui_psx_menu_provider());
}
