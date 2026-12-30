# Purple Death abilities: what is built and how to wire it

Code: `Source/RTS_Survival/Units/PurpleDeath/Abilities/<Name>/`, one folder per ability, plus `Core/`.
One file per ability in this folder says what it does, what works now and what to do when the unit is game ready.
Where a file says "needs NEEDS.md" or "once NEEDS.md is applied": those shared changes are in the code now.
Sections marked optional in NEEDS (growth that counts the artery, a real loose growth patch) were **not** built.

## How an ability reaches a unit
- One card ability id, `IdPDAbility`, with the ability as its subtype (`EPDAbility`).
- `UPDAbilitySubsystem` adds the component and the card button at runtime to every matching unit. No Blueprint work
  is needed for the button to appear.
- A new ability: a child of `UPDAbilityComponent` and one `FPDAbilityRegistrar` in its cpp.

| Unit | Ability | File |
|---|---|---|
| Purple Swarm | Replicate | [Replicate.md](Replicate.md) |
| Rust Swarm | Disintegrate | [Disintegrate.md](Disintegrate.md) |
| Spore Fog | Settle | [Settle.md](Settle.md) |
| Crawlers | Ambush | [Ambush.md](Ambush.md) |
| Burster | Cilia Surge | [CiliaSurge.md](CiliaSurge.md) |
| Latcher | Tail Contraction | [TailContraction.md](TailContraction.md) |
| Carrier | Hot Drop | [HotDrop.md](HotDrop.md) |
| Burrower | Undermine | [Undermine.md](Undermine.md) |
| Lasher | Haul | [Haul.md](Haul.md) |
| Root Runner | Lay Artery | [LayArtery.md](LayArtery.md) |
| Ram | Charge | [Charge.md](Charge.md) |
| Husk Tank | Root In | [RootIn.md](RootIn.md) |
| Mortar Bloom | Hatch Pod | [HatchPod.md](HatchPod.md) |
| Quill Walker | Plant Spine | [PlantSpine.md](PlantSpine.md) |
| Reclaimer | Sinkhole | [Sinkhole.md](Sinkhole.md) |
| Husk Squad | Infectious Rounds | [InfectiousRounds.md](InfectiousRounds.md) |

## Missing for all of them (do these once)
1. **Button icons** for `IdPDAbility` and each subtype.
2. **Card room:** Ram, Quill Walker and Husk Tank need two free slots for merge gifts. Check with the gifts on.
3. **Co-op guests** get no ability button, and most ability effects are not sent to them.
4. **Enemy AI** does not use any ability.
5. **Name clash:** merge gift 7 is also called "Ambush".
6. The units are not in the real spawner yet; check the abilities again when they are.
7. **Saving** during an ability is not handled.

## Shared files these abilities changed (30 December 2026)
- Hook: `Player/Abilities.h`, `Player/CPPController.cpp`, `W_ActionUIDescription.h/.cpp`, `ActionUIManager.cpp`
- Units: `PDSwarm`, `PDCloudComponent`, `PDBracedWalker`, `PDLandingMark`, `PDLatcher` (longest landing 1.5 -> 2.2 s),
  `PDBurrowPlan`, `PDBurrower`
- Game: `SquadController`, `TrackedTankMaster`, `TankTargetAcquisition`, `TankMaster`, `InfantryWeaponMaster`, `SquadReinforcementComponent`
