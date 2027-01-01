# Minecraft 1.26.71 Android ARM64

The 1.6.1 launcher routes installed and imported 1.26.71 builds through the existing allocator-first runtime bootstrap, as for 1.26.70. It reads the actual installed package version when launching an installed package.

The built-in WorldEdit implementation targets the locally verified `1.26.71.01_RC0` engine, GNU build ID `fe42af0577971740c92ff18cd32978ef4287d824`. Function addresses and object layout references were compared with the local WorldEdit project's 1.26.71 implementation. Block lookup and world render signatures each match uniquely in the reference ELF. The complete function profile is checked before installing hooks. Different engine build IDs are rejected.

Updated entry points include local/server ticks, player identity, block lookup, world rendering, item identifiers, command packet creation, mine/place actions and game-mode vtables.

Validation: debug APK build, runtime-version unit tests, reference ELF signature validation. This does not establish in-game functionality of every bundled third-party binary mod; the complete launch/world-edit flow still needs a device play test. Existing UI and external mod libraries are retained.

## Inbuilt 3D Skin Layers (v1.8.0 port)

The inbuilt `skinlayers3d` library now uses the v1.8.0 game layout and signature tables. It supports ARM64 Minecraft **1.26.66.1**, **1.26.70.3**, and **1.26.71.1**, selected by the running `libminecraftpe.so` GNU build ID:

- 1.26.66.1: `e96ddd68541814923c35460f8b99f27a66c51232`
- 1.26.70.3: `c49cfa3e05869104c8915406b8865945b9d9c8a7`
- 1.26.71.1: `fe42af0577971740c92ff18cd32978ef4287d824`

The 1.26.70.3/1.26.71.1 tables include the moved hook, jsoncpp, paper-doll, and operator-delete addresses. Xelo's JNI entry point and launcher toggle are retained; the upstream LeviLauncher-only mod-menu entry is not registered by this integration. Unsupported build IDs leave vanilla rendering active.

Validation: the downloaded archive matched the published v1.8.0 SHA-256 (`83f72208…cde0efb`); the upstream host suite passed with 694 checks and no failures, including layout/signature consistency, and the game runtime/JNI bridge passed C++20 syntax checks with lightweight preloader/JNI stubs. Device testing on the exact 1.26.70.3 and 1.26.71.1 packages is still required.

## Inbuilt Armor HUD

Armor HUD has launcher/Modules and Mod Menu controls, a shared settings editor, and a customize preview. Its native renderer targets the ARM64 game build ID `fe42af0577971740c92ff18cd32978ef4287d824`; it requires unique signatures in `libminecraftpe.so` and removes partially installed hooks if initialization fails. Other engine builds leave vanilla rendering active. The equipped-item layouts and signatures have not been validated in a device play test, so this is a fail-closed integration rather than a compatibility guarantee.

## Inbuilt Variable Item Appearances (VIA)

The user-supplied `VIA.zip` (MD5 `405600f54542d8ff36de774c7627e649`) is built as `libvia.so` and exposed as the **Variable Item Appearances** entry in Xelo's Modules screen. It is not registered with `pl::modmenu`, does not export `PLGetModRegistration`, and is not added to the in-game Mod Menu pages.

Xelo's `ViaMod` Java class owns the JNI lifecycle and passes `<game filesDir>/via` to the native bridge. For the default debug installation this is `com.origin.launcher.beta/files/games/com.mojang/via`; version-isolated launches use the activity's overridden `MC_PATH/games/com.mojang/via` directory. Diagnostics are written to `<configDir>/logs/runtime.error`. The bridge calls VIA's load/enable/shutdown routines directly and uses Xelo's pinned Preloader `pl_hook`/`pl_unhook` API. The supplied PL registration/menu adapter was intentionally not carried over.

VIA's supplied signatures are resolved only in readable executable mappings of `libminecraftpe.so`; ambiguous matches and failed 16-byte readback checks do not install the required hooks. No matching reference ELF or APK was available in this workspace, so the archive's signatures and object offsets have not been independently validated against a particular Minecraft build. If required signatures cannot be resolved or verified, VIA leaves the required-hook path inactive; this is not a build-ID compatibility guarantee.

Host validation completed: C++20 syntax checks, synthetic shared-library signature/readback tests (including wildcard and ambiguity cases), rule parser/atlas tests, resource-hook tests for rules preservation, extension-less fallback and terrain-atlas injection, and repeated-enable/disable lifecycle tests under ASan/UBSan. GitHub `debug-build` CI and unit tests passed for the VIA integration; in-game/device testing of custom-name renames remains pending.
