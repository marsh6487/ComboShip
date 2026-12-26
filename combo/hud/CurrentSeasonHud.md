# Current Season weather art

The Current Season Graphic shows the active Rod of Seasons selection in the
bottom-right corner by default. You can show the weather animation, the season
name, or both. When both are on, the name sits below the animation.
These options remain visible in True Hidden UI during ordinary exploration.

**Weather Card Style** adds an optional **Travel Card**: a scalable enamel
season compass that enters from the right when a scene or room becomes ready,
or the active season changes, rests in the upper left, then slides out left.
The brief motion pauses during menus and does not repeatedly trigger in one room.
The card has original artwork for each season; it does not use the animation
atlas. Text-only mode continues to use the persistent name.

Open **Enhancements → Cosmetics Editor → HUD Placement** in OoT or
**Enhancements → HUD Editor** in 2Ship. Expand **Current Season Graphic** to
change what it displays, enter X/Y offsets, or reset it to the bottom right.
The controls share the saved position with **Edit HUD Layout**. Each style
has its own independent offsets, so switching styles never moves an existing
layout. Persistent offsets are relative to the bottom-right corner; negative X
moves left and negative Y moves up. Travel offsets start near the upper-left
corner below normal hearts; positive X moves right and positive Y moves down.

The default art uses the weather get-item effects. To change the art after
installing a build, place a mod archive in the game's mods directory. The
archive can include any of these paths.

| Season | Path inside the .o2r |
| --- | --- |
| Spring | `gui/comboship/current_season/v1/spring.png` |
| Summer | `gui/comboship/current_season/v1/summer.png` |
| Autumn | `gui/comboship/current_season/v1/autumn.png` |
| Winter | `gui/comboship/current_season/v1/winter.png` |

Each transparent PNG is 640 × 512 pixels. Arrange eighty 64 × 64 pixel
frames in eight rows of ten, starting at the top left and reading across
each row. They loop at 20 frames per second. Use the defaults in
`assets/current_season/v1` as templates. The game uses the highest priority
valid image for each season. Replace the mod archive and restart the game
to try new artwork.

To regenerate the defaults, export the sampled effects and bake the sheets
from the repository root with Mesa, NumPy, and Pillow installed.

```sh
c++ -std=c++20 -O2 -Isoh tools/nei_gi/runtime_preview/export_seasons.cpp -o /tmp/export-seasons
/tmp/export-seasons /tmp/weather.bin
python3 tools/nei_gi/runtime_preview/render_season_hud.py /tmp/weather.bin combo/hud/assets/current_season/v1
```
