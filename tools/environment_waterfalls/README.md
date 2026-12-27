# R13/R14 authored waterfall upgrades

These tools transform the existing author-supplied custom waterfall add-ons.
They do not include or generate a game archive or add-on scene bindings from scratch.
The original O2Rs are inputs and are never overwritten. O2Rs are ignored by Git;
install the generated replacements separately using the same mod priority as the
original files, with one active copy of each. The room setup / actor bindings are
preserved. Existing unrelated assets and collision remain untouched.

With Python 3, NumPy and a C++17 compiler:

```sh
python3 tools/environment_waterfalls/build.py --perimeter /path/to/perimeter.o2r --kokiri /path/to/kokiri.o2r --bridge /path/to/bridge.o2r --output /path/to/new-empty-directory
```

The scripts validate exact input identities, resource paths and geometry.
The accepted Lake Hylia R13 output is byte-identical to the review mesh.
The two other custom sheets use their own crest and foot anchors. Keep the
bridge arch opening and separate impact strips. The Kokiri/Irene archive's
non-waterfall entries remain byte-identical. Native water, waterfalls and
known foam / spray receive the appropriate shared renderer treatment when
their existing enhancement switches and scope are active. Other native
waterfall geometry is unchanged.

Rain impacts on water require the active wetness weather packet and a dynamic
water surface, and puddles/wet floors use the existing dynamic wetness pass.
Snow, frozen water, dry ground, unrelated materials and wall surfaces do not
receive horizontal rain rings. Waterfall spray uses its existing independent
cascade clock, including on clear days.
