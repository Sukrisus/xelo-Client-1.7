package com.origin.launcher.dialogs;

import android.app.Activity;
import android.content.res.ColorStateList;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.AdapterView;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.Spinner;
import android.widget.TextView;

import androidx.core.content.res.ResourcesCompat;

import com.origin.launcher.Launcher.inbuilt.manager.ArmorHudSettings;
import com.origin.launcher.Launcher.inbuilt.manager.InbuiltModManager;
import com.origin.launcher.Launcher.inbuilt.manager.UnViableTweaksSettings;
import com.origin.launcher.Launcher.inbuilt.model.InbuiltMod;
import com.origin.launcher.Launcher.inbuilt.model.ModIds;
import com.origin.launcher.Launcher.inbuilt.overlay.InbuiltOverlayManager;
import com.origin.launcher.R;

/** Shared, window-free settings controls used by Mod Menu and the settings activity. */
public final class ModuleSettingsController {
    private static final int CARD_COLOR = 0xff131217;
    private static final int SELECTED_COLOR = 0xff474354;
    private static final int TEXT_PRIMARY = 0xffe8e6ef;
    private static final int TEXT_SECONDARY = 0xff9895a4;

    private final Activity activity;
    private final LinearLayout container;
    private final String modId;
    private final Runnable onBack;
    private final Runnable clickListener;
    private InbuiltModManager manager;

    public ModuleSettingsController(Activity activity, LinearLayout container,
                                    String modId, Runnable onBack) {
        this(activity, container, modId, onBack, null);
    }

    public ModuleSettingsController(Activity activity, LinearLayout container,
                                    String modId, Runnable onBack, Runnable clickListener) {
        this.activity = activity;
        this.container = container;
        this.modId = modId;
        this.onBack = onBack;
        this.clickListener = clickListener;
    }

    public void bind() {
        container.removeAllViews();
        manager = InbuiltModManager.getInstance(activity);

        if (ModIds.ARMOR_HUD.equals(modId)) {
            ArmorHudSettingsDialog.populate(activity, container);
            addActions(true);
            attachClickSounds(container);
            return;
        }
        if (ModIds.isUnViableTweaksSetting(modId)) {
            UnViableTweaksSettingsDialog.populate(activity, container, modId);
            addActions(true);
            attachClickSounds(container);
            return;
        }

        TextView title = boldText(modName() + " settings", 18);
        title.setPadding(dp(4), dp(2), dp(4), dp(6));
        container.addView(title, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        TextView description = text(descriptionFor(modId), 13);
        description.setTextColor(TEXT_SECONDARY);
        description.setPadding(dp(4), dp(2), dp(4), dp(16));
        container.addView(description, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        if (ModIds.AUTO_SPRINT.equals(modId)) {
            addAutoSprintSetting();
        } else if (ModIds.ZOOM.equals(modId) || ModIds.MOTION_BLUR.equals(modId)) {
            boolean zoom = ModIds.ZOOM.equals(modId);
            int initialValue = zoom ? manager.getZoomLevel() : manager.getMotionBlurAmount();
            addAmountSlider(zoom ? "Zoom amount" : "Motion Blur amount", initialValue, zoom);
        }
        addActions(false);
        attachClickSounds(container);
    }

    private void attachClickSounds(View view) {
        if (view.isClickable() || view instanceof SeekBar || view instanceof Spinner) {
            view.setOnTouchListener((v, event) -> {
                if (event.getActionMasked() == MotionEvent.ACTION_DOWN) playClick();
                return false;
            });
        }
        if (view instanceof ViewGroup) {
            ViewGroup group = (ViewGroup) view;
            for (int i = 0; i < group.getChildCount(); i++) {
                attachClickSounds(group.getChildAt(i));
            }
        }
    }

    private void playClick() {
        if (clickListener != null) clickListener.run();
    }

    private String modName() {
        for (InbuiltMod mod : manager.getAllMods(activity)) {
            if (mod.getId().equals(modId)) return mod.getName();
        }
        return modId;
    }

    private String descriptionFor(String id) {
        if (ModIds.AUTO_SPRINT.equals(id)) {
            return "Choose which key modifier activates AutoSprint.";
        }
        if (ModIds.ZOOM.equals(id)) return "Adjust how far the camera zooms in.";
        if (ModIds.MOTION_BLUR.equals(id)) return "Adjust the strength of the motion blur effect.";
        return "Configure this module.";
    }

    private void addAutoSprintSetting() {
        TextView label = text("AutoSprint key", 13);
        label.setTextColor(TEXT_SECONDARY);
        label.setPadding(dp(12), dp(8), dp(12), dp(4));
        container.addView(label);

        String[] options = {
                activity.getString(R.string.autosprint_key_ctrl),
                activity.getString(R.string.autosprint_key_shift)
        };
        ArrayAdapter<String> adapter = new ArrayAdapter<>(activity,
                android.R.layout.simple_spinner_item, options);
        adapter.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        Spinner spinner = new Spinner(activity);
        spinner.setAdapter(adapter);
        spinner.setSelection(manager.getAutoSprintKey() == KeyEvent.KEYCODE_SHIFT_LEFT ? 1 : 0);
        spinner.setBackground(shape(CARD_COLOR, dp(10)));
        spinner.setPadding(dp(12), dp(8), dp(12), dp(8));
        spinner.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> parent, android.view.View view,
                                       int position, long id) {
                manager.setAutoSprintKey(position == 1
                        ? KeyEvent.KEYCODE_SHIFT_LEFT : KeyEvent.KEYCODE_CTRL_LEFT);
            }

            @Override
            public void onNothingSelected(AdapterView<?> parent) {}
        });
        container.addView(spinner, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
    }

    private void addAmountSlider(String label, int initialValue, boolean zoom) {
        LinearLayout row = new LinearLayout(activity);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(dp(12), dp(8), dp(12), dp(8));
        row.setBackground(shape(CARD_COLOR, dp(12)));

        TextView labelView = text(label, 13);
        labelView.setTextColor(TEXT_SECONDARY);
        row.addView(labelView, new LinearLayout.LayoutParams(
                dp(120), ViewGroup.LayoutParams.WRAP_CONTENT));

        SeekBar seekBar = new SeekBar(activity);
        seekBar.setMin(0);
        seekBar.setMax(100);
        seekBar.setProgress(initialValue);
        seekBar.setMinHeight(dp(48));
        seekBar.setThumbTintList(ColorStateList.valueOf(TEXT_PRIMARY));
        seekBar.setProgressTintList(ColorStateList.valueOf(TEXT_SECONDARY));
        seekBar.setContentDescription(label);
        row.addView(seekBar, new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));

        TextView valueView = text(initialValue + "%", 13);
        valueView.setGravity(Gravity.CENTER);
        row.addView(valueView, new LinearLayout.LayoutParams(
                dp(48), ViewGroup.LayoutParams.WRAP_CONTENT));

        seekBar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar bar, int progress, boolean fromUser) {
                valueView.setText(progress + "%");
                if (fromUser) saveAmount(progress, zoom);
            }

            @Override
            public void onStartTrackingTouch(SeekBar bar) {}

            @Override
            public void onStopTrackingTouch(SeekBar bar) {
                int value = bar.getProgress();
                saveAmount(value, zoom);
                if (zoom) {
                    InbuiltOverlayManager overlays = InbuiltOverlayManager.getInstance();
                    if (overlays != null && overlays.getZoomOverlay() != null) {
                        overlays.getZoomOverlay().updateZoomLevel();
                    }
                }
            }
        });
        container.addView(row, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
    }

    private void saveAmount(int value, boolean zoom) {
        if (zoom) manager.setZoomLevel(value);
        else manager.setMotionBlurAmount(value);
    }

    private void addActions(boolean resettable) {
        LinearLayout actions = new LinearLayout(activity);
        actions.setOrientation(LinearLayout.HORIZONTAL);
        actions.setGravity(Gravity.END);
        actions.setPadding(0, dp(16), 0, dp(4));

        if (resettable) {
            Button reset = button(activity.getString(R.string.reset));
            reset.setOnClickListener(v -> {
                if (ModIds.ARMOR_HUD.equals(modId)) {
                    ArmorHudSettings.reset(activity);
                    ArmorHudSettings.sync(activity);
                } else {
                    UnViableTweaksSettings.reset(activity);
                    UnViableTweaksSettings.sync(activity);
                }
                bind();
            });
            actions.addView(reset);
        }

        Button back = button(activity.getString(R.string.back));
        back.setOnClickListener(v -> {
            if (ModIds.ARMOR_HUD.equals(modId)) ArmorHudSettings.sync(activity);
            if (ModIds.isUnViableTweaksSetting(modId)) UnViableTweaksSettings.sync(activity);
            if (onBack != null) onBack.run();
        });
        actions.addView(back);
        container.addView(actions, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
    }

    private Button button(String value) {
        Button button = new Button(activity);
        button.setText(value);
        button.setAllCaps(false);
        button.setTextSize(14);
        button.setMinWidth(dp(96));
        button.setMinHeight(dp(40));
        button.setPadding(dp(16), 0, dp(16), 0);
        button.setTypeface(font(R.font.google_sans_regular), Typeface.NORMAL);
        button.setTextColor(TEXT_PRIMARY);
        button.setBackground(shape(SELECTED_COLOR, dp(12)));
        button.setBackgroundTintList(null);
        button.setStateListAnimator(null);
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, dp(40));
        params.setMarginStart(dp(8));
        button.setLayoutParams(params);
        return button;
    }

    private TextView text(String value, float sizeSp) {
        TextView label = new TextView(activity);
        label.setText(value);
        label.setGravity(Gravity.CENTER_VERTICAL);
        label.setTextColor(TEXT_PRIMARY);
        label.setTextSize(sizeSp);
        label.setTypeface(font(R.font.google_sans_regular), Typeface.NORMAL);
        return label;
    }

    private TextView boldText(String value, float sizeSp) {
        TextView label = text(value, sizeSp);
        label.setTypeface(font(R.font.google_sans_bold), Typeface.NORMAL);
        return label;
    }

    private Typeface font(int resource) {
        Typeface typeface = ResourcesCompat.getFont(activity, resource);
        return typeface == null ? Typeface.DEFAULT : typeface;
    }

    private GradientDrawable shape(int color, int radius) {
        GradientDrawable drawable = new GradientDrawable();
        drawable.setColor(color);
        drawable.setCornerRadius(radius);
        return drawable;
    }

    private int dp(int value) {
        return Math.round(value * activity.getResources().getDisplayMetrics().density);
    }
}
