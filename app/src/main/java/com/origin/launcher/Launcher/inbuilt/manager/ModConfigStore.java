package com.origin.launcher.Launcher.inbuilt.manager;

import android.util.Log;

import org.json.JSONException;
import org.json.JSONObject;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileReader;
import java.io.FileWriter;
import java.io.IOException;
import java.nio.channels.FileChannel;
import java.nio.channels.FileLock;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.nio.file.StandardOpenOption;
import java.util.Iterator;
import java.util.Map;

/**
 * Single JSON file shared by the launcher screens and the game process.
 *
 * <p>Module switches are stored at the root using their stable mod IDs. Values
 * which belong to a module are kept below {@code settings/<mod id>}; this keeps
 * a boolean module switch and its settings from having the same JSON key.</p>
 *
 * <p>SharedPreferences remains a compatibility mirror for existing native and
 * overlay code. All writes made through this class are synchronous so a game
 * process starting immediately afterwards can read the new values.</p>
 */
public final class ModConfigStore {
    public static final String CONFIG_PATH =
            "/storage/emulated/0/games/xelo_client/xelo_mods/config.json";
    private static final String SETTINGS = "settings";
    private static final Object LOCK = new Object();
    private static final String TAG = "ModConfigStore";

    private ModConfigStore() {}

    /** A mutation runs after reading the latest file and before one atomic replace. */
    public interface ConfigMutation {
        void apply(JSONObject config) throws JSONException;
    }

    private interface LockedOperation<T> {
        T run() throws Exception;
    }

    public static File getFile() {
        return new File(CONFIG_PATH);
    }

    /** Returns null for a malformed file instead of silently destroying it. */
    public static JSONObject read() {
        return withFileLock(ModConfigStore::readUnlocked, null);
    }

    private static JSONObject readUnlocked() {
        File file = getFile();
        if (!file.exists()) return new JSONObject();
        StringBuilder content = new StringBuilder();
        try (BufferedReader reader = new BufferedReader(new FileReader(file))) {
            String line;
            while ((line = reader.readLine()) != null) content.append(line);
            return new JSONObject(content.toString());
        } catch (IOException | JSONException | RuntimeException error) {
            Log.w(TAG, "Could not read module config", error);
            return null;
        }
    }

    /**
     * Replaces the JSON object without overwriting a file which cannot be read.
     * Prefer {@link #mutate(ConfigMutation)} for read/modify/write operations.
     */
    public static boolean write(JSONObject config) {
        if (config == null) return false;
        return withFileLock(() -> {
            // In particular, an empty or malformed existing file must not be
            // replaced by a new default object.
            if (readUnlocked() == null) return false;
            return writeUnlocked(config);
        }, false);
    }

    /** Applies a mutation to the latest JSON object and writes it once. */
    public static boolean mutate(ConfigMutation mutation) {
        if (mutation == null) return false;
        return withFileLock(() -> {
            JSONObject config = readUnlocked();
            if (config == null) return false;
            try {
                mutation.apply(config);
                return writeUnlocked(config);
            } catch (JSONException | RuntimeException error) {
                Log.w(TAG, "Could not update module config", error);
                return false;
            }
        }, false);
    }

    private static boolean writeUnlocked(JSONObject config) {
        File file = getFile();
        File parent = file.getParentFile();
        if (parent == null) return false;
        if (!parent.exists() && !parent.mkdirs() && !parent.exists()) {
            Log.w(TAG, "Could not create module config directory");
            return false;
        }

        File temporary = new File(parent, file.getName() + ".tmp");
        try {
            try (FileWriter writer = new FileWriter(temporary)) {
                writer.write(config.toString(2));
            }
            if (replace(temporary, file)) return true;
            Log.w(TAG, "Could not replace module config safely");
            return false;
        } catch (IOException | JSONException | RuntimeException error) {
            Log.w(TAG, "Could not write module config", error);
            return false;
        } finally {
            if (temporary.exists()) temporary.delete();
        }
    }

    private static boolean replace(File temporary, File destination) {
        if (temporary.renameTo(destination)) return true;
        try {
            Files.move(temporary.toPath(), destination.toPath(),
                    StandardCopyOption.REPLACE_EXISTING);
            return true;
        } catch (IOException | RuntimeException error) {
            Log.w(TAG, "Could not move module config into place", error);
            return false;
        }
    }

    /**
     * Serializes access between launcher processes where the filesystem
     * supports file locks. If locks are unavailable, the process-local lock and
     * atomic replacement still provide the existing behavior.
     */
    private static <T> T withFileLock(LockedOperation<T> operation, T failure) {
        synchronized (LOCK) {
            FileChannel channel = null;
            FileLock lock = null;
            try {
                File file = getFile();
                File parent = file.getParentFile();
                if (parent != null) {
                    if (!parent.exists()) parent.mkdirs();
                    if (parent.exists()) {
                        File lockFile = new File(parent, file.getName() + ".lock");
                        channel = FileChannel.open(lockFile.toPath(),
                                StandardOpenOption.CREATE, StandardOpenOption.WRITE);
                        lock = channel.lock();
                    }
                }
            } catch (IOException | RuntimeException error) {
                Log.w(TAG, "File locking is unavailable; using process-local locking", error);
                closeLock(lock, channel);
                lock = null;
                channel = null;
            }

            try {
                return operation.run();
            } catch (Exception error) {
                Log.w(TAG, "Module config operation failed", error);
                return failure;
            } finally {
                closeLock(lock, channel);
            }
        }
    }

    private static void closeLock(FileLock lock, FileChannel channel) {
        try {
            if (lock != null) lock.close();
        } catch (IOException ignored) {}
        try {
            if (channel != null) channel.close();
        } catch (IOException ignored) {}
    }

    public static boolean getModuleEnabled(String modId, boolean fallback) {
        Object value = getValue(modId, null);
        if (value instanceof Boolean) return (Boolean) value;
        if (value != null) {
            String text = value.toString();
            if ("true".equalsIgnoreCase(text)) return true;
            if ("false".equalsIgnoreCase(text)) return false;
        }
        return fallback;
    }

    public static boolean setModuleEnabled(String modId, boolean enabled) {
        return putValue(modId, enabled);
    }

    /** Reads or writes a legacy/root value without disturbing other keys. */
    public static Object getValue(String key, Object fallback) {
        JSONObject config = read();
        if (config == null || !config.has(key) || config.isNull(key)) return fallback;
        return config.opt(key);
    }

    public static boolean putValue(String key, Object value) {
        if (key == null) return false;
        return mutate(config -> {
            // Do not let a caller accidentally replace the settings object
            // with a scalar while migrating an old root value.
            if (SETTINGS.equals(key) && value != null
                    && !(value instanceof JSONObject) && value != JSONObject.NULL) {
                throw new JSONException("settings must be a JSON object");
            }
            config.put(key, value);
        });
    }

    /** Adds default root values without replacing an existing value. */
    public static boolean putValuesIfMissing(Map<String, ?> values) {
        if (values == null || values.isEmpty()) return true;
        return mutate(config -> {
            for (Map.Entry<String, ?> entry : values.entrySet()) {
                if (!config.has(entry.getKey())) config.put(entry.getKey(), entry.getValue());
            }
        });
    }

    public static JSONObject getSettings(String modId) {
        JSONObject config = read();
        if (config == null) return new JSONObject();
        JSONObject settings = config.optJSONObject(SETTINGS);
        if (settings == null) return new JSONObject();
        JSONObject values = settings.optJSONObject(modId);
        return values == null ? new JSONObject() : values;
    }

    public static Object getSetting(String modId, String key, Object fallback) {
        JSONObject values = getSettings(modId);
        if (!values.has(key) || values.isNull(key)) return fallback;
        return values.opt(key);
    }

    public static Integer getIntSetting(String modId, String key, Integer fallback) {
        Object value = getSetting(modId, key, null);
        if (value instanceof Number) return ((Number) value).intValue();
        if (value != null) {
            try {
                return Integer.parseInt(value.toString());
            } catch (NumberFormatException ignored) {}
        }
        return fallback;
    }

    public static Float getFloatSetting(String modId, String key, Float fallback) {
        Object value = getSetting(modId, key, null);
        Float result = null;
        if (value instanceof Number) {
            result = ((Number) value).floatValue();
        } else if (value != null) {
            try {
                result = Float.parseFloat(value.toString());
            } catch (NumberFormatException ignored) {}
        }
        if (result != null && (result.isNaN() || result.isInfinite())) return fallback;
        return result == null ? fallback : result;
    }

    public static Boolean getBooleanSetting(String modId, String key, Boolean fallback) {
        Object value = getSetting(modId, key, null);
        if (value instanceof Boolean) return (Boolean) value;
        if (value != null) {
            String text = value.toString();
            if ("true".equalsIgnoreCase(text)) return true;
            if ("false".equalsIgnoreCase(text)) return false;
        }
        return fallback;
    }

    public static String getStringSetting(String modId, String key, String fallback) {
        Object value = getSetting(modId, key, null);
        return value == null ? fallback : value.toString();
    }

    public static boolean putSetting(String modId, String key, Object value) {
        if (modId == null || key == null) return false;
        return mutate(config -> {
            JSONObject settings = settingsForWrite(config);
            JSONObject values = valuesForWrite(settings, modId);
            values.put(key, value);
        });
    }

    /** Merges a settings snapshot without removing unrelated module values. */
    public static boolean putSettings(String modId, JSONObject values) {
        if (modId == null || values == null) return false;
        return mutate(config -> {
            JSONObject settings = settingsForWrite(config);
            JSONObject destination = valuesForWrite(settings, modId);
            Iterator<String> keys = values.keys();
            while (keys.hasNext()) {
                String key = keys.next();
                destination.put(key, values.opt(key));
            }
        });
    }

    public static boolean removeSetting(String modId, String key) {
        if (modId == null || key == null) return false;
        return mutate(config -> {
            if (!config.has(SETTINGS)) return;
            Object settingsValue = config.get(SETTINGS);
            if (!(settingsValue instanceof JSONObject)) {
                throw new JSONException("settings must be a JSON object");
            }
            JSONObject settings = (JSONObject) settingsValue;
            if (!settings.has(modId)) return;
            Object valuesValue = settings.get(modId);
            if (!(valuesValue instanceof JSONObject)) {
                throw new JSONException("module settings must be a JSON object");
            }
            ((JSONObject) valuesValue).remove(key);
        });
    }

    public static boolean clearSettings(String modId) {
        if (modId == null) return false;
        return mutate(config -> {
            if (!config.has(SETTINGS)) return;
            Object settingsValue = config.get(SETTINGS);
            if (!(settingsValue instanceof JSONObject)) {
                throw new JSONException("settings must be a JSON object");
            }
            JSONObject settings = (JSONObject) settingsValue;
            if (!settings.has(modId)) return;
            if (!(settings.get(modId) instanceof JSONObject)) {
                throw new JSONException("module settings must be a JSON object");
            }
            settings.remove(modId);
        });
    }

    /** Returns null rather than replacing a malformed settings object. */
    private static JSONObject settingsForWrite(JSONObject config) throws JSONException {
        if (!config.has(SETTINGS)) {
            JSONObject settings = new JSONObject();
            config.put(SETTINGS, settings);
            return settings;
        }
        Object value = config.get(SETTINGS);
        if (!(value instanceof JSONObject)) {
            throw new JSONException("settings must be a JSON object");
        }
        return (JSONObject) value;
    }

    /** Returns null rather than replacing a malformed module settings object. */
    private static JSONObject valuesForWrite(JSONObject settings, String modId)
            throws JSONException {
        if (settings == null) throw new JSONException("settings must be a JSON object");
        if (!settings.has(modId)) {
            JSONObject values = new JSONObject();
            settings.put(modId, values);
            return values;
        }
        Object value = settings.get(modId);
        if (!(value instanceof JSONObject)) {
            throw new JSONException("module settings must be a JSON object");
        }
        return (JSONObject) value;
    }
}
