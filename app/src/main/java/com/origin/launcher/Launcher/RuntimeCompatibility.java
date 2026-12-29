package com.origin.launcher.Launcher;

/** Engine releases whose allocator must be linked before any C++ library. */
public final class RuntimeCompatibility {
    private RuntimeCompatibility() {}
    public static boolean usesRuntimeBootstrap(String version) {
        return version != null && version.matches("1\\.26\\.(70|71)(?:\\.[0-9]+)?");
    }
}
