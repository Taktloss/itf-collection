package org.itfcollection.app;

import android.content.Context;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileOutputStream;
import java.io.FileReader;
import java.io.IOException;
import java.io.OutputStreamWriter;
import java.io.Writer;
import java.nio.charset.StandardCharsets;
import java.util.Locale;

/**
 * Layout der Touch-Tasten: Modell, Standardwerte, Datei. Das Spiel liest
 * dieselbe Datei (shared/input/touch/itf_touch.c, Umgebungsvariable
 * ITF_TOUCH_LAYOUT). Format pro Zeile:
 *   visibility=auto|always|off
 *   opacity=0.1..1.0
 *   &lt;taste&gt; x y größe sichtbar
 * x, y: Mitte als Anteil von Breite und Höhe; größe: Radius als Anteil der
 * Höhe. Die Standardwerte müssen zu k_default in itf_touch.c passen.
 */
final class TouchLayout {
    static final int SHAPE_CIRCLE = 0, SHAPE_BOX = 1, SHAPE_PILL = 2;
    static final String[] VISIBILITY = {"auto", "always", "off"};

    static final class Key {
        final String id, label;
        final int shape;
        float x, y, size;
        boolean visible;

        Key(String id, String label, int shape, float x, float y, float size, boolean visible) {
            this.id = id; this.label = label; this.shape = shape;
            this.x = x; this.y = y; this.size = size; this.visible = visible;
        }

        Key copy() { return new Key(id, label, shape, x, y, size, visible); }
    }

    /** Gleich k_default in shared/input/touch/itf_touch.c. */
    private static final Key[] DEFAULTS = {
        new Key("square",   "□",     SHAPE_CIRCLE, 0.11f, 0.78f, 0.130f, true),
        new Key("circle",   "○",     SHAPE_CIRCLE, 0.89f, 0.78f, 0.130f, true),
        new Key("cross",    "×",     SHAPE_CIRCLE, 0.11f, 0.47f, 0.085f, true),
        new Key("triangle", "△",     SHAPE_CIRCLE, 0.89f, 0.47f, 0.085f, true),
        new Key("up",       "▲",     SHAPE_BOX,    0.07f, 0.10f, 0.050f, true),
        new Key("down",     "▼",     SHAPE_BOX,    0.07f, 0.30f, 0.050f, true),
        new Key("left",     "◀",     SHAPE_BOX,    0.03f, 0.20f, 0.050f, true),
        new Key("right",    "▶",     SHAPE_BOX,    0.11f, 0.20f, 0.050f, true),
        new Key("start",    "START", SHAPE_PILL,   0.50f, 0.07f, 0.045f, true),
        new Key("select",   "SELECT", SHAPE_PILL,  0.40f, 0.07f, 0.045f, false),
        new Key("menu",     "MENÜ",  SHAPE_PILL,   0.93f, 0.07f, 0.045f, true),
    };

    final Key[] keys = new Key[DEFAULTS.length];
    String visibility = "auto";
    float opacity = 0.6f;

    TouchLayout() { reset(); }

    void reset() {
        for (int i = 0; i < DEFAULTS.length; i++) keys[i] = DEFAULTS[i].copy();
        visibility = "auto";
        opacity = 0.6f;
    }

    static File file(Context ctx) {
        return new File(ctx.getFilesDir(), "touch_layout.ini");
    }

    static TouchLayout load(Context ctx) {
        TouchLayout l = new TouchLayout();
        File f = file(ctx);
        if (!f.isFile()) return l;
        try (BufferedReader r = new BufferedReader(new FileReader(f))) {
            String line;
            while ((line = r.readLine()) != null) {
                line = line.trim();
                if (line.isEmpty() || line.startsWith("#")) continue;
                if (line.startsWith("visibility=")) {
                    String v = line.substring(11).trim();
                    for (String s : VISIBILITY) if (s.equals(v)) l.visibility = v;
                    continue;
                }
                if (line.startsWith("opacity=")) {
                    try { l.opacity = clamp(Float.parseFloat(line.substring(8).trim()), 0.1f, 1f); }
                    catch (NumberFormatException ignored) { }
                    continue;
                }
                String[] p = line.split("\\s+");
                if (p.length != 5) continue;
                for (Key k : l.keys) {
                    if (!k.id.equals(p[0])) continue;
                    try {
                        k.x = clamp(Float.parseFloat(p[1]), 0f, 1f);
                        k.y = clamp(Float.parseFloat(p[2]), 0f, 1f);
                        k.size = clamp(Float.parseFloat(p[3]), 0.02f, 0.3f);
                        k.visible = !"0".equals(p[4]);
                    } catch (NumberFormatException ignored) { }
                }
            }
        } catch (IOException ignored) {
            // Kaputte oder fehlende Datei: Standard-Layout.
        }
        return l;
    }

    void save(Context ctx) throws IOException {
        File f = file(ctx);
        File tmp = new File(f.getPath() + ".tmp");
        try (Writer w = new OutputStreamWriter(new FileOutputStream(tmp), StandardCharsets.UTF_8)) {
            w.write("# ITF Collection: Touch-Layout (Editor auf der Startseite)\n");
            w.write("visibility=" + visibility + "\n");
            w.write(String.format(Locale.ROOT, "opacity=%.2f\n", opacity));
            for (Key k : keys) {
                w.write(String.format(Locale.ROOT, "%s %.4f %.4f %.4f %d\n",
                        k.id, k.x, k.y, k.size, k.visible ? 1 : 0));
            }
        }
        if (!tmp.renameTo(f)) throw new IOException("Layout nicht gespeichert");
    }

    static float clamp(float v, float lo, float hi) {
        return v < lo ? lo : (v > hi ? hi : v);
    }
}
