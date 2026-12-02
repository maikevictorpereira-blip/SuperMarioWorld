package com.smwport;

import android.content.Intent;

import org.libsdl.app.SDLActivity;

import java.util.ArrayList;
import java.util.List;

/** Runs the native game (libmain.so) and forwards the launcher's options as argv. */
public class SmwActivity extends SDLActivity {

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL2", "main" };
    }

    @Override
    protected String[] getArguments() {
        Intent intent = getIntent();
        List<String> args = new ArrayList<>();
        args.add("smw");
        args.add("--aspect");
        String aspect = intent.getStringExtra(LauncherActivity.EXTRA_ASPECT);
        args.add(aspect != null ? aspect : "16:9");
        if (!intent.getBooleanExtra(LauncherActivity.EXTRA_VSYNC, true)) args.add("--no-vsync");
        if (intent.getBooleanExtra(LauncherActivity.EXTRA_BFI, false)) args.add("--bfi");
        if (intent.getBooleanExtra(LauncherActivity.EXTRA_INTEGER, false)) args.add("--integer");
        if (!intent.getBooleanExtra(LauncherActivity.EXTRA_HUD_EDGES, true)) args.add("--no-hud-edges");
        return args.toArray(new String[0]);
    }
}
