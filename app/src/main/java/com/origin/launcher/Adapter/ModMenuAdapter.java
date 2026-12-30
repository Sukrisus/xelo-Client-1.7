package com.origin.launcher.Adapter;

import android.content.res.ColorStateList;
import android.graphics.Color;
import android.graphics.drawable.GradientDrawable;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.view.animation.DecelerateInterpolator;
import android.view.animation.OvershootInterpolator;
import android.widget.ImageView;
import android.widget.Switch;
import android.widget.TextView;

import androidx.annotation.NonNull;
import androidx.recyclerview.widget.RecyclerView;

import com.origin.launcher.Launcher.inbuilt.manager.InbuiltModManager;
import com.origin.launcher.Launcher.inbuilt.model.ModIds;
import com.origin.launcher.R;

import java.util.HashSet;
import java.util.List;
import java.util.Set;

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
    private final Set<ViewHolder> boundHolders = new HashSet<>();
    private int cardOpacity = 100;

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
        boundHolders.add(holder);
        holder.itemView.animate().cancel();
        holder.modStatus.animate().cancel();
        holder.modSwitch.animate().cancel();
        resetCardAnimation(holder);
        applyCardBackground(holder.itemView);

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
            animateToggle(holder);
            if (toggleListener != null) {
                toggleListener.onModToggle(entry.modId, checked);
            }
        });
        animateCardEntrance(holder.itemView, position);
    }

    @Override
    public void onViewRecycled(@NonNull ViewHolder holder) {
        boundHolders.remove(holder);
        holder.itemView.animate().cancel();
        holder.modStatus.animate().cancel();
        holder.modSwitch.animate().cancel();
        resetCardAnimation(holder);
        holder.modSwitch.setOnCheckedChangeListener(null);
        holder.itemView.setOnClickListener(null);
        super.onViewRecycled(holder);
    }

    /** Updates visible cards immediately and is used by subsequently bound cards too. */
    public void setCardOpacity(int opacity) {
        cardOpacity = Math.max(20, Math.min(100, opacity));
        for (ViewHolder holder : boundHolders) {
            applyCardBackground(holder.itemView);
        }
    }

    private void applyCardBackground(View view) {
        GradientDrawable background = new GradientDrawable();
        background.setColor(withAlpha(CARD_COLOR, cardOpacity / 100f));
        background.setCornerRadius(dp(view, 14));
        view.setBackground(background);
    }

    private void animateCardEntrance(View view, int position) {
        view.setAlpha(0f);
        view.setTranslationY(dp(view, 10));
        view.animate()
                .alpha(1f)
                .translationY(0f)
                .setStartDelay(Math.min(position, 8) * 35L)
                .setDuration(220)
                .setInterpolator(new DecelerateInterpolator())
                .start();
    }

    private void animateToggle(ViewHolder holder) {
        holder.itemView.animate().cancel();
        holder.modStatus.animate().cancel();
        holder.modSwitch.animate().cancel();

        holder.itemView.setAlpha(1f);
        holder.itemView.setTranslationY(0f);
        holder.itemView.setScaleX(0.96f);
        holder.itemView.setScaleY(0.96f);
        holder.itemView.animate()
                .scaleX(1f)
                .scaleY(1f)
                .setStartDelay(0)
                .setDuration(220)
                .setInterpolator(new OvershootInterpolator(1.2f))
                .start();

        holder.modStatus.setAlpha(0.2f);
        holder.modStatus.setTranslationY(dp(holder.modStatus, 4));
        holder.modStatus.animate()
                .alpha(1f)
                .translationY(0f)
                .setStartDelay(0)
                .setDuration(180)
                .setInterpolator(new DecelerateInterpolator())
                .start();

        holder.modSwitch.setScaleX(0.82f);
        holder.modSwitch.setScaleY(0.82f);
        holder.modSwitch.animate()
                .scaleX(1f)
                .scaleY(1f)
                .setStartDelay(0)
                .setDuration(200)
                .setInterpolator(new OvershootInterpolator(1.4f))
                .start();
    }

    private void resetCardAnimation(ViewHolder holder) {
        holder.itemView.setAlpha(1f);
        holder.itemView.setTranslationY(0f);
        holder.itemView.setScaleX(1f);
        holder.itemView.setScaleY(1f);
        holder.modStatus.setAlpha(1f);
        holder.modStatus.setTranslationY(0f);
        holder.modSwitch.setScaleX(1f);
        holder.modSwitch.setScaleY(1f);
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
