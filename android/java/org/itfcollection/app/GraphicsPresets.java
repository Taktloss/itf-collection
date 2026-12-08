package org.itfcollection.app;

import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

/**
 * Grafik-Presets, Gegenstück zu launcher/src/graphics_presets.cpp
 * (docs/DECISIONS.md, „Grafik-Presets aus einer gemeinsamen Datei“). Liest
 * shared/graphics_presets.toml (im APK unter assets/games/&lt;id&gt;/) und
 * schreibt ein Preset in [video] der gemeinsamen settings.toml. Der Leser
 * kennt nur das Format dieser Datei.
 */
final class GraphicsPresets {
    private GraphicsPresets() {}

    /** Auf Android beim ersten Start gesetzt. */
    static final String MOBILE_DEFAULT = "handy";

    static final class Preset {
        final String name;
        String label = "";
        /** Schlüssel aus [video] und Wert wie in TOML geschrieben ("\"2x\"" oder "true"). */
        final List<String[]> values = new ArrayList<>();
        Preset(String name) { this.name = name; }
    }

    private static String stripComment(String line) {
        boolean quoted = false;
        for (int i = 0; i < line.length(); i++) {
            char c = line.charAt(i);
            if (c == '"') quoted = !quoted;
            else if (c == '#' && !quoted) return line.substring(0, i);
        }
        return line;
    }

    private static String[] lines(String text) {
        String[] l = text.split("\n", -1);
        for (int i = 0; i < l.length; i++)
            if (l[i].endsWith("\r")) l[i] = l[i].substring(0, l[i].length() - 1);
        // Ein abschließender Zeilenumbruch ergibt keine eigene Zeile.
        if (l.length > 0 && l[l.length - 1].isEmpty()) {
            String[] s = new String[l.length - 1];
            System.arraycopy(l, 0, s, 0, s.length);
            return s;
        }
        return l;
    }

    private static String sectionOf(String line) {
        String t = stripComment(line).trim();
        if (t.length() > 2 && t.startsWith("[") && t.endsWith("]") && t.charAt(1) != '[')
            return t.substring(1, t.length() - 1).trim();
        return "";
    }

    /** {key, value} oder null. */
    private static String[] splitKv(String line) {
        String t = stripComment(line).trim();
        int eq = t.indexOf('=');
        if (t.isEmpty() || eq < 0) return null;
        String k = t.substring(0, eq).trim();
        return k.isEmpty() ? null : new String[] { k, t.substring(eq + 1).trim() };
    }

    private static boolean isString(String v) {
        return v.length() >= 2 && v.startsWith("\"") && v.endsWith("\"")
                && v.indexOf('"', 1) == v.length() - 1;
    }

    private static String normal(String v) {
        return isString(v) ? v.substring(1, v.length() - 1) : v;
    }

    /** Fehlerhafte Datei: IllegalArgumentException mit Grund. */
    static List<Preset> parse(String text) {
        List<String> order = null;
        List<Preset> tables = new ArrayList<>();
        for (String line : lines(text)) {
            String sec = sectionOf(line);
            if (!sec.isEmpty()) { tables.add(new Preset(sec)); continue; }
            String[] kv = splitKv(line);
            if (kv == null) {
                if (!stripComment(line).trim().isEmpty())
                    throw new IllegalArgumentException("Zeile nicht lesbar: " + line);
                continue;
            }
            if (tables.isEmpty()) {
                String v = kv[1];
                if (!kv[0].equals("order") || !v.startsWith("[") || !v.endsWith("]"))
                    throw new IllegalArgumentException("unbekannter Schlüssel " + kv[0]);
                order = new ArrayList<>();
                for (String item : v.substring(1, v.length() - 1).split(",")) {
                    item = item.trim();
                    if (item.isEmpty()) continue;
                    if (!isString(item)) throw new IllegalArgumentException("order enthält " + item);
                    order.add(normal(item));
                }
                continue;
            }
            Preset t = tables.get(tables.size() - 1);
            if (kv[0].equals("label")) {
                if (!isString(kv[1])) throw new IllegalArgumentException("[" + t.name + "] label");
                t.label = normal(kv[1]);
            } else if (isString(kv[1]) || kv[1].equals("true") || kv[1].equals("false")) {
                t.values.add(kv);
            } else {
                throw new IllegalArgumentException("[" + t.name + "] " + kv[0]);
            }
        }
        if (order == null) throw new IllegalArgumentException("kein order");
        List<Preset> out = new ArrayList<>();
        Set<String> seen = new HashSet<>();
        for (String name : order) {
            if (!seen.add(name)) throw new IllegalArgumentException(name + " doppelt");
            Preset found = null;
            for (Preset t : tables) if (t.name.equals(name)) found = t;
            if (found == null) throw new IllegalArgumentException("keine Tabelle [" + name + "]");
            if (found.label.isEmpty() || found.values.isEmpty())
                throw new IllegalArgumentException("[" + name + "] unvollständig");
            out.add(found);
        }
        return out;
    }

    /** Index des ersten Presets, dessen Werte alle so in [video] stehen, sonst -1. */
    static int match(List<Preset> presets, String settingsToml) {
        List<String[]> video = new ArrayList<>();
        boolean inVideo = false;
        for (String line : lines(settingsToml)) {
            String sec = sectionOf(line);
            if (!sec.isEmpty()) { inVideo = sec.equals("video"); continue; }
            String[] kv = splitKv(line);
            if (inVideo && kv != null) video.add(new String[] { kv[0], normal(kv[1]) });
        }
        for (int i = 0; i < presets.size(); i++) {
            boolean all = true;
            for (String[] kv : presets.get(i).values) {
                boolean hit = false;
                for (String[] cur : video)
                    if (cur[0].equals(kv[0])) hit = cur[1].equals(normal(kv[1]));
                if (!hit) { all = false; break; }
            }
            if (all) return i;
        }
        return -1;
    }

    /** settingsToml mit den Werten des Presets in [video]. */
    static String apply(String settingsToml, Preset preset) {
        List<String> l = new ArrayList<>();
        for (String s : lines(settingsToml)) l.add(s);
        int head = -1, last = -1;
        for (int i = 0; i < l.size(); i++) {
            String sec = sectionOf(l.get(i));
            if (!sec.isEmpty()) {
                if (head >= 0) break;
                if (sec.equals("video")) { head = i; last = i; }
                continue;
            }
            if (head >= 0 && !l.get(i).trim().isEmpty()) last = i;
        }
        if (head < 0) {
            while (!l.isEmpty() && l.get(l.size() - 1).trim().isEmpty()) l.remove(l.size() - 1);
            if (!l.isEmpty()) l.add("");
            l.add("[video]");
            head = last = l.size() - 1;
        }
        for (String[] kv : preset.values) {
            String row = kv[0] + " = " + kv[1];
            boolean replaced = false;
            for (int i = head + 1; i <= last; i++) {
                String[] cur = splitKv(l.get(i));
                if (cur != null && cur[0].equals(kv[0])) { l.set(i, row); replaced = true; }
            }
            if (!replaced) l.add(++last, row);
        }
        StringBuilder out = new StringBuilder();
        for (String s : l) out.append(s).append('\n');
        return out.toString();
    }
}
