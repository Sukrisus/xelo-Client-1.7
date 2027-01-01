# CIT item appearances for Xelo

`libvia.so` retains Xelo's existing library and JNI names, but its native
implementation is now limited to **CIT item textures and custom-name
predicates** from the supplied Java&Coffee 2.1.0 source.

This is not a Java&Coffee or VIA pack converter. It does not integrate CTM,
Java block models, terrain rendering, or the rest of Java&Coffee. The existing
Xelo disabled-launch guard and skin-layer changes are independent of this
module and are preserved.

## What a pack needs

Apply a normal Bedrock resource pack (folder, ZIP, or MCPACK) in Minecraft.
The native loader reads these files below the resolved game files directory:

```
<game files>/resource_packs/
<game files>/minecraftpe/global_resource_packs.json
```

Only packs whose header UUID occurs in `global_resource_packs.json` are
loaded. The legacy `<game files>/global_resource_packs.json` location is also
accepted. Disabled packs are ignored. The example in `resource_pack/` is
documentation only; it is not installed automatically.

CIT rules are read from files below `assets/` whose paths contain
`/optifine/cit/` or `/mcpatcher/cit/`. Only `type=item` rules with a usable
PNG `texture` (or `texture.*` layer) are loaded. Model-only rules are skipped
because Java model conversion is outside this change. CTM paths are skipped
explicitly.

Example:

```properties
# assets/minecraft/optifine/cit/items/ember.properties
type=item
items=minecraft:diamond_sword
texture=./ember.png
nbt.display.Name=Ember Brand
weight=5
```

Put `ember.png` beside that properties file. The parser supports CIT item,
custom-name (`nbt.display.Name` and `components.custom_name`), damage,
stack-size, enchantment, potion, lore, and custom-model-data predicates.
Exact, `pattern:`, `ipattern:`, `regex:`, and `iregex:` name forms are
supported. Advanced predicates need their corresponding game NBT signatures;
the basic item/custom-name path requires the core item and NBT signatures.

## Runtime behavior

The module injects deterministic `cit_*` entries into the real
`textures/item_texture.json` response. Atlas texture paths are virtual
`textures/items/cit_*` paths. The resource hook serves the original PNG bytes
from the active pack for those paths; it does not write a converted pack or
rewrite the user's files.

The item hooks use the fixed-size icon and render-key records and
`std::string_view` resource paths from the supplied CIT implementation. Core
signatures target the MCPE 1.26.70/1.26.71 layouts. Missing or ambiguous core
signatures leave vanilla rendering active. An unknown or unsupported build ID
also disables item hooks rather than guessing at an ABI. Optional
name-transport hooks are installed only when all of their signatures and JSON
helpers resolve.

Diagnostics are written to:

```
<configDir>/logs/runtime.error
```

For Xelo's normal launch this is below `games/com.mojang/via/logs`; isolated
launches use the activity's resolved game directory.

## Validation status

Host tests cover `.properties` parsing, exact/pattern custom-name matching,
active-pack filtering, folder and ZIP/MCPACK reads, atlas injection, virtual
texture reads, and preservation of failed resource reads. Android CI builds
the native module.

No device, logcat, or in-game validation has been performed in this change.
The reported rename behavior must therefore be checked on the device; this
change does not claim that the issue is fixed without that evidence.

## Building

The Android target is `app/src/main/cpp/via/CMakeLists.txt`. It builds
`VIA.cpp`, the CIT parser/runtime, the active-pack reader, the preloader
adapter, and the existing JNI bridge. zlib is used only to read ZIP/MCPACK
entries.

The old `textures/item_textures_via.json` rule format is no longer used.
