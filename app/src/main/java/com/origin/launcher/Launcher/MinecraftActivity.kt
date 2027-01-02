package com.origin.launcher.Launcher

import android.content.BroadcastReceiver
import android.content.Intent
import android.content.res.AssetManager
import android.os.Bundle
import android.util.Log
import android.view.InputDevice
import android.view.KeyEvent
import android.view.MotionEvent
import android.widget.Toast
import com.mojang.minecraftpe.MainActivity
import com.origin.launcher.Launcher.inbuilt.overlay.InbuiltOverlayManager
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.NativeModRuntime
import com.origin.launcher.Launcher.inbuilt.manager.ModStateSync
import com.origin.launcher.versions.GameVersion
import com.origin.launcher.utils.FeatureSettings
import java.io.File

open class MinecraftActivity : MainActivity() {

    private lateinit var gameManager: GamePackageManager
    private var overlayManager: InbuiltOverlayManager? = null
    private var modStateReceiver: BroadcastReceiver? = null

    override fun onCreate(savedInstanceState: Bundle?) {
        var launchFailed = false
        var superCalled = false
        try {
            try {
                val versionDir = intent.getStringExtra("MC_PATH")
                val versionCode = intent.getStringExtra("MINECRAFT_VERSION") ?: ""
                val versionDirName = intent.getStringExtra("MINECRAFT_VERSION_DIR") ?: ""
                val isInstalled = intent.getBooleanExtra("IS_INSTALLED", false)
                val isIsolated = FeatureSettings.getInstance().isVersionIsolationEnabled()

                val version = intent.getParcelableExtra<GameVersion>("GAME_VERSION") ?: if (isIsolated && !versionDir.isNullOrEmpty()) {
                    GameVersion(
                        versionDirName,
                        versionCode,
                        versionCode,
                        File(versionDir),
                        isInstalled,
                        MinecraftLauncher.MC_PACKAGE_NAME,
                        ""
                    )
                } else if (!versionCode.isNullOrEmpty()) {
                    GameVersion(
                        versionDirName,
                        versionCode,
                        versionCode,
                        File(versionDir ?: ""),
                        true,
                        MinecraftLauncher.MC_PACKAGE_NAME,
                        ""
                    )
                } else {
                    null
                }

                gameManager = GamePackageManager.getInstance(applicationContext, version)
                Log.d(
                    TAG,
                    "Minecraft launch selected version=${version?.versionCode ?: "installed"}, " +
                        "package=${gameManager.getPackageContext().packageName}, " +
                        "runtimeBootstrap=${gameManager.usesRuntimeBootstrap()}"
                )

                if (gameManager.usesRuntimeBootstrap()) {
                    com.google.android.gms.games.PlayGamesSdk.initialize(applicationContext)
                    gameManager.loadModernRuntime()
                } else {
                    gameManager.loadLibrary("c++_shared")
                }

                try {
                    System.loadLibrary("preloader")
                } catch (e: Exception) {
                    Log.w(TAG, "Failed to load preloader: ${e.message}")
                }

                if (!gameManager.usesRuntimeBootstrap() && !gameManager.loadLibrary("minecraftpe")) {
                    throw RuntimeException("Failed to load libminecraftpe.so")
                }
                NativeModRuntime.setGameProcessReady(true)
                // Install pause/HUD hooks before the first overlay is created. Native
                // resolution fails closed on builds without a unique signature match.
                com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.PauseScreenHook.initialize()
            } catch (e: Exception) {
                Log.e(TAG, "Minecraft launch setup failed", e)
                NativeModRuntime.setGameProcessReady(false)
                Toast.makeText(this, "Failed to load game: ${e.message}", Toast.LENGTH_LONG).show()
                launchFailed = true
            } catch (e: LinkageError) {
                Log.e(TAG, "Minecraft native launch setup failed", e)
                NativeModRuntime.setGameProcessReady(false)
                Toast.makeText(this, "Failed to load game: ${e.message}", Toast.LENGTH_LONG).show()
                launchFailed = true
            }

            if (!launchFailed) {
                com.origin.launcher.Launcher.inbuilt.manager.InbuiltModManager.getInstance(this).applySkinLayers()
            }
            // Android requires this exactly once, including failed native setup.
            superCalled = true
            super.onCreate(savedInstanceState)
            if (launchFailed) {
                finish()
                return
            }
            modStateReceiver = ModStateSync.register(applicationContext)
            MinecraftActivityState.onCreated(this)
        } finally {
            if (!superCalled) {
                superCalled = true
                super.onCreate(savedInstanceState)
            }
        }
    }

    private fun startInbuiltModServices() {
        com.origin.launcher.manager.ThemeManager.getInstance(this)
        com.origin.launcher.Launcher.inbuilt.manager.InbuiltModManager.getInstance(this).applyAllPatches(this)
        overlayManager = InbuiltOverlayManager(this)
        overlayManager?.showEnabledOverlays()
    }

    private fun stopInbuiltModServices() {
        com.origin.launcher.Launcher.inbuilt.manager.InbuiltModManager.getInstance(this).removeAllPatches(this)
        overlayManager?.hideAllOverlays()
        overlayManager = null
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
    }

    override fun onResume() {
        super.onResume()
        MinecraftActivityState.onResumed()

        window.decorView.post {
            if (!isFinishing && !isDestroyed && overlayManager == null) {
                startInbuiltModServices()
            }
        }
    }
    
    override fun usesModernGameRuntime() = ::gameManager.isInitialized && gameManager.usesRuntimeBootstrap()

    override fun dispatchKeyEvent(event: KeyEvent): Boolean {
        overlayManager?.let { manager ->
            if (manager.handleKeyEvent(event.keyCode, event.action)) {
                return true
            }
        }
        return super.dispatchKeyEvent(event)
    }
    
    override fun dispatchTouchEvent(event: MotionEvent): Boolean {
        overlayManager?.handleTouchEvent(event)
        val action = event.actionMasked
        if (event.isFromSource(InputDevice.SOURCE_MOUSE)
                || action == MotionEvent.ACTION_BUTTON_PRESS
                || action == MotionEvent.ACTION_BUTTON_RELEASE) {
            // Some mice deliver button transitions through this callback rather
            // than dispatchGenericMotionEvent. Keep CPS/touch observers separate.
            overlayManager?.handleMouseEvent(event)
        }
        return super.dispatchTouchEvent(event)
    }

    override fun dispatchGenericMotionEvent(event: MotionEvent): Boolean {
        // Button state can change during MOVE as well as BUTTON_PRESS/RELEASE.
        overlayManager?.handleMouseEvent(event)
        if (event.action == MotionEvent.ACTION_SCROLL) {
            val vScroll = event.getAxisValue(MotionEvent.AXIS_VSCROLL)
            if (vScroll != 0f) {
                overlayManager?.let { manager ->
                    if (manager.handleScrollEvent(vScroll)) {
                        return true
                    }
                }
            }
        }
        return super.dispatchGenericMotionEvent(event)
    }

    override fun onPause() {
        overlayManager?.clearInputState()
        MinecraftActivityState.onPaused()
        super.onPause()
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (!hasFocus) overlayManager?.clearInputState()
    }

    override fun onDestroy() {
        MinecraftActivityState.onDestroyed()
        modStateReceiver?.let { ModStateSync.unregister(applicationContext, it) }
        modStateReceiver = null
        stopInbuiltModServices()
        NativeModRuntime.setGameProcessReady(false)
        super.onDestroy()

        val intent = Intent(applicationContext, com.origin.launcher.activity.MainActivity::class.java)
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_CLEAR_TASK)
        startActivity(intent)

        finishAndRemoveTask()
        android.os.Process.killProcess(android.os.Process.myPid())
    }

    override fun getAssets(): AssetManager {
        return if (::gameManager.isInitialized) {
            gameManager.getAssets()
        } else {
            super.getAssets()
        }
    }

    override fun getFilesDir(): File {
        val mcPath = intent.getStringExtra("MC_PATH")
        val isVersionIsolationEnabled = FeatureSettings.getInstance().isVersionIsolationEnabled()

        return if (isVersionIsolationEnabled && !mcPath.isNullOrEmpty()) {
            val filesDir = File(mcPath, "games/com.mojang")
            if (!filesDir.exists()) {
                filesDir.mkdirs()
            }
            filesDir
        } else {
            super.getFilesDir()
        }
    }
    
    override fun tick() {
        super.tick()
        overlayManager?.tick()
    }

    override fun getDataDir(): File {
        val mcPath = intent.getStringExtra("MC_PATH")
        val isVersionIsolationEnabled = FeatureSettings.getInstance().isVersionIsolationEnabled()

        return if (isVersionIsolationEnabled && !mcPath.isNullOrEmpty()) {
            val dataDir = File(mcPath)
            if (!dataDir.exists()) {
                dataDir.mkdirs()
            }
            dataDir
        } else {
            super.getDataDir()
        }
    }

    override fun getExternalFilesDir(type: String?): File? {
        val mcPath = intent.getStringExtra("MC_PATH")
        val isVersionIsolationEnabled = FeatureSettings.getInstance().isVersionIsolationEnabled()

        return if (isVersionIsolationEnabled && !mcPath.isNullOrEmpty()) {
            val externalDir = if (type != null) {
                File(mcPath, "games/com.mojang/$type")
            } else {
                File(mcPath, "games/com.mojang")
            }
            if (!externalDir.exists()) {
                externalDir.mkdirs()
            }
            externalDir
        } else {
            super.getExternalFilesDir(type)
        }
    }

    override fun getDatabasePath(name: String): File {
        val mcPath = intent.getStringExtra("MC_PATH")
        val isVersionIsolationEnabled = FeatureSettings.getInstance().isVersionIsolationEnabled()

        return if (isVersionIsolationEnabled && !mcPath.isNullOrEmpty()) {
            val dbDir = File(mcPath, "databases")
            if (!dbDir.exists()) {
                dbDir.mkdirs()
            }
            File(dbDir, name)
        } else {
            super.getDatabasePath(name)
        }
    }

    override fun getCacheDir(): File {
        val mcPath = intent.getStringExtra("MC_PATH")
        val isVersionIsolationEnabled = FeatureSettings.getInstance().isVersionIsolationEnabled()

        return if (isVersionIsolationEnabled && !mcPath.isNullOrEmpty()) {
            val cacheDir = File(mcPath, "cache")
            if (!cacheDir.exists()) {
                cacheDir.mkdirs()
            }
            cacheDir
        } else {
            super.getCacheDir()
        }
    }

    companion object {
        private const val TAG = "MinecraftActivity"
    }
}

class ModernMinecraftActivity : MinecraftActivity()
