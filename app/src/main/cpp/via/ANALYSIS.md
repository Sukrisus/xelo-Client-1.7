# VIA — technical notes

VIA (Variable Item Appearances) is a mod for a PL-style loader running
inside **Minecraft Bedrock (`libminecraftpe.so`)**, built as an ELF64
AArch64 Android shared library (`libVIA.so`, API 28). Its PL-facing export
is `PLGetModRegistration` @0x13400. Xelo's inbuilt build additionally retains
its JNI bridge and uses `libvia.so`. It statically bundles nlohmann/json
3.11.3; application code is in `VIA.cpp` and `Rules.cpp`.

**Purpose — "Variable Item Appearances" (module id `via.main`):** players'
custom-named items (anvil names) can be given replacement textures. Rules
live in a resource-pack file `textures/item_textures_via.json`; when the
game reads that file (or `textures/terrain_texture.json`), the mod
injects `texture_data[key] = {"textures": <path>}` entries into the item
atlas, and runtime hooks then swap the texture for any item whose exact
identifier + exact custom name match a rule.

## 1. Registration and lifecycle

| Symbol | Address | Role |
|---|---|---|
| `PLGetModRegistration` | 0x13400 | sole export; returns registration (guard @0x41370) |
| `pl::mod::detail::load<ViaMod>` | 0x136dc | `load` |
| `pl::mod::detail::enable<ViaMod>` | 0x143ec | `enable` |
| `pl::mod::detail::disable<ViaMod>` | 0x1495c | `disable` → `shutdown()` + return true |
| `pl::mod::detail::unload<ViaMod>` | 0x14974 | `unload` → `shutdown()` + return true |
| `ViaMod::instance()` | 0x134ec | Meyer's singleton (object @0x41388, guard @0x41478) |
| `ViaMod::~ViaMod` | 0x1359c | |

### load (0x136dc)
- `g_configFile = <ModContext::configDir()>/config.json`,
  `g_runtimeFile = <configDir>/logs/runtime.error`; creates `logs/` and
  truncates/creates `runtime.error` (`VIA could not create the runtime
  error directory`, `VIA could not initialize runtime.error`).
- Under `g_configMutex` (@0x412d0): if `config.json` exists it is read
  with a 64 KiB cap (`VIA config exceeds 64 KiB; using defaults without
  overwriting it`), parsed strictly (duplicate-key rejecting callback,
  shared with Rules), must be an object; `version` if present must be
  the number 1 (`VIA config version is unsupported; ...`); `enabled`
  must be bool if present (`VIA config enabled has the wrong type; using
  its default`). Parse failures never overwrite the file. On first run
  (no file) defaults are materialized via `persistConfigLocked()` @0x14cb4,
  which writes `{"version":1,"enabled":<bool>}` to `config.json.tmp`
  and renames it over `config.json` (`VIA config save failed: ...`).
- Publishes an empty rule set; top-level catch logs
  `load exception: %s` / `unknown load exception`. Always returns true.

### enable (0x143ec)
- `installEmptyRules()` @0x1574c (atomic store of `makeEmptyRuleSet()`).
- Registers mod-menu module `via.main`, title "Variable Item Appearances",
  description "Exact item identifier and custom-name texture rules from
  textures/item_textures_via.json.", toggle callback `handleMenuToggle`
  @0x15844 (checks name == `via.main` (len 8), sets `g_enabled`, saves
  config under the mutex; failure logs `VIA Mod Menu toggle failed
  safely`). Registration failure is non-fatal.
- Starts `std::thread` running `ViaMod::worker`. Exceptions log
  `VIA enable exception: <what>` + `VIA enable exception; native loading
  continues without attachment`.

### shutdown (0x19834, used by disable/unload/destructor)
Clears the active flags (`g_nativeActive` @0x474e0, `g_getterActive`
@0x47544, `g_blockItemActive` @0x47540, `g_namePropagationActive`
@0x474f4, `g_resourceActive` @0x4753c, `g_atlasReady` @0x474f8), joins
the worker, unhooks resource/icon/block/key, resets name-propagation
hooks, publishes empty rules, flushes the diagnostic queue to `runtime.error`,
and calls `pl::modmenu::unregisterModule("via.main")`.

## 2. Worker thread (0x15924) — signature stages and hook installation

1. Polls `dlopen("libminecraftpe.so", RTLD_NOW|RTLD_GLOBAL)` every
   100 ms for up to 60 s. Timeout →
   `VIA engine mapping timeout; hooks were not installed`.
2. **Core stage** — `pl::memory::resolveSignatures(span<string,7>,
   "libminecraftpe.so")`; map lookups by the blob strings
   themselves. Missing any of the first six, or any read-back failure,
   is fatal: `VIA required signature resolution failed; hooks were not
   installed`. The block-item icon (#6) is optional: missing/failed →
   `VIA block-item icon signature unresolved; block items remain
   unchanged` and processing continues.
3. **ResourcePackManager stage** — 2 more signatures (#7, #8), verified
   with their own log lines. *No hook is installed on them* and no other function reads the
   stored addresses; on failure:
   `VIA ResourcePackManager path unavailable; using resource contexts`.
   (Alternate context path.)
4. **UI name-propagation stage** — 7 signatures (#9–#15), read-back
   verified as a group, plus `dlsym` of the exported Json helpers
   `_ZNK4Json5ValueixEPKc`, `_ZNK4Json5Value8isStringEv`,
   `_ZNK4Json5Value9asCStringEv`. The three helpers must also share one
   `dladdr` base (engine image) — otherwise the whole UI path is
   disabled with the `...signatures unresolved` /
   `...exported JSON name-property routines unresolved` /
   `VIA UI name propagation unavailable; baseline icon path remains
   active` log trio. Failure here is **non-fatal**: the baseline icon
   hooks of step 6 still install.
5. Stores the NBT helpers (`g_nbtHasTypedTag` @0x47500,
   `g_nbtGetCompound` @0x47508, `g_nbtGetString` @0x47510) and installs the
   **resource-read hook** (priority 200). Failure →
   `VIA resource hook installation failed; no render hook was
   attempted` and the worker only drains errors.
6. ~5 s settle poll of the stop flag, then installs the **icon getter**
   and **render-frame key** hooks. Either failing (or a null trampoline)
   tears down every core hook and logs
   `VIA required icon/render-cache hooks failed; overrides were not
   activated`.
7. Optional **block-item icon hook**; failure logs
   `VIA block-item icon hook failed; block items remain unchanged`.
   Sets `g_getterActive`, then calls `attachNamePropagation`.
8. Drains the diagnostic queue (96 slots @0x41480, write/read counters
   @0x474e4/@0x474e8) into `runtime.error` until shutdown. Top-level
   catches log `VIA attachment exception: ...` /
   `VIA unknown attachment exception`.

`checkSignaturePrefix` @0x182c4(addr, expected[16], label): reads 16 bytes via
`pl::memory::readBytes(addr, 16)` (which returns a `vector<uint8_t>`)
and compares; on mismatch logs
`VIA runtime readback mismatch: <label>` and returns false.

### attachNamePropagation (0x18004)
Stores `g_applyCustomName` @0x47548, `g_setJsonStringProperty` @0x47550,
`g_jsonObjectMember` @0x47558, `g_jsonValueIsString` @0x47560, `g_jsonValueAsCString`
@0x47568, `g_hudStackProbe` @0x47570 from the `Addresses` struct, then
installs (priority 200, unhooking any previous record first):
setBindingsAddress → `g_prevSetBindings` @0x47578,
collectionProducerAddress → @0x47580, hudBindAddress → @0x47588, inventoryUpdateAddress →
@0x47590. All four must succeed and yield non-null trampolines, else
`resetNamePropagationHooks()` @0x19564 + log
`VIA UI name-propagation hooks failed; baseline icon path remains
active`. Success sets `g_namePropagationActive`.

## 3. The 16 signatures

`core_signatures` indices follow construction order in the worker;
each blob resolved through the map, then verified against the listed
first-16-bytes array (exceptions: #4 and #5 share the same expected
bytes @0x5b10 because both lookup functions share a prologue). Full
machine-readable constants are in `src/signatures.inc.hpp`.

| # | Label (checkSignaturePrefix) | Signature blob (.rodata VA) | Expected first 16 bytes (VA) |
|---|---|---|---|
| 0 | icon getter | `0x7da7` `0A ?? ?? F9 ?? ?? ?? ?? E9 03 01 2A E1 03 00 AA ?? ?? ?? F9 ?? ?? ?? ??` | `0x5ca0` `0x0A 0x04 0x40 0xF9 0x4A 0x01 0x00 0xB4 0xE9 0x03 0x01 0x2A 0xE1 0x03 0x00 0xAA` |
| 1 | render-cache key builder | `0x90c8` `?? ?? ?? D1 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? 91 58 D0 3B D5 F3 03 08 AA F6 03 02 2A` | `0x5c80` `0xFF 0x83 0x02 0xD1 0xFD 0x7B 0x06 0xA9 0xF8 0x5F 0x07 0xA9 0xF6 0x57 0x08 0xA9` |
| 2 | resource read | `0x9134` `?? ?? ?? F9 ?? ?? ?? B9 E0 03 08 AA ?? ?? ?? 17 ?? ?? ?? A9 ?? ?? ?? F9 ?? ?? ?? A9 ?? ?? ?? 91` | `0x5c70` `0x08 0x74 0x40 0xF9 0x03 0x08 0x41 0xB9 0xE0 0x03 0x08 0xAA 0x5F 0xEE 0xFF 0x17` |
| 3 | typed NBT containment | `0xb72e` `?? ?? ?? D1 ?? ?? ?? A9 ?? ?? ?? F9 ?? ?? ?? A9 ?? ?? ?? 91 55 D0 3B D5 F4 03 00 AA ?? ?? ?? 91 ?? ?? ?? F9 F3 03 03 2A ?? ?? ?? F8 ?? ?? ?? A9 ?? ?? ?? 91 ?? ?? ?? 94` | `0x5be0` `0xFF 0x83 0x01 0xD1 0xFD 0x7B 0x03 0xA9 0xF5 0x23 0x00 0xF9 0xF4 0x4F 0x05 0xA9` |
| 4 | compound NBT lookup | `0x6b0c` `FF 03 01 D1 FD 7B 02 A9 F4 4F 03 A9 FD 83 00 91 54 D0 3B D5 F3 03 00 AA 00 20 00 91 88 16 40 F9 A8 83 1F F8 E1 8B 00 A9 E1 23 00 91 D1 3E 00 94 68 42 00 91 1F 01 00 EB A0 01 00 54 08 60 40 B9 09 E0 00 91 1F 29 00 71` | `0x5b10` `0xFF 0x03 0x01 0xD1 0xFD 0x7B 0x02 0xA9 0xF4 0x4F 0x03 0xA9 0xFD 0x83 0x00 0x91` |
| 5 | string NBT lookup | `0xa3df` `?? ?? ?? D1 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? 91 54 D0 3B D5 F3 03 00 AA ?? ?? ?? 91 ?? ?? ?? F9 ?? ?? ?? F8 ?? ?? ?? A9 ?? ?? ?? 91 ?? ?? ?? 94 ?? ?? ?? 91 1F 01 00 EB ?? ?? ?? ?? ?? ?? ?? B9 ?? ?? ?? 91 ?? ?? ?? 71 28 01 9F 9A ?? ?? ?? 14` | `0x5b10` `0xFF 0x03 0x01 0xD1 0xFD 0x7B 0x02 0xA9 0xF4 0x4F 0x03 0xA9 0xFD 0x83 0x00 0x91` |
| 6 | block-item icon getter | `0xb01e` `?? ?? ?? A9 ?? ?? ?? F9 ?? ?? ?? A9 ?? ?? ?? 91 ?? ?? ?? F9 F3 03 08 AA ?? ?? ?? ?? E0 03 01 AA` | `0x5bb0` `0xFD 0x7B 0xBD 0xA9 0xF5 0x0B 0x00 0xF9 0xF4 0x4F 0x02 0xA9 0xFD 0x03 0x00 0x91` |
| 7 | ResourcePackManager constructor | `0x9490` `?? ?? ?? D1 ?? ?? ?? A9 ?? ?? ?? F9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? 91 59 D0 3B D5 F6 03 03 2A F5 03 02 AA ?? ?? ?? F9 F3 03 00 AA` | `0x5d00` `0xFF 0x83 0x02 0xD1 0xFD 0x7B 0x05 0xA9 0xF9 0x33 0x00 0xF9 0xF8 0x5F 0x07 0xA9` |
| 8 | ResourcePackManager slot 2 load | `0x782f` `?? ?? ?? D1 ?? ?? ?? A9 ?? ?? ?? F9 ?? ?? ?? 91 53 D0 3B D5 ?? ?? ?? 91 ?? ?? ?? F9 ?? ?? ?? F8 ?? ?? ?? 39 ?? ?? ?? 39` | `0x5b40` `0xFF 0x03 0x01 0xD1 0xFD 0x7B 0x02 0xA9 0xF3 0x1B 0x00 0xF9 0xFD 0x83 0x00 0x91` |
| 9 | renderer-data population | `0xb802` `?? ?? ?? D1 ?? ?? ?? A9 ?? ?? ?? F9 ?? ?? ?? A9 ?? ?? ?? 91 55 D0 3B D5 F4 03 01 AA F3 03 00 AA ?? ?? ?? F9 ?? ?? ?? F8 ?? ?? ?? 39 ?? ?? ?? 71` | `0x5c90` `0xFF 0x43 0x01 0xD1 0xFD 0x7B 0x02 0xA9 0xF5 0x1B 0x00 0xF9 0xF4 0x4F 0x04 0xA9` |
| 10 | any-collection item producer | `0xbde1` `?? ?? ?? D1 ?? ?? ?? A9 ?? ?? ?? F9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? 91 56 D0 3B D5 F3 03 04 AA F4 03 01 AA` | `0x5b20` `0xFF 0xC3 0x03 0xD1 0xFD 0x7B 0x0B 0xA9 0xF7 0x63 0x00 0xF9 0xF6 0x57 0x0D 0xA9` |
| 11 | HUD collection bind | `0x9cda` `?? ?? ?? D1 ?? ?? ?? FD ?? ?? ?? A9 ?? ?? ?? F9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? 91 59 D0 3B D5 ?? ?? ?? 52 F3 03 07 AA` | `0x5b70` `0xFF 0xC3 0x03 0xD1 0xE8 0x53 0x00 0xFD 0xFD 0xFB 0x0A 0xA9 0xF9 0x5F 0x00 0xF9` |
| 12 | HUD visual-stack lookup | `0xbe4d` `?? ?? ?? A9 ?? ?? ?? F9 ?? ?? ?? 91 ?? ?? ?? 91 F3 03 02 2A ?? ?? ?? 96` | `0x5cd0` `0xFD 0x7B 0xBE 0xA9 0xF3 0x0B 0x00 0xF9 0xFD 0x03 0x00 0x91 0x00 0xA0 0x00 0x91` |
| 13 | stationary item update | `0x91a6` `?? ?? ?? FC ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? 91 ?? ?? ?? D1 48 D0 3B D5 F4 03 01 AA F3 03 00 AA ?? ?? ?? F9 ?? ?? ?? F9` | `0x5b80` `0xE8 0x0F 0x19 0xFC 0xFD 0x7B 0x01 0xA9 0xFC 0x6F 0x02 0xA9 0xFA 0x67 0x03 0xA9` |
| 14 | renderer-only custom-name setter | `0x80e2` `?? ?? ?? D1 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? 91 57 D0 3B D5 ?? ?? ?? F9 ?? ?? ?? F8 ?? ?? ?? F9 ?? ?? ?? ?? ?? ?? ?? F9 ?? ?? ?? ?? ?? ?? ?? 39` | `0x5bf0` `0xFF 0xC3 0x04 0xD1 0xFD 0x7B 0x0E 0xA9 0xFC 0x67 0x0F 0xA9 0xF8 0x5F 0x10 0xA9` |
| 15 | UI string-property writer | `0x622f` `?? ?? ?? D1 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? 91 5A D0 3B D5 F5 03 00 AA F7 03 03 AA` | `0x5c20` `0xFF 0x43 0x02 0xD1 0xFD 0x7B 0x04 0xA9 0xFA 0x67 0x05 0xA9 0xF8 0x5F 0x06 0xA9` |


## 4. Detours and game-object offsets

All detours are exception-swallowing: on any exception they set
`g_overrideFault`, queue a message for the worker's diagnostic queue, and run
the original behaviour.

| Detour | Address | Behaviour |
|---|---|---|
| `resourceReadHook(void*, const string* path, string* out)` | 0x16d8c | Calls original. For `textures/item_textures_via.json`: reloads rules through the original reader via `fetchResourceText` @0x18474 (tries the path, then the extension-less `textures/item_textures_via`), `parseRuleSetJson` → publish + bump `g_ruleCacheGeneration` @0x47538 + clear dirty/atlasReady, or publish empty + `VIA rules rejected: <err>`. Seeds an empty result with `{"resource_pack_name":"vanilla","texture_name":"atlas.items","texture_data":{}}`, then `injectRulesIntoAtlas`. For `textures/terrain_texture.json`: injects only when `g_atlasReady`. Injection failure logs `VIA atlas injection skipped: <err>`; exceptions log `VIA resource hook exception...` and preserve the original result. |
| `iconGetterHook(void*, int, int)` | 0x17928 | After original: if getter active + enabled + no fault + atlas ready, `itemIdOf`/`customNameOf` → `RuleSet::find`; on a hit, assigns the rule texture into the returned object's leading `std::string`. Exception → `VIA render override disabled after an exception; vanilla rendering remains active`. |
| `renderFrameKeyHook(void*, void*, int)` | 0x17bac | Same lookup; on a hit writes the key object: texture length (u32) at `+4`, data pointer at `+0x10`. Exception → `...after a render-cache key exception`. |
| `blockItemIconHook(void*, void*, int, int)` | 0x17e00 | Same lookup (identifier may come from a `viewOfGameString` on the block arg); assigns texture string into the returned object. Exception disables block overrides only. |
| `setBindingsHook(void*, void const*)` | 0x18788 | If name transport ready: captures a matching custom name (≤512 chars) into TLS `t_capturedName` (buffer memset 0x20a in the producer path), then calls original. |
| `collectionProducerHook(...)` | 0x189d4 | Runs original, then (capture valid) stamps `#via_custom_name` onto the produced Json via `g_jsonObjectMember`/`g_jsonValueIsString`/`g_jsonValueAsCString` checks + `g_setJsonStringProperty`, calls `g_applyCustomName` after a `g_hudStackProbe` probe, clears the capture. |
| `hudBindHook(...)` | 0x18d40 | Runs original, then applies the same property + `g_applyCustomName` for a rule-matching HUD entry. Exception → `VIA overrides disabled after a HUD name-propagation exception`. |
| `inventoryUpdateHook(void*, void const*)` | 0x19168 | Runs original, then for a matching stationary item calls `g_applyCustomName` and **reads the name back**; mismatch → `VIA overrides disabled after stationary renderer name readback mismatched`; exception → `...after a stationary name-propagation exception`. |

Game-object sweet spots (all `void*`-based in the binary):
- item identifier `std::string` at `***((char*)item+8) + 0xf0`
  (`itemIdOf` @0x18580);
- NBT compound at `item+0x10`; `display` (tag 10, len 7) →
  `Name` (tag 8) else `FilteredName` (tag 8, len 12) via
  nbtHasTypedTagAddress/nbtGetCompoundAddress/nbtGetStringAddress (`customNameOf` @0x185ec);
- `viewOfGameString` @0x18740 decodes a libc++ `std::string` by hand:
  SSO when byte 0 is even (len = byte0>>1, data = obj+1), else
  size word at +8 (must be ≤ 0x1000), data word at +0x10.

## 5. Rules.cpp (0x2dd00–0x30280)

- `DataView { const char* data; size_t size; bool valid; }` — views into
  game strings; `RuleSet::find` @0x2dd78 returns nullptr if either view
  is invalid.
- `hashIdentifierAndName(string_view, string_view)` @0x2dd00 is an FNV-1a variant
  (prime `0x100000001b3`) with initial state `0x14650fb0739d0383`, a
  separator multiply by `0x000306600002e329` applied to the
  pre-final-multiply xor result of the last byte of the first part
  (empty first part → state `0x44bd2bd473ccf799` = init×prime), then the
  second part. This exact form is reproduced in `Rules.cpp`.
- `Rule` (104 bytes): item/name/key/texture strings + cached hash at
  `+0x60`. `RuleSet` keeps `vector<Rule>` plus an open-addressing
  `vector<uint32_t>` bucket index with power-of-two mask and linear
  probing (this implementation uses `unordered_map<uint64_t, vector<…>>`;
  `find` semantics are identical).
- `parseRuleSetJson` @0x2dfac: 1 MiB cap; keys limited to
  {format_version, rules}; `format_version == 1`; `rules` array,
  ≤256 entries; per rule keys ⊆ {item_id, custom_name, atlas_key, image_path}
  (legacy aliases item/name/key/texture also accepted), all four
  required strings. Validations (exact limits/messages in `Rules.cpp`):
  item 1..128 chars, no byte <0x21/`/`/`\`/0x7f; name 1..512 chars, no
  NUL or `/`; key `via_` + 1..18 of `[A-Za-z0-9._-]`; texture 10..240
  chars, `textures/` prefix, no `.png`, normalized (no empty/`.`/`..`
  segments, no ctrl/`\`/0x7f). Duplicates: item+`\n`+name →
  `duplicate item and name rule`; key → `duplicate atlas key`.
  Duplicate JSON object keys at any depth are rejected inside
  `parseStrict`'s parser callback (`duplicate JSON object key`).
- `injectRulesIntoAtlas` @0x2faa4: 32 MiB cap; root object with object
  `texture_data`; writes `texture_data[key] = {"textures": texture}`
  for every rule and dumps the document back.

## 6. Globals (original .bss addresses)

Rules/config: `g_rules` @0x411290 (shared_ptr<const RuleSet>, accessed
via atomic load/store), `g_configFile` @0x412a0, `g_runtimeFile`
@0x412b8, `g_configMutex` @0x412d0, `g_resourceMutex` @0x412f8,
`g_runtimeMutex` @0x41320, `g_diagnostics` (DiagnosticQueue, 96 slots
@0x41480; counters @0x474e4/@0x474e8), `g_ruleCacheGeneration` @0x47538.
Function pointers: 0x47500 `g_nbtHasTypedTag`, 0x47508 `g_nbtGetCompound`,
0x47510 `g_nbtGetString`, 0x47518 `g_prevResourceRead`, 0x47520
`g_prevIconGetter`, 0x47528 `g_prevRenderFrameKey`, 0x47530
`g_prevBlockItemIcon`, 0x47548 `g_applyCustomName`, 0x47550
`g_setJsonStringProperty`, 0x47558 `g_jsonObjectMember`, 0x47560 `g_jsonValueIsString`,
0x47568 `g_jsonValueAsCString`, 0x47570 `g_hudStackProbe`, 0x47578
`g_prevSetBindings`, 0x47580 `g_prevCollectionProducer`,
0x47588 `g_prevHudBind`, 0x47590 `g_prevInventoryUpdate`.
Flags: `g_nativeActive` @0x474e0, `g_namePropagationActive` @0x474f4,
`g_atlasReady` @0x474f8, `g_rulesNeedReload`, `g_overrideFault`,
`g_resourceActive` @0x4753c, `g_blockItemActive` @0x47540,
`g_getterActive` @0x47544. Hook records live in the `ViaMod` object
(target/detour/active triples at +0x10..+0xe0).

## 7. Implementation notes

- The exact `pl::` SDK types (registration struct, `ModuleInfo` field
  layout) are stubbed in
  `include/pl/pl.hpp` from call-site evidence; link against the real
  SDK headers for a production build.
- `addresses.resourcePackManager*` are resolved + verified but unused
  in this implementation (no hook, no reader).
- The UI detours manipulate opaque Json/renderer objects; the call
  *sequence* (property member checks, `#via_custom_name` stamp,
  `g_applyCustomName`, hud-visual-stack probe, inventory read-back) is
  as implemented here, but exact argument roles of the
  collection-producer/HUD-bind prototypes are inferred from their
  mangled signatures.
- `RuleSet`'s bucket table is behaviourally, not layout-identical.
- The diagnostic queue wraps modulo 96; draining stops once its
  counters pass 95.
