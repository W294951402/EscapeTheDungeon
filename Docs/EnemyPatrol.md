# Enemy patrol

Open this project with Unreal Engine 5.7.4, open `Content/Maps/EnemyAITest`, then press Play. The orange placeholder enemy walks between the two green markers, goes around the grey obstacle, and pauses at each end. The map includes a preview camera.

The behavior is C++ in `Source/EscapeTheDungeon/EnemyCharacter.h` and `EnemyCharacter.cpp`. Select `Enemy_Patrol` in the level and expand Enemy > Patrol in Details to adjust:

- Patrol Point A and B: two different actors on navigable ground.
- Patrol Speed: 240 Unreal units per second initially.
- Wait At Point: 0.75 seconds initially.
- Acceptance Radius: 50 units, plus the enemy's collision radius.
- Patrol Status: read-only runtime information while playing.

Stop Play before changing setup values. Press P in the editor viewport to inspect navigation coverage. The test map uses dynamic navigation generation so its navigation can rebuild when opened on another computer.

`AAIController::MoveToActor` requests a complete navigable path. Successful arrival starts a timer, then the enemy switches to the other point. Failed or interrupted moves retry after one second. Missing or duplicate patrol points stop the patrol safely. Ending play clears the timer and removes the move-completion delegate.

This test map isolates patrol. The integrated dungeon also uses line-of-sight detection, chase, cooldown attacks and enemy health. The dungeon's run initialization explicitly builds its dynamic navigation after level components register, because the authored map has no baked tiles. Navigation bounds cover the existing connected rooms and corridors so pursuit does not freeze at the first room boundary. The placed guard's south-facing artwork uses a 180-degree yaw offset; keep its roll at 90 degrees for the top-down camera.

This is now a native C++ project. Teammates need the Unreal-compatible C++ build tools to compile its module after syncing source. Share `Source`, the `.uproject`, configuration and content. Generated `Binaries`, `Intermediate`, `Saved`, IDE files and cache folders are excluded by `.dvignore`.

No commit or merge is made automatically.

## Verification

The Unreal 5.7.4 editor build succeeded. All three gameplay automation tests passed: `PatrolRoundTrip`, `MissingPatrolPoints`, and `FailedPathRecovery`. The round-trip test checks actual travel around the obstacle, full capsule clearance, no blocking overlaps, an arrival pause and floor height. Recovery checks that an unreachable goal does not cause continuous move requests and that movement resumes after the goal becomes reachable; it also exercises a zero configured wait. The missing-points test checks safe idle behavior.

The movement test was observed failing against the generated empty class before implementation. Test assertions later exposed a saved collision-profile issue on the visual markers; their persisted profile is NoCollision. `ActualDungeonGuard` additionally checks the placed guard's real patrol, pursuit after the player retreats, artwork facing and attacks at a stationary target. This regression is also exercised against cooked game data. Melee uses horizontal range plus vertical capsule overlap, matching ground-based navigation and avoiding a gap between arrival and attack.
