# CIT example resource pack

This is a documentation-only example, not a pack installed by Xelo. Copy the
folder into Minecraft's `resource_packs` directory and activate it in the game
so its header UUID is present in `global_resource_packs.json`.

```
resource_pack/
├── manifest.json
└── assets/minecraft/optifine/cit/items/
    ├── ember.properties       netherite_sword + exact name "Ember Brand"
    ├── ember_brand.png
    ├── skybound.properties    elytra + components.custom_name "Skybound Cloak"
    └── skybound_cloak.png
```

The two rules use the CIT `.properties` format:

```properties
type=item
items=minecraft:netherite_sword
texture=./ember_brand.png
nbt.display.Name=Ember Brand
```

`components.custom_name` is the Java-component spelling used by the second
example. Names are matched after the supplied CIT normalization; exact names
are case-sensitive. Use an anvil to rename the item and check both the inventory
and world appearance on a device.

The PNGs are small placeholder images. Replace them with your own artwork and
keep each texture beside its properties file (or use a CIT namespace/path).
No CTM files, Java block models, or converted Bedrock pack are included.
