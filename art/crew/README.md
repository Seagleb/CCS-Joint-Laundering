# Spin Cycle
Run `python make.py` here with NumPy, SciPy, Pillow and Blender 5.1 at the path in [make.py](make.py). It stages and verifies all six files before replacing them in quick succession, GLB last.
Run `python verify.py` to check the eleven rigid meshes, one Crew material, four 2048 x 2048 maps, joints, armhole normals and 288 belt poses. Hips is at 102.5 cm and Torso at 92 cm.
Use the [game preview](../IN_GAME.md) with the test copy. Run `python game_sheet.py` for the comparison from retained JPEGs. For local joint studies set CREW_BENDS=1 and run Blender with `-b --factory-startup -P export.py` after the build.
Decode the player colour to linear light before tinting. Match the upper arm to the jacket and keep charcoal under the ribbing, black elbows and blue gloves. Attach at the sleeve origins, 0.7 cm forward, 19.1 cm either side and 146 cm up.
