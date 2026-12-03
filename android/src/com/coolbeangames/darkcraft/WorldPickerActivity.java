package com.coolbeangames.darkcraft;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.graphics.Color;
import android.os.Bundle;
import android.view.View;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.*;

public final class WorldPickerActivity extends Activity {
    private File worlds;
    private static final String META = "android-world.properties";

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        worlds = new File(getFilesDir(), "saves");
        worlds.mkdirs();
        showWorlds();
    }

    @Override protected void onResume() {
        super.onResume();
        if (worlds != null) showWorlds();
    }

    private int dp(int value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }

    private Button button(String text, View.OnClickListener action) {
        Button button = new Button(this);
        button.setText(text);
        button.setOnClickListener(action);
        return button;
    }

    private void showWorlds() {
        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true);
        scroll.setBackgroundColor(Color.rgb(18, 23, 22));
        LinearLayout list = new LinearLayout(this);
        list.setOrientation(LinearLayout.VERTICAL);
        list.setPadding(dp(24), dp(16), dp(24), dp(16));
        scroll.addView(list);
        TextView title = new TextView(this);
        title.setText("DarkCraft");
        title.setTextSize(30);
        title.setTextColor(Color.rgb(230, 220, 196));
        list.addView(title);
        list.addView(button("New World", view -> createWorld()));
        File[] folders = worlds.listFiles(File::isDirectory);
        if (folders != null) {
            Arrays.sort(folders, Comparator.comparing(File::getName));
            for (File folder : folders) {
                Properties metadata = new Properties();
                try (InputStream stream = new FileInputStream(new File(folder, META))) {
                    metadata.load(stream);
                    String name = metadata.getProperty("name");
                    int seed = Integer.parseUnsignedInt(metadata.getProperty("seed"));
                    if (name == null || name.isEmpty()) continue;
                    LinearLayout row = new LinearLayout(this);
                    String label = metadata.getProperty("seedLabel", metadata.getProperty("seed"));
                    row.addView(button(name + "   ·   " + label, view -> open(folder, seed)),
                            new LinearLayout.LayoutParams(0, -2, 1));
                    row.addView(button("Delete", view -> confirmDelete(folder, name)));
                    list.addView(row);
                } catch (IOException | RuntimeException invalid) {
                    android.util.Log.w("DarkCraft", "Unreadable world picker metadata for " + folder.getName(), invalid);
                }
            }
        }
        setContentView(scroll);
    }

    private void createWorld() {
        LinearLayout form = new LinearLayout(this);
        form.setOrientation(LinearLayout.VERTICAL);
        form.setPadding(dp(18), dp(12), dp(18), 0);
        EditText name = new EditText(this);
        name.setSingleLine();
        name.setHint("World name");
        name.setFilters(new android.text.InputFilter[]{new android.text.InputFilter.LengthFilter(80)});
        form.addView(name);
        EditText seed = new EditText(this);
        seed.setSingleLine();
        seed.setHint("Seed (words, number, or blank)");
        seed.setFilters(new android.text.InputFilter[]{new android.text.InputFilter.LengthFilter(128)});
        form.addView(seed);
        AlertDialog dialog = new AlertDialog.Builder(this).setTitle("New World").setView(form)
                .setPositiveButton("Create", null).setNegativeButton("Cancel", null).create();
        dialog.setOnShowListener(ignored -> dialog.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(view -> {
            String worldName = name.getText().toString().trim();
            if (worldName.isEmpty()) { name.setError("Enter a world name"); return; }
            String seedText = seed.getText().toString();
            int seedValue = seedValue(seedText);
            File folder = new File(worlds, "world-" + UUID.randomUUID());
            try {
                if (!folder.mkdir()) throw new IOException("Could not create save folder");
                Properties metadata = new Properties();
                metadata.setProperty("name", worldName);
                metadata.setProperty("seed", Integer.toUnsignedString(seedValue));
                metadata.setProperty("seedLabel", seedText.isEmpty() ? Integer.toUnsignedString(seedValue) : seedText);
                File temporary = new File(folder, "metadata.tmp");
                try (OutputStream stream = new FileOutputStream(temporary)) {
                    metadata.store(stream, "DarkCraft world");
                }
                if (!temporary.renameTo(new File(folder, META))) throw new IOException("Could not publish metadata");
                dialog.dismiss();
                open(folder, seedValue);
            } catch (IOException error) {
                Toast.makeText(this, "World could not be created", Toast.LENGTH_LONG).show();
            }
        }));
        dialog.show();
    }

    static int seedValue(String seed) {
        if (seed.isEmpty()) return new java.security.SecureRandom().nextInt();
        try {
            if (seed.matches("[0-9]+")) return Integer.parseUnsignedInt(seed);
        } catch (NumberFormatException ignored) {}
        int hash = 0x811c9dc5;
        for (byte next : seed.getBytes(StandardCharsets.UTF_8)) hash = (hash ^ (next & 255)) * 0x01000193;
        return hash;
    }

    private void open(File folder, int seed) {
        Intent intent = new Intent(this, android.app.NativeActivity.class);
        intent.putExtra("world", folder.getName());
        intent.putExtra("seed", seed);
        startActivity(intent);
    }

    private void confirmDelete(File folder, String name) {
        new AlertDialog.Builder(this).setTitle("Delete world?")
                .setMessage(name + " will be moved out of the world list.")
                .setNegativeButton("Cancel", null)
                .setPositiveButton("Delete", (dialog, which) -> {
                    File retired = new File(getFilesDir(), "deleted-worlds");
                    retired.mkdirs();
                    if (!folder.renameTo(new File(retired, folder.getName()))) {
                        Toast.makeText(this, "World could not be moved", Toast.LENGTH_LONG).show();
                    }
                    showWorlds();
                }).show();
    }
}
