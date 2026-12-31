# Spin Cycle / After Hours
Run `python make.py` here with Python 3.15, NumPy, SciPy, Pillow and Blender 5.1 at the path in [make.py](make.py). The six files are staged in `tmp/build` and replaced after verification, GLB last.
Run `python verify.py` here to check the packed meshes and maps, 11 pivots, six Follow fields, sewn edges, elbow and knee bends, sleeve and hood dimensions, rigid thigh gear, glove clearance and sole contact.
Use [the test copy](../IN_GAME.md) for movement and lighting. The mod supplies the gloves, reads Follow from TEXCOORD_1.u and applies the separate player tint in linear light.
Run `python game_sheet.py` to rebuild the [round 35 and 41 comparison](renders/41_comparison.jpg) from matching game cameras. See the [round log](LOG.md) for the full views and [night lighting](renders/41_light_22.jpg).
