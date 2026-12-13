package tv.hsp;

import android.app.NativeActivity;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.Locale;

// Java side of the JNI bridge used by jni/javafunc.cpp (getInfo_*, getFontBitmap)
// and the android.app.lib_name NativeActivity entry (android_main in libhsp3dish.so).
public class HspActivity extends NativeActivity {
    static final String TAG = "hsp3dish";

    public native void nativepoke(int value, int value2);

    public String getInfo_Device() {
        return Build.MODEL;
    }

    public String getInfo_Version() {
        return Build.VERSION.RELEASE;
    }

    public String getInfo_FilesDir() {
        String d = getFilesDir().getAbsolutePath();
        Log.i(TAG, "getInfo_FilesDir -> " + d);
        return d;
    }

    public String getInfo_Locale() {
        return Locale.getDefault().toString();
    }

    // Renders text to an ARGB_8888 bitmap consumed by fontsystem.cpp (fontdata_color == 4).
    public Bitmap getFontBitmap(byte[] text, int fontSize, boolean bold) {
        // HSP strings are Shift-JIS (the game data and the .ax are), so
        // new String(text) decoded them as UTF-8 and every glyph came out as
        // mojibake.
        String s;
        try {
            s = new String(text, "SJIS");
        } catch (java.io.UnsupportedEncodingException e) {
            s = new String(text);
        }
        Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        paint.setTextSize(fontSize);
        paint.setColor(0xFFFFFFFF);
        paint.setFakeBoldText(bold);
        Paint.FontMetrics fm = paint.getFontMetrics();
        int width = Math.max(1, (int) Math.ceil(paint.measureText(s)));
        int height = Math.max(1, (int) Math.ceil(fm.descent - fm.ascent));
        Bitmap bmp = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
        Canvas canvas = new Canvas(bmp);
        canvas.drawText(s, 0, -fm.ascent, paint);
        return bmp;
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        Log.i(TAG, "onCreate filesDir=" + getFilesDir().getAbsolutePath());
        copyAsset("block3.ax");
        dumpFiles();
    }

    // Copies the app-private data (elona.ax, config.txt, saves) to the app's
    // external directory so adb can pull it. The game data is otherwise
    // unreachable from the shell on a non-rooted device, and the source that
    // produced the working build is gone: these files are the only ground truth
    // for the .ax layout and the key bindings.
    private void dumpFiles() {
        File ext = getExternalFilesDir(null);
        if (ext == null) return;
        File[] files = getFilesDir().listFiles();
        if (files == null) return;
        byte[] buf = new byte[65536];
        for (File f : files) {
            if (!f.isFile()) continue;
            File out = new File(ext, f.getName());
            try (InputStream in = new java.io.FileInputStream(f);
                 OutputStream os = new FileOutputStream(out)) {
                int n;
                while ((n = in.read(buf)) > 0) os.write(buf, 0, n);
                Log.i(TAG, "dumped " + f.getName() + " -> " + out.getAbsolutePath());
            } catch (Exception e) {
                Log.w(TAG, "dump failed: " + f.getName(), e);
            }
        }
    }

    private void copyAsset(String name) {
        File out = new File(getFilesDir(), name);
        if (out.exists()) return;
        try (InputStream in = getAssets().open(name);
             OutputStream os = new FileOutputStream(out)) {
            byte[] buf = new byte[8192];
            int n;
            while ((n = in.read(buf)) > 0) os.write(buf, 0, n);
        } catch (Exception e) {
            Log.w(TAG, "asset copy failed: " + name, e);
        }
    }
}
