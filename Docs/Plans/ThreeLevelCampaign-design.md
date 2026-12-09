# Three-level campaign

User request: add two more levels and more rooms/enemies on every level. Retain the current top-down Paper2D game, C++ guard/sword behavior and existing interaction/UI assets.

User-confirmed size: level 1 has five rooms/three guards; level 2 six rooms/five guards; level 3 seven rooms/seven guards. Use sequential exits rather than adding a separate level-selection interface. This fits the existing main-menu Play flow and avoids a second progression system.

Maps: `Dungeon_Blockout`, `Dungeon_Depths`, `Dungeon_Keep`. Level 1 retains the team's three original rooms and gains connected key/lever side chambers. Levels 2/3 have different serpentine/zigzag room arrangements using existing stone materials, lighting and actors. Each stage has a key door, lever door, exit, pressure gate, spikes and checkpoints; guards are distributed by room rather than spawned together.

The existing win screen becomes a level-complete screen with Next Level on stages 1/2; stage 3 shows final victory and campaign restart. Retry and pause restart reload the current level. Returning to the menu or advancing clears the old level's checkpoint and inventory snapshot. Checkpoints never restore across maps. The HUD identifies the level and displays stage-neutral objective text.

No new dependencies, networking, accounts, publishing, source-control migration or changes to the original project/main. Preserve the previous release before modifying maps. Build/test/render offscreen. Keep map authoring and native campaign code in separate file ownership domains.

Pass gates: map room/enemy counts; connected navigation from spawn through every required interaction to exit; no progression softlocks; 1→2→3 transitions through actual UI buttons; same-level death retry/checkpoints; final victory/restart/menu; existing combat/navigation checks; successful Windows packaging and visual inspection of each stage.
