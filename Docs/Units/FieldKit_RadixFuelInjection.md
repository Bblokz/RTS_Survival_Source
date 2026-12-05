# Field kit: Radix Fuel Injection

Built 2026-12-03. A **field modification kit** (see `FieldKit_TurretMG42Gunner.md` for what a kit is). Once it is
researched, every Pz II F, Puma and Pz III J, in every variant, gets a command-card ability. The ability feeds
radixite into the engine, which gives a short speed burst with a green exhaust. Then the engine overheats for a
moment: the vehicle runs slow and its exhaust turns dark. Vehicles already on the field get the ability, and so does
every vehicle built afterwards.

## Where to research it

Light Steel Forge → **Fuel Expansion** (`Ger_Bxp_LFactoryFuelExpansion`), component `RadixFuelInjectionKitResearch`.

- Available to both German factions.
- Slot 10, the same slot as the other kits on their expansions. The Roof Grenade Launcher kit uses slot 11 on the same
  expansion.
- **Proposed cost:** 900 radixite and 250 vehicle parts, the same as the MG 42 kit. This is a proposal: the owner must
  agree to the price before it counts as balanced (economy rule).
- Research button: `Buttons_DataTableb` → `IdResearchTechnology`, key = `(int)Tech_FieldKit_RadixFuelInjection`.
- Research icon: `T_TechIcon_FieldKitRadixFuelInjection` (owner's pick, option C of three: a heat-tinted exhaust
  muffler with a green flame and the game's jerrycan on a yellow speed hex, green ">>" badge). Rendered in Blender by
  `Source/Tools/FieldKits/icons/radix_fuel_tech_icon.py` (variant C) and composed by `compose_radix_fuel_icon.py`; the
  180 px PNG is `icons/T_TechIcon_FieldKitRadixFuelInjection.png`. The ability keeps the existing
  `T_Beh_EngineOverclocking` icon.

## The ability

| Setting | Value | Where it lives |
|---|---|---|
| Burst | 15 s, ×1.4 desired forward speed | `BP_Beh_RadixFuelInjection` (`BurstSeconds`, `BurstSpeedMultiplier`) |
| Overheat | 3 s, travel speed ×0.5, drive acceleration ×0.5, turning unchanged | `OverheatSeconds`, `OverheatSpeedMultiplier`, `OverheatAccelerationMultiplier` |
| Cooldown | 45 s, counted from the activation | `TEBP_Ger_FieldKitRadixFuelInjection` → `BehaviourAbilitySettings.Cooldown` |
| Command-card slot | 8 on every class | `BehaviourAbilitySettings.PreferredAbilityIndex` |
| Ability type | `EBehaviourAbilityType::EngineOverclocking` (17) | button row `IdApplyBehaviour` key 17 |

`EngineOverclocking` already existed as an enum value, with an empty button row (key 17) and the icon
`T_Beh_EngineOverclocking`, but no behaviour used it. This kit gives it its behaviour and its text.

**The burst raises top speed only.** It multiplies `UTrackPathFollowingComponent::DesiredSpeed`, and the throttle
controller pulls harder to reach it. It does not raise drive acceleration or reverse speed: the only acceleration
lever is `ATankMaster::SetMobilityRestriction`, which is clamped to 0..1 and can only slow a vehicle. Raising it would
mean editing the track physics and path-following files, which another session had open.

### Command-card slots per class (checked by the test)

| Class | Other abilities around slot 8 | Kit slot |
|---|---|---|
| Pz II F, RadixiteAutocannon, SpacedArmor, Strike | RapidFireAutoCannon 10 | 8 |
| Pz II HFire (subtype `Tank_PzII_F`, see below) | not checked | 8 |
| Puma, DualBarrel, OverchargedBeam, RadixiteSniper, FlamePuma | none | 8 |
| Pz III J | AdrenalineShot 10, OverpressureRounds 11 | 8 |
| Pz III J RadixiteCannon | RadixiteOvercharge 10 (its second behaviour falls back to 4) | 8 |
| Pz III J Commander | FireRockets 10, PulseRepair 11 | 8 |
| Pz III J RocketLauncher | RocketBarrage (aim ability) | 8 |

The Pz II **HFire** is not an F, but its Blueprint carries `TankSubtype = Tank_PzII_F` (copied from the F). Kits are
applied by subtype, so the HFire gets this kit and every other Pz II F tech. Giving it its own subtype would change
all of those, so it is left as it is; the test counts it as a kit vehicle.

## How it works

- **`UBehRadixFuelInjection`** (`TechTree/Technologies/FieldKits/RadixFuelInjectionKit`) is one timed, ticking,
  `Exclusive` behaviour that lasts burst + overheat (18 s) and runs both phases.
  - Because one behaviour covers both phases, its removal always puts everything back, whatever phase it is in and
    however it ends: expiry, death, `EndPlay` or `ClearAllBehaviours`.
  - **Burst:** it multiplies the desired speed and stores the factor. On removal it divides by that factor. Every
    other speed modifier also multiplies, so the order in which modifiers come and go does not matter and nothing
    drifts.
    - `UTankExperienceBehaviour` used to cache a base speed and write it back. It now multiplies and divides too.
  - **Overheat:** `SetMobilityRestriction(this, 0.5, 1, 0.5)` on the tank, and `ClearMobilityRestriction(this)` on
    removal. That removes only this behaviour's entry, so a damaged engine or running gear keeps its own limit.
  - **Exhaust:** it finds the exhaust through the chassis anim instance
    (`UChassisAnimInstance::GetExhaustParticleComponent`, the same for tracked and wheeled anims). If there is none, it
    takes the first Niagara component that runs a known exhaust.
    - It swaps the component's system with `SetAsset` and swaps it back on removal. It only swaps back if the current
      system is one of its own looks.
    - The chassis anim keeps writing the `PlayRate` user parameter, so the new looks react to speed like the old one.
- **`TEBP_Ger_FieldKitRadixFuelInjection`** is a child of `UTechBehaviourAbility`.
  - It applies to `Tank_PzII_F`, `Tank_Puma`, `Tank_FlamePuma`, `Tank_PzIII_J` and `Tank_PzIII_J_Commander`. The
    variants share their base subtype.
  - It adds a `UTechBehaviourAbilityComponent` to every matching vehicle that exists now or is built later.
  - It is mapped in `RTS_BP_PlayerController` → `GetPlayerTechs`.
- **Enemy AI:** the research is player-only. The enemy ability usage profile already maps `EngineOverclocking` to
  Mobility, so an enemy unit that ever gets the ability would use it as a mobility skill.

### Exhaust looks (`/Game/RTS_Survival/Blueprints/TechTree/GerTechs/FieldKits/RadixFuel`)

The looks are built as copies; the shared `NS_ExhaustTank` and `NS_ExhaustTank_Single` are never edited.

| Source exhaust | Used by | Burst | Overheat |
|---|---|---|---|
| `NS_ExhaustTank` | Puma family, Pz III J family | `NS_ExhaustTank_RadixBurst` | `NS_ExhaustTank_Overheat` |
| `NS_ExhaustTank_Single` | Pz II F family (and HFire) | `NS_ExhaustTank_Single_RadixBurst` | `NS_ExhaustTank_Single_Overheat` |

They are built by the editor command `RTS.FieldKit.RadixFuelExhaust.Build <spec.json>` (`RadixFuelExhaustAuthoring.cpp`)
from `Source/Tools/FieldKits/radix_fuel_exhaust_spec.json`. The command copies a system, then sets or scales its
constants, tints its colour curves, can swap its sprite material and can copy in emitters from other systems.
`RTS.FieldKit.RadixFuelExhaust.Dump <system>` lists what can be changed.

Values used (the puff material `M_SmokePuff1a` is unlit translucent, so an HDR particle colour glows; the source puff
colour is (0.275, 0.204, 0.161)):

| Look | `InitializeParticle.Color` | Sprite Size | Lifetime |
|---|---|---|---|
| Burst | (0.3, 3.0, 0.55, 1): radixite green, glowing | x1.15 | unchanged |
| Overheat | (0.035, 0.03, 0.028, 1): near-black | x1.4 | x1.6 |

No sparks yet. The command adds emitters after it tints colour curves, so copied welding sparks
(`NS_Sparks_Welding` `PEN_SparksSmall`) would stay orange. To add green sparks, tint them in their own pass first.

## Tools (`Source/Tools/FieldKits`)

- `setup_field_kit_radix_fuel_injection.py`: idempotent. Steps `vfx behaviour effect icon buttons research techmap`.
  - `buttons`, `research` and `techmap` take `Saved/AgentLocks/fieldkit_shared_assets.lockdir` around their save.
  - Run it in a headless DebugGame editor while holding the DebugGame lock. The command is in its docstring.
- `run_field_kit_radix_fuel_test.sh`: takes the DebugGame lock and runs `UFieldKitRadixFuelTestSubsystem`
  (`-FieldKitRadixFuelValidate`) on RTS_ToCopySmall.
- `dump_radix_fuel_hosts.py`: a read-only dump of the hosts' exhausts, components and button keys.
- `export_radix_fuel_icon_props.py`: exports the jerrycan and muffler meshes for the icon render.

## Test

`Source/Tools/FieldKits/run_field_kit_radix_fuel_test.sh` (`UFieldKitRadixFuelTestSubsystem`, `-FieldKitRadixFuelValidate`)
on RTS_ToCopySmall. Last run 2026-12-03 12:43: **RESULT PASS, 343 checks, 0 failed.**

What it covers:
- Every kit Blueprint (13, including the HFire) has no ability before the research and the ability in slot 8 after
  it; the controls (Luchs, Pz III AA) get nothing. A Puma built after the research gets it too.
- Stationary run on every kit vehicle: burst at 1 s (desired speed = base x1.4, burst exhaust, second use refused),
  overheat at burst + 1 s (desired speed back to base, overheat exhaust), after 19 s the behaviour is gone and the
  speed and exhaust are back. One vehicle is killed in the burst and one in the overheat: no behaviour is left.
- Cooldown: about 25 s left at 20 s after activation; a use on cooldown is refused and adds nothing.
- Drift: 5 add/remove rounds with an outside x1.15 speed change in between, in both orders, end at the exact speed.
- Driving: a Pz II F, a Puma and a Pz III J drive a 468 m diagonal lane; speed is measured as distance over time.

| Driver | Before (cm/s) | Burst | Overheat | After |
|---|---|---|---|---|
| Pz II F | 515 | 698 (x1.36) | 175 (x0.34) | 547 (x1.06) |
| Puma | 1521 | 2096 (x1.38) | 660 (x0.43) | 1552 (x1.02) |
| Pz III J | 627 | 862 (x1.37) | 255 (x0.41) | 648 (x1.03) |

The measured overheat (x0.34 to x0.43) is deeper than the configured x0.5 travel speed; the cause is not established
(the x0.5 drive acceleration restriction or the throttle undershooting are candidates). The Puma
reaches the lane end during the after window; the test checks that each window got enough driving time (Puma: 1.1 s
of the 3 s after window).

Notes from building the test:
- `UBehaviourComp` ticks every 2 s unless a behaviour asks for less. This behaviour asks for 0.1 s
  (`M_ComponentTickIntervalSeconds`), or the burst could run up to 2 s long.
- The research only works when `RTS_BP_PlayerController`'s `GetPlayerTechs` returns its map (a missing return wire was
  fixed on 2026-12-03). Check `map_returned=1` in the `RTS_TECH_SETUP RESULT` line after the techmap step.
