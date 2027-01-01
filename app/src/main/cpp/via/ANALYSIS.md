# CIT-only native integration notes

## Scope

The supplied archive is Java&Coffee 2.1.0 source targeting MCPE 1.26.70 and
1.26.71. This module adapts only its CIT item parser, item-fact matching,
item atlas/resource hooks, and optional CIT name-transport hooks. It does not
include the archive's CTM, terrain/tessellation, Java model, or pack-sync
subsystems.

The old VIA JSON rule parser and its `textures/item_textures_via.json` and
`textures/terrain_texture.json` hooks are not compiled.

## Files

| File | Responsibility |
|---|---|
| `src/Cit.h`, `src/Cit.cpp` | CIT `.properties` parser and item-fact matcher. Supports item IDs, textures/layers, name/lore patterns, damage, stack size, enchantments, potions, and custom model data. |
| `src/CitPack.h`, `src/CitPack.cpp` | Read-only folder/ZIP/MCPACK assets, active-UUID filtering, deterministic CIT atlas keys, and bounded in-memory PNG lookup. |
| `src/CitRuntime.h`, `src/CitRuntime.cpp` | CIT item facts, fixed-size icon/render-key records, atlas injection, resource detour, and optional name transport. No CTM or terrain code is included. |
| `src/CitSignatures.hpp` | Item-only AArch64 signatures and the 1.26.71 alternates from the supplied source. |
| `src/VIA.cpp` | Xelo/PL lifecycle, signature resolution, hook installation, active-pack reloads, and diagnostics. The library/JNI names remain compatible. |
| `src/XeloJni.cpp` | Existing `ViaMod.java` JNI bridge. |

## Pack loading

The game files directory is derived from the `configDir` passed by
`ViaMod.java` (`<game files>/via`). Active packs are selected by the header
UUID in `manifest.json` and the UUID array in
`minecraftpe/global_resource_packs.json` (or its legacy sibling). Folder and
ZIP/MCPACK sources are read without modifying them.

Only CIT properties below `assets/` are considered. CTM paths are explicitly
ignored. Model-only rules are reported and skipped. Referenced PNGs are capped
at 16 MiB each and 64 MiB total; properties and manifests have separate caps.

The atlas key is `cit_` plus a deterministic hash of pack UUID, properties
path, and main texture path, with a collision suffix if needed. The loader
emits virtual `textures/items/<key>` paths and keeps the corresponding original
PNG bytes in memory. `findTexture` accepts either the extension-less atlas
spelling or the `.png` resource spelling.

`item_texture.json` reads trigger a metadata fingerprint check. A changed
active-pack list or pack file causes a reload; unchanged reads reuse the
current snapshot. A failed load is not cached as a successful reload.

## Resource and rendering hooks

The resource detour first calls the original function. It then:

1. Serves a virtual CIT PNG through the configured pack reader, if present.
2. Injects CIT entries only into a successful, non-empty real
   `textures/item_texture.json` response.
3. Returns the original result and preserves the original output on failure.
   It does not create a synthetic atlas after a failed read.

The icon and render-key detours use the archive's `IconRecord` (0x38 bytes)
and `RenderFrameKey` (0x20 bytes) return types. Resource paths use
`std::string_view`, matching the supplied CIT engine rather than the old VIA
`std::string` hook signature.

Core item hooks require a recognized MCPE 1.26.70/1.26.71 build ID and unique,
distinct icon getter, render-frame-key, resource-read, typed-NBT containment,
compound lookup, and string lookup signatures. Otherwise vanilla rendering
remains active. Optional advanced NBT and name-transport functions are resolved
independently. If optional name transport is incomplete, the baseline
item-icon path remains active and the limitation is logged.

## Lifecycle and safety

`ViaMod.java` still refuses to load the native library when the mod is disabled
and it has never been loaded. `ViaMod::shutdown` clears CIT rules before
joining the worker, detaches hooks, clears the pack snapshot, and leaves
vanilla behavior in place. The preloader adapter still refuses ambiguous
signature matches.

Diagnostics go to `<configDir>/logs/runtime.error`. Hot-path probe logging in
the adapted runtime is intentionally quiet; lifecycle, pack, and hook failures
are queued to the worker.

## Validation boundary

Host tests exercise parsing, matching, active-pack selection, folder and ZIP
reads, atlas injection, virtual texture lookup, and failed-read preservation.
Android CI builds the target. No device/runtime evidence is available yet, so
these notes do not assert that an in-game rename now changes the texture.
