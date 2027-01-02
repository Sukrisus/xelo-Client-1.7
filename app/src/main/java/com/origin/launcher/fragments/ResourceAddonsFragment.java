package com.origin.launcher.fragments;

import com.origin.launcher.manager.CurseForgeApi;

/** Bedrock addons from CurseForge. */
public class ResourceAddonsFragment extends CurseForgeResourceFragment {
    @Override
    protected CurseForgeApi.ResourceType getResourceType() {
        return CurseForgeApi.ResourceType.ADDONS;
    }
}
