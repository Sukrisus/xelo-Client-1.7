# CIT item signature table

The authoritative patterns are in `src/CitSignatures.hpp`, copied from the
supplied Java&Coffee 2.1.0 item runtime for MCPE 1.26.70/1.26.71.

| Function | Required for |
|---|---|
| `iconGetter` | Core item icon hook |
| `renderFrameKey` | Core render-key hook |
| `resourceRead` | Item atlas and virtual PNG resource hook |
| `containsTyped`, `getCompound`, `getString` | Core item/custom-name facts |
| `getShort`, `getInt`, `getList`, `listSize`, `listGetCompound`, `listGetString` | Optional damage/enchantment/lore/custom-model-data facts |
| `citSetBindings`, `citCollectionProducer`, `citInventoryUpdate` | Optional CIT name transport |
| `citSetCustomName`, `citPropertyStringSet` | Optional CIT name transport |
| `citHudBind`, `citHudVisualStack` | Optional HUD name transport |

`listGetString`, `citSetBindings`, and `citPropertyStringSet` have separate
1.26.71 alternates. If both legacy and modern patterns resolve and the build
ID is unknown, the ambiguous optional function is refused. Core signatures
must resolve uniquely and distinctly, and the build ID must recognize one of
the two supported profiles; otherwise no item hooks are installed.

The old VIA signature table, block-item hook, and terrain/resource-pack
manager signatures are not used by this CIT-only module.
