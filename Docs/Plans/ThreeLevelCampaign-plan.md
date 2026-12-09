# Three-level campaign implementation plan

> Use the execution, test-first and verification skills task-by-task. Record results here; preserve existing team assets and the original workspace.

**Goal:** three playable connected levels, each with more rooms and guards, delivered as source, Windows build and gameplay evidence.

**Architecture:** reuse the current Blueprint key/door/lever/exit contract and native controller/run state. Derive stage identity from the map name. Configure existing end-screen widgets at runtime and bind their actual buttons to native stage-aware actions. Author map content through the Unreal editor API using a repeatable project script.

**Tech stack:** Unreal Engine 5.7.4, C++, Paper2D, UMG, Unreal Python, existing Diversion feature workspace.

**Spec:** `ThreeLevelCampaign-design.md`.

## Global constraints
- Maps: `Dungeon_Blockout`, `Dungeon_Depths`, `Dungeon_Keep`; menu `L_MainMenu`.
- Preserve player health and Blueprint interactions; no new dependencies.
- Retry/restarter is stage-local; final victory restart begins at stage 1.
- Navigation covers the connected playable floors and is rebuilt after registration.
- Existing south-facing guard art uses yaw 180/roll 90; use explicit Rotator keyword arguments in authoring.
- No desktop control, merge, upload or production changes. At most two repair loops per issue.

## Review focus
- Stale checkpoint/key names carried into a different map.
- Original Blueprint button handlers opening stage 1 after retry/next.
- Door/lever/exit references pointing at actors from another level or destroyed templates.
- Corridor openings and navigation blocked by decorative collision.
- New guards overlapping checkpoints or attacking during spawn before input is available.

## Tasks
1. [x] Back up release/maps and inspect map/Blueprint/widget contracts. Write campaign tests and observe the missing behavior.
2. [x] Extend `FinalPlayerController.h/.cpp`: stage helper/actions, map-scoped run state, end-screen button configuration and HUD level text. Add `Tests/CampaignTests.cpp` for transitions/current retry/state isolation.
3. [x] Create a repeatable map-building script under `Scripts/`: expand stage 1 and author stages 2/3 with distinct layouts, linked interactions, checkpoints, guards and complete navigation bounds. Produce a route/count manifest for verification.
4. [x] Verify each map's counts, actual nav connectivity and physical route; verify UI stage progression, death/retry and final restart. Update existing tests whose old single-map assumptions no longer apply.
5. [x] Visually inspect offscreen captures, review final changes, package all three maps for Windows and refresh source/build/video archives and documentation.

## Progress
- Baseline inspection: existing release has one map and hard-coded stage-1 restart buttons. Last release's 15 unique gameplay/enemy tests passed, plus cooked guard and physical walkthrough checks; historical obstacle-contact intermittency is documented.
- Backup and contract inspection complete. Baseline campaign test failed on the existing RESTART label instead of NEXT LEVEL. Native campaign UI/state code builds successfully. Map authoring verified stage1 5 rooms/3 guards; a new-door read-only runtime property write was removed in favor of asserting the Blueprint's fresh closed default.
- All maps authored and reloaded: Blockout5/3, Depths6/5, Keep7/7. Source route manifest generated. Optional size question received no answer during inspection/authoring, so the stated default progression is being used. Native progression verification and physical routes remain pending.
- Campaign UI flow passed: actual buttons advance1→2→3, death Retry and pause restart stay on stage2, checkpoints/keys clear on transition, final Restart beginsstage1, menuPlay returnsstage1. Added every-guard patrol/navigation and direct-travel checkpoint-isolation coverage. Physical walker is being adapted to the new routes.
- User confirmed the proposed5/6/7room and3/5/7guard progression. Physical journey completedstages1/2 and exposed an immediate stage3Retry race; reviewer independently confirmed it. Native end-screen parent now binds actions onConstruct, sets checkpoint resume beforeclick, pauses gameplay and prevents post-victory damage. Same-frame Retry and victory protection regressions pass; full physical re-run and cooked verification pending.
- Full PhysicalJourney re-run PASSED all3stages, including an actual stage3 death/retry from checkpoint and final campaign restart. Existing Final gameplay suite10/10 passed. New UI parent fix passed read-only reviewer follow-up; cooked campaign tests and packaging remain.
- Final immediate-next-label/victory protection test PASSED. Three-map cooked Development build SUCCEEDED. Cooked Campaign suite (4tests, including physicaljourney) and Shipping package launched offscreen; these results are the remaining delivery gates.
- Cooked Campaign4/4 PASSED; Shippingall3mapsSUCCEEDED; full3levelrecordingPASSED3869frames. SourceFinal10/10 andCampaign4/4 passed. SourceEnemy5/5passedafter a reviewed test-only contact/penetration measurement correction with controlledpositiveprobes; no gameplayphysicschange. Finalreview found no important remaining defect. Video encoding andarchive integrity checks remain.
- Delivery checks COMPLETE: 128.466667-second1280x720H264/AAC30FPS video fully decoded, 12-secondcampaignpreviewandcombatpreviews decoded; source andWindowsZIPintegrity checks passed withSHA256 manifests. Native/core19unique tests passed; cookedCampaign4/4 passed. Original/main untouched, pre-expansion release backed up underwork/three-level-baseline. No publishing orcourse upload. Manual interactiveShippingQA remainsoutside the offscreen validation performed.
