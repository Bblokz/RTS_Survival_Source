# Field kit: Zeiss night optics

Built 2026-12-15. This is a **field modification kit**; `FieldKit_TurretMG42Gunner.md` explains what a kit is. When
the kit is researched, every **FG 42** and **StG 44** of the player shows a new weapon mesh: the same gun with a large
night optic (concept C, the owner's pick) built in. A 13 cm infrared lamp sits on top of the scope. Its lens glows
dull red, and a fake light beam shines from it.

The defaults do not change. Each gun has two complete meshes:

| Gun | Default mesh | Kit mesh |
|---|---|---|
| StG 44 | `STG44/Meshes/SM_Weapon_MP44` | `STG44/Meshes/SM_Weapon_MP44_Zeiss` |
| FG 42 | `FG42/Mesh/SM_Ger_InfWeapon_FG42` | `FG42/Mesh/SM_Ger_InfWeapon_FG42_Zeiss` |

- The FG 42 kit mesh no longer has the small ZFG 42 scope of the default. The night optic replaces it.
- The folder is `/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German`.

## The fake light

There is no dynamic light. The lamp is made of two material slots in the kit mesh:

- `ZeissIRLens` uses `M_ZeissIRLens`. It is an emissive lens with the parameters `LampColor` and `LampIntensity` (default 4).
- `ZeissIRBeam` uses `M_ZeissIRBeam`. These are two open cones, 3.6 m and 2.2 m long.
  - The material is additive, unlit and two-sided.
  - The light fades along the beam (UV V) and toward the edge of the cone (fresnel). A depth fade softens it where it
    meets the ground.
  - Set its strength with `BeamIntensity` (default 0.25).
- A slung kit gun (a secondary weapon on the back) has its beam turned off. `AInfantryWeaponMaster::HideFieldKitLightBeam`
  sets `BeamIntensity` to 0 on that slot.
- The beam makes the mesh bounds about 4 m long. No collision is generated.

Materials and textures are in `InfantryWeapons/German/ZeissOptics`:

- `M_ZeissOptic`, plus the instances `MI_ZeissOptic_FG42` and `MI_ZeissOptic_StG44`.
- Baked 512 px BaseColor and ORM textures for each gun.

Slot 0 (`WeaponAtlas`) keeps the gun's own material. The kit mesh has the default mesh's sockets.

## Where to research it

Research it at the barracks, in the **Sniper Loft** (`Ger_Bxp_BarracksSniperLoft`), component `ZeissOpticsKitResearch`.

- All German factions have it.
- **It needs a tier 2 building**: the research data has `RequiredBuilding = Nomadic_GerCommunicationCenter`. This is
  the same building that `UTrainingMenuManager::CreateTierTwoUnlockRequirement` uses for training.
- `RequiredBuilding` is new on `UResearchTechnologyAbilityTechnologyData`, so any research can use it.
  - `ICommands::ResearchTechnology` refuses a research without its building, with the error
    `ECommandQueueError::MissingBuildingRequirement`. The announcer then says "technology required".
  - The button's tooltip lists "Build a Communication Center" under the missing requirements.
- **The cost is a proposal:** 900 radixite and 250 vehicle parts, the same as the other kits. The owner sets the real
  price.
- The setup script logs the slot it uses (`sniper loft research slot N`). It takes the first free slot from 11 down.
- The icon is `T_TechIcon_FieldKitZeissOptics`. Its source is `Source/Tools/FieldKits/icons/compose_zeiss_optics_icon.py`.

## Gameplay effect

There is none yet. The kit only changes how the guns look. The owner decides if it should also change range, accuracy
or sight.

## How it works

- `ETechnology::Tech_FieldKit_ZeissOptics` is in `Global_GetIsFieldModificationKit`. Because of this, it is never
  saved.
- `AInfantryWeaponMaster` has two new properties, `FieldKitMeshTechnology` and `FieldKitMesh`. They are set on
  `Ger_Weapon_STG44` and `Ger_Weapon_FG42`.
  - `ApplyFieldKitWeaponMesh` runs from `SetupOwner` and `SetOwningPlayer`.
  - When the soldier's player is the tech owner (player 1) and has researched the kit, it loads the mesh
    asynchronously and swaps it in.
  - Because of this, soldiers trained, reinforced or re-armed later carry the optic too.
- `UTE_ZeissOpticsKit` (`TechTree/Technologies/FieldKits/ZeissOptics`) applies to every squad subtype. On each squad
  it calls `ApplyFieldKitWeaponMesh` on the weapons that are already in the field. Weapons without a kit mesh ignore
  the call.
- Its Blueprint is `TEBP_Ger_FieldKitZeissOptics`. It is mapped in `RTS_BP_PlayerController` → `GetPlayerTechs`.
- The FG 42 is carried by the Hazmat Vultures (`Ger_Inf_Hazmat_Vulture`) and given by the FG 42 weapon pickup. The
  StG 44 is carried by Elite Scavengers, Iron Storm, Panzer Grenadiers and the Burrower kit soldier, and given by the
  StG 44 pickup. A picked-up gun is a new weapon actor, so it gets the kit mesh too.

## Tools and test

- `Source/Tools/WeaponOptics/build_zeiss_meshes.py` is a Blender 5 script. It builds the two FBX files from the game
  meshes:
  - the scope from `zeiss_concepts.build_vampir`;
  - the scope textures, baked with procedural edge wear;
  - the beam cones;
  - preview renders and the icon cut-out.
- `Source/Tools/WeaponOptics/setup_zeiss_optics_kit.py` sets the kit up in Unreal. You can run it more than once with
  the same result.
  - Its steps are `textures materials meshes weapons effect icon buttons research techmap owners`.
  - The `meshes` step compares the gun section with the default mesh. A wrong scale, offset or handedness fails the
    run.
  - Run it with `run_setup_zeiss_optics_kit.sh` while you hold the DebugGame and kit asset locks.
- `run_zeiss_optics_test.sh` runs `-FieldKitZeissValidate` on `RTS_ToCopySmall`. Its log tag is `RTS_FIELDKIT_ZEISS`.
  It checks these items:
  - The research is refused without a Communication Center.
  - The research is unlocked once a Communication Center stands.
  - Every player StG 44 shows its `_Zeiss` mesh, with the beam slot and the default sockets.
  - A squad trained after the research shows the mesh too.
  - An FG 42 handed to a player soldier shows its mesh.
  - Enemy and other weapons keep their meshes.

  Result on 2026-12-15: **PASS 81/81**.
See also [Soviet night optics](SovietNightOptics.md) for the green Research Center variant.
