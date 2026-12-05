# Render96 Mario Mode

Render96 is an optional replacement for the local Mario model in OoT and 2Ship. Build ComboShip with the shared renderer and place the archive at `nei/mario-skins/Render96_Mario_Mode.o2r` next to the game executable. Both games look there through their existing Mario Mode asset resolver. The regular Mario Mode ROM and `sm64.dll` setup still supplies the game simulation.

The `mario-skins` subdirectory keeps the archive outside the nonrecursive startup archive scan. Each host opens a mesh entry when it first needs to draw that variant. It caches the vertices, textures, and display list for the session. The stock renderer handles absent or invalid entries. Restart after adding, replacing, or removing the archive. Once cached, a draw allocates only its matrices and commands in the frame arena. Vanish routes those commands to the translucent pass and reuses the selected mesh.

The renderer supports regular, capless, Wing, Metal, Metal Wing, Fire, and Vanish appearances in both games. It covers slow stops and running reversals, jumps and landings, slides, rolls, attacks, climbing, item handling, and sleep. It uses libsm64's stock geometry to recover Mario's graphics transform for poses such as swimming, Wing flight, and twirling. The animation sampler uses the gameplay tick.

The updated archive adds the source open, half-open, and closed eye textures. The local Mario tick drives the blink in both games. Regular, capless, Wing, and Fire share the eye frames, including their Vanish draws. Metal retains its original material. Earlier archives still draw with their original open-eye texture on the updated renderer.

The POC2 archive supplies the capless body and the corresponding loose cap for Cappy and the cap-in-hand animation. The held cap attaches to the right hand. The Classic renderer handles invalid pose data, unavailable required meshes or graphics transforms, geometry-only scripted puppets, and remote or Harpoon-tinted Mario.

## Rebuild the archive

Run this from the source root with Python, NumPy, and Pillow. Use the accepted Render96 asset handoff with the wrist correction. The handoff includes the approved GLB, the original DynOS body and loose cap files, and Render96 attribution.

```sh
python3 tools/mario_skin/pack_render96.py Render96_Mario_Mode_Assets.zip Render96_Mario_Mode.o2r
```

The pack stores 19,307 triangles and 13 materials in the regular body entry. It also includes the source capless head and worn wing geometry, the source Metal texture, and the four original loose cap meshes. The Fire palette preserves the source texture shading and colors the hat and shirt white and the overalls red. The loose Fire cap uses the same white hat palette. The worn wings follow the head as rigid geometry. Vanish shares body meshes and takes its opacity from the renderer.

All variants use the same joint-local vertex and material format. The renderer samples the selected animation directly from the US ROM already loaded by Mario Mode. The input handoff SHA-256 is `dc67a218b477c8d02aa809d2c2e475c07784affffce28869fd423cd45bd8558d`. [Render96 ModelPack](https://github.com/Render96/ModelPack)

## Focused native checks

Run this from the source root on Linux with a C compiler and the libzip development headers and library.

```sh
python3 -B tests/mario_skin/run_tests.py
```

The rendering CI group runs this command with synthetic ROM and archive fixtures generated in a temporary directory. It checks pack and animation validation, per-variant loading, procedural graphics transforms, held-cap attachment, eye-frame binding, and fallback in both draw passes and vertex layouts. Run the same checks against the real one-entry and current full archives by adding `--poc1 Render96_Mario_Mode_POC1.o2r --poc2 Render96_Mario_Mode.o2r`.
