package com.origin.launcher.Adapter;

import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.widget.ImageView;
import android.widget.TextView;

import androidx.annotation.NonNull;
import androidx.recyclerview.widget.RecyclerView;

import com.bumptech.glide.Glide;
import com.google.android.material.button.MaterialButton;
import com.origin.launcher.R;
import com.origin.launcher.manager.CurseForgeApi;

import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

/** Rectangle cards for every project returned by the current CurseForge page. */
public final class CurseForgeResourceAdapter extends RecyclerView.Adapter<CurseForgeResourceAdapter.ViewHolder> {
    public interface OnDownloadClickListener {
        void onDownload(CurseForgeApi.Project project);
    }

    private final List<CurseForgeApi.Project> projects = new ArrayList<>();
    private final Set<Long> downloading = new HashSet<>();
    private final OnDownloadClickListener listener;

    public CurseForgeResourceAdapter(OnDownloadClickListener listener) {
        this.listener = listener;
    }

    public void setProjects(List<CurseForgeApi.Project> newProjects) {
        projects.clear();
        if (newProjects != null) projects.addAll(newProjects);
        notifyDataSetChanged();
    }

    public void addProjects(List<CurseForgeApi.Project> newProjects) {
        if (newProjects == null || newProjects.isEmpty()) return;
        int start = projects.size();
        projects.addAll(newProjects);
        notifyItemRangeInserted(start, newProjects.size());
    }

    public int size() {
        return projects.size();
    }

    public void setDownloading(long projectId, boolean isDownloading) {
        if (isDownloading) downloading.add(projectId);
        else downloading.remove(projectId);
        notifyDataSetChanged();
    }

    @NonNull
    @Override
    public ViewHolder onCreateViewHolder(@NonNull ViewGroup parent, int viewType) {
        View view = LayoutInflater.from(parent.getContext())
                .inflate(R.layout.item_curseforge_resource, parent, false);
        return new ViewHolder(view);
    }

    @Override
    public void onBindViewHolder(@NonNull ViewHolder holder, int position) {
        CurseForgeApi.Project project = projects.get(position);
        holder.name.setText(project.name);
        holder.description.setText(project.summary == null || project.summary.trim().isEmpty()
                ? holder.itemView.getContext().getString(R.string.no_resource_description)
                : project.summary);
        Glide.with(holder.icon)
                .load(project.iconUrl)
                .placeholder(R.drawable.ic_resource_placeholder)
                .error(R.drawable.ic_resource_placeholder)
                .centerCrop()
                .into(holder.icon);

        boolean busy = downloading.contains(project.id);
        holder.download.setEnabled(!busy);
        holder.download.setText(busy ? R.string.downloading : R.string.download);
        holder.download.setOnClickListener(v -> listener.onDownload(project));
    }

    @Override
    public int getItemCount() {
        return projects.size();
    }

    static final class ViewHolder extends RecyclerView.ViewHolder {
        final ImageView icon;
        final TextView name;
        final TextView description;
        final MaterialButton download;

        ViewHolder(@NonNull View itemView) {
            super(itemView);
            icon = itemView.findViewById(R.id.resource_icon);
            name = itemView.findViewById(R.id.resource_name);
            description = itemView.findViewById(R.id.resource_description);
            download = itemView.findViewById(R.id.resource_download);
        }
    }
}
