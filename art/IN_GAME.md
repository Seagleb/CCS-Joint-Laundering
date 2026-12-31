# Preview in the real game

```
python -I H:\CashCleanerCoopDev\tools\figure.py F:\Projects\Claude\files\cash-cleaner-coop\art\crew F:\Projects\Claude\files\cash-cleaner-coop\art\crew\ingame [names of pictures]
```

It converts your `crew.glb`, the four textures and `palette.json`, loads them into one running test copy of the game and writes `game_<name>.png` (1600 x 900) and, with more than one picture, `game_sheet.jpg`. It also prints every part with its triangles, which parts bend, and notes about what will not work. Run it in the foreground and wait. Only one run at a time, a second one waits by itself. If it reports an error, read the message: most are about the files (missing part, scale left on an object, no `Follow`). If the copy itself does not answer, say so and go on with your own renders; do not start or stop anything by hand.

| Name | Shows |
|---|---|
| `light` | three figures from head to foot: front, three-quarter, back. One player's height is about 720 pixels |
| `close` | head and chest from 2 m |
| `hang` | body and hanging arms from the front and the side |
| `elbows` | arms carrying a box, carrying a small thing, resting on the knees |
| `hood` | the hood from behind and above, and looking up |
| `nod` | heads looking far up and far down, from the side and from behind |
| `back`, `backs` | the back, with hanging arms and with raised arms |
| `walk`, `run` | four moments of a step |
| `squat`, `bow` | squatting, half squatting, from all sides |
| `carry` | carrying |
| `game` | what a player sees at normal play distance |
| `dark` | the dark side room |
| `row`, `far` | all eight colours, and 6 to 10 m away |

Without names it takes all of them (about 90 seconds; the first start of the copy takes a minute longer).

A name can carry an hour of the game's day: `light@22` is the warm lamp light at night. Without one it is 17, a calm neutral light. Look at both, people play in both.

What you see is the game's own physically based glTF material (base colour, metal, roughness, occlusion, normal), with the game's lights, reflections and shadows. Judge colours, roughness and normals only by these pictures. The base colour of the tinted zones is multiplied by the player colour in linear light.

Animation (walking, squatting, looking, carrying) and the bending of elbows, knees, shoulders, hips, waist and hood are done by the mod. If a joint looks wrong because of the movement and not because of the mesh, write it into the log and tell me at the end.
