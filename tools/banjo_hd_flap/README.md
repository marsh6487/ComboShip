# Bake the HD Feathery Flap and Flap Flip

This bake is for private visual review with a build that loads the optional
airborne poses. Restore the approved rig and motion checkpoints using the
[HD roll input instructions](../banjo_hd_roll/README.md). Use Blender 4.3.2,
a GCC-compatible C compiler, and Python with NumPy and Pillow.

```sh
python3 -B tools/banjo_hd_flap/bake_flap.py \
  --stage /path/to/restored-stage \
  --rom /path/to/banjo.z64 \
  --base /path/to/zzzz_Banjo_Kazooie_Playable_HD.o2r \
  --output /path/to/zzzz_Banjo_HD_Flap_Flip_Review.o2r \
  --report /path/to/flap-flip-audit.json
```

| Packet | Original track | Samples |
|---|---|---:|
| `flap_enter.bin` | Feathery Flap deployment `0x18` | 31 |
| `flap.bin` | Feathery Flap cycle `0x17` | 61 |
| `flip_enter.bin` | Flap Flip launch, inversion, and recovery `0x4B` | 151 |
| `flip_hold.bin` | Flap Flip held cycle `0x4C` | 41 |
| `flip_exit.bin` | Flap Flip release `0x61` | 41 |
| `flip_land_tucked.bin` | `0x4B` recovery from phase 0.8566 through 1 with Kazooie in the pack | 23 |

The baker samples the complete normalized range of the five original clips.
Host gameplay controls their playback phases and vertical movement. Banjo’s
retarget retains the native backward hip rotation through the Flap Flip.
Kazooie uses the unfolded donor wing mesh and the original joint rotations,
deployment scale, and motion relative to the backpack.
During the inverted tuck, the donor's longer outer feathers sweep rearward
around the second wing joint to fit around Banjo's body.
Banjo uses skinned shoulder, elbow, thigh, knee, and ankle poses from his fitted
jump rig. The arm and leg tracks sample that rig independently through the arm
drive, knee tuck, and landing. The bake measures his soles after posing the
legs to retain ground contact.

The sidecar uses the approved archive’s body and eyelid display lists. The
packer verifies its vertex order against the approved mesh and neutral idle
packet. The optional audit records both characters’ head positions, Banjo’s
hip, the wing tips, and Kazooie’s visible scale throughout each clip.

Load the sidecar alongside the approved playable HD O2R in the target host’s
private test setup.
Use `--backflip-only` to write the four flip packets as an overlay. Add
`--actions-pack /path/to/current/zzzzz_Banjo_HD_Actions_and_Egg.o2r` to write a
replacement actions archive with the four updated backflip packets and the
existing assets. Pass an output path in a separate directory from the input.

```sh
python3 -B -m unittest discover -s tools/banjo_hd_flap
```
