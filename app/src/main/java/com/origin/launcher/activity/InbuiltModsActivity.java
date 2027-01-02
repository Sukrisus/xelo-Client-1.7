package com.origin.launcher.activity;

import android.content.Intent;
import android.os.Bundle;
import android.view.View;
import android.widget.ImageButton;
import android.widget.TextView;
import android.widget.Toast;

import androidx.recyclerview.widget.LinearLayoutManager;
import androidx.recyclerview.widget.RecyclerView;

import com.origin.launcher.R;
import com.origin.launcher.Launcher.inbuilt.manager.InbuiltModManager;
import com.origin.launcher.Launcher.inbuilt.manager.InbuiltModSizeStore;
import com.origin.launcher.Launcher.inbuilt.model.InbuiltMod;
import com.origin.launcher.Launcher.inbuilt.model.ModIds;
import com.origin.launcher.Launcher.inbuilt.overlay.InbuiltOverlayManager;
import com.origin.launcher.Adapter.InbuiltModsAdapter;
import com.origin.launcher.animation.DynamicAnim;
import com.origin.launcher.dialogs.ModMenuSound;

import java.util.List;

public class InbuiltModsActivity extends BaseThemedActivity {

    private static final int REQ_CUSTOMIZE_INBUILT = 1001;

    private RecyclerView recyclerView;
    private InbuiltModsAdapter adapter;
    private InbuiltModManager modManager;
    private TextView emptyText;
    private ModMenuSound modMenuSound;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_inbuilt_mods);
        modMenuSound = new ModMenuSound(this);
        modMenuSound.playStartMenu();

        View root = findViewById(android.R.id.content);
        if (root != null) {
            DynamicAnim.applyPressScaleRecursively(root);
        }

        modManager = InbuiltModManager.getInstance(this);
        InbuiltModSizeStore.getInstance().init(getApplicationContext());
        setupViews();
        loadMods();
    }

    private void setupViews() {
        ImageButton closeButton = findViewById(R.id.close_inbuilt_button);
        closeButton.setOnClickListener(v -> {
            playNormalClick();
            finish();
        });
        DynamicAnim.applyPressScale(closeButton);
        ImageButton customiseButton = findViewById(R.id.customise_inbuilt_mod_button);
        customiseButton.setOnClickListener(v -> {
            playNormalClick();
            openCustomizeEditor();
        });
        DynamicAnim.applyPressScale(customiseButton);

        recyclerView = findViewById(R.id.inbuilt_mods_recycler);
        recyclerView.setLayoutManager(new LinearLayoutManager(this));

        emptyText = findViewById(R.id.empty_inbuilt_text);

        adapter = new InbuiltModsAdapter(modManager);
        adapter.setOnSettingsClickListener(mod -> {
            playNormalClick();
            InbuiltModSettingsActivity.open(this, mod.getId());
        });
        adapter.setOnToggleClickListener((mod, enable) -> {
            if (!modManager.setModEnabled(mod.getId(), enable)) {
                playNormalClick();
                Toast.makeText(this, mod.getName()
                        + " could not be applied. See the autosaved logcat for details.",
                        Toast.LENGTH_LONG).show();
                loadMods();
                return;
            }
            playModToggle();
            Toast.makeText(this,
                    getString(enable ? R.string.inbuilt_mod_added : R.string.inbuilt_mod_removed,
                            mod.getName()),
                    Toast.LENGTH_SHORT).show();
            if (!ModIds.THIRD_PERSON_NAMETAG.equals(mod.getId())
                    && !ModIds.MOTION_BLUR.equals(mod.getId())
                    && !ModIds.NO_FOG.equals(mod.getId())
                    && !ModIds.FULLBRIGHT.equals(mod.getId())
                    && !ModIds.DISABLE_VSYNC.equals(mod.getId())
                    && !ModIds.FORCE_GLOBAL_RP.equals(mod.getId())
                    && !ModIds.INGAME_PACK_SWITCHER.equals(mod.getId())
                    && !ModIds.ARMOR_HUD.equals(mod.getId())
                    && !ModIds.DEBUG_MENU.equals(mod.getId())
                    && !ModIds.isUnViableTweaks(mod.getId())) {
                modManager.applyAllPatches(this);
            }
            InbuiltOverlayManager overlays = InbuiltOverlayManager.getInstance();
            if (overlays != null) overlays.showEnabledOverlays();
            loadMods();
        });
        recyclerView.setAdapter(adapter);
    }

    private void loadMods() {
        List<InbuiltMod> mods = modManager.getTouchMods(this);
        adapter.updateMods(mods);
        emptyText.setVisibility(mods.isEmpty() ? View.VISIBLE : View.GONE);
        recyclerView.setVisibility(mods.isEmpty() ? View.GONE : View.VISIBLE);
        recyclerView.post(() -> DynamicAnim.staggerRecyclerChildren(recyclerView));
    }

    private void openCustomizeEditor() {
        if (isFinishing() || isDestroyed()) return;
        try {
            Intent intent = new Intent(this, InbuiltModsCustomizeActivity.class);
            startActivityForResult(intent, REQ_CUSTOMIZE_INBUILT);
        } catch (RuntimeException error) {
            android.util.Log.e("InbuiltModsActivity", "Could not open customization editor", error);
            Toast.makeText(this, "Could not open the customization editor",
                    Toast.LENGTH_LONG).show();
        }
    }

    private void playNormalClick() {
        if (modMenuSound != null) modMenuSound.playNormal();
    }

    private void playModToggle() {
        if (modMenuSound != null) modMenuSound.playEnable();
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode == REQ_CUSTOMIZE_INBUILT && resultCode == RESULT_OK) {
            loadMods();
        }
    }

    @Override
    protected void onDestroy() {
        if (modMenuSound != null) {
            modMenuSound.releaseAfterPlayback();
            modMenuSound = null;
        }
        super.onDestroy();
    }
}
