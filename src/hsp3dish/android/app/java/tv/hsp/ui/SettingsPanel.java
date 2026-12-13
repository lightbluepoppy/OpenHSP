package tv.hsp.ui;

import android.content.Context;
import android.graphics.Color;
import android.text.InputType;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.TextView;
import android.widget.Toast;

/**
 * Settings + 16-slot editor panel, built programmatically (no XML resources).
 * Landscape two-column layout: left = tunables, right = 16-slot editor.
 * Shown inside a Dialog owned by HspActivity so the game surface is never torn
 * down (a full-screen Activity would destroy the native window and crash the
 * hsp3dish re-init path).
 */
public final class SettingsPanel {

    private SettingsPanel() {}

    public static View build(final Context ctx, final SlotConfig cfg, final Runnable onSaved) {
        final float d = ctx.getResources().getDisplayMetrics().density;

        LinearLayout root = new LinearLayout(ctx);
        root.setOrientation(LinearLayout.HORIZONTAL);
        root.setBackgroundColor(0xFF101014);
        root.setPadding((int) (16 * d), (int) (12 * d), (int) (16 * d), (int) (12 * d));

        // ---------------- left column: tunables ----------------
        LinearLayout left = new LinearLayout(ctx);
        left.setOrientation(LinearLayout.VERTICAL);
        ScrollView leftScroll = new ScrollView(ctx);
        leftScroll.addView(left);
        leftScroll.setLayoutParams(new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.MATCH_PARENT, 1.0f));
        root.addView(leftScroll);

        left.addView(title(ctx, "Elona タッチUI 設定", 20, d));

        left.addView(title(ctx, "感度 (sensitivity)", 15, d));
        final SeekBar sensBar = new SeekBar(ctx);
        sensBar.setMax(100);
        sensBar.setProgress((int) ((cfg.sensitivity - 0.3f) / 2.2f * 100));
        final TextView sensVal = title(ctx, "", 13, d);
        left.addView(sensBar);
        left.addView(sensVal);

        left.addView(title(ctx, "デッドゾーン (deadzone)", 15, d));
        final SeekBar deadBar = new SeekBar(ctx);
        deadBar.setMax(50);
        deadBar.setProgress((int) (cfg.deadzone * 100));
        final TextView deadVal = title(ctx, "", 13, d);
        left.addView(deadBar);
        left.addView(deadVal);

        left.addView(title(ctx, "ホイール半径 (wheel radius)", 15, d));
        final SeekBar radiusBar = new SeekBar(ctx);
        radiusBar.setMax(500);
        radiusBar.setProgress((int) (cfg.wheelRadius - 100));
        final TextView radiusVal = title(ctx, "", 13, d);
        left.addView(radiusBar);
        left.addView(radiusVal);

        SeekBar.OnSeekBarChangeListener sl = new SeekBar.OnSeekBarChangeListener() {
            public void onProgressChanged(SeekBar s, int p, boolean u) {
                sensVal.setText(String.format("値: %.2f", 0.3f + sensBar.getProgress() / 100f * 2.2f));
                deadVal.setText(String.format("値: %.2f", deadBar.getProgress() / 100f));
                radiusVal.setText(String.format("値: %.0f px", 100f + radiusBar.getProgress()));
            }
            public void onStartTrackingTouch(SeekBar s) {}
            public void onStopTrackingTouch(SeekBar s) {}
        };
        sensBar.setOnSeekBarChangeListener(sl);
        deadBar.setOnSeekBarChangeListener(sl);
        radiusBar.setOnSeekBarChangeListener(sl);
        sl.onProgressChanged(sensBar, 0, false);

        final CheckBox labelBox = new CheckBox(ctx);
        labelBox.setText("ラベルを表示 (show labels)");
        labelBox.setTextColor(Color.WHITE);
        labelBox.setChecked(cfg.showLabels);
        left.addView(labelBox);

        // ---------------- right column: 16-slot editor ----------------
        LinearLayout right = new LinearLayout(ctx);
        right.setOrientation(LinearLayout.VERTICAL);
        ScrollView rightScroll = new ScrollView(ctx);
        rightScroll.addView(right);
        rightScroll.setLayoutParams(new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.MATCH_PARENT, 1.2f));
        root.addView(rightScroll);

        right.addView(title(ctx, "16スロット エディタ", 18, d));
        right.addView(title(ctx, "ラベル / キーコード (数字 or 1文字)", 12, d));
        final EditText[] labelEdits = new EditText[SlotConfig.SLOT_COUNT];
        final EditText[] keyEdits = new EditText[SlotConfig.SLOT_COUNT];
        for (int i = 0; i < SlotConfig.SLOT_COUNT; i++) {
            LinearLayout row = new LinearLayout(ctx);
            row.setOrientation(LinearLayout.HORIZONTAL);
            row.setGravity(Gravity.CENTER_VERTICAL);
            row.setPadding(0, (int) (3 * d), 0, (int) (3 * d));

            TextView name = title(ctx, SlotConfig.slotName(i), 13, d);
            name.setWidth((int) (80 * d));
            row.addView(name);

            EditText le = new EditText(ctx);
            le.setText(cfg.labels[i]);
            le.setLayoutParams(new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.4f));
            labelEdits[i] = le;
            row.addView(le);

            EditText ke = new EditText(ctx);
            ke.setText(keyText(cfg.keys[i]));
            ke.setInputType(InputType.TYPE_CLASS_TEXT);
            ke.setLayoutParams(new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 0.7f));
            keyEdits[i] = ke;
            row.addView(ke);

            right.addView(row);
        }

        LinearLayout btns = new LinearLayout(ctx);
        btns.setOrientation(LinearLayout.HORIZONTAL);
        btns.setPadding(0, (int) (12 * d), 0, (int) (12 * d));

        Button save = new Button(ctx);
        save.setText("保存");
        save.setOnClickListener(new View.OnClickListener() {
            public void onClick(View v) {
                cfg.sensitivity = 0.3f + sensBar.getProgress() / 100f * 2.2f;
                cfg.deadzone = deadBar.getProgress() / 100f;
                cfg.wheelRadius = 100f + radiusBar.getProgress();
                cfg.showLabels = labelBox.isChecked();
                for (int i = 0; i < SlotConfig.SLOT_COUNT; i++) {
                    String l = labelEdits[i].getText().toString();
                    if (l.length() > 0) cfg.labels[i] = l;
                    cfg.keys[i] = parseKey(keyEdits[i].getText().toString(), cfg.keys[i]);
                }
                cfg.save(ctx);
                Toast.makeText(ctx, "保存しました", Toast.LENGTH_SHORT).show();
                if (onSaved != null) onSaved.run();
            }
        });
        btns.addView(save);

        Button reset = new Button(ctx);
        reset.setText("初期化");
        reset.setOnClickListener(new View.OnClickListener() {
            public void onClick(View v) {
                cfg.resetDefaults();
                sensBar.setProgress((int) ((cfg.sensitivity - 0.3f) / 2.2f * 100));
                deadBar.setProgress((int) (cfg.deadzone * 100));
                radiusBar.setProgress((int) (cfg.wheelRadius - 100));
                labelBox.setChecked(cfg.showLabels);
                for (int i = 0; i < SlotConfig.SLOT_COUNT; i++) {
                    labelEdits[i].setText(cfg.labels[i]);
                    keyEdits[i].setText(keyText(cfg.keys[i]));
                }
                Toast.makeText(ctx, "初期値に戻しました", Toast.LENGTH_SHORT).show();
            }
        });
        btns.addView(reset);

        right.addView(btns);
        return root;
    }

    private static String keyText(int code) {
        if (code >= 65 && code <= 90) return String.valueOf((char) code);
        return String.valueOf(code);
    }

    private static int parseKey(String s, int fallback) {
        s = s.trim();
        if (s.isEmpty()) return fallback;
        if (s.equalsIgnoreCase("enter")) return SlotConfig.K_ENTER;
        if (s.equalsIgnoreCase("esc") || s.equalsIgnoreCase("escape")) return SlotConfig.K_ESC;
        if (s.equalsIgnoreCase("space")) return SlotConfig.K_SPACE;
        if (s.equalsIgnoreCase("tab")) return SlotConfig.K_TAB;
        if (s.equalsIgnoreCase("ctrl")) return SlotConfig.K_CTRL;
        if (s.length() == 1) {
            char ch = Character.toUpperCase(s.charAt(0));
            if (ch >= 'A' && ch <= 'Z') return ch;
            if (ch >= '0' && ch <= '9') return ch;
        }
        try { return Integer.parseInt(s); } catch (Exception e) { return fallback; }
    }

    private static TextView title(Context ctx, String s, int size, float d) {
        TextView t = new TextView(ctx);
        t.setText(s);
        t.setTextColor(Color.WHITE);
        t.setTextSize(size);
        t.setPadding(0, (int) (6 * d), 0, (int) (6 * d));
        return t;
    }
}
