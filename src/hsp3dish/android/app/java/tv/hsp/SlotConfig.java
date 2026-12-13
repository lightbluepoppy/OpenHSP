package tv.hsp;

import android.content.Context;
import android.content.SharedPreferences;

/**
 * Single config file for the Elona touch overlay.
 *
 * Holds:
 *  - HSP key-code constants (Windows VK-compatible codes that Elona's
 *    getkey / stick commands expect: arrows 37-40, enter 13, esc 27, ...)
 *  - the default 16-slot radial-wheel table (8 directions x 2 distances)
 *  - the tunable settings (sensitivity, deadzone, wheel radius, labels)
 *  - SharedPreferences load/save helpers.
 *
 * Slot index = ring*8 + dir
 *   ring 0 = inner distance, ring 1 = outer distance
 *   dir  0..7 = clockwise from East: E, SE, S, SW, W, NW, N, NE
 */
public final class SlotConfig {

    public static final String PREFS = "elona_ui";

    // ---- HSP key codes (fed to hgio_setkey via nativeKeyEvent) ----
    public static final int K_LEFT = 37, K_UP = 38, K_RIGHT = 39, K_DOWN = 40;
    public static final int K_SPACE = 32, K_ENTER = 13, K_CTRL = 17, K_ESC = 27, K_TAB = 9;
    public static final int K_A = 65, K_B = 66, K_C = 67, K_D = 68, K_E = 69, K_F = 70,
            K_G = 71, K_H = 72, K_I = 73, K_J = 74, K_K = 75, K_L = 76, K_M = 77,
            K_N = 78, K_O = 79, K_P = 80, K_Q = 81, K_R = 82, K_S = 83, K_T = 84,
            K_U = 85, K_V = 86, K_W = 87, K_X = 88, K_Y = 89, K_Z = 90;
    public static final int K_NONE = 0;

    public static final int SLOT_COUNT = 16;

    // ---- default slot table (index = ring*8 + dir) ----
    // inner ring (ring 0)
    public static final String[] DEFAULT_LABEL = {
            "話す", "拾う", "使う", "投げる", "装備", "読む", "休む", "その他",
            "持ち物", "技能", "メニュー", "魔法", "祈る", "掘る", "飲む", "食べる"
    };
    public static final int[] DEFAULT_KEY = {
            K_ENTER, K_G, K_U, K_T, K_W, K_R, K_R, K_ESC,
            K_I, K_C, K_ESC, K_V, K_P, K_D, K_Q, K_E
    };

    // ---- default settings ----
    public static final float DEF_SENSITIVITY = 1.0f;   // 0.3 .. 2.5
    public static final float DEF_DEADZONE = 0.18f;     // fraction of stick radius
    public static final float DEF_WHEEL_RADIUS = 340f;  // px
    public static final boolean DEF_SHOW_LABELS = true;

    // ---- live values ----
    public String[] labels = new String[SLOT_COUNT];
    public int[] keys = new int[SLOT_COUNT];
    public float sensitivity = DEF_SENSITIVITY;
    public float deadzone = DEF_DEADZONE;
    public float wheelRadius = DEF_WHEEL_RADIUS;
    public boolean showLabels = DEF_SHOW_LABELS;

    public SlotConfig() {
        resetDefaults();
    }

    public void resetDefaults() {
        System.arraycopy(DEFAULT_LABEL, 0, labels, 0, SLOT_COUNT);
        System.arraycopy(DEFAULT_KEY, 0, keys, 0, SLOT_COUNT);
        sensitivity = DEF_SENSITIVITY;
        deadzone = DEF_DEADZONE;
        wheelRadius = DEF_WHEEL_RADIUS;
        showLabels = DEF_SHOW_LABELS;
    }

    public static SlotConfig load(Context ctx) {
        SharedPreferences p = ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
        SlotConfig c = new SlotConfig();
        c.sensitivity = p.getFloat("sensitivity", DEF_SENSITIVITY);
        c.deadzone = p.getFloat("deadzone", DEF_DEADZONE);
        c.wheelRadius = p.getFloat("wheelRadius", DEF_WHEEL_RADIUS);
        c.showLabels = p.getBoolean("showLabels", DEF_SHOW_LABELS);
        for (int i = 0; i < SLOT_COUNT; i++) {
            c.labels[i] = p.getString("label" + i, DEFAULT_LABEL[i]);
            c.keys[i] = p.getInt("key" + i, DEFAULT_KEY[i]);
        }
        return c;
    }

    public void save(Context ctx) {
        SharedPreferences.Editor e = ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit();
        e.putFloat("sensitivity", sensitivity);
        e.putFloat("deadzone", deadzone);
        e.putFloat("wheelRadius", wheelRadius);
        e.putBoolean("showLabels", showLabels);
        for (int i = 0; i < SLOT_COUNT; i++) {
            e.putString("label" + i, labels[i]);
            e.putInt("key" + i, keys[i]);
        }
        e.apply();
    }

    /** Human-readable name for a slot index, e.g. "内/東" or "外/南西". */
    public static String slotName(int index) {
        int ring = index / 8;
        int dir = index % 8;
        String[] d = {"東", "南東", "南", "南西", "西", "北西", "北", "北東"};
        return (ring == 0 ? "内" : "外") + "/" + d[dir];
    }

    /** HSP key code -> short label for the editor. */
    public static String keyName(int code) {
        switch (code) {
            case K_LEFT: return "←";
            case K_UP: return "↑";
            case K_RIGHT: return "→";
            case K_DOWN: return "↓";
            case K_ENTER: return "Enter";
            case K_ESC: return "Esc";
            case K_SPACE: return "Space";
            case K_TAB: return "Tab";
            case K_CTRL: return "Ctrl";
            case K_NONE: return "(なし)";
            default:
                if (code >= 65 && code <= 90) return String.valueOf((char) code);
                return "#" + code;
        }
    }
}
