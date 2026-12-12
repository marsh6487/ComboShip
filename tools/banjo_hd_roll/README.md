# Bake the HD forward roll

The baker reads animation `0x4F` from a local Banjo-Kazooie USA or USA Rev 1
ROM. It uses the approved donor rig to retarget it and writes an O2R with
one entry, `objects/object_banjo_hd/roll.bin`. The existing HD archive
supplies the mesh, textures, and other clips.

## Prepare the local inputs

- Restore `Banjo_Talon_Trot_Review_Checkpoint.zip`,
  `Banjo_Kazooie_Final_Motion_Checkpoint.zip`, and
  `ComboShip_Banjo_Playable_HD_Integration.zip` in a common stage directory.
- Follow the Talon Trot checkpoint’s donor import instructions to build
  `banjo-smash-playable-poc/donor_import.blend` from your local donor ZIP.
  Restore the final motion checkpoint’s texture directory link as well.
- Use Blender 4.3.2, a GCC-compatible C compiler, and Python with NumPy and
  Pillow. Set `--blender` and `--cc` if the executables are outside `PATH`.

```sh
python3 -B tools/banjo_hd_roll/bake_roll.py \
  --stage /path/to/restored-stage \
  --rom /path/to/banjo.z64 \
  --base /path/to/zzzz_Banjo_Kazooie_Playable_HD.o2r \
  --output /path/to/zzzz_Banjo_HD_Roll.o2r
```

The output contains 73 uniformly spaced poses from phase 0 through phase 1.
Kazooie stays inside the backpack during the roll, matching the ROM pose.
Each pose uses the original mesh’s floor contact to limit local penetration
on the HD mesh. One vertical offset moves the whole pose together.
The packer compares the restored rig’s packed UV bytes and quantized neutral
vertices against the approved base. It verifies both endpoints and writes
only after those checks pass. Build intermediates use a temporary directory.

For a build that supports the roll sidecar, place the O2R beside the existing
playable HD archive under `mods/soh` or `mods/2ship`. Use both directories
when playing both games. The roll has a one-shot phase that follows Banjo’s
action clock in the executable.

Run the small packet and vertex-order regression tests with

```sh
python3 -B -m unittest discover -s tools/banjo_hd_roll
```
