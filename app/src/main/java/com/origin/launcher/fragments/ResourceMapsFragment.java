package com.origin.launcher.fragments;

import com.origin.launcher.manager.CurseForgeApi;

/** Bedrock maps and world templates from CurseForge. */
public class ResourceMapsFragment extends CurseForgeResourceFragment {
    @Override
    protected CurseForgeApi.ResourceType getResourceType() {
        return CurseForgeApi.ResourceType.MAPS;
    }
}
