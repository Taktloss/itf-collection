package org.itfcollection.app;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.ClipData;
import android.content.Intent;
import android.content.pm.ApplicationInfo;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.graphics.Insets;
import android.os.Bundle;
import android.view.WindowInsets;
import android.util.Log;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**
 * Startseite der Collection (Gegenstück zu launcher/ am Desktop): listet die
 * Spiele, graut fehlende aus, importiert die Disc und startet das Spiel in
 * seinem eigenen Prozess. Mit Gamepad (Steuerkreuz + A) und Touch bedienbar.
 */
public class LauncherActivity extends Activity {
    private static final int REQUEST_DISC = 1;
    private static final int REQUEST_PACK_ZIP = 2;
    private static final int REQUEST_PACK_TREE = 3;
    private static final int BG = Color.rgb(15, 18, 28);
    private static final int CARD = Color.rgb(26, 31, 46);
    private static final int ACCENT = Color.rgb(38, 89, 191);

    private LinearLayout list;
    private Games.Game importing;      // Spiel, für das gerade eine Disc gewählt wird
    private boolean busy;
    private List<GraphicsPresets.Preset> presets = new ArrayList<>();

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(BG);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        int pad = dp(24);
        root.setPadding(pad, pad, pad, pad);
        // Ab targetSdk 35 zeichnet Android randlos; Status- und
        // Navigationsleiste als zusätzlichen Innenabstand berücksichtigen.
        scroll.setOnApplyWindowInsetsListener((v, insets) -> {
            Insets bars = insets.getInsets(WindowInsets.Type.systemBars()
                    | WindowInsets.Type.displayCutout());
            root.setPadding(pad + bars.left, pad + bars.top, pad + bars.right, pad + bars.bottom);
            return WindowInsets.CONSUMED;
        });

        TextView title = text("International Track & Field Collection", 24, Color.WHITE);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        root.addView(title);
        TextView hint = text("Spiel wählen. Beim ersten Mal die eigene Disc auswählen "
                + "(.cue zusammen mit den .bin-Dateien, oder .chd).", 14, Color.LTGRAY);
        hint.setPadding(0, dp(6), 0, dp(16));
        root.addView(hint);

        list = new LinearLayout(this);
        list.setOrientation(LinearLayout.VERTICAL);
        root.addView(list);
        scroll.addView(root);
        setContentView(scroll);
        loadPresets();
        handleAutostart(getIntent());
    }

    /**
     * Nur in Debug-Builds: Extra "autostart" (Spiel-ID) startet das Spiel
     * sofort und reicht "args" weiter (adb shell am start ... --es autostart
     * itf1996 --esa args a,b). Die Spiel-Activities sind nicht exportiert.
     */
    private void handleAutostart(Intent intent) {
        boolean debuggable = (getApplicationInfo().flags & ApplicationInfo.FLAG_DEBUGGABLE) != 0;
        String id = debuggable && intent != null ? intent.getStringExtra("autostart") : null;
        if (id == null) return;
        intent.removeExtra("autostart");
        for (Games.Game g : Games.ALL) {
            if (g.id.equals(id) && GameData.isBuilt(this, g.id)) {
                Intent i = new Intent(this, g.activity);
                String[] args = intent.getStringArrayExtra("args");
                if (args != null) i.putExtra("args", args);
                String[] env = intent.getStringArrayExtra("env");
                if (env != null) i.putExtra("env", env);
                startActivity(i);
            }
        }
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        handleAutostart(intent);
    }

    @Override
    protected void onResume() {
        super.onResume();
        refresh();
    }

    private void refresh() {
        list.removeAllViews();
        View firstFocus = null;
        for (Games.Game g : Games.ALL) {
            final boolean built = GameData.isBuilt(this, g.id);
            final File disc = built ? GameData.disc(this, g.id) : null;

            LinearLayout card = new LinearLayout(this);
            card.setOrientation(LinearLayout.VERTICAL);
            int p = dp(16);
            card.setPadding(p, p, p, p);
            GradientDrawable bg = new GradientDrawable();
            bg.setColor(CARD);
            bg.setCornerRadius(dp(10));
            card.setBackground(bg);
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
            lp.bottomMargin = dp(12);
            card.setLayoutParams(lp);

            TextView name = text(g.title, 18, built ? Color.WHITE : Color.GRAY);
            name.setTypeface(Typeface.DEFAULT_BOLD);
            card.addView(name);
            String status;
            if (!built) status = "nicht in dieser Installation";
            else if (disc == null) status = "Disc fehlt";
            else status = "bereit · " + disc.getName();
            card.addView(text(g.year + " · " + g.serial + " · " + status, 14, Color.LTGRAY));

            LinearLayout row = new LinearLayout(this);
            row.setOrientation(LinearLayout.HORIZONTAL);
            row.setPadding(0, dp(12), 0, 0);
            Button play = button("Spielen", built && disc != null && !busy);
            play.setOnClickListener(v -> startGame(g));
            Button pick = button(disc == null ? "Disc wählen…" : "Andere Disc…", built && !busy);
            pick.setOnClickListener(v -> pickDisc(g));
            ((LinearLayout.LayoutParams) pick.getLayoutParams()).rightMargin = 0;
            row.addView(play);
            row.addView(pick);
            card.addView(row);
            if (built) addTextureRow(card, g);
            list.addView(card);

            if (firstFocus == null && built) firstFocus = disc != null ? play : pick;
        }
        // Grafik-Preset (gilt für alle Spiele).
        if (!presets.isEmpty()) {
            LinearLayout gfxRow = new LinearLayout(this);
            gfxRow.setOrientation(LinearLayout.HORIZONTAL);
            gfxRow.setPadding(0, dp(4), 0, dp(8));
            int cur = currentPreset();
            Button gfx = button("Grafik: " + (cur >= 0 ? presets.get(cur).label : "Eigene"), !busy);
            gfx.setOnClickListener(v -> choosePreset());
            ((LinearLayout.LayoutParams) gfx.getLayoutParams()).rightMargin = 0;
            gfxRow.addView(gfx);
            list.addView(gfxRow);
        }
        // Touch-Steuerung (gilt für alle Spiele).
        LinearLayout touchRow = new LinearLayout(this);
        touchRow.setOrientation(LinearLayout.HORIZONTAL);
        touchRow.setPadding(0, dp(4), 0, 0);
        Button touch = button("Touch-Steuerung anpassen…", !busy);
        touch.setOnClickListener(v -> startActivity(new Intent(this, TouchEditorActivity.class)));
        ((LinearLayout.LayoutParams) touch.getLayoutParams()).rightMargin = 0;
        touchRow.addView(touch);
        list.addView(touchRow);

        if (firstFocus != null) firstFocus.requestFocus();
    }

    // ---- Texturpakete (docs/TEXTUREN.md) ----------------------------------

    private void addTextureRow(LinearLayout card, Games.Game g) {
        final File dir = GameData.dataDir(this, g.id);
        final boolean present = TexturePackImport.present(dir, g.serial);
        TextView label = text(present ? "Texturen: eigenes Paket" : "Texturen: original", 14, Color.LTGRAY);
        label.setPadding(0, dp(12), 0, 0);
        card.addView(label);
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setPadding(0, dp(8), 0, 0);
        Button imp = button("Texturpaket…", !busy);
        imp.setOnClickListener(v -> chooseTexturePack(g, present));
        Button remove = button("Entfernen", !busy && present);
        remove.setOnClickListener(v -> removeTexturePack(g));
        ((LinearLayout.LayoutParams) remove.getLayoutParams()).rightMargin = 0;
        row.addView(imp);
        row.addView(remove);
        card.addView(row);
    }

    private void chooseTexturePack(Games.Game g, boolean present) {
        importing = g;
        String msg = "ZIP-Datei oder Ordner wählen (z. B. ein DuckStation-Paket für " + g.serial + ").";
        if (present) msg += "\n\nDas vorhandene Texturpaket wird ersetzt. Eigene Dumps bleiben.";
        new AlertDialog.Builder(this)
                .setTitle("Texturpaket für " + g.title)
                .setMessage(msg)
                .setPositiveButton("ZIP-Datei", (d, w) -> {
                    Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                    i.addCategory(Intent.CATEGORY_OPENABLE);
                    i.setType("*/*");
                    i.putExtra(Intent.EXTRA_MIME_TYPES, new String[] {
                            "application/zip", "application/x-zip-compressed", "application/octet-stream"});
                    startActivityForResult(i, REQUEST_PACK_ZIP);
                })
                .setNeutralButton("Ordner", (d, w) ->
                        startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), REQUEST_PACK_TREE))
                .setNegativeButton("Abbrechen", null)
                .show();
    }

    private void removeTexturePack(Games.Game g) {
        new AlertDialog.Builder(this)
                .setTitle("Texturpaket entfernen")
                .setMessage("Texturpaket von " + g.title + " entfernen? Eigene Dumps bleiben.")
                .setPositiveButton("Entfernen", (d, w) -> {
                    String m;
                    try {
                        TexturePackImport.removePack(GameData.dataDir(this, g.id), g.serial);
                        m = "Texturpaket von " + g.title + " entfernt. Wirkt beim nächsten Start.";
                    } catch (IOException e) {
                        m = "Texturpaket nicht entfernt: " + e.getMessage();
                    }
                    refresh();
                    list.addView(text(m, 14, Color.WHITE), 0);
                })
                .setNegativeButton("Abbrechen", null)
                .show();
    }

    private void importTexturePack(final Games.Game g, final Uri uri, final boolean tree) {
        busy = true;
        refresh();
        final TextView status = text("Texturpaket wird importiert…", 14, Color.WHITE);
        list.addView(status, 0);
        new Thread(() -> {
            String msg;
            File cached = new File(getCacheDir(), "texture-import.zip");
            try {
                // Mitgeliefertes Mod-Paket (Version für state.toml) bereitlegen.
                GameData.syncAssets(this, g.id);
                TexturePackImport.Source src;
                if (tree) {
                    src = new DocumentTreeSource(this, uri);
                } else {
                    try (InputStream in = getContentResolver().openInputStream(uri);
                         OutputStream out = new FileOutputStream(cached)) {
                        if (in == null) throw new IOException("Datei lässt sich nicht öffnen.");
                        byte[] buf = new byte[1 << 16];
                        for (int n; (n = in.read(buf)) > 0;) out.write(buf, 0, n);
                    }
                    src = TexturePackImport.zipSource(cached);
                }
                int images;
                try (TexturePackImport.Source s = src) {
                    images = TexturePackImport.importPack(s, GameData.dataDir(this, g.id), g.serial,
                            (done, total) -> {
                                if (total <= 0) return;
                                final int pct = (int) (done * 100 / total);
                                runOnUiThread(() -> status.setText(String.format(Locale.ROOT,
                                        "Texturpaket wird importiert… %d %%", pct)));
                            });
                }
                msg = "Texturpaket für " + g.title + " übernommen (" + images
                        + " Bilder). Wirkt beim nächsten Start.";
            } catch (Exception e) {
                msg = "Texturpaket nicht übernommen: " + e.getMessage();
            } finally {
                cached.delete();
            }
            Log.i("itf-collection", msg);
            final String m = msg;
            runOnUiThread(() -> {
                busy = false;
                refresh();
                list.addView(text(m, 14, Color.WHITE), 0);
            });
        }, "texture-import").start();
    }

    // ---- Grafik-Presets (shared/graphics_presets.toml im APK) ------------

    /** Liest die Presets aus dem ersten Spiel im APK; beim ersten Start gilt „Handy“. */
    private void loadPresets() {
        for (Games.Game g : Games.ALL) {
            if (!GameData.isBuilt(this, g.id)) continue;
            try (InputStream in = getAssets().open("games/" + g.id + "/graphics_presets.toml")) {
                ByteArrayOutputStream buf = new ByteArrayOutputStream();
                byte[] b = new byte[4096];
                for (int n; (n = in.read(b)) > 0;) buf.write(b, 0, n);
                presets = GraphicsPresets.parse(new String(buf.toByteArray(), StandardCharsets.UTF_8));
            } catch (IOException | IllegalArgumentException e) {
                Log.w("itf-collection", "graphics_presets.toml: " + e.getMessage());
            }
            break;
        }
        if (SharedSettings.none(this)) {
            for (int i = 0; i < presets.size(); i++)
                if (presets.get(i).name.equals(GraphicsPresets.MOBILE_DEFAULT)) applyPreset(i);
        }
    }

    private int currentPreset() {
        try {
            return GraphicsPresets.match(presets, SharedSettings.current(this));
        } catch (IOException e) {
            return -1;
        }
    }

    private void applyPreset(int index) {
        try {
            SharedSettings.store(this, GraphicsPresets.apply(SharedSettings.current(this),
                    presets.get(index)));
            Log.i("itf-collection", "Grafik-Preset " + presets.get(index).name);
        } catch (IOException e) {
            Log.e("itf-collection", "Grafik-Preset nicht gespeichert", e);
        }
    }

    private void choosePreset() {
        String[] labels = new String[presets.size()];
        for (int i = 0; i < labels.length; i++) labels[i] = presets.get(i).label;
        new AlertDialog.Builder(this)
                .setTitle("Grafik (Feineinstellung im Spielmenü)")
                .setSingleChoiceItems(labels, currentPreset(), (d, which) -> {
                    applyPreset(which);
                    d.dismiss();
                    refresh();
                })
                .setNegativeButton("Abbrechen", null)
                .show();
    }

    private void startGame(Games.Game g) {
        startActivity(new Intent(this, g.activity));
    }

    private void pickDisc(Games.Game g) {
        importing = g;
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("*/*");
        i.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
        startActivityForResult(i, REQUEST_DISC);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if ((requestCode == REQUEST_PACK_ZIP || requestCode == REQUEST_PACK_TREE)
                && resultCode == RESULT_OK && data != null && data.getData() != null && importing != null) {
            importTexturePack(importing, data.getData(), requestCode == REQUEST_PACK_TREE);
            return;
        }
        if (requestCode != REQUEST_DISC || resultCode != RESULT_OK || data == null
                || importing == null) return;
        final List<Uri> uris = new ArrayList<>();
        ClipData clip = data.getClipData();
        if (clip != null) {
            for (int i = 0; i < clip.getItemCount(); i++) uris.add(clip.getItemAt(i).getUri());
        } else if (data.getData() != null) {
            uris.add(data.getData());
        }
        if (uris.isEmpty()) return;
        final Games.Game g = importing;
        busy = true;
        refresh();
        final TextView status = text("Disc wird kopiert…", 14, Color.WHITE);
        list.addView(status, 0);
        new Thread(() -> {
            String msg;
            try {
                String main = GameData.importDisc(this, g.id, uris, (done, total) -> {
                    if (total <= 0) return;
                    final int pct = (int) (done * 100 / total);
                    runOnUiThread(() -> status.setText(String.format(Locale.ROOT,
                            "Disc wird kopiert… %d %%", pct)));
                });
                msg = "Disc übernommen: " + main;
            } catch (Exception e) {
                msg = "Disc nicht übernommen: " + e.getMessage();
            }
            final String m = msg;
            runOnUiThread(() -> {
                busy = false;
                refresh();
                list.addView(text(m, 14, Color.WHITE), 0);
            });
        }, "disc-import").start();
    }

    // ---- kleine UI-Helfer ---------------------------------------------

    private TextView text(String s, int sp, int color) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextColor(color);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, sp);
        return t;
    }

    private Button button(String label, boolean enabled) {
        Button b = new Button(this);
        b.setText(label);
        b.setAllCaps(false);
        b.setEnabled(enabled);
        b.setFocusable(true);
        b.setTextColor(enabled ? Color.WHITE : Color.GRAY);
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(enabled ? ACCENT : Color.rgb(45, 50, 64));
        bg.setCornerRadius(dp(6));
        bg.setStroke(dp(2), Color.TRANSPARENT);
        b.setBackground(bg);
        b.setOnFocusChangeListener((v, has) ->
                bg.setStroke(dp(2), has ? Color.rgb(242, 191, 51) : Color.TRANSPARENT));
        b.setGravity(Gravity.CENTER);
        // Gleich breit nebeneinander, passt auch auf schmale Bildschirme.
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, dp(48), 1f);
        lp.rightMargin = dp(12);
        b.setLayoutParams(lp);
        return b;
    }

    private int dp(int v) {
        return (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v,
                getResources().getDisplayMetrics());
    }
}
