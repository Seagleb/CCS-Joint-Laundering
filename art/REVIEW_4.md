# Fifth assignment: a real hoodie, and somebody who sprays

Your figure is in the mod and has been played with. The owner likes that it exists and wants two things changed. Word for word:

> Can you have astra touch up the models more? Something about the shortsleeve hoody is odd

> Instead of a hat, make the hood have an actual hoody, a bit more like a graphiti artist

So this round is a new outfit, not a touch-up. Your colours, the way you bake cloth, the washing machine with the banknote, goggles and mask, the palette: all that works and is yours to reuse. The cut of the clothes is new.

## What was odd ([today](review/K_today_close_hang.jpg))
- The short sleeve is a puffed ball, and below its dark cuff comes a second sleeve in the same colour with a slanted black edge. That is the game's own arm, not a shirt, and it looks like a mistake.
- The thick neck roll reads as a neck brace. Neither collar nor hood.
- Narrow waist, wide shoulders, belt over a shirt tail: a toy soldier, not a person in comfortable clothes.

## What the mod can do now
It bends cloth. Elbows, knees, shoulders, groin, waist and hood are no longer stiff parts that turn inside each other. These are my own plain shapes, tubes and a simple shell, only to try the movement: [standing and elbows](review/L_plain_light_elbows.jpg), [looking up and down, squatting](review/M_plain_nod_bow.jpg), [squat and run](review/N_plain_squat_run.jpg). Even like this it looks more like clothing than anything before. Your part is what makes it a hoodie. How it works, all numbers and limits: [BRIEF.md](BRIEF.md), rewritten, read it again completely. Pictures: [IN_GAME.md](IN_GAME.md), with many new views.

The game's own sleeves are gone, only its blue gloves are left.

## What I would like to see
1. **The hoodie.** Heavy, matt cotton fleece, one size too big. Hood **up**, no cap: made of sewn panels, soft, a little slack behind the crown, a wide double-stitched edge around the face, its lower ends crossing at the throat, folds where it gathers on neck and shoulders, two thick drawstrings with knots or metal ends. Not a helmet, not a cone, not a monk. Dropped shoulders, long sleeves that stack in soft folds above ribbed cuffs, a straight body that blouses over a ribbed hem, a big pouch pocket in front. I would make it a pullover without a zip, that says "hoodie" at first sight, but choose yourself. Player colour for hood, body and sleeves, the ribbing a darker shade of it.
2. **The face in the shade of the hood.** Dark lining, goggles that catch a light, and a sprayer's respirator: two round filters at the sides say "graffiti" at once. Filter rings in magenta or yellow are a good accent. Look direction readable from 5 m, also from half behind.
3. **The graffiti artist.** Few, bold marks instead of many specks: overspray on one forearm, a splash and two drips across the front, a wiped hand on the trousers, paint on the shoes, in the game's turquoise, magenta, yellow and white. Not the same left and right, and at least three colours, so that something is left to see on every player colour. One or two spray cans and a fat marker in the pouch, in a thigh pocket or in a holster. On the back your washing machine with the banknote as a sprayed piece: outlines with drips, a halo of overspray, bubbles, perhaps a tag "JL". Below the hood, large, readable from 5 m.
4. **Legs and shoes.** Baggy work or cargo trousers in one part each, which fall in folds onto chunky high-top sneakers with thick light soles. No knee pads, no belt over the hoodie. Quiet and dark enough that the colour stays above.
5. **Stance.** Seen from the side it should be a relaxed person: a slight forward hang of the hood, cloth with weight, no wasp waist, no armour.

These are pictures in my head, not orders. If something else looks better in the game, do that and write down why. The two sentences of the owner are the only thing that counts.

## Way of working
- Start with a quick complete version with all new parts, and look at it in the game before you spend time on details: does the cut sit right, does every seam stay closed in `elbows backs nod bow squat run`? Judge the silhouette first, in one flat colour if that helps.
- Then rounds as before, from 26 on, a paragraph each in the log. At least eight, every one with pictures from the game, some of them at 22 o'clock.
- Two views decide: `game`, because that is how it is seen while playing, and `close`, because people stand next to each other all the time.
- At the end the full set of pictures at 17 o'clock, `light@22 close@22 game@22`, and a comparison sheet with today's figure (`review/K_today_close_hang.jpg`, `renders/25_*.jpg`).
- Adapt `verify.py` to the new parts: limits of corners and triangles, seams (same place, same normal where Follow is 0), room around the glove, no gap in the bends that the brief lists.

Housekeeping as last time: at the end no `tmp`, no `ingame`, and in `renders` only JPGs that the log links to (1600 pixels wide, quality 88).

In your last message: the design in two sentences, triangles and corners per part, number of rounds, what the mod should do differently (arms closer to the body or further out, movement that looks wrong), and honestly what is still weak.
