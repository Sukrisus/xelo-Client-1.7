package com.origin.launcher.Launcher;
import org.junit.Test;
import static org.junit.Assert.*;
public class RuntimeCompatibilityTest {
    @Test public void supportsVerifiedAllocatorReleases() {
        for (String version : new String[]{"1.26.70.3", "1.26.70", "1.26.71", "1.26.71.01", "1.26.71.1"})
            assertTrue(version, RuntimeCompatibility.usesRuntimeBootstrap(version));
    }
    @Test public void leavesOtherReleasesOnExistingPath() {
        for (String version : new String[]{null, "", "1.21.130", "1.26.62", "1.26.72", "1.26.710", "1.26.71beta", "1.26.71.1.9"})
            assertFalse(String.valueOf(version), RuntimeCompatibility.usesRuntimeBootstrap(version));
    }
}
