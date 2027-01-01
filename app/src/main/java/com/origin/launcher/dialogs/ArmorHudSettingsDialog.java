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
import com.origin.launcher.Launcher.inbuilt.manager.ArmorHudSettings;

/** Shared Armor HUD editor used by the customize screen and Mod Menu. */
public final class ArmorHudSettingsDialog {
    private ArmorHudSettingsDialog() {}

    public static void show(Context context) {
        show(context, null);
    }

    public static void show(Context context, Runnable onChanged) {
        final Dialog dialog = new Dialog(context, R.style.Theme_Material3_Dark_NoActionBar_Custom);
        dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);

        LinearLayout content = new LinearLayout(context);
        populate(context, content);

        LinearLayout actions = new LinearLayout(context);
        actions.setOrientation(LinearLayout.HORIZONTAL);
        actions.setGravity(Gravity.END);
        actions.setPadding(0, dp(context, 16), 0, 0);
        Button reset = new Button(context);
        reset.setText("Reset");
        reset.setAllCaps(false);
        reset.setOnClickListener(v -> {
            ArmorHudSettings.reset(context);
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
        dialog.setOnDismissListener(ignored -> {
            ArmorHudSettings.sync(context);
            if (onChanged != null) onChanged.run();
        });
        dialog.show();
        Window window = dialog.getWindow();
        if (window != null) {
            window.setLayout((int) (context.getResources().getDisplayMetrics().widthPixels * 0.92f),
                    ViewGroup.LayoutParams.WRAP_CONTENT);
        }
    }

    /** Adds the actual editor controls to a screen or dialog without owning a window. */
    public static void populate(Context context, LinearLayout content) {
        content.setOrientation(LinearLayout.VERTICAL);
        int padding = dp(context, 20);
        content.setPadding(padding, padding, padding, padding);

        TextView title = new TextView(context);
        title.setText(R.string.armor_hud_settings);
        title.setTextSize(20);
        title.setTextColor(Color.WHITE);
        title.setTypeface(title.getTypeface(), android.graphics.Typeface.BOLD);
        content.addView(title, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        TextView hint = new TextView(context);
        hint.setText("Choose the equipment to show. Drag the Armor HUD preview in Customize to move it.");
        hint.setTextSize(13);
        hint.setTextColor(0xffb8b4c2);
        hint.setPadding(0, dp(context, 6), 0, dp(context, 12));
        content.addView(hint);

        addSlotChecks(context, content);
        addCheck(context, content, "Durability bars", ArmorHudSettings.isDurabilityEnabled(context),
                value -> ArmorHudSettings.setDurabilityEnabled(context, value));
        addCheck(context, content, "Durability numbers", ArmorHudSettings.areDurabilityNumbersEnabled(context),
                value -> ArmorHudSettings.setDurabilityNumbersEnabled(context, value));
        addCheck(context, content, "Horizontal layout", ArmorHudSettings.isHorizontal(context),
                value -> ArmorHudSettings.setHorizontal(context, value));

        addColorPicker(context, content);
        addSlider(context, content, "Item size", ArmorHudSettings.getSizeDp(context),
                ArmorHudSettings.MIN_SIZE_DP, ArmorHudSettings.MAX_SIZE_DP,
                value -> ArmorHudSettings.setSizeDp(context, value), value -> value + " dp");
        addSlider(context, content, "Opacity", ArmorHudSettings.getOpacity(context), 20, 100,
                value -> ArmorHudSettings.setOpacity(context, value), value -> value + "%");
    }

    private interface BooleanChange {
        void changed(boolean value);
    }

    private interface IntChange {
        void changed(int value);
    }

    private static void addSlotChecks(Context context, LinearLayout parent) {
        int[] slots = {ArmorHudSettings.HELMET, ArmorHudSettings.CHESTPLATE,
                ArmorHudSettings.LEGGINGS, ArmorHudSettings.BOOTS,
                ArmorHudSettings.OFFHAND, ArmorHudSettings.MAINHAND};
        String[] labels = {"Helmet", "Chestplate", "Leggings", "Boots", "Offhand", "Main hand"};
        for (int i = 0; i < slots.length; ++i) {
            final int slot = slots[i];
            addCheck(context, parent, labels[i], ArmorHudSettings.isSlotVisible(context, slot), value -> {
                int visible = ArmorHudSettings.getVisibleSlots(context);
                ArmorHudSettings.setVisibleSlots(context, value
                        ? visible | slot : visible & ~slot);
            });
        }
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

    private static void addColorPicker(Context context, LinearLayout parent) {
        TextView label = new TextView(context);
        label.setText("Durability text color");
        label.setTextColor(Color.WHITE);
        label.setTextSize(15);
        label.setPadding(0, dp(context, 12), 0, 0);
        parent.addView(label);

        final int[] colors = {Color.WHITE, Color.GREEN, Color.YELLOW, Color.RED, Color.CYAN};
        final String[] names = {"White", "Green", "Yellow", "Red", "Cyan"};
        Spinner spinner = new Spinner(context);
        ArrayAdapter<String> adapter = new ArrayAdapter<>(context,
                android.R.layout.simple_spinner_item, names);
        adapter.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        spinner.setAdapter(adapter);
        int selected = 0;
        int current = ArmorHudSettings.getTextColor(context);
        for (int i = 0; i < colors.length; ++i) if (colors[i] == current) selected = i;
        spinner.setSelection(selected);
        spinner.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> parent, android.view.View view, int position, long id) {
                ArmorHudSettings.setTextColor(context, colors[position]);
            }
            @Override public void onNothingSelected(AdapterView<?> parent) {}
        });
        parent.addView(spinner, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
    }

    private static void addSlider(Context context, LinearLayout parent, String label,
                                  int initial, int min, int max, IntChange listener,
                                  ValueLabel valueLabel) {
        TextView title = new TextView(context);
        title.setText(label);
        title.setTextColor(Color.WHITE);
        title.setTextSize(15);
        title.setPadding(0, dp(context, 12), 0, 0);
        parent.addView(title);

        LinearLayout row = new LinearLayout(context);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        SeekBar seek = new SeekBar(context);
        seek.setMax(max - min);
        seek.setProgress(initial - min);
        TextView value = new TextView(context);
        value.setTextColor(Color.WHITE);
        value.setTextSize(13);
        value.setGravity(Gravity.CENTER);
        value.setText(valueLabel.label(initial));
        row.addView(seek, new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        row.addView(value, new LinearLayout.LayoutParams(dp(context, 64),
                ViewGroup.LayoutParams.WRAP_CONTENT));
        parent.addView(row);
        seek.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar bar, int progress, boolean fromUser) {
                int newValue = min + progress;
                value.setText(valueLabel.label(newValue));
                if (fromUser) listener.changed(newValue);
            }
            @Override public void onStartTrackingTouch(SeekBar bar) {}
            @Override public void onStopTrackingTouch(SeekBar bar) {
                ArmorHudSettings.sync(context);
            }
        });
    }

    private interface ValueLabel {
        String label(int value);
    }

    private static int dp(Context context, int value) {
        return Math.round(value * context.getResources().getDisplayMetrics().density);
    }
}
