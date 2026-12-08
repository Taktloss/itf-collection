package org.itfcollection.app;

import android.content.Context;
import android.util.Log;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Locale;

/**
 * Gemeinsame Einstellungen beider Spiele, Gegenstück zu
 * launcher/src/shared_settings.cpp (docs/DECISIONS.md). Gemeinsam sind
 * input.ini und keybinds.ini ganz sowie in settings.toml [video], [audio],
 * [hotkeys] und [controller] ohne Multitap und Pad-Modus.
 *
 * Die gemeinsame Fassung liegt in files/config/. Anders als am Desktop gibt es
 * kein verlässliches Ende-Ereignis eines Spielprozesses. Darum holt der Start
 * eines Spiels zuerst die Änderungen aus dem zuletzt geänderten Spielordner
 * ab (falls neuer als config/) und gibt sie dann an das startende Spiel.
 */
final class SharedSettings {
    private SharedSettings() {}

    private static final String TAG = "itf-collection";
    private static final List<String> WHOLE_SECTIONS = Arrays.asList("video", "audio", "hotkeys");
    private static final List<String> GAME_CONTROLLER_KEYS = Arrays.asList(
            "multitap", "multitap_analog", "multitap_port",
            "p1_mode", "p2_mode", "p3_mode", "p4_mode", "p5_mode");
    private static final String[] WHOLE_FILES = { "input.ini", "keybinds.ini" };

    static File configDir(Context ctx) {
        return new File(ctx.getFilesDir(), "config");
    }

    /** Vor dem Start von {@code id}: abholen, dann übernehmen. */
    static void prepare(Context ctx, String id) {
        try {
            pull(ctx);
            apply(configDir(ctx), GameData.dataDir(ctx, id));
        } catch (IOException e) {
            Log.e(TAG, "Gemeinsame Einstellungen nicht abgeglichen", e);
        }
    }

    /** Holt die Änderungen aus dem zuletzt geänderten Spielordner, falls neuer als config/. */
    private static void pull(Context ctx) throws IOException {
        File cfg = configDir(ctx);
        File cfgToml = new File(cfg, "settings.toml");
        File newest = null;
        for (Games.Game g : Games.ALL) {
            File t = new File(GameData.dataDir(ctx, g.id), "settings.toml");
            if (t.isFile() && (newest == null || t.lastModified() > newest.lastModified())) newest = t;
        }
        if (newest != null && (!cfgToml.isFile() || newest.lastModified() > cfgToml.lastModified()))
            collect(cfg, newest.getParentFile());
    }

    /** Noch keine Einstellungen, weder gemeinsam noch in einem Spiel (erster Start). */
    static boolean none(Context ctx) {
        if (new File(configDir(ctx), "settings.toml").isFile()) return false;
        for (Games.Game g : Games.ALL)
            if (new File(GameData.dataDir(ctx, g.id), "settings.toml").isFile()) return false;
        return true;
    }

    /** Die aktuelle gemeinsame settings.toml ("" wenn es noch keine gibt). */
    static String current(Context ctx) throws IOException {
        pull(ctx);
        File f = new File(configDir(ctx), "settings.toml");
        return f.isFile() ? read(f) : "";
    }

    /** Schreibt die gemeinsame settings.toml (Grafik-Preset der Startseite). */
    static void store(Context ctx, String text) throws IOException {
        write(new File(configDir(ctx), "settings.toml"), text);
    }

    static void apply(File cfg, File dir) throws IOException {
        File shared = new File(cfg, "settings.toml");
        if (!shared.isFile()) return;
        File gameFile = new File(dir, "settings.toml");
        String game = gameFile.isFile() ? read(gameFile) : "";
        String merged = merge(game, read(shared));
        if (!merged.equals(game)) write(gameFile, merged);
        for (String f : WHOLE_FILES) copyIfPresent(new File(cfg, f), new File(dir, f));
        Log.i(TAG, "Gemeinsame Einstellungen übernommen nach " + dir.getName());
    }

    static void collect(File cfg, File dir) throws IOException {
        File gameFile = new File(dir, "settings.toml");
        if (gameFile.isFile()) write(new File(cfg, "settings.toml"), extract(read(gameFile)));
        for (String f : WHOLE_FILES) copyIfPresent(new File(dir, f), new File(cfg, f));
        Log.i(TAG, "Gemeinsame Einstellungen aus " + dir.getName() + " abgeholt");
    }

    // ---- Textebene, gleiche Regeln wie shared_settings.cpp ---------------

    private static final class Section {
        final String name;
        final List<String> lines;
        Section(String name, List<String> lines) { this.name = name; this.lines = lines; }
    }

    private static List<Section> parse(String text) {
        List<Section> out = new ArrayList<>();
        out.add(new Section("", new ArrayList<>()));
        for (String line : text.split("\n", -1)) {
            if (line.endsWith("\r")) line = line.substring(0, line.length() - 1);
            String t = line.trim();
            if (t.length() > 2 && t.startsWith("[") && t.endsWith("]") && t.charAt(1) != '[') {
                out.add(new Section(t.substring(1, t.length() - 1).trim().toLowerCase(Locale.ROOT),
                        new ArrayList<>()));
            } else {
                out.get(out.size() - 1).lines.add(line);
            }
        }
        return out;
    }

    private static String keyOf(String line) {
        String t = line.trim();
        if (t.isEmpty() || t.charAt(0) == '#') return "";
        int eq = t.indexOf('=');
        return eq < 0 ? "" : t.substring(0, eq).trim().toLowerCase(Locale.ROOT);
    }

    private static List<String> body(Section s) {
        List<String> l = new ArrayList<>(s.lines);
        while (!l.isEmpty() && l.get(l.size() - 1).trim().isEmpty()) l.remove(l.size() - 1);
        return l;
    }

    private static String join(List<Section> secs) {
        StringBuilder out = new StringBuilder();
        for (Section s : secs) {
            if (!s.name.isEmpty()) {
                if (out.length() > 0) out.append('\n');
                out.append('[').append(s.name).append("]\n");
            }
            for (String line : body(s)) out.append(line).append('\n');
        }
        return out.toString();
    }

    private static Section find(List<Section> secs, String name) {
        for (Section s : secs) if (s.name.equals(name)) return s;
        return null;
    }

    static String extract(String gameToml) {
        List<Section> game = parse(gameToml);
        List<Section> out = new ArrayList<>();
        out.add(new Section("", new ArrayList<>()));
        for (String line : game.get(0).lines)
            if (keyOf(line).equals("settings_format")) out.get(0).lines.add(line);
        for (Section s : game) {
            if (WHOLE_SECTIONS.contains(s.name)) {
                out.add(new Section(s.name, body(s)));
            } else if (s.name.equals("controller")) {
                Section c = new Section("controller", new ArrayList<>());
                for (String line : s.lines) {
                    String k = keyOf(line);
                    if (!k.isEmpty() && !GAME_CONTROLLER_KEYS.contains(k)) c.lines.add(line);
                }
                if (!c.lines.isEmpty()) out.add(c);
            }
        }
        return join(out);
    }

    static String merge(String gameToml, String sharedToml) {
        List<Section> game = parse(gameToml);
        List<Section> shared = parse(sharedToml);
        if (gameToml.trim().isEmpty()) game.set(0, shared.get(0));

        List<Section> out = new ArrayList<>();
        for (Section s : game) {
            if (WHOLE_SECTIONS.contains(s.name)) {
                Section sh = find(shared, s.name);
                if (sh != null) out.add(sh);
            } else {
                out.add(s);
            }
        }
        for (Section sh : shared)
            if (WHOLE_SECTIONS.contains(sh.name) && find(out, sh.name) == null) out.add(sh);

        List<String> sharedCtrl = new ArrayList<>();
        Section shc = find(shared, "controller");
        if (shc != null)
            for (String line : shc.lines) {
                String k = keyOf(line);
                if (!k.isEmpty() && !GAME_CONTROLLER_KEYS.contains(k)) sharedCtrl.add(line);
            }
        boolean haveCtrl = false;
        for (int i = 0; i < out.size(); i++) {
            Section s = out.get(i);
            if (!s.name.equals("controller")) continue;
            haveCtrl = true;
            List<String> lines = new ArrayList<>(sharedCtrl);
            for (String line : s.lines) {
                String k = keyOf(line);
                if (k.isEmpty() ? !line.trim().isEmpty() : GAME_CONTROLLER_KEYS.contains(k)) lines.add(line);
            }
            out.set(i, new Section("controller", lines));
        }
        if (!haveCtrl && !sharedCtrl.isEmpty()) out.add(new Section("controller", sharedCtrl));
        return join(out);
    }

    // ---- Dateien ---------------------------------------------------------

    private static String read(File f) throws IOException {
        return new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8);
    }

    private static void write(File f, String text) throws IOException {
        File parent = f.getParentFile();
        if (parent != null && !parent.isDirectory() && !parent.mkdirs()) throw new IOException("mkdir " + parent);
        File tmp = new File(f.getPath() + ".tmp");
        Files.write(tmp.toPath(), text.getBytes(StandardCharsets.UTF_8));
        Files.move(tmp.toPath(), f.toPath(), StandardCopyOption.REPLACE_EXISTING,
                StandardCopyOption.ATOMIC_MOVE);
    }

    private static void copyIfPresent(File from, File to) throws IOException {
        if (from.isFile()) write(to, read(from));
    }
}
