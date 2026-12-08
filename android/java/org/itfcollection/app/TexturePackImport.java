package org.itfcollection.app;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Enumeration;
import java.util.List;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipException;
import java.util.zip.ZipFile;

/**
 * Texturpaket importieren und entfernen
 * (docs/superpowers/specs/2026-12-08-texturpaket-import-design.md).
 * Dieselben Regeln wie launcher/src/texture_pack_rules.cpp und
 * texture_pack_import.cpp; beide Tests prüfen dieselben Fälle
 * (android/tests/run_tests.sh). Ohne android.*-Klassen, damit der Test am PC läuft.
 *
 * Ziel ist der Standardordner der psxrecomp-Runtime:
 * &lt;Spielordner&gt;/mods/texture-packs/&lt;Seriennummer&gt;/ mit replacements/,
 * dumps/ und config.yaml. dumps/ bleibt immer unberührt.
 */
final class TexturePackImport {
    private TexturePackImport() {}

    static final String PACKAGE = "psx.enhancement.hd-textures";

    /** Dateien einer Quelle (ZIP, Ordner, Dokumentbaum), Pfade '/'-getrennt. */
    interface Source extends java.io.Closeable {
        List<String> paths() throws IOException;
        InputStream open(String path) throws IOException;

        @Override
        default void close() throws IOException {}
    }

    interface Progress {
        void update(long done, long total);
    }

    static final class Copy {
        final String source, target;

        Copy(String source, String target) {
            this.source = source;
            this.target = target;
        }
    }

    // ---- Regeln -------------------------------------------------------------

    private static String lower(String s) {
        return s.toLowerCase(Locale.ROOT);
    }

    private static boolean isImage(String name) {
        String n = lower(name);
        return n.endsWith(".png") || n.endsWith(".jpg") || n.endsWith(".jpeg") || n.endsWith(".webp");
    }

    private static boolean isConfig(String name) {
        return lower(name).equals("config.yaml");
    }

    private static String join(List<String> seg, int from, int to) {
        return String.join("/", seg.subList(from, to));
    }

    /**
     * Wählt aus allen Dateipfaden der Quelle die Kopien. Wirft bei absolutem
     * Pfad, Segment "..", keinem einzigen Bild.
     */
    static List<Copy> plan(List<String> paths) throws IOException {
        List<String> sources = new ArrayList<>();
        List<List<String>> files = new ArrayList<>();
        for (String path : paths) {
            String p = path.replace('\\', '/');
            if (p.isEmpty() || p.endsWith("/")) continue;
            if (p.startsWith("/") || (p.length() >= 2 && p.charAt(1) == ':'))
                throw new IOException("Unzulässiger Pfad im Paket: " + path);
            List<String> seg = new ArrayList<>();
            for (String part : p.split("/", -1)) {
                // ".." und Laufwerksangaben („C:“) mitten im Pfad.
                if (part.equals("..") || part.contains(":")) throw new IOException("Unzulässiger Pfad im Paket: " + path);
                if (!part.isEmpty() && !part.equals(".")) seg.add(part);
            }
            if (seg.isEmpty()) continue;
            if (seg.get(0).equals("__MACOSX") || seg.get(seg.size() - 1).startsWith("._")) continue;
            sources.add(path);
            files.add(seg);
        }

        // Flachster Ordner "replacements" (Groß-/Kleinschreibung egal).
        int best = Integer.MAX_VALUE;
        List<String> prefix = null;
        for (List<String> f : files) {
            for (int i = 0; i + 1 < f.size() && i < best; i++) {
                if (lower(f.get(i)).equals("replacements")) {
                    best = i;
                    prefix = f.subList(0, i);
                    break;
                }
            }
        }

        List<Copy> copies = new ArrayList<>();
        int images = 0;
        if (prefix != null) {
            for (int k = 0; k < files.size(); k++) {
                List<String> f = files.get(k);
                if (f.size() <= best || !f.subList(0, best).equals(prefix)) continue;
                if (f.size() > best + 1 && lower(f.get(best)).equals("replacements")
                        && isImage(f.get(f.size() - 1))) {
                    copies.add(new Copy(sources.get(k), "replacements/" + join(f, best + 1, f.size())));
                    images++;
                } else if (f.size() == best + 1 && isConfig(f.get(best))) {
                    copies.add(new Copy(sources.get(k), "config.yaml"));
                }
            }
        } else {
            // Ein gemeinsamer oberster Ordner (z. B. SLES-02448/) fällt weg.
            int skip = 0;
            if (!files.isEmpty() && files.get(0).size() > 1) {
                skip = 1;
                for (List<String> f : files)
                    if (f.size() < 2 || !f.get(0).equals(files.get(0).get(0))) skip = 0;
            }
            for (int k = 0; k < files.size(); k++) {
                List<String> f = files.get(k);
                if (lower(f.get(skip)).equals("dumps") && f.size() > skip + 1) continue;
                if (isImage(f.get(f.size() - 1))) {
                    copies.add(new Copy(sources.get(k), "replacements/" + join(f, skip, f.size())));
                    images++;
                } else if (f.size() == skip + 1 && isConfig(f.get(skip))) {
                    copies.add(new Copy(sources.get(k), "config.yaml"));
                }
            }
        }
        if (images == 0) throw new IOException("Das Paket enthält keine Bilder (png, jpg, webp).");
        return copies;
    }

    private static String valueOf(String line, String key) {
        String t = line.trim();
        if (!t.startsWith(key)) return "";
        String rest = t.substring(key.length()).trim();
        if (!rest.startsWith("=")) return "";
        return rest.substring(1).trim();
    }

    /**
     * Ersetzt in state.toml alle Sätze von psx.enhancement.hd-textures und
     * hängt bei enabled einen frischen Satz an (Ersatzbilder an, Dump aus).
     */
    static String setHdTextures(String stateText, boolean enabled, String version) {
        final String nl = stateText.contains("\r\n") ? "\r\n" : "\n";
        final String quoted = "\"" + PACKAGE + "\"";

        // Blöcke: Vorspann, dann je Kopfzeile. [package.x]/[feature.x] gehören
        // zum vorigen [[package]]/[[feature]].
        List<String> kinds = new ArrayList<>();
        List<StringBuilder> texts = new ArrayList<>();
        List<Boolean> drop = new ArrayList<>();
        kinds.add("");
        texts.add(new StringBuilder());
        drop.add(false);
        int pos = 0;
        while (pos < stateText.length()) {
            int end = stateText.indexOf('\n', pos);
            end = end < 0 ? stateText.length() : end + 1;
            String line = stateText.substring(pos, end);
            pos = end;
            String t = line.trim();
            int last = kinds.size() - 1;
            if (t.startsWith("[")) {
                boolean sub = (t.startsWith("[package.") && kinds.get(last).equals("package"))
                        || (t.startsWith("[feature.") && kinds.get(last).equals("feature"));
                if (!sub) {
                    kinds.add(t.equals("[[package]]") ? "package" : t.equals("[[feature]]") ? "feature" : "other");
                    texts.add(new StringBuilder());
                    drop.add(false);
                    last++;
                }
            } else if (kinds.get(last).equals("package") && valueOf(line, "id").equals(quoted)) {
                drop.set(last, true);
            } else if (kinds.get(last).equals("feature") && valueOf(line, "package_id").equals(quoted)) {
                drop.set(last, true);
            }
            texts.get(last).append(line);
        }

        StringBuilder out = new StringBuilder();
        for (int i = 0; i < texts.size(); i++)
            if (!drop.get(i)) out.append(texts.get(i));
        // Leerzeilen am Ende weg, damit wiederholtes Umschalten nichts anhäuft.
        int n = out.length();
        while (n > 0 && (out.charAt(n - 1) == '\n' || out.charAt(n - 1) == '\r')) n--;
        out.setLength(n);
        if (out.toString().trim().isEmpty()) {
            out.setLength(0);
            out.append("format_version = 2");
        }
        out.append(nl);

        if (enabled) {
            out.append(nl).append("[[package]]").append(nl).append("id = ").append(quoted).append(nl);
            if (!version.isEmpty()) out.append("version = \"").append(version).append("\"").append(nl);
            out.append(nl).append("[[feature]]").append(nl)
                    .append("package_id = ").append(quoted).append(nl)
                    .append("id = \"hd-textures\"").append(nl)
                    .append("enabled = true").append(nl)
                    .append("[feature.values]").append(nl)
                    .append("dump = \"false\"").append(nl)
                    .append("replacements = \"true\"").append(nl);
        }
        return out.toString();
    }

    // ---- Quellen --------------------------------------------------------------

    /** ZIP-Datei; der Aufrufer schließt die Quelle (try-with-resources). */
    static Source zipSource(File zip) throws IOException {
        final ZipFile z;
        try {
            z = new ZipFile(zip);
        } catch (ZipException e) {
            throw unsupported("ZIP-Datei", e);
        }
        return new Source() {
            @Override
            public List<String> paths() {
                List<String> names = new ArrayList<>();
                Enumeration<? extends ZipEntry> e = z.entries();
                while (e.hasMoreElements()) names.add(e.nextElement().getName());
                return names;
            }

            @Override
            public InputStream open(String path) throws IOException {
                ZipEntry e = z.getEntry(path);
                if (e == null) throw new IOException("Eintrag fehlt: " + path);
                if (e.getMethod() != ZipEntry.STORED && e.getMethod() != ZipEntry.DEFLATED)
                    throw unsupported("Eintrag " + path, null);
                try {
                    return z.getInputStream(e);
                } catch (ZipException ex) {
                    throw unsupported("Eintrag " + path, ex);
                }
            }

            @Override
            public void close() throws IOException {
                z.close();
            }
        };
    }

    static Source folderSource(final File root) {
        return new Source() {
            @Override
            public List<String> paths() throws IOException {
                if (!root.isDirectory()) throw new IOException("Ordner fehlt: " + root);
                List<String> out = new ArrayList<>();
                collect(root, "", out);
                return out;
            }

            private void collect(File dir, String rel, List<String> out) {
                File[] children = dir.listFiles();
                if (children == null) return;
                for (File c : children) {
                    String r = rel.isEmpty() ? c.getName() : rel + "/" + c.getName();
                    if (c.isDirectory()) collect(c, r, out);
                    else if (c.isFile()) out.add(r);
                }
            }

            @Override
            public InputStream open(String path) throws IOException {
                return new FileInputStream(new File(root, path));
            }
        };
    }

    private static IOException unsupported(String what, Exception cause) {
        return new IOException(what + ": nicht unterstützt (verschlüsselt, unbekannte Kompression "
                + "oder ungültiger Name)" + (cause != null ? " – " + cause.getMessage() : ""));
    }

    // ---- Import und Entfernen -------------------------------------------------

    static File packDir(File gameDir, String serial) {
        return new File(gameDir, "mods/texture-packs/" + serial);
    }

    /** Name des Versionsordners unter mods/bundled/psx.enhancement.hd-textures/, sonst leer. */
    static String bundledVersion(File gameDir) {
        File[] dirs = new File(gameDir, "mods/bundled/" + PACKAGE).listFiles(File::isDirectory);
        return dirs != null && dirs.length == 1 ? dirs[0].getName() : "";
    }

    /** replacements/ enthält mindestens ein Bild. */
    static boolean present(File gameDir, String serial) {
        File dir = new File(packDir(gameDir, serial), "replacements");
        List<String> paths = new ArrayList<>();
        try {
            for (String p : folderSource(dir).paths()) paths.add("replacements/" + p);
            return !paths.isEmpty() && !plan(paths).isEmpty();
        } catch (IOException e) {
            return false;
        }
    }

    static void deleteTree(File f) {
        File[] children = f.listFiles();
        if (children != null) for (File c : children) deleteTree(c);
        f.delete();
    }

    private static void copy(InputStream in, File dst) throws IOException {
        File parent = dst.getParentFile();
        if (!parent.isDirectory() && !parent.mkdirs()) throw new IOException("mkdir " + parent);
        try (InputStream i = in; OutputStream o = new FileOutputStream(dst)) {
            byte[] buf = new byte[1 << 16];
            int n;
            while ((n = i.read(buf)) > 0) o.write(buf, 0, n);
        }
    }

    private static void writeState(File gameDir, boolean enabled) throws IOException {
        File mods = new File(gameDir, "mods");
        File state = new File(mods, "state.toml");
        String text = "";
        if (state.isFile()) {
            try (InputStream in = new FileInputStream(state)) {
                ByteArrayOutputStream b = new ByteArrayOutputStream();
                byte[] buf = new byte[8192];
                int n;
                while ((n = in.read(buf)) > 0) b.write(buf, 0, n);
                text = new String(b.toByteArray(), StandardCharsets.UTF_8);
            }
        }
        String out = setHdTextures(text, enabled, bundledVersion(gameDir));
        File tmp = new File(mods, "state.toml.tmp");
        copy(new java.io.ByteArrayInputStream(out.getBytes(StandardCharsets.UTF_8)), tmp);
        if (!tmp.renameTo(state)) {
            tmp.delete();
            throw new IOException("Mod-Auswahl (state.toml) lässt sich nicht speichern.");
        }
    }

    /**
     * Importiert das Paket und schaltet das Mod „HD Texture Packs“ mit
     * Ersatzbildern ein. Bei Fehler bleibt ein vorhandenes Paket unverändert.
     * @return Anzahl der übernommenen Bilder
     */
    static int importPack(Source src, File gameDir, String serial, Progress progress) throws IOException {
        List<Copy> copies = plan(src.paths());
        File pack = packDir(gameDir, serial);
        File tmp = new File(pack, "replacements.import-tmp");
        File replacements = new File(pack, "replacements");
        File old = new File(pack, "replacements.old");
        File config = new File(pack, "config.yaml");
        File configNew = new File(pack, "config.yaml.new");
        File configOld = new File(pack, "config.yaml.old");
        // Reste eines früheren, unterbrochenen Imports.
        deleteTree(tmp);
        deleteTree(old);
        configNew.delete();
        configOld.delete();
        if (!tmp.mkdirs()) throw new IOException("Paketordner lässt sich nicht anlegen: " + pack);
        int done = 0, images = 0;
        boolean hasConfig = false;
        try {
            for (Copy c : copies) {
                boolean isConfig = c.target.equals("config.yaml");
                File target = isConfig ? configNew
                        : new File(tmp, c.target.substring("replacements/".length()));
                try {
                    copy(src.open(c.source), target);
                } catch (ZipException e) {
                    throw unsupported("Eintrag " + c.source, e);
                }
                hasConfig |= isConfig;
                if (!isConfig) images++;
                if (progress != null) progress.update(++done, copies.size());
            }
            // Tausch: Altes zur Seite, Neues an seine Stelle, Altes danach
            // löschen. Bei einem Fehler zurückrollen; das alte Paket bleibt ganz.
            boolean hadConfig = config.exists(), hadReplacements = replacements.exists();
            if (hadConfig && !config.renameTo(configOld))
                throw new IOException("config.yaml lässt sich nicht ersetzen.");
            if (hadReplacements && !replacements.renameTo(old)) {
                if (hadConfig) configOld.renameTo(config);
                throw new IOException("Altes Paket lässt sich nicht ersetzen.");
            }
            if (!tmp.renameTo(replacements)) {
                if (hadReplacements) old.renameTo(replacements);
                if (hadConfig) configOld.renameTo(config);
                throw new IOException("Paket lässt sich nicht übernehmen.");
            }
            if (hasConfig) configNew.renameTo(config);
            deleteTree(old);
            configOld.delete();
        } catch (IOException e) {
            deleteTree(tmp);
            configNew.delete();
            throw e;
        }
        writeState(gameDir, true);
        return images;
    }

    /** Löscht replacements/ und config.yaml und schaltet das Mod aus; dumps/ bleibt. */
    static void removePack(File gameDir, String serial) throws IOException {
        File pack = packDir(gameDir, serial);
        deleteTree(new File(pack, "replacements"));
        new File(pack, "config.yaml").delete();
        writeState(gameDir, false);
    }
}
