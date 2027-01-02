package com.origin.launcher.activity;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.os.Bundle;
import android.view.View;

import com.origin.launcher.Launcher.inbuilt.manager.ArmorHudSettings;
import com.origin.launcher.Launcher.inbuilt.manager.UnViableTweaksSettings;
import com.origin.launcher.Launcher.inbuilt.model.ModIds;
import com.origin.launcher.R;
import com.origin.launcher.dialogs.ModuleSettingsController;

/** Full-screen module settings, using the same controls as the in-game Mod Menu. */
public class InbuiltModSettingsActivity extends BaseThemedActivity {
    public static final String EXTRA_MOD_ID = "com.origin.launcher.extra.MODULE_SETTINGS_ID";

    public static void open(Context context, String modId) {
        if (context == null || !ModIds.hasModuleSettings(modId)) return;
        Intent intent = new Intent(context, InbuiltModSettingsActivity.class);
        intent.putExtra(EXTRA_MOD_ID, modId);
        if (!(context instanceof Activity)) intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        context.startActivity(intent);
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        String modId = getIntent().getStringExtra(EXTRA_MOD_ID);
        if (!ModIds.hasModuleSettings(modId)) {
            finish();
            return;
        }
        setContentView(R.layout.activity_inbuilt_mod_settings);

        View back = findViewById(R.id.settings_back_button);
        back.setOnClickListener(v -> onBackPressed());
        ModuleSettingsController controller = new ModuleSettingsController(
                this, findViewById(R.id.module_settings_container), modId, this::finish);
        controller.bind();
    }

    @Override
    public void onBackPressed() {
        String modId = getIntent().getStringExtra(EXTRA_MOD_ID);
        if (ModIds.ARMOR_HUD.equals(modId)) ArmorHudSettings.sync(this);
        if (ModIds.isUnViableTweaksSetting(modId)) UnViableTweaksSettings.sync(this);
        super.onBackPressed();
    }
}
