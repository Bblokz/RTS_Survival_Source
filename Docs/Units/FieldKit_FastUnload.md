# Field kit: Fast Unload Gear

Built 2026-12-03. This is the second **field modification kit** (see `FieldKit_TurretMG42Gunner.md` for what a kit
is). Once researched, the HQ's loop crane, the refinery's knuckle-boom crane and the metal depot's bucket elevator
run **1.33×** as fast (owner's pick), so an unload takes about 28 s from docking instead of about 37 s.

## Where to research it

HQ → **Harvester Hub** (`Ger_Bxp_HQHarvesterHub`), component `FastUnloadKitResearch`.

- Available to both German factions.
- Slot 10, the same slot as the MG 42 kit on the Radixite Reactor.
- **Placeholder cost:** 900 radixite and 250 vehicle parts (the MG 42 kit's price) until the owner sets one.
- Research button: `Buttons_DataTableb` → `IdResearchTechnology`, key 26.
- **Placeholder icon:** `T_TechIcon_FasterHarvesterAnim`.

## How it works

- `ETechnology::Tech_FieldKit_FastUnload` is in `Global_GetIsFieldModificationKit`, so it is never saved or put on
  the campaign tech tree.
- `UTE_FastUnloadKit` (`TechTree/Technologies/FieldKits/FastUnloadKit`) applies to `Nomadic_GerHq`,
  `Nomadic_GerRefinery` and `Nomadic_GerMetalVault`. It calls `UResourceDropOff::SetUnloadSpeedMultiplier` on the
  truck's drop-off.
  - The value lives on the drop-off, not on the station. The station is spawned only when the truck deploys, and
    again after every redeploy, while the drop-off exists from the truck's spawn.
  - It is a set value, not a multiplication, so applying the kit twice does not stack.
  - Its Blueprint is `TEBP_Ger_FieldKitFastUnload` (`TechTree/GerTechs/FieldKits`), mapped in
    `RTS_BP_PlayerController` → `GetPlayerTechs`.
- `AResourceUnloadStation::Tick` multiplies its frame time by the drop-off's multiplier before it passes it to the
  trolleys, the subclass rig tick (crane, elevator) and the falling loads. Every motion speeds up evenly, and each load
  is still credited when it lands, so the income arrives sooner too.
- The harvester still reverses into the bay at normal speed; only the station's part of the unload is faster.
- **Progress bar:** the station measures each unload on its own scaled clock (`M_StationClockSeconds`), so the
  measurement stays in normal-speed seconds. `GetExpectedUnloadSeconds` divides by the current multiplier, so the
  first unload after the research already shows the right time.

## Tools and test

- `Source/Tools/FieldKits/setup_field_kit_fast_unload.py`: idempotent. Steps `effect buttons research techmap`.
  Run it in a headless DebugGame editor (command in its docstring).
- `-UnloadStationValidate -UnloadStationTruck=HQ|Refinery|MetalDepot -UnloadStationFastUnloadKit` researches the kit
  through the tech manager before the truck spawns. It checks:
  - the multiplier is 1.33 and does not stack on a second apply;
  - each docked unload takes at most 85 % of a normal 37 s unload;
  - the progress estimate is within 15 % of the measured unload.

  Every run (kit or not) now logs `RTS_UNLOAD_TEST unload_seconds`.
