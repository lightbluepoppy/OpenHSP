package tv.hsp;

import android.content.Context;
import android.content.Intent;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.os.Handler;
import android.os.Looper;
import android.view.MotionEvent;
import android.view.View;

/**
 * Full-screen transparent overlay drawn on top of the hsp3dish game surface.
 *
 *  left half  : floating virtual analog stick -> 8 directions -> arrow keys
 *  right half : tap-then-slide radial wheel, 8 directions x 2 distances = 16 slots
 *  top-right  : settings button
 *
 * Both halves work at the same time (independent pointer ids).
 * Key output goes through {@link KeySink} which the activity forwards to
 * the native hgio_setkey() via nativeKeyEvent().
 */
public class TouchOverlayView extends View {

    public interface KeySink {
        void key(int code, int down);
        void openSettings();
    }

    private final KeySink sink;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private SlotConfig cfg;

    // ---- paints ----
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint stroke = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG);

    // ---- stick state ----
    private int stickPtr = -1;
    private float stickBaseX, stickBaseY, stickKnobX, stickKnobY;
    private int stickDir = -1;                 // -1 = neutral
    private final int[] stickKeysDown = new int[2];

    // ---- wheel state ----
    private int wheelPtr = -1;
    private float wheelCx, wheelCy;
    private int wheelSel = -1;

    // ---- misc ----
    private String lastCommand = "—";
    private final float density;

    private static final float STICK_RADIUS_DP = 150f;
    private static final float GEAR_RADIUS_DP = 44f;

    public TouchOverlayView(Context ctx, SlotConfig cfg, KeySink sink) {
        super(ctx);
        this.cfg = cfg;
        this.sink = sink;
        this.density = getResources().getDisplayMetrics().density;
        setFocusable(true);
        setFocusableInTouchMode(true);
        setWillNotDraw(false);

        fill.setStyle(Paint.Style.FILL);
        stroke.setStyle(Paint.Style.STROKE);
        stroke.setStrokeWidth(3f * density);
        text.setColor(Color.WHITE);
        text.setTextAlign(Paint.Align.CENTER);
        text.setTextSize(15f * density);
        text.setShadowLayer(4f, 0f, 0f, Color.BLACK);
    }

    public void setConfig(SlotConfig c) {
        this.cfg = c;
        invalidate();
    }

    private float stickRadius() {
        return STICK_RADIUS_DP * density;
    }

    private float gearRadius() {
        return GEAR_RADIUS_DP * density;
    }

    // =====================================================================
    //  Touch handling
    // =====================================================================

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        int action = e.getActionMasked();
        switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN: {
                int idx = (action == MotionEvent.ACTION_DOWN)
                        ? 0 : (e.getAction() & MotionEvent.ACTION_POINTER_INDEX_MASK)
                        >> MotionEvent.ACTION_POINTER_INDEX_SHIFT;
                int id = e.getPointerId(idx);
                float x = e.getX(idx), y = e.getY(idx);
                if (hitGear(x, y)) {
                    openSettings();
                    return true;
                }
                if (x < getWidth() / 2f) {
                    if (stickPtr == -1) startStick(id, x, y);
                } else {
                    if (wheelPtr == -1) startWheel(id, x, y);
                }
                return true;
            }
            case MotionEvent.ACTION_MOVE: {
                for (int i = 0; i < e.getPointerCount(); i++) {
                    int id = e.getPointerId(i);
                    if (id == stickPtr) updateStick(e.getX(i), e.getY(i));
                    else if (id == wheelPtr) updateWheel(e.getX(i), e.getY(i));
                }
                invalidate();
                return true;
            }
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP: {
                int idx = (action == MotionEvent.ACTION_UP)
                        ? 0 : (e.getAction() & MotionEvent.ACTION_POINTER_INDEX_MASK)
                        >> MotionEvent.ACTION_POINTER_INDEX_SHIFT;
                int id = e.getPointerId(idx);
                if (id == stickPtr) endStick();
                else if (id == wheelPtr) endWheel();
                invalidate();
                return true;
            }
            case MotionEvent.ACTION_CANCEL: {
                endStick();
                endWheel();
                invalidate();
                return true;
            }
        }
        return super.onTouchEvent(e);
    }

    private boolean hitGear(float x, float y) {
        float gx = getWidth() - gearRadius() - 24f * density;
        float gy = gearRadius() + 24f * density;
        float dx = x - gx, dy = y - gy;
        return dx * dx + dy * dy <= gearRadius() * gearRadius();
    }

    // ---- stick ----

    private void startStick(int id, float x, float y) {
        stickPtr = id;
        stickBaseX = x;
        stickBaseY = y;
        stickKnobX = x;
        stickKnobY = y;
        stickDir = -1;
    }

    private void updateStick(float x, float y) {
        float maxR = stickRadius() / Math.max(0.3f, cfg.sensitivity);
        float dx = x - stickBaseX, dy = y - stickBaseY;
        float dist = (float) Math.hypot(dx, dy);
        if (dist > maxR) {
            dx = dx / dist * maxR;
            dy = dy / dist * maxR;
            dist = maxR;
        }
        stickKnobX = stickBaseX + dx;
        stickKnobY = stickBaseY + dy;

        int dir = -1;
        if (dist >= cfg.deadzone * maxR) {
            double ang = Math.toDegrees(Math.atan2(dy, dx));   // -180..180, 0 = East
            if (ang < 0) ang += 360;
            dir = (int) Math.round(ang / 45.0) % 8;
        }
        setStickDir(dir);
    }

    private void setStickDir(int dir) {
        if (dir == stickDir) return;
        stickDir = dir;
        int[] keys = dirKeys(dir);
        // release old
        for (int i = 0; i < 2; i++) {
            if (stickKeysDown[i] != 0 && (keys[0] != stickKeysDown[i] && keys[1] != stickKeysDown[i])) {
                sink.key(stickKeysDown[i], 0);
            }
            stickKeysDown[i] = 0;
        }
        // press new
        if (keys[0] != 0) { sink.key(keys[0], 1); stickKeysDown[0] = keys[0]; }
        if (keys[1] != 0) { sink.key(keys[1], 1); stickKeysDown[1] = keys[1]; }
    }

    private void endStick() {
        setStickDir(-1);
        stickPtr = -1;
    }

    /** dir 0..7 clockwise from East -> up to two arrow keys. */
    private int[] dirKeys(int dir) {
        switch (dir) {
            case 0: return new int[]{SlotConfig.K_RIGHT, 0};
            case 1: return new int[]{SlotConfig.K_RIGHT, SlotConfig.K_DOWN};
            case 2: return new int[]{SlotConfig.K_DOWN, 0};
            case 3: return new int[]{SlotConfig.K_DOWN, SlotConfig.K_LEFT};
            case 4: return new int[]{SlotConfig.K_LEFT, 0};
            case 5: return new int[]{SlotConfig.K_LEFT, SlotConfig.K_UP};
            case 6: return new int[]{SlotConfig.K_UP, 0};
            case 7: return new int[]{SlotConfig.K_UP, SlotConfig.K_RIGHT};
            default: return new int[]{0, 0};
        }
    }

    // ---- wheel ----

    private void startWheel(int id, float x, float y) {
        wheelPtr = id;
        wheelCx = x;
        wheelCy = y;
        wheelSel = -1;
    }

    private void updateWheel(float x, float y) {
        float dx = x - wheelCx, dy = y - wheelCy;
        float dist = (float) Math.hypot(dx, dy);
        float outer = cfg.wheelRadius;
        float inner = outer * 0.55f;
        if (dist < inner * 0.35f) {          // dead centre -> no slot
            wheelSel = -1;
            return;
        }
        int ring = (dist < inner) ? 0 : 1;
        double ang = Math.toDegrees(Math.atan2(dy, dx));
        if (ang < 0) ang += 360;
        int dir = (int) Math.round(ang / 45.0) % 8;
        wheelSel = ring * 8 + dir;
    }

    private void endWheel() {
        if (wheelSel >= 0 && wheelSel < SlotConfig.SLOT_COUNT) {
            int code = cfg.keys[wheelSel];
            String lbl = cfg.labels[wheelSel];
            lastCommand = lbl + " (" + SlotConfig.keyName(code) + ")";
            tapKey(code);
        }
        wheelPtr = -1;
        wheelSel = -1;
    }

    private void tapKey(final int code) {
        if (code == SlotConfig.K_NONE) return;
        sink.key(code, 1);
        handler.postDelayed(new Runnable() {
            @Override public void run() { sink.key(code, 0); }
        }, 120);
    }

    private void openSettings() {
        sink.openSettings();
    }

    // =====================================================================
    //  Drawing
    // =====================================================================

    @Override
    protected void onDraw(Canvas c) {
        super.onDraw(c);
        drawGear(c);
        if (stickPtr != -1) drawStick(c);
        if (wheelPtr != -1) drawWheel(c);
        drawLastCommand(c);
    }

    private void drawGear(Canvas c) {
        float gx = getWidth() - gearRadius() - 24f * density;
        float gy = gearRadius() + 24f * density;
        fill.setColor(0x66202020);
        c.drawCircle(gx, gy, gearRadius(), fill);
        stroke.setColor(0xCCFFFFFF);
        c.drawCircle(gx, gy, gearRadius(), stroke);
        text.setColor(Color.WHITE);
        text.setTextSize(22f * density);
        c.drawText("⚙", gx, gy + 8f * density, text);
        text.setTextSize(15f * density);
    }

    private void drawStick(Canvas c) {
        float r = stickRadius();
        fill.setColor(0x33FFFFFF);
        c.drawCircle(stickBaseX, stickBaseY, r, fill);
        stroke.setColor(0x88FFFFFF);
        c.drawCircle(stickBaseX, stickBaseY, r, stroke);
        c.drawCircle(stickBaseX, stickBaseY, cfg.deadzone * r / Math.max(0.3f, cfg.sensitivity), stroke);

        fill.setColor(stickDir < 0 ? 0x66FFFFFF : 0x99FFC04D);
        c.drawCircle(stickKnobX, stickKnobY, r * 0.30f, fill);
        stroke.setColor(0xFFFFFFFF);
        c.drawCircle(stickKnobX, stickKnobY, r * 0.30f, stroke);

        if (cfg.showLabels) {
            String[] d = {"→", "↘", "↓", "↙", "←", "↖", "↑", "↗"};
            text.setColor(stickDir < 0 ? 0x99FFFFFF : 0xFFFFC04D);
            if (stickDir >= 0) {
                double ang = Math.toRadians(stickDir * 45);
                float lx = stickBaseX + (float) Math.cos(ang) * r * 0.72f;
                float ly = stickBaseY + (float) Math.sin(ang) * r * 0.72f;
                c.drawText(d[stickDir], lx, ly + 6f * density, text);
            }
        }
    }

    private void drawWheel(Canvas c) {
        float outer = cfg.wheelRadius;
        float inner = outer * 0.55f;

        fill.setColor(0x33000000);
        c.drawCircle(wheelCx, wheelCy, outer, fill);
        stroke.setColor(0xAAFFFFFF);
        c.drawCircle(wheelCx, wheelCy, outer, stroke);
        stroke.setColor(0x66FFFFFF);
        c.drawCircle(wheelCx, wheelCy, inner, stroke);

        // selected sector highlight
        if (wheelSel >= 0) {
            int ring = wheelSel / 8, dir = wheelSel % 8;
            float rIn = (ring == 0) ? 0f : inner;
            float rOut = (ring == 0) ? inner : outer;
            float start = dir * 45f - 22.5f;
            Path p = new Path();
            p.addArc(new RectF(wheelCx - rOut, wheelCy - rOut, wheelCx + rOut, wheelCy + rOut), start, 45f);
            if (rIn > 0) {
                p.arcTo(new RectF(wheelCx - rIn, wheelCy - rIn, wheelCx + rIn, wheelCy + rIn), start + 45f, -45f);
            } else {
                p.lineTo(wheelCx, wheelCy);
            }
            p.close();
            fill.setColor(0xCCB0762A);
            c.drawPath(p, fill);
        }

        // 8 sector dividers
        stroke.setColor(0x44FFFFFF);
        for (int i = 0; i < 8; i++) {
            double a = Math.toRadians(i * 45 + 22.5);
            float x1 = wheelCx + (float) Math.cos(a) * inner;
            float y1 = wheelCy + (float) Math.sin(a) * inner;
            float x2 = wheelCx + (float) Math.cos(a) * outer;
            float y2 = wheelCy + (float) Math.sin(a) * outer;
            c.drawLine(x1, y1, x2, y2, stroke);
        }

        // labels
        if (cfg.showLabels) {
            for (int i = 0; i < SlotConfig.SLOT_COUNT; i++) {
                int ring = i / 8, dir = i % 8;
                float rr = (ring == 0) ? (inner * 0.68f) : (inner + (outer - inner) * 0.62f);
                double a = Math.toRadians(dir * 45);
                float lx = wheelCx + (float) Math.cos(a) * rr;
                float ly = wheelCy + (float) Math.sin(a) * rr;
                boolean sel = (i == wheelSel);
                text.setColor(sel ? 0xFFFFFFFF : 0xCCFFFFFF);
                text.setTextSize((sel ? 17f : 15f) * density);
                c.drawText(cfg.labels[i], lx, ly + 5f * density, text);
            }
            text.setTextSize(15f * density);
        }
    }

    private void drawLastCommand(Canvas c) {
        text.setTextAlign(Paint.Align.LEFT);
        text.setColor(0xFFFFC04D);
        c.drawText("最後のコマンド: " + lastCommand, 24f * density,
                getHeight() - 90f * density, text);
        text.setTextAlign(Paint.Align.CENTER);
    }
}
