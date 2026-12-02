# Enemy supply point response

`AEnemySupplyPointResponse` (`Source/RTS_Survival/Enemy/SupplyPointResponse/`) is a placed `AEnemyPlacementActor`. It
makes the enemy answer when the player captures one supply point. It is separate from every `UMissionBase`, so any map
can use it.

## What it does

1. It binds `ASupplyPoint::OnSupplyPointOwnerChanged` on its linked point. A takeover fires that delegate several
   times (enemy -> neutral -> player, plus 0 -> 2 at BeginPlay). Only the step where the point becomes player-owned
   (`SupplyPointConstants::PlayerOwner`) counts.
2. With `bOnlyFirstCapture` on (the default), only the first player capture counts.
3. It picks a candidate wave spawner. Candidates come from `PatrolSpawners` plus `PatrolSpawnerIds`. It takes the one
   whose living, not fleeing units have their centre nearest the point. A spawner that an alarm already sent at the
   player (`SendPatrolsToAttack`) is skipped while `bIgnorePatrolsSentToAttack` is on.
4. If no candidate has a unit left, nothing happens: no units move and no line plays.
5. It calls `AEnemyWaveSpawner::ReleaseLivingUnitsForExternalControl()`. The units leave their patrol formation and
   the enemy AI's direct control (its idle pool). The spawner then never orders them again, so a later
   `SendAllPatrolsToAttack` or `ConvergeAllPatrolsOnAlarm` (the Berlin alarm) leaves them on the point.
6. Each unit gets a spot inside the hold radius (`HoldRadiusFraction` x the point's `CaptureRadius`). The spots form a
   golden-angle spiral and are projected onto the navmesh. Each unit attack-moves to its spot, in legs of at most
   25 000 cm (`FEnemyAttackRoute`), and faces away from the point when it arrives.
7. The hold check runs every `HoldCheckIntervalSeconds`. It:
   - drops dead units, and fleeing units (the patrol's vehicle-loss flee watch still applies, so they are let go);
   - takes back any holder the enemy AI picked up again (a formation or direct control) and sends it back at once;
   - re-orders any idle holder that is not in combat and stands outside the hold radius.

   The check stops once every holder is gone.
8. `LineDelaySeconds` after the order, `CheckOutLine` plays on the `Portrait` portrait, through the player's
   `UPlayerPortraitManager`. The delay lets the advisor's "supply point captured" line go first.

The retake itself is the supply point's own capture: 12 s to lower the player's flag, then 12 s to raise the enemy's.
It only happens with `SupplyPointSettings.bEnemyCanCapture` on for that point instance. The editor label warns when it
is off.

## Properties

| Property | Default | Meaning |
|---|---|---|
| `ResponseId` | `SupplyPointResponse` | Name on the editor label |
| `SupplyPoint` | none | The supply point to watch (instance pointer, because a map can hold several) |
| `bOnlyFirstCapture` | true | Off answers every player capture with another patrol |
| `PatrolSpawners` | empty | Candidate `AEnemyWaveSpawner` instances |
| `PatrolSpawnerIds` | empty | Candidate spawner IDs, resolved at the capture with `FindEnemyWaveSpawner` (an unknown ID reports an error) |
| `bIgnorePatrolsSentToAttack` | true | Skip spawners already sent at the player |
| `HoldRadiusFraction` | 0.6 | Hold radius as a fraction of the point's `CaptureRadius` |
| `HoldCheckIntervalSeconds` | 3 | Seconds between leash checks |
| `CheckOutLine` | none | Portrait voice line; when empty, no line plays |
| `Portrait` | `SovietMosin` | Portrait that speaks |
| `LineDelaySeconds` | 4 | Delay after the order |

There is also a blueprint API: `ForceResponse()` (it ignores `bOnlyFirstCapture`), `GetHasResponded()` and
`GetLivingHolderCount()`.

## Wave spawner changes

- `ReleaseLivingUnitsForExternalControl()` moves the units into a separate released list.
- `GetLivingSpawnedUnitCount()` still counts released units while they live. The Berlin "patrols remaining" counter
  keeps showing them until they are killed.
- `GetUnitsAvailableForRelease()` returns the living, not fleeing units that have not been released.
- `GetArePatrolsSentToAttack()` reports whether `SendPatrolsToAttack` already ran.
- The spawner's minimap marker keeps following the released units.

## Berlin usage

- Place one actor on Ger_Berlin.
- Set `SupplyPoint` to the crane supply point. It must not be the Leitturm relay flag, which is the second
  `ASupplyPoint` on the map.
- Set `PatrolSpawnerIds` to `BerlinPatrol_South`, `BerlinPatrol_Central` and `BerlinPatrol_North` (South is nearest the
  crane), or set those instances in `PatrolSpawners`.
- Set `CheckOutLine` to the "150th Rifle Division, move in and check it out" line.
- Turn on `bEnemyCanCapture` on the crane point instance.

## Not tested yet

- None of this has been run in PIE.
- Removing every unit from a random patrol formation was not checked. If the wave controller notices the empty
  formation, the patrol spawner could start its next iteration early.
- Units are ordered one by one, not in a formation. Long walks queue up to 8 attack-move legs.
- `GetIsUnitIdle` is the only arrival test. A unit stuck while still "moving" is not re-ordered.
- Hold spots inside buildings fall back to a point at half the hold radius. A crane footprint covering most of the
  radius could still leave a spot outside it.
