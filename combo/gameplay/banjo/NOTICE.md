The Banjo-Kazooie asset decoders and mesh renderer in this directory were adapted from Skijer's
[Banjo Mask 0.1.2](https://github.com/skijer/2ship2harkinian/tree/ef49674e62f004f17dd5cc4f242146461d7abfa8/mod-sdk/mods/banjo_mask).
That revision's source is available under
[CC0 1.0](https://github.com/skijer/2ship2harkinian/blob/ef49674e62f004f17dd5cc4f242146461d7abfa8/LICENSE).
The decoders read model and animation data from a player-provided Banjo-Kazooie USA or USA Rev 1 ROM.

The action audio reads the original sound bank from the same locally supplied ROM. Keep the ROM in the
game install folder as `banjo.z64`, or use the existing `gBanjoRomPath` setting. The HD model can load
without the ROM, in which case its Banjo-specific cues are silent. The source and visual add-ons contain
no sound samples.

The Banjo-Kazooie decompilation documents the [US sound bank layout](https://github.com/n64decomp/banjo-kazooie/blob/master/decompressed.us.v10.yaml#L129-L141)
and the [original sound IDs](https://github.com/n64decomp/banjo-kazooie/blob/master/include/enums.h).
ComboShip's rear grenade uses the Banjo-Kazooie explosion sound for its custom impact behavior.
