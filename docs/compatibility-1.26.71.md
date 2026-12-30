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
