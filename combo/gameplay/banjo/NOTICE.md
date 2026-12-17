The Banjo-Kazooie asset decoders and mesh renderer in this directory were adapted from Skijer's
[Banjo Mask 0.1.2](https://github.com/skijer/2ship2harkinian/tree/ef49674e62f004f17dd5cc4f242146461d7abfa8/mod-sdk/mods/banjo_mask).
That revision's source is available under
[CC0 1.0](https://github.com/skijer/2ship2harkinian/blob/ef49674e62f004f17dd5cc4f242146461d7abfa8/LICENSE).
The decoders read model and animation data from a player-provided Banjo-Kazooie USA or USA Rev 1 ROM.

The action audio reads the original sound bank from the same locally supplied ROM. Put `banjo.z64`,
`banjo.v64`, or `banjo.n64` beside the executable or in `nei/` to use one copy for both games. The
`gBanjoRomPath` setting takes precedence when it points to a valid ROM. Equip Banjo to load the audio
and show the number of available cues in the game log. A visual add-on can supply the HD model on its own.

The Banjo-Kazooie decompilation documents the [US sound bank layout](https://github.com/n64decomp/banjo-kazooie/blob/master/decompressed.us.v10.yaml#L129-L141)
and the [original sound IDs](https://github.com/n64decomp/banjo-kazooie/blob/master/include/enums.h).
ComboShip's rear grenade uses the Banjo-Kazooie explosion sound for its custom impact behavior.

The stock renderer reads the [jump clip 0x08](https://github.com/n64decomp/banjo-kazooie/blob/158b6e160fc8bec8d31d2bd5115687e0f3d187be/src/core2/bs/jump.c#L57)
and [forward roll clip 0x4F](https://github.com/n64decomp/banjo-kazooie/blob/158b6e160fc8bec8d31d2bd5115687e0f3d187be/src/core2/bs/twirl.c#L25)
from the same ROM. An optional `roll.bin` can supply the roll retargeted to the approved HD mesh.
