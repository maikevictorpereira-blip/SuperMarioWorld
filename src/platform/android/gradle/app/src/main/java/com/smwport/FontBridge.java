package com.smwport;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Typeface;

/**
 * Text measuring and rasterizing for the native menu, using the Android system font
 * (Typeface.DEFAULT: Roboto, or the device's own system font). Called from
 * native code (android_font.cpp); no font files are bundled with the app.
 */
public final class FontBridge {

    private static final Paint PAINT = new Paint(Paint.ANTI_ALIAS_FLAG);

    static {
        PAINT.setTypeface(Typeface.DEFAULT);
        PAINT.setColor(Color.WHITE);
    }

    private FontBridge() {}

    /** Width of {@code text} in pixels at the given text size. */
    public static synchronized float measure(String text, int px) {
        PAINT.setTextSize(px);
        return PAINT.measureText(text);
    }

    /**
     * Renders {@code text} as white anti-aliased pixels on a transparent background.
     * Returns {width, height, ARGB pixels...}; the native side tints it.
     */
    public static synchronized int[] render(String text, int px) {
        PAINT.setTextSize(px);
        Paint.FontMetrics fm = PAINT.getFontMetrics();
        int w = Math.max(1, (int) Math.ceil(PAINT.measureText(text)) + 2);
        int h = Math.max(1, (int) Math.ceil(fm.descent - fm.ascent) + 2);

        Bitmap bmp = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
        Canvas canvas = new Canvas(bmp);
        canvas.drawText(text, 1, 1 - fm.ascent, PAINT);

        int[] out = new int[2 + w * h];
        out[0] = w;
        out[1] = h;
        bmp.getPixels(out, 2, w, 0, 0, w, h);
        bmp.recycle();
        return out;
    }
}
