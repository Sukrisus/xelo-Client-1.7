# VIA — Variable Item Appearances

`libVIA.so` is a PL-loader mod for Minecraft Bedrock ("Variable Item
Appearances", module id `via.main`). It gives
custom-named items (exact item identifier + exact custom name) replacement
textures driven by `textures/item_textures_via.json` in a resource pack.

## Xelo integration

Xelo builds the same sources as `libvia.so` and keeps its existing
`ViaMod.java` JNI toggle and disabled-launch guard. The PL registration export
is retained for PL-loader builds; Xelo's adapter does not create a duplicate
mod-menu entry.

## Layout

| File | What it is |
|---|---|
| `ANALYSIS.md` | Technical notes: lifecycle, the 16-signature table, hook map, detour behaviour, globals |
| `signature_table.md` | The 16 signature blobs + read-back masks (human-readable) |
| `src/Rules.hpp` / `src/Rules.cpp` | `via::RuleSet`, `hashIdentifierAndName`, `parseRuleSetJson`, `injectRulesIntoAtlas`, including every validation limit and error string |
| `src/VIA.cpp` | The mod entry point: config load/save, worker thread, signature resolution/verification, all 8 detours, name propagation, shutdown |
| `src/signatures.inc.hpp` | The 16 signature strings and expected first-16-bytes masks |
| `include/pl/pl.hpp` | Minimal declarations of the host loader API the mod imports (`pl::memory::resolveSignatures/hook/unhook/readBytes`, `pl::modmenu`, `pl::mod::ModContext`). Replace with the real PL SDK headers for a production build |
| `CMakeLists.txt` | Android/ARM64 shared-library build (see below) |
| `resource_pack/` | Example VIA resource pack: manifest, `textures/item_textures_via.json` rules, placeholder appearance textures, and its own README |

## Rule file format (`textures/item_textures_via.json`)

```json
{
  "format_version": 1,
  "rules": [
    {
      "item_id": "minecraft:netherite_sword",
      "custom_name": "Ember Brand",
      "atlas_key": "via_ember_brand_01",
      "image_path": "textures/items/via/ember_brand"
    },
    {
      "item_id": "minecraft:elytra",
      "custom_name": "Skybound Cloak",
      "atlas_key": "via_skybound_cloak_01",
      "image_path": "textures/items/via/skybound_cloak"
    }
  ]
}
```

- `item_id`: exact item identifier (1–128 chars, no `/`, `\`, control bytes).
- `custom_name`: exact custom (anvil) name (1–512 chars, no `/` or NUL).
- `atlas_key`: atlas key — `via_` + 1–18 chars of `[A-Za-z0-9._-]`, unique.
- `image_path`: normalized `textures/...` path (10–240 chars, no segment
  ``, `.` or `..`, no `.png` suffix).

Older packs using `item` / `name` / `key` / `texture` as field names are
still accepted as aliases.

At most 256 rules; duplicate `(item_id, custom_name)` pairs and duplicate
keys are rejected. On a match the texture is injected into the item atlas
as `texture_data["via_ember_brand_01"] = {"textures":
"textures/items/via/ember_brand"}` and the runtime hooks swap it in for
matching items.

A ready-to-edit example pack lives in `resource_pack/`.

## Config (`<configDir>/config.json`)

`{"version": 1, "enabled": true}` — created on first run; the mod-menu
toggle ("Variable Item Appearances") flips `enabled` and persists it.
Runtime diagnostics go to `<configDir>/logs/runtime.error`.

## Building

Requires the NDK and the PL loader SDK (for the `pl::` headers), plus
nlohmann/json 3.11.3:

```bash
cmake -S . -B build \
  -DCMAKE_TOOLCHAIN_FILE=$NDK/build/cmake/android.toolchain.cmake \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-28 \
  -DNLOHMANN_JSON_INCLUDE_DIR=/path/to/json/single_include \
  -DPL_SDK_INCLUDE_DIR=/path/to/pl-sdk/include
cmake --build build
# -> build/libVIA.so, exporting PLGetModRegistration
```

Without `PL_SDK_INCLUDE_DIR`, the bundled stub header in `include/pl/`
is used (enough to syntax-check / unit-test `Rules.cpp` on a host
compiler; the `pl::` functions then need stub implementations to link).

Host syntax check:

```bash
g++ -std=c++20 -fsyntax-only -I<json-include> -Iinclude -Isrc \
    src/Rules.cpp src/VIA.cpp
```

## Notes

- The 16 Minecraft signatures are version-specific AArch64 byte
  patterns; when the game updates, replace the strings in
  `src/signatures.inc.hpp` (and their read-back masks) — see
  `ANALYSIS.md` §3 for the signature table.
- Game objects are treated as opaque `void*`; the few hard offsets
  (NBT compound at `+0x10`, identifier string at `***+0xf0`, render-key
  fields at `+4`/`+0x10`) are documented in `ANALYSIS.md` §4.
