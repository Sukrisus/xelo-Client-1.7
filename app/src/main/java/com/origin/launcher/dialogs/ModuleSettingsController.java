package com.origin.launcher.dialogs;

import android.app.Activity;
import android.content.res.ColorStateList;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.ViewGroup;
import android.widget.AdapterView;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.Spinner;
import android.widget.Switch;
import android.widget.TextView;
import android.widget.Toast;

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
    private InbuiltModManager manager;
    private boolean restoringSwitch;

    public ModuleSettingsController(Activity activity, LinearLayout container,
                                    String modId, Runnable onBack) {
        this.activity = activity;
        this.container = container;
        this.modId = modId;
        this.onBack = onBack;
    }

    public void bind() {
        container.removeAllViews();
        manager = InbuiltModManager.getInstance(activity);

        if (ModIds.ARMOR_HUD.equals(modId)) {
            ArmorHudSettingsDialog.populate(activity, container);
            addActions(true);
            return;
        }
        if (ModIds.isUnViableTweaksSetting(modId)) {
            UnViableTweaksSettingsDialog.populate(activity, container, modId);
            addActions(true);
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

        if (ModIds.MOD_MENU.equals(modId)) {
            addModMenuSettings();
            addDisplaySettings();
        } else {
            if (ModIds.AUTO_SPRINT.equals(modId)) addAutoSprintSetting();
            if (ModIds.ZOOM.equals(modId)) {
                addAmountSlider("Zoom amount", manager.getZoomLevel(), true);
                addZoomOptions();
            } else if (ModIds.MOTION_BLUR.equals(modId)) {
                addAmountSlider("Motion Blur amount", manager.getMotionBlurAmount(), false);
            }
            if (hasDisplaySettings(modId)) addDisplaySettings();
        }

        // Even a switch-only module has a real, persisted setting here. This
        // avoids adding settings buttons which do nothing for native modules.
        addModuleEnabledSwitch();
        addActions(false);
    }

    private String modName() {
        for (InbuiltMod mod : manager.getAllMods(activity)) {
            if (mod.getId().equals(modId)) return mod.getName();
        }
        return modId;
    }

    private String descriptionFor(String id) {
        if (ModIds.AUTO_SPRINT.equals(id)) {
            return "Choose which key modifier activates AutoSprint and style its overlay button.";
        }
        if (ModIds.ZOOM.equals(id)) {
            return "Adjust zoom, its keybind/hold behavior, and the overlay button.";
        }
        if (ModIds.MOTION_BLUR.equals(id)) return "Adjust the strength of the motion blur effect.";
        if (ModIds.MOD_MENU.equals(id)) {
            return "Configure the menu background, cards, animation speed, and overlay button.";
        }
        for (InbuiltMod mod : manager.getAllMods(activity)) {
            if (mod.getId().equals(id)) return mod.getDescription();
        }
        return "Enable this module and configure its available options.";
    }

    private boolean hasDisplaySettings(String id) {
        switch (id) {
            case ModIds.MOD_MENU:
            case ModIds.QUICK_DROP:
            case ModIds.CAMERA_PERSPECTIVE:
            case ModIds.TOGGLE_HUD:
            case ModIds.HOTBAR_ONE:
            case ModIds.HOTBAR_TWO:
            case ModIds.HOTBAR_THREE:
            case ModIds.HOTBAR_FOUR:
            case ModIds.HOTBAR_FIVE:
            case ModIds.HOTBAR_SIX:
            case ModIds.HOTBAR_SEVEN:
            case ModIds.HOTBAR_EIGHT:
            case ModIds.HOTBAR_NINE:
            case ModIds.AUTO_SPRINT:
            case ModIds.ZOOM:
            case ModIds.FPS_DISPLAY:
            case ModIds.CPS_DISPLAY:
            case ModIds.KEYSTROKES:
                return true;
            default:
                return false;
        }
    }

    private void addModuleEnabledSwitch() {
        LinearLayout row = new LinearLayout(activity);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(dp(12), dp(8), dp(12), dp(8));
        row.setBackground(shape(CARD_COLOR, dp(12)));
        TextView label = text("Enabled", 14);
        row.addView(label, new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        Switch toggle = new Switch(activity);
        toggle.setChecked(manager.isModAdded(modId));
        toggle.setOnCheckedChangeListener((button, checked) -> {
            if (restoringSwitch) return;
            if (!manager.setModEnabled(modId, checked)) {
                restoringSwitch = true;
                toggle.setChecked(!checked);
                restoringSwitch = false;
                Toast.makeText(activity, modName() + " could not be applied",
                        Toast.LENGTH_LONG).show();
                return;
            }
            refreshOverlays();
        });
        row.addView(toggle);
        container.addView(row, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
    }

    private void addDisplaySettings() {
        addSectionTitle("Overlay button");
        addSlider("Button size", manager.getOverlayButtonSize(modId), 32, 96, " dp",
                value -> manager.setOverlayButtonSize(modId, value), this::refreshOverlays);
        addSlider("Button opacity", manager.getOverlayButtonOpacity(modId), 20, 100, "%",
                value -> manager.setOverlayButtonOpacity(modId, value), this::refreshOverlays);
    }

    private void addModMenuSettings() {
        addSectionTitle("Menu appearance");
        addSlider("Background opacity", manager.getModMenuPanelOpacity(), 20, 100, "%",
                manager::setModMenuPanelOpacity, null);
        addSlider("Mod cards opacity", manager.getModMenuCardOpacity(), 20, 100, "%",
                manager::setModMenuCardOpacity, null);
        addSlider("Tab cards opacity", manager.getModMenuTabOpacity(), 20, 100, "%",
                manager::setModMenuTabOpacity, null);
        addSectionTitle("Animation");
        addSlider("Slide in speed", manager.getModMenuSlideInDuration(), 80, 500, " ms",
                manager::setModMenuSlideInDuration, null);
        addSlider("Slide out speed", manager.getModMenuSlideOutDuration(), 80, 500, " ms",
                manager::setModMenuSlideOutDuration, null);
    }

    private void addSectionTitle(String value) {
        TextView title = text(value, 13);
        title.setTextColor(TEXT_SECONDARY);
        title.setPadding(dp(4), dp(12), dp(4), dp(4));
        container.addView(title, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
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

    private void addZoomOptions() {
        TextView label = text("Zoom keybind", 13);
        label.setTextColor(TEXT_SECONDARY);
        label.setPadding(dp(12), dp(8), dp(12), dp(4));
        container.addView(label);

        String[] options = {"C", "Ctrl", "Shift"};
        int[] keys = {KeyEvent.KEYCODE_C, KeyEvent.KEYCODE_CTRL_LEFT, KeyEvent.KEYCODE_SHIFT_LEFT};
        ArrayAdapter<String> adapter = new ArrayAdapter<>(activity,
                android.R.layout.simple_spinner_item, options);
        adapter.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        Spinner spinner = new Spinner(activity);
        spinner.setAdapter(adapter);
        int selected = 0;
        for (int i = 0; i < keys.length; ++i) {
            if (keys[i] == manager.getZoomKeybind()) selected = i;
        }
        spinner.setSelection(selected);
        spinner.setBackground(shape(CARD_COLOR, dp(10)));
        spinner.setPadding(dp(12), dp(8), dp(12), dp(8));
        spinner.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> parent, android.view.View view,
                                       int position, long id) {
                manager.setZoomKeybind(keys[position]);
            }
            @Override public void onNothingSelected(AdapterView<?> parent) {}
        });
        container.addView(spinner, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        CheckBox holdMode = new CheckBox(activity);
        holdMode.setText("Hold to zoom");
        holdMode.setTextColor(TEXT_PRIMARY);
        holdMode.setChecked(manager.getZoomHoldMode());
        holdMode.setOnCheckedChangeListener((button, checked) -> manager.setZoomHoldMode(checked));
        container.addView(holdMode);
    }

    private interface IntChange {
        void changed(int value);
    }

    private void addAmountSlider(String label, int initialValue, boolean zoom) {
        if (zoom) {
            addSlider(label, initialValue, 0, 100, "%", value -> saveAmount(value, true),
                    this::updateZoomOverlay);
        } else {
            addSlider(label, initialValue, 0, 100, "%", value -> saveAmount(value, false), null);
        }
    }

    private void addSlider(String label, int initialValue, int minValue, int maxValue,
                           String suffix, IntChange listener, Runnable onStopped) {
        LinearLayout row = new LinearLayout(activity);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(dp(12), dp(8), dp(12), dp(8));
        row.setBackground(shape(CARD_COLOR, dp(12)));

        TextView labelView = text(label, 13);
        labelView.setTextColor(TEXT_SECONDARY);
        row.addView(labelView, new LinearLayout.LayoutParams(
                dp(120), ViewGroup.LayoutParams.WRAP_CONTENT));

        int initial = Math.max(minValue, Math.min(maxValue, initialValue));
        SeekBar seekBar = new SeekBar(activity);
        seekBar.setMin(minValue);
        seekBar.setMax(maxValue);
        seekBar.setProgress(initial);
        seekBar.setMinHeight(dp(48));
        seekBar.setThumbTintList(ColorStateList.valueOf(TEXT_PRIMARY));
        seekBar.setProgressTintList(ColorStateList.valueOf(TEXT_SECONDARY));
        seekBar.setContentDescription(label);
        row.addView(seekBar, new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));

        TextView valueView = text(initial + suffix, 13);
        valueView.setGravity(Gravity.CENTER);
        row.addView(valueView, new LinearLayout.LayoutParams(
                dp(64), ViewGroup.LayoutParams.WRAP_CONTENT));

        seekBar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar bar, int progress, boolean fromUser) {
                valueView.setText(progress + suffix);
                if (fromUser) listener.changed(progress);
            }

            @Override public void onStartTrackingTouch(SeekBar bar) {}

            @Override
            public void onStopTrackingTouch(SeekBar bar) {
                listener.changed(bar.getProgress());
                if (onStopped != null) onStopped.run();
            }
        });
        container.addView(row, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
    }

    private void saveAmount(int value, boolean zoom) {
        if (zoom) manager.setZoomLevel(value);
        else manager.setMotionBlurAmount(value);
    }

    private void updateZoomOverlay() {
        InbuiltOverlayManager overlays = InbuiltOverlayManager.getInstance();
        if (overlays != null && overlays.getZoomOverlay() != null) {
            overlays.getZoomOverlay().updateZoomLevel();
        }
    }

    private void refreshOverlays() {
        InbuiltOverlayManager overlays = InbuiltOverlayManager.getInstance();
        if (overlays != null) overlays.refreshPositions();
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
