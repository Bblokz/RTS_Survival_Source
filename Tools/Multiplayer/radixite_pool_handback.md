# Radixite pools hand-back, 2026-12-18

**Integration blocked on one file outside the assignment.** The working tree alone does not deliver deterministic
Blueprint rolls. The NoDecal asset references SetRandomStaticMesh, SetCompRandomRotation and SetCompRandomScale.
The functions on AEnvironmentActor call FRTS_SceneManipulationLibrary directly. Those helpers still draw from
global RNG. The proposed change in [pool_scene_rolls.patch](pool_scene_rolls.patch) passed a read-only applicability
check against this checkout. Approval to edit that shared file is pending. Integrate it before judging parity.
No shared scene library, ResourceComponent, Harvester or Blueprint file was edited.

## Source changes relative to d0ec44e3

- Resources/RadixitePool/RadixitePoolCrystalsComponent.{h,cpp} ? BeginPlay and InitSlotLayout build every
  authored spot locally. GetCrystalSeed hashes the PIE-normalized level package, actor name, slot and generation.
  SpawnCrystal sets the stream and marker before construction. Only the host or standalone game binds gameplay
  callbacks and remembers blockers. NoteSlot records partial cuts, empty, destruction and actual replacement.
  ApplyHostSlot and TickGrow advance the same curve using the estimated age. Removed growth look notes.
- Resources/Resource.{h,cpp} ? InitPoolCrystal, GetPoolStream, GenerateResourceAttachments and ApplyPoolAmount.
  The latter sets the reflected remaining field, broadcasts OnAmountChanged, then invokes storage callbacks
  in harvest order. RadixitePoolRolls.h supplies the weighted picker used by the proposed helper patch.
- Game/Net/State/RTSNetHostRuntimeActors, RTSNetRuntimeActorKinds and RTSNetHostWorld ? exclude tagged instances
  in OnActorSpawned, ClassifySpawned and GetIsPlainActor. GetIsTakenAwayOnHostsWord guards client collapse.
  Ordinary resource nodes retain kind 7. RTSNetSmokeSpawnProbes exempts those crystals and counts pool_crystals.
- Game/Net/State/RTSNetPoolSlots.{h,cpp} ? Note stores one revision per changed slot. CollectPools queues the
  latest revisions per connection. RTSNetStateChannel_RuntimeActors.cpp has one call in FeedRuntimeActors.
  RTSNetWorldRecords.{h,cpp} adds format 5 kind 4. RTSNetClientWorld queues snapshots until the map actor, slots
  and clock exist, then applies them in Tick. Both wire models and both known-byte test files were updated.
- Game/Net/Smoke/RTSNetSmokePools.{h,cpp}, RTSNetSmokeSubsystem.cpp (one include and one call),
  Tools/Multiplayer/compare_net_smoke_pools.py and run_net_smoke.ps1 add the paired check and -DrivePools.
  Slice 6 section 11 describes the wire and the smoke.

## Decisions

| Decision | Why | Rejected |
|---|---|---|
| Keep authored positions, yaw, actor scale, delay and duration | rp_build.py and pool settings supply constants. Initial crystals are full size. | Adding jitter or a new initial growth phase would change host play. |
| Seed the actual Blueprint helpers per crystal | Mesh, tilt and size affect both appearance and yield. | Global reseeding, runtime function hooks and rerolling after construction can affect unrelated actors or leave the wrong yield. |
| Let the host start a generation after blockers clear | Occupancy differs between peers. A negative start preserves growth before the channel clock began. | Predicting retries on the client or sending every scale tick. |
| Distinguish destroyed from zero remaining | An empty stump can remain visible. | A single depleted flag loses that distinction. |
| Preserve the original amount via reflected TotalAmount | SetExactAmount resets the denominator and the field is protected. A typed setter would require another file. | Calling HarvestResource on a puppet. Existing Harvester.cpp client work and idle gates already prevent that path. |

## Checks and residual risk

Passed world_records_model.py --check (5), runtime_actor_records_model.py --check (12), both pool and runtime
actor comparator self-tests, PowerShell syntax, git diff --check on the assigned edits and git apply --check
on the proposed patch. No Unreal process, build or writing git command ran.

Added RTS.Net.State.Pools.Rolls in Resources/RadixitePool/Tests/RadixitePoolNetTests.cpp and LateJoin,
Reader and EmptyAndDestroyed in Game/Net/State/Tests/RTSNetWorldRecordsTests.cpp. Rolls compares two components
and stream draws with sample weights. It does not execute the Blueprint. The smoke is the integration check.

Compile and runtime items to verify include the UE5.5 CustomPreSpawnInitalization callback, reflected FIntProperty
access, automation friend declaration, and the Blueprint component name Crystal used for the look log. An
unknown look means the mesh check lacks evidence. Grounding still traces local visibility. Divergent transient
blockers there can change height. Growth uses the clock estimate at receipt and game time thereafter, so
independent pauses and speed changes need live coverage. The client pending queue holds at most 4096 slots.
A streamed level reloaded after a snapshot was consumed needs another change or reconnect to restore that slot.
The pre-existing smoke subsystem exceeds 700 lines and received only the explicitly requested two lines.

## Orchestrator run order

1. Obtain scope approval and integrate the shared helper patch. Build RTS_SurvivalEditor Win64 Development
   or DebugGame with map tests enabled. Check the real NoDecal construction script for additional random nodes.
2. Run RTS.Net.State.Pools, RTS.Net.State.WorldRecords and RTS.Net.State.RuntimeActors, then
   RTS_Survival/Resources/RadixitePool/Tests/run_radixite_pool_test.ps1 with the matching configuration.
3. Run Tools/Multiplayer/run_net_smoke.ps1 -Label pools -DrivePools -Seconds 30. The default RTS_ToCopySmall
   binary had no direct pool reference. The switch creates a named Siedetopf on each side above the play area.
   Verify state_pool_crystals, gate 5, known mesh names and no crystal runtime copies. Repeat with the combined
   runtime actor drive for at least 75 seconds.
4. On a map with a placed pool, join after a partial harvest, with an empty stump, during a blocked retry,
   and mid-growth. Check top-down chunks, amount, phase, no client harvest, no duplicate spawn and no stale FX.
   The synthetic drive covers a partial cut and destruction, not every one of these live paths.
