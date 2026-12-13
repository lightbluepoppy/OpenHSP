package tv.hsp;

import android.app.Activity;
import android.graphics.Color;
import android.os.Bundle;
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
 * In-app settings + 16-slot editor. Pure programmatic UI (no XML resources)
 * so it builds with the minimal aapt pipeline. Persists to SharedPreferences
 * through {@link SlotConfig}.
 */
public class SettingsActivity extends Activity {

    private SlotConfig cfg;
    private final float density = 3f; // replaced in onCreate

    private SeekBar sensBar, deadBar, radiusBar;
    private CheckBox labelBox;
    private final EditText[] labelEdits = new EditText[SlotConfig.SLOT_COUNT];
    private final EditText[] keyEdits = new EditText[SlotConfig.SLOT_COUNT];
    private TextView sensVal, deadVal, radiusVal;

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        cfg = SlotConfig.load(this);
        float d = getResources().getDisplayMetrics().density;

        ScrollView scroll = new ScrollView(this);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding((int) (16 * d), (int) (16 * d), (int) (16 * d), (int) (16 * d));
        root.setBackgroundColor(0xFF101014);
        scroll.addView(root);

        root.addView(title("Elona タッチUI 設定", 20, d));

        // ---- sensitivity ----
        root.addView(title("感度 (sensitivity)", 15, d));
        sensVal = title("", 13, d);
        sensBar = new SeekBar(this);
        sensBar.setMax(100);
        sensBar.setProgress((int) ((cfg.sensitivity - 0.3f) / 2.2f * 100));
        root.addView(sensBar);
        root.addView(sensVal);
        updateSensLabel();

        // ---- deadzone ----
        root.addView(title("デッドゾーン (deadzone)", 15, d));
        deadVal = title("", 13, d);
        deadBar = new SeekBar(this);
        deadBar.setMax(50);
        deadBar.setProgress((int) (cfg.deadzone * 100));
        root.addView(deadBar);
        root.addView(deadVal);
        updateDeadLabel();

        // ---- wheel radius ----
        root.addView(title("ホイール半径 (wheel radius)", 15, d));
        radiusVal = title("", 13, d);
        radiusBar = new SeekBar(this);
        radiusBar.setMax(500);
        radiusBar.setProgress((int) (cfg.wheelRadius - 100));
        root.addView(radiusBar);
        root.addView(radiusVal);
        updateRadiusLabel();

        SeekBar.OnSeekBarChangeListener sl = new SeekBar.OnSeekBarChangeListener() {
            public void onProgressChanged(SeekBar s, int p, boolean u) {
                updateSensLabel(); updateDeadLabel(); updateRadiusLabel();
            }
            public void onStartTrackingTouch(SeekBar s) {}
            public void onStopTrackingTouch(SeekBar s) {}
        };
        sensBar.setOnSeekBarChangeListener(sl);
        deadBar.setOnSeekBarChangeListener(sl);
        radiusBar.setOnSeekBarChangeListener(sl);

        // ---- show labels ----
        labelBox = new CheckBox(this);
        labelBox.setText("ラベルを表示 (show labels)");
        labelBox.setTextColor(Color.WHITE);
        labelBox.setChecked(cfg.showLabels);
        root.addView(labelBox);

        // ---- slot editor ----
        root.addView(title("16スロット エディタ", 18, d));
        root.addView(title("ラベル / キーコード (数字 or 1文字)", 12, d));
        for (int i = 0; i < SlotConfig.SLOT_COUNT; i++) {
            LinearLayout row = new LinearLayout(this);
            row.setOrientation(LinearLayout.HORIZONTAL);
            row.setPadding(0, (int) (4 * d), 0, (int) (4 * d));

            TextView name = title(SlotConfig.slotName(i), 13, d);
            name.setWidth((int) (90 * d));
            row.addView(name);

            EditText le = new EditText(this);
            le.setText(cfg.labels[i]);
            le.setHint("label");
            le.setLayoutParams(new LinearLayout.LayoutParams(0,
                    ViewGroup.LayoutParams.WRAP_CONTENT, 1.4f));
            labelEdits[i] = le;
            row.addView(le);

            EditText ke = new EditText(this);
            ke.setText(keyText(cfg.keys[i]));
            ke.setHint("key");
            ke.setInputType(InputType.TYPE_CLASS_TEXT);
            ke.setLayoutParams(new LinearLayout.LayoutParams(0,
                    ViewGroup.LayoutParams.WRAP_CONTENT, 0.8f));
            keyEdits[i] = ke;
            row.addView(ke);

            root.addView(row);
        }

        // ---- buttons ----
        LinearLayout btns = new LinearLayout(this);
        btns.setOrientation(LinearLayout.HORIZONTAL);
        btns.setPadding(0, (int) (16 * d), 0, (int) (16 * d));

        Button save = new Button(this);
        save.setText("保存");
        save.setOnClickListener(new View.OnClickListener() {
            public void onClick(View v) { saveAndFinish(); }
        });
        btns.addView(save);

        Button reset = new Button(this);
        reset.setText("初期化");
        reset.setOnClickListener(new View.OnClickListener() {
            public void onClick(View v) {
                cfg.resetDefaults();
                refreshEditors();
                Toast.makeText(SettingsActivity.this, "初期値に戻しました", Toast.LENGTH_SHORT).show();
            }
        });
        btns.addView(reset);

        Button close = new Button(this);
        close.setText("閉じる");
        close.setOnClickListener(new View.OnClickListener() {
            public void onClick(View v) { finish(); }
        });
        btns.addView(close);

        root.addView(btns);

        setContentView(scroll);
    }

    private void refreshEditors() {
        sensBar.setProgress((int) ((cfg.sensitivity - 0.3f) / 2.2f * 100));
        deadBar.setProgress((int) (cfg.deadzone * 100));
        radiusBar.setProgress((int) (cfg.wheelRadius - 100));
        labelBox.setChecked(cfg.showLabels);
        for (int i = 0; i < SlotConfig.SLOT_COUNT; i++) {
            labelEdits[i].setText(cfg.labels[i]);
            keyEdits[i].setText(keyText(cfg.keys[i]));
        }
        updateSensLabel(); updateDeadLabel(); updateRadiusLabel();
    }

    private void saveAndFinish() {
        cfg.sensitivity = 0.3f + sensBar.getProgress() / 100f * 2.2f;
        cfg.deadzone = deadBar.getProgress() / 100f;
        cfg.wheelRadius = 100f + radiusBar.getProgress();
        cfg.showLabels = labelBox.isChecked();
        for (int i = 0; i < SlotConfig.SLOT_COUNT; i++) {
            String l = labelEdits[i].getText().toString();
            if (l.length() > 0) cfg.labels[i] = l;
            cfg.keys[i] = parseKey(keyEdits[i].getText().toString(), cfg.keys[i]);
        }
        cfg.save(this);
        Toast.makeText(this, "保存しました", Toast.LENGTH_SHORT).show();
        finish();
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

    private void updateSensLabel() {
        sensVal.setText(String.format("値: %.2f", 0.3f + sensBar.getProgress() / 100f * 2.2f));
    }
    private void updateDeadLabel() {
        deadVal.setText(String.format("値: %.2f", deadBar.getProgress() / 100f));
    }
    private void updateRadiusLabel() {
        radiusVal.setText(String.format("値: %.0f px", 100f + radiusBar.getProgress()));
    }

    private TextView title(String s, int size, float d) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextColor(Color.WHITE);
        t.setTextSize(size);
        t.setPadding(0, (int) (6 * d), 0, (int) (6 * d));
        return t;
    }
}
