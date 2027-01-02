package org.levimc.launcher.core.discord;

/** JNI registration target used by the experimental gxcore binary. */
final class DiscordPresenceNative {
    private DiscordPresenceNative() {}

    static native long create(long applicationId);
    static native void update(long handle, String details, String state, long startedAt, String largeImage);
    static native void tick(long handle);
    static native void destroy(long handle);
}
