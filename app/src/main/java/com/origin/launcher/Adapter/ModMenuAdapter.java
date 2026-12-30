package com.origin.launcher.Adapter;

import android.content.res.ColorStateList;
import android.graphics.Color;
import android.graphics.drawable.GradientDrawable;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.widget.ImageView;
import android.widget.Switch;
import android.widget.TextView;

import androidx.annotation.NonNull;
import androidx.recyclerview.widget.RecyclerView;

import com.origin.launcher.Launcher.inbuilt.manager.InbuiltModManager;
import com.origin.launcher.Launcher.inbuilt.model.ModIds;
import com.origin.launcher.R;

import java.util.List;

/** Displays the mods in the active in-game menu as touch-friendly cards. */
public class ModMenuAdapter extends RecyclerView.Adapter<ModMenuAdapter.ViewHolder> {

    private static final int CARD_COLOR = 0xff131217;
    private static final int TEXT_PRIMARY = 0xffe8e6ef;
    private static final int TEXT_SECONDARY = 0xff9895a4;
    private static final int SELECTED_COLOR = 0xff474354;

    public interface OnModToggleListener {
        void onModToggle(String modId, boolean enabled);
    }

    public static class ModEntry {
        public final String modId;
        public final String modName;

        public ModEntry(String modId, String modName) {
            this.modId = modId;
            this.modName = modName;
        }
    }

    private final List<ModEntry> mods;
    private final InbuiltModManager modManager;
    private final OnModToggleListener toggleListener;

    public ModMenuAdapter(List<ModEntry> mods, InbuiltModManager modManager,
                          OnModToggleListener toggleListener) {
        this.mods = mods;
        this.modManager = modManager;
        this.toggleListener = toggleListener;
    }

    @NonNull
    @Override
    public ViewHolder onCreateViewHolder(@NonNull ViewGroup parent, int viewType) {
        View view = LayoutInflater.from(parent.getContext())
                .inflate(R.layout.item_mod_toggle_card, parent, false);
        return new ViewHolder(view);
    }

    @Override
    public void onBindViewHolder(@NonNull ViewHolder holder, int position) {
        ModEntry entry = mods.get(position);
        holder.modName.setText(entry.modName);
        holder.modIcon.setImageResource(iconForMod(entry.modId));

        boolean isChecked = modManager != null && modManager.isModAdded(entry.modId);
        holder.modSwitch.setOnCheckedChangeListener(null);
        holder.modSwitch.setChecked(isChecked);
        holder.modSwitch.setContentDescription(entry.modName);
        applySwitchTheme(holder.modSwitch, isChecked);
        updateStatus(holder, isChecked);

        // Keep the old row-tap behavior as well as the switch itself.
        holder.itemView.setOnClickListener(v -> holder.modSwitch.toggle());
        holder.modSwitch.setOnCheckedChangeListener((buttonView, checked) -> {
            applySwitchTheme(holder.modSwitch, checked);
            updateStatus(holder, checked);
            if (toggleListener != null) {
                toggleListener.onModToggle(entry.modId, checked);
            }
        });
    }

    @Override
    public void onViewRecycled(@NonNull ViewHolder holder) {
        holder.modSwitch.setOnCheckedChangeListener(null);
        holder.itemView.setOnClickListener(null);
        super.onViewRecycled(holder);
    }

    private void updateStatus(ViewHolder holder, boolean enabled) {
        holder.modStatus.setText(enabled ? "ENABLED" : "DISABLED");
        GradientDrawable background = new GradientDrawable();
        background.setColor(enabled ? TEXT_PRIMARY : SELECTED_COLOR);
        background.setCornerRadius(dp(holder.itemView, 8));
        holder.modStatus.setBackground(background);
        holder.modStatus.setTextColor(enabled ? CARD_COLOR : TEXT_PRIMARY);
    }

    private void applySwitchTheme(Switch switchView, boolean checked) {
        int color = checked ? TEXT_PRIMARY : TEXT_SECONDARY;
        switchView.setThumbTintList(ColorStateList.valueOf(color));
        switchView.setTrackTintList(ColorStateList.valueOf(withAlpha(color, 0.45f)));
    }

    private int withAlpha(int color, float factor) {
        int alpha = Math.round(Color.alpha(color) * factor);
        return Color.argb(alpha, Color.red(color), Color.green(color), Color.blue(color));
    }

    private int dp(View view, int value) {
        return Math.round(value * view.getResources().getDisplayMetrics().density);
    }

    private int iconForMod(String modId) {
        switch (modId) {
            case ModIds.MOD_MENU:
                return R.drawable.ic_modmenu;
            case ModIds.QUICK_DROP:
                return R.drawable.ic_quick_drop;
            case ModIds.CAMERA_PERSPECTIVE:
                return R.drawable.ic_camera;
            case ModIds.TOGGLE_HUD:
                return R.drawable.ic_hud;
            case ModIds.HOTBAR_ONE:
                return R.drawable.ic_hotbar_one_selector;
            case ModIds.HOTBAR_TWO:
                return R.drawable.ic_hotbar_two_selector;
            case ModIds.HOTBAR_THREE:
                return R.drawable.ic_hotbar_three_selector;
            case ModIds.HOTBAR_FOUR:
                return R.drawable.ic_hotbar_four_selector;
            case ModIds.HOTBAR_FIVE:
                return R.drawable.ic_hotbar_five_selector;
            case ModIds.HOTBAR_SIX:
                return R.drawable.ic_hotbar_six_selector;
            case ModIds.HOTBAR_SEVEN:
                return R.drawable.ic_hotbar_seven_selector;
            case ModIds.HOTBAR_EIGHT:
                return R.drawable.ic_hotbar_eight_selector;
            case ModIds.HOTBAR_NINE:
                return R.drawable.ic_hotbar_nine_selector;
            case ModIds.AUTO_SPRINT:
                return R.drawable.ic_sprint;
            case ModIds.ZOOM:
                return R.drawable.ic_zoom;
            case ModIds.FPS_DISPLAY:
                return R.drawable.ic_fps;
            case ModIds.CPS_DISPLAY:
                return R.drawable.ic_cps;
            case ModIds.THIRD_PERSON_NAMETAG:
                return R.drawable.ic_inbuilt_mods;
            case ModIds.MOTION_BLUR:
                return R.drawable.ic_menu_motion;
            case ModIds.SKIN_LAYERS:
                return R.drawable.ic_palette;
            case ModIds.FREELOOK:
                return R.drawable.ic_camera;
            case ModIds.VIA:
                return R.drawable.ic_utility;
            default:
                return R.drawable.ic_inbuilt_mods;
        }
    }

    @Override
    public int getItemCount() {
        return mods.size();
    }

    static class ViewHolder extends RecyclerView.ViewHolder {
        final ImageView modIcon;
        final TextView modName;
        final TextView modStatus;
        final Switch modSwitch;

        ViewHolder(View view) {
            super(view);
            modIcon = view.findViewById(R.id.mod_icon);
            modName = view.findViewById(R.id.mod_name);
            modStatus = view.findViewById(R.id.mod_status);
            modSwitch = view.findViewById(R.id.mod_switch);
        }
    }
}
