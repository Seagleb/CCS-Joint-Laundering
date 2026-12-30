# Preview in the real game

```
python -I H:\CashCleanerCoopDev\tools\figure.py F:\Projects\Claude\files\cash-cleaner-coop\art\crew F:\Projects\Claude\files\cash-cleaner-coop\art\crew\ingame [names of pictures]
```

It converts your `crew.glb`, the four textures and `palette.json`, loads them into one running test copy of the game and writes `game_<name>.png` (1600 x 900) and, with more than one picture, `game_sheet.jpg`. Names: `light close back walk run squat carry dark row far`; without names it takes all of them (about 60 seconds; the first start of the copy takes a minute longer). Run it in the foreground and wait. Only one run at a time, a second one waits by itself. If it reports an error, read the message: most are about the files (missing part, scale left on an object). If the copy itself does not answer, say so and go on with your own renders; do not start or stop anything by hand.

Picture sizes: one player's height is about 720 pixels in `light`, 200 in `far`.

What you see is the game's own physically based glTF material (base colour, metal, roughness, occlusion, normal), with the game's lights, reflections and shadows. Judge colours, roughness and normals only by these pictures. The base colour of the tinted zones is multiplied by the player colour in linear light.

Animation (walking, squatting, looking, carrying) is done by the mod, not by you. If a joint looks wrong because of the movement and not because of the mesh, write it into the log and tell me at the end.
