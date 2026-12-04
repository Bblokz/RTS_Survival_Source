# Harvester cargo dump, field amounts and "Not Enough" amounts

Changes made 2026-12-04 at the owner's request.

## Cargo dump on a resource switch

The case: a harvester has cargo of one resource (for example metal) that no drop-off can take, because storage is full or no
building stores it. The player then orders the harvester onto another resource (radixite). The harvester leaves its cargo
on the ground as a small harvestable pack and drives to the new field at once. Nothing is lost: any harvester can mine the
pack later, like a map field.

- Trigger: `UHarvester::CheckHasOtherCargo` sends the harvester to a drop-off for the old cargo first. When no drop-off of
  its player has room (`AsyncOnReceivedDropOffs`), `TryDumpCargoForPendingResourceSwitch` spawns the pack. This also
  covers a partial drop-off that leaves cargo on board. Until 2026-12-04 this step deleted the cargo.
- Pack: `UHarvester::CargoPackSettings`, per cargo type. Defaults are set in the constructor:
  - Radixite: `Resource_Radixite_Crystal_NoDecal` at 0.45x.
  - Metal: `Resource_Metal_Barrels` at 0.5x.

  The scale applies after spawning, because the resource Blueprints set their own scale. Do not use a `*WithGrowth*`
  crystal, which would grow more radixite.
- Amount: `UResourceComponent::SetExactAmount` sets the pack to exactly the dumped cargo after BeginPlay, so the field
  bonus below does not apply to it.
- Place: 9 m beside the harvester, first on the side away from the drop-off it last went to. The point is moved onto the
  navmesh and down to the ground.
- The human player sees the pop-up "Cargo dumped: N Metal". The log line is `RTS_HARVESTER <unit> dumped N <type>`.
- Without a pack class for the type, the cargo is deleted as before, with an error report.

## Field amounts

`ResourceFieldAmount` (`Resources/ResourceComponent/ResourceComponent.h`) multiplies the Blueprint amount of every
radixite field by 3 and every metal field by 2. This happens once, at the end of `ACPPResourceMaster::BeginPlay`
(`UResourceComponent::ApplyFieldAmountBonus`), so every map and every crystal type gets it without data edits. It runs
after the Blueprint's BeginPlay because `Resource_MetalTower` sets its amount from a data table there; a bonus in the
component's BeginPlay was overwritten (150 became 1600 instead of 3200). Amounts set from code after BeginPlay stay exact: air-dropped deposits
(`DepositAmount`) and cargo packs.

## Missing amount in "Not Enough" messages

- HUD message: `UPlayerResourceManager::GetCanPayForCost` records the short resource and the missing amount.
  `ACPPController::DisplayErrorMessage` then shows "Not Enough Radixite (120 missing)". This applies to radixite, metal,
  vehicle parts, fuel, ammo and intel.
  The record is used only in the same frame. A message without a preceding failed check shows no amount.
- Stalled construction pop-up (`FInsufficientResourceText`): the amount is what the whole remaining construction still
  needs, not the per-second payment.
  - Field defences: the training item's cost not yet paid.
  - Barbed wire and trenches: the cost of every piece not yet paid for (`Planned` pieces).

## Test

`Resources/Harvester/Tests/run_cargo_dump_test.ps1` runs `-HarvesterCargoDumpValidate` on RTS_ToCopySmall, headless,
in about 1 minute. It checks:
- the metal pack: type, exact amount, scale 0.5, ground, distance 900 and registration;
- that the harvester drives on to the radixite field and cuts radixite;
- that ordering it back onto the metal pack (radixite storage full) dumps its radixite as a second pack (scale 0.45,
  exact amount), and that the metal pack is harvested back with no metal lost;
- the x3 on the map's radixite fields;
- the x2 on a spawned `Resource_Metal_Ore_Blutbarren` (RTS_ToCopySmall has no metal fields): 3000–3450;
- every resource Blueprint under `ChildBps/Radixite` and `ChildBps/Metal` (18 classes), spawned once: the amount is a
  multiple of its bonus and nothing changed it after the bonus;
- the missing-amount record and text.

The pack mesh is finished compiling before the rescale (editor builds only). Without that, `SetActorScale3D` on a
fresh pack crashed the editor in the nav octree (MTAccessDetector assert).
