package com.coolbeangames.darkcraft;

import android.app.NativeActivity;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.app.AlertDialog;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.widget.FrameLayout;
import android.widget.TextView;
import android.media.AudioAttributes;
import android.media.SoundPool;
import android.content.res.AssetFileDescriptor;
import java.util.HashMap;
import java.io.IOException;
import java.io.InputStream;

public final class DarkCraftActivity extends NativeActivity {
    private TextView loading;
    private boolean frameReady;
    private SoundPool audio;
    private final HashMap<String, Integer> samples = new HashMap<>();
    private final HashMap<Integer, Boolean> loaded = new HashMap<>();
    private final HashMap<String, Integer> loops = new HashMap<>();
    private final HashMap<String, Boolean> desiredLoops = new HashMap<>();

    @Override public void onCreate(Bundle state) {
        try { super.onCreate(state); }
        catch (RuntimeException | LinkageError failure) {
            android.util.Log.e("DarkCraft", "Native engine could not load", failure);
            showStartupError("The native game engine could not start.");
            return;
        }
        loading = new TextView(this);
        loading.setTextColor(Color.WHITE);
        loading.setBackgroundColor(Color.rgb(21, 27, 24));
        loading.setText("Loading DarkCraft world…");
        loading.setGravity(Gravity.CENTER);
        loading.setTextSize(22);
        ((FrameLayout)getWindow().getDecorView()).addView(loading,
                new FrameLayout.LayoutParams(-1, -1));
        new Handler(Looper.getMainLooper()).postDelayed(() -> {
            if (!frameReady && loading != null && !isFinishing())
                loading.setText("DarkCraft is still waiting for the world or graphics surface.\nPress Back to return to the world picker.");
        }, 15000);
        initAudio();
    }

    public void firstGameFrame() {
        runOnUiThread(() -> {
            frameReady = true;
            if (loading != null && loading.getParent() instanceof FrameLayout)
                ((FrameLayout)loading.getParent()).removeView(loading);
            loading = null;
        });
    }

    public void showStartupError(String message) {
        runOnUiThread(() -> {
            if (!isFinishing()) new AlertDialog.Builder(this).setTitle("DarkCraft could not start")
                    .setMessage(message).setCancelable(false)
                    .setPositiveButton("World Picker", (dialog, which) -> finish()).show();
        });
    }

    private void initAudio() {
        AudioAttributes attributes = new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME)
                .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build();
        audio = new SoundPool.Builder().setMaxStreams(16).setAudioAttributes(attributes).build();
        audio.setOnLoadCompleteListener((pool, id, status) -> {
            loaded.put(id, status == 0);
            if (status == 0) for (String name : desiredLoops.keySet())
                if (Integer.valueOf(id).equals(samples.get(name))) updateLoop(name);
        });
    }

    private int loadSound(String name) {
        if (samples.containsKey(name)) return samples.get(name);
        try (AssetFileDescriptor asset = getAssets().openFd("audio/" + name + ".wav")) {
            int id = audio.load(asset, 1);
            samples.put(name, id);
            return id;
        } catch (IOException error) {
            samples.put(name, 0);
            android.util.Log.w("DarkCraft", "Could not load game sound " + name, error);
            return 0;
        }
    }

    private void updateLoop(String name) {
        if (audio == null) return;
        if (!Boolean.TRUE.equals(desiredLoops.get(name))) {
            Integer stream = loops.remove(name);
            if (stream != null) audio.stop(stream);
            return;
        }
        int sample = loadSound(name);
        if (!loops.containsKey(name) && Boolean.TRUE.equals(loaded.get(sample))) {
            float gain = name.equals("drone") ? .64f : name.equals("glitch-static") ? .48f : .36f;
            int stream = audio.play(sample, gain, gain, 2, -1, 1);
            if (stream != 0) loops.put(name, stream);
        }
    }

    public void gameSound(String name, int command) {
        runOnUiThread(() -> {
            if (audio == null) return;
            if (command != 0) {
                desiredLoops.put(name, command > 0);
                updateLoop(name);
            } else {
                int sample = loadSound(name);
                if (Boolean.TRUE.equals(loaded.get(sample))) audio.play(sample, .75f, .75f, 1, 0, 1);
            }
        });
    }

    @Override protected void onPause() {
        if (audio != null) audio.autoPause();
        super.onPause();
    }

    @Override protected void onResume() {
        super.onResume();
        if (audio != null) audio.autoResume();
    }

    @Override protected void onDestroy() {
        if (audio != null) { audio.release(); audio = null; }
        super.onDestroy();
    }

    public Bitmap loadAtlas(int kind, int count) {
        if (kind == 2) {
            Bitmap font = Bitmap.createBitmap(256, 128, Bitmap.Config.ARGB_8888);
            Canvas canvas = new Canvas(font);
            Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
            paint.setColor(Color.WHITE);
            paint.setTypeface(Typeface.MONOSPACE);
            paint.setTextSize(16);
            for (int c = 32; c < 127; ++c) {
                int i = c - 32;
                canvas.drawText(Character.toString((char)c), i % 16 * 16 + 2, i / 16 * 20 + 16, paint);
            }
            return font;
        }
        int height = kind == 0 ? 512 : 1024;
        Bitmap atlas = Bitmap.createBitmap(2048, height, Bitmap.Config.ARGB_8888);
        Canvas canvas = new Canvas(atlas);
        String prefix = kind == 0 ? "block-" : "item-";
        for (int id = 0; id < count; ++id) {
            try (InputStream stream = getAssets().open("catalog/textures/" + prefix + id + ".png")) {
                Bitmap tile = BitmapFactory.decodeStream(stream);
                if (tile == null || tile.getWidth() != 96 || tile.getHeight() != 64) continue;
                canvas.drawBitmap(tile, id % 16 * 128, id / 16 * 64, null);
                tile.recycle();
            } catch (IOException ignored) {
                // Gaps in the stable item ID list have no texture asset.
            }
        }
        return atlas;
    }
}
