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
import android.view.animation.AccelerateInterpolator;
import android.view.animation.DecelerateInterpolator;
import android.view.animation.OvershootInterpolator;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.ImageButton;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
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
    private FrameLayout categoryContent;
    private LinearLayout categoryTabs;
    private LinearLayout modPageContainer;
    private LinearLayout visualSettingsContainer;
    private RecyclerView modGrid;
    private GridLayoutManager gridLayoutManager;
    private ModMenuAdapter modAdapter;
    private ScrollView worldEditScroll;
    private LinearLayout worldEditContainer;
    private TextView worldEditStatus;
    private int page = 1;
    private int panelOpacity = 100;
    private int cardOpacity = 100;
    private int tabAnimationGeneration;
    private boolean hasAnimated;
    private boolean isClosing;
    private boolean tabTransitionRunning;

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

    private GradientDrawable cardShape(int radius) {
        return shape(withAlpha(CARD_COLOR, cardOpacity / 100f), radius);
    }

    private void applyPanelBackground() {
        if (panel != null) {
            panel.setBackground(shape(withAlpha(PANEL_COLOR, panelOpacity / 100f), dp(20)));
        }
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
        isClosing = false;
        hasAnimated = false;
        tabTransitionRunning = false;
        tabAnimationGeneration++;

        InbuiltOverlayManager manager = InbuiltOverlayManager.getInstance();
        if (manager != null) manager.hideForModMenu();
        InbuiltModManager modManager = InbuiltModManager.getInstance(activity);
        panelOpacity = Math.max(20, Math.min(100, modManager.getModMenuPanelOpacity()));
        cardOpacity = Math.max(20, Math.min(100, modManager.getModMenuCardOpacity()));

        dialog = new Dialog(activity) {
            @Override
            public void onBackPressed() {
                ModMenuDialog.this.hide();
            }
        };
        dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);
        dialog.setOnDismissListener(d -> {
            isClosing = false;
            tabTransitionRunning = false;
            tabAnimationGeneration++;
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
        applyPanelBackground();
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
        categoryContent = panel.findViewById(R.id.category_content);
        categoryTabs = panel.findViewById(R.id.category_tabs);
        modPageContainer = panel.findViewById(R.id.mod_page_container);
        visualSettingsContainer = panel.findViewById(R.id.visual_settings_container);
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

        // Keep the height unchanged, but avoid a near-full-width desktop-style panel.
        int preferredWidth = Math.min(Math.round(width * 0.84f), Math.max(1, dp(720)));
        int minimumWidth = Math.min(availableWidth, Math.max(1, dp(300)));
        int panelWidth = Math.max(minimumWidth, Math.min(availableWidth, preferredWidth));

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
                    - panel.getPaddingLeft() - panel.getPaddingRight()
                    - modGrid.getPaddingLeft() - modGrid.getPaddingRight();
        }
        if (available <= 0) available = modGrid.getWidth();
        if (available <= 0) available = dp(320);
        int columns = Math.max(2, Math.min(4, available / Math.max(1, dp(170))));
        if (columns != gridLayoutManager.getSpanCount()) {
            gridLayoutManager.setSpanCount(columns);
        }
    }

    private void maybeAnimateOpen() {
        if (hasAnimated || isClosing || panel == null || !isShowing()) return;
        hasAnimated = true;
        float distance = panel.getHeight() > 0 ? panel.getHeight() * 0.35f : dp(80);
        panel.setAlpha(0f);
        panel.setTranslationY(distance);
        panel.animate()
                .alpha(1f)
                .translationY(0f)
                .setStartDelay(0)
                .setDuration(320)
                .setInterpolator(new DecelerateInterpolator())
                .start();

        if (categoryContent != null && !tabTransitionRunning) {
            categoryContent.animate().cancel();
            categoryContent.setTranslationX(0f);
            categoryContent.setAlpha(0f);
            categoryContent.setTranslationY(dp(16));
            categoryContent.animate()
                    .alpha(1f)
                    .translationY(0f)
                    .setStartDelay(80)
                    .setDuration(260)
                    .setInterpolator(new DecelerateInterpolator())
                    .start();
        }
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
                    int direction = index > page ? 1 : -1;
                    page = index;
                    buildCategoryTabs();
                    animateTabChange(direction);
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

            if (selected) {
                tab.setScaleX(0.9f);
                tab.setScaleY(0.9f);
                tab.setAlpha(0.65f);
                tab.animate()
                        .scaleX(1f)
                        .scaleY(1f)
                        .alpha(1f)
                        .setStartDelay(40)
                        .setDuration(180)
                        .setInterpolator(new OvershootInterpolator(1.2f))
                        .start();
            }
        }
    }

    private void animateTabChange(final int direction) {
        if (categoryContent == null) {
            tabTransitionRunning = false;
            render();
            return;
        }
        final int generation = ++tabAnimationGeneration;
        tabTransitionRunning = true;
        categoryContent.animate().cancel();
        categoryContent.setTranslationY(0f);
        float width = categoryContent.getWidth() > 0 ? categoryContent.getWidth() : dp(320);
        categoryContent.animate()
                .translationX(-direction * width)
                .alpha(0f)
                .setStartDelay(0)
                .setDuration(150)
                .setInterpolator(new AccelerateInterpolator())
                .withEndAction(() -> {
                    if (generation != tabAnimationGeneration || !isShowing()) return;
                    render();
                    categoryContent.setTranslationY(0f);
                    categoryContent.setTranslationX(direction * width);
                    categoryContent.setAlpha(0f);
                    categoryContent.animate()
                            .translationX(0f)
                            .alpha(1f)
                            .setStartDelay(0)
                            .setDuration(240)
                            .setInterpolator(new DecelerateInterpolator())
                            .withEndAction(() -> {
                                if (generation == tabAnimationGeneration) {
                                    tabTransitionRunning = false;
                                }
                            })
                            .start();
                })
                .start();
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
        modPageContainer.setVisibility(View.VISIBLE);
        modGrid.setVisibility(View.VISIBLE);
        worldEditScroll.setVisibility(View.GONE);

        List<ModMenuAdapter.ModEntry> entries = new ArrayList<>();
        for (String modId : getModIdsForPage(page)) {
            entries.add(new ModMenuAdapter.ModEntry(modId, getModLabel(modId)));
        }
        modAdapter = new ModMenuAdapter(entries,
                InbuiltModManager.getInstance(activity), this::onModToggleChanged);
        modAdapter.setCardOpacity(cardOpacity);
        modGrid.setAdapter(modAdapter);
        modGrid.scrollToPosition(0);

        visualSettingsContainer.removeAllViews();
        if (page == 3) {
            visualSettingsContainer.setVisibility(View.VISIBLE);
            buildVisualSettings();
        } else {
            visualSettingsContainer.setVisibility(View.GONE);
        }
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
        modPageContainer.setVisibility(View.GONE);
        worldEditScroll.setVisibility(View.VISIBLE);
        worldEditContainer.removeAllViews();

        LinearLayout header = new LinearLayout(activity);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.CENTER_VERTICAL);
        header.setPadding(dp(14), dp(12), dp(14), dp(12));
        header.setBackground(cardShape(dp(12)));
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
            animateWorldEditRefresh();
        });
        header.setOnClickListener(v -> toggle.toggle());
        worldEditContainer.addView(header, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        TextView status = text("", 13);
        status.setTextColor(TEXT_SECONDARY);
        status.setPadding(dp(14), dp(12), dp(14), dp(12));
        status.setBackground(cardShape(dp(12)));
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
            control.setBackground(cardShape(dp(12)));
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

    private void animateWorldEditRefresh() {
        if (worldEditContainer == null) return;
        worldEditContainer.animate().cancel();
        worldEditContainer.setAlpha(0.35f);
        worldEditContainer.setTranslationY(dp(8));
        worldEditContainer.animate()
                .alpha(1f)
                .translationY(0f)
                .setStartDelay(0)
                .setDuration(220)
                .setInterpolator(new DecelerateInterpolator())
                .start();
    }

    private void buildVisualSettings() {
        TextView title = text("Background opacity", 14);
        title.setTextColor(TEXT_SECONDARY);
        title.setPadding(dp(4), dp(2), dp(4), dp(6));
        visualSettingsContainer.addView(title, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        addOpacitySlider("Menu background", panelOpacity, true);
        addOpacitySlider("Mod cards", cardOpacity, false);
    }

    private void addOpacitySlider(String label, int initialValue, boolean panelBackground) {
        LinearLayout row = new LinearLayout(activity);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(dp(10), dp(4), dp(10), dp(4));
        row.setBackground(cardShape(dp(10)));

        TextView labelView = text(label, 11);
        labelView.setTextColor(TEXT_SECONDARY);
        labelView.setMaxLines(2);
        row.addView(labelView, new LinearLayout.LayoutParams(
                dp(100), ViewGroup.LayoutParams.WRAP_CONTENT));

        SeekBar seekBar = new SeekBar(activity);
        seekBar.setMin(20);
        seekBar.setMax(100);
        seekBar.setProgress(initialValue);
        seekBar.setMinHeight(dp(48));
        seekBar.setThumbTintList(ColorStateList.valueOf(TEXT_PRIMARY));
        seekBar.setProgressTintList(ColorStateList.valueOf(TEXT_SECONDARY));
        seekBar.setContentDescription(label + " opacity");
        row.addView(seekBar, new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));

        TextView percent = text(initialValue + "%", 11);
        percent.setGravity(Gravity.CENTER);
        row.addView(percent, new LinearLayout.LayoutParams(
                dp(40), ViewGroup.LayoutParams.WRAP_CONTENT));

        seekBar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar bar, int progress, boolean fromUser) {
                percent.setText(progress + "%");
                if (panelBackground) {
                    panelOpacity = progress;
                    applyPanelBackground();
                } else {
                    cardOpacity = progress;
                    if (modAdapter != null) modAdapter.setCardOpacity(progress);
                }
            }

            @Override
            public void onStartTrackingTouch(SeekBar bar) {
                bar.animate().alpha(0.65f).setDuration(100).start();
            }

            @Override
            public void onStopTrackingTouch(SeekBar bar) {
                bar.animate().alpha(1f).setDuration(140).start();
                InbuiltModManager manager = InbuiltModManager.getInstance(activity);
                if (panelBackground) {
                    manager.setModMenuPanelOpacity(panelOpacity);
                } else {
                    manager.setModMenuCardOpacity(cardOpacity);
                }
            }
        });

        LinearLayout.LayoutParams rowParams = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        rowParams.setMargins(0, 0, 0, dp(6));
        visualSettingsContainer.addView(row, rowParams);
        row.setAlpha(0f);
        row.setTranslationX(dp(12));
        row.animate()
                .alpha(1f)
                .translationX(0f)
                .setStartDelay(panelBackground ? 60 : 120)
                .setDuration(200)
                .setInterpolator(new DecelerateInterpolator())
                .start();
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
        if (!isShowing() || isClosing) return;
        if (panel == null) {
            dialog.dismiss();
            return;
        }

        isClosing = true;
        tabTransitionRunning = false;
        tabAnimationGeneration++;
        if (categoryContent != null) categoryContent.animate().cancel();
        panel.animate().cancel();
        final Dialog closingDialog = dialog;
        float distance = panel.getHeight() > 0 ? panel.getHeight() * 0.35f : dp(80);
        panel.animate()
                .alpha(0f)
                .translationY(distance)
                .setStartDelay(0)
                .setDuration(220)
                .setInterpolator(new AccelerateInterpolator())
                .withEndAction(() -> {
                    if (closingDialog.isShowing()) closingDialog.dismiss();
                })
                .start();
    }
}
