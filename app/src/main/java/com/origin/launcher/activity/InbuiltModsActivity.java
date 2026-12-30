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
import android.content.Intent;

import java.util.List;

public class InbuiltModsActivity extends BaseThemedActivity {

    private RecyclerView recyclerView;
    private InbuiltModsAdapter adapter;
    private InbuiltModManager modManager;
    private TextView emptyText;
    private static final int REQ_CUSTOMIZE_INBUILT = 1001;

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
        customiseButton.setOnClickListener(v -> Toast.makeText(this,
                "Open the in-game Mod Menu and double-tap Edit to move modules.",
                Toast.LENGTH_LONG).show());
        DynamicAnim.applyPressScale(customiseButton);

        recyclerView = findViewById(R.id.inbuilt_mods_recycler);
        recyclerView.setLayoutManager(new LinearLayoutManager(this));

        emptyText = findViewById(R.id.empty_inbuilt_text);

        adapter = new InbuiltModsAdapter(modManager);
        adapter.setOnToggleClickListener((mod, enable) -> {
            if (!modManager.setModEnabled(mod.getId(), enable)) {
                Toast.makeText(this, mod.getName() + " is not available for this game version",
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
    
    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != REQ_CUSTOMIZE_INBUILT || resultCode != RESULT_OK || data == null) {
            return;
        }

        List<InbuiltMod> mods = modManager.getAllMods(this);
        InbuiltModSizeStore sizeStore = InbuiltModSizeStore.getInstance();

        for (InbuiltMod mod : mods) {
            String id = mod.getId();

            int opacity = data.getIntExtra("opacity_" + id, -1);
            if (opacity > 0) {
                InbuiltModManager.getInstance(this).setOverlayButtonOpacity(id, opacity);
            }

            float x = data.getFloatExtra("posx_" + id, -1f);
            float y = data.getFloatExtra("posy_" + id, -1f);
            if (x >= 0f && y >= 0f) {
                sizeStore.setPositionX(id, x);
                sizeStore.setPositionY(id, y);
            }
        }
    }
}