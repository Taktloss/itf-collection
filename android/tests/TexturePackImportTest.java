package org.itfcollection.app;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Random;
import java.util.zip.Deflater;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

/**
 * Test von TexturePackImport mit denselben Fällen wie die Launcher-Tests
 * (launcher/tests/test_texture_pack_rules.cpp, test_texture_pack_import.cpp).
 * Läuft am PC: android/tests/run_tests.sh.
 */
public final class TexturePackImportTest {
    private static int failures = 0;

    private static void check(boolean ok, String what) {
        if (!ok) {
            System.out.println("FEHLER: " + what);
            failures++;
        }
    }

    private static List<String> targets(String... paths) {
        try {
            List<String> t = new ArrayList<>();
            for (TexturePackImport.Copy c : TexturePackImport.plan(Arrays.asList(paths))) t.add(c.target);
            return t;
        } catch (IOException e) {
            return null;
        }
    }

    private static String rejected(String... paths) {
        try {
            TexturePackImport.plan(Arrays.asList(paths));
            return null;
        } catch (IOException e) {
            return e.getMessage();
        }
    }

    private static int count(String s, String what) {
        int n = 0;
        for (int p = s.indexOf(what); p >= 0; p = s.indexOf(what, p + 1)) n++;
        return n;
    }

    static final String WIDESCREEN =
            "# Mod-Auswahl\n"
            + "format_version = 2\n"
            + "\n"
            + "[[package]]\n"
            + "id = \"itf.enhancement.widescreen\"\n"
            + "version = \"1.0.0\"\n"
            + "\n"
            + "[[feature]]\n"
            + "package_id = \"itf.enhancement.widescreen\"\n"
            + "id = \"widescreen\"\n"
            + "enabled = true\n"
            + "[feature.values]\n"
            + "aspect = \"16:9\"\n";

    static final String OLD_HD =
            "\n[[package]]\n"
            + "id = \"psx.enhancement.hd-textures\"\n"
            + "version = \"0.9.0\"\n"
            + "\n[[feature]]\n"
            + "package_id = \"psx.enhancement.hd-textures\"\n"
            + "id = \"hd-textures\"\n"
            + "enabled = false\n"
            + "[feature.values]\n"
            + "dump = \"true\"\n"
            + "[feature.resources]\n"
            + "pack = \"/x\"\n";

    private static void rules() {
        check(Arrays.asList("replacements/a.png", "replacements/sub/b.PNG", "config.yaml").equals(
                targets("pack/SLES-02448/replacements/a.png", "pack/SLES-02448/replacements/sub/b.PNG",
                        "pack/SLES-02448/config.yaml", "pack/SLES-02448/dumps/x.png")),
                "with_replacements");
        check(Arrays.asList("replacements/a.png", "replacements/b/c.webp").equals(
                targets("SLES-00333/a.png", "SLES-00333/b/c.webp", "SLES-00333/readme.txt")),
                "flat_with_top_folder");
        check(Arrays.asList("replacements/a.png", "replacements/b.jpg").equals(targets("a.png", "b.jpg")),
                "flat_no_top_folder");
        check(Arrays.asList("replacements/A.PNG").equals(targets("Replacements/A.PNG")), "case_insensitive");
        check(Arrays.asList("replacements/a.png").equals(targets("pack\\replacements\\a.png")),
                "backslash_paths");
        check(Arrays.asList("replacements/a.png").equals(
                targets("__MACOSX/replacements/._a.png", "replacements/a.png", "replacements/._b.png")),
                "macos_junk");
        check(rejected("replacements/../../evil.png") != null, "rejects_dotdot");
        check(rejected("/etc/a.png") != null, "rejects_absolute (/)");
        check(rejected("C:/a.png") != null, "rejects_absolute (C:)");
        check(rejected("pack/replacements/C:/evil.png") != null, "rejects_drive_segment (C:/)");
        check(rejected("pack/replacements/D:evil.png") != null, "rejects_drive_segment (D:name)");
        check(rejected("top\\C:\\Users\\x\\evil.png") != null, "rejects_drive_segment (Backslash)");
        String err = rejected("readme.txt");
        check(err != null && err.contains("keine Bilder"), "rejects_no_images");

        String in = WIDESCREEN + OLD_HD;
        String out = TexturePackImport.setHdTextures(in, true, "1.0.0");
        check(out.startsWith(WIDESCREEN), "state_keeps_widescreen: Widescreen zeichengleich");
        check(count(out, "id = \"hd-textures\"") == 1, "state_keeps_widescreen: genau ein Satz");
        check(!out.contains("pack ="), "state_keeps_widescreen: kein eigener Pfad");
        check(out.contains("replacements = \"true\"") && out.contains("dump = \"false\""),
                "state_keeps_widescreen: Werte");
        check(out.contains("version = \"1.0.0\"") && !out.contains("0.9.0"), "state_keeps_widescreen: Version");

        out = TexturePackImport.setHdTextures(in, false, "1.0.0");
        check(!out.contains("hd-textures"), "state_disable: Satz weg");
        check(out.startsWith(WIDESCREEN), "state_disable: Widescreen bleibt");

        out = TexturePackImport.setHdTextures("", true, "1.0.0");
        check(out.startsWith("format_version = 2") && count(out, "id = \"hd-textures\"") == 1, "state_missing");

        out = TexturePackImport.setHdTextures(in.replace("\n", "\r\n"), true, "1.0.0");
        check(out.startsWith(WIDESCREEN.replace("\n", "\r\n")) && count(out, "id = \"hd-textures\"") == 1,
                "state_crlf");

        out = TexturePackImport.setHdTextures(WIDESCREEN, true, "");
        int hd = out.indexOf("psx.enhancement.hd-textures");
        check(hd >= 0 && out.indexOf("version =", hd) < 0, "state_no_version");
    }

    // ---- Import -----------------------------------------------------------

    private static byte[] text(String s) {
        return s.getBytes(StandardCharsets.UTF_8);
    }

    private static void write(File f, byte[] data) throws IOException {
        f.getParentFile().mkdirs();
        try (FileOutputStream o = new FileOutputStream(f)) {
            o.write(data);
        }
    }

    private static byte[] read(File f) throws IOException {
        return f.isFile() ? Files.readAllBytes(f.toPath()) : null;
    }

    private static String readText(File f) throws IOException {
        byte[] b = read(f);
        return b == null ? "" : new String(b, StandardCharsets.UTF_8);
    }

    private static void zip(File f, Object... nameData) throws IOException {
        try (ZipOutputStream z = new ZipOutputStream(new FileOutputStream(f))) {
            z.setLevel(Deflater.BEST_SPEED);
            for (int i = 0; i < nameData.length; i += 2) {
                z.putNextEntry(new ZipEntry((String) nameData[i]));
                z.write((byte[]) nameData[i + 1]);
                z.closeEntry();
            }
        }
    }

    private static File makeGame(File root, String name, boolean withState) throws IOException {
        File g = new File(root, name);
        write(new File(g, "mods/bundled/psx.enhancement.hd-textures/1.0.0/manifest.toml"), text("# Test\n"));
        if (withState) write(new File(g, "mods/state.toml"), text(WIDESCREEN));
        return g;
    }

    private static boolean importOk(TexturePackImport.Source src, File game, String serial) {
        try {
            TexturePackImport.importPack(src, game, serial, null);
            return true;
        } catch (IOException e) {
            lastError = e.getMessage();
            return false;
        }
    }

    private static String lastError = "";

    private static void imports(File root) throws IOException {
        final String serial = "SLES-02448";

        // import_zip_deflate
        File game = makeGame(root, "game", true);
        File pack = new File(game, "mods/texture-packs/" + serial);
        byte[] a = new byte[4096];
        Random r = new Random(1);
        for (int i = 0; i < a.length; i++) a[i] = (byte) (r.nextInt(50) == 0 ? r.nextInt(256) : 0);
        File deflate = new File(root, "deflate.ZIP");
        zip(deflate, "pack/replacements/a.png", a, "pack/config.yaml", text("ResizeTextures: true\n"));
        int images = TexturePackImport.importPack(TexturePackImport.zipSource(deflate), game, serial, null);
        check(images == 1, "import_zip_deflate: Rückgabe");
        check(Arrays.equals(read(new File(pack, "replacements/a.png")), a), "import_zip_deflate: Bild bytegleich");
        check(new File(pack, "config.yaml").isFile(), "import_zip_deflate: config.yaml");
        String state = readText(new File(game, "mods/state.toml"));
        check(state.contains("itf.enhancement.widescreen"), "import_zip_deflate: Widescreen bleibt");
        check(state.contains("version = \"1.0.0\"\n\n[[feature]]\npackage_id = \"psx.enhancement.hd-textures\""),
                "import_zip_deflate: Version aus bundled/");
        check(state.contains("replacements = \"true\""), "import_zip_deflate: Ersatzbilder an");
        check(TexturePackImport.present(game, serial), "import_zip_deflate: present");
        check(!new File(pack, "replacements.import-tmp").exists(), "import_zip_deflate: kein Zwischenordner");

        // import_folder
        File game2 = makeGame(root, "game2", true);
        write(new File(root, "folder/a.png"), text("A"));
        write(new File(root, "folder/b/c.png"), text("C"));
        boolean ok = importOk(TexturePackImport.folderSource(new File(root, "folder")), game2, serial);
        File pack2 = new File(game2, "mods/texture-packs/" + serial);
        check(ok && readText(new File(pack2, "replacements/a.png")).equals("A")
                && readText(new File(pack2, "replacements/b/c.png")).equals("C"), "import_folder");

        // reimport_replaces
        write(new File(pack, "dumps/keep.png"), text("K"));
        File second = new File(root, "second.zip");
        zip(second, "z.png", text("Z"));
        final long[] progress = {0, 0, 0};
        TexturePackImport.importPack(TexturePackImport.zipSource(second), game, serial, (d, t) -> {
            progress[0]++;
            progress[1] = d;
            progress[2] = t;
        });
        check(!new File(pack, "replacements/a.png").exists() && new File(pack, "replacements/z.png").isFile(),
                "reimport_replaces: altes Bild weg, neues da");
        check(!new File(pack, "config.yaml").exists(), "reimport_replaces: config.yaml weg");
        check(readText(new File(pack, "dumps/keep.png")).equals("K"), "reimport_replaces: Dumps bleiben");
        check(progress[0] > 0 && progress[1] == progress[2], "reimport_replaces: Fortschritt bis zum Ende");

        // rejects_dotdot_zip
        File evil = new File(root, "evil.zip");
        zip(evil, "replacements/ok.png", text("O"), "../../evil.png", text("E"));
        ok = importOk(TexturePackImport.zipSource(evil), game, serial);
        check(!ok && !new File(game, "mods/evil.png").exists() && !new File(root, "evil.png").exists()
                && !new File(game, "evil.png").exists(), "rejects_dotdot_zip: abgelehnt, nichts geschrieben");
        check(new File(pack, "replacements/z.png").isFile(), "rejects_dotdot_zip: Paket unverändert");

        // unsupported_entry: verschlüsselter Eintrag -> deutsche Meldung, Paket unverändert
        File enc = new File(root, "enc.zip");
        zip(enc, "replacements/ok.png", text("O"), "replacements/e.png", text("E"));
        byte[] bytes = Files.readAllBytes(enc.toPath());
        for (int i = 0; i + 4 <= bytes.length; i++) {
            int sig = (bytes[i] & 0xff) | (bytes[i + 1] & 0xff) << 8 | (bytes[i + 2] & 0xff) << 16
                    | (bytes[i + 3] & 0xff) << 24;
            if (sig == 0x04034b50) bytes[i + 6] |= 1;
            if (sig == 0x02014b50) bytes[i + 8] |= 1;
        }
        Files.write(enc.toPath(), bytes);
        lastError = "";
        try (TexturePackImport.Source src = TexturePackImport.zipSource(enc)) {
            ok = importOk(src, game, serial);
        } catch (IOException e) {
            ok = false;
            lastError = e.getMessage();
        }
        check(!ok && lastError.contains("nicht unterstützt"), "unsupported_entry: Meldung (" + lastError + ")");
        check(new File(pack, "replacements/z.png").isFile() && !new File(pack, "replacements/ok.png").exists(),
                "unsupported_entry: Paket unverändert");

        // locked_old_pack: altes Paket nur teilweise löschbar -> alt ganz oder neu ganz
        File gl = makeGame(root, "gamel", true);
        File pl = new File(gl, "mods/texture-packs/" + serial);
        write(new File(pl, "replacements/a.png"), text("A"));
        write(new File(pl, "replacements/sub/b.png"), text("B"));
        write(new File(pl, "config.yaml"), text("old\n"));
        new File(pl, "replacements/sub").setWritable(false);
        File newZip = new File(root, "new.zip");
        zip(newZip, "n.png", text("N"));
        try (TexturePackImport.Source src = TexturePackImport.zipSource(newZip)) {
            ok = importOk(src, gl, serial);
        }
        boolean oldIntact = readText(new File(pl, "replacements/a.png")).equals("A")
                && readText(new File(pl, "replacements/sub/b.png")).equals("B")
                && readText(new File(pl, "config.yaml")).equals("old\n");
        boolean newInPlace = readText(new File(pl, "replacements/n.png")).equals("N")
                && !new File(pl, "replacements/a.png").exists() && !new File(pl, "config.yaml").exists();
        check((ok && newInPlace) || (!ok && oldIntact), "locked_old_pack: alt ganz oder neu ganz");
        new File(pl, "replacements/sub").setWritable(true);
        new File(pl, "replacements.old/sub").setWritable(true);

        // remove
        TexturePackImport.removePack(game, serial);
        state = readText(new File(game, "mods/state.toml"));
        check(!new File(pack, "replacements").exists(), "remove: replacements/ weg");
        check(readText(new File(pack, "dumps/keep.png")).equals("K"), "remove: Dumps bleiben");
        check(!state.contains("hd-textures") && state.contains("itf.enhancement.widescreen"), "remove: state.toml");
        check(!TexturePackImport.present(game, serial), "remove: nicht mehr present");

        // no_state_file
        File game3 = makeGame(root, "game3", false);
        ok = importOk(TexturePackImport.zipSource(deflate), game3, serial);
        state = readText(new File(game3, "mods/state.toml"));
        check(ok && state.startsWith("format_version = 2") && state.contains("psx.enhancement.hd-textures"),
                "no_state_file");
    }

    private static void deleteTree(File f) {
        File[] children = f.listFiles();
        if (children != null) for (File c : children) deleteTree(c);
        f.delete();
    }

    public static void main(String[] args) throws Exception {
        rules();
        File root = Files.createTempDirectory("itf_texture_import_test").toFile();
        try {
            imports(root);
        } catch (IOException e) {
            check(false, "Ausnahme: " + e.getMessage() + " (" + lastError + ")");
        } finally {
            deleteTree(root);
        }
        if (failures == 0) System.out.println("alle Prüfungen bestanden");
        System.exit(failures == 0 ? 0 : 1);
    }
}
