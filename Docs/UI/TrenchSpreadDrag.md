# Trench spread drag (infantry only)

With only infantry squads selected, right-click on a trench and drag the rotation arrow. The preview spreads the
soldiers along that trench. The further you drag, the longer the stretch of trench they cover. Releasing the button
gives the move order the preview showed.

## Rules

- **When it applies.** The selection is squads only (the squads-only move preview), the rotation arrow is being
  dragged (`bFacingChosenByPlayer`), and a trench firing step (`ERTSCoverType::TrenchStandUp`) lies within
  `TrenchSpreadStartRadius` (250 cm) of where the drag began. Otherwise the regular formation plan is used.
- **Width.** The stretch is `DragLengthToTrenchSpreadWidth` (2) times the arrow length, centred on where the drag
  began. That is the same ratio as the vehicle arrow formation (`FFormationDragLineLayout::ComputeArrowFrontWidth`).
  Where the trench ends on one side, the stretch slides along to the other side.
- **Short drag.** When the stretch holds fewer firing steps than soldiers, the soldiers stand on neighbouring steps
  around the anchor.
- **Even spacing.** Inside the stretch the soldiers stand as evenly as the firing steps allow. The first and last
  soldiers stand at the ends of the stretch.
- **Wall.** A trench has steps on both walls. The wall whose soldiers look the way the arrow points wins (it costs
  `TrenchWallFacingPenalty`, 200 cm, to pick the other one). When the arrow runs along the trench, the nearer wall
  wins. The spread follows that wall only.
- **Bends and joined trenches.** The chain walks from step to step (`TrenchChainLinkDistance`, 400 cm). A step joins
  only when it faces the way its neighbour does (`TrenchChainNormalSimilarity`, 0.5). So the chain follows a bend and
  carries on into a trench joined at its end, but never jumps to the far wall. The kit has one step per wall every
  125 cm, and the walls alternate (`Tools/FieldTrenches/field_trench_kit.json`). The bend pieces turn a step by about
  20 degrees, so the chain follows them. Beside a trench position, two far-wall steps are cleared, which leaves a
  375 cm gap. That is why the link distance is 400 cm.
- **90-degree corners.** `Corner_90`, `Tee` and `Cross` turn the wall's facing by 90 degrees in one step, so the chain
  ends there. A spread that runs into such a corner slides along the trench the other way instead.
- **Squads.** The squads fill the picked steps one after another, in their order along the trench. So each squad
  holds one connected stretch and paths do not cross. A squad's move location is the middle of its stretch.
- **Too few steps.** Whole squads go into the trench first. The squad that gets the last steps lines its other
  soldiers up behind them (`RegularBehindCoverDistance`). Squads left without a step stand in the picked formation
  shape behind the trench, front row just behind it, and may still take other cover close by.
- **Guns.** A free trench position of the player inside the stretch is manned first: its operator step replaces the
  picked step closest to it (see `TrenchPositions.md`).
- **Taken steps.** Steps that soldiers outside the selection hold stay in the chain
  (`FSquadMovePlanRequest::TakenTrenchSteps`), so the spread walks past them, but no soldier is put on one.

## Code

- `Player/SquadMovePreview/SquadMovePlanner.cpp`: `TryBuildTrenchSpreadPlan` and its helpers in
  `SquadMovePlannerPrivate`. Settings are in `FSquadMovePlannerSettings`. The request field is
  `FSquadMovePlanRequest::TrenchSpreadDragLength` and the plan flag is `FSquadMovePlan::bIsTrenchSpread`.
- `Player/SquadMovePreview/SquadMovePreviewComponent.cpp`: `UpdateDragSpread` remembers the arrow pull
  (`FSquadMovePreviewDragSpread`). The preview replans when the pull changes by 25 cm.
  `GetTrenchSpreadDragLengthForOrder` hands the same pull to the move order. The arrow is already released when
  the order is given.
- `ACPPController::Tick_UpdateSquadMovePreview` passes `bCursorHit`. A frame without a cursor hit keeps the last
  pull.
- The cover query widens with the drag only after a normal-radius query found a trench step at the anchor
  (`FSquadMovePlanner::GetIsAnchorAtTrench`). A drag elsewhere costs what it did before. The wide query is capped at
  `MaximumTrenchSpreadQueryRadius` (60 m).
- The order plans from the arrow's foot (`FSquadMovePreviewDragSpread::Anchor`), as the preview did, not from the
  navmesh-projected click. The drag counts for an order within 300 cm of it.

## Tests

`Tools/SquadMovePreview/run_squad_move_planner_tests.ps1 -Configuration DebugGame` runs `RTS.SquadMovePlanner.*`
headless. Five tests cover the spread:

- `TrenchSpreadGrowsWithTheDrag`
- `TrenchSpreadPicksAWallAndNeedsATrench`
- `TrenchSpreadFollowsABend`
- `TrenchSpreadKeepsSquadsTogether`
- `TrenchSpreadWalksPastTakenSteps`

The map test runs on a real trench: `-SquadMovePreviewValidate -SquadMovePreviewTrenchSpread` on
`/Game/RTS_Survival/Maps/TestCover/TestFieldTrench` (`-game -nullrhi`). It drags the arrow 15 m from the trench step
nearest the player squads, through `ApplyPreviewInput`, the way the player controller does. It checks that the
spread is wider than for a 1 m drag and that the order uses the steps the preview showed. It then issues the order
and expects every soldier planned onto a step to hold it after 35 s. Soldiers in the open are not checked there:
enemies fire on the squads on that map, so they take automatic cover. The log line `trench_steps=` gives the real step spacing. Look for
`RTS_SQUAD_PREVIEW_TEST RESULT`.
