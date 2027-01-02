package com.origin.launcher.Adapter;

import android.graphics.Color;
import android.graphics.drawable.GradientDrawable;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.view.animation.PathInterpolator;
import android.widget.Button;
import android.widget.ImageButton;
import android.widget.ImageView;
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
    private static final int SELECTED_COLOR = 0xff474354;
    private static final long TOGGLE_ANIMATION_DURATION = 180L;
    private static final PathInterpolator EASE_OUT =
            new PathInterpolator(0.16f, 1f, 0.3f, 1f);

    public interface OnModToggleListener {
        void onModToggle(String modId, boolean enabled);
    }

    public interface OnModSettingsListener {
        void onModSettings(String modId);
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
    private final OnModSettingsListener settingsListener;
    private final Set<ViewHolder> boundHolders = new HashSet<>();
    private final Set<String> animatedModIds = new HashSet<>();
    private int cardOpacity = 100;
    private boolean entranceAnimationsEnabled = true;

    public ModMenuAdapter(List<ModEntry> mods, InbuiltModManager modManager,
                          OnModToggleListener toggleListener) {
        this(mods, modManager, toggleListener, null);
    }

    public ModMenuAdapter(List<ModEntry> mods, InbuiltModManager modManager,
                          OnModToggleListener toggleListener,
                          OnModSettingsListener settingsListener) {
        this.mods = mods;
        this.modManager = modManager;
        this.toggleListener = toggleListener;
        this.settingsListener = settingsListener;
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
        ModEntry entry = mods.get(position);
        boolean sameCard = holder.bound && entry.modId.equals(holder.modId);

        // RecyclerView can bind an already visible holder again while the menu
        // is changing layout. Do not cancel its animators or reset its alpha in
        // that case: doing so produces the visible card flicker.
        if (!sameCard) {
            holder.itemView.animate().cancel();
            holder.modToggleButton.animate().cancel();
            resetCardAnimation(holder);
        }
        applyCardBackground(holder.itemView);

        holder.bound = true;
        holder.modId = entry.modId;
        holder.modName.setText(entry.modName);
        holder.modIcon.setImageResource(iconForMod(entry.modId));
        boolean hasSettings = settingsListener != null && hasSettings(entry.modId);
        holder.modSettingsButton.setVisibility(hasSettings ? View.VISIBLE : View.GONE);
        holder.modSettingsButton.setContentDescription("Settings for " + entry.modName);
        holder.modSettingsButton.setOnClickListener(hasSettings
                ? v -> settingsListener.onModSettings(entry.modId) : null);

        holder.enabled = modManager != null && modManager.isModAdded(entry.modId);
        updateToggleButton(holder, holder.enabled);

        // Keep card tapping as an alternative to the single action button.
        holder.itemView.setOnClickListener(v -> toggleMod(holder));
        holder.modToggleButton.setOnClickListener(v -> toggleMod(holder));
        // An entrance is a one-shot event for this adapter, not a new animation
        // every time a recycled holder is bound while scrolling.
        if (entranceAnimationsEnabled && animatedModIds.add(entry.modId)) {
            animateCardEntrance(holder.itemView, position);
        }
    }

    public void setEntranceAnimationsEnabled(boolean enabled) {
        entranceAnimationsEnabled = enabled;
        if (!enabled) {
            // A settings transition must leave an already visible grid still,
            // even if its first entrance animation had not finished yet.
            for (ViewHolder holder : boundHolders) {
                holder.itemView.animate().cancel();
                holder.itemView.setAlpha(1f);
                holder.itemView.setTranslationY(0f);
            }
        }
    }

    @Override
    public void onViewRecycled(@NonNull ViewHolder holder) {
        boundHolders.remove(holder);
        holder.itemView.animate().cancel();
        holder.modToggleButton.animate().cancel();
        resetCardAnimation(holder);
        holder.bound = false;
        holder.modId = null;
        holder.modToggleButton.setOnClickListener(null);
        holder.modSettingsButton.setOnClickListener(null);
        holder.itemView.setOnClickListener(null);
        super.onViewRecycled(holder);
    }

    private void toggleMod(ViewHolder holder) {
        boolean enabled = !holder.enabled;
        holder.enabled = enabled;
        updateToggleButton(holder, enabled);
        animateToggle(holder);
        if (toggleListener != null) {
            toggleListener.onModToggle(holder.modId, enabled);
        }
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
        view.setTranslationY(dp(view, 8));
        view.animate()
                .alpha(1f)
                .translationY(0f)
                .setStartDelay(Math.min(position, 8) * 30L)
                .setDuration(slideInDuration())
                .setInterpolator(EASE_OUT)
                .start();
    }

    private int slideInDuration() {
        if (modManager == null) return 220;
        return Math.max(80, Math.min(500, modManager.getModMenuSlideInDuration()));
    }

    private void animateToggle(ViewHolder holder) {
        // Do not rebind the adapter after a toggle. Rebinding cancels this
        // animator and makes the Enable/Disable feedback look instantaneous.
        holder.itemView.animate().cancel();
        holder.itemView.setAlpha(1f);
        holder.itemView.setTranslationY(0f);

        View button = holder.modToggleButton;
        button.animate().cancel();
        button.setAlpha(0.55f);
        button.setTranslationY(dp(button, 2));
        button.setScaleX(0.9f);
        button.setScaleY(0.9f);
        button.animate()
                .alpha(1f)
                .translationY(0f)
                .scaleX(1f)
                .scaleY(1f)
                .setStartDelay(0)
                .setDuration(TOGGLE_ANIMATION_DURATION)
                .setInterpolator(EASE_OUT)
                .start();
    }

    private void resetCardAnimation(ViewHolder holder) {
        holder.itemView.setAlpha(1f);
        holder.itemView.setTranslationY(0f);
        holder.itemView.setScaleX(1f);
        holder.itemView.setScaleY(1f);
        holder.modToggleButton.setAlpha(1f);
        holder.modToggleButton.setTranslationY(0f);
        holder.modToggleButton.setScaleX(1f);
        holder.modToggleButton.setScaleY(1f);
    }

    private void updateToggleButton(ViewHolder holder, boolean enabled) {
        holder.modToggleButton.setText(enabled ? "Disable" : "Enable");
        holder.modToggleButton.setContentDescription(
                (enabled ? "Disable " : "Enable ") + holder.modName.getText());
        GradientDrawable background = new GradientDrawable();
        background.setColor(enabled ? SELECTED_COLOR : TEXT_PRIMARY);
        background.setCornerRadius(dp(holder.itemView, 10));
        holder.modToggleButton.setBackground(background);
        holder.modToggleButton.setBackgroundTintList(null);
        holder.modToggleButton.setStateListAnimator(null);
        holder.modToggleButton.setTextColor(enabled ? TEXT_PRIMARY : CARD_COLOR);
    }

    private int withAlpha(int color, float factor) {
        int alpha = Math.round(Color.alpha(color) * factor);
        return Color.argb(alpha, Color.red(color), Color.green(color), Color.blue(color));
    }

    private int dp(View view, int value) {
        return Math.round(value * view.getResources().getDisplayMetrics().density);
    }

    private boolean hasSettings(String modId) {
        return ModIds.hasModuleSettings(modId);
    }

    private int iconForMod(String modId) {
        if (ModIds.isUnViableTweaks(modId)) return R.drawable.ic_utility;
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
            case ModIds.DEBUG_MENU:
                return R.drawable.ic_utility;
            case ModIds.CPS_DISPLAY:
                return R.drawable.ic_cps;
            case ModIds.ARMOR_HUD:
                return R.drawable.ic_armor_hud;
            case ModIds.THIRD_PERSON_NAMETAG:
                return R.drawable.ic_nametag;
            case ModIds.MOTION_BLUR:
                return R.drawable.ic_motion_blur;
            case ModIds.NO_FOG:
                return R.drawable.ic_no_fog;
            case ModIds.FULLBRIGHT:
                return R.drawable.ic_fullbright;
            case ModIds.FORCE_GLOBAL_RP:
            case ModIds.DISABLE_VSYNC:
            case ModIds.INGAME_PACK_SWITCHER:
                return R.drawable.ic_utility;
            case ModIds.KEYSTROKES:
                return R.drawable.ic_keystrokes;
            case ModIds.SKIN_LAYERS:
                return R.drawable.ic_palette;
            case ModIds.FREELOOK:
                return R.drawable.ic_freelook;
            case ModIds.HANDEDNESS:
                return R.drawable.ic_handedness;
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
        final ImageButton modSettingsButton;
        final TextView modName;
        final Button modToggleButton;
        String modId;
        boolean enabled;
        boolean bound;

        ViewHolder(View view) {
            super(view);
            modIcon = view.findViewById(R.id.mod_icon);
            modSettingsButton = view.findViewById(R.id.mod_settings_button);
            modName = view.findViewById(R.id.mod_name);
            modToggleButton = view.findViewById(R.id.mod_toggle_button);
            modToggleButton.setBackgroundTintList(null);
            modToggleButton.setStateListAnimator(null);
            modToggleButton.setAllCaps(false);
        }
    }
}
