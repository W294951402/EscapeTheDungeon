# Final submission notes

This release extends the team's alpha into a three-level campaign. Level 1 retains the original three main rooms and adds two side chambers; levels 2 and 3 use new connected layouts. Existing menu artwork, HUD, player health, key inventory, doors, lever and exit Blueprints are reused. The original workspace and team main were not overwritten.

| Stage | Map | Rooms | Guards |
| --- | --- | --- | --- |
| Outer Dungeon | Dungeon_Blockout | 5 | 3 |
| The Catacombs | Dungeon_Depths | 6 | 5 |
| The Citadel | Dungeon_Keep | 7 | 7 |

## Design changes and feature coverage

The original technical design requested a third-person mouse camera (F001a). Team main at dv.commit.39 instead implements a top-down Paper2D game. This release preserves that team direction. Declare this change alongside the original design document; it does not implement the original third-person camera.

| TDD IDs | Final behavior |
| --- | --- |
| F001b | Walk with WASD, sprint with Shift, jump with J. |
| F002a-c | E interacts with nearby objects; keys update inventory and unlock the key door. |
| F002d-e | Per-level objective text follows key/door/lever progress; the first two exits offer Next Level and the third completes the campaign. |
| F003a,c | The lever opens the second door; door/lever state and objective text provide feedback. |
| F003b | Two pressure plates raise a temporary gate; it closes after a delay when clear of the player. |
| F004a | Existing Blueprint player health handles damage, death and the lose screen. |
| F004b-c | Native guard patrols and chases on NavMesh, checks line of sight, attacks at short range with a cooldown, and returns to patrol. |
| F004d-e | Existing Space attack applies damage with its cooldown. Guard has health, hit feedback, health bar and defeat. |
| F005a | Three connected levels with 18 rooms, distinct routes and 15 guards. The original core rooms remain in level 1. |
| F005b | The visible spike area deals damage while occupied, limited by a cooldown. |
| F005c | Level-local session checkpoints restore position and the inventory/door/lever snapshot after death. |
| F006a-b | Existing health/key HUD plus current objective, interaction prompts and controls. |
| F006c-d | Main menu, pause/resume, current-level restart/retry, main-menu return, Next Level, final victory and campaign restart. End screens pause gameplay and prevent further damage. |
| F006e | Level restart reloads its actors; retry restores its checkpoint. Transitions clear old-map state; final Restart begins level 1. |
| F007a | Original pickup, door, lever, attack, hurt, checkpoint, win/lose sounds and looping ambience. |
| F007b | Existing stone materials with differentiated light palettes across the three stages. |
| F007c | Generated knight/guard sprites, a visible sword swinging through a 130-degree arc, movement/hit feedback and guard health display. Space keeps the player grounded; J jumps. |
| F008a | Extra rooms, new level layouts and pressure-gate/trap combinations are included. |
| F008b | Optional two-pattern boss is not included. |

Checkpoint data is session-only and map-specific. Returning to the menu, advancing, or restarting the current level clears the old snapshot. Retry stays on the current level, restores full health and the saved progression snapshot; actions after the snapshot reset. Enemies reset on reload. Completion freezes gameplay, so a pursuing guard cannot turn victory into a lose screen.

## Credits

See `SourceArt/CREDITS.md`. The two new character images are AI generated originals; new audio is original mathematical synthesis. Existing team assets remain in place. No paid assets were added.

## Source build and verification

Use Unreal Engine 5.7.4 and the C++ tools described in the root README and `.vsconfig`. Open the project and allow its native module to rebuild. On the development machine the engine is installed at `D:\UE_5.7`.

From the project directory in PowerShell:

```powershell
$Project = (Resolve-Path '.\EscapeTheDungeon.uproject').Path
& 'D:\UE_5.7\Engine\Build\BatchFiles\Build.bat' EscapeTheDungeonEditor Win64 Development "-Project=$Project" -WaitMutex -NoHotReloadFromIDE -NoUBA
```

Native automation tests run in `-game`. The enemy suite uses `/Game/Maps/EnemyAITest`; the final gameplay suite uses `/Game/Maps/Dungeon_Blockout`. Test-only capture and automation code is excluded from Shipping builds by `WITH_DEV_AUTOMATION_TESTS`.

## Verification results

- Ten final gameplay automation tests passed: the placed dungeon guard, checkpoint death/retry and full reset, jump/landing, physical menu-to-win traversal and restart, pressure gate, both movement axes, release controls, spike cooldown, four-direction sprite facing, and sword animation/damage/cooldown. The facing test also checks stopping behavior. (Tests group related assertions.)
- Five enemy tests passed: actual-player chase/attack/cooldown/recovery, damage/death, missing patrol points, failed-path recovery and round-trip navigation around an obstacle.
- Four campaign tests passed: every guard's path/movement and map-scoped checkpoint isolation; physical movement/combat/interactions through all three levels; actual Next/Retry/Restart/Menu button flow including a same-frame Retry click; and immediate victory protection/Next-button readiness. Together with the ten Final and five Enemy cases, this is 19 unique source gameplay tests.
- All four campaign tests also passed in a cooked standalone Development build containing all three maps. The physical run completed all required interactions and exercised checkpoint recovery on level 3, without health changes or actor teleports in the physical walker.
- Run initialization builds dynamic navigation after components register. Bounds cover connected rooms and corridors; each guard has two valid patrol targets. The south-facing guard artwork uses yaw 180/roll 90. Melee uses horizontal range plus vertical capsule overlap, preserving damage/cooldown values.
- Windows Shipping build, cook, stage, package and archive completed successfully with all three maps explicitly included. A manual interactive Shipping walkthrough was not performed after desktop control was declined; cooked Development and offscreen gameplay verification cover the complete campaign.
- The three-level recording passed its own physical gameplay test. The MP4 is 1280×720, 30 fps, H.264/AAC; its format/decode checks accompany delivery. It includes the menu, pause/resume, combat, level transitions and final victory/restart. The soundtrack uses original game audio assets mixed against captured event times; it is not system-audio recording.
- Recast/crowd-manager initialization and nav-tile cache-size warnings occur during reload; gameplay/path assertions pass. A prior obstacle assertion mistook raw Chaos corner contact for positive penetration. The test harness now validates positive center/corner penetration on the actual simple-collision fixture, fails positive MTD depth without added tolerance, and rejects unsupported blockers. Existing side-clearance, round-trip, floor and pause checks remain. The corrected five-test enemy suite passed with a real raw-contact/no-penetration sample; this is a test measurement correction, not a gameplay collision change.

The source and build archives pass ZIP integrity checks. No course upload, publication or merge to the team's main branch was performed. All changes remain in the separate integrated project; use the original workspace to return to the earlier version.
