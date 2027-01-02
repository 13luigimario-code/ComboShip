# Material packs: making textures glow and shine

With **Settings → Graphics → Material Packs (Glow and Shine)** on, a texture can have a *material*:

- **Glow:** it stays bright in ray-traced shadow and ambient occlusion, and has a soft halo. Good for lava, flames, lit
  windows. It can also light up what's around it.
- **Shine:** it reflects what's around it (ray traced) and has a highlight from the sun or the moon. Good for metal,
  gems, ice, mirrors.

This needs the Vulkan renderer and a graphics card with ray tracing. Packs don't change the textures themselves, and go
by the original texture's name, so they work with HD texture packs too.

Each game has a built-in starter pack: `soh/assets/custom/materials/starter-oot.json` and
`mm/assets/custom/materials/starter-mm.json`. They're good examples to copy from.

## Making a pack

A pack is a mod (`.o2r`) for one game, with one or more files `materials/<name>.json` in it:

```
my-materials.o2r            (a zip file, renamed)
└── materials/
    ├── my-pack.json
    └── sword.png           (only if you use a map)
```

Use a file name of your own, not the starter packs', or yours replaces the built-in one. Put the `.o2r` where that game's
mods go: `mods/soh` for Ocarina of Time, `mods/2ship` for Majora's Mask. Changes show after a restart.

```json
{
  "textures": {
    "objects/gameplay_keep/gRupee*Tex": { "shine": 0.6 },
    "scenes/shared/spot17_scene/spot17_room_1Tex_00CBD8": { "glow": 0.9, "glowFrom": [0.3, 0.9], "light": "#ff4a10", "lightStrength": 3 },
    "objects/object_ganon2/gGanonSwordBladeTex": { "glow": 1, "shine": 1, "map": "materials/sword.png" }
  }
}
```

| Setting | What it does |
|---|---|
| `glow` | How much it glows, 0 to 4. At 1 it's never darkened by ray-traced shadows; higher makes the halo stronger. |
| `shine` | How much it reflects, 0 to 1. |
| `glowFrom` | `[start, full]`, each 0 to 1: only the texture's bright parts glow, from none at `start` to all at `full`. Without it, all of it glows. |
| `shineFrom` | The same, for the shine. |
| `light` | The colour it lights its surroundings with, like `"#ff8020"`. Without it, it glows but lights nothing. |
| `lightStrength` | How strongly, 0 to 50 (1 if left out). Bigger things already give more light: the starter packs use 3 for lava and 20 for small flames. |
| `map` | A PNG in the mod, laid over the texture the same way: red is how much each spot glows, green how much it shines. They multiply `glow` and `shine`. |

- `*` in a name stands for anything. An exact name wins over one with `*`; otherwise the last that matches wins. Files
  are read in alphabetical order.
- To turn off something another pack does, give the texture `{}`.
- Lines starting with `//` are ignored.

## Finding texture names

**Write Texture List**, under the same setting, writes the names of every texture in view to `rt_textures.txt` in the
game's folder. Look at the thing you want to change, with as little else in view as you can, and press it. Names that
don't show up belong to surfaces drawn without a texture, which can't have a material.

## Limits

- The light goes by `light` and the size of what has the texture, not by the texture's own pattern or colours.
- Glowing things don't light water or other translucent things.
- Translucent things, such as flames, can glow but not shine.
- Nothing glows or shines in rooms with a painted background (Link's house, the shops), nor on the HUD or in menus.
- Reflections of things off screen show the fog's colour.
