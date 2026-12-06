package org.itfcollection.app;

/**
 * Spiele der Collection, entspricht launcher/src/games.h am Desktop.
 * Ein Spiel ist "gebaut", wenn das APK seine Dateien unter
 * assets/games/&lt;id&gt;/ enthält. Ein fehlendes Spiel ist ein normaler Zustand.
 */
final class Games {
    static final class Game {
        final String id;
        final String title;
        final String serial;
        final String year;
        /** Name der Spielbibliothek ohne "lib" und ".so" (= EXE-Name am Desktop). */
        final String lib;
        final Class<? extends GameActivity> activity;

        Game(String id, String title, String serial, String year, String lib,
             Class<? extends GameActivity> activity) {
            this.id = id;
            this.title = title;
            this.serial = serial;
            this.year = year;
            this.lib = lib;
            this.activity = activity;
        }
    }

    static final Game ITF1996 = new Game("itf1996", "International Track & Field",
            "SLES-00333", "1996", "International_Track___Field", Itf1996Activity.class);
    // Bibliotheksname von Spiel 2 wird in Phase 7 beim Scaffold festgelegt.
    static final Game ITF2000 = new Game("itf2000", "International Track & Field 2",
            "SLES-02448", "2000", "International_Track___Field_2", Itf2000Activity.class);

    static final Game[] ALL = { ITF1996, ITF2000 };

    private Games() {}
}
