# Bake the HD carry animations

The carry baker reads the original hold, walk, and throw clips from your local
Banjo-Kazooie USA or USA Rev 1 ROM. It retargets those tracks onto the approved
HD rig and builds a separate O2R for visual review. The approved playable HD
archive supplies the mesh, textures, and all other clips.

Restore the original rig and motion checkpoints using the
[HD roll input instructions](../banjo_hd_roll/README.md). Use Blender 4.3.2, a
GCC-compatible C compiler, and Python with NumPy and Pillow.

```sh
python3 -B tools/banjo_hd_carry/bake_carry.py \
  --stage /path/to/restored-stage \
  --rom /path/to/banjo.z64 \
  --base /path/to/zzzz_Banjo_Kazooie_Playable_HD.o2r \
  --output /path/to/zzzz_Banjo_HD_Carry_Review.o2r \
  --report /path/to/carry-contact.json
```

| Body packet | Original asset | Samples |
|---|---|---:|
| `carry_idle.bin` | Held idle `0x72` | 49 |
| `carry_walk.bin` | Held walk `0x73` | 37 |
| `carry_throw.bin` | One-shot throw `0x11B` | 61 |

The throw’s release at normalized phase 0.35 has its own sample. Each body
packet has a paired one-vertex `*_socket.bin`. Its XYZ is the midpoint of the
donor rig’s palm attachments after floor placement. This follows the stock
game’s midpoint of model reference points 5 and 6. The optional audit records
the original reference-point position and the two donor palms for every sample.

The original grounded carry chain attaches directly into held idle. The host
uses an idle-to-hold blend during the Zelda pickup. The two-sample
`carry_lift_socket.bin` follows that blend and ends at the first carry idle
socket. Kazooie stays tucked in the carry clips.

The packer checks the approved mesh’s packed UV order and neutral vertex
positions before writing the new archive. Use the sidecar alongside the
approved base in a test build that loads the carry resources.

```sh
python3 -B -m unittest discover -s tools/banjo_hd_carry
```
