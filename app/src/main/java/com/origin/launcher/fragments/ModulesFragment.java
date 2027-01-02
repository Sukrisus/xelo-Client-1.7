package com.origin.launcher.fragments;

import android.Manifest;
import android.app.Activity;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.MediaStore;
import android.provider.Settings;
import android.view.Gravity;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.view.animation.Animation;
import android.view.animation.AnimationUtils;
import android.widget.ImageButton;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import androidx.activity.result.ActivityResultLauncher;
import androidx.activity.result.contract.ActivityResultContracts;
import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import androidx.appcompat.app.AlertDialog;
import androidx.core.content.ContextCompat;

import com.google.android.material.button.MaterialButton;
import com.google.android.material.card.MaterialCardView;
import com.google.android.material.materialswitch.MaterialSwitch;
import com.origin.launcher.R;
import com.origin.launcher.activity.InbuiltModsActivity;
import com.origin.launcher.activity.InbuiltModSettingsActivity;
import com.origin.launcher.Launcher.inbuilt.manager.InbuiltModManager;
import com.origin.launcher.Launcher.inbuilt.manager.ModConfigStore;
import com.origin.launcher.Launcher.inbuilt.model.ModIds;
import com.origin.launcher.Launcher.inbuilt.overlay.InbuiltOverlayManager;
import com.origin.launcher.manager.ThemeManager;
import com.origin.launcher.utils.ThemeUtils;

import org.json.JSONException;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Iterator;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

public class ModulesFragment extends BaseThemedFragment {

    private ScrollView modulesScrollView;
    private LinearLayout modulesContainer;
    private List<ModuleItem> moduleItems;
    private ActivityResultLauncher<Intent> imagePickerLauncher;
    private ActivityResultLauncher<Intent> exportConfigLauncher;
    private ActivityResultLauncher<Intent> importConfigLauncher;
    private AlertDialog storageWarningDialog;
    private AlertDialog configDialog;
    private ImageButton configMenuButton;
    private boolean restoringModuleSwitch;
    
    private MaterialButton uploadCrosshairButton;
    private MaterialButton viewCrosshairButton;
    private LinearLayout crosshairButtonRow;
    private View crosshairSpacer;

    private static final int SWITCH_DISABLED_COLOR = 0xFF757575;

    // Module data class
    private static class ModuleItem {
        private String name;
        private String description;
        private String configKey;
        private boolean enabled;

        public ModuleItem(String name, String description, String configKey) {
            this.name = name;
            this.description = description;
            this.configKey = configKey;
            this.enabled = false; // Default to disabled
        }

        // Getters and setters
        public String getName() { return name; }
        public String getDescription() { return description; }
        public String getConfigKey() { return configKey; }
        public boolean isEnabled() { return enabled; }
        public void setEnabled(boolean enabled) { this.enabled = enabled; }
    }

    private boolean hasStoragePermission() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            return Environment.isExternalStorageManager();
        } else {
            return ContextCompat.checkSelfPermission(requireContext(),
                    Manifest.permission.WRITE_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED;
        }
    }

    private void openStoragePermissionSettings() {
        try {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                Intent intent = new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION);
                intent.setData(Uri.parse("package:" + requireContext().getPackageName()));
                startActivity(intent);
            } else {
                Intent intent = new Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS);
                intent.setData(Uri.parse("package:" + requireContext().getPackageName()));
                startActivity(intent);
            }
        } catch (Exception e) {
            Intent intent = new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION);
            startActivity(intent);
        }
    }

    private void showStorageWarningDialog() {
        if (storageWarningDialog != null && storageWarningDialog.isShowing()) return;
        if (getContext() == null) return;

        LinearLayout dialogLayout = new LinearLayout(requireContext());
        dialogLayout.setOrientation(LinearLayout.VERTICAL);
        int padding = (int) (24 * getResources().getDisplayMetrics().density);
        dialogLayout.setPadding(padding, padding, padding, padding);

        TextView titleText = new TextView(requireContext());
        titleText.setText("Storage Permission Required");
        titleText.setTextSize(18);
        titleText.setTypeface(null, Typeface.BOLD);
        titleText.setTextColor(ThemeManager.getInstance().getColor("onSurface"));
        dialogLayout.addView(titleText);

        TextView messageText = new TextView(requireContext());
        messageText.setText("Xelo Modules need storage access to save and load your mod settings. Without this permission, your changes will not be saved.\n\nPlease grant storage permission to continue.");
        messageText.setTextSize(14);
        messageText.setTextColor(ThemeManager.getInstance().getColor("onSurfaceVariant"));
        LinearLayout.LayoutParams msgParams = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
        );
        msgParams.topMargin = (int) (12 * getResources().getDisplayMetrics().density);
        messageText.setLayoutParams(msgParams);
        dialogLayout.addView(messageText);

        LinearLayout buttonRow = new LinearLayout(requireContext());
        buttonRow.setOrientation(LinearLayout.HORIZONTAL);
        buttonRow.setGravity(Gravity.END);
        LinearLayout.LayoutParams rowParams = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
        );
        rowParams.topMargin = (int) (24 * getResources().getDisplayMetrics().density);
        buttonRow.setLayoutParams(rowParams);

        MaterialButton cancelButton = new MaterialButton(requireContext());
        cancelButton.setText("Cancel");
        cancelButton.setAllCaps(false);
        GradientDrawable cancelBg = new GradientDrawable();
        cancelBg.setShape(GradientDrawable.RECTANGLE);
        cancelBg.setColor(Color.parseColor("#F44336"));
        cancelBg.setCornerRadius(8 * getResources().getDisplayMetrics().density);
        cancelButton.setBackground(cancelBg);
        cancelButton.setBackgroundTintList(null);
        cancelButton.setTextColor(Color.WHITE);
        cancelButton.setStateListAnimator(null);
        LinearLayout.LayoutParams cancelParams = new LinearLayout.LayoutParams(
                0,
                LinearLayout.LayoutParams.WRAP_CONTENT,
                1f
        );
        cancelParams.setMarginEnd((int) (8 * getResources().getDisplayMetrics().density));
        cancelButton.setLayoutParams(cancelParams);

        MaterialButton okButton = new MaterialButton(requireContext());
        okButton.setText("OK");
        okButton.setAllCaps(false);
        okButton.setStateListAnimator(null);
        ThemeUtils.applyThemeToButton(okButton, requireContext());
        LinearLayout.LayoutParams okParams = new LinearLayout.LayoutParams(
                0,
                LinearLayout.LayoutParams.WRAP_CONTENT,
                1f
        );
        okButton.setLayoutParams(okParams);

        buttonRow.addView(cancelButton);
        buttonRow.addView(okButton);
        dialogLayout.addView(buttonRow);

        GradientDrawable dialogBg = new GradientDrawable();
        dialogBg.setShape(GradientDrawable.RECTANGLE);
        dialogBg.setColor(ThemeManager.getInstance().getColor("surface"));
        dialogBg.setCornerRadius(16 * getResources().getDisplayMetrics().density);
        dialogBg.setStroke(
                (int) (1 * getResources().getDisplayMetrics().density),
                ThemeManager.getInstance().getColor("outline")
        );

        AlertDialog.Builder builder = new AlertDialog.Builder(requireContext());
        builder.setView(dialogLayout);
        builder.setCancelable(false);

        storageWarningDialog = builder.create();
        if (storageWarningDialog.getWindow() != null) {
            storageWarningDialog.getWindow().setBackgroundDrawable(dialogBg);
        }

        cancelButton.setOnClickListener(v -> {
            Animation popDown = AnimationUtils.loadAnimation(requireContext(), R.anim.pop_down);
            dialogLayout.startAnimation(popDown);
            popDown.setAnimationListener(new Animation.AnimationListener() {
                @Override public void onAnimationStart(Animation animation) {}
                @Override public void onAnimationRepeat(Animation animation) {}
                @Override
                public void onAnimationEnd(Animation animation) {
                    if (storageWarningDialog != null) {
                        storageWarningDialog.dismiss();
                        storageWarningDialog = null;
                    }
                }
            });
        });

        okButton.setOnClickListener(v -> {
            if (storageWarningDialog != null) {
                storageWarningDialog.dismiss();
                storageWarningDialog = null;
            }
            openStoragePermissionSettings();
        });

        storageWarningDialog.show();

        if (storageWarningDialog.getWindow() != null) {
            Animation popUp = AnimationUtils.loadAnimation(requireContext(), R.anim.pop_up);
            dialogLayout.startAnimation(popUp);
        }
    }

    private void showToggleWarningDialog(ModuleItem module, boolean isChecked, MaterialSwitch moduleSwitch) {
        if (getContext() == null) return;

        LinearLayout dialogLayout = new LinearLayout(requireContext());
        dialogLayout.setOrientation(LinearLayout.VERTICAL);
        int padding = (int) (24 * getResources().getDisplayMetrics().density);
        dialogLayout.setPadding(padding, padding, padding, padding);

        TextView titleText = new TextView(requireContext());
        titleText.setText("Storage Permission Required");
        titleText.setTextSize(18);
        titleText.setTypeface(null, Typeface.BOLD);
        titleText.setTextColor(ThemeManager.getInstance().getColor("onSurface"));
        dialogLayout.addView(titleText);

        TextView messageText = new TextView(requireContext());
        messageText.setText("Saving module settings requires storage access. Please grant storage permission so your changes can be saved.");
        messageText.setTextSize(14);
        messageText.setTextColor(ThemeManager.getInstance().getColor("onSurfaceVariant"));
        LinearLayout.LayoutParams msgParams = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
        );
        msgParams.topMargin = (int) (12 * getResources().getDisplayMetrics().density);
        messageText.setLayoutParams(msgParams);
        dialogLayout.addView(messageText);

        LinearLayout buttonRow = new LinearLayout(requireContext());
        buttonRow.setOrientation(LinearLayout.HORIZONTAL);
        buttonRow.setGravity(Gravity.END);
        LinearLayout.LayoutParams rowParams = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
        );
        rowParams.topMargin = (int) (24 * getResources().getDisplayMetrics().density);
        buttonRow.setLayoutParams(rowParams);

        MaterialButton cancelButton = new MaterialButton(requireContext());
        cancelButton.setText("Cancel");
        cancelButton.setAllCaps(false);
        GradientDrawable cancelBg = new GradientDrawable();
        cancelBg.setShape(GradientDrawable.RECTANGLE);
        cancelBg.setColor(Color.parseColor("#F44336"));
        cancelBg.setCornerRadius(8 * getResources().getDisplayMetrics().density);
        cancelButton.setBackground(cancelBg);
        cancelButton.setBackgroundTintList(null);
        cancelButton.setTextColor(Color.WHITE);
        cancelButton.setStateListAnimator(null);
        LinearLayout.LayoutParams cancelParams = new LinearLayout.LayoutParams(
                0,
                LinearLayout.LayoutParams.WRAP_CONTENT,
                1f
        );
        cancelParams.setMarginEnd((int) (8 * getResources().getDisplayMetrics().density));
        cancelButton.setLayoutParams(cancelParams);

        MaterialButton okButton = new MaterialButton(requireContext());
        okButton.setText("OK");
        okButton.setAllCaps(false);
        okButton.setStateListAnimator(null);
        ThemeUtils.applyThemeToButton(okButton, requireContext());
        LinearLayout.LayoutParams okParams = new LinearLayout.LayoutParams(
                0,
                LinearLayout.LayoutParams.WRAP_CONTENT,
                1f
        );
        okButton.setLayoutParams(okParams);

        buttonRow.addView(cancelButton);
        buttonRow.addView(okButton);
        dialogLayout.addView(buttonRow);

        GradientDrawable dialogBg = new GradientDrawable();
        dialogBg.setShape(GradientDrawable.RECTANGLE);
        dialogBg.setColor(ThemeManager.getInstance().getColor("surface"));
        dialogBg.setCornerRadius(16 * getResources().getDisplayMetrics().density);
        dialogBg.setStroke(
                (int) (1 * getResources().getDisplayMetrics().density),
                ThemeManager.getInstance().getColor("outline")
        );

        AlertDialog.Builder builder = new AlertDialog.Builder(requireContext());
        builder.setView(dialogLayout);
        builder.setCancelable(false);

        AlertDialog toggleDialog = builder.create();
        if (toggleDialog.getWindow() != null) {
            toggleDialog.getWindow().setBackgroundDrawable(dialogBg);
        }

        cancelButton.setOnClickListener(v -> {
            Animation popDown = AnimationUtils.loadAnimation(requireContext(), R.anim.pop_down);
            dialogLayout.startAnimation(popDown);
            popDown.setAnimationListener(new Animation.AnimationListener() {
                @Override public void onAnimationStart(Animation animation) {}
                @Override public void onAnimationRepeat(Animation animation) {}
                @Override
                public void onAnimationEnd(Animation animation) {
                    toggleDialog.dismiss();
                    try {
                        requireActivity().getSupportFragmentManager().popBackStack();
                    } catch (Exception e) {
                        if (getActivity() != null) {
                            getActivity().onBackPressed();
                        }
                    }
                }
            });
        });

        okButton.setOnClickListener(v -> {
            toggleDialog.dismiss();
            openStoragePermissionSettings();
        });

        toggleDialog.show();

        if (toggleDialog.getWindow() != null) {
            Animation popUp = AnimationUtils.loadAnimation(requireContext(), R.anim.pop_up);
            dialogLayout.startAnimation(popUp);
        }
    }

    private void rebindSwitch(ModuleItem module, MaterialSwitch moduleSwitch) {
        int primaryColor = ThemeManager.getInstance().getColor("primary");
        moduleSwitch.setThumbTintList(android.content.res.ColorStateList.valueOf(
                module.isEnabled() ? primaryColor : SWITCH_DISABLED_COLOR
        ));
        moduleSwitch.setTrackTintList(android.content.res.ColorStateList.valueOf(
                module.isEnabled() ? adjustAlpha(primaryColor, 0.5f) : adjustAlpha(SWITCH_DISABLED_COLOR, 0.5f)
        ));
        moduleSwitch.setOnCheckedChangeListener((buttonView, isChecked) -> {
            if (restoringModuleSwitch) {
                module.setEnabled(isChecked);
                return;
            }
            if (!hasStoragePermission()) {
                showToggleWarningDialog(module, isChecked, moduleSwitch);
                return;
            }
            module.setEnabled(isChecked);
            moduleSwitch.setThumbTintList(android.content.res.ColorStateList.valueOf(
                    isChecked ? primaryColor : SWITCH_DISABLED_COLOR
            ));
            moduleSwitch.setTrackTintList(android.content.res.ColorStateList.valueOf(
                    isChecked ? adjustAlpha(primaryColor, 0.5f) : adjustAlpha(SWITCH_DISABLED_COLOR, 0.5f)
            ));
            onModuleToggle(module, isChecked, moduleSwitch, primaryColor);
        });
    }

    @Override
    public void onDestroyView() {
        if (storageWarningDialog != null) {
            storageWarningDialog.dismiss();
            storageWarningDialog = null;
        }
        if (configDialog != null) {
            configDialog.dismiss();
            configDialog = null;
        }
        configMenuButton = null;
        super.onDestroyView();
    }

    @Override
    public void onCreate(@Nullable Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        // Initialize image picker launcher
        imagePickerLauncher = registerForActivityResult(
            new ActivityResultContracts.StartActivityForResult(),
            result -> {
                if (result.getResultCode() == getActivity().RESULT_OK && result.getData() != null) {
                    Uri imageUri = result.getData().getData();
                    if (imageUri != null) {
                        saveCrosshairImage(imageUri);
                    }
                }
            }
        );

        exportConfigLauncher = registerForActivityResult(
                new ActivityResultContracts.StartActivityForResult(),
                result -> {
                    if (result.getResultCode() == Activity.RESULT_OK
                            && result.getData() != null && result.getData().getData() != null) {
                        exportConfigTo(result.getData().getData());
                    }
                });
        importConfigLauncher = registerForActivityResult(
                new ActivityResultContracts.StartActivityForResult(),
                result -> {
                    if (result.getResultCode() == Activity.RESULT_OK
                            && result.getData() != null && result.getData().getData() != null) {
                        importConfigFrom(result.getData().getData());
                    }
                });
    }

    @Override
    public View onCreateView(LayoutInflater inflater, ViewGroup container, Bundle savedInstanceState) {
        View view = inflater.inflate(R.layout.fragment_modules, container, false);

        // Initialize back button and config actions
        initializeBackButton(view);
        initializeConfigMenuButton(view);

        // Initialize modules
        initializeModules(view);

        return view;
    }

    @Override
    public void onViewCreated(@NonNull View view, @Nullable Bundle savedInstanceState) {
        super.onViewCreated(view, savedInstanceState);
        if (!hasStoragePermission()) {
            showStorageWarningDialog();
        }
    }

    private void initializeBackButton(View view) {
        ImageView backButton = view.findViewById(R.id.back_button);
        if (backButton != null) {
            backButton.setOnClickListener(v -> {
                try {
                    requireActivity().getSupportFragmentManager().popBackStack();
                } catch (Exception e) {
                    // Handle error gracefully
                    if (getActivity() != null) {
                        getActivity().onBackPressed();
                    }
                }
            });
        }
    }

    private void initializeConfigMenuButton(View view) {
        configMenuButton = view.findViewById(R.id.config_menu_button);
        if (configMenuButton != null) {
            configMenuButton.setColorFilter(ThemeManager.getInstance().getColor("onBackground"));
            configMenuButton.setOnClickListener(v -> showConfigDialog());
        }
    }

    private void initializeModules(View view) {
        // Get ScrollView and container
        modulesScrollView = view.findViewById(R.id.modulesScrollView);
        modulesContainer = view.findViewById(R.id.modulesContainer);

        // Apply theme background to ScrollView and container
        refreshScrollViewBackground();

        if (modulesContainer != null) {
            // Initialize module items
            moduleItems = new ArrayList<>();

            moduleItems.add(new ModuleItem(
                    "Touch Modules",
                    "Manage Xelo touch mods (AutoSprint, Quick Drop, etc.)",
                    "inbuilt_mods_entry"
            ));

            moduleItems.add(new ModuleItem("No hurt cam", "allows you to toggle the in-game hurt cam", "Nohurtcam"));
            moduleItems.add(new ModuleItem("No Fog", "removes fog to improve visibility", ModIds.NO_FOG));
            moduleItems.add(new ModuleItem("Fullbright", "makes dark areas fully visible", ModIds.FULLBRIGHT));
            moduleItems.add(new ModuleItem(
                    getString(R.string.inbuilt_mod_disable_vsync),
                    getString(R.string.inbuilt_mod_disable_vsync_desc),
                    ModIds.DISABLE_VSYNC
            ));
            moduleItems.add(new ModuleItem(
                    getString(R.string.inbuilt_mod_force_global_rp),
                    getString(R.string.inbuilt_mod_force_global_rp_desc),
                    ModIds.FORCE_GLOBAL_RP
            ));
            moduleItems.add(new ModuleItem(
                    getString(R.string.inbuilt_mod_ingame_pack_switcher),
                    getString(R.string.inbuilt_mod_ingame_pack_switcher_desc),
                    ModIds.INGAME_PACK_SWITCHER
            ));
            moduleItems.add(new ModuleItem(
                    getString(R.string.inbuilt_mod_force_close_ore_ui),
                    getString(R.string.inbuilt_mod_force_close_ore_ui_desc),
                    ModIds.FORCE_CLOSE_ORE_UI
            ));
            moduleItems.add(new ModuleItem(
                    getString(R.string.inbuilt_mod_armor_hud),
                    getString(R.string.inbuilt_mod_armor_hud_desc),
                    ModIds.ARMOR_HUD
            ));
            moduleItems.add(new ModuleItem(
                    getString(R.string.inbuilt_mod_nametag),
                    getString(R.string.inbuilt_mod_nametag_desc),
                    ModIds.THIRD_PERSON_NAMETAG
            ));
            moduleItems.add(new ModuleItem(
                    getString(R.string.inbuilt_mod_no_particles),
                    getString(R.string.inbuilt_mod_no_particles_desc), ModIds.NO_PARTICLES));
            moduleItems.add(new ModuleItem("Java Fancy Clouds", "Changes the clouds to Java Fancy Clouds", "java_clouds"));
            //moduleItems.add(new ModuleItem("Java Cubemap", "improves the in-game cubemap bringing it abit lower", "java_cubemap"));
            moduleItems.add(new ModuleItem("Classic Vanilla skins", "Disables the newly added skins by mojang", "classic_skins"));
            moduleItems.add(new ModuleItem(
                    getString(R.string.inbuilt_mod_no_flipbook),
                    getString(R.string.inbuilt_mod_no_flipbook_desc), ModIds.NO_FLIPBOOK));
            moduleItems.add(new ModuleItem(
                    getString(R.string.inbuilt_mod_no_shadows),
                    getString(R.string.inbuilt_mod_no_shadows_desc), ModIds.NO_SHADOWS));
            moduleItems.add(new ModuleItem(
                    getString(R.string.inbuilt_mod_block_outline),
                    getString(R.string.inbuilt_mod_block_outline_desc), ModIds.BLOCK_OUTLINE));
            moduleItems.add(new ModuleItem(
                    getString(R.string.inbuilt_mod_no_weather),
                    getString(R.string.inbuilt_mod_no_weather_desc), ModIds.NO_WEATHER));
            moduleItems.add(new ModuleItem(
                    getString(R.string.inbuilt_mod_no_stars),
                    getString(R.string.inbuilt_mod_no_stars_desc), ModIds.NO_STARS));
            moduleItems.add(new ModuleItem(
                    getString(R.string.inbuilt_mod_no_sun_moon),
                    getString(R.string.inbuilt_mod_no_sun_moon_desc), ModIds.NO_SUN_MOON));
            moduleItems.add(new ModuleItem(
                    getString(R.string.inbuilt_mod_nametag_color),
                    getString(R.string.inbuilt_mod_nametag_color_desc), ModIds.NAMETAG_COLOR));
            moduleItems.add(new ModuleItem(
                    getString(R.string.inbuilt_mod_hit_color),
                    getString(R.string.inbuilt_mod_hit_color_desc), ModIds.HIT_COLOR));
            moduleItems.add(new ModuleItem(
                    getString(R.string.inbuilt_mod_fog_color),
                    getString(R.string.inbuilt_mod_fog_color_desc), ModIds.FOG_COLOR));
            moduleItems.add(new ModuleItem(
                    getString(R.string.inbuilt_mod_shadow_color_override),
                    getString(R.string.inbuilt_mod_shadow_color_override_desc),
                    ModIds.SHADOW_COLOR_OVERRIDE));
            moduleItems.add(new ModuleItem("Xelo Title", "Changes the Start screen title image", "xelo_title"));
            moduleItems.add(new ModuleItem("2x tpp view", "doubles your third person view radius, letting you see more than you're supposed to", "double_tppview"));
            moduleItems.add(new ModuleItem("No pumpkin overlay", "disables the dark blurry overlay when wearing pumpkin", "no_pumpkin_overlay"));
            moduleItems.add(new ModuleItem("No spyglass overlay", "disables the spyglass overlay when using spyglass", "no_spyglass_overlay"));
            moduleItems.add(new ModuleItem("No Eating animation", "disables the eating animation of food items", "no_eating_animation"));
            moduleItems.add(new ModuleItem("No Bow animation", "disables the bow animation", "no_bow_animation"));
            moduleItems.add(new ModuleItem("Portal optimizer", "optimizes the portal by tweaking", "portal_optimizer"));
            //moduleItems.add(new ModuleItem("Particle single mapping", "optimizes the particles material by enabling culling and disabling particle fog", "psm"));
            moduleItems.add(new ModuleItem("Custom CrossHair", "lets you use your own CrossHair", "custom_cross_hair"));

            // Load current config state and populate modules
            loadModuleStates();
            populateModules();
        }
    }

    private void populateModules() {
        if (modulesContainer == null || moduleItems == null) return;

        // Clear existing modules
        modulesContainer.removeAllViews();

        // Add each module as a card view with spacing
        for (int i = 0; i < moduleItems.size(); i++) {
            ModuleItem module = moduleItems.get(i);
            View moduleView = createModuleView(module);
            modulesContainer.addView(moduleView);

            // Add upload button after Custom CrossHair module
            if (module.getConfigKey().equals("custom_cross_hair")) {
                // Add spacing before button row
                crosshairSpacer = new View(getContext());
                LinearLayout.LayoutParams spacerParams = new LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.MATCH_PARENT,
                    (int) (12 * getResources().getDisplayMetrics().density)
                );
                crosshairSpacer.setLayoutParams(spacerParams);
                modulesContainer.addView(crosshairSpacer);

                // Create horizontal button row
                crosshairButtonRow = new LinearLayout(requireContext());
                crosshairButtonRow.setOrientation(LinearLayout.HORIZONTAL);
                LinearLayout.LayoutParams rowParams = new LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.MATCH_PARENT,
                    LinearLayout.LayoutParams.WRAP_CONTENT
                );
                crosshairButtonRow.setLayoutParams(rowParams);

                // Upload button (weight 1)
                uploadCrosshairButton = createUploadButton();
                LinearLayout.LayoutParams uploadParams = new LinearLayout.LayoutParams(
                    0,
                    LinearLayout.LayoutParams.WRAP_CONTENT,
                    1f
                );
                uploadParams.setMarginEnd((int) (8 * getResources().getDisplayMetrics().density));
                uploadCrosshairButton.setLayoutParams(uploadParams);

                // View crosshair button (weight 1)
                viewCrosshairButton = createViewCrosshairButton();
                LinearLayout.LayoutParams viewParams = new LinearLayout.LayoutParams(
                    0,
                    LinearLayout.LayoutParams.WRAP_CONTENT,
                    1f
                );
                viewCrosshairButton.setLayoutParams(viewParams);

                crosshairButtonRow.addView(uploadCrosshairButton);
                crosshairButtonRow.addView(viewCrosshairButton);
                modulesContainer.addView(crosshairButtonRow);

                int visibility = module.isEnabled() ? View.VISIBLE : View.GONE;
                crosshairSpacer.setVisibility(visibility);
                crosshairButtonRow.setVisibility(visibility);
            }


            // Add spacing between cards
            if (i < moduleItems.size() - 1) {
                View spacer = new View(getContext());
                LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.MATCH_PARENT,
                    (int) (12 * getResources().getDisplayMetrics().density)
                );
                spacer.setLayoutParams(params);
                modulesContainer.addView(spacer);
            }
        }
    }

    private void showConfigDialog() {
        if (getContext() == null || (configDialog != null && configDialog.isShowing())) return;

        LinearLayout dialogLayout = new LinearLayout(requireContext());
        dialogLayout.setOrientation(LinearLayout.VERTICAL);
        int padding = (int) (24 * getResources().getDisplayMetrics().density);
        dialogLayout.setPadding(padding, padding, padding, padding);

        TextView titleText = new TextView(requireContext());
        titleText.setText("Module config");
        titleText.setTextSize(18);
        titleText.setTypeface(null, Typeface.BOLD);
        titleText.setTextColor(ThemeManager.getInstance().getColor("onSurface"));
        dialogLayout.addView(titleText);

        TextView messageText = new TextView(requireContext());
        messageText.setText("Export or import your Xelo module configuration.");
        messageText.setTextSize(14);
        messageText.setTextColor(ThemeManager.getInstance().getColor("onSurfaceVariant"));
        LinearLayout.LayoutParams messageParams = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT);
        messageParams.topMargin = (int) (12 * getResources().getDisplayMetrics().density);
        messageText.setLayoutParams(messageParams);
        dialogLayout.addView(messageText);

        MaterialButton exportButton = createConfigDialogButton("Export config");
        MaterialButton importButton = createConfigDialogButton("Import config");
        dialogLayout.addView(exportButton);
        dialogLayout.addView(importButton);

        GradientDrawable dialogBg = new GradientDrawable();
        dialogBg.setShape(GradientDrawable.RECTANGLE);
        dialogBg.setColor(ThemeManager.getInstance().getColor("surface"));
        dialogBg.setCornerRadius(16 * getResources().getDisplayMetrics().density);
        dialogBg.setStroke(
                (int) (1 * getResources().getDisplayMetrics().density),
                ThemeManager.getInstance().getColor("outline"));

        AlertDialog.Builder builder = new AlertDialog.Builder(requireContext());
        builder.setView(dialogLayout);
        builder.setCancelable(true);
        configDialog = builder.create();
        if (configDialog.getWindow() != null) {
            configDialog.getWindow().setBackgroundDrawable(dialogBg);
        }
        configDialog.setOnDismissListener(dialog -> {
            if (configDialog == dialog) configDialog = null;
        });

        exportButton.setOnClickListener(v ->
                dismissConfigDialog(dialogLayout, this::openConfigExport));
        importButton.setOnClickListener(v ->
                dismissConfigDialog(dialogLayout, this::openConfigImport));

        configDialog.show();
        Animation popUp = AnimationUtils.loadAnimation(requireContext(), R.anim.pop_up);
        dialogLayout.startAnimation(popUp);
    }

    private MaterialButton createConfigDialogButton(String text) {
        MaterialButton button = new MaterialButton(requireContext());
        button.setText(text);
        button.setAllCaps(false);
        button.setStateListAnimator(null);
        ThemeUtils.applyThemeToButton(button, requireContext());
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT);
        params.topMargin = (int) (12 * getResources().getDisplayMetrics().density);
        button.setLayoutParams(params);
        return button;
    }

    private void dismissConfigDialog(LinearLayout dialogLayout, Runnable action) {
        if (getContext() == null) return;
        Animation popDown = AnimationUtils.loadAnimation(requireContext(), R.anim.pop_down);
        popDown.setAnimationListener(new Animation.AnimationListener() {
            @Override public void onAnimationStart(Animation animation) {}
            @Override public void onAnimationRepeat(Animation animation) {}
            @Override
            public void onAnimationEnd(Animation animation) {
                if (configDialog != null) {
                    configDialog.dismiss();
                    configDialog = null;
                }
                if (action != null) action.run();
            }
        });
        dialogLayout.startAnimation(popDown);
    }

    private void openConfigExport() {
        if (exportConfigLauncher == null || getContext() == null) return;
        try {
            Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
            intent.addCategory(Intent.CATEGORY_OPENABLE);
            intent.setType("application/json");
            intent.putExtra(Intent.EXTRA_TITLE, "xelo-config.json");
            exportConfigLauncher.launch(intent);
        } catch (RuntimeException error) {
            showConfigMessage("Could not open export picker: " + error.getMessage());
        }
    }

    private void openConfigImport() {
        if (importConfigLauncher == null || getContext() == null) return;
        try {
            Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            intent.addCategory(Intent.CATEGORY_OPENABLE);
            intent.setType("*/*");
            intent.putExtra(Intent.EXTRA_MIME_TYPES,
                    new String[]{"application/json", "text/plain", "application/octet-stream"});
            importConfigLauncher.launch(intent);
        } catch (RuntimeException error) {
            showConfigMessage("Could not open import picker: " + error.getMessage());
        }
    }

    private void exportConfigTo(Uri uri) {
        if (getContext() == null) return;
        try {
            JSONObject config = ModConfigStore.read();
            if (config == null) {
                showConfigMessage("Export failed: the current config is malformed");
                return;
            }
            byte[] data = config.toString(2).getBytes(StandardCharsets.UTF_8);
            try (OutputStream output = requireContext().getContentResolver()
                    .openOutputStream(uri, "wt")) {
                if (output == null) throw new IOException("Could not open destination");
                output.write(data);
            }
            showConfigMessage("Config exported successfully");
        } catch (IOException | JSONException | RuntimeException error) {
            showConfigMessage("Export failed: " + error.getMessage());
        }
    }

    private void importConfigFrom(Uri uri) {
        if (getContext() == null) return;
        try {
            String content;
            try (InputStream input = requireContext().getContentResolver().openInputStream(uri)) {
                if (input == null) throw new IOException("Could not open selected file");
                content = readConfigContent(input);
            }
            JSONObject imported = new JSONObject(content);
            if (!isValidImportedConfig(imported)) {
                showConfigMessage("Import failed: invalid config structure");
                return;
            }
            // ModConfigStore refuses to replace an existing malformed file.
            if (!ModConfigStore.write(imported)) {
                showConfigMessage("Import failed: could not safely replace the config");
                return;
            }
            InbuiltModManager.getInstance(requireContext()).syncImportedConfig();
            loadModuleStates();
            populateModules();
            showConfigMessage("Config imported successfully");
        } catch (IOException | JSONException | RuntimeException error) {
            showConfigMessage("Import failed: " + error.getMessage());
        }
    }

    private String readConfigContent(InputStream input) throws IOException {
        final int maxBytes = 1024 * 1024;
        ByteArrayOutputStream output = new ByteArrayOutputStream();
        byte[] buffer = new byte[4096];
        int count;
        while ((count = input.read(buffer)) != -1) {
            if (output.size() + count > maxBytes) {
                throw new IOException("Config file is too large");
            }
            output.write(buffer, 0, count);
        }
        return new String(output.toByteArray(), StandardCharsets.UTF_8);
    }

    private boolean isValidImportedConfig(JSONObject config) {
        if (!config.has("settings")) return true;
        Object settingsValue = config.opt("settings");
        if (!(settingsValue instanceof JSONObject)) return false;
        JSONObject settings = (JSONObject) settingsValue;
        Iterator<String> keys = settings.keys();
        while (keys.hasNext()) {
            if (!(settings.opt(keys.next()) instanceof JSONObject)) return false;
        }
        return true;
    }

    private void showConfigMessage(String message) {
        if (getContext() != null) {
            Toast.makeText(getContext(), message, Toast.LENGTH_LONG).show();
        }
    }

    private MaterialButton createViewCrosshairButton() {
        MaterialButton viewButton = new MaterialButton(requireContext());

        viewButton.setText("View Crosshair");
        viewButton.setTextSize(16);
        viewButton.setAllCaps(false);
        viewButton.setStateListAnimator(null);

        // Outlined secondary style to distinguish from upload button
        int primaryColor = ThemeManager.getInstance().getColor("primary");
        int surfaceColor = ThemeManager.getInstance().getColor("surface");
        viewButton.setBackgroundColor(surfaceColor);
        viewButton.setBackgroundTintList(android.content.res.ColorStateList.valueOf(surfaceColor));
        viewButton.setTextColor(primaryColor);
        viewButton.setStrokeColor(android.content.res.ColorStateList.valueOf(primaryColor));
        viewButton.setStrokeWidth((int) (1 * getResources().getDisplayMetrics().density));
        viewButton.setCornerRadius((int) (8 * getResources().getDisplayMetrics().density));

        int paddingVertical = (int) (12 * getResources().getDisplayMetrics().density);
        viewButton.setPadding(0, paddingVertical, 0, paddingVertical);

        viewButton.setOnClickListener(v -> showCrosshairPreviewDialog());

        return viewButton;
    }

    private void showCrosshairPreviewDialog() {
        if (getContext() == null) return;

        File crosshairFile = new File("/storage/emulated/0/games/xelo_client/custom_cross_hair/cross_hair.png");

        LinearLayout dialogLayout = new LinearLayout(requireContext());
        dialogLayout.setOrientation(LinearLayout.VERTICAL);
        int padding = (int) (24 * getResources().getDisplayMetrics().density);
        dialogLayout.setPadding(padding, padding, padding, padding);
        dialogLayout.setGravity(Gravity.CENTER_HORIZONTAL);

        // Title
        TextView titleText = new TextView(requireContext());
        titleText.setText("Crosshair Preview");
        titleText.setTextSize(18);
        titleText.setTypeface(null, Typeface.BOLD);
        titleText.setTextColor(ThemeManager.getInstance().getColor("onSurface"));
        dialogLayout.addView(titleText);

        if (crosshairFile.exists()) {
            // Show the crosshair image
            ImageView crosshairImage = new ImageView(requireContext());
            int imageSize = (int) (160 * getResources().getDisplayMetrics().density);
            LinearLayout.LayoutParams imageParams = new LinearLayout.LayoutParams(imageSize, imageSize);
            imageParams.topMargin = (int) (20 * getResources().getDisplayMetrics().density);
            crosshairImage.setLayoutParams(imageParams);
            crosshairImage.setScaleType(ImageView.ScaleType.FIT_CENTER);
            crosshairImage.setImageURI(Uri.fromFile(crosshairFile));
            dialogLayout.addView(crosshairImage);
        } else {
            // No file uploaded yet — show placeholder icon + message
            ImageView placeholderIcon = new ImageView(requireContext());
            int iconSize = (int) (64 * getResources().getDisplayMetrics().density);
            LinearLayout.LayoutParams iconParams = new LinearLayout.LayoutParams(iconSize, iconSize);
            iconParams.topMargin = (int) (20 * getResources().getDisplayMetrics().density);
            placeholderIcon.setLayoutParams(iconParams);
            placeholderIcon.setScaleType(ImageView.ScaleType.FIT_CENTER);
            placeholderIcon.setImageResource(android.R.drawable.ic_menu_close_clear_cancel);
            placeholderIcon.setColorFilter(ThemeManager.getInstance().getColor("onSurfaceVariant"));
            dialogLayout.addView(placeholderIcon);

            TextView noFileText = new TextView(requireContext());
            noFileText.setText("No crosshair uploaded yet.\nUse \"Upload Crosshair\" to add one.");
            noFileText.setTextSize(13);
            noFileText.setTextColor(ThemeManager.getInstance().getColor("onSurfaceVariant"));
            noFileText.setGravity(Gravity.CENTER);
            LinearLayout.LayoutParams noFileParams = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            );
            noFileParams.topMargin = (int) (8 * getResources().getDisplayMetrics().density);
            noFileText.setLayoutParams(noFileParams);
            dialogLayout.addView(noFileText);
        }

        // Close button
        MaterialButton closeButton = new MaterialButton(requireContext());
        closeButton.setText("Close");
        closeButton.setAllCaps(false);
        closeButton.setStateListAnimator(null);
        ThemeUtils.applyThemeToButton(closeButton, requireContext());
        LinearLayout.LayoutParams closeParams = new LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT,
            LinearLayout.LayoutParams.WRAP_CONTENT
        );
        closeParams.topMargin = (int) (20 * getResources().getDisplayMetrics().density);
        closeButton.setLayoutParams(closeParams);
        dialogLayout.addView(closeButton);

        GradientDrawable dialogBg = new GradientDrawable();
        dialogBg.setShape(GradientDrawable.RECTANGLE);
        dialogBg.setColor(ThemeManager.getInstance().getColor("surface"));
        dialogBg.setCornerRadius(16 * getResources().getDisplayMetrics().density);
        dialogBg.setStroke(
            (int) (1 * getResources().getDisplayMetrics().density),
            ThemeManager.getInstance().getColor("outline")
        );

        AlertDialog.Builder builder = new AlertDialog.Builder(requireContext());
        builder.setView(dialogLayout);
        builder.setCancelable(true);

        AlertDialog previewDialog = builder.create();
        if (previewDialog.getWindow() != null) {
            previewDialog.getWindow().setBackgroundDrawable(dialogBg);
        }

        closeButton.setOnClickListener(v -> {
            Animation popDown = AnimationUtils.loadAnimation(requireContext(), R.anim.pop_down);
            dialogLayout.startAnimation(popDown);
            popDown.setAnimationListener(new Animation.AnimationListener() {
                @Override public void onAnimationStart(Animation animation) {}
                @Override public void onAnimationRepeat(Animation animation) {}
                @Override
                public void onAnimationEnd(Animation animation) {
                    previewDialog.dismiss();
                }
            });
        });

        previewDialog.show();

        if (previewDialog.getWindow() != null) {
            Animation popUp = AnimationUtils.loadAnimation(requireContext(), R.anim.pop_up);
            dialogLayout.startAnimation(popUp);
        }
    }

    private MaterialButton createUploadButton() {
        MaterialButton uploadButton = new MaterialButton(requireContext());

        // Layout params — width/weight are set by the caller (populateModules)
        LinearLayout.LayoutParams buttonParams = new LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.WRAP_CONTENT,
            LinearLayout.LayoutParams.WRAP_CONTENT
        );
        uploadButton.setLayoutParams(buttonParams);

        // Button styling
        uploadButton.setText("Upload crosshair");
        uploadButton.setTextSize(16);
        uploadButton.setAllCaps(false);

        // Apply theme colors
        int primaryColor = ThemeManager.getInstance().getColor("primary");
        int onPrimaryColor = ThemeManager.getInstance().getColor("onPrimary");
        uploadButton.setBackgroundColor(primaryColor);
        uploadButton.setTextColor(onPrimaryColor);

        // Set corner radius
        uploadButton.setCornerRadius((int) (8 * getResources().getDisplayMetrics().density));

        // Add padding
        int paddingVertical = (int) (12 * getResources().getDisplayMetrics().density);
        uploadButton.setPadding(0, paddingVertical, 0, paddingVertical);

        // Set click listener
        uploadButton.setOnClickListener(v -> openImagePicker());

        return uploadButton;
    }

    private void openImagePicker() {
        Intent intent = new Intent(Intent.ACTION_PICK, MediaStore.Images.Media.EXTERNAL_CONTENT_URI);
        intent.setType("image/*");
        imagePickerLauncher.launch(intent);
    }

    private void saveCrosshairImage(Uri imageUri) {
        try {
            // Create target directory
            File targetDir = new File("/storage/emulated/0/games/xelo_client/custom_cross_hair");
            if (!targetDir.exists()) {
                boolean created = targetDir.mkdirs();
                if (!created) {
                    Toast.makeText(requireContext(), "Failed to create crosshair directory", Toast.LENGTH_SHORT).show();
                    return;
                }
            }

            // Create target file
            File targetFile = new File(targetDir, "cross_hair.png");

            // Copy image from URI to target file
            try (InputStream inputStream = requireContext().getContentResolver().openInputStream(imageUri);
                 FileOutputStream outputStream = new FileOutputStream(targetFile)) {
                byte[] buffer = new byte[4096];
                int bytesRead;
                while ((bytesRead = inputStream.read(buffer)) != -1) {
                    outputStream.write(buffer, 0, bytesRead);
                }
            }

            Toast.makeText(requireContext(), "Crosshair uploaded successfully!", Toast.LENGTH_SHORT).show();

        } catch (IOException e) {
            Toast.makeText(requireContext(), "Failed to upload crosshair: " + e.getMessage(), Toast.LENGTH_LONG).show();
            e.printStackTrace();
        }
    }

    private View createModuleView(ModuleItem module) {
        // Create card layout (EXACTLY matching ThemesFragment pattern)
        MaterialCardView moduleCard = new MaterialCardView(requireContext());
        LinearLayout.LayoutParams cardParams = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
        );
        moduleCard.setLayoutParams(cardParams);
        moduleCard.setRadius(12 * getResources().getDisplayMetrics().density);
        moduleCard.setCardElevation(0); // Remove elevation for flat design
        moduleCard.setClickable(true);
        moduleCard.setFocusable(true);

        // Apply theme colors to card (exactly like ThemesFragment)
        ThemeUtils.applyThemeToCard(moduleCard, requireContext());
        moduleCard.setStrokeWidth((int) (1 * getResources().getDisplayMetrics().density));

        // Main container (EXACTLY matching ThemesFragment)
        LinearLayout mainLayout = new LinearLayout(requireContext());
        mainLayout.setOrientation(LinearLayout.HORIZONTAL);
        mainLayout.setPadding(
                (int) (16 * getResources().getDisplayMetrics().density),
                (int) (16 * getResources().getDisplayMetrics().density),
                (int) (16 * getResources().getDisplayMetrics().density),
                (int) (16 * getResources().getDisplayMetrics().density)
        );
        mainLayout.setGravity(android.view.Gravity.CENTER_VERTICAL);

        // Text container (EXACTLY matching ThemesFragment - text comes first)
        LinearLayout textLayout = new LinearLayout(requireContext());
        textLayout.setOrientation(LinearLayout.VERTICAL);
        LinearLayout.LayoutParams textParams = new LinearLayout.LayoutParams(
                0,
                LinearLayout.LayoutParams.WRAP_CONTENT,
                1f // Weight 1 to take remaining space
        );
        textLayout.setLayoutParams(textParams);

        // Module name (EXACTLY matching ThemesFragment title)
        TextView nameText = new TextView(requireContext());
        nameText.setText(module.getName());
        nameText.setTextSize(16);
        nameText.setTypeface(null, Typeface.BOLD);
        nameText.setTextColor(ThemeManager.getInstance().getColor("onSurface"));
        textLayout.addView(nameText);

        // Module description (EXACTLY matching ThemesFragment description)
        TextView descText = new TextView(requireContext());
        descText.setText(module.getDescription());
        descText.setTextSize(14);
        descText.setTextColor(ThemeManager.getInstance().getColor("onSurfaceVariant"));
        LinearLayout.LayoutParams descParams = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
        );
        descParams.topMargin = (int) (4 * getResources().getDisplayMetrics().density);
        descText.setLayoutParams(descParams);
        textLayout.addView(descText);

        mainLayout.addView(textLayout);

        // Right container for switch/button (EXACTLY matching ThemesFragment)
        LinearLayout rightContainer = new LinearLayout(requireContext());
        rightContainer.setOrientation(LinearLayout.HORIZONTAL);
        rightContainer.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout.LayoutParams rightParams = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
        );
        rightContainer.setLayoutParams(rightParams);

        // Check if this is the "Touch Modules" entry
        if (module.getConfigKey().equals("inbuilt_mods_entry")) {
            // Create arrow button instead of switch
            ImageView arrowButton = new ImageView(requireContext());
            arrowButton.setImageResource(android.R.drawable.ic_menu_more);
            arrowButton.setColorFilter(ThemeManager.getInstance().getColor("onSurfaceVariant"));

            LinearLayout.LayoutParams arrowParams = new LinearLayout.LayoutParams(
                    (int) (24 * getResources().getDisplayMetrics().density),
                    (int) (24 * getResources().getDisplayMetrics().density)
            );
            arrowButton.setLayoutParams(arrowParams);
            arrowButton.setScaleType(ImageView.ScaleType.CENTER_INSIDE);

            rightContainer.addView(arrowButton);

            // Make the entire card clickable to launch InbuiltModsActivity
            moduleCard.setOnClickListener(v -> {
                Intent intent = new Intent(requireContext(), InbuiltModsActivity.class);
                startActivity(intent);
            });

        } else {
            // Create switch (EXACTLY matching ThemesFragment pattern)
            int primaryColor = ThemeManager.getInstance().getColor("primary");

            if (ModIds.hasModuleSettings(module.getConfigKey())) {
                ImageButton settingsButton = new ImageButton(requireContext());
                settingsButton.setImageResource(R.drawable.ic_settings);
                settingsButton.setColorFilter(ThemeManager.getInstance().getColor("onSurfaceVariant"));
                settingsButton.setBackgroundColor(Color.TRANSPARENT);
                settingsButton.setContentDescription(getString(R.string.settings_for, module.getName()));
                int settingsSize = (int) (40 * getResources().getDisplayMetrics().density);
                rightContainer.addView(settingsButton,
                        new LinearLayout.LayoutParams(settingsSize, settingsSize));
                settingsButton.setOnClickListener(v ->
                        InbuiltModSettingsActivity.open(requireContext(), module.getConfigKey()));
            }

            MaterialSwitch moduleSwitch = new MaterialSwitch(requireContext());
            // Keep SwitchCompat's optional on/off text measurement disabled.
            moduleSwitch.setShowText(false);
            moduleSwitch.setTextOn("");
            moduleSwitch.setTextOff("");
            moduleSwitch.setChecked(module.isEnabled());

            // Apply theme colors to the switch
            moduleSwitch.setThumbTintList(android.content.res.ColorStateList.valueOf(
                    module.isEnabled() ? primaryColor : SWITCH_DISABLED_COLOR
            ));
            moduleSwitch.setTrackTintList(android.content.res.ColorStateList.valueOf(
                    module.isEnabled() ? adjustAlpha(primaryColor, 0.5f) : adjustAlpha(SWITCH_DISABLED_COLOR, 0.5f)
            ));

            moduleSwitch.setOnCheckedChangeListener((buttonView, isChecked) -> {
                if (restoringModuleSwitch) {
                    module.setEnabled(isChecked);
                    return;
                }
                if (!hasStoragePermission()) {
                    showToggleWarningDialog(module, isChecked, moduleSwitch);
                    return;
                }
                module.setEnabled(isChecked);
                moduleSwitch.setThumbTintList(android.content.res.ColorStateList.valueOf(
                        isChecked ? primaryColor : SWITCH_DISABLED_COLOR
                ));
                moduleSwitch.setTrackTintList(android.content.res.ColorStateList.valueOf(
                        isChecked ? adjustAlpha(primaryColor, 0.5f) : adjustAlpha(SWITCH_DISABLED_COLOR, 0.5f)
                ));
                onModuleToggle(module, isChecked, moduleSwitch, primaryColor);
            });

            rightContainer.addView(moduleSwitch);

            // Make card toggle the switch when clicked
            moduleCard.setOnClickListener(v -> moduleSwitch.setChecked(!moduleSwitch.isChecked()));
        }

        mainLayout.addView(rightContainer);
        moduleCard.addView(mainLayout);

        return moduleCard;
    }

    // Helper method to adjust alpha
    private int adjustAlpha(int color, float factor) {
        int alpha = Math.round(android.graphics.Color.alpha(color) * factor);
        int red = android.graphics.Color.red(color);
        int green = android.graphics.Color.green(color);
        int blue = android.graphics.Color.blue(color);
        return android.graphics.Color.argb(alpha, red, green, blue);
    }

    private boolean isManagedModule(String configKey) {
        return ModIds.isModulesScreenMod(configKey);
    }

    private void onModuleToggle(ModuleItem module, boolean isEnabled,
                                MaterialSwitch moduleSwitch, int primaryColor) {
        if (isManagedModule(module.getConfigKey())) {
            InbuiltModManager manager = InbuiltModManager.getInstance(requireContext());
            final boolean wasEnabled = manager.isModAdded(module.getConfigKey());
            if (!manager.setModEnabled(module.getConfigKey(), isEnabled)) {
                // Keep the UI and persisted state honest when the native patch
                // cannot be applied; the autosave contains the actual failure.
                module.setEnabled(wasEnabled);
                restoringModuleSwitch = true;
                moduleSwitch.setChecked(wasEnabled);
                restoringModuleSwitch = false;
                moduleSwitch.setThumbTintList(android.content.res.ColorStateList.valueOf(
                        wasEnabled ? primaryColor : SWITCH_DISABLED_COLOR));
                moduleSwitch.setTrackTintList(android.content.res.ColorStateList.valueOf(
                        wasEnabled ? adjustAlpha(primaryColor, 0.5f)
                                : adjustAlpha(SWITCH_DISABLED_COLOR, 0.5f)));
                Toast.makeText(requireContext(), module.getName() +
                        " could not be applied. See the autosaved logcat for details.",
                        Toast.LENGTH_LONG).show();
                return;
            }
            InbuiltOverlayManager overlays = InbuiltOverlayManager.getInstance();
            if (overlays != null) overlays.showEnabledOverlays();
        } else {
            updateConfigFile(module.getConfigKey(), isEnabled);
        }
        Toast.makeText(requireContext(),
            module.getName() + " " + (isEnabled ? "enabled" : "disabled"),
            Toast.LENGTH_SHORT).show();
    
        // --- NEW CODE: Toggle visibility when switch is pressed ---
        if (module.getConfigKey().equals("custom_cross_hair") && crosshairButtonRow != null && crosshairSpacer != null) {
            int visibility = isEnabled ? View.VISIBLE : View.GONE;
            crosshairButtonRow.setVisibility(visibility);
            crosshairSpacer.setVisibility(visibility);
        }
    }


    private void loadModuleStates() {
        // Fill only missing legacy defaults before the manager exports its
        // initial state; otherwise a new install loses xelo_title's default.
        createDefaultConfig();
        InbuiltModManager manager = InbuiltModManager.getInstance(requireContext());
        manager.reloadFromConfig();
        for (ModuleItem module : moduleItems) {
            if (isManagedModule(module.getConfigKey())) {
                module.setEnabled(manager.isModAdded(module.getConfigKey()));
            }
        }

        JSONObject config = ModConfigStore.read();
        if (config == null) {
            Toast.makeText(requireContext(), "Failed to load module config: malformed JSON",
                    Toast.LENGTH_SHORT).show();
            return;
        }
        for (ModuleItem module : moduleItems) {
            if (isManagedModule(module.getConfigKey())) continue;
            String key = module.getConfigKey();
            if (!config.has(key)) continue;
            try {
                module.setEnabled(config.getBoolean(key));
            } catch (JSONException ignored) {
                // Keep the current state when an individual value is malformed.
            }
        }
    }

    private void createDefaultConfig() {
        Map<String, Object> defaults = new LinkedHashMap<>();
        defaults.put("Nohurtcam", false);
        defaults.put(ModIds.NO_FOG, false);
        defaults.put(ModIds.FULLBRIGHT, false);
        defaults.put(ModIds.ARMOR_HUD, false);
        defaults.put("java_clouds", false);
        defaults.put("classic_skins", false);
        defaults.put("no_spyglass_overlay", false);
        defaults.put("no_pumpkin_overlay", false);
        defaults.put("double_tppview", false);
        defaults.put("xelo_title", true);
        defaults.put("custom_cross_hair", false);
        if (!ModConfigStore.putValuesIfMissing(defaults)) {
            Toast.makeText(requireContext(), "Failed to initialize module config",
                    Toast.LENGTH_SHORT).show();
        }
    }

    private void updateConfigFile(String key, boolean value) {
        if (!ModConfigStore.putValue(key, value)) {
            Toast.makeText(requireContext(), "Failed to update module config",
                    Toast.LENGTH_SHORT).show();
        }
    }

    @Override
    protected void onApplyTheme() {
        // Apply theme to the root view background
        View rootView = getView();
        if (rootView != null) {
            rootView.setBackgroundColor(ThemeManager.getInstance().getColor("background"));
        }

        // Apply theme to back button
        ImageView backButton = rootView != null ? rootView.findViewById(R.id.back_button) : null;
        if (backButton != null) {
            backButton.setColorFilter(ThemeManager.getInstance().getColor("onBackground"));
        }
        if (configMenuButton != null) {
            configMenuButton.setColorFilter(ThemeManager.getInstance().getColor("onBackground"));
        }

        // Apply theme to ScrollView and modules container background
        refreshScrollViewBackground();

        // Refresh all module cards
        if (modulesContainer != null && moduleItems != null) {
            populateModules();  
        }
    }

    /**
     * Refresh ScrollView and container background colors
     */
    private void refreshScrollViewBackground() {
        try {
            if (modulesScrollView != null) {
                // Make ScrollView background completely transparent
                modulesScrollView.setBackgroundColor(android.graphics.Color.TRANSPARENT);
                modulesScrollView.setBackground(null); // Remove any drawable background
            }
            if (modulesContainer != null) {
                // Make container background completely transparent
                modulesContainer.setBackgroundColor(android.graphics.Color.TRANSPARENT);
                modulesContainer.setBackground(null); // Remove any drawable background
            }
        } catch (Exception e) {
            // Fallback to transparent background
            if (modulesScrollView != null) {
                modulesScrollView.setBackgroundColor(android.graphics.Color.TRANSPARENT);
                try {
                    modulesScrollView.setBackground(null);
                } catch (Exception ignored) {}
            }
            if (modulesContainer != null) {
                modulesContainer.setBackgroundColor(android.graphics.Color.TRANSPARENT);
                try {
                    modulesContainer.setBackground(null);
                } catch (Exception ignored) {}
            }
        }
    }
}
