// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
package org.link.browser;

import android.app.NativeActivity;
import android.Manifest;
import android.content.pm.PackageManager;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.os.Bundle;
import android.text.Layout;
import android.text.StaticLayout;
import android.text.TextPaint;
import android.text.TextUtils;
import android.util.Log;
import android.view.View;
import android.widget.Toast;
import java.io.File;
import org.json.JSONArray;
import org.json.JSONObject;

/** Platform font/image rasterization only. World logic and input remain native LINK. */
public final class LinkActivity extends NativeActivity {
    private static final String TAG = "LINKQuest";
    private static final int PANEL_WIDTH = 1536;
    private static final int PANEL_HEIGHT = 1024;
    private static final int INK = Color.rgb(25, 48, 49);
    private static final int MUTED = Color.rgb(101, 121, 123);
    private static final int ACCENT = Color.rgb(33, 116, 100);
    private volatile String launchAddress = "";
    private volatile int microphonePermissionState = 0;
    private static final int MICROPHONE_REQUEST = 1701;

    public int getMicrophonePermissionState() {
        return checkSelfPermission(Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED
                ? 1 : microphonePermissionState;
    }
    public void requestMicrophonePermission() {
        microphonePermissionState = 0;
        runOnUiThread(() -> {
            if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED) {
                microphonePermissionState = 1;
            } else {
                requestPermissions(new String[]{Manifest.permission.RECORD_AUDIO}, MICROPHONE_REQUEST);
            }
        });
    }
    @Override public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] results) {
        super.onRequestPermissionsResult(requestCode, permissions, results);
        if (requestCode == MICROPHONE_REQUEST) {
            microphonePermissionState = results.length > 0 && results[0] == PackageManager.PERMISSION_GRANTED ? 1 : -1;
        }
    }

    @Override public void onCreate(Bundle state) {
        launchAddress = readLaunchAddress(getIntent());
        super.onCreate(state);
        immersive();
    }
    @Override protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        launchAddress = readLaunchAddress(intent);
    }
    @Override public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if (focused) immersive();
    }
    private void immersive() {
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
    }
    private static String readLaunchAddress(Intent intent) {
        if (intent == null) return "";
        String address = intent.getDataString();
        if (address == null) address = intent.getStringExtra("link_address");
        return address != null && address.startsWith("link://") && address.length() <= 2048 ? address : "";
    }
    public String getLaunchAddress() { return launchAddress; }
    public void showFatalError(final String message) {
        final String bounded = message == null ? "LINK could not start." : message.substring(0, Math.min(1024, message.length()));
        Log.e(TAG, bounded);
        runOnUiThread(() -> Toast.makeText(this, bounded, Toast.LENGTH_LONG).show());
    }

    private static Paint paint(int color, float size, boolean bold) {
        Paint result = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.SUBPIXEL_TEXT_FLAG);
        result.setColor(color);
        result.setTextSize(size);
        result.setTypeface(bold ? Typeface.create("sans-serif-medium", Typeface.NORMAL) : Typeface.create("sans-serif", Typeface.NORMAL));
        return result;
    }
    private static void line(Canvas canvas, String text, float x, float y, float width, int color, float size, boolean bold, boolean centered) {
        Paint ink = paint(color, size, bold);
        String bounded = TextUtils.ellipsize(text == null ? "" : text, new TextPaint(ink), Math.max(1, width), TextUtils.TruncateAt.END).toString();
        ink.setTextAlign(centered ? Paint.Align.CENTER : Paint.Align.LEFT);
        canvas.drawText(bounded, x, y, ink);
    }
    private static RectF rect(JSONObject widget) {
        JSONArray value = widget.optJSONArray("rect");
        double x = widget.optDouble("x", 0), y = widget.optDouble("y", 0);
        double width = widget.optDouble("width", 0), height = widget.optDouble("height", 0);
        if (value != null && value.length() == 4) {
            x=value.optDouble(0,0); y=value.optDouble(1,0); width=value.optDouble(2,0); height=value.optDouble(3,0);
        } else {
            JSONObject box = widget.optJSONObject("rect");
            if (box != null) {x=box.optDouble("x",0);y=box.optDouble("y",0);width=box.optDouble("width",0);height=box.optDouble("height",0);}
        }
        if (!Double.isFinite(x) || !Double.isFinite(y) || !Double.isFinite(width) || !Double.isFinite(height)) return new RectF();
        return new RectF((float)Math.max(0,x*PANEL_WIDTH),(float)Math.max(0,y*PANEL_HEIGHT),
                (float)Math.min(PANEL_WIDTH,(x+Math.max(0,width))*PANEL_WIDTH),
                (float)Math.min(PANEL_HEIGHT,(y+Math.max(0,height))*PANEL_HEIGHT));
    }
    /** JSON widgets use normalized coordinates whose origin is the panel's top-left. */
    public Bitmap renderPanel(String description) {
        Bitmap bitmap = Bitmap.createBitmap(PANEL_WIDTH, PANEL_HEIGHT, Bitmap.Config.ARGB_8888);
        Canvas canvas = new Canvas(bitmap);
        canvas.drawColor(Color.rgb(248, 251, 250));
        try {
            if (description == null || description.length() > 131072) throw new IllegalArgumentException("Panel description exceeds its bound");
            JSONObject panel = new JSONObject(description);
            boolean home = panel.optBoolean("home", true);
            line(canvas, "LINK", 90, 104, 245, INK, 76, true, false);
            line(canvas, "Every World. One Link.", 350, 91, 660, MUTED, 28, false, false);
            line(canvas, home ? "HOME / QUEST" : "BROWSE / QUEST", PANEL_WIDTH-170, 89, 280, MUTED, 20, true, true);
            JSONArray widgets = panel.optJSONArray("widgets");
            String hovered = panel.optString("hovered", "");
            if (widgets != null) for (int index=0;index<Math.min(widgets.length(),96);++index) {
                JSONObject widget = widgets.optJSONObject(index);
                if (widget == null) continue;
                RectF bounds = rect(widget);
                if (bounds.width() < 2 || bounds.height() < 2) continue;
                String id=widget.optString("id", ""), label=widget.optString("label", "");
                boolean enabled=widget.optBoolean("enabled",true), accent=widget.optBoolean("accent",false), address=id.equals("address");
                boolean key=id.startsWith("key:"), hot=id.equals(hovered);
                Paint fill=paint(!enabled ? Color.rgb(237,241,239) : accent ? ACCENT : hot ? Color.rgb(221,237,229) : Color.WHITE,0,false);
                canvas.drawRoundRect(bounds, key?12:22,key?12:22,fill);
                Paint border=paint(hot?ACCENT:Color.rgb(205,220,213),0,false);
                border.setStyle(Paint.Style.STROKE);border.setStrokeWidth(hot?3:2);
                canvas.drawRoundRect(bounds,key?12:22,key?12:22,border);
                if (address) {
                    String value=panel.optString("address",label);
                    if (value.isEmpty()) value="link://server/world";
                    line(canvas,value,bounds.left+24,bounds.centerY()+10,bounds.width()-48,value.equals("link://server/world")?MUTED:INK,30,false,false);
                } else {
                    line(canvas,label,bounds.centerX(),bounds.centerY()+10,bounds.width()-20,!enabled?MUTED:accent?Color.WHITE:INK,key?26:27,accent,true);
                }
            }
            String error=panel.optString("error", ""),status=panel.optString("status", "");
            if (status.isEmpty()) status=panel.optString("voice", "");
            if (!error.isEmpty()) line(canvas,error,80,984,PANEL_WIDTH-160,Color.rgb(164,58,47),23,false,false);
            else if (!status.isEmpty()) line(canvas,status,80,984,PANEL_WIDTH-160,MUTED,23,false,false);
        } catch (Exception error) {
            Log.e(TAG,"Browser panel rasterization failed",error);
            line(canvas,"The browser panel could not be drawn.",80,300,1300,INK,34,false,false);
        }
        return bitmap;
    }

    /** The legacy bridge delegates to the authored-aspect version. */
    public Bitmap renderText(String text, String color, boolean background) {
        return renderText(text,color,background,2.0);
    }
    /** Fit readable system-font text into the authored plane's aspect, at bounded resolution. */
    public Bitmap renderText(String text, String color, boolean background, double aspect) {
        String bounded=text==null?"":text.substring(0,Math.min(8192,text.length()));
        int foreground=Color.WHITE;
        try { foreground=Color.parseColor(color); } catch (Exception ignored) { }
        if (!Double.isFinite(aspect) || aspect <= 0) aspect=2;
        aspect=Math.max(.03125,Math.min(32,aspect));
        int width=aspect>=1?1024:Math.max(32,(int)Math.round(1024*aspect));
        int height=aspect>=1?Math.max(32,(int)Math.round(1024/aspect)):1024;
        int padding=Math.max(2,Math.min(24,Math.min(width,height)/16));
        int contentWidth=Math.max(1,width-padding*2), contentHeight=Math.max(1,height-padding*2);
        TextPaint ink=new TextPaint(Paint.ANTI_ALIAS_FLAG|Paint.SUBPIXEL_TEXT_FLAG);
        ink.setTypeface(Typeface.create("sans-serif",Typeface.NORMAL));ink.setColor(foreground);
        float low=6,high=Math.min(256,contentHeight);
        for (int index=0;index<12;++index) {
            float size=(low+high)*.5f;ink.setTextSize(size);
            StaticLayout trial=StaticLayout.Builder.obtain(bounded,0,bounded.length(),ink,contentWidth)
                    .setAlignment(Layout.Alignment.ALIGN_CENTER).setIncludePad(true).setLineSpacing(0,1).build();
            if (trial.getHeight()<=contentHeight) low=size;else high=size;
        }
        ink.setTextSize(low);
        StaticLayout layout=StaticLayout.Builder.obtain(bounded,0,bounded.length(),ink,contentWidth)
                .setAlignment(Layout.Alignment.ALIGN_CENTER).setIncludePad(true).setMaxLines(64)
                .setEllipsize(TextUtils.TruncateAt.END).setLineSpacing(0,1).build();
        Bitmap bitmap=Bitmap.createBitmap(width,height,Bitmap.Config.ARGB_8888);
        Canvas canvas=new Canvas(bitmap);
        canvas.drawColor(background?Color.rgb(19,36,39):Color.TRANSPARENT);
        canvas.save();canvas.translate(padding,Math.max(padding,(height-layout.getHeight())*.5f));
        layout.draw(canvas);canvas.restore();
        return bitmap;
    }
    /** Decodes only a bounded local asset/cache image; no network or arbitrary URI handling. */
    public Bitmap loadImage(String absolutePath) {
        if (absolutePath==null || absolutePath.length()>4096) return null;
        File file=new File(absolutePath);
        if (!file.isAbsolute() || !file.isFile() || file.length()>16L*1024*1024) return null;
        BitmapFactory.Options options=new BitmapFactory.Options();options.inJustDecodeBounds=true;
        BitmapFactory.decodeFile(absolutePath,options);
        if (options.outWidth<1 || options.outHeight<1 || options.outWidth>4096 || options.outHeight>4096) return null;
        // Keep the 27-photo gallery inside the mobile texture budget. Decode
        // sampled pixels directly instead of allocating the full camera image.
        options.inSampleSize=1;
        while ((options.outWidth+options.inSampleSize-1)/options.inSampleSize>768
                || (options.outHeight+options.inSampleSize-1)/options.inSampleSize>768
                || 4L*((options.outWidth+options.inSampleSize-1)/options.inSampleSize)
                    *((options.outHeight+options.inSampleSize-1)/options.inSampleSize)>4L*1024*1024) {
            options.inSampleSize*=2;
        }
        options.inJustDecodeBounds=false;options.inPreferredConfig=Bitmap.Config.ARGB_8888;options.inScaled=false;
        return BitmapFactory.decodeFile(absolutePath,options);
    }
}
