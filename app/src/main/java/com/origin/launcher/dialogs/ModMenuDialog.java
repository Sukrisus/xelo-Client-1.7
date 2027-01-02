package com.origin.launcher.dialogs;

import android.app.Activity;
import android.app.Dialog;
import android.content.res.ColorStateList;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.GradientDrawable;
import android.os.SystemClock;
import android.util.Log;
import android.view.Gravity;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewConfiguration;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowManager;
import android.view.animation.PathInterpolator;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.ImageButton;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.TextView;
import android.widget.Toast;

import androidx.core.content.res.ResourcesCompat;
import androidx.recyclerview.widget.GridLayoutManager;
import androidx.recyclerview.widget.RecyclerView;

import com.google.android.material.materialswitch.MaterialSwitch;
import com.origin.launcher.Adapter.ModMenuAdapter;
import com.origin.launcher.Launcher.inbuilt.manager.InbuiltModManager;
import com.origin.launcher.Launcher.inbuilt.model.ModIds;
import com.origin.launcher.Launcher.inbuilt.overlay.InbuiltOverlayManager;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.ModMenuBlurMod;
import com.origin.launcher.manager.ThemeManager;
import com.origin.launcher.R;

import java.util.ArrayList;
import java.util.List;

/** The single, adaptive in-game mod menu. */
public class ModMenuDialog {
    private static final String TAG = "ModMenuDialog";
    private static final String[] PAGES = {"Combat", "Motion", "Visual", "Misc", "Settings"};
    private static final int[] ICONS = {R.drawable.ic_menu_combat, R.drawable.ic_menu_motion,
            R.drawable.ic_menu_visual, R.drawable.ic_menu_misc, R.drawable.ic_settings};
    private static final int SETTINGS_PAGE = 4;

    private static final int DEFAULT_SLIDE_IN_DURATION = 220;
    private static final int DEFAULT_SLIDE_OUT_DURATION = 180;
    private static final int MIN_SLIDE_DURATION = 80;
    private static final int MAX_SLIDE_DURATION = 500;
    private static final PathInterpolator EASE_OUT =
            new PathInterpolator(0.16f, 1f, 0.3f, 1f);
    private static final PathInterpolator EASE_IN =
            new PathInterpolator(0.55f, 0f, 1f, 0.45f);

    private static final int OPACITY_PANEL = 0;
    private static final int OPACITY_CARD = 1;
    private static final int OPACITY_TAB = 2;

    private static final int PANEL_COLOR = 0xff201f25;
    private static final int CARD_COLOR = 0xff131217;
    private static final int SELECTED_COLOR = 0xff474354;
    private static final int TEXT_PRIMARY = 0xffe8e6ef;
    private static final int TEXT_SECONDARY = 0xff9895a4;
    private static final int SOUND_SWITCH_OFF = 0xff757575;

    private final Activity activity;
    private Dialog dialog;
    private InbuiltModsCustomizeDialog customizeDialog;
    private LinearLayout panel;
    private FrameLayout categoryContent;
    private LinearLayout categoryTabs;
    private LinearLayout modPageContainer;
    private ScrollView moduleSettingsScroll;
    private LinearLayout moduleSettingsContainer;
    private View categoryScroll;
    private RecyclerView modGrid;
    private GridLayoutManager gridLayoutManager;
    private ModMenuAdapter modAdapter;
    private int gridPage = -1;
    private int page = 1;
    private int panelOpacity = 100;
    private int cardOpacity = 100;
    private int tabOpacity = 100;
    private int menuBlurAmount = 50;
    private int slideInDuration = DEFAULT_SLIDE_IN_DURATION;
    private int slideOutDuration = DEFAULT_SLIDE_OUT_DURATION;
    private int tabAnimationGeneration;
    private boolean hasAnimated;
    private boolean isClosing;
    private boolean isEditing;
    private boolean tabTransitionRunning;
    private boolean settingsTransitionRunning;
    private String settingsModId;
    private long lastEditTapTime;
    private ModMenuSound modMenuSound;

    public ModMenuDialog(Activity activity) {
        this.activity = activity;
    }

    public void playNormalClick() {
        if (modMenuSound != null) modMenuSound.playNormal();
    }

    private void playModToggle() {
        if (modMenuSound != null) modMenuSound.playEnable();
    }

    private void releaseModMenuSound() {
        if (modMenuSound != null) {
            modMenuSound.release();
            modMenuSound = null;
        }
    }

    private void finishModMenuSound() {
        if (modMenuSound != null) {
            modMenuSound.releaseAfterPlayback();
            modMenuSound = null;
        }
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

    private int clampAnimationDuration(int duration) {
        return Math.max(MIN_SLIDE_DURATION, Math.min(MAX_SLIDE_DURATION, duration));
    }

    private Typeface googleSans(int fontResource) {
        Typeface typeface = ResourcesCompat.getFont(activity, fontResource);
        if (typeface == null) {
            throw new IllegalStateException("Bundled Google Sans font could not be loaded");
        }
        return typeface;
    }

    private TextView text(String value, float sizeSp) {
        TextView label = new TextView(activity);
        label.setText(value);
        label.setGravity(Gravity.CENTER_VERTICAL);
        label.setTextColor(TEXT_PRIMARY);
        label.setTextSize(sizeSp);
        label.setTypeface(googleSans(R.font.google_sans_regular), Typeface.NORMAL);
        return label;
    }

    private TextView boldText(String value, float sizeSp) {
        TextView label = text(value, sizeSp);
        label.setTypeface(googleSans(R.font.google_sans_bold), Typeface.NORMAL);
        return label;
    }

    public void show() {
        if (isShowing() || isEditing) return;
        releaseModMenuSound();
        modMenuSound = new ModMenuSound(activity);
        isClosing = false;
        lastEditTapTime = 0;
        hasAnimated = false;
        tabTransitionRunning = false;
        settingsTransitionRunning = false;
        tabAnimationGeneration++;
        settingsModId = null;

        InbuiltModManager modManager = InbuiltModManager.getInstance(activity);
        modManager.reloadFromConfig();
        menuBlurAmount = modManager.getModMenuBlurAmount();
        modMenuSound.setEnableSoundEnabled(modManager.getModMenuEnableSoundEnabled());
        modMenuSound.setStartMenuSoundEnabled(modManager.getModMenuStartSoundEnabled());
        modMenuSound.setNormalClickSoundEnabled(modManager.getModMenuNormalSoundEnabled());
        modMenuSound.playStartMenu();
        InbuiltOverlayManager manager = InbuiltOverlayManager.getInstance();
        if (manager != null) manager.hideForModMenu();
        panelOpacity = Math.max(20, Math.min(100, modManager.getModMenuPanelOpacity()));
        cardOpacity = Math.max(20, Math.min(100, modManager.getModMenuCardOpacity()));
        tabOpacity = Math.max(20, Math.min(100, modManager.getModMenuTabOpacity()));
        slideInDuration = clampAnimationDuration(modManager.getModMenuSlideInDuration());
        slideOutDuration = clampAnimationDuration(modManager.getModMenuSlideOutDuration());

        dialog = new Dialog(activity) {
            @Override
            public void onBackPressed() {
                playNormalClick();
                if (settingsTransitionRunning) return;
                if (settingsModId != null) {
                    showModMenuPage();
                } else {
                    ModMenuDialog.this.hide();
                }
            }
        };
        dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);
        dialog.setOnDismissListener(d -> {
            finishModMenuSound();
            isClosing = false;
            tabTransitionRunning = false;
            settingsTransitionRunning = false;
            tabAnimationGeneration++;
            // Opening the editor dismisses this window without leaving gameplay.
            // Keep overlays hidden until the editor and mod menu are both closed.
            if (!isEditing) {
                InbuiltOverlayManager m = InbuiltOverlayManager.getInstance();
                if (m != null) m.showAfterModMenu();
            }
        });

        FrameLayout root = new FrameLayout(activity);
        root.setOnClickListener(v -> {
            playNormalClick();
            hide();
        });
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
        panel.setOnClickListener(v -> playNormalClick());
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
        categoryScroll = panel.findViewById(R.id.category_scroll);
        modPageContainer = panel.findViewById(R.id.mod_page_container);
        modGrid = panel.findViewById(R.id.mod_grid);
        moduleSettingsScroll = panel.findViewById(R.id.module_settings_scroll);
        moduleSettingsContainer = panel.findViewById(R.id.module_settings_container);
        ImageButton editButton = panel.findViewById(R.id.btn_edit);
        editButton.setOnClickListener(v -> {
            playNormalClick();
            long now = SystemClock.uptimeMillis();
            if (now - lastEditTapTime <= ViewConfiguration.getDoubleTapTimeout()) {
                lastEditTapTime = 0;
                openCustomizeEditor();
            } else {
                lastEditTapTime = now;
                Toast.makeText(activity, "Double tap to edit module positions",
                        Toast.LENGTH_SHORT).show();
            }
        });
        ImageButton closeButton = panel.findViewById(R.id.btn_close);
        closeButton.setOnClickListener(v -> {
            playNormalClick();
            hide();
        });

        gridLayoutManager = new GridLayoutManager(activity, 4);
        modGrid.setLayoutManager(gridLayoutManager);
        // Card heights and the viewport are fixed; changing the adapter should
        // not trigger a second layout pass underneath the open animation.
        modGrid.setHasFixedSize(true);
        modGrid.setOverScrollMode(View.OVER_SCROLL_NEVER);
        gridPage = -1;
        modAdapter = null;

        buildCategoryTabs();
        render();
    }

    private void openCustomizeEditor() {
        if (!isShowing() || isClosing || customizeDialog != null || settingsTransitionRunning) return;

        isEditing = true;
        tabTransitionRunning = false;
        settingsTransitionRunning = false;
        tabAnimationGeneration++;
        if (categoryContent != null) categoryContent.animate().cancel();
        if (panel != null) panel.animate().cancel();

        // Dismiss only the menu window. Its dismiss listener keeps modMenuOpen true,
        // so gameplay overlays stay hidden throughout the in-game editing session.
        if (dialog != null) dialog.dismiss();

        try {
            customizeDialog = new InbuiltModsCustomizeDialog(activity, false);
            customizeDialog.setOnDismissListener(d -> {
                customizeDialog = null;
                if (!isEditing || isClosing || activity.isFinishing() || activity.isDestroyed()) return;
                isEditing = false;
                // Done and Back both return to the same mod menu; Done has already saved.
                show();
            });
            customizeDialog.show();
        } catch (RuntimeException error) {
            Log.e(TAG, "Could not open customization editor", error);
            if (customizeDialog != null) {
                customizeDialog.setOnDismissListener(null);
                customizeDialog.dismiss();
                customizeDialog = null;
            }
            isEditing = false;
            if (!activity.isFinishing() && !activity.isDestroyed()) show();
            Toast.makeText(activity, "Could not open the customization editor",
                    Toast.LENGTH_LONG).show();
        }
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
        // Click-GUI style grids keep four modules per row instead of letting
        // the available width collapse to a much larger three-column layout.
        if (gridLayoutManager != null && gridLayoutManager.getSpanCount() != 4) {
            gridLayoutManager.setSpanCount(4);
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
                .setDuration(slideInDuration)
                .setInterpolator(EASE_OUT)
                .start();

        if (categoryContent != null && !tabTransitionRunning) {
            categoryContent.animate().cancel();
            categoryContent.setTranslationX(0f);
            categoryContent.setAlpha(0f);
            categoryContent.setTranslationY(dp(16));
            categoryContent.animate()
                    .alpha(1f)
                    .translationY(0f)
                    .setStartDelay(40)
                    .setDuration(slideInDuration)
                    .setInterpolator(EASE_OUT)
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
            int horizontalPadding = dp(8);
            tab.setPadding(horizontalPadding, dp(8), horizontalPadding, dp(8));
            tab.setOnClickListener(v -> {
                playNormalClick();
                if (settingsTransitionRunning || tabTransitionRunning) return;
                if (page != index) {
                    int direction = index > page ? 1 : -1;
                    page = index;
                    updateTabSelection();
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
            if (i < PAGES.length - 1) tabParams.rightMargin = dp(4);
            categoryTabs.addView(tab, tabParams);

            tab.setSelected(selected);
        }
        applyTabBackgrounds();
    }

    private void updateTabSelection() {
        if (categoryTabs == null) return;
        for (int i = 0; i < categoryTabs.getChildCount(); i++) {
            LinearLayout tab = (LinearLayout) categoryTabs.getChildAt(i);
            boolean selected = i == page;
            tab.setSelected(selected);
            tab.animate().cancel();
            if (tab.getChildCount() > 1) {
                ImageView icon = (ImageView) tab.getChildAt(0);
                TextView label = (TextView) tab.getChildAt(1);
                icon.setAlpha(selected ? 1f : 0.65f);
                label.setTextColor(selected ? TEXT_PRIMARY : TEXT_SECONDARY);
                label.setTextSize(selected ? 14 : 13);
            }
            if (selected) {
                tab.setScaleX(0.94f);
                tab.setScaleY(0.94f);
                tab.setAlpha(0.75f);
                tab.animate()
                        .scaleX(1f)
                        .scaleY(1f)
                        .alpha(1f)
                        .setDuration(180)
                        .setInterpolator(EASE_OUT)
                        .start();
            } else {
                tab.setScaleX(1f);
                tab.setScaleY(1f);
                tab.setAlpha(1f);
            }
        }
        applyTabBackgrounds();
    }

    private void applyTabBackgrounds() {
        if (categoryTabs == null) return;
        for (int i = 0; i < categoryTabs.getChildCount(); i++) {
            View tab = categoryTabs.getChildAt(i);
            int color = i == page ? SELECTED_COLOR : CARD_COLOR;
            tab.setBackground(shape(withAlpha(color, tabOpacity / 100f), dp(12)));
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
        categoryContent.setTranslationX(0f);
        categoryContent.setAlpha(1f);
        final float width = categoryContent.getWidth() > 0
                ? categoryContent.getWidth() : dp(320);
        categoryContent.animate()
                .translationX(-direction * width)
                .alpha(0f)
                .setStartDelay(0)
                .setDuration(slideOutDuration)
                .setInterpolator(EASE_IN)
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
                            .setDuration(slideInDuration)
                            .setInterpolator(EASE_OUT)
                            .withEndAction(() -> {
                                if (generation == tabAnimationGeneration) {
                                    categoryContent.setTranslationX(0f);
                                    categoryContent.setAlpha(1f);
                                    tabTransitionRunning = false;
                                }
                            })
                            .start();
                })
                .start();
    }

    private boolean hasModuleSettings(String modId) {
        return ModIds.hasModuleSettings(modId);
    }

    private void openModuleSettings(String modId) {
        playNormalClick();
        if (!hasModuleSettings(modId) || moduleSettingsContainer == null
                || settingsTransitionRunning || tabTransitionRunning) return;
        animateSettingsTransition(true, modId);
    }

    private void showModMenuPage() {
        if (settingsModId == null || moduleSettingsContainer == null
                || settingsTransitionRunning) return;
        animateSettingsTransition(false, null);
    }

    private void showModuleSettingsPage(String modId) {
        settingsModId = modId;
        categoryScroll.setVisibility(View.GONE);
        modGrid.setVisibility(View.GONE);
        modPageContainer.setVisibility(View.VISIBLE);
        moduleSettingsScroll.setVisibility(View.VISIBLE);
        moduleSettingsContainer.setVisibility(View.VISIBLE);
        buildModuleSettings(modId);
    }

    private void showModMenuPageImmediate() {
        settingsModId = null;
        moduleSettingsScroll.setVisibility(View.GONE);
        moduleSettingsContainer.removeAllViews();
        categoryScroll.setVisibility(View.VISIBLE);
        modGrid.setVisibility(View.VISIBLE);
        renderModGrid(false);
    }

    /** Cross-fades and slides the whole content viewport so layout changes never jump. */
    private void animateSettingsTransition(final boolean opening, final String modId) {
        if (categoryContent == null) {
            if (opening) showModuleSettingsPage(modId);
            else showModMenuPageImmediate();
            return;
        }

        final int generation = ++tabAnimationGeneration;
        settingsTransitionRunning = true;
        tabTransitionRunning = true;
        categoryContent.animate().cancel();
        categoryContent.setTranslationY(0f);
        categoryContent.setTranslationX(0f);
        categoryContent.setAlpha(1f);
        final int direction = opening ? 1 : -1;
        final float distance = dp(24);

        categoryContent.animate()
                .translationX(-direction * distance)
                .alpha(0f)
                .setStartDelay(0)
                .setDuration(slideOutDuration)
                .setInterpolator(EASE_IN)
                .withEndAction(() -> {
                    if (generation != tabAnimationGeneration || !isShowing()) return;
                    if (opening) showModuleSettingsPage(modId);
                    else showModMenuPageImmediate();

                    categoryContent.setTranslationY(0f);
                    categoryContent.setTranslationX(direction * distance);
                    categoryContent.setAlpha(0f);
                    categoryContent.animate()
                            .translationX(0f)
                            .alpha(1f)
                            .setStartDelay(0)
                            .setDuration(slideInDuration)
                            .setInterpolator(EASE_OUT)
                            .withEndAction(() -> {
                                if (generation == tabAnimationGeneration) {
                                    settingsTransitionRunning = false;
                                    tabTransitionRunning = false;
                                }
                            })
                            .start();
                })
                .start();
    }

    private void render() {
        if (settingsModId != null) {
            categoryScroll.setVisibility(View.GONE);
            modPageContainer.setVisibility(View.VISIBLE);
            modGrid.setVisibility(View.GONE);
            moduleSettingsScroll.setVisibility(View.VISIBLE);
            moduleSettingsContainer.setVisibility(View.VISIBLE);
            buildModuleSettings(settingsModId);
            return;
        }
        if (page == SETTINGS_PAGE) {
            renderMenuSettings();
        } else {
            renderModGrid();
        }
    }

    private void renderModGrid() {
        renderModGrid(true);
    }

    private void renderModGrid(boolean animateCards) {
        modPageContainer.setVisibility(View.VISIBLE);
        categoryScroll.setVisibility(View.VISIBLE);
        modGrid.setVisibility(View.VISIBLE);
        moduleSettingsScroll.setVisibility(View.GONE);
        moduleSettingsContainer.removeAllViews();

        boolean sameGrid = gridPage == page && modAdapter != null
                && modGrid.getAdapter() == modAdapter;
        if (!sameGrid) {
            List<ModMenuAdapter.ModEntry> entries = new ArrayList<>();
            for (String modId : getModIdsForPage(page)) {
                entries.add(new ModMenuAdapter.ModEntry(modId, getModLabel(modId)));
            }

            modAdapter = new ModMenuAdapter(entries,
                    InbuiltModManager.getInstance(activity), this::onModToggleChanged,
                    this::openModuleSettings);
            modAdapter.setCardOpacity(cardOpacity);
            modGrid.setAdapter(modAdapter);
            gridPage = page;
            // Only a genuine page change resets the scroll position. Returning
            // from a settings screen must preserve the user's place in the grid.
            modGrid.scrollToPosition(0);
        } else {
            modAdapter.setCardOpacity(cardOpacity);
        }
        modAdapter.setEntranceAnimationsEnabled(animateCards);
        updateGridColumns();
    }

    private void renderMenuSettings() {
        settingsModId = null;
        modPageContainer.setVisibility(View.VISIBLE);
        categoryScroll.setVisibility(View.VISIBLE);
        modGrid.setVisibility(View.GONE);
        moduleSettingsScroll.setVisibility(View.VISIBLE);
        moduleSettingsContainer.setVisibility(View.VISIBLE);
        buildMenuSettings();
    }

    private void onModToggleChanged(String modId, boolean checked) {
        playModToggle();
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
                return new String[]{ModIds.QUICK_DROP, ModIds.CPS_DISPLAY, ModIds.KEYSTROKES};
            case 1: // Motion
                return new String[]{ModIds.AUTO_SPRINT, ModIds.ZOOM, ModIds.MOTION_BLUR,
                        ModIds.CAMERA_PERSPECTIVE, ModIds.FREELOOK};
            case 2: // Visual
                return new String[]{ModIds.FPS_DISPLAY, ModIds.DEBUG_MENU, ModIds.TOGGLE_HUD, ModIds.ARMOR_HUD,
                        ModIds.THIRD_PERSON_NAMETAG, ModIds.NO_FOG,
                        ModIds.FULLBRIGHT, ModIds.NO_PARTICLES, ModIds.NO_FLIPBOOK,
                        ModIds.NO_SHADOWS, ModIds.BLOCK_OUTLINE, ModIds.NO_WEATHER,
                        ModIds.NO_STARS, ModIds.NO_SUN_MOON, ModIds.NAMETAG_COLOR,
                        ModIds.HIT_COLOR, ModIds.FOG_COLOR, ModIds.SHADOW_COLOR_OVERRIDE,
                        ModIds.SKIN_LAYERS, ModIds.HANDEDNESS};
            case SETTINGS_PAGE:
                return new String[0];
            case 3: // Misc
            default:
                return new String[]{ModIds.FORCE_GLOBAL_RP, ModIds.DISABLE_VSYNC,
                        ModIds.INGAME_PACK_SWITCHER, ModIds.HOTBAR_ONE, ModIds.HOTBAR_TWO,
                        ModIds.HOTBAR_THREE, ModIds.HOTBAR_FOUR, ModIds.HOTBAR_FIVE,
                        ModIds.HOTBAR_SIX, ModIds.HOTBAR_SEVEN, ModIds.HOTBAR_EIGHT,
                        ModIds.HOTBAR_NINE};
        }
    }

    private String getModLabel(String modId) {
        switch (modId) {
            case ModIds.QUICK_DROP:
                return activity.getString(R.string.inbuilt_mod_quick_drop);
            case ModIds.CPS_DISPLAY:
                return activity.getString(R.string.inbuilt_mod_cps_display);
            case ModIds.ARMOR_HUD:
                return activity.getString(R.string.inbuilt_mod_armor_hud);
            case ModIds.AUTO_SPRINT:
                return activity.getString(R.string.inbuilt_mod_autosprint);
            case ModIds.ZOOM:
                return activity.getString(R.string.inbuilt_mod_zoom);
            case ModIds.CAMERA_PERSPECTIVE:
                return activity.getString(R.string.inbuilt_mod_camera);
            case ModIds.FPS_DISPLAY:
                return activity.getString(R.string.inbuilt_mod_fps_display);
            case ModIds.DEBUG_MENU:
                return activity.getString(R.string.inbuilt_mod_debug_menu);
            case ModIds.TOGGLE_HUD:
                return activity.getString(R.string.inbuilt_mod_hud);
            case ModIds.THIRD_PERSON_NAMETAG:
                return activity.getString(R.string.inbuilt_mod_nametag);
            case ModIds.MOTION_BLUR:
                return activity.getString(R.string.inbuilt_mod_motion_blur);
            case ModIds.NO_FOG:
                return activity.getString(R.string.inbuilt_mod_no_fog);
            case ModIds.FULLBRIGHT:
                return activity.getString(R.string.inbuilt_mod_fullbright);
            case ModIds.DISABLE_VSYNC:
                return activity.getString(R.string.inbuilt_mod_disable_vsync);
            case ModIds.FORCE_GLOBAL_RP:
                return activity.getString(R.string.inbuilt_mod_force_global_rp);
            case ModIds.INGAME_PACK_SWITCHER:
                return activity.getString(R.string.inbuilt_mod_ingame_pack_switcher);
            case ModIds.NO_PARTICLES:
                return activity.getString(R.string.inbuilt_mod_no_particles);
            case ModIds.NO_FLIPBOOK:
                return activity.getString(R.string.inbuilt_mod_no_flipbook);
            case ModIds.NO_SHADOWS:
                return activity.getString(R.string.inbuilt_mod_no_shadows);
            case ModIds.BLOCK_OUTLINE:
                return activity.getString(R.string.inbuilt_mod_block_outline);
            case ModIds.NO_WEATHER:
                return activity.getString(R.string.inbuilt_mod_no_weather);
            case ModIds.NO_STARS:
                return activity.getString(R.string.inbuilt_mod_no_stars);
            case ModIds.NO_SUN_MOON:
                return activity.getString(R.string.inbuilt_mod_no_sun_moon);
            case ModIds.NAMETAG_COLOR:
                return activity.getString(R.string.inbuilt_mod_nametag_color);
            case ModIds.HIT_COLOR:
                return activity.getString(R.string.inbuilt_mod_hit_color);
            case ModIds.FOG_COLOR:
                return activity.getString(R.string.inbuilt_mod_fog_color);
            case ModIds.SHADOW_COLOR_OVERRIDE:
                return activity.getString(R.string.inbuilt_mod_shadow_color_override);
            case ModIds.KEYSTROKES:
                return activity.getString(R.string.inbuilt_mod_keystrokes);
            case ModIds.SKIN_LAYERS:
                return activity.getString(R.string.inbuilt_mod_skin_layers);
            case ModIds.FREELOOK:
                return activity.getString(R.string.inbuilt_mod_freelook);
            case ModIds.HANDEDNESS:
                return activity.getString(R.string.inbuilt_mod_handedness);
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

    private void buildModuleSettings(String modId) {
        new ModuleSettingsController(activity, moduleSettingsContainer, modId,
                this::showModMenuPage, this::playNormalClick).bind();
    }

    private void buildMenuSettings() {
        moduleSettingsContainer.removeAllViews();
        TextView title = boldText("Menu settings", 18);
        title.setPadding(dp(4), dp(2), dp(4), dp(10));
        moduleSettingsContainer.addView(title, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        InbuiltModManager manager = InbuiltModManager.getInstance(activity);
        addSectionTitle("Sounds");
        addSoundToggle("Mod toggle sound", manager.getModMenuEnableSoundEnabled(), enabled -> {
            manager.setModMenuEnableSoundEnabled(enabled);
            if (modMenuSound != null) modMenuSound.setEnableSoundEnabled(enabled);
        });
        addSoundToggle("Menu open sound", manager.getModMenuStartSoundEnabled(), enabled -> {
            manager.setModMenuStartSoundEnabled(enabled);
            if (modMenuSound != null) modMenuSound.setStartMenuSoundEnabled(enabled);
        });
        addSoundToggle("Click sound", manager.getModMenuNormalSoundEnabled(), enabled -> {
            manager.setModMenuNormalSoundEnabled(enabled);
            if (modMenuSound != null) modMenuSound.setNormalClickSoundEnabled(enabled);
        });

        addSectionTitle("Background");
        addSettingSlider("Background blur", menuBlurAmount, 0, 100, "%",
                new SettingSliderListener() {
                    @Override
                    public void onChanged(int value) {
                        menuBlurAmount = value;
                        ModMenuBlurMod.setAmount(value);
                    }

                    @Override
                    public void onSaved(int value) {
                        menuBlurAmount = value;
                        InbuiltModManager.getInstance(activity).setModMenuBlurAmount(value);
                    }
                });

        addSectionTitle("Opacity");
        addOpacitySlider("Menu background", panelOpacity, OPACITY_PANEL);
        addOpacitySlider("Mod cards", cardOpacity, OPACITY_CARD);
        addOpacitySlider("Tab cards", tabOpacity, OPACITY_TAB);

        addSectionTitle("Animation");
        addAnimationSpeedSlider("Slide in speed", slideInDuration, true);
        addAnimationSpeedSlider("Slide out speed", slideOutDuration, false);
    }

    private void addSectionTitle(String value) {
        TextView title = text(value, 13);
        title.setTextColor(TEXT_SECONDARY);
        title.setPadding(dp(4), dp(8), dp(4), dp(4));
        moduleSettingsContainer.addView(title, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
    }

    private interface SoundToggleListener {
        void onChanged(boolean enabled);
    }

    private void updateSoundSwitch(MaterialSwitch toggle, boolean checked) {
        int color = checked ? ThemeManager.getInstance().getColor("primary") : SOUND_SWITCH_OFF;
        toggle.setThumbTintList(ColorStateList.valueOf(color));
        toggle.setTrackTintList(ColorStateList.valueOf(withAlpha(color, 0.5f)));
    }

    private void addSoundToggle(String label, boolean initialValue,
                                SoundToggleListener listener) {
        LinearLayout row = new LinearLayout(activity);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(dp(10), dp(4), dp(10), dp(4));
        row.setBackground(cardShape(dp(10)));

        TextView labelView = text(label, 13);
        labelView.setTextColor(TEXT_SECONDARY);
        row.addView(labelView, new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));

        MaterialSwitch toggle = new MaterialSwitch(activity);
        // SwitchCompat measures textOn/textOff when showText is enabled. These
        // switches use contentDescription instead of visible on/off labels.
        toggle.setShowText(false);
        toggle.setTextOn("");
        toggle.setTextOff("");
        toggle.setChecked(initialValue);
        toggle.setContentDescription(label);
        updateSoundSwitch(toggle, initialValue);
        toggle.setOnCheckedChangeListener((buttonView, isChecked) -> {
            updateSoundSwitch(toggle, isChecked);
            listener.onChanged(isChecked);
            // Apply the new Click sound setting before deciding whether this
            // toggle itself should make a sound.
            playNormalClick();
        });
        row.addView(toggle, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        row.setOnClickListener(v -> toggle.setChecked(!toggle.isChecked()));

        LinearLayout.LayoutParams rowParams = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        rowParams.setMargins(0, 0, 0, dp(6));
        moduleSettingsContainer.addView(row, rowParams);
    }

    private interface SettingSliderListener {
        void onChanged(int value);
        void onSaved(int value);
    }

    private void addOpacitySlider(String label, int initialValue, int target) {
        addSettingSlider(label, initialValue, 20, 100, "%", new SettingSliderListener() {
            @Override
            public void onChanged(int value) {
                switch (target) {
                    case OPACITY_PANEL:
                        panelOpacity = value;
                        applyPanelBackground();
                        break;
                    case OPACITY_CARD:
                        cardOpacity = value;
                        if (modAdapter != null) modAdapter.setCardOpacity(value);
                        break;
                    case OPACITY_TAB:
                        tabOpacity = value;
                        applyTabBackgrounds();
                        break;
                    default:
                        break;
                }
            }

            @Override
            public void onSaved(int value) {
                InbuiltModManager manager = InbuiltModManager.getInstance(activity);
                switch (target) {
                    case OPACITY_PANEL:
                        manager.setModMenuPanelOpacity(value);
                        break;
                    case OPACITY_CARD:
                        manager.setModMenuCardOpacity(value);
                        break;
                    case OPACITY_TAB:
                        manager.setModMenuTabOpacity(value);
                        break;
                    default:
                        break;
                }
            }
        });
    }

    private void addAnimationSpeedSlider(String label, int initialValue, boolean slideIn) {
        addSettingSlider(label, initialValue, MIN_SLIDE_DURATION, MAX_SLIDE_DURATION,
                " ms", new SettingSliderListener() {
                    @Override
                    public void onChanged(int value) {
                        if (slideIn) slideInDuration = value;
                        else slideOutDuration = value;
                    }

                    @Override
                    public void onSaved(int value) {
                        InbuiltModManager manager = InbuiltModManager.getInstance(activity);
                        if (slideIn) manager.setModMenuSlideInDuration(value);
                        else manager.setModMenuSlideOutDuration(value);
                    }
                });
    }

    private void addSettingSlider(String label, int initialValue, int minValue, int maxValue,
                                  String suffix, SettingSliderListener listener) {
        LinearLayout row = new LinearLayout(activity);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(dp(10), dp(4), dp(10), dp(4));
        row.setBackground(cardShape(dp(10)));

        TextView labelView = text(label, 12);
        labelView.setTextColor(TEXT_SECONDARY);
        labelView.setMaxLines(2);
        row.addView(labelView, new LinearLayout.LayoutParams(
                dp(120), ViewGroup.LayoutParams.WRAP_CONTENT));

        SeekBar seekBar = new SeekBar(activity);
        seekBar.setMin(minValue);
        seekBar.setMax(maxValue);
        seekBar.setProgress(initialValue);
        seekBar.setMinHeight(dp(48));
        seekBar.setThumbTintList(ColorStateList.valueOf(TEXT_PRIMARY));
        seekBar.setProgressTintList(ColorStateList.valueOf(TEXT_SECONDARY));
        seekBar.setContentDescription(label);
        row.addView(seekBar, new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));

        TextView valueView = text(initialValue + suffix, 12);
        valueView.setGravity(Gravity.CENTER);
        row.addView(valueView, new LinearLayout.LayoutParams(
                dp(58), ViewGroup.LayoutParams.WRAP_CONTENT));

        seekBar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar bar, int progress, boolean fromUser) {
                valueView.setText(progress + suffix);
                if (fromUser) listener.onChanged(progress);
            }

            @Override
            public void onStartTrackingTouch(SeekBar bar) {
                playNormalClick();
                bar.animate().cancel();
                bar.animate().alpha(0.65f).setDuration(80)
                        .setInterpolator(EASE_OUT).start();
            }

            @Override
            public void onStopTrackingTouch(SeekBar bar) {
                listener.onSaved(bar.getProgress());
                bar.animate().cancel();
                bar.animate().alpha(1f).setDuration(120)
                        .setInterpolator(EASE_OUT).start();
            }
        });

        LinearLayout.LayoutParams rowParams = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        rowParams.setMargins(0, 0, 0, dp(6));
        moduleSettingsContainer.addView(row, rowParams);
        row.setAlpha(0f);
        row.setTranslationX(dp(12));
        row.animate()
                .alpha(1f)
                .translationX(0f)
                .setStartDelay(Math.min(moduleSettingsContainer.getChildCount(), 5) * 35L)
                .setDuration(slideInDuration)
                .setInterpolator(EASE_OUT)
                .start();
    }

    private int withAlpha(int color, float factor) {
        int alpha = Math.round(Color.alpha(color) * factor);
        return Color.argb(alpha, Color.red(color), Color.green(color), Color.blue(color));
    }

    public boolean isShowing() {
        return dialog != null && dialog.isShowing();
    }

    public void hide() {
        if (customizeDialog != null) {
            // External menu dismissal also closes the editor instead of leaving it orphaned.
            isClosing = true;
            isEditing = false;
            customizeDialog.dismiss();
            InbuiltOverlayManager manager = InbuiltOverlayManager.getInstance();
            if (manager != null) manager.showAfterModMenu();
            return;
        }
        if (!isShowing() || isClosing) return;
        if (panel == null) {
            dialog.dismiss();
            return;
        }

        isClosing = true;
        tabTransitionRunning = false;
        settingsTransitionRunning = false;
        tabAnimationGeneration++;
        if (categoryContent != null) categoryContent.animate().cancel();
        panel.animate().cancel();
        final Dialog closingDialog = dialog;
        float distance = panel.getHeight() > 0 ? panel.getHeight() * 0.35f : dp(80);
        panel.animate()
                .alpha(0f)
                .translationY(distance)
                .setStartDelay(0)
                .setDuration(slideOutDuration)
                .setInterpolator(EASE_IN)
                .withEndAction(() -> {
                    if (closingDialog.isShowing()) closingDialog.dismiss();
                })
                .start();
    }
}
