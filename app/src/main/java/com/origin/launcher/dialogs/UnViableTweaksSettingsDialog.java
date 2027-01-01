package com.origin.launcher.dialogs;

import android.app.Dialog;
import android.content.Context;
import android.graphics.Color;
import android.view.Gravity;
import android.view.ViewGroup;
import android.view.Window;
import android.widget.AdapterView;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.Spinner;
import android.widget.TextView;

import com.origin.launcher.R;
import com.origin.launcher.Launcher.inbuilt.manager.UnViableTweaksSettings;
import com.origin.launcher.Launcher.inbuilt.model.ModIds;

import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/** Color and RGB-cycle editor for the supplied OpenGL visual tweaks. */
public final class UnViableTweaksSettingsDialog {
    private UnViableTweaksSettingsDialog() {}

    private interface BooleanChange {
        void changed(boolean value);
    }

    private interface ColorChange {
        void changed(int value);
    }

    private interface IntChange {
        void changed(int value);
    }

    public static void show(Context context, String modId) {
        if (!ModIds.isUnViableTweaksSetting(modId)) return;
        final Dialog dialog = new Dialog(context, R.style.Theme_Material3_Dark_NoActionBar_Custom);
        dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);

        LinearLayout content = new LinearLayout(context);
        populate(context, content, modId);

        LinearLayout actions = new LinearLayout(context);
        actions.setOrientation(LinearLayout.HORIZONTAL);
        actions.setGravity(Gravity.END);
        actions.setPadding(0, dp(context, 16), 0, 0);
        Button reset = new Button(context);
        reset.setText("Reset");
        reset.setAllCaps(false);
        reset.setOnClickListener(v -> {
            UnViableTweaksSettings.reset(context);
            dialog.dismiss();
        });
        actions.addView(reset);
        Button done = new Button(context);
        done.setText("Done");
        done.setAllCaps(false);
        done.setOnClickListener(v -> dialog.dismiss());
        actions.addView(done);
        content.addView(actions, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        ScrollView scroll = new ScrollView(context);
        scroll.addView(content, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        dialog.setContentView(scroll, new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        dialog.show();
        Window window = dialog.getWindow();
        if (window != null) {
            window.setLayout((int) (context.getResources().getDisplayMetrics().widthPixels * 0.92f),
                    ViewGroup.LayoutParams.WRAP_CONTENT);
        }
    }

    /** Adds the actual visual-tweak controls to a screen or dialog. */
    public static void populate(Context context, LinearLayout content, String modId) {
        if (!ModIds.isUnViableTweaksSetting(modId)) return;
        content.setOrientation(LinearLayout.VERTICAL);
        int padding = dp(context, 20);
        content.setPadding(padding, padding, padding, padding);

        TextView title = new TextView(context);
        title.setText(titleFor(modId));
        title.setTextSize(20);
        title.setTextColor(Color.WHITE);
        title.setTypeface(title.getTypeface(), android.graphics.Typeface.BOLD);
        content.addView(title, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        TextView hint = new TextView(context);
        if (ModIds.HIT_COLOR.equals(modId)) {
            hint.setText("Hit tint opacity: 100% is fully opaque; lower values fade the tint. "
                    + "RGB Cycle overrides the selected color.");
        } else if (ModIds.FOG_COLOR.equals(modId)) {
            hint.setText("Colors use #AARRGGBB. RGB Cycle overrides the selected fog color.");
        } else {
            hint.setText("Colors use #AARRGGBB. RGB Cycle overrides the selected color.");
        }
        hint.setTextSize(13);
        hint.setTextColor(0xffb8b4c2);
        hint.setPadding(0, dp(context, 6), 0, dp(context, 12));
        content.addView(hint);

        if (ModIds.BLOCK_OUTLINE.equals(modId)) {
            addCheck(context, content, "RGB Cycle", UnViableTweaksSettings.isOutlineRgbEnabled(context),
                    value -> UnViableTweaksSettings.setOutlineRgbEnabled(context, value));
            addColorSpinner(context, content, "Outline color",
                    UnViableTweaksSettings.getOutlineColor(context),
                    new int[]{Color.parseColor("#FF0000FF"), Color.WHITE, Color.YELLOW,
                            Color.CYAN, Color.GREEN, Color.RED},
                    new String[]{"Default", "White", "Yellow", "Cyan", "Green", "Red"},
                    value -> UnViableTweaksSettings.setOutlineColor(context, value));
        } else if (ModIds.NAMETAG_COLOR.equals(modId)) {
            addCheck(context, content, "RGB Cycle", UnViableTweaksSettings.isNametagRgbEnabled(context),
                    value -> UnViableTweaksSettings.setNametagRgbEnabled(context, value));
            addColorSpinner(context, content, "Nametag color",
                    UnViableTweaksSettings.getNametagColor(context),
                    new int[]{Color.WHITE, Color.YELLOW, Color.CYAN, Color.GREEN, Color.RED},
                    new String[]{"White", "Yellow", "Cyan", "Green", "Red"},
                    value -> UnViableTweaksSettings.setNametagColor(context, value));
        } else if (ModIds.HIT_COLOR.equals(modId)) {
            addCheck(context, content, "RGB Cycle", UnViableTweaksSettings.isHitRgbEnabled(context),
                    value -> UnViableTweaksSettings.setHitRgbEnabled(context, value));
            addColorSpinner(context, content, "Hit color",
                    UnViableTweaksSettings.getHitColor(context),
                    colorPresets(), colorPresetNames(),
                    value -> UnViableTweaksSettings.setHitColor(context, value));
            addOpacitySlider(context, content, "Hit tint opacity",
                    UnViableTweaksSettings.getHitOpacity(context),
                    value -> UnViableTweaksSettings.setHitOpacity(context, value));
        } else if (ModIds.FOG_COLOR.equals(modId)) {
            addCheck(context, content, "RGB Cycle", UnViableTweaksSettings.isFogRgbEnabled(context),
                    value -> UnViableTweaksSettings.setFogRgbEnabled(context, value));
            addColorSpinner(context, content, "Fog color",
                    UnViableTweaksSettings.getFogColor(context),
                    colorPresets(), colorPresetNames(),
                    value -> UnViableTweaksSettings.setFogColor(context, value));
        } else if (ModIds.SHADOW_COLOR_OVERRIDE.equals(modId)) {
            addColorSpinner(context, content, "Shadow color",
                    UnViableTweaksSettings.getShadowColor(context),
                    new int[]{Color.parseColor("#4DFF0000"), Color.parseColor("#4DFFFFFF"),
                            Color.parseColor("#4DFFFF00"), Color.parseColor("#4D00FFFF"),
                            Color.parseColor("#4D00FF00")},
                    new String[]{"Default", "White", "Yellow", "Cyan", "Green"},
                    value -> UnViableTweaksSettings.setShadowColor(context, value));
        }
    }

    private static String titleFor(String modId) {
        if (ModIds.BLOCK_OUTLINE.equals(modId)) return "Block Outline & Overlay";
        if (ModIds.NAMETAG_COLOR.equals(modId)) return "Nametag Color";
        if (ModIds.HIT_COLOR.equals(modId)) return "Hit Color";
        if (ModIds.FOG_COLOR.equals(modId)) return "Fog Color";
        return "Shadow Color Override";
    }

    private static int[] colorPresets() {
        return new int[]{
                Color.parseColor("#FFFF0000"), Color.parseColor("#FFFF8000"),
                Color.parseColor("#FFFFFF00"), Color.parseColor("#FF80FF00"),
                Color.parseColor("#FF00FF00"), Color.parseColor("#FF00FF80"),
                Color.parseColor("#FF00FFFF"), Color.parseColor("#FF0080FF"),
                Color.parseColor("#FF0000FF"), Color.parseColor("#FF8000FF"),
                Color.parseColor("#FFFF00FF"), Color.parseColor("#FFFF0080"),
                Color.WHITE
        };
    }

    private static String[] colorPresetNames() {
        return new String[]{"Red", "Orange", "Yellow", "Lime", "Green", "Spring",
                "Cyan", "Azure", "Blue", "Violet", "Magenta", "Pink", "White"};
    }

    private static void addCheck(Context context, LinearLayout parent, String label,
                                 boolean initial, BooleanChange listener) {
        CheckBox check = new CheckBox(context);
        check.setText(label);
        check.setTextColor(Color.WHITE);
        check.setTextSize(15);
        check.setChecked(initial);
        check.setOnCheckedChangeListener((button, value) -> listener.changed(value));
        parent.addView(check, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
    }

    private static void addColorSpinner(Context context, LinearLayout parent, String label,
            int current, int[] presetColors, String[] presetNames, ColorChange listener) {
        TextView title = new TextView(context);
        title.setText(label);
        title.setTextColor(Color.WHITE);
        title.setTextSize(15);
        title.setPadding(0, dp(context, 12), 0, 0);
        parent.addView(title);

        List<Integer> colors = new ArrayList<>();
        List<String> names = new ArrayList<>();
        boolean found = false;
        for (int i = 0; i < presetColors.length; ++i) {
            colors.add(presetColors[i]);
            names.add(presetNames[i]);
            if (presetColors[i] == current) found = true;
        }
        if (!found) {
            colors.add(0, current);
            names.add(0, String.format(Locale.US, "#%08X", current));
        }

        ArrayAdapter<String> adapter = new ArrayAdapter<>(context,
                android.R.layout.simple_spinner_item, names);
        adapter.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        Spinner spinner = new Spinner(context);
        spinner.setAdapter(adapter);
        spinner.setSelection(Math.max(0, colors.indexOf(current)));
        final boolean[] initialSelection = {true};
        spinner.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> parent, android.view.View view,
                    int position, long id) {
                if (initialSelection[0]) {
                    initialSelection[0] = false;
                    return;
                }
                listener.changed(colors.get(position));
            }

            @Override
            public void onNothingSelected(AdapterView<?> parent) {}
        });
        parent.addView(spinner, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
    }

    private static void addOpacitySlider(Context context, LinearLayout parent, String label,
            int current, IntChange listener) {
        LinearLayout heading = new LinearLayout(context);
        heading.setOrientation(LinearLayout.HORIZONTAL);
        heading.setGravity(Gravity.CENTER_VERTICAL);
        heading.setPadding(0, dp(context, 12), 0, 0);

        TextView title = new TextView(context);
        title.setText(label);
        title.setTextColor(Color.WHITE);
        title.setTextSize(15);
        heading.addView(title, new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.WRAP_CONTENT, 1));

        TextView value = new TextView(context);
        value.setText(current + "%");
        value.setTextColor(Color.WHITE);
        value.setTextSize(14);
        heading.addView(value);
        parent.addView(heading);

        SeekBar seekBar = new SeekBar(context);
        seekBar.setMax(100);
        seekBar.setProgress(current);
        seekBar.setMinHeight(dp(context, 48));
        seekBar.setContentDescription(label);
        seekBar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar bar, int progress, boolean fromUser) {
                value.setText(progress + "%");
                if (fromUser) listener.changed(progress);
            }

            @Override
            public void onStartTrackingTouch(SeekBar bar) {}

            @Override
            public void onStopTrackingTouch(SeekBar bar) {
                listener.changed(bar.getProgress());
            }
        });
        parent.addView(seekBar, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
    }

    private static int dp(Context context, int value) {
        return Math.round(value * context.getResources().getDisplayMetrics().density);
    }
}
