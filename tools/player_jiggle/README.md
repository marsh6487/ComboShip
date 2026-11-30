# Player jiggle physics

Enable **Enhancements → Graphics → Jiggle Physics** in OoT or 2Ship. The checkbox defaults off and takes effect live. The renderer uses an optional model profile for the local player's gameplay body. The spring offsets affect only mapped weighted display-list vertices, leaving native joints, animations, equipment and collision as authored.

## Model export

Provide a native OARR scalar U16 resource at `<exact-skeleton-resource-path>/Skin/Springs` beside the weighted `Skin/Palette` and `Skin/Limbs`. See the [weighted player skin contract](../../docs/poc/player-flex-skinning-20261118.md) for the existing resources. A missing or invalid spring profile uses the ordinary weighted pose.

The profile starts with `[0x5350, 1, springCount, bindingCount, paletteHashLow, paletteHashHigh]`. The hash is 32-bit FNV-1a over the U16 palette words in little-endian order. If Alternate Assets uses a different palette, export a matching profile at its alternate path.

Each spring uses eight words.

| Word | Value |
|---|---|
| 0 | Native drawable matrix slot of the anchor |
| 1–3 | Anchor point in local model units, as signed 16-bit X, Y, Z |
| 4 | How much anchor motion drives the spring, 1–100 percent |
| 5 | Spring frequency, 15–50 tenths of a Hz |
| 6 | Damping ratio, 20–100 percent |
| 7 | Maximum displacement, 1–800 hundredths of a game unit |

Follow the springs with `[blendIndex, springIndex, weightPercent]` bindings. All indices are zero-based and each blend can be bound once. The model can use up to eight springs. To limit the effect to vertices that share a blend with the rest of the mesh, append copies of that blend and route only the intended vertices to the new slots. A clone has the same transform with the checkbox off. Taper the weight toward fixed seams.

Version 2 of the player palette extends NS/v1 with `[nativeSlot, nativeSlot, 0]` entries. These copy the native matrix directly for vertices authored in limb-local coordinates. They let a fitted region spring without moving an entire limb. Version 1 palettes still use their original two-bone entries.

The game advances each spring once per native gameplay update. Scene changes, skipped gameplay updates, model swaps, toggling off, and large anchor jumps reset the motion. A first-person or non-gameplay preview never receives the offsets.

## Adult Din Spring pilot

`build_adult_din_spring.py` accepts the directory containing the `mods` folders from `Din_Adult_Spring_Clothing_and_Boot_Repair_OoT_and_2Ship.zip`. It checks both accepted source archive hashes and produces a release ZIP with each host's replacement `Din_Adult_Spring.private.o2r`. The included mask selects the chest and glutes on the fitted body surface, with separate spring profiles and reduced weights at the edges. The installer note in the ZIP covers the graphics toggle and existing shared asset dependency.

```sh
python3 tools/player_jiggle/build_adult_din_spring.py /path/to/extracted/repair Adult_Din_Spring_Jiggle_Physics.zip
```

The source patch applies to commit `740f6fac94dae1b6d90cdebfe604080e02540e9b`, tree `ea887eeb1d4a976160adf0bb3c0781f353f4409e`. That commit is the end of the accepted November 29 integrations. Apply with `git am` from that revision.

```sh
python3 tests/player_flex_skin/run_tests.py --sanitize --fast-math
```

The native fixtures exercise the two hosts' profile loading, draw matrices, checkbox behavior, and scene and pose changes. Gameplay and visual tuning still need review.
