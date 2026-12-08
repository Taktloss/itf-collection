package org.itfcollection.app;

import android.content.pm.ActivityInfo;
import android.content.Context;
import android.content.pm.ApplicationInfo;
import android.os.Bundle;
import android.system.Os;
import android.util.Log;

import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

import java.io.File;

/**
 * Basis der Spiel-Activities. Jede läuft in einem eigenen Prozess
 * (android:process im Manifest) und lädt genau eine Spielbibliothek, so wie
 * am Desktop jedes Spiel eine eigene EXE ist. SDL ist statisch in die
 * Spielbibliothek gelinkt.
 */
public abstract class GameActivity extends SDLActivity {
    private static final String TAG = "itf-collection";

    protected abstract Games.Game game();

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        final Games.Game g = game();
        try {
            GameData.syncAssets(this, g.id);
            // Gemeinsame Einstellungen beider Spiele (SharedSettings).
            SharedSettings.prepare(this, g.id);
            File dir = GameData.dataDir(this, g.id);
            // Anker der Runtime für game.toml, BIOS, Einstellungen und
            // Spielstände (runtime/src/main.cpp, exe_dir_from_argv).
            Os.setenv("PSX_ANDROID_DATA_DIR", dir.getAbsolutePath(), true);
            // Touch-Layout aus dem Editor der Startseite (shared/input/touch).
            Os.setenv("ITF_TOUCH_LAYOUT", TouchLayout.file(this).getAbsolutePath(), true);
            // Nur Debug: Umgebungsvariablen für Tests (Extra "env", "K=V"),
            // z. B. PSX_INTERNAL_RESOLUTION=1x wie tools/capture_test.sh.
            boolean debuggable = (getApplicationInfo().flags & ApplicationInfo.FLAG_DEBUGGABLE) != 0;
            String[] env = debuggable ? getIntent().getStringArrayExtra("env") : null;
            if (env != null) {
                for (String kv : env) {
                    int eq = kv.indexOf('=');
                    if (eq > 0) Os.setenv(kv.substring(0, eq), kv.substring(eq + 1), true);
                }
                Log.i(TAG, "Testumgebung: " + String.join(" ", env));
            }
        } catch (Exception e) {
            Log.e(TAG, "Spieldaten für " + g.id + " nicht vorbereitet", e);
        }
        super.onCreate(savedInstanceState);
    }

    /**
     * Nur in Debug-Builds (ITF_ANDROID_DEBUGGABLE=1): Startparameter aus dem
     * Intent-Extra "args", z. B. Capture-Tests mit --input-script.
     */
    @Override
    protected String[] getArguments() {
        boolean debuggable = (getApplicationInfo().flags & ApplicationInfo.FLAG_DEBUGGABLE) != 0;
        String[] args = debuggable ? getIntent().getStringArrayExtra("args") : null;
        if (args == null) args = new String[0];
        if (args.length > 0) Log.i(TAG, "Startparameter: " + String.join(" ", args));
        return args;
    }

    /**
     * Capture-Tests (nur Debug): Bilder sollen in der Größe von
     * --capture-size entstehen wie am Desktop, nicht in Bildschirmgröße.
     * Eine feste Puffergröße der Surface lässt den Compositor skalieren;
     * SDL meldet dann diese Größe als Fenstergröße.
     */
    @Override
    protected SDLSurface createSDLSurface(Context context) {
        SDLSurface surface = super.createSDLSurface(context);
        String[] args = getArguments();
        for (int i = 0; i + 1 < args.length; i++) {
            if (!"--capture-size".equals(args[i])) continue;
            String[] wh = args[i + 1].split("x");
            try {
                surface.getHolder().setFixedSize(Integer.parseInt(wh[0]), Integer.parseInt(wh[1]));
            } catch (RuntimeException e) {
                Log.w(TAG, "Ungültige --capture-size: " + args[i + 1]);
            }
        }
        return surface;
    }

    /**
     * SDL leitet die Ausrichtung aus Fenstergröße und SDL_WINDOW_RESIZABLE
     * ab und gibt beim Fenster der Runtime das Hochformat frei. Die Spiele
     * sind 4:3, also immer Querformat (beide Richtungen per Sensor).
     */
    @Override
    public void setOrientationBis(int w, int h, boolean resizable, String hint) {
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
    }

    /**
     * Die Runtime öffnet ein normales Fenster; auf dem Handy soll das Spiel
     * aber immer den ganzen Bildschirm ohne Status- und Navigationsleiste
     * nutzen (Immersive-Modus von SDL).
     */
    @Override
    protected boolean sendCommand(int command, Object data) {
        if (command == COMMAND_CHANGE_WINDOW_STYLE) data = 1;
        return super.sendCommand(command, data);
    }

    @Override
    protected String[] getLibraries() {
        return new String[] { game().lib };
    }

    /** Die Runtime behält ihren main() (recomp-ui setzt SDL_MAIN_HANDLED). */
    @Override
    protected String getMainFunction() {
        return "main";
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        // Die Runtime hält globalen Zustand für genau einen Lauf. Den Prozess
        // beenden, damit ein neuer Start wirklich frisch beginnt.
        if (isFinishing()) {
            System.exit(0);
        }
    }
}
