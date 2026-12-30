package com.origin.launcher.dialogs;

import android.app.Activity;
import android.app.Dialog;
import android.content.res.ColorStateList;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.GradientDrawable;
import android.view.Gravity;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowManager;
import android.view.animation.DecelerateInterpolator;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.ImageButton;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;
import android.widget.Toast;

import androidx.recyclerview.widget.GridLayoutManager;
import androidx.recyclerview.widget.RecyclerView;

import com.origin.launcher.Adapter.ModMenuAdapter;
import com.origin.launcher.Launcher.inbuilt.manager.InbuiltModManager;
import com.origin.launcher.Launcher.inbuilt.model.ModIds;
import com.origin.launcher.Launcher.inbuilt.overlay.InbuiltOverlayManager;
import com.origin.launcher.R;

import java.util.ArrayList;
import java.util.List;

/** The single, adaptive in-game mod menu. */
public class ModMenuDialog {
    private static final String[] PAGES = {"Combat", "Motion", "World", "Visual", "Misc"};
    private static final int[] ICONS = {R.drawable.ic_menu_combat, R.drawable.ic_menu_motion,
            R.drawable.ic_menu_world, R.drawable.ic_menu_visual, R.drawable.ic_menu_misc};

    // These are the existing menu colors, rather than the reference image's palette.
    private static final int PANEL_COLOR = 0xff201f25;
    private static final int CARD_COLOR = 0xff131217;
    private static final int SELECTED_COLOR = 0xff474354;
    private static final int TEXT_PRIMARY = 0xffe8e6ef;
    private static final int TEXT_SECONDARY = 0xff9895a4;

    private final Activity activity;
    private Dialog dialog;
    private LinearLayout panel;
    private LinearLayout categoryTabs;
    private RecyclerView modGrid;
    private GridLayoutManager gridLayoutManager;
    private ScrollView worldEditScroll;
    private LinearLayout worldEditContainer;
    private TextView worldEditStatus;
    private int page = 1;
    private boolean hasAnimated;

    private final Runnable worldEditStatusUpdater = new Runnable() {
        @Override
        public void run() {
            TextView status = worldEditStatus;
            if (status == null || !status.isAttachedToWindow()) return;
            status.setText(WorldEdit.active() ? WorldEdit.status()
                    : "Select two points with a wooden axe.");
            status.postDelayed(this, 500);
        }
    };

    public ModMenuDialog(Activity activity) {
        this.activity = activity;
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

    private TextView text(String value, float sizeSp) {
        TextView label = new TextView(activity);
        label.setText(value);
        label.setGravity(Gravity.CENTER_VERTICAL);
        label.setTextColor(TEXT_PRIMARY);
        label.setTextSize(sizeSp);
        label.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL));
        return label;
    }

    public void show() {
        if (isShowing()) return;
        InbuiltOverlayManager manager = InbuiltOverlayManager.getInstance();
        if (manager != null) manager.hideForModMenu();

        dialog = new Dialog(activity);
        dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);
        dialog.setOnDismissListener(d -> {
            stopWorldEditStatusUpdates();
            InbuiltOverlayManager m = InbuiltOverlayManager.getInstance();
            if (m != null) m.showAfterModMenu();
        });

        FrameLayout root = new FrameLayout(activity);
        root.setOnClickListener(v -> hide());
        dialog.setContentView(root);
        Window window = dialog.getWindow();
        if (window != null) {
            window.setBackgroundDrawable(new ColorDrawable(Color.TRANSPARENT));
            window.clearFlags(WindowManager.LayoutParams.FLAG_DIM_BEHIND);
            window.getDecorView().setSystemUiVisibility(
                    activity.getWindow().getDecorView().getSystemUiVisibility());
            window.setLayout(ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.MATCH_PARENT);
        }

        panel = (LinearLayout) LayoutInflater.from(activity)
                .inflate(R.layout.dialog_mod_menu, root, false);
        panel.setBackground(shape(PANEL_COLOR, dp(20)));
        // The panel consumes clicks; only the transparent area outside it dismisses.
        panel.setOnClickListener(v -> { });
        root.addView(panel, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        bindViews();
        root.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> {
            if (r - l == or - ol && b - t == ob - ot) return;
            updatePanelSize(r - l, b - t);
            updateGridColumns();
            maybeAnimateOpen();
        });
        updatePanelSize(activity.getResources().getDisplayMetrics().widthPixels,
                activity.getResources().getDisplayMetrics().heightPixels);
        dialog.show();
        panel.post(this::maybeAnimateOpen);
    }

    private void bindViews() {
        categoryTabs = panel.findViewById(R.id.category_tabs);
        modGrid = panel.findViewById(R.id.mod_grid);
        worldEditScroll = panel.findViewById(R.id.world_edit_scroll);
        worldEditContainer = panel.findViewById(R.id.world_edit_container);
        ImageButton closeButton = panel.findViewById(R.id.btn_close);
        closeButton.setOnClickListener(v -> hide());

        gridLayoutManager = new GridLayoutManager(activity, 2);
        modGrid.setLayoutManager(gridLayoutManager);
        modGrid.setHasFixedSize(false);

        buildCategoryTabs();
        render();
    }

    private void updatePanelSize(int width, int height) {
        if (panel == null || width <= 0 || height <= 0) return;
        int horizontalMargin = Math.max(dp(8), Math.round(width * 0.04f));
        int verticalMargin = Math.max(dp(8), Math.round(height * 0.05f));
        int availableWidth = Math.max(1, width - horizontalMargin * 2);
        int availableHeight = Math.max(1, height - verticalMargin * 2);
        int panelWidth = Math.min(availableWidth, dp(1100));

        FrameLayout.LayoutParams params = (FrameLayout.LayoutParams) panel.getLayoutParams();
        params.width = panelWidth;
        params.height = availableHeight;
        params.gravity = Gravity.CENTER;
        panel.setLayoutParams(params);
    }

    private void updateGridColumns() {
        if (gridLayoutManager == null || modGrid == null) return;
        int available = 0;
        if (panel != null && panel.getLayoutParams() != null
                && panel.getLayoutParams().width > 0) {
            // Use the pending layout width too; getWidth() still contains the old size
            // while a rotation/layout change is being dispatched.
            available = panel.getLayoutParams().width
                    - panel.getPaddingLeft() - panel.getPaddingRight();
        }
        if (available <= 0) available = modGrid.getWidth();
        if (available <= 0) available = dp(320);
        int columns = Math.max(2, Math.min(4, available / Math.max(1, dp(170))));
        if (columns != gridLayoutManager.getSpanCount()) {
            gridLayoutManager.setSpanCount(columns);
        }
    }

    private void maybeAnimateOpen() {
        if (hasAnimated || panel == null || !isShowing()) return;
        hasAnimated = true;
        panel.setAlpha(0f);
        panel.setTranslationY(dp(12));
        panel.animate()
                .alpha(1f)
                .translationY(0f)
                .setDuration(200)
                .setInterpolator(new DecelerateInterpolator())
                .start();
    }

    private void buildCategoryTabs() {
        categoryTabs.removeAllViews();
        for (int i = 0; i < PAGES.length; i++) {
            final int index = i;
            boolean selected = i == page;
            LinearLayout tab = new LinearLayout(activity);
            tab.setOrientation(LinearLayout.HORIZONTAL);
            tab.setGravity(Gravity.CENTER);
            tab.setContentDescription(PAGES[i]);
            tab.setClickable(true);
            tab.setFocusable(true);
            tab.setMinimumHeight(dp(48));
            int horizontalPadding = dp(10);
            tab.setPadding(horizontalPadding, dp(8), horizontalPadding, dp(8));
            tab.setBackground(shape(selected ? SELECTED_COLOR : CARD_COLOR, dp(12)));
            tab.setOnClickListener(v -> {
                if (page != index) {
                    page = index;
                    buildCategoryTabs();
                    render();
                }
            });

            ImageView icon = new ImageView(activity);
            icon.setImageResource(ICONS[i]);
            icon.setScaleType(ImageView.ScaleType.CENTER_INSIDE);
            icon.setAlpha(selected ? 1f : 0.65f);
            LinearLayout.LayoutParams iconParams = new LinearLayout.LayoutParams(dp(22), dp(22));
            iconParams.setMargins(0, 0, dp(6), 0);
            tab.addView(icon, iconParams);

            TextView label = text(PAGES[i], selected ? 14 : 13);
            label.setGravity(Gravity.CENTER);
            label.setTextColor(selected ? TEXT_PRIMARY : TEXT_SECONDARY);
            tab.addView(label, new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));

            LinearLayout.LayoutParams tabParams = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            if (i < PAGES.length - 1) tabParams.rightMargin = dp(6);
            categoryTabs.addView(tab, tabParams);
        }
    }

    private void render() {
        if (page == 2 && activity instanceof com.mojang.minecraftpe.MainActivity game
                && game.usesModernGameRuntime()) {
            renderWorldEdit();
        } else {
            renderModGrid();
        }
    }

    private void renderModGrid() {
        stopWorldEditStatusUpdates();
        worldEditScroll.setVisibility(View.GONE);
        modGrid.setVisibility(View.VISIBLE);

        List<ModMenuAdapter.ModEntry> entries = new ArrayList<>();
        for (String modId : getModIdsForPage(page)) {
            entries.add(new ModMenuAdapter.ModEntry(modId, getModLabel(modId)));
        }
        modGrid.setAdapter(new ModMenuAdapter(entries,
                InbuiltModManager.getInstance(activity), this::onModToggleChanged));
        modGrid.scrollToPosition(0);
        updateGridColumns();
    }

    private void onModToggleChanged(String modId, boolean checked) {
        InbuiltModManager modManager = InbuiltModManager.getInstance(activity);
        InbuiltOverlayManager manager = InbuiltOverlayManager.getInstance();
        if (manager != null && modManager.isModAdded(modId) != checked) {
            // Use the manager path so native-mod compatibility and overlay updates stay intact.
            manager.toggleMod(modId);
        } else if (checked) {
            modManager.addMod(modId);
            modManager.applyAllPatches(activity);
        } else {
            modManager.removeMod(modId);
            modManager.applyAllPatches(activity);
        }
    }

    private String[] getModIdsForPage(int tabPage) {
        switch (tabPage) {
            case 0: // Combat
                return new String[]{ModIds.QUICK_DROP, ModIds.CPS_DISPLAY};
            case 1: // Motion
                return new String[]{ModIds.AUTO_SPRINT, ModIds.ZOOM,
                        ModIds.CAMERA_PERSPECTIVE, ModIds.FREELOOK};
            case 2: // World fallback when not on the modern runtime
                return new String[]{ModIds.QUICK_DROP, ModIds.CAMERA_PERSPECTIVE};
            case 3: // Visual
                return new String[]{ModIds.FPS_DISPLAY, ModIds.TOGGLE_HUD,
                        ModIds.THIRD_PERSON_NAMETAG, ModIds.MOTION_BLUR, ModIds.SKIN_LAYERS};
            case 4: // Misc
            default:
                return new String[]{ModIds.HOTBAR_ONE, ModIds.HOTBAR_TWO, ModIds.HOTBAR_THREE,
                        ModIds.HOTBAR_FOUR, ModIds.HOTBAR_FIVE, ModIds.HOTBAR_SIX,
                        ModIds.HOTBAR_SEVEN, ModIds.HOTBAR_EIGHT, ModIds.HOTBAR_NINE};
        }
    }

    private String getModLabel(String modId) {
        switch (modId) {
            case ModIds.QUICK_DROP:
                return activity.getString(R.string.inbuilt_mod_quick_drop);
            case ModIds.CPS_DISPLAY:
                return activity.getString(R.string.inbuilt_mod_cps_display);
            case ModIds.AUTO_SPRINT:
                return activity.getString(R.string.inbuilt_mod_autosprint);
            case ModIds.ZOOM:
                return activity.getString(R.string.inbuilt_mod_zoom);
            case ModIds.CAMERA_PERSPECTIVE:
                return activity.getString(R.string.inbuilt_mod_camera);
            case ModIds.FPS_DISPLAY:
                return activity.getString(R.string.inbuilt_mod_fps_display);
            case ModIds.TOGGLE_HUD:
                return activity.getString(R.string.inbuilt_mod_hud);
            case ModIds.THIRD_PERSON_NAMETAG:
                return activity.getString(R.string.inbuilt_mod_nametag);
            case ModIds.MOTION_BLUR:
                return activity.getString(R.string.inbuilt_mod_motion_blur);
            case ModIds.SKIN_LAYERS:
                return activity.getString(R.string.inbuilt_mod_skin_layers);
            case ModIds.FREELOOK:
                return activity.getString(R.string.inbuilt_mod_freelook);
            case ModIds.HOTBAR_ONE:
                return activity.getString(R.string.inbuilt_mod_hotbarone);
            case ModIds.HOTBAR_TWO:
                return activity.getString(R.string.inbuilt_mod_hotbartwo);
            case ModIds.HOTBAR_THREE:
                return activity.getString(R.string.inbuilt_mod_hotbarthree);
            case ModIds.HOTBAR_FOUR:
                return activity.getString(R.string.inbuilt_mod_hotbarfour);
            case ModIds.HOTBAR_FIVE:
                return activity.getString(R.string.inbuilt_mod_hotbarfive);
            case ModIds.HOTBAR_SIX:
                return activity.getString(R.string.inbuilt_mod_hotbarsix);
            case ModIds.HOTBAR_SEVEN:
                return activity.getString(R.string.inbuilt_mod_hotbarseven);
            case ModIds.HOTBAR_EIGHT:
                return activity.getString(R.string.inbuilt_mod_hotbareight);
            case ModIds.HOTBAR_NINE:
                return activity.getString(R.string.inbuilt_mod_hotbarnine);
            default:
                return modId;
        }
    }

    private void renderWorldEdit() {
        stopWorldEditStatusUpdates();
        modGrid.setVisibility(View.GONE);
        worldEditScroll.setVisibility(View.VISIBLE);
        worldEditContainer.removeAllViews();

        LinearLayout header = new LinearLayout(activity);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.CENTER_VERTICAL);
        header.setPadding(dp(14), dp(12), dp(14), dp(12));
        header.setBackground(shape(CARD_COLOR, dp(12)));
        header.setClickable(true);

        TextView title = text("WorldEdit", 18);
        header.addView(title, new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));

        Switch toggle = new Switch(activity);
        toggle.setContentDescription("WorldEdit");
        boolean active = WorldEdit.active();
        toggle.setChecked(active);
        applySwitchTheme(toggle, active);
        header.addView(toggle, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        toggle.setOnCheckedChangeListener((button, checked) -> {
            if (checked) {
                boolean ready;
                try {
                    ready = WorldEdit.start(activity);
                } catch (LinkageError error) {
                    ready = false;
                }
                if (!ready) {
                    Toast.makeText(activity, "Unable to hook this Minecraft build.", 0).show();
                }
            } else {
                WorldEdit.stop();
            }
            InbuiltOverlayManager manager = InbuiltOverlayManager.getInstance();
            if (manager != null) manager.showEnabledOverlays();
            render();
        });
        header.setOnClickListener(v -> toggle.toggle());
        worldEditContainer.addView(header, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        TextView status = text("", 13);
        status.setTextColor(TEXT_SECONDARY);
        status.setPadding(dp(14), dp(12), dp(14), dp(12));
        status.setBackground(shape(CARD_COLOR, dp(12)));
        status.setMinHeight(dp(48));
        worldEditStatus = status;
        worldEditContainer.addView(status, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        status.post(worldEditStatusUpdater);

        String[] actions = {"Fill with held block", "Delete selection", "Undo"};
        for (int i = 0; i < actions.length; i++) {
            final int action = i + 1;
            Button control = new Button(activity);
            control.setText(actions[i]);
            control.setTextColor(TEXT_PRIMARY);
            control.setTextSize(14);
            control.setAllCaps(false);
            control.setPadding(dp(14), dp(10), dp(14), dp(10));
            control.setMinHeight(dp(48));
            control.setBackground(shape(CARD_COLOR, dp(12)));
            control.setBackgroundTintList(null);
            control.setStateListAnimator(null);
            control.setEnabled(WorldEdit.active());
            control.setAlpha(WorldEdit.active() ? 1f : 0.55f);
            control.setOnClickListener(v -> WorldEdit.action(action));
            LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            params.setMargins(0, dp(8), 0, 0);
            worldEditContainer.addView(control, params);
        }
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

    private void stopWorldEditStatusUpdates() {
        if (worldEditStatus != null) {
            worldEditStatus.removeCallbacks(worldEditStatusUpdater);
            worldEditStatus = null;
        }
    }

    public boolean isShowing() {
        return dialog != null && dialog.isShowing();
    }

    public void hide() {
        if (isShowing()) dialog.dismiss();
    }
}
