# Brief: a real model for the other players

## What this is
A co-op mod for the PC game *Cash Cleaner Simulator* (Unreal Engine 5.4, first person, you launder money in a hidden workshop inside an old gasholder). The game has no person model at all, only the player's own gloved arms. The mod shows the other players with a figure that is glued together from engine spheres and cylinders (`ref/today_*.png`). It works, and it looks cheap.

The owner's wish, word for word: "Have an astra sub agent keep making the model fit the cash cleaning sim look". You are that artist: design it, model it, texture it, compare it with the game, improve it, repeat. The goal is a figure that looks as if the game's own artists had made it.

## The game's look (pictures in `ref/game_*.png`)
- Stylised but believable: real proportions, chunky simplified shapes, soft generous bevels, thick edges, no fiddly thin parts.
- Clean, bold, slightly comic colours: orange pipes, turquoise machine frames, purple and magenta, hazard yellow and black, royal blue rubber gloves, mid grey concrete. Graffiti everywhere, humour, no grim crime look.
- Textures are painted-simple: large calm areas, a soft gradient, light edges, a little wear. Fine material feel (cotton, canvas, rubber) comes from normal map and roughness. No photo noise, no outlines, no cel shading.
- The gloves are smooth, slightly shiny rubber with soft folds. The figure stands right next to them, so they set the standard for the level of detail.

## Who it is
One of the crew of a secret money laundry. Work clothes for a wet, dusty, slightly illegal job. Ideas, not orders: work overall or sleeveless hoodie over a long black shirt, rubber boots, apron or tool belt with banknote bundles, knee pads, cap, hood, goggles, balaclava, bandana or dust mask, an own funny emblem on the back (washing machine, soap bubbles, banknotes; never the game's logo). The face should be mostly covered so that no realistic human face is needed, but the look direction and some character must be readable from 5 m. Sketch two or three designs roughly first, look at them next to the game pictures, choose the best and say why.

It must work for up to eight players at the same time: one **player colour** has to dominate enough that you know from 15 m who it is.

## Hard technical facts
Units: 1 Blender unit = 1 m, Z up, feet on z = 0, origin on the floor below the body's axis, the figure looks towards **-Y** (Blender front view), its left hand is on +X. In the numbers below: x = forwards, y = to the figure's right, z = up, in centimetres.

**The arms are not yours.** The mod puts the game's own animated arms on the figure: yellow short sleeve, black elbow, grey-black forearm, blue rubber glove (see `ref/today_arms_*.png`). I can recolour the sleeve zones to match your design, so tell me your wish. Your torso needs shoulders and short wide sleeves (or a vest with wide armholes) from which these arms come out:
- shoulder joints at x 0.7, y -19 / +19, z 148; upper arm about 5.5 to 6 cm in radius
- arms hanging: elbow about y ±27, z 119; hand about y ±29, z 92, slightly in front of the body. Arms carrying something: forwards, elbows bent, hands at x 35 to 45, y ±15 to 25, z 115 to 130. No gap and no poking through in both cases.
- the sides of the torso between z 95 and 140 stay within y ±17.5, the belly within x +17, the back within x -16

**Rigid parts, no skinning.** Eight objects (ten since the second assignment, eleven since the fourth, see below), each a separate mesh with its **object origin exactly at the joint**, no rotation and no scale left on the object:

| Object | Origin (joint), adjust a little if the design needs it | Contains |
|---|---|---|
| `Torso` | 0, 0, 92 (hips) | chest, shoulders, sleeves, neck, belt, hips and seat |
| `Head` | 0, 0, 155 (neck) | head, mask, headgear |
| `ThighL`, `ThighR` | 0, ∓9.5, 88 | upper leg |
| `ShinL`, `ShinR` | 0, ∓9.5, 48 | knee, lower leg |
| `FootL`, `FootR` | 0, ∓9.5, 10 | boot with sole on z = 0 |

**Two more parts since the second assignment** (the game's arm mesh begins only 10 cm below the shoulder, so the shoulder has to be yours and has to move with the arm):

| Object | Origin (joint) | Contains |
|---|---|---|
| `SleeveL`, `SleeveR` | shoulder: 0.7, -20 / +20, 148 (you may move it a little: y 18.5 to 21, z 146 to 149; the mod hangs the game's arm on exactly this point) | the jacket sleeve from the shoulder down to 17 to 19 cm below the joint |

- Model the sleeve with the arm hanging straight down (-Z). Measured on the game's arm, seen from the joint along the arm: it starts at 10.4 cm with an open, flared end of up to 8.0 cm radius (its middle is about 1 cm off the bone), 18 to 20 cm: radius 4.8 to 6.9, elbow at 30 cm: 3.5 to 6.5. So the sleeve needs an inside radius of at least 8.6 cm from 9 to 15 cm below the joint, a hem with visible thickness and an inner wall some centimetres deep, and it must be closed above the arm so that nobody looks into the open end.
- Its top is a rounded shoulder that turns inside the armhole of the torso like a ball in a socket. The upper arm moves: hanging 10 to 15 degrees outwards, swinging 35 back and forth, carrying 30 to 80 degrees forwards, sometimes 10 inwards. In no position a hole, and no hard edge that looks like armour: it should read as one jacket with a sewn-in sleeve.
- The torso gets matching armholes; its own shoulder caps go away.

**One more part since the fourth assignment**, so that the back can bend:

| Object | Origin (joint) | Contains |
|---|---|---|
| `Hips` | the waist: 0, 0, 100 (z 97 to 103 is allowed) | belt with buckle and pouch, everything of the jacket that hangs below the belt (tail, front, vents), seat and gusset of the trousers |

- `Torso` keeps its origin at 0, 0, 92 and its place, but now ends inside the belt. The thighs hang on `Hips` from now on; nothing changes for them in the rest pose.
- The torso leans forwards around its own origin, up to 32 degrees in the deepest squat, up to 9 more while running or pushing a cart. `Hips` hangs on the torso at its origin and follows only 30 per cent of the lean. So between the two there are up to 29 degrees of bend forwards, 2 backwards, 8 of twist and 2 sideways.
- Without the part `Hips` the mod works as before.

- They turn at these joints: thigh -40 to +110 degrees, knee 0 to 140, ankle ±40, head ±60 up/down and ±60 sideways, torso leans forwards up to 40. Hide the joints by design: jacket hem over the thighs, knee pads or overlapping cloth, boot shaft over the shin, hood or collar round the neck; the inner ends of the parts are rounded and overlap so that no hole opens.
- Rest pose: standing upright, legs straight, eyes at about z 170 (the camera of that player), whole figure no taller than 193 including headgear.
- At most 30,000 triangles for everything. Put them into the silhouette, not into flat areas. Smooth shading with weighted or custom normals, no visible facets in head, shoulders and boots.
- One material `Crew`, one UV atlas without overlaps (left/right parts may share), 2048 x 2048:
  - `crew_basecolor.png` (sRGB), with soft shading and occlusion painted or baked in lightly
  - `crew_orm.png`: R = occlusion, G = roughness, B = metallic
  - `crew_normal.png`: tangent space, OpenGL (green up), 8 bit
  - `crew_tint.png`: grey mask; white = this texel is multiplied with the player colour. In these zones the base colour is a light neutral grey that carries only shading and wear.
- `palette.json`: eight player colours as sRGB hex in this order: orange, blue, green, red, purple, yellow, teal, pink. Choose tones that belong to the game's world and that can be told apart.
- `crew.glb`: glTF binary with the eight objects, normals, tangents, UVs and the textures (untinted). Exported by Blender's own exporter.

## Tools
- Blender 5.1: `"E:\Programs\Blender\blender.exe" -b --factory-startup -P your_script.py`. Python 3.15 with numpy, scipy, Pillow and trimesh for everything outside Blender. GPU: RTX 3080 Ti, shared with the running game: keep renders modest (Eevee, 1600 px), no long Cycles jobs.
- An example of a forge like this by script, made here earlier for another game (read only): `F:\Projects\Claude\files\freeze-iv\art\blender\forge.py` and `make.py`.
- Everything must be reproducible by scripts: high-poly or sculpt-like detail by script (subdivision, bevels, noise, cloth folds by displacement), bake to the low-poly mesh, export.
- **Preview in the real game:** I am building it while you start. As soon as `F:\Projects\Claude\files\cash-cleaner-coop\art\IN_GAME.md` exists, read it and use it in every round: it loads your `crew.glb` into one test copy of the game and gives you pictures. Look for this file at the end of every round. Until then compare your own renders with the pictures in `ref/`; use a similar light (cool soft sky light from above, one warm lamp) and the grey concrete floor.

## How to work
1. Rough design sketches, choice, then a complete first version quickly (all eight parts, simple textures, valid `crew.glb`), so that the loader has something to work with. Write it as early as you can.
2. Then rounds: render or photograph (front, back, both sides, three-quarter, close-up of head and shoulders, from 2 m, 5 m and 15 m; standing, walking, squatting, arms forwards) → put it next to the game pictures → write down the five worst points honestly → fix them → next round. At least six rounds, at least three of them with pictures from the real game once that works. Do not stop because it is "good enough for a mod". Stop when you cannot find a point any more by which a player would recognise that the figure is not from the game.
3. Keep `art/crew/LOG.md`: one short paragraph per round, with the picture names. I read it while you work.

Typical faults to look for: toy-like balls instead of clothing, everything the same roughness, empty flat areas, noise, visible seams of the atlas, sausage legs, no weight in the stance, tiny head or huge head, stiff cylinder sleeves, dead eyes, details that turn to mush at 5 m, colours that look grey in the dark room or glow in the light hall.

## Rules
- Write only below `F:\Projects\Claude\files\cash-cleaner-coop\art\crew\` (scratch files in `art\crew\tmp\`). Everything else is read only, also `H:\CashCleanerCoopDev`, apart from running the preview tool there.
- Everything is made by you: no downloads, no models, textures, fonts or pictures from the internet, nothing taken from the game's files. The pictures in `ref/` are for looking only and never become part of a texture.
- Never start, change or read the owner's own game installation or its save files. Only the preview tool talks to the game, with one test copy. Do not stop or start copies by other means.
- No names of real people in files or pictures, no uploads, no git commits, no installation of software. Do the work yourself, without sub-agents.

## Hand over
In `art/crew/`: `crew.glb`, the four textures, `palette.json`, the scripts, `README.md` (how to rebuild, five lines), `LOG.md`, `renders/` with the final views and a comparison sheet with the game pictures. In your last message: the design in two sentences, triangles and texture sizes, number of rounds, your wishes for the sleeve colours, and honestly what is still weak.
