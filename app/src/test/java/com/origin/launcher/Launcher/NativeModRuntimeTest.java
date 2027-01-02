package com.origin.launcher.Launcher;

import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.InbuiltModsNative;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.NativeModRuntime;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.XeloCore;

import org.junit.After;
import org.junit.Test;

import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

public class NativeModRuntimeTest {
    @After
    public void resetReadiness() {
        NativeModRuntime.setGameProcessReady(false);
    }

    @Test
    public void defersNativeLoadingBeforeGameIsReady() {
        NativeModRuntime.setGameProcessReady(false);
        assertFalse(InbuiltModsNative.loadLibrary());
    }

    @Test
    public void coreStateQueriesAreSafeBeforeGameIsReady() {
        NativeModRuntime.setGameProcessReady(false);
        assertFalse(XeloCore.isHudClearSafe());
        assertFalse(XeloCore.isPauseVisibleSafe());
        assertFalse(XeloCore.shouldShowDisplayModulesSafe());
        assertFalse(XeloCore.isInWorldSafe());
    }

    @Test
    public void displayVisibilityIsLimitedToHudAndPause() {
        assertTrue(XeloCore.shouldShowDisplayModules(true, false));
        assertTrue(XeloCore.shouldShowDisplayModules(false, true));
        assertTrue(XeloCore.shouldShowDisplayModules(true, true));
        assertFalse(XeloCore.shouldShowDisplayModules(false, false));
    }

    @Test
    public void readinessIsExplicitAndResettable() {
        NativeModRuntime.setGameProcessReady(false);
        assertFalse(NativeModRuntime.isGameProcessReady());
        NativeModRuntime.setGameProcessReady(true);
        assertTrue(NativeModRuntime.isGameProcessReady());
        NativeModRuntime.setGameProcessReady(false);
        assertFalse(NativeModRuntime.isGameProcessReady());
    }
}
