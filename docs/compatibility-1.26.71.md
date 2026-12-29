# Minecraft 1.26.71 Android ARM64

The 1.6.1 launcher routes installed and imported 1.26.71 builds through the existing allocator-first runtime bootstrap, as for 1.26.70. It reads the actual installed package version when launching an installed package.

The built-in WorldEdit implementation targets the locally verified `1.26.71.01_RC0` engine, GNU build ID `fe42af0577971740c92ff18cd32978ef4287d824`. Function addresses and object layout references were compared with the local WorldEdit project's 1.26.71 implementation. Block lookup and world render signatures each match uniquely in the reference ELF. The complete function profile is checked before installing hooks. Different engine build IDs are rejected.

Updated entry points include local/server ticks, player identity, block lookup, world rendering, item identifiers, command packet creation, mine/place actions and game-mode vtables.

Validation: debug APK build, runtime-version unit tests, reference ELF signature validation. This does not establish in-game functionality of every bundled third-party binary mod; the complete launch/world-edit flow still needs a device play test. Existing UI and external mod libraries are retained.
