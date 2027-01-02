package com.origin.launcher.dialogs;

import android.content.Context;
import android.media.AudioAttributes;
import android.media.SoundPool;
import android.os.Handler;
import android.os.Looper;

import com.origin.launcher.R;

import java.util.HashMap;
import java.util.HashSet;
import java.util.Map;
import java.util.Set;

public final class ModMenuSound {
    private static final long RELEASE_DELAY_MS = 2500L;

    private final SoundPool soundPool;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Map<Integer, Integer> resourceToSample = new HashMap<>();
    private final Map<Integer, Integer> sampleToResource = new HashMap<>();
    private final Set<Integer> loadedResources = new HashSet<>();
    private final Set<Integer> pendingResources = new HashSet<>();
    private boolean released;
    private boolean enableSoundEnabled;
    private boolean startMenuSoundEnabled;
    private boolean normalClickSoundEnabled;

    public ModMenuSound(Context context) {
        this(context, true, true, true);
    }

    public ModMenuSound(Context context, boolean enableSoundEnabled,
                        boolean startMenuSoundEnabled, boolean normalClickSoundEnabled) {
        this.enableSoundEnabled = enableSoundEnabled;
        this.startMenuSoundEnabled = startMenuSoundEnabled;
        this.normalClickSoundEnabled = normalClickSoundEnabled;
        AudioAttributes attributes = new AudioAttributes.Builder()
                .setUsage(AudioAttributes.USAGE_GAME)
                .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                .build();
        soundPool = new SoundPool.Builder()
                .setMaxStreams(4)
                .setAudioAttributes(attributes)
                .build();
        soundPool.setOnLoadCompleteListener((pool, sampleId, status) -> onLoadComplete(sampleId, status));
        load(context, R.raw.xenable);
        load(context, R.raw.xstartmenu);
        load(context, R.raw.xnormal);
    }

    private void load(Context context, int resource) {
        int sampleId = soundPool.load(context, resource, 1);
        if (sampleId == 0) return;
        resourceToSample.put(resource, sampleId);
        sampleToResource.put(sampleId, resource);
    }

    private synchronized void onLoadComplete(int sampleId, int status) {
        if (released || status != 0) return;
        Integer resource = sampleToResource.get(sampleId);
        if (resource == null) return;
        loadedResources.add(resource);
        if (pendingResources.remove(resource)) playSample(resource);
    }

    public synchronized void setEnableSoundEnabled(boolean enabled) {
        enableSoundEnabled = enabled;
        if (!enabled) pendingResources.remove(R.raw.xenable);
    }

    public synchronized void setStartMenuSoundEnabled(boolean enabled) {
        startMenuSoundEnabled = enabled;
        if (!enabled) pendingResources.remove(R.raw.xstartmenu);
    }

    public synchronized void setNormalClickSoundEnabled(boolean enabled) {
        normalClickSoundEnabled = enabled;
        if (!enabled) pendingResources.remove(R.raw.xnormal);
    }

    public synchronized void playEnable() {
        play(R.raw.xenable);
    }

    public synchronized void playStartMenu() {
        play(R.raw.xstartmenu);
    }

    public synchronized void playNormal() {
        play(R.raw.xnormal);
    }

    private boolean isResourceEnabled(int resource) {
        if (resource == R.raw.xenable) return enableSoundEnabled;
        if (resource == R.raw.xstartmenu) return startMenuSoundEnabled;
        if (resource == R.raw.xnormal) return normalClickSoundEnabled;
        return false;
    }

    private void play(int resource) {
        if (released || !isResourceEnabled(resource)) return;
        if (loadedResources.contains(resource)) {
            playSample(resource);
        } else {
            pendingResources.add(resource);
        }
    }

    private void playSample(int resource) {
        if (released || !isResourceEnabled(resource)) return;
        Integer sampleId = resourceToSample.get(resource);
        if (sampleId != null) {
            soundPool.play(sampleId, 1f, 1f, 0, 0, 1f);
        }
    }

    public synchronized void release() {
        releaseInternal(false);
    }

    public synchronized void releaseAfterPlayback() {
        releaseInternal(true);
    }

    private void releaseInternal(boolean afterPlayback) {
        if (released) return;
        released = true;
        pendingResources.clear();
        loadedResources.clear();
        resourceToSample.clear();
        sampleToResource.clear();
        if (afterPlayback) {
            handler.postDelayed(soundPool::release, RELEASE_DELAY_MS);
        } else {
            soundPool.release();
        }
    }
}
