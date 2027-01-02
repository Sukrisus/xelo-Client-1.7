package com.origin.launcher.Adapter;

import android.content.Context;
import android.content.res.ColorStateList;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.ImageButton;
import android.widget.LinearLayout;
import android.widget.Spinner;
import android.widget.TextView;

import androidx.annotation.NonNull;
import androidx.core.content.ContextCompat;
import androidx.recyclerview.widget.RecyclerView;

import com.origin.launcher.R;
import com.origin.launcher.Launcher.inbuilt.manager.InbuiltModManager;
import com.origin.launcher.Launcher.inbuilt.model.InbuiltMod;
import com.origin.launcher.Launcher.inbuilt.model.ModIds;
import com.origin.launcher.activity.InbuiltModSettingsActivity;
import com.origin.launcher.animation.DynamicAnim;

import java.util.ArrayList;
import java.util.List;

public class InbuiltModsAdapter extends RecyclerView.Adapter<InbuiltModsAdapter.ViewHolder> {

    public interface OnToggleClickListener {
        void onToggleClick(InbuiltMod mod, boolean enable);
    }

    public interface OnSettingsClickListener {
        void onSettingsClick(InbuiltMod mod);
    }

    private final InbuiltModManager modManager;
    private List<InbuiltMod> mods = new ArrayList<>();
    private OnToggleClickListener onToggleClickListener;
    private OnSettingsClickListener onSettingsClickListener;

    public InbuiltModsAdapter(InbuiltModManager modManager) {
        this.modManager = modManager;
    }

    public void setOnToggleClickListener(OnToggleClickListener listener) {
        this.onToggleClickListener = listener;
    }

    public void setOnSettingsClickListener(OnSettingsClickListener listener) {
        this.onSettingsClickListener = listener;
    }

    public void updateMods(List<InbuiltMod> mods) {
        this.mods = mods;
        notifyDataSetChanged();
    }

    @NonNull
    @Override
    public ViewHolder onCreateViewHolder(@NonNull ViewGroup parent, int viewType) {
        View v = LayoutInflater.from(parent.getContext())
                .inflate(R.layout.item_inbuilt_mod, parent, false);
        return new ViewHolder(v);
    }

    @Override
    public void onBindViewHolder(@NonNull ViewHolder holder, int position) {
        InbuiltMod mod = mods.get(position);
        Context context = holder.itemView.getContext();

        holder.name.setText(mod.getName());
holder.description.setText(mod.getDescription());

        boolean isAdded = modManager.isModAdded(mod.getId());

        if (isAdded) {
            holder.addButton.setText("REMOVE");
            holder.addButton.setBackgroundTintList(
                    ColorStateList.valueOf(
                            ContextCompat.getColor(context, android.R.color.holo_red_light)
                    )
            );
        } else {
            holder.addButton.setText("ADD");
            holder.addButton.setBackgroundTintList(
                    ColorStateList.valueOf(
                            ContextCompat.getColor(context, android.R.color.holo_green_light)
                    )
            );
        }

        holder.configSpinner.setVisibility(View.GONE);
        holder.configSpinner.setOnItemSelectedListener(null);
        holder.configSettingsButton.setVisibility(View.GONE);
        holder.configLabel.setVisibility(View.VISIBLE);
        holder.configLabel.setText(R.string.autosprint_key_label);
        holder.configContainer.setVisibility(View.GONE);

        if (ModIds.hasModuleSettings(mod.getId())) {
            holder.configContainer.setVisibility(View.VISIBLE);
            holder.configLabel.setVisibility(View.GONE);
            holder.configSettingsButton.setVisibility(View.VISIBLE);
            holder.configSettingsButton.setContentDescription(
                    context.getString(R.string.settings_for, mod.getName()));
            holder.configSettingsButton.setOnClickListener(v -> {
                if (onSettingsClickListener != null) {
                    onSettingsClickListener.onSettingsClick(mod);
                } else {
                    InbuiltModSettingsActivity.open(context, mod.getId());
                }
            });
        }

        holder.addButton.setOnClickListener(v -> {
            if (onToggleClickListener != null) {
                onToggleClickListener.onToggleClick(mod, !modManager.isModAdded(mod.getId()));
            }
        });
        DynamicAnim.applyPressScale(holder.addButton);
    }

    @Override
    public int getItemCount() {
        return mods.size();
    }

    static class ViewHolder extends RecyclerView.ViewHolder {
        TextView name, description;
        Button addButton;
        LinearLayout configContainer;
        Spinner configSpinner;
        TextView configLabel;
        ImageButton configSettingsButton;

        ViewHolder(View itemView) {
            super(itemView);
            name = itemView.findViewById(R.id.inbuilt_mod_name);
            description = itemView.findViewById(R.id.inbuilt_mod_description);
            addButton = itemView.findViewById(R.id.inbuilt_mod_add_button);
            configContainer = itemView.findViewById(R.id.config_container);
            configSpinner = itemView.findViewById(R.id.config_spinner);
            configLabel = itemView.findViewById(R.id.config_label);
            configSettingsButton = itemView.findViewById(R.id.config_settings_button);
        }
    }
}