# Current Season weather art

Enable **Current Season Graphic** in **Graphics** to see the active Rod of
Seasons weather animation. **Show Current Season Name** displays the name
independently. If both are on, the name sits below the animation. Drag any
of the three display modes in **Edit HUD Layout** to save its X and Y position.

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
