package com.origin.launcher.manager;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
import java.util.HashSet;
import java.util.List;
import java.util.Locale;
import java.util.Set;
import java.util.concurrent.TimeUnit;

import okhttp3.HttpUrl;
import okhttp3.OkHttpClient;
import okhttp3.Request;
import okhttp3.Response;
import okhttp3.ResponseBody;

/**
 * Small synchronous client for the CurseForge Bedrock catalog.
 *
 * <p>The caller owns the worker thread. No API key is written to logs or to a URL. CurseForge
 * uses game id 78022 for Minecraft Bedrock; game id 432 is the Java catalog and must not be used
 * for these screens.</p>
 */
public final class CurseForgeApi {
    public static final int BEDROCK_GAME_ID = 78022;
    public static final int PAGE_SIZE = 50;

    private static final String API_ROOT = "https://api.curseforge.com/v1/";
    private static final String USER_AGENT = "Xelo-Client/1.7";
    private static final Set<String> CDN_HOSTS = new HashSet<>();

    static {
        CDN_HOSTS.add("edge.forgecdn.net");
        CDN_HOSTS.add("mediafilez.forgecdn.net");
        CDN_HOSTS.add("media.forgecdn.net");
    }

    public enum ResourceType {
        PACKS("texture packs"),
        ADDONS("addons"),
        MAPS("maps");

        private final String displayName;

        ResourceType(String displayName) {
            this.displayName = displayName;
        }

        public String getDisplayName() {
            return displayName;
        }
    }

    /** A category class or category returned by CurseForge. */
    private static final class Category {
        final int id;
        final int gameId;
        final String name;
        final String slug;
        final boolean isClass;

        Category(JSONObject object) {
            id = object.optInt("id");
            gameId = object.optInt("gameId");
            name = stringValue(object, "name");
            slug = stringValue(object, "slug");
            isClass = object.optBoolean("isClass", false);
        }
    }

    public static final class FileInfo {
        public final long id;
        public final long modId;
        public final String fileName;
        public final String displayName;
        public final String downloadUrl;
        public final String fileDate;
        public final long fileLength;
        public final boolean available;
        public final List<String> gameVersions;

        private FileInfo(JSONObject object, long projectId) {
            id = object.optLong("id");
            modId = object.optLong("modId", projectId);
            String rawFileName = stringValue(object, "fileName");
            String rawDisplayName = stringValue(object, "displayName");
            downloadUrl = emptyToNull(stringValue(object, "downloadUrl"));
            fileName = firstNonEmpty(rawFileName, firstNonEmpty(rawDisplayName, fileNameFromUrl(downloadUrl)));
            displayName = firstNonEmpty(rawDisplayName, fileName);
            fileDate = stringValue(object, "fileDate");
            fileLength = object.optLong("fileLength", 0L);
            available = object.optBoolean("isAvailable", true);
            gameVersions = new ArrayList<>();
            JSONArray versions = object.optJSONArray("gameVersions");
            if (versions != null) {
                for (int i = 0; i < versions.length(); i++) {
                    String version = versions.optString(i, "");
                    if (!version.isEmpty()) gameVersions.add(version);
                }
            }
        }

        private FileInfo(FileInfo source, String resolvedUrl) {
            id = source.id;
            modId = source.modId;
            fileName = source.fileName;
            displayName = source.displayName;
            downloadUrl = resolvedUrl;
            fileDate = source.fileDate;
            fileLength = source.fileLength;
            available = source.available;
            gameVersions = source.gameVersions;
        }

        public String getSafeFileName() {
            return sanitizeFileName(fileName.isEmpty() ? displayName : fileName);
        }
    }

    public static final class Project {
        public final long id;
        public final String name;
        public final String summary;
        public final String iconUrl;
        public final String websiteUrl;
        public final boolean allowModDistribution;
        public final List<FileInfo> latestFiles;

        private Project(JSONObject object) {
            id = object.optLong("id");
            name = firstNonEmpty(stringValue(object, "name"), "Unnamed project");
            summary = stringValue(object, "summary");
            JSONObject links = object.optJSONObject("links");
            websiteUrl = links == null ? null : emptyToNull(stringValue(links, "websiteUrl"));
            allowModDistribution = object.optBoolean("allowModDistribution", true);
            JSONObject logo = object.optJSONObject("logo");
            iconUrl = logo == null ? null : firstNonEmpty(
                    emptyToNull(stringValue(logo, "thumbnailUrl")),
                    emptyToNull(stringValue(logo, "url")));
            latestFiles = new ArrayList<>();
            JSONArray files = object.optJSONArray("latestFiles");
            if (files != null) {
                for (int i = 0; i < files.length(); i++) {
                    JSONObject file = files.optJSONObject(i);
                    if (file != null) latestFiles.add(new FileInfo(file, id));
                }
            }
        }
    }

    public static final class Page {
        public final List<Project> projects;
        public final int totalCount;
        public final int resultCount;

        private Page(List<Project> projects, int totalCount, int resultCount) {
            this.projects = projects;
            this.totalCount = totalCount;
            this.resultCount = resultCount;
        }
    }

    private final OkHttpClient client;
    private final OkHttpClient downloadClient;
    private final String apiKey;

    public CurseForgeApi(String apiKey) {
        if (apiKey == null || apiKey.trim().isEmpty()) {
            throw new IllegalArgumentException("A CurseForge API key is required");
        }
        this.apiKey = apiKey.trim();
        // Both clients handle redirects explicitly so x-api-key cannot follow to another host.
        this.client = new OkHttpClient.Builder()
                .connectTimeout(20, TimeUnit.SECONDS)
                .readTimeout(30, TimeUnit.SECONDS)
                .writeTimeout(30, TimeUnit.SECONDS)
                .followRedirects(false)
                .followSslRedirects(false)
                .build();
        this.downloadClient = client.newBuilder()
                .readTimeout(60, TimeUnit.SECONDS)
                .build();
    }

    /** Returns one page of Bedrock projects. Index is zero based. */
    public Page search(ResourceType type, int index) throws IOException {
        Category category = resolveCategory(type);
        HttpUrl url = apiUrl("mods/search").newBuilder()
                .addQueryParameter("gameId", String.valueOf(BEDROCK_GAME_ID))
                .addQueryParameter("pageSize", String.valueOf(PAGE_SIZE))
                .addQueryParameter("index", String.valueOf(Math.max(0, index)))
                .addQueryParameter("sortField", "2")
                .addQueryParameter("sortOrder", "desc")
                .addQueryParameter(category.isClass ? "classId" : "categoryId", String.valueOf(category.id))
                .build();
        JSONObject root = getJson(url);
        JSONArray data = root.optJSONArray("data");
        List<Project> projects = new ArrayList<>();
        if (data != null) {
            for (int i = 0; i < data.length(); i++) {
                JSONObject object = data.optJSONObject(i);
                if (object != null) projects.add(new Project(object));
            }
        }
        JSONObject pagination = root.optJSONObject("pagination");
        int total = pagination == null ? projects.size() : pagination.optInt("totalCount", projects.size());
        int result = pagination == null ? projects.size() : pagination.optInt("resultCount", projects.size());
        return new Page(projects, total, result);
    }

    /**
     * Finds the newest directly importable file for a project. If search metadata has no usable
     * file, the project's file list is queried. A null download URL is never replaced with a
     * guessed CDN URL because that can bypass an author's distribution setting.
     */
    public FileInfo findDownload(Project project, ResourceType type) throws IOException {
        if (!project.allowModDistribution) {
            throw new IOException("This project does not allow automated downloads. Open its CurseForge page to download it manually.");
        }
        FileInfo latest = chooseFile(project.latestFiles, type);
        if (latest != null && latest.downloadUrl != null) return latest;

        HttpUrl filesUrl = apiUrl("mods/" + project.id + "/files").newBuilder()
                .addQueryParameter("index", "0")
                .addQueryParameter("pageSize", String.valueOf(PAGE_SIZE))
                .build();
        JSONObject root = getJson(filesUrl);
        JSONArray data = root.optJSONArray("data");
        List<FileInfo> files = new ArrayList<>(project.latestFiles);
        if (data != null) {
            for (int i = 0; i < data.length(); i++) {
                JSONObject object = data.optJSONObject(i);
                if (object != null) files.add(new FileInfo(object, project.id));
            }
        }

        FileInfo selected = chooseFile(files, type);
        if (selected == null) selected = latest;
        if (selected == null) {
            throw new IOException("No directly importable Bedrock file (.mcpack, .mcaddon, .mcworld, or .mctemplate) was found for " + project.name + ".");
        }
        if (selected.downloadUrl == null) {
            String resolved = resolveDownloadUrlFor(selected);
            selected = new FileInfo(selected, resolved);
        }
        return selected;
    }

    /** Downloads to a temporary file and atomically renames it only after a complete response. */
    public void download(FileInfo file, File destination) throws IOException {
        if (file.downloadUrl == null || file.downloadUrl.trim().isEmpty()) {
            throw new IOException("CurseForge did not provide a download URL for this file.");
        }
        if (!destination.getParentFile().exists() && !destination.getParentFile().mkdirs()) {
            throw new IOException("Could not create the download directory.");
        }
        File partial = new File(destination.getParentFile(), destination.getName() + ".part");
        if (partial.exists() && !partial.delete()) {
            throw new IOException("Could not replace the previous partial download.");
        }

        boolean complete = false;
        try {
            HttpUrl current = HttpUrl.parse(file.downloadUrl);
            if (current == null) throw new IOException("CurseForge returned an invalid download URL.");
            int redirects = 0;
            while (true) {
                validateDownloadUrl(current);
                Request.Builder builder = new Request.Builder()
                        .url(current)
                        .header("Accept", "*/*")
                        .header("User-Agent", USER_AGENT);
                if (shouldSendApiKey(current)) builder.header("x-api-key", apiKey);
                try (Response response = downloadClient.newCall(builder.build()).execute()) {
                    if (isRedirect(response.code())) {
                        if (++redirects > 5) throw new IOException("Too many download redirects.");
                        String location = response.header("Location");
                        if (location == null) throw new IOException("Download redirect had no location.");
                        HttpUrl next = current.resolve(location);
                        if (next == null) throw new IOException("Download redirect was invalid.");
                        current = next;
                        continue;
                    }
                    if (!response.isSuccessful()) {
                        throw downloadError(response.code());
                    }
                    String contentType = response.header("Content-Type", "").toLowerCase(Locale.ROOT);
                    if (contentType.contains("text/html") || contentType.contains("application/json")) {
                        throw new IOException("CurseForge returned an error page instead of the resource file.");
                    }
                    ResponseBody body = response.body();
                    if (body == null) throw new IOException("Download returned an empty response.");
                    long written = 0;
                    try (InputStream input = body.byteStream();
                         FileOutputStream output = new FileOutputStream(partial)) {
                        byte[] buffer = new byte[16 * 1024];
                        int read;
                        while ((read = input.read(buffer)) != -1) {
                            output.write(buffer, 0, read);
                            written += read;
                        }
                        output.getFD().sync();
                    }
                    if (file.fileLength > 0 && written != file.fileLength) {
                        throw new IOException("Download was incomplete (" + written + " of " + file.fileLength + " bytes).");
                    }
                    if (written == 0) throw new IOException("Downloaded file was empty.");
                    break;
                }
            }
            if (destination.exists() && !destination.delete()) {
                throw new IOException("Could not replace an existing download.");
            }
            if (!partial.renameTo(destination)) {
                throw new IOException("Could not finish saving the download.");
            }
            complete = true;
        } finally {
            if (!complete && partial.exists()) partial.delete();
        }
    }

    public static boolean isImportable(String fileName) {
        if (fileName == null) return false;
        String lower = fileName.toLowerCase(Locale.ROOT);
        return lower.endsWith(".mcpack") || lower.endsWith(".mcaddon")
                || lower.endsWith(".mcworld") || lower.endsWith(".mctemplate");
    }

    /** Keeps the extension recognizable by IntentHandler and prevents path traversal. */
    public static String sanitizeFileName(String value) {
        String name = value == null ? "resource" : value.replace('\\', '/');
        int slash = name.lastIndexOf('/');
        if (slash >= 0) name = name.substring(slash + 1);
        name = name.replaceAll("[^A-Za-z0-9._-]", "_");
        name = name.replaceAll("_+", "_");
        if (name.length() > 150) {
            String extension = "";
            int dot = name.lastIndexOf('.');
            if (dot > 0 && name.length() - dot <= 12) extension = name.substring(dot);
            name = name.substring(0, 150 - extension.length()) + extension;
        }
        if (name.isEmpty() || name.equals(".") || name.equals("..")) name = "resource";
        return name;
    }

    private static FileInfo chooseFile(List<FileInfo> files, ResourceType type) {
        List<FileInfo> candidates = new ArrayList<>();
        for (FileInfo file : files) {
            if (file == null || !file.available) continue;
            String name = firstNonEmpty(file.fileName, file.displayName);
            if (isImportable(name)) candidates.add(file);
        }
        Collections.sort(candidates, new Comparator<FileInfo>() {
            @Override
            public int compare(FileInfo left, FileInfo right) {
                int date = right.fileDate.compareTo(left.fileDate);
                if (date != 0) return date;
                int extension = extensionScore(right, type) - extensionScore(left, type);
                if (extension != 0) return extension;
                return Long.compare(right.id, left.id);
            }
        });
        return candidates.isEmpty() ? null : candidates.get(0);
    }

    private static int extensionScore(FileInfo file, ResourceType type) {
        String name = firstNonEmpty(file.fileName, file.displayName).toLowerCase(Locale.ROOT);
        if (type == ResourceType.MAPS) {
            if (name.endsWith(".mcworld") || name.endsWith(".mctemplate")) return 4;
            if (name.endsWith(".mcaddon")) return 2;
            return 1;
        }
        if (type == ResourceType.ADDONS) {
            if (name.endsWith(".mcaddon")) return 4;
            if (name.endsWith(".mcpack")) return 3;
            return 1;
        }
        if (name.endsWith(".mcpack")) return 4;
        if (name.endsWith(".mcaddon")) return 3;
        return 1;
    }

    private Category resolveCategory(ResourceType type) throws IOException {
        List<Category> classes = loadCategories(true);
        Category match = findCategory(classes, type);
        if (match == null) {
            // Some CurseForge games expose a content class as a regular category instead.
            match = findCategory(loadCategories(false), type);
        }
        if (match == null) {
            throw new IOException("CurseForge did not return a Bedrock " + type.getDisplayName()
                    + " category. Check that the API key has access to Minecraft Bedrock.");
        }
        return match;
    }

    private List<Category> loadCategories(boolean classesOnly) throws IOException {
        HttpUrl.Builder builder = apiUrl("categories").newBuilder()
                .addQueryParameter("gameId", String.valueOf(BEDROCK_GAME_ID));
        if (classesOnly) builder.addQueryParameter("classesOnly", "true");
        JSONObject root = getJson(builder.build());
        JSONArray data = root.optJSONArray("data");
        List<Category> categories = new ArrayList<>();
        if (data != null) {
            for (int i = 0; i < data.length(); i++) {
                JSONObject object = data.optJSONObject(i);
                if (object != null) categories.add(new Category(object));
            }
        }
        return categories;
    }

    private static Category findCategory(List<Category> categories, ResourceType type) {
        Category best = null;
        int bestScore = -1;
        for (Category category : categories) {
            if (category.gameId > 0 && category.gameId != BEDROCK_GAME_ID) continue;
            String name = canonical(category.name);
            String slug = canonical(category.slug);
            int score = categoryScore(name, slug, type);
            if (score <= 0) continue;
            // Prefer a class when both a class and a child category have the same name.
            if (category.isClass) score += 1;
            if (score > bestScore) {
                best = category;
                bestScore = score;
            }
        }
        return best;
    }

    private static int categoryScore(String name, String slug, ResourceType type) {
        Set<String> exact;
        Set<String> partial;
        if (type == ResourceType.PACKS) {
            exact = setOf("texturepacks", "texturepack", "resourcepacks", "resourcepack");
            partial = setOf("texture", "resource");
        } else if (type == ResourceType.ADDONS) {
            exact = setOf("addons", "addon", "behaviorpacks", "behaviorpack");
            partial = setOf("addon", "behavior");
        } else {
            exact = setOf("maps", "map", "worlds", "world");
            partial = setOf("map", "world");
        }
        if (exact.contains(name) || exact.contains(slug)) return 100;
        for (String token : partial) {
            if (name.contains(token) || slug.contains(token)) return 10;
        }
        return 0;
    }

    private String resolveDownloadUrlFor(FileInfo file) throws IOException {
        HttpUrl url = apiUrl("mods/" + file.modId + "/files/" + file.id + "/download-url");
        JSONObject root = getJson(url);
        String value = stringValue(root, "data");
        if (value.trim().isEmpty() || "null".equalsIgnoreCase(value)) {
            throw new IOException("This project does not allow automated downloads. Open its CurseForge page to download it manually.");
        }
        return value;
    }

    private JSONObject getJson(HttpUrl url) throws IOException {
        HttpUrl current = url;
        int redirects = 0;
        while (true) {
            validateApiUrl(current);
            Request request = new Request.Builder()
                    .url(current)
                    .header("Accept", "application/json")
                    .header("User-Agent", USER_AGENT)
                    .header("x-api-key", apiKey)
                    .build();
            try (Response response = client.newCall(request).execute()) {
                if (isRedirect(response.code())) {
                    if (++redirects > 5) throw new IOException("Too many CurseForge API redirects.");
                    String location = response.header("Location");
                    if (location == null) throw new IOException("CurseForge API redirect had no location.");
                    HttpUrl next = current.resolve(location);
                    if (next == null) throw new IOException("CurseForge API redirect was invalid.");
                    current = next;
                    continue;
                }
                if (!response.isSuccessful()) throw apiError(response.code());
                ResponseBody body = response.body();
                if (body == null) throw new IOException("CurseForge returned an empty response.");
                try {
                    return new JSONObject(body.string());
                } catch (JSONException e) {
                    throw new IOException("CurseForge returned invalid JSON.", e);
                }
            }
        }
    }

    private static IOException apiError(int code) {
        if (code == 401 || code == 403) {
            return new IOException("CurseForge rejected the request (HTTP " + code
                    + "). Check your API key and the project's download permissions.");
        }
        if (code == 429) return new IOException("CurseForge rate limit reached. Try again shortly.");
        return new IOException("CurseForge request failed (HTTP " + code + ").");
    }

    private static IOException downloadError(int code) {
        if (code == 401 || code == 403) {
            return new IOException("The download was rejected (HTTP " + code
                    + "). Check your CurseForge API key or the author's download permissions.");
        }
        if (code == 404) return new IOException("The CurseForge file could not be found (HTTP 404).");
        return new IOException("Download failed (HTTP " + code + ").");
    }

    private static boolean shouldSendApiKey(HttpUrl url) {
        String host = url.host().toLowerCase(Locale.ROOT);
        return "api.curseforge.com".equals(host) || CDN_HOSTS.contains(host);
    }

    private static void validateApiUrl(HttpUrl url) throws IOException {
        if (!"https".equalsIgnoreCase(url.scheme()) || !"api.curseforge.com".equals(url.host())) {
            throw new IOException("CurseForge API redirected to an unapproved host.");
        }
    }

    private static void validateDownloadUrl(HttpUrl url) throws IOException {
        if (!"https".equalsIgnoreCase(url.scheme())) {
            throw new IOException("Only HTTPS CurseForge downloads are allowed.");
        }
        String host = url.host().toLowerCase(Locale.ROOT);
        if (!"api.curseforge.com".equals(host) && !CDN_HOSTS.contains(host)) {
            throw new IOException("Download host is not a CurseForge host: " + host);
        }
    }

    private static boolean isRedirect(int code) {
        return code == 301 || code == 302 || code == 303 || code == 307 || code == 308;
    }

    private static HttpUrl apiUrl(String path) {
        HttpUrl base = HttpUrl.parse(API_ROOT + path);
        if (base == null) throw new IllegalStateException("Invalid CurseForge API URL");
        return base;
    }

    private static String canonical(String value) {
        return value == null ? "" : value.toLowerCase(Locale.ROOT).replaceAll("[^a-z0-9]", "");
    }

    private static Set<String> setOf(String... values) {
        Set<String> result = new HashSet<>();
        Collections.addAll(result, values);
        return result;
    }

    private static String stringValue(JSONObject object, String key) {
        Object value = object.opt(key);
        if (value == null || value == JSONObject.NULL) return "";
        return String.valueOf(value);
    }

    private static String fileNameFromUrl(String value) {
        if (value == null) return "";
        try {
            HttpUrl url = HttpUrl.parse(value);
            if (url == null || url.pathSegments().isEmpty()) return "";
            return url.pathSegments().get(url.pathSegments().size() - 1);
        } catch (IllegalArgumentException e) {
            return "";
        }
    }

    private static String firstNonEmpty(String first, String second) {
        return first == null || first.isEmpty() ? (second == null ? "" : second) : first;
    }

    private static String emptyToNull(String value) {
        return value == null || value.trim().isEmpty() || "null".equalsIgnoreCase(value.trim())
                ? null : value.trim();
    }
}
