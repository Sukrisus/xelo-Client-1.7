package com.origin.launcher.fragments;

import com.origin.launcher.manager.CurseForgeApi;

/** Bedrock texture/resource packs from CurseForge. */
public class ResourcePacksFragment extends CurseForgeResourceFragment {
    @Override
    protected CurseForgeApi.ResourceType getResourceType() {
        return CurseForgeApi.ResourceType.PACKS;
    }
}
