package com.origin.launcher.Launcher.inbuilt.manager;

import android.content.Context;
import android.content.SharedPreferences;

import java.util.HashMap;
import java.util.Map;

/** Compatibility access to overlay geometry stored in the shared module config. */
public class InbuiltModSizeStore {

    private static InbuiltModSizeStore instance;

    private static final String PREFS = "inbuilt_mod_sizes";

    private SharedPreferences prefs;
    private final Map<String, Float> scales = new HashMap<>();
    private final Map<String, Integer> sizes = new HashMap<>();
    private final Map<String, Float> posX = new HashMap<>();
    private final Map<String, Float> posY = new HashMap<>();
    private final Map<String, Boolean> locks = new HashMap<>();
    private final Map<String, Integer> opacities = new HashMap<>();

    private InbuiltModSizeStore() { }

    public static synchronized InbuiltModSizeStore getInstance() {
        if (instance == null) instance = new InbuiltModSizeStore();
        return instance;
    }

    public synchronized void init(Context appContext) {
        if (prefs != null) return;
        Context context = appContext.getApplicationContext();
        prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE);

        // These are the original stores used by the customize screen. Copy
        // their values only when JSON does not already contain that setting.
        for (Map.Entry<String, ?> entry : prefs.getAll().entrySet()) {
            String key = entry.getKey();
            Object value = entry.getValue();
            if (value instanceof Float || value instanceof Double) {
                float number = ((Number) value).floatValue();
                if (key.startsWith("pos_x_")) {
                    String id = key.substring("pos_x_".length());
                    if (ModConfigStore.getSetting(id, "position_x", null) == null) {
                        ModConfigStore.putSetting(id, "position_x", number);
                    }
                } else if (key.startsWith("pos_y_")) {
                    String id = key.substring("pos_y_".length());
                    if (ModConfigStore.getSetting(id, "position_y", null) == null) {
                        ModConfigStore.putSetting(id, "position_y", number);
                    }
                } else if (ModConfigStore.getSetting(key, "scale", null) == null) {
                    ModConfigStore.putSetting(key, "scale", number);
                }
            } else if (value instanceof Integer) {
                int number = (Integer) value;
                if (key.startsWith("size_")) {
                    String id = key.substring("size_".length());
                    if (ModConfigStore.getSetting(id, "size_dp", null) == null) {
                        ModConfigStore.putSetting(id, "size_dp", number);
                    }
                } else if (key.endsWith("_opacity")) {
                    String id = key.substring(0, key.length() - "_opacity".length());
                    if (ModConfigStore.getSetting(id, "button_opacity", null) == null) {
                        ModConfigStore.putSetting(id, "button_opacity", number);
                    }
                }
            } else if (value instanceof Boolean && key.startsWith("lock_")) {
                String id = key.substring("lock_".length());
                if (ModConfigStore.getSetting(id, "locked", null) == null) {
                    ModConfigStore.putSetting(id, "locked", value);
                }
            }
        }
    }

    public float getScale(String id) {
        Float configured = ModConfigStore.getFloatSetting(id, "scale", null);
        if (configured != null) return configured;
        Float value = scales.get(id);
        if (value != null) return value;
        if (prefs != null) {
            try {
                float stored = prefs.getFloat(id, 1.0f);
                scales.put(id, stored);
                return stored;
            } catch (ClassCastException ignored) {}
        }
        return 1.0f;
    }

    public void setScale(String id, float scale) {
        scales.put(id, scale);
        if (prefs != null) prefs.edit().putFloat(id, scale).apply();
        ModConfigStore.putSetting(id, "scale", scale);
    }

    public int getSize(String id) {
        Integer configured = ModConfigStore.getIntSetting(id, "size_dp", null);
        if (configured != null) return configured;
        Integer value = sizes.get(id);
        if (value != null) return value;
        if (prefs != null && prefs.contains("size_" + id)) {
            try {
                int stored = prefs.getInt("size_" + id, 40);
                sizes.put(id, stored);
                return stored;
            } catch (ClassCastException ignored) {}
        }
        return 40;
    }

    public void setSize(String id, int sizeDp) {
        sizes.put(id, sizeDp);
        if (prefs != null) prefs.edit().putInt("size_" + id, sizeDp).apply();
        ModConfigStore.putSetting(id, "size_dp", sizeDp);
    }

    public void setPositionX(String id, float x) {
        posX.put(id, x);
        if (prefs != null) prefs.edit().putFloat("pos_x_" + id, x).apply();
        ModConfigStore.putSetting(id, "position_x", x);
    }

    public void setPositionY(String id, float y) {
        posY.put(id, y);
        if (prefs != null) prefs.edit().putFloat("pos_y_" + id, y).apply();
        ModConfigStore.putSetting(id, "position_y", y);
    }

    public float getPositionX(String id) {
        Float configured = ModConfigStore.getFloatSetting(id, "position_x", null);
        if (configured != null) return configured;
        Float value = posX.get(id);
        if (value != null) return value;
        if (prefs != null && prefs.contains("pos_x_" + id)) {
            try {
                float stored = prefs.getFloat("pos_x_" + id, -1f);
                posX.put(id, stored);
                return stored;
            } catch (ClassCastException ignored) {}
        }
        return -1f;
    }

    public float getPositionY(String id) {
        Float configured = ModConfigStore.getFloatSetting(id, "position_y", null);
        if (configured != null) return configured;
        Float value = posY.get(id);
        if (value != null) return value;
        if (prefs != null && prefs.contains("pos_y_" + id)) {
            try {
                float stored = prefs.getFloat("pos_y_" + id, -1f);
                posY.put(id, stored);
                return stored;
            } catch (ClassCastException ignored) {}
        }
        return -1f;
    }

    public boolean isLocked(String id) {
        Boolean configured = ModConfigStore.getBooleanSetting(id, "locked", null);
        if (configured != null) return configured;
        Boolean value = locks.get(id);
        if (value != null) return value;
        if (prefs != null && prefs.contains("lock_" + id)) {
            try {
                boolean stored = prefs.getBoolean("lock_" + id, false);
                locks.put(id, stored);
                return stored;
            } catch (ClassCastException ignored) {}
        }
        return false;
    }

    public void setLocked(String id, boolean locked) {
        locks.put(id, locked);
        if (prefs != null) prefs.edit().putBoolean("lock_" + id, locked).apply();
        ModConfigStore.putSetting(id, "locked", locked);
    }

    public int getOpacity(String id) {
        Integer configured = ModConfigStore.getIntSetting(id, "button_opacity", null);
        if (configured != null) return configured;
        Integer value = opacities.get(id);
        if (value != null) return value;
        if (prefs != null && prefs.contains(id + "_opacity")) {
            try {
                int stored = prefs.getInt(id + "_opacity", 100);
                opacities.put(id, stored);
                return stored;
            } catch (ClassCastException ignored) {}
        }
        return 100;
    }

    public void setOpacity(String id, int opacity) {
        opacities.put(id, opacity);
        if (prefs != null) prefs.edit().putInt(id + "_opacity", opacity).apply();
        ModConfigStore.putSetting(id, "button_opacity", opacity);
    }
}
