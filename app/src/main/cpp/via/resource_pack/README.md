# VIA example resource pack

A ready-to-edit pack showing the VIA layout. Copy this folder into your
behavior/resource packs (resource packs folder) and edit the two files
that matter:

```
resource_pack/
├── manifest.json                  pack identity (keep your own UUIDs)
└── textures/
    ├── item_textures_via.json     VIA rules (the file VIA reads)
    └── items/
        └── via/
            ├── ember_brand.png        appearance texture (16x16 placeholder)
            └── skybound_cloak.png     appearance texture (16x16 placeholder)
```

## How VIA packs are organised

- **Rules file:** `textures/item_textures_via.json` — VIA watches this
  file and injects its atlas keys into `texture_data` at load time.
- **Rule fields:** `item_id` (exact item), `custom_name` (exact anvil
  name), `atlas_key` (unique `via_…` key), `image_path` (texture path
  without extension). The older short field names (`item`, `name`,
  `key`, `texture`) are also accepted.
- **Key naming:** `via_<appearance>_<nn>` — e.g. `via_ember_brand_01`.
  Keep keys unique within the pack; they become atlas entries.
- **Texture naming:** put appearance images under
  `textures/items/via/<appearance>.png` and reference them without the
  extension, e.g. `image_path: "textures/items/via/ember_brand"`.
- **Matching is exact:** both `item_id` and `custom_name` must match
  the in-game item character-for-character (case and spacing included).

## Adding your own appearance

1. Drop a PNG at `textures/items/via/<my_look>.png`.
2. Add a rule to `item_textures_via.json`:

```json
{
  "item_id": "minecraft:diamond_pickaxe",
  "custom_name": "Rocksplitter",
  "atlas_key": "via_rocksplitter_01",
  "image_path": "textures/items/via/rocksplitter"
}
```

3. Name the item `Rocksplitter` in an anvil in-game — it renders with
   the new texture.

Limits: at most 256 rules per file; `atlas_key` is `via_` + 1–18 safe
characters; `image_path` must be a normalized `textures/...` path with
no `.png` suffix and no `.`/`..` segments. The placeholder PNGs here are
simple generated patterns — replace them with your own artwork.
