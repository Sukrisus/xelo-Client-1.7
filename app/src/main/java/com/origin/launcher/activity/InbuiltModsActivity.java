package com.origin.launcher.activity;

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
import com.origin.launcher.dialogs.InbuiltModsCustomizeDialog;

import java.util.List;

public class InbuiltModsActivity extends BaseThemedActivity {

    private RecyclerView recyclerView;
    private InbuiltModsAdapter adapter;
    private InbuiltModManager modManager;
    private TextView emptyText;
    private InbuiltModsCustomizeDialog customizeDialog;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_inbuilt_mods);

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
        closeButton.setOnClickListener(v -> finish());
        DynamicAnim.applyPressScale(closeButton);
        ImageButton customiseButton = findViewById(R.id.customise_inbuilt_mod_button);
        customiseButton.setOnClickListener(v -> openCustomizeEditor());
        DynamicAnim.applyPressScale(customiseButton);

        recyclerView = findViewById(R.id.inbuilt_mods_recycler);
        recyclerView.setLayoutManager(new LinearLayoutManager(this));

        emptyText = findViewById(R.id.empty_inbuilt_text);

        adapter = new InbuiltModsAdapter(modManager);
        adapter.setOnToggleClickListener((mod, enable) -> {
            if (!modManager.setModEnabled(mod.getId(), enable)) {
                Toast.makeText(this, mod.getName()
                        + " could not be applied. See the autosaved logcat for details.",
                        Toast.LENGTH_LONG).show();
                loadMods();
                return;
            }
            Toast.makeText(this,
                    getString(enable ? R.string.inbuilt_mod_added : R.string.inbuilt_mod_removed,
                            mod.getName()),
                    Toast.LENGTH_SHORT).show();
            if (!ModIds.THIRD_PERSON_NAMETAG.equals(mod.getId())
                    && !ModIds.MOTION_BLUR.equals(mod.getId())
                    && !ModIds.NO_FOG.equals(mod.getId())
                    && !ModIds.FULLBRIGHT.equals(mod.getId())) {
                modManager.applyAllPatches(this);
            }
            InbuiltOverlayManager overlays = InbuiltOverlayManager.getInstance();
            if (overlays != null) overlays.showEnabledOverlays();
            loadMods();
        });
        recyclerView.setAdapter(adapter);
    }

    private void loadMods() {
        List<InbuiltMod> mods = modManager.getAllMods(this);
        adapter.updateMods(mods);
        emptyText.setVisibility(mods.isEmpty() ? View.VISIBLE : View.GONE);
        recyclerView.setVisibility(mods.isEmpty() ? View.GONE : View.VISIBLE);
        recyclerView.post(() -> DynamicAnim.staggerRecyclerChildren(recyclerView));
    }
    
    private void openCustomizeEditor() {
        if (isFinishing() || isDestroyed() || (customizeDialog != null && customizeDialog.isShowing())) {
            return;
        }
        try {
            customizeDialog = new InbuiltModsCustomizeDialog(this, true);
            customizeDialog.setOnDismissListener(dialog -> customizeDialog = null);
            customizeDialog.show();
        } catch (RuntimeException error) {
            android.util.Log.e("InbuiltModsActivity", "Could not open customization editor", error);
            if (customizeDialog != null) {
                customizeDialog.setOnDismissListener(null);
                customizeDialog.dismiss();
                customizeDialog = null;
            }
            Toast.makeText(this, "Could not open the customization editor",
                    Toast.LENGTH_LONG).show();
        }
    }

    @Override
    protected void onDestroy() {
        if (customizeDialog != null) {
            customizeDialog.setOnDismissListener(null);
            customizeDialog.dismiss();
            customizeDialog = null;
        }
        super.onDestroy();
    }
}