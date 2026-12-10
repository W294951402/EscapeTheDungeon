# Escape the Dungeon

Three-level top-down dungeon escape game (Paper2D) for CS 415. Find keys, open passages, pull levers, avoid traps and survive the guards.

| Level | Map | Rooms | Enemies |
| --- | --- | --- | --- |
| 1 - Outer Dungeon | Dungeon_Blockout | 5 | 3 |
| 2 - The Catacombs | Dungeon_Depths | 6 | 5 |
| 3 - The Citadel | Dungeon_Keep | 7 | 7 |

Required engine version for editing/building: Unreal Engine 5.7.4. The packaged Windows game runs without Unreal Editor.

This final integration builds on team main at dv.commit.39. The team changed the original third-person camera design to top-down Paper2D; this release keeps the existing perspective, dungeon, UI and interaction Blueprints.

## Playing the game (no Unreal needed)
1. Download `EscapeTheDungeon-Windows.zip` from the GitHub release.
2. Unzip it and double-click `EscapeTheDungeon\EscapeTheDungeon.exe`.

If Windows reports a missing DLL (such as `VCRUNTIME140.dll`), run `Engine\Extras\Redist\en-us\vc_redist.x64.exe` in the game folder once.

## Building the playable zip
Needs UE 5.7.4 and an up-to-date Visual Studio 2022 (17.14 or newer, so it has MSVC 14.44) with the components in `.vsconfig` (Visual Studio Installer > More > Import configuration). Older compilers can still open the project in the Editor, but packaging fails with `unresolved external symbol __std_mismatch_4`.
1. Close the Unreal Editor.
2. Double-click `Scripts\Package-Windows.bat`. It finds UE 5.7 through the Epic Launcher; if it can't, set the `UE_ROOT` environment variable to the engine folder.
3. When it finishes, share `Packaged\EscapeTheDungeon-Windows.zip`. The first build takes 20–40 minutes, and later builds are faster.

The menu and the three levels to cook are listed in `Config/DefaultGame.ini` (`MapsToCook`). If you add a level, add it there, or the packaged game can't open it.

## Running in the editor
1. Install Visual Studio with "Game development with C++" (you can import `.vsconfig` in the Visual Studio Installer).
2. Open `EscapeTheDungeon.uproject` with UE 5.7.4. Click Yes when it asks to rebuild modules.
3. Open `Content/UI/L_MainMenu` and press Play.

## Controls
WASD move, Shift sprint, J jump, Space swings the sword in your facing direction, E interact, Esc pause/resume. Sword attacks preserve the existing damage and cooldown. In the pause menu: Enter resumes, R restarts the current level, M returns to the main menu, Q quits. The alpha self-damage key is blocked.

## How to win
Explore the rooms to find each level's key, then open its key door with E. Fight or avoid the guards. Find and pull the lever to open the next passage, avoid spikes and cross the pressure gate while it is raised. Interact with the exit and click Next Level on levels 1 and 2. Escape level 3 for final victory; Restart there begins a fresh campaign.

Checkpoint markers save your position and current key/door/lever progress when crossed. After death, Retry stays on the current level and returns to its last checkpoint with full health; progress after that checkpoint is reset and enemies respawn. Pause Restart clears the current level's checkpoint. Advancing or returning to the menu clears the previous level's snapshot. Saves last for the current game session.

## Final additions
- Three connected levels with 18 rooms and 15 distributed guards, distinct routes and lighting.
- Native enemy patrol, line-of-sight chase, attacks with cooldown, health and defeat.
- Spike damage, a temporary pressure gate, session checkpoints and pause controls.
- Objective and interaction prompts, readable controls, player/guard feedback and enemy health bar.
- Original generated character artwork, nine original synthesized sound effects/ambience.

## Authoring and tests
`Scripts/build_campaign_maps.py` authors the maps and writes `Docs/CampaignRoutes.json`. After changing routes, run `python Scripts/export_campaign_test_routes.py` and check with `--check` to regenerate the physical-test header. `Scripts/configure_campaign_ui.py` parents the existing end-screen artwork to the native campaign widget; build the C++ module before running either Unreal script. These scripts are optional for playing the already-authored project.

See `Docs/FinalSubmission.md` for feature coverage, verification and credits. `SourceArt/` includes the original artwork and sound files.

## Project layout
- `Content/Player`: player (BP_Player), input, BP_DungeonGameMode, player test map
- `Content/Maps/Dungeon_Blockout`: main level
- `Content/Interaction`: keys, doors, lever, exit gate, BPC_Interactor
- `Content/UI`: main menu, HUD, win/lose screens
- `Content/Enemies` + `Source/EscapeTheDungeon`: C++ patrol enemy (see `Docs/EnemyPatrol.md`)
- `Content/Environment`: dungeon materials and textures

## How the systems connect
- Damage: enemies and traps call Apply Damage on the player. The player's attack calls Apply Damage on what it hits, so enemies need Event AnyDamage.
- HUD: the map creates WBP_PlayerHUD. The player uses it (or makes its own if none exists) and calls UpdateHealth. BPC_Interactor calls UpdateKeys.
- Interaction: objects implement BPI_Interactable. The player has BPC_Interactor and calls Try Interact on E.
- Game mode: Dungeon_Blockout uses BP_DungeonGameMode (Default Pawn = BP_Player).

## Version control (Diversion)
Work on your own branch, open a review into the integration branch ("UI, Enemy AI, Map"), and merge integration into main when it's tested. Don't commit Developers/. Maps and Blueprints can't be merged, so only one person edits a map at a time.
