# Brief: a real model for the other players

## What this is
*Joint Laundering* is a co-op mod for the PC game *Cash Cleaner Simulator* (Unreal Engine 5.4, first person, you launder money in a hidden workshop inside an old gasholder). The game has no person model at all, only the player's own gloved arms. The mod shows the other players with your figure.

The owner's wishes, word for word: "Have an astra sub agent keep making the model fit the cash cleaning sim look", and since the fifth assignment: "Can you have astra touch up the models more? Something about the shortsleeve hoody is odd" and "Instead of a hat, make the hood have an actual hoody, a bit more like a graphiti artist". You are that artist: design it, model it, texture it, compare it with the game, improve it, repeat. The goal is a figure that looks as if the game's own artists had made it.

## The game's look (pictures in `ref/game_*.png`)
- Stylised but believable: real proportions, chunky simplified shapes, soft generous bevels, thick edges, no fiddly thin parts.
- Clean, bold, slightly comic colours: orange pipes, turquoise machine frames, purple and magenta, hazard yellow and black, royal blue rubber gloves, mid grey concrete. Graffiti everywhere, humour, no grim crime look.
- Textures are painted-simple: large calm areas, a soft gradient, light edges, a little wear. Fine material feel (cotton, canvas, rubber) comes from normal map and roughness. No photo noise, no outlines, no cel shading.
- The gloves are smooth, slightly shiny rubber with soft folds. The figure stands right next to them, so they set the standard for the level of detail.

## Who it is
One of the crew of a secret money laundry, and at night a graffiti artist: hoodie with the hood up, respirator, paint on the clothes, spray cans within reach. The face stays mostly covered so that no realistic human face is needed, but the look direction and some character must be readable from 5 m. An own funny emblem on the back (washing machine, soap bubbles, banknotes), never the game's logo.

It must work for up to eight players at the same time: one **player colour** has to dominate enough that you know from 15 m who it is.

## Hard technical facts
Units: 1 Blender unit = 1 m, Z up, feet on z = 0, origin on the floor below the body's axis, the figure looks towards **-Y** (Blender front view), its left hand is on +X. In the numbers below: x = forwards, y = to the figure's right, z = up, in centimetres.

Each part is a separate mesh with its **object origin exactly at the joint**, no rotation and no scale left on the object. Rest pose: standing upright, legs straight, arms hanging straight down, eyes at about z 170, the whole figure no taller than 193.

| Object | Origin (joint) | Contains | Kind |
|---|---|---|---|
| `Torso` | 0, 0, 92 | chest and shoulders from the waist seam (about z 118) up to the neckline, everything fixed to them | stiff |
| `Head` | 0, 0, 155 (neck) | head, mask, goggles | stiff |
| `Hood` | the same as `Head` | the hood from the neckline to the top | bends |
| `SleeveL`, `SleeveR` | shoulder: 0.7, -19.1 / +19.1, 146 (y 18.5 to 21, z 146 to 149 are allowed; the mod hangs the arm on this point) | the whole sleeve from the armhole seam to the end of the cuff | bends |
| `Waist` | the same as `Hips` | lower part of the hoodie, from the waist seam to the hem | bends |
| `Hips` | 0, 0, 102.5 (waist) | seat of the trousers, everything that hangs on it | stiff |
| `ThighL`, `ThighR` | 0, ∓9.5, 88 (hip) | the whole trouser leg from the groin to its end over the shoe | bends |
| `FootL`, `FootR` | 0, ∓9.5, 10 (ankle), exactly below the thigh's origin | shoe with its sole on z = 0 | stiff |

`ShinL`, `ShinR` (0, ∓9.5, 48) are only for a design with stiff legs. Leave them out when the trouser leg is one part; the knee is then at z 48.

**The gloves are not yours.** The mod puts the game's own animated hands on the figure, blue rubber gloves up to the wrist. The game's sleeves are hidden as soon as your sleeves cover the arm. Upper arm 30.3 long, forearm 27.0. Seen along the hanging arm from the shoulder joint down: the glove begins at 47 to 48.5 with a rim of up to 5.7 radius, 4.4 to 4.8 at 49 to 51, 3.9 to 4.2 at 53 to 56, then the wrist. So the inside of the sleeve needs a radius of at least 5.9 above 49, and a ribbed cuff from 49.5 to 54 with 4.4 to 4.6 inside hides the rim. The cuff needs an inner wall at least 4 deep and a visible thickness.

### How the bending parts work
Model the figure in the rest pose as **one garment** and cut it along seam lines (armholes, neckline, waist, groin). Then give every corner of a bending part a share:

- **`Follow`** is the name of a second UV map (it has to arrive in the GLB as `TEXCOORD_1`); u = how much the corner follows the part that moves, v = anything. `Hood`: 0 = stays with the chest, 1 = moves with the head. `Waist`: 0 = chest, 1 = hips. `Sleeve`: 0 = chest, 1 = arm. `Thigh`: 0 = hips, 1 = leg. In between smooth, without a kink. The corner turns around the origin of its part by its share of the angle and keeps its distance to it, so cloth does not get thinner, it folds.
- Along the seam Follow is 0. There the edge lies exactly on the edge of the neighbour, with the same normals, so that nobody sees where it was cut. Let the stiff neighbour go on for 1 to 2 cm below the cloth, a little smaller, because the mod moves things in very small steps and a hairline could open. A sewn seam with a stitched lip may lie there, like on real clothes.
- `Sleeve`: 1 has to be reached 20 below the joint at the latest. `Thigh`: 27 below at the latest. `Hood`: 1 from the jaw and ears upwards, all round the opening. `Waist`: 1 at the hem.
- **Elbow and knee** are bent by the mod, you do nothing for it: the cloth runs round the joint in a circle from 10 above to 10 below the elbow (13 at the knee) and creases tightly on the inside. The elbow is 30.3 below the shoulder joint and bends forwards, the knee at z 48 bends backwards. There the mesh needs rings straight across the limb, at most 1.5 cm apart at the elbow and 2 at the knee, and no pocket, pad or patch that ought to stay flat. The cuff turns with the hand, up to 45 degrees against the elbow.
- In the rest pose the sleeve hangs straight down and its inner side lies inside the torso. That is right, the mod spreads the arms by at least 9 degrees.
- At most **2,500 corners** for each bending part, as `figure.py` counts them (a vertex with two normals or two places in the atlas counts twice). The mod moves every one of them itself.

How far the joints go: head 55 up and down, 5 sideways; waist up to 29 forwards, 2 backwards, 8 of twist, 2 sideways; the chest leans up to 41 forwards; arms hanging 9 to 13 outwards, swinging 35 back and forth, carrying 30 to 80 forwards and up to 30 outwards or 10 inwards; elbow 15 to 110; thigh 40 back to 110 forwards; knee 0 to 140; ankle 26 down and 20 up against the shin.

Room for the arms and for what they carry: the sides stay within y ±19 between z 90 and 135, the front within x +18, the back within x -17.

### Limits and files
- At most 36,000 triangles for everything. Put them into the silhouette, not into flat areas. Smooth shading with weighted or custom normals, no visible facets.
- One material `Crew`, one UV atlas without overlaps (left and right may share where it does not show), 2048 x 2048:
  - `crew_basecolor.png` (sRGB), with soft shading and occlusion painted or baked in lightly
  - `crew_orm.png`: R = occlusion, G = roughness, B = metallic
  - `crew_normal.png`: tangent space, OpenGL (green up), 8 bit
  - `crew_tint.png`: grey mask; white = this texel is multiplied with the player colour. In these zones the base colour is a light neutral grey that carries only shading and wear.
- `palette.json`: eight player colours as sRGB hex in this order: orange, blue, green, red, purple, yellow, teal, pink. They belong to the game's world and can be told apart. Name tags and the players' laser dots use them too.
- `crew.glb`: glTF binary with all parts, normals, tangents, both UV maps and the textures (untinted). Exported by Blender's own exporter.

## Tools
- Blender 5.1: `"E:\Programs\Blender\blender.exe" -b --factory-startup -P your_script.py`. Python 3.15 with numpy, scipy, Pillow and trimesh for everything outside Blender. GPU: RTX 3080 Ti, shared with the running game: keep renders modest (Eevee, 1600 px), no long Cycles jobs.
- Everything must be reproducible by scripts: high-poly or sculpt-like detail by script (subdivision, bevels, noise, cloth folds by displacement or a short cloth simulation), bake to the low-poly mesh, export.
- **Preview in the real game:** [IN_GAME.md](IN_GAME.md). Use it in every round. It loads your `crew.glb` into one test copy of the game and gives you pictures.

## How to work
1. A complete first version quickly (all parts, simple textures, valid `crew.glb`), so that fit and bending can be seen in the game early.
2. Then rounds: pictures from the game → put them next to the game's own objects → write down the five worst points honestly → fix them → next round. Do not stop because it is "good enough for a mod". Stop when you cannot find a point any more by which a player would recognise that the figure is not from the game.
3. Keep `art/crew/LOG.md`: one short paragraph per round, with the picture names. I read it while you work.

Typical faults to look for: toy-like balls instead of clothing, everything the same roughness, empty flat areas, noise, visible seams of the atlas, sausage arms and legs, no weight in the stance, tiny head or huge head, dead eyes, details that turn to mush at 5 m, colours that look grey in the dark room or glow in the light hall.

## Rules
- Write only below `F:\Projects\Claude\files\cash-cleaner-coop\art\crew\` (scratch files in `art\crew\tmp\`). Everything else is read only, also `H:\CashCleanerCoopDev`, apart from running the preview tool there.
- Everything is made by you: no downloads, no models, textures, fonts or pictures from the internet, nothing taken from the game's files. The pictures in `ref/` and `review/` are for looking only and never become part of a texture.
- Never start, change or read the owner's own game installation or its save files. Only the preview tool talks to the game, with one test copy. Do not stop or start copies by other means.
- No names of real people in files or pictures, no uploads, no git commits, no installation of software. Do the work yourself, without sub-agents.

## Hand over
In `art/crew/`: `crew.glb`, the four textures, `palette.json`, the scripts, `README.md` (how to rebuild, five lines), `LOG.md`, `renders/` with the final views and a comparison sheet with the game pictures. Keep `crew.glb` valid at every moment: build elsewhere, then exchange all files together.
