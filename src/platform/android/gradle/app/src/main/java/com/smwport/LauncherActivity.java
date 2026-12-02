package com.smwport;

import android.app.Activity;
import android.content.Intent;
import android.content.SharedPreferences;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Spinner;
import android.widget.TextView;
import android.widget.Toast;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;

/**
 * Start screen: the user picks their own ROM files (copied to app storage; no game
 * data ships with the app), chooses display options and starts the game.
 */
public class LauncherActivity extends Activity {

    public static final String EXTRA_ASPECT = "aspect";
    public static final String EXTRA_VSYNC = "vsync";
    public static final String EXTRA_BFI = "bfi";
    public static final String EXTRA_INTEGER = "integer";
    public static final String EXTRA_HUD_EDGES = "hud_edges";

    private static final int REQ_ROM = 1;
    private static final int REQ_ALLSTARS = 2;
    private static final String[] ASPECTS = { "16:9", "16:10", "21:9", "4:3" };

    private TextView status;
    private Spinner aspect;
    private CheckBox vsync, bfi, integer, hudEdges;
    private SharedPreferences prefs;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        prefs = getSharedPreferences("smw", MODE_PRIVATE);

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(48, 32, 48, 32);

        TextView title = new TextView(this);
        title.setText("Super Mario World");
        title.setTextSize(24);
        root.addView(title);

        status = new TextView(this);
        root.addView(status);

        root.addView(button("Choose \"Super Mario World (USA).sfc\" (or a ROM hack)", v -> pick(REQ_ROM)));
        root.addView(button("Choose All-Stars + World ROM (optional, for Luigi)", v -> pick(REQ_ALLSTARS)));

        aspect = new Spinner(this);
        aspect.setAdapter(new ArrayAdapter<>(this, android.R.layout.simple_spinner_dropdown_item, ASPECTS));
        aspect.setSelection(prefs.getInt("aspect", 0));
        root.addView(aspect);

        vsync = check("VSync", prefs.getBoolean("vsync", true));
        bfi = check("Black frame insertion (120 Hz+ displays)", prefs.getBoolean("bfi", false));
        integer = check("Integer scaling", prefs.getBoolean("integer", false));
        hudEdges = check("Status bar at the screen edges", prefs.getBoolean("hud", true));
        root.addView(vsync);
        root.addView(bfi);
        root.addView(integer);
        root.addView(hudEdges);

        Button play = button("Play", v -> play());
        play.setGravity(Gravity.CENTER);
        root.addView(play);

        ScrollView scroll = new ScrollView(this);
        scroll.addView(root);
        setContentView(scroll);
        refreshStatus();
    }

    private Button button(String text, View.OnClickListener l) {
        Button b = new Button(this);
        b.setText(text);
        b.setOnClickListener(l);
        return b;
    }

    private CheckBox check(String text, boolean on) {
        CheckBox c = new CheckBox(this);
        c.setText(text);
        c.setChecked(on);
        return c;
    }

    private File romFile() { return new File(getFilesDir(), "rom.sfc"); }
    private File allStarsFile() { return new File(getFilesDir(), "allstars.sfc"); }

    private void refreshStatus() {
        status.setText("ROM: " + (romFile().exists() ? "ready" : "not selected")
                + "\nAll-Stars ROM: " + (allStarsFile().exists() ? "ready" : "not selected"));
    }

    private void pick(int request) {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("*/*");
        startActivityForResult(i, request);
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (result != RESULT_OK || data == null || data.getData() == null) return;
        File target = (request == REQ_ROM) ? romFile() : allStarsFile();
        try {
            copy(data.getData(), target);
        } catch (Exception e) {
            Toast.makeText(this, "Could not read that file: " + e.getMessage(), Toast.LENGTH_LONG).show();
        }
        refreshStatus();
    }

    private void copy(Uri from, File to) throws Exception {
        try (InputStream in = getContentResolver().openInputStream(from);
             OutputStream out = new FileOutputStream(to)) {
            byte[] buf = new byte[1 << 16];
            int n;
            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
        }
    }

    private void play() {
        if (!romFile().exists()) {
            Toast.makeText(this, "Choose a ROM first", Toast.LENGTH_SHORT).show();
            return;
        }
        prefs.edit()
                .putInt("aspect", aspect.getSelectedItemPosition())
                .putBoolean("vsync", vsync.isChecked())
                .putBoolean("bfi", bfi.isChecked())
                .putBoolean("integer", integer.isChecked())
                .putBoolean("hud", hudEdges.isChecked())
                .apply();

        Intent i = new Intent(this, SmwActivity.class);
        i.putExtra(EXTRA_ASPECT, ASPECTS[aspect.getSelectedItemPosition()]);
        i.putExtra(EXTRA_VSYNC, vsync.isChecked());
        i.putExtra(EXTRA_BFI, bfi.isChecked());
        i.putExtra(EXTRA_INTEGER, integer.isChecked());
        i.putExtra(EXTRA_HUD_EDGES, hudEdges.isChecked());
        startActivity(i);
    }
}
