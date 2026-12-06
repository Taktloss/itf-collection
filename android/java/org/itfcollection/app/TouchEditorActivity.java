package org.itfcollection.app;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.DashPathEffect;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.drawable.GradientDrawable;
import android.os.Bundle;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.ScaleGestureDetector;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;

import java.io.IOException;
import java.util.Locale;

/**
 * Editor für die Touch-Tasten: Tasten mit dem Finger verschieben, mit zwei
 * Fingern (oder −/+) in der Größe ändern, einzeln ein- und ausblenden,
 * Deckkraft und Sichtbarkeit wählen. Gespeichert wird beim Verlassen; das
 * Spiel liest das Layout beim nächsten Start (TouchLayout, itf_touch.c).
 * Querformat und Vollbild wie im Spiel, damit die Positionen stimmen.
 */
public class TouchEditorActivity extends Activity {
    private static final int BG = Color.rgb(15, 18, 28);
    private static final int ACCENT = Color.rgb(38, 89, 191);
    private static final int SELECT = Color.rgb(242, 191, 51);

    private TouchLayout layout;
    private EditorView editor;
    private TextView info;
    private Button toggleKey, visibilityBtn, opacityBtn;
    private int selected = 0;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        layout = TouchLayout.load(this);

        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(BG);
        editor = new EditorView(this);
        root.addView(editor, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        // Bedienleiste in der Bildmitte (dort liegt im Standard-Layout keine Taste).
        LinearLayout bar = new LinearLayout(this);
        bar.setOrientation(LinearLayout.VERTICAL);
        bar.setGravity(Gravity.CENTER_HORIZONTAL);
        info = new TextView(this);
        info.setTextColor(Color.WHITE);
        info.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
        info.setGravity(Gravity.CENTER);
        info.setPadding(0, 0, 0, dp(6));
        bar.addView(info);

        LinearLayout row1 = row();
        toggleKey = button("Ausblenden", v -> {
            TouchLayout.Key k = layout.keys[selected];
            k.visible = !k.visible;
            changed();
        });
        row1.addView(toggleKey);
        row1.addView(button("−", v -> resize(1f / 1.1f)));
        row1.addView(button("+", v -> resize(1.1f)));
        bar.addView(row1);

        LinearLayout row2 = row();
        visibilityBtn = button("", v -> {
            String[] all = TouchLayout.VISIBILITY;
            int i = 0;
            while (i < all.length && !all[i].equals(layout.visibility)) i++;
            layout.visibility = all[(i + 1) % all.length];
            changed();
        });
        row2.addView(visibilityBtn);
        opacityBtn = button("", v -> {
            float o = layout.opacity + 0.2f;
            layout.opacity = o > 1.01f ? 0.2f : o;
            changed();
        });
        row2.addView(opacityBtn);
        bar.addView(row2);

        LinearLayout row3 = row();
        row3.addView(button("Standard", v -> new AlertDialog.Builder(this)
                .setMessage("Alle Tasten auf das Standard-Layout zurücksetzen?")
                .setPositiveButton("Zurücksetzen", (d, w) -> { layout.reset(); changed(); })
                .setNegativeButton("Abbrechen", null)
                .show()));
        row3.addView(button("Fertig", v -> finish()));
        bar.addView(row3);

        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT, FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.CENTER);
        root.addView(bar, lp);
        setContentView(root);
        changed();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (!hasFocus) return;
        WindowInsetsController c = getWindow().getInsetsController();
        if (c != null) {
            c.hide(WindowInsets.Type.systemBars());
            c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
        }
    }

    @Override
    protected void onPause() {
        super.onPause();
        try {
            layout.save(this);
        } catch (IOException e) {
            Toast.makeText(this, "Layout nicht gespeichert: " + e.getMessage(), Toast.LENGTH_LONG).show();
        }
    }

    private void resize(float factor) {
        TouchLayout.Key k = layout.keys[selected];
        k.size = TouchLayout.clamp(k.size * factor, 0.02f, 0.3f);
        changed();
    }

    private void changed() {
        TouchLayout.Key k = layout.keys[selected];
        info.setText("Taste " + k.label + (k.visible ? "" : " (ausgeblendet)")
                + " · ziehen zum Verschieben, zwei Finger für die Größe");
        toggleKey.setText(k.visible ? "Ausblenden" : "Einblenden");
        String vis = "always".equals(layout.visibility) ? "immer"
                : "off".equals(layout.visibility) ? "aus" : "automatisch";
        visibilityBtn.setText("Anzeige: " + vis);
        opacityBtn.setText(String.format(Locale.ROOT, "Deckkraft %d %%", Math.round(layout.opacity * 100)));
        editor.invalidate();
    }

    // ---- Zeichen- und Touchfläche --------------------------------------

    private final class EditorView extends View {
        private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint ring = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint label = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint frame = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final ScaleGestureDetector scale;
        private int dragging = -1;
        private float grabDx, grabDy;

        EditorView(Context ctx) {
            super(ctx);
            ring.setStyle(Paint.Style.STROKE);
            label.setTextAlign(Paint.Align.CENTER);
            label.setColor(Color.WHITE);
            frame.setStyle(Paint.Style.STROKE);
            frame.setColor(Color.rgb(70, 80, 100));
            frame.setStrokeWidth(dp(2));
            frame.setPathEffect(new DashPathEffect(new float[]{dp(8), dp(6)}, 0));
            scale = new ScaleGestureDetector(ctx, new ScaleGestureDetector.SimpleOnScaleGestureListener() {
                @Override
                public boolean onScale(ScaleGestureDetector d) {
                    TouchLayout.Key k = layout.keys[selected];
                    k.size = TouchLayout.clamp(k.size * d.getScaleFactor(), 0.02f, 0.3f);
                    changed();
                    return true;
                }
            });
        }

        @Override
        protected void onDraw(Canvas c) {
            final float w = getWidth(), h = getHeight();
            // Spielbild (4:3, mittig) zur Orientierung.
            float gw = h * 4f / 3f, gx = (w - gw) / 2f;
            c.drawRect(gx, 0, gx + gw, h, frame);
            for (int i = 0; i < layout.keys.length; i++) {
                TouchLayout.Key k = layout.keys[i];
                float cx = k.x * w, cy = k.y * h, r = k.size * h;
                float hx = k.shape == TouchLayout.SHAPE_PILL ? r * 2f : r;
                int a = k.visible ? Math.round(255 * Math.max(layout.opacity, 0.3f)) : 70;
                fill.setColor(Color.argb(Math.round(a * 0.45f), 20, 20, 20));
                ring.setColor(i == selected ? SELECT : Color.argb(a, 230, 230, 230));
                ring.setStrokeWidth(i == selected ? dp(3) : dp(2));
                ring.setPathEffect(k.visible ? null : new DashPathEffect(new float[]{dp(6), dp(5)}, 0));
                RectF rect = new RectF(cx - hx, cy - r, cx + hx, cy + r);
                float corner = k.shape == TouchLayout.SHAPE_CIRCLE ? r
                        : k.shape == TouchLayout.SHAPE_PILL ? r : r * 0.3f;
                c.drawRoundRect(rect, corner, corner, fill);
                c.drawRoundRect(rect, corner, corner, ring);
                label.setAlpha(k.visible ? 255 : 110);
                label.setTextSize(k.label.length() > 1 && k.shape == TouchLayout.SHAPE_PILL ? r * 0.7f : r * 0.9f);
                Paint.FontMetrics fm = label.getFontMetrics();
                c.drawText(k.label, cx, cy - (fm.ascent + fm.descent) / 2f, label);
            }
        }

        private int hit(float px, float py) {
            final float w = getWidth(), h = getHeight();
            int best = -1;
            float bestD = Float.MAX_VALUE;
            for (int i = 0; i < layout.keys.length; i++) {
                TouchLayout.Key k = layout.keys[i];
                float r = k.size * h, hx = k.shape == TouchLayout.SHAPE_PILL ? r * 2f : r;
                float dx = Math.abs(px - k.x * w) / hx, dy = Math.abs(py - k.y * h) / r;
                float d = k.shape == TouchLayout.SHAPE_CIRCLE ? (float) Math.hypot(dx, dy) : Math.max(dx, dy);
                if (d < 1.3f && d < bestD) { bestD = d; best = i; }
            }
            return best;
        }

        @Override
        public boolean onTouchEvent(MotionEvent e) {
            scale.onTouchEvent(e);
            final float w = getWidth(), h = getHeight();
            switch (e.getActionMasked()) {
                case MotionEvent.ACTION_DOWN: {
                    int i = hit(e.getX(), e.getY());
                    dragging = i;
                    if (i >= 0) {
                        selected = i;
                        TouchLayout.Key k = layout.keys[i];
                        grabDx = e.getX() - k.x * w;
                        grabDy = e.getY() - k.y * h;
                        changed();
                    }
                    return true;
                }
                case MotionEvent.ACTION_POINTER_DOWN:
                    dragging = -1;   // zweiter Finger: nur noch skalieren
                    return true;
                case MotionEvent.ACTION_MOVE:
                    if (dragging >= 0 && e.getPointerCount() == 1 && !scale.isInProgress()) {
                        TouchLayout.Key k = layout.keys[dragging];
                        k.x = TouchLayout.clamp((e.getX() - grabDx) / w, 0f, 1f);
                        k.y = TouchLayout.clamp((e.getY() - grabDy) / h, 0f, 1f);
                        invalidate();
                    }
                    return true;
                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_CANCEL:
                    dragging = -1;
                    return true;
                default:
                    return true;
            }
        }
    }

    // ---- kleine UI-Helfer ---------------------------------------------

    private LinearLayout row() {
        LinearLayout r = new LinearLayout(this);
        r.setOrientation(LinearLayout.HORIZONTAL);
        r.setGravity(Gravity.CENTER);
        r.setPadding(0, dp(4), 0, dp(4));
        return r;
    }

    private Button button(String text, View.OnClickListener l) {
        Button b = new Button(this);
        b.setText(text);
        b.setAllCaps(false);
        b.setTextColor(Color.WHITE);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(ACCENT);
        bg.setCornerRadius(dp(6));
        b.setBackground(bg);
        b.setPadding(dp(14), 0, dp(14), 0);
        b.setMinWidth(dp(56));
        b.setOnClickListener(l);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, dp(42));
        lp.leftMargin = lp.rightMargin = dp(4);
        b.setLayoutParams(lp);
        return b;
    }

    private int dp(int v) {
        return (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v,
                getResources().getDisplayMetrics());
    }
}
