package org.itfcollection.app;

import android.content.ContentResolver;
import android.content.Context;
import android.content.res.AssetManager;
import android.database.Cursor;
import android.net.Uri;
import android.provider.OpenableColumns;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * Beschreibbarer Ordner pro Spiel: files/games/&lt;id&gt;/ im App-Speicher.
 * Gleiches Muster wie tools/appimage/AppRun am Desktop: Dateien aus dem APK
 * werden hineinkopiert, Einstellungen und Spielstände bleiben erhalten.
 * Die Disc wird einmal per Dokumentenwähler nach disc/ kopiert und in
 * disc.cfg eingetragen; dann fragt das Spiel beim Start nicht mehr.
 */
final class GameData {
    private GameData() {}

    static File dataDir(Context ctx, String id) {
        return new File(ctx.getFilesDir(), "games/" + id);
    }

    /** Das APK enthält dieses Spiel (assets/games/&lt;id&gt;/game.toml). */
    static boolean isBuilt(Context ctx, String id) {
        try {
            for (String name : ctx.getAssets().list("games/" + id)) {
                if (name.equals("game.toml")) return true;
            }
        } catch (IOException ignored) {
        }
        return false;
    }

    // ---- Dateien aus dem APK -------------------------------------------

    /** Kopiert die Spieldateien aus dem APK, wenn es neu installiert wurde. */
    static void syncAssets(Context ctx, String id) throws Exception {
        File dir = dataDir(ctx, id);
        if (!dir.isDirectory() && !dir.mkdirs()) throw new IOException("mkdir " + dir);
        long stamp = ctx.getPackageManager()
                .getPackageInfo(ctx.getPackageName(), 0).lastUpdateTime;
        File stampFile = new File(dir, ".apk-stamp");
        if (Long.toString(stamp).equals(readFirstLine(stampFile))) return;

        AssetManager am = ctx.getAssets();
        String root = "games/" + id;
        for (String name : am.list(root)) {
            String src = root + "/" + name;
            File dst = new File(dir, name);
            if (name.equals("keybinds.ini")) {
                // Gehört nach dem ersten Start dem Spieler.
                if (!dst.exists()) copyAsset(am, src, dst);
            } else if (name.equals("mods")) {
                // Nur mods/bundled gehört dem Paket; eigene Mods und die
                // Auswahl (state.toml) bleiben.
                deleteTree(new File(dst, "bundled"));
                copyAssetTree(am, src, dst, false);
            } else {
                copyAssetTree(am, src, dst, true);
            }
        }
        writeText(stampFile, Long.toString(stamp) + "\n");
    }

    private static boolean isAssetDir(AssetManager am, String path) throws IOException {
        String[] children = am.list(path);
        return children != null && children.length > 0;
    }

    private static void copyAssetTree(AssetManager am, String src, File dst, boolean overwrite)
            throws IOException {
        if (isAssetDir(am, src)) {
            if (!dst.isDirectory() && !dst.mkdirs()) throw new IOException("mkdir " + dst);
            for (String child : am.list(src)) {
                copyAssetTree(am, src + "/" + child, new File(dst, child), overwrite);
            }
        } else if (overwrite || !dst.exists()) {
            copyAsset(am, src, dst);
        }
    }

    private static void copyAsset(AssetManager am, String src, File dst) throws IOException {
        try (InputStream in = am.open(src)) {
            copyToFile(in, dst);
        }
    }

    // ---- Disc ----------------------------------------------------------

    /** Die eingetragene Disc, oder null, wenn keine (mehr) da ist. */
    static File disc(Context ctx, String id) {
        File dir = dataDir(ctx, id);
        String line = readFirstLine(new File(dir, "disc.cfg"));
        if (line == null || line.isEmpty()) return null;
        File f = new File(line);
        if (!f.isAbsolute()) f = new File(dir, line);
        return f.isFile() ? f : null;
    }

    /**
     * Kopiert die gewählten Dateien nach disc/ und trägt die Hauptdatei in
     * disc.cfg ein (.cue vor .chd vor .iso vor .bin). Bei einer .cue müssen
     * alle darin genannten Dateien mit ausgewählt sein.
     *
     * @return Name der Hauptdatei
     */
    static String importDisc(Context ctx, String id, List<Uri> uris, Progress progress)
            throws IOException {
        File dir = dataDir(ctx, id);
        File discDir = new File(dir, "disc");
        File tmpDir = new File(dir, "disc.import");
        deleteTree(tmpDir);
        if (!tmpDir.mkdirs()) throw new IOException("mkdir " + tmpDir);

        ContentResolver cr = ctx.getContentResolver();
        List<String> names = new ArrayList<>();
        long sum = 0;
        for (Uri u : uris) sum += Math.max(0, querySize(cr, u));
        final long total = sum;
        final long[] done = { 0 };
        for (Uri u : uris) {
            String name = sanitize(queryName(cr, u));
            names.add(name);
            try (InputStream in = cr.openInputStream(u)) {
                if (in == null) throw new IOException("Datei nicht lesbar: " + name);
                copyToFile(in, new File(tmpDir, name), n -> {
                    done[0] += n;
                    if (progress != null) progress.update(done[0], total);
                });
            }
        }

        String main = pickMain(names);
        if (main == null) throw new IOException("Keine .cue, .chd, .iso oder .bin ausgewählt.");
        if (main.toLowerCase(Locale.ROOT).endsWith(".cue")) {
            for (String ref : cueFiles(new File(tmpDir, main))) {
                if (!new File(tmpDir, ref).isFile()) {
                    deleteTree(tmpDir);
                    throw new IOException("Die .cue verweist auf \"" + ref
                            + "\". Bitte die .cue zusammen mit allen .bin-Dateien auswählen.");
                }
            }
        }

        // Erst nach vollständigem Kopieren die alte Disc ersetzen.
        deleteTree(discDir);
        if (!tmpDir.renameTo(discDir)) throw new IOException("rename " + tmpDir);
        writeText(new File(dir, "disc.cfg"), "disc/" + main + "\n");
        return main;
    }

    interface Progress {
        void update(long done, long total);
    }

    private static String pickMain(List<String> names) {
        for (String ext : new String[] { ".cue", ".chd", ".iso", ".bin" }) {
            for (String n : names) {
                if (n.toLowerCase(Locale.ROOT).endsWith(ext)) return n;
            }
        }
        return null;
    }

    private static List<String> cueFiles(File cue) throws IOException {
        List<String> out = new ArrayList<>();
        Pattern p = Pattern.compile("^\\s*FILE\\s+\"([^\"]+)\"", Pattern.CASE_INSENSITIVE);
        try (BufferedReader r = new BufferedReader(new InputStreamReader(
                new FileInputStream(cue), StandardCharsets.UTF_8))) {
            String line;
            while ((line = r.readLine()) != null) {
                Matcher m = p.matcher(line);
                if (m.find()) out.add(new File(m.group(1)).getName());
            }
        }
        return out;
    }

    private static String queryName(ContentResolver cr, Uri u) {
        try (Cursor c = cr.query(u, new String[] { OpenableColumns.DISPLAY_NAME },
                null, null, null)) {
            if (c != null && c.moveToFirst() && !c.isNull(0)) return c.getString(0);
        }
        String last = u.getLastPathSegment();
        return last != null ? last : "disc.bin";
    }

    private static long querySize(ContentResolver cr, Uri u) {
        try (Cursor c = cr.query(u, new String[] { OpenableColumns.SIZE }, null, null, null)) {
            if (c != null && c.moveToFirst() && !c.isNull(0)) return c.getLong(0);
        }
        return -1;
    }

    /** Nur den Dateinamen behalten, keine Pfadtrenner. */
    private static String sanitize(String name) {
        String n = new File(name).getName().replace('\\', '_').replace(':', '_');
        return n.isEmpty() ? "disc.bin" : n;
    }

    // ---- Hilfen --------------------------------------------------------

    private interface Counter {
        void add(long n);
    }

    private static void copyToFile(InputStream in, File dst) throws IOException {
        copyToFile(in, dst, null);
    }

    private static void copyToFile(InputStream in, File dst, Counter counter) throws IOException {
        File parent = dst.getParentFile();
        if (parent != null && !parent.isDirectory() && !parent.mkdirs()) {
            throw new IOException("mkdir " + parent);
        }
        File tmp = new File(dst.getPath() + ".part");
        try (OutputStream out = new FileOutputStream(tmp)) {
            byte[] buf = new byte[1 << 16];
            int n;
            while ((n = in.read(buf)) > 0) {
                out.write(buf, 0, n);
                if (counter != null) counter.add(n);
            }
        }
        if (dst.exists() && !dst.delete()) throw new IOException("delete " + dst);
        if (!tmp.renameTo(dst)) throw new IOException("rename " + tmp);
    }

    static String readFirstLine(File f) {
        if (!f.isFile()) return null;
        try (BufferedReader r = new BufferedReader(new InputStreamReader(
                new FileInputStream(f), StandardCharsets.UTF_8))) {
            String line = r.readLine();
            return line == null ? null : line.trim();
        } catch (IOException e) {
            return null;
        }
    }

    private static void writeText(File f, String text) throws IOException {
        try (OutputStream out = new FileOutputStream(f)) {
            out.write(text.getBytes(StandardCharsets.UTF_8));
        }
    }

    static void deleteTree(File f) {
        if (f == null || !f.exists()) return;
        File[] children = f.listFiles();
        if (children != null) for (File c : children) deleteTree(c);
        //noinspection ResultOfMethodCallIgnored
        f.delete();
    }
}
