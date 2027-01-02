package com.origin.launcher.fragments;

import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.text.InputType;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;
import android.widget.Toast;

import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import androidx.core.content.FileProvider;
import androidx.recyclerview.widget.LinearLayoutManager;
import androidx.recyclerview.widget.RecyclerView;

import com.google.android.material.button.MaterialButton;
import com.google.android.material.dialog.MaterialAlertDialogBuilder;
import com.origin.launcher.Adapter.CurseForgeResourceAdapter;
import com.origin.launcher.R;
import com.origin.launcher.manager.CurseForgeApi;
import com.origin.launcher.manager.CurseForgeSettings;
import com.origin.launcher.manager.IntentHandler;

import java.io.File;
import java.io.IOException;
import java.net.SocketTimeoutException;
import java.net.UnknownHostException;
import java.util.Collections;
import java.util.HashSet;
import java.util.Set;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/** Shared CurseForge Bedrock catalog used by Packs, Addons, and Maps. */
public abstract class CurseForgeResourceFragment extends BaseThemedFragment {

    private static final String FILE_PROVIDER_SUFFIX = ".fileprovider";

    private final Set<Long> activeDownloads = new HashSet<>();

    private Handler mainHandler;
    private ExecutorService executor;
    private CurseForgeResourceAdapter adapter;
    private RecyclerView resourceList;
    private TextView status;
    private ProgressBar loadingIndicator;
    private MaterialButton loadMore;
    private MaterialButton refresh;
    private MaterialButton apiKeyButton;

    private boolean viewActive;
    private boolean loading;
    private int nextIndex;
    private int totalCount = -1;

    protected abstract CurseForgeApi.ResourceType getResourceType();

    @Nullable
    @Override
    public View onCreateView(@NonNull LayoutInflater inflater, @Nullable ViewGroup container,
                             @Nullable Bundle savedInstanceState) {
        View view = inflater.inflate(R.layout.fragment_curseforge_resources, container, false);
        mainHandler = new Handler(Looper.getMainLooper());
        executor = Executors.newSingleThreadExecutor();
        viewActive = true;

        resourceList = view.findViewById(R.id.curseforge_resource_list);
        status = view.findViewById(R.id.curseforge_status);
        loadingIndicator = view.findViewById(R.id.curseforge_loading);
        loadMore = view.findViewById(R.id.curseforge_load_more);
        refresh = view.findViewById(R.id.curseforge_refresh_button);
        apiKeyButton = view.findViewById(R.id.curseforge_api_key_button);
        TextView title = view.findViewById(R.id.resource_catalog_title);
        title.setText(getResourceType().getDisplayName());

        resourceList.setLayoutManager(new LinearLayoutManager(requireContext()));
        adapter = new CurseForgeResourceAdapter(this::onDownload);
        resourceList.setAdapter(adapter);

        refresh.setOnClickListener(v -> loadPage(true));
        loadMore.setOnClickListener(v -> loadPage(false));
        apiKeyButton.setOnClickListener(v -> showApiKeyDialog());
        return view;
    }

    @Override
    public void onViewCreated(@NonNull View view, @Nullable Bundle savedInstanceState) {
        super.onViewCreated(view, savedInstanceState);
        loadPage(true);
    }

    private void loadPage(boolean reset) {
        if (!viewActive || loading || executor == null) return;
        String apiKey = CurseForgeSettings.getApiKey(requireContext());
        if (apiKey == null || apiKey.trim().isEmpty()) {
            status.setText(R.string.curseforge_add_key_message);
            loadMore.setVisibility(View.GONE);
            return;
        }
        if (reset) {
            nextIndex = 0;
            totalCount = -1;
            adapter.setProjects(Collections.emptyList());
        }
        final int requestIndex = nextIndex;
        final CurseForgeApi api;
        try {
            api = new CurseForgeApi(apiKey);
        } catch (IllegalArgumentException e) {
            status.setText(R.string.curseforge_key_required);
            return;
        }

        loading = true;
        setLoading(true);
        status.setText(R.string.curseforge_loading);
        final Handler handler = mainHandler;
        executor.execute(() -> {
            try {
                CurseForgeApi.Page page = api.search(getResourceType(), requestIndex);
                handler.post(() -> {
                    if (!isCurrentView(handler)) return;
                    loading = false;
                    setLoading(false);
                    if (reset) adapter.setProjects(page.projects);
                    else adapter.addProjects(page.projects);
                    nextIndex = requestIndex + page.projects.size();
                    totalCount = page.totalCount;
                    updateStatus();
                });
            } catch (final Exception error) {
                handler.post(() -> {
                    if (!isCurrentView(handler)) return;
                    loading = false;
                    setLoading(false);
                    showLoadError(error);
                });
            }
        });
    }

    private void updateStatus() {
        if (!viewActive || adapter == null) return;
        int count = adapter.size();
        if (count == 0) {
            status.setText(R.string.curseforge_no_results);
        } else if (totalCount >= 0) {
            status.setText(getString(R.string.curseforge_showing, count, totalCount));
        } else {
            status.setText(count + " Bedrock projects");
        }
        boolean hasMore = totalCount > count && count > 0;
        loadMore.setVisibility(hasMore && !loading ? View.VISIBLE : View.GONE);
    }

    private void setLoading(boolean isLoading) {
        if (!viewActive) return;
        loadingIndicator.setVisibility(isLoading ? View.VISIBLE : View.GONE);
        refresh.setEnabled(!isLoading);
        apiKeyButton.setEnabled(!isLoading);
        loadMore.setEnabled(!isLoading);
    }

    private void showLoadError(Exception error) {
        String message = friendlyError(error);
        status.setText(message);
        boolean hasMore = totalCount > adapter.size() && adapter.size() > 0;
        loadMore.setVisibility(hasMore ? View.VISIBLE : View.GONE);
    }

    private void onDownload(CurseForgeApi.Project project) {
        if (!viewActive || executor == null || activeDownloads.contains(project.id)) return;
        String apiKey = CurseForgeSettings.getApiKey(requireContext());
        if (apiKey == null || apiKey.trim().isEmpty()) {
            showApiKeyDialog();
            return;
        }
        final CurseForgeApi api;
        try {
            api = new CurseForgeApi(apiKey);
        } catch (IllegalArgumentException e) {
            showApiKeyDialog();
            return;
        }

        activeDownloads.add(project.id);
        adapter.setDownloading(project.id, true);
        final Handler handler = mainHandler;
        final Context appContext = requireContext().getApplicationContext();
        executor.execute(() -> {
            try {
                CurseForgeApi.FileInfo file = api.findDownload(project, getResourceType());
                File destination = createDestination(appContext, file, project.id);
                api.download(file, destination);
                handler.post(() -> {
                    if (!isCurrentView(handler)) return;
                    finishDownload(project.id);
                    openResource(destination);
                });
            } catch (final Exception error) {
                handler.post(() -> {
                    if (!isCurrentView(handler)) return;
                    finishDownload(project.id);
                    showDownloadError(project, error);
                });
            }
        });
    }

    private boolean isCurrentView(Handler handler) {
        return viewActive && handler == mainHandler;
    }

    private void finishDownload(long projectId) {
        activeDownloads.remove(projectId);
        if (adapter != null) adapter.setDownloading(projectId, false);
    }

    private File createDestination(Context context, CurseForgeApi.FileInfo file, long projectId) throws IOException {
        File base = context.getExternalFilesDir(null);
        if (base == null) base = context.getFilesDir();
        File directory = new File(base, "downloads");
        if (!directory.exists() && !directory.mkdirs()) {
            throw new IOException("Could not create the download directory.");
        }
        String fileName = file.getSafeFileName();
        if (!CurseForgeApi.isImportable(fileName)) {
            throw new IOException("The downloaded file does not have a Bedrock resource extension.");
        }
        File destination = new File(directory, fileName);
        if (destination.exists()) {
            int dot = fileName.lastIndexOf('.');
            String stem = dot > 0 ? fileName.substring(0, dot) : fileName;
            String extension = dot > 0 ? fileName.substring(dot) : "";
            destination = new File(directory, stem + "-" + projectId + extension);
            int suffix = 2;
            while (destination.exists()) {
                destination = new File(directory, stem + "-" + projectId + "-" + suffix++ + extension);
            }
        }
        return destination;
    }

    private void openResource(File file) {
        try {
            Context context = requireContext();
            Uri uri = FileProvider.getUriForFile(context, context.getPackageName() + FILE_PROVIDER_SUFFIX, file);
            Intent intent = new Intent(Intent.ACTION_VIEW);
            // Explicitly use Xelo's existing resource router, not the Minecraft package directly.
            intent.setClass(requireContext(), IntentHandler.class);
            intent.setDataAndType(uri, "application/octet-stream");
            intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            requireContext().startActivity(intent);
            Toast.makeText(requireContext(),
                    getString(R.string.curseforge_download_success, file.getName()),
                    Toast.LENGTH_LONG).show();
        } catch (Exception e) {
            Toast.makeText(requireContext(), R.string.curseforge_download_error, Toast.LENGTH_LONG).show();
        }
    }

    private void showDownloadError(CurseForgeApi.Project project, Exception error) {
        String message = friendlyError(error) + "\n\n" + getString(R.string.curseforge_manual_download);
        MaterialAlertDialogBuilder builder = new MaterialAlertDialogBuilder(requireContext())
                .setTitle(R.string.curseforge_download_error)
                .setMessage(message)
                .setPositiveButton(R.string.curseforge_ok, null);
        if (project.websiteUrl != null && !project.websiteUrl.isEmpty()) {
            builder.setNeutralButton(R.string.curseforge_project_page, (dialog, which) -> openProjectPage(project));
        }
        builder.show();
    }

    private void openProjectPage(CurseForgeApi.Project project) {
        try {
            Intent intent = new Intent(Intent.ACTION_VIEW, Uri.parse(project.websiteUrl));
            startActivity(intent);
        } catch (Exception e) {
            Toast.makeText(requireContext(), R.string.curseforge_download_error, Toast.LENGTH_SHORT).show();
        }
    }

    private void showApiKeyDialog() {
        if (!viewActive) return;
        Context context = requireContext();
        LinearLayout content = new LinearLayout(context);
        content.setOrientation(LinearLayout.VERTICAL);
        int padding = (int) (20 * context.getResources().getDisplayMetrics().density);
        content.setPadding(padding, padding / 2, padding, 0);

        TextView message = new TextView(context);
        message.setText(R.string.curseforge_key_dialog_message);
        content.addView(message, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));

        EditText input = new EditText(context);
        input.setHint(R.string.curseforge_key_hint);
        input.setSingleLine(true);
        input.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD);
        String existing = CurseForgeSettings.getApiKey(context);
        input.setText(existing);
        input.setSelection(input.length());
        content.addView(input, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));

        new MaterialAlertDialogBuilder(context)
                .setTitle(R.string.curseforge_key_dialog_title)
                .setView(content)
                .setPositiveButton(R.string.curseforge_save, (dialog, which) -> {
                    String key = input.getText().toString().trim();
                    if (key.isEmpty()) {
                        Toast.makeText(context, R.string.curseforge_key_required, Toast.LENGTH_SHORT).show();
                        return;
                    }
                    CurseForgeSettings.saveApiKey(context, key);
                    Toast.makeText(context, R.string.curseforge_key_saved, Toast.LENGTH_SHORT).show();
                    loadPage(true);
                })
                .setNegativeButton(android.R.string.cancel, null)
                .setNeutralButton(R.string.curseforge_remove, (dialog, which) -> {
                    CurseForgeSettings.clearApiKey(context);
                    if (adapter != null) adapter.setProjects(Collections.emptyList());
                    nextIndex = 0;
                    totalCount = -1;
                    status.setText(R.string.curseforge_add_key_message);
                    loadMore.setVisibility(View.GONE);
                })
                .show();
    }

    private static String friendlyError(Exception error) {
        if (error instanceof SocketTimeoutException) {
            return "CurseForge took too long to respond. Check your connection and try again.";
        }
        if (error instanceof UnknownHostException) {
            return "Could not reach CurseForge. Check your network connection.";
        }
        String message = error.getMessage();
        return message == null || message.trim().isEmpty()
                ? "The CurseForge request failed. Try again."
                : message;
    }

    @Override
    public void onDestroyView() {
        viewActive = false;
        loading = false;
        if (mainHandler != null) mainHandler.removeCallbacksAndMessages(null);
        if (executor != null) executor.shutdownNow();
        if (resourceList != null) resourceList.setAdapter(null);
        activeDownloads.clear();
        adapter = null;
        resourceList = null;
        status = null;
        loadingIndicator = null;
        loadMore = null;
        refresh = null;
        apiKeyButton = null;
        executor = null;
        mainHandler = null;
        super.onDestroyView();
    }
}
