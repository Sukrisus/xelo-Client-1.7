package com.origin.launcher.Launcher

import android.content.Context
import android.content.pm.ApplicationInfo
import android.content.pm.PackageManager
import android.content.res.AssetManager
import android.os.Build
import android.util.Log
import com.origin.launcher.versions.GameVersion
import org.levimc.launcher.util.NativeBridgeHelper
import java.io.File
import java.io.FileOutputStream
import java.io.InputStream
import java.io.IOException
import java.nio.file.Files
import java.nio.file.StandardCopyOption
import java.util.zip.ZipFile
import android.annotation.SuppressLint


class GamePackageManager private constructor(private val context: Context, private val version: GameVersion?) {

    private val packageContext: Context
    private val assetManager: AssetManager
    private val nativeLibDir: String
    private val applicationInfo: ApplicationInfo

    private val knownPackages = arrayOf(
        "com.mojang.minecraftpe",
        "com.mojang.minecraftpe.beta",
        "com.mojang.minecraftpe.preview"
    )

    private val requiredLibs = arrayOf(
        "libc++_shared.so",
        "libMediaDecoders_Android.so",
        "libHttpClient.Android.so",
        // Always use the selected Minecraft build's FMOD, never Xelo's copy.
        "libfmod.so",
        "libminecraftpe.so",
    )

    // These libraries have no C++ dependency and can be registered before linking the game.
    private val modernGameLibs = arrayOf("libfmod.so", "libPlayFabMultiplayer.so",
        "libMediaDecoders_Android.so", "libminecraftpe.so")
    // This PR is an opt-in experimental test build; legacy launches keep their loader.
    private val experimentalGxCoreEnabled = true
    // gxcore resolves this library beside libminecraftpe.so during graph setup.
    private val modernExtractLibs = if (experimentalGxCoreEnabled) {
        modernGameLibs + "libMallocRedirect.so"
    } else {
        modernGameLibs
    }

    private var runtimeVersion: String? = version?.versionCode
    fun usesRuntimeBootstrap() = RuntimeCompatibility.usesRuntimeBootstrap(runtimeVersion)

    /** Returns the launch error when the selected modern runtime is PairI-protected. */
    fun pairIProtectionError(): String? {
        if (!usesRuntimeBootstrap()) return null
        return if (File(nativeLibDir, "libpairipcore.so").isFile) {
            PAIR_I_PROTECTION_MESSAGE
        } else {
            null
        }
    }

    private val systemLoadedLibs = arrayOf(
        "libpairipcore.so",
        "libPlayFabMultiplayer.so",
        "libmaesdk.so",
    )

    init {
        val packageName = version?.packageName?.takeIf { it in knownPackages && isPackageInstalled(it) }
            ?: detectGamePackage() ?: throw IllegalStateException("Minecraft not found")
        packageContext = context.createPackageContext(
            packageName,
            0
        )

        if (version == null || version.isInstalled) {
            runtimeVersion = context.packageManager.getPackageInfo(packageName, 0).versionName
                ?: runtimeVersion
        }
        if (version != null && !version.isInstalled) {
            applicationInfo = MinecraftLauncher(context).createFakeApplicationInfo(version, MinecraftLauncher.MC_PACKAGE_NAME)
            nativeLibDir = applicationInfo.nativeLibraryDir
        } else {
            applicationInfo = packageContext.applicationInfo
            nativeLibDir = if (usesRuntimeBootstrap()) {
                val installedDir = File(applicationInfo.nativeLibraryDir)
                if (modernExtractLibs.all { File(installedDir, it).isFile }) {
                    installedDir.absolutePath
                } else {
                    val info = context.packageManager.getPackageInfo(packageName, 0)
                    File(context.codeCacheDir, "minecraft/$packageName/${info.lastUpdateTime}/${getDeviceAbi()}").absolutePath
                }
            } else resolveNativeLibDir()
        }

        extractLibraries()
        assetManager = createAssetManager()
        setupSecurityProvider()
    }

    private fun detectGamePackage(): String? {
        return knownPackages.firstOrNull { isPackageInstalled(it) }
    }

    private fun isPackageInstalled(packageName: String): Boolean {
        return try {
            context.packageManager.getPackageInfo(packageName, 0)
            true
        } catch (e: PackageManager.NameNotFoundException) {
            false
        }
    }

    private fun resolveNativeLibDir(): String {
        val appInfo = packageContext.applicationInfo
        return if (appInfo.splitPublicSourceDirs?.isNotEmpty() == true) {
            val cacheLibDir = File(context.cacheDir, "lib/${getDeviceAbi()}")
            cacheLibDir.mkdirs()
            cacheLibDir.absolutePath
        } else {
            appInfo.nativeLibraryDir
        }
    }

    private fun getDeviceAbi(): String {
        return Build.SUPPORTED_64_BIT_ABIS.firstOrNull {
            it.contains("arm64-v8a") || it.contains("x86_64")
        } ?: Build.SUPPORTED_32_BIT_ABIS.firstOrNull {
            it.contains("armeabi-v7a") || it.contains("x86")
        } ?: (Build.SUPPORTED_ABIS.firstOrNull() ?: "armeabi-v7a")
    }

    private fun extractLibraries() {
        val outputDir = File(nativeLibDir)
        if (usesRuntimeBootstrap() && outputDir == File(packageContext.applicationInfo.nativeLibraryDir)
            && modernExtractLibs.all { File(outputDir, it).isFile }) return
        if (!outputDir.exists()) {
            outputDir.mkdirs()
        }

        if (version != null && !version.isInstalled) {
            val apkPaths = mutableListOf<String>()
            val baseApk = File(applicationInfo.sourceDir)
            if (baseApk.exists()) {
                apkPaths.add(applicationInfo.sourceDir)
            } else {
                Log.w(TAG, "Base APK not found: ${applicationInfo.sourceDir}")
            }
            applicationInfo.splitSourceDirs?.forEach {
                if (File(it).exists()) {
                    apkPaths.add(it)
                } else {
                    Log.w(TAG, "Split APK not found: $it")
                }
            }
            apkPaths.forEach { extractFromApk(it, outputDir, getDeviceAbi()) }
            if (requiredLibs.any { !File(outputDir, it).exists() }) {
                Log.w(TAG, "Primary ABI ${getDeviceAbi()} libraries missing, trying fallback ABIs")
                val fallbackAbis = listOf("arm64-v8a", "armeabi-v7a", "x86_64", "x86")
                fallbackAbis.filter { it != getDeviceAbi() }.forEach { abi ->
                    apkPaths.forEach { extractFromApk(it, outputDir, abi) }
                }
            }
        } else {
            val appInfo = packageContext.applicationInfo
            if (File(appInfo.nativeLibraryDir).exists()) {
                copyFromNativeDir(appInfo.nativeLibraryDir, outputDir)
            }
            val apkPaths = mutableListOf<String>()
            appInfo.sourceDir?.let { apkPaths.add(it) }
            appInfo.splitPublicSourceDirs?.let { apkPaths.addAll(it) }
            apkPaths.forEach { extractFromApk(it, outputDir, getDeviceAbi()) }
        }
        verifyLibraries(outputDir)
    }

    private fun copyFromNativeDir(sourceDir: String, destDir: File) {
        val source = File(sourceDir)
        if (source.canonicalFile == destDir.canonicalFile) return
        if (!source.exists()) {
            Log.w(TAG, "Source native library directory does not exist: $sourceDir")
            return
        }

        (if (usesRuntimeBootstrap()) modernExtractLibs else requiredLibs).forEach { lib ->
            val srcFile = File(source, lib)
            val dstFile = File(destDir, lib)
            if (srcFile.exists() && srcFile.length() > 0) {
                try {
                    srcFile.copyTo(dstFile, overwrite = true)
                    dstFile.setReadable(true)
                    dstFile.setExecutable(true)
                    logFileOperation("Copied", lib)
                } catch (e: Exception) {
                    logFileOperation("Failed to copy", lib, e = e)
                }
            } else {
                Log.w(TAG, "Library $lib not found in $sourceDir")
            }
        }
    }

    private fun extractFromApk(apkPath: String, outputDir: File, abi: String) {
        val apkFile = File(apkPath)
        if (!apkFile.exists()) {
            Log.w(TAG, "APK file does not exist: $apkPath")
            return
        }


        try {
            ZipFile(apkPath).use { zip ->
                val abiPath = "lib/$abi"
                (if (usesRuntimeBootstrap()) modernExtractLibs else requiredLibs).forEach { lib ->
                    val entry = zip.getEntry("$abiPath/$lib")
                    if (entry == null) {
                        return@forEach
                    }
                    val output = File(outputDir, lib)
                    if (output.exists() && output.length() > 0) {
                        return@forEach
                    }
                    val temporary = File.createTempFile(lib, ".tmp", outputDir)
                    try {
                        zip.getInputStream(entry).use { input ->
                            temporary.outputStream().use { out -> input.copyTo(out) }
                        }
                        check(temporary.length() == entry.size && temporary.renameTo(output)) {
                            "Failed to extract $lib"
                        }
                    } finally {
                        temporary.delete()
                    }
                    output.setReadable(true)
                    output.setExecutable(true)
                }
            }
        } catch (e: Exception) {
            Log.w(TAG, "Failed to extract libraries from $apkPath: ${e.message}")
        }
    }

    private fun verifyLibraries(dir: File) {
        val missing = (if (usesRuntimeBootstrap()) modernExtractLibs else requiredLibs).filterNot {
            File(dir, it).let { f -> f.exists() && f.length() > 0 }
        }
        if (missing.isNotEmpty()) {
            Log.w(TAG, "Missing libraries in $dir: ${missing.joinToString()}")
        } else {
            Log.i(TAG, "All libraries verified in $dir")
        }
    }

    private fun logFileOperation(action: String, lib: String, extra: String? = null, e: Exception? = null) {
        val message = buildString {
            append("$action $lib")
            if (extra != null) append(" $extra")
            if (e != null) append(": ${e.message}")
        }
        if (e != null) Log.w(TAG, message) else Log.d(TAG, message)
    }

    private fun createAssetManager(): AssetManager {
        val assets = AssetManager::class.java.newInstance()
        val addAssetPathMethod = AssetManager::class.java.getMethod("addAssetPath", String::class.java)

        val paths = linkedSetOf<String>()

        if (version != null && !version.isInstalled) {
            val baseApk = File(applicationInfo.sourceDir)
            if (baseApk.exists()) {
                paths.add(applicationInfo.sourceDir)
            } else {
                Log.w(TAG, "Base APK for assets not found: ${applicationInfo.sourceDir}")
            }
            applicationInfo.splitSourceDirs?.forEach {
                if (File(it).exists()) {
                    paths.add(it)
                    Log.d(TAG, "Adding split APK for assets: $it")
                } else {
                    Log.w(TAG, "Split APK for assets not found: $it")
                }
            }
        } else {
            paths.add(packageContext.packageResourcePath)
            applicationInfo.splitSourceDirs?.let { paths.addAll(it) }
            val splitPath = packageContext.packageResourcePath.replace("base.apk", "split_install_pack.apk")
            if (File(splitPath).exists()) paths.add(splitPath)
        }

        paths.add(context.packageResourcePath)

        paths.forEach { path ->
            try {
                addAssetPathMethod.invoke(assets, path)
                Log.d(TAG, "Added asset path: $path")
            } catch (e: Exception) {
                Log.w(TAG, "Failed to add asset path $path: ${e.message}")
            }
        }
        return assets
    }

    private fun setupSecurityProvider() {
        Log.d(TAG, "Setting up security provider...")
        try {
            java.security.Security.insertProviderAt(org.conscrypt.Conscrypt.newProvider(), 1)
        } catch (e: Exception) {
            Log.w(TAG, "Conscrypt init failed: ${e.message}")
        }
    }

    fun loadLibrary(name: String): Boolean {
        val libFile = File(nativeLibDir, if (name.startsWith("lib")) name else "lib$name.so")
        val libName = libFile.name
        return if (systemLoadedLibs.contains(libName)) {
            try {
                System.loadLibrary(name.removePrefix("lib").removeSuffix(".so"))
                Log.d(TAG, "Loaded $name as system library")
                true
            } catch (e: Exception) {
                Log.e(TAG, "Failed to load system library $name: ${e.message}")
                false
            } catch (e: LinkageError) {
                Log.e(TAG, "Failed to load system library $name: ${e.message}")
                false
            }
        } else {
            try {
                if (libFile.exists() && libFile.length() > 0) {
                    System.load(libFile.absolutePath)
                    Log.d(TAG, "Loaded $name from $nativeLibDir")
                    true
                } else {
                    Log.w(TAG, "Library $name not found in $nativeLibDir, skipping")
                    false
                }
            } catch (e: Exception) {
                Log.e(TAG, "Failed to load $name: ${e.message}")
                false
            } catch (e: LinkageError) {
                Log.e(TAG, "Failed to load $name: ${e.message}")
                false
            }
        }
    }

    fun loadAllLibraries(excludeLibs: Set<String> = emptySet()) {
        val allLibs = requiredLibs + systemLoadedLibs
        allLibs.forEach { lib ->
            val libName = lib.removePrefix("lib").removeSuffix(".so")
            if (excludeLibs.contains(libName) || excludeLibs.contains(lib)) {
                Log.d(TAG, "Skipping excluded library: $libName")
                return@forEach
            }
            if (!loadLibrary(libName)) {
                Log.e(TAG, "Failed to load required library $libName")
            }
        }
    }

    private external fun linkRuntime(libraryPath: String)
    private external fun redirectAllocator(libraryName: String)

    private val bundledTelemetryPathValue by lazy {
        if (experimentalGxCoreEnabled && usesRuntimeBootstrap()) {
            gxcoreLibraryPath("libmaesdk.so")
        } else {
            null
        }
    }
    private val bundledMediaPathValue by lazy {
        if (experimentalGxCoreEnabled && usesRuntimeBootstrap()) {
            gxcoreLibraryPath("libMediaDecoders_Android.so")
        } else {
            null
        }
    }

    fun getBundledTelemetryPath(): String? = bundledTelemetryPathValue
    fun getBundledMediaPath(): String? = bundledMediaPathValue

    private fun gxcoreLibraryPath(fileName: String): String {
        val directory = File(context.codeCacheDir, "gxcore-runtime")
        val target = File(directory, fileName)
        if (target.isFile && target.length() > 0 && !target.canWrite()) {
            return target.absolutePath
        }
        if (!directory.isDirectory && !directory.mkdirs() && !directory.isDirectory) {
            throw IOException("Unable to create the gxcore library cache")
        }

        val bundle = File(context.applicationInfo.nativeLibraryDir, "libgxcore.so")
        if (!bundle.isFile || bundle.length() == 0L) {
            throw IOException("Experimental libgxcore.so is missing from ${context.applicationInfo.nativeLibraryDir}")
        }
        val staged = File.createTempFile(fileName, ".tmp", directory)
        try {
            GxCoreLibraryBundle.extract(bundle, fileName, staged)
            if (!staged.setReadOnly()) {
                throw IOException("Unable to make $fileName from libgxcore.so read-only")
            }
            Files.move(
                staged.toPath(),
                target.toPath(),
                StandardCopyOption.ATOMIC_MOVE,
                StandardCopyOption.REPLACE_EXISTING
            )
        } finally {
            staged.delete()
        }
        return target.absolutePath
    }

    private fun ensureExperimentalRuntimeLibraries() {
        val target = File(nativeLibDir, "libMallocRedirect.so")
        if (!target.isFile || target.length() == 0L) {
            val bundled = File(context.applicationInfo.nativeLibraryDir, "libMallocRedirect.so")
            if (!bundled.isFile || bundled.length() == 0L) {
                throw IllegalStateException(
                    "libMallocRedirect.so is missing from the Minecraft cache and Xelo's native library directory"
                )
            }
            target.parentFile?.mkdirs()
            bundled.copyTo(target, overwrite = true)
            target.setReadable(true)
            target.setExecutable(true)
            Log.d(TAG, "Staged experimental allocator library at ${target.absolutePath}")
        }
        // gxcore resolves this bare soname itself, so make its selected image
        // available before the native runtime call, even when it was already staged.
        linkRuntime(target.absolutePath)
        System.load(target.absolutePath)
    }

    fun loadModernRuntime() {
        val protectedLib = File(nativeLibDir, "libpairipcore.so")
        Log.d(
            TAG,
            "Modern runtime bootstrap nativeLibDir=$nativeLibDir " +
                "pairipcorePresent=${protectedLib.isFile} " +
                "minecraftPresent=${File(nativeLibDir, "libminecraftpe.so").isFile} " +
                "experimentalGxCore=$experimentalGxCoreEnabled"
        )
        pairIProtectionError()?.let { throw IllegalStateException(it) }
        if (experimentalGxCoreEnabled) {
            loadModernRuntimeWithGxCore()
            return
        }
        loadModernRuntimeLegacy()
    }

    private fun loadModernRuntimeWithGxCore() {
        // linkRuntime is implemented by runtimebootstrap and must be registered
        // before the allocator image is staged or gxcore is entered.
        System.loadLibrary("runtimebootstrap")
        ensureExperimentalRuntimeLibraries()
        val minecraftPath = File(nativeLibDir, "libminecraftpe.so").absolutePath
        val telemetryPath = getBundledTelemetryPath()
        Log.d(
            TAG,
            "Loading experimental gxcore runtime minecraft=$minecraftPath telemetry=$telemetryPath"
        )
        // This must precede every Xelo load of libminecraftpe.so. gxcore performs
        // the allocator/dependency graph setup and rejects an already-loaded game.
        NativeBridgeHelper.loadMinecraftRuntime(minecraftPath, telemetryPath)

        // Match Levi's post-graph initialization: HttpClient, PlayFab, then
        // the telemetry/media images embedded in gxcore. Do not load a second
        // libmaesdk.so from Xelo's own native-library directory.
        System.loadLibrary("HttpClient.Android")
        System.loadLibrary("PlayFabMultiplayer")
        telemetryPath?.let { System.load(it) }
        val mediaPath = getBundledMediaPath()
        if (mediaPath != null) System.load(mediaPath)
        for (lib in arrayOf("libfmod.so", "libMallocRedirect.so", "libminecraftpe.so")) {
            val file = File(nativeLibDir, lib)
            if (!file.isFile || file.length() == 0L) {
                throw IllegalStateException("Missing experimental runtime library: ${file.absolutePath}")
            }
            System.load(file.absolutePath)
            Log.d(TAG, "Loaded experimental runtime library $lib")
        }
        if (!NativeBridgeHelper.bootstrapGxCore()) {
            Log.w(TAG, "Experimental gxcore bootstrap failed; continuing without Discord presence")
        }
    }

    private fun loadModernRuntimeLegacy() {
        System.loadLibrary("runtimebootstrap")
        // Load libMallocRedirect.so globally before any library that pulls in libc++_shared.so
        // (such as libPlayFabMultiplayer.so -> libHttpClient.Android.so -> libc++_shared.so),
        // so all C++ allocations and deallocations use the same allocator.
        linkRuntime("libMallocRedirect.so")
        for (lib in modernGameLibs.dropLast(1)) {
            System.load(File(nativeLibDir, lib).absolutePath)
            // Because these libraries are loaded by absolute path before libminecraftpe.so,
            // Bionic resolves their allocator GOT slots against libc.so (Scudo) instead of
            // libMallocRedirect.so. Redirect them before the game registers its allocator.
            redirectAllocator(lib)
        }
        val minecraftPath = File(nativeLibDir, "libminecraftpe.so").absolutePath
        linkRuntime(minecraftPath)
        // Run JNI_OnLoad on the same instances selected by the Android linker.
        System.loadLibrary("HttpClient.Android")
        System.loadLibrary("maesdk")
        System.load(minecraftPath)
    }

    fun getAssets(): AssetManager = assetManager

    fun getPackageContext(): Context = packageContext

    fun getApplicationInfo(): ApplicationInfo = applicationInfo

    fun getVersionName(): String? {
        return try {
            context.packageManager.getPackageInfo(packageContext.packageName, 0).versionName
        } catch (e: Exception) {
            version?.versionCode
        }
    }

    companion object {
        private const val TAG = "GamePackageManager"
        private const val PAIR_I_PROTECTION_MESSAGE =
            "This installed Minecraft build includes libpairipcore.so protection and cannot be launched directly by Xelo Client."

        @Volatile
        private var instance: GamePackageManager? = null

        @JvmStatic
        fun getInstance(context: Context, version: GameVersion? = null): GamePackageManager {
            return synchronized(this) {
                instance = null // Reset instance to ensure fresh initialization
                instance ?: GamePackageManager(context.applicationContext, version).also { instance = it }
            }
        }

        fun isInitialized() = instance != null
    }
}
