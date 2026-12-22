# Untracked object pointers

The garbage collector frees destroyed actors, components and unused assets about once a minute. It clears every pointer to
them that it knows about. A pointer it does not know about keeps its old address. The next use reads freed memory, and `IsValid()`
does not protect against that: it can pass on freed memory.

The 2026-12-22 co-op crash (`UHoverCommandIconComponent::RefreshPrediction`, freed `PrimarySelectedUnit`) had this cause:
`AGameUIController::M_currentGameUIState` was a struct with `UPROPERTY` pointers inside, but the struct member itself had no `UPROPERTY`.

## Rules

| Case | Use |
| --- | --- |
| Member that points to an object, or a `TSubclassOf` / `TScriptInterface` | `UPROPERTY()` |
| Struct member with object pointers inside | `UPROPERTY()` on the pointers **and** on the struct member |
| Runtime-only state in an actor, component or widget | `UPROPERTY(Transient)`, so nothing new is saved into maps and Blueprints |
| Object owned by someone else, or a holder that outlives the world | `TWeakObjectPtr`, checked before every use |
| Map keyed by an actor that is only an identity | `TObjectKey<T>` as the key type |
| Array of arrays or map of arrays | wrap the inner array in a `USTRUCT`, or keep a flat `UPROPERTY` array of the assets |
| Struct held by `TSharedPtr` / `MakeShared` | weak pointers only: `UPROPERTY` does nothing there |
| Timer or async lambda | capture weak pointers, or `TStrongObjectPtr` for an asset that must stay loaded |
| Timer on a plain struct inside an actor | `BindWeakLambda(OwningActor, ...)`, never `BindRaw` |

After a collection a tracked pointer is null, so its users still need a check.

## Scanner

Run from `Source`:

```powershell
python Tools/Debugging/find_untracked_uobject_pointers.py
```

It prints nothing and exits 0 when every pointer is tracked. For a hit that is safe, write `gc-safe: <reason>` in the comment above the
member or add it to `ACCEPTED` in the script. `--all` also lists accepted hits.

It reads the text of the code, not the compiled types. It leaves out raw pointers in local variables: the memory of a destroyed object
stays until the next collection, which runs between frames, so such a pointer is not freed while its function runs. No game code forced
a collection in the middle of a function on 2026-12-22 (`OpenLevel` and `ServerTravel` wait until the frame ends); `CollectGarbage()`
there would break this. An object can still be destroyed by then, so check `IsValid` after a call that can kill it.
It does not find weak pointers that are used without a check, or raw pointers passed as extra arguments to `CreateUObject`,
`BindUObject` or `CreateStatic` (the 60 calls with extra arguments were checked by hand on 2026-12-22).

Weak pointers used without a check were searched on 2026-12-22: 184 uses with no check in the same function (read by hand, with their
callers) and 248 with some check (175 confirmed by script to test the same pointer, the rest read by hand). Four were wrong:

- `UActionUIManager::HideWeaponRangeRadius` went through the main selected unit, which can be destroyed while its range is shown.
- `UEnemyFormationController::OnFormationReachedFinalDestination` went through every unit of the formation, dead ones included.
- `URTSOverlapEvasionComponent::Timer_RecheckPendingOverlaps` kept running after a dying vehicle lost its controller, and with it the
  path component the timer uses.
- `UHealthComponent::SetLocalLocation` checked the widget and then used the widget component.

None of the four has been seen to crash; they were found by reading. Take
extra care with `TWeakInterfacePtr`: in Shipping its `->` does not return null for a destroyed object but the old address, so it reads
freed memory. A plain `TWeakObjectPtr` gives null.

Also checked on 2026-12-22, no stale pointer found: static and global variables that hold objects (found by text search), and the
background work for targets, resources, destructibles, cover, campaign placement and frame capture. It only gets copied values and weak
pointers and answers on the game thread; keep it that way, and never call `Get()` on a weak pointer from a background thread.
`FAllUnitThread` has no code and is never created. The destructible search read the first entry of a list that could be empty; it now
returns first (guard added after the 08:02 build; both Blueprints of that class fill the list, so it was not reachable with them).

A lambda that is stored in a variable first and then handed to a timer or delegate is covered since 2026-12-22. That form hid a real
fault: `UMissionBase::DiginFortifyVehicleOverTime` kept a raw tank pointer until its timer fired.

A new or changed `UPROPERTY` changes the cooked layout: rebuild the editor DLL before the next cook, and cook fully.

## Scanners for lists and maps

Shipping has no bounds checks: a position outside a `TArray`, or `Map[Key]` with a missing key, reads or overwrites other memory.
Adding to a `TArray` can move it, so a reference into it can point to freed memory afterwards. Run from `Source`:

| Scanner | Finds | Mark for a safe place |
| --- | --- | --- |
| `find_container_reentrancy.py` | a list that can change while a loop runs over it; an item reference used after its list can have changed | `reentrancy-safe: <reason>` |
| `find_container_reentrancy.py --grow` | the same, for additions only, followed through more calls | `reentrancy-safe: <reason>` |
| `find_unchecked_ends.py` | first or last item taken without a size check | `ends-safe: <reason>` |
| `find_unchecked_indices.py` (about 2 minutes) | any other position, `Map[Key]` and `FindChecked` without a check in the same function | `index-safe: <reason>` |

```powershell
python Tools/Debugging/find_container_reentrancy.py
```

Exit code 0 means that nothing new was found. The places that were read on 2026-12-22 are in the `accepted_*.txt` files beside the
scripts. An accepted place is known by its file, function and code, not by its line, so a change around it is **not** reported again:
when you change who calls such a function, read it again. `--accept` puts every place found on the list; use it only after reading them.

The scanners read text. They do not see a check that is in the calling function, so a hit is a question, not a fault. They miss lists
that are reached only through `auto`, a type alias or a getter, and calls that go through Blueprints. Test code
(`Tests`, `UnitTests`, `Smoke`) is left out.

What the reading found and fixed on 2026-12-22 (none was ever seen to crash):

| Place | Fault |
| --- | --- |
| `UMissionManager::Tick` | a mission that ends or starts another one changes the list that is being looped over |
| `UMissionManager::EndPlay`, `SpawnSeededChoiceGroups` | the same loop; a reference used after the list could grow |
| `FMissionSpawnCommandQueueState` `HandleSpawnedActor`, `NotifyMissionSpawnCompleted` | the mission was told about a spawn while a queue item was still in use |
| `GuardController` `TryStartAutoGuarding` | position not checked |
| `WerkWaveDirector` `LaunchWave` | returned a reference into a list that grows |
| `EnemyBuildingTrainerComponent` `OnActiveJobTrainingTimeDone`, `EnemyStrategicAIComponent` `TrainingSpawnBatchTimerTick` | item used after a spawn request that can change the list |
| `RTSGarrison` `Enter` | first unit of a network command that could be empty |
| `AircraftWeapon` | first fire socket of a weapon without sockets |
| `PlayerResourceManager`, `RTSOwnerWallet.inl` | drop-off already destroyed, or with a resource the player does not have |
| `Projectile` `GetSystemFromType` | effect type missing in the Blueprint map |
| `RTSLandscapeDivider` `GenerateBiomeRegions` | preset regions that cover the whole landscape leave an empty list |

The packaged build of 2026-12-22 12:07 has all these fixes. With a collection every 10 frames it passed the selection test (alone, and with
two players on one PC), chaos, the Berlin smoke test and `-SkirmishBreak` without a crash. The fixed places themselves have no test of
their own: the tests show that the game still works, not that each fault was reached.

## Tests

`-SelectionPointerTest` (`RTS_Survival/UnitTests/SelectionPointerTestRunner.cpp`) repeats the 2026-12-22 crash six times: it selects two
units, takes the primary one out of the selection with a shift marquee, destroys it, collects garbage, fills the freed memory with other
data and runs the hover icon. Outside a match it ends with the delayed dig-in order of a mission on tanks that die before the timer fires.
It writes `RTS_SELECTION_POINTER RESULT PASS|FAIL`. It is compiled into the editor and the `RTS_SurvivalShippingMapTests` exe:

```
RTS_SurvivalShippingMapTests-Win64-Shipping.exe /Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall -SelectionPointerTest
```

The first four rounds use harvesters. The weapon panel keeps the guns of the main selected unit in memory, and with them the whole unit,
so an armed unit is not freed while it is the main one, and a stale pointer to it does no harm yet.

On 2026-12-22 the old code was put back in throwaway packaged programs. The old selection code crashed in
`UHoverCommandIconComponent::RefreshPrediction` and the old dig-in code in `ICommands::DigIn`. The fixed code passed the same test.

In a co-op match the switch works on both sides. Start both games with `play_coop_berlin.ps1` and add `-SelectionPointerTest` to their
arguments. The host also spawns and destroys tanks of the guest, and the guest runs the same steps on its copies of them. The guest exits
when it has finished. A round in which the player cannot see both tanks counts as interrupted, because a match does not select them.

To find other stale pointers sooner, run any map test with a collection every 10 frames instead of once a minute:

```
"-ini:Engine:[ConsoleVariables]:gc.CollectGarbageEveryFrame=10"
```

This switch works in editor builds only. A Shipping exe ignores it, and also `-DPCVars` and `-ForceDPCVars`. For a packaged test exe, pass
`-UserDir=<folder>/` and write this to `<folder>/Saved/Config/Windows/Engine.ini` first:

```
[ConsoleVariables]
gc.CollectGarbageEveryFrame=10

[Core.Log]
LogGarbage=Log
```

It works when the log has `Set CVar [[gc.CollectGarbageEveryFrame:10]]` and many `GC purged` lines.

## Weak pointers left without a second check

The 2026-12-22 audit found no way to make these fail. Each is checked at the start of the work and used again after a call into other code.
Add a check when that code changes.

| Place | Fails only when |
| --- | --- |
| `StochasticDecisionTree.cpp` `PickIdleHazmatsForHedgehogs` | an order to a tank destroys the enemy controller |
| `MedicComponent.cpp` `FacePatient` | turning the medic destroys him |
| `SupplyPointCraneComponent.cpp` `ApplyPose` | turning the crane destroys its parts |
| `TrainUnit.cpp` `ApplyTrainTransforms` | moving a cart destroys the road spline |
| `WeaponData.cpp` `TryDrawBatchedSmallArmsMuzzle` | a weapon outlives its world |
| `WorldEnemyTurnDirector.cpp` alert and convoy events | a Blueprint bound to them destroys the division or progress manager |
| `CoopFilmPresenter.cpp` `Pose` | a prompt or sound callback closes the film (reported to the co-op work) |
