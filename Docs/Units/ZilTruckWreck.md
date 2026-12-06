# Zil cargo truck: hitbox, damaged wreck, wheel toss, rack loot

Applies to `Rus_ArmoredCar_ZilFuel` / `Rus_ArmoredCar_ZilAmmo` and the Ore-mountain trucks that share `SM_Hull_Zil`
(`BP_Ore_FuelTruck`, `BP_Ore_CargoTruck`, `BP_Ore_CaseTruck`), and their wrecks `Env_Dest_Zil_Fuel` / `Env_Dest_Zil_Ammo`.

## Hitbox
`SM_Hull_Zil` traces its complex collision (`CTF_USE_COMPLEX_AS_SIMPLE`). Its complex collision mesh is now
`SM_Collision_Hull_Zil_Full`: two convex solids (cab + front wheels, bed + rear wheels + a cargo envelope up to z 255).
The old `SM_Collision_Hull_Zil` stays for `SM_Hull_ZilTroops` / `SM_Hull_Zil_Hitbox`.

Weapon-channel ray grid over the hull bounds (`-ZilWreckValidate`):

| view | old | new |
|---|---|---|
| front | 60% | 98% |
| rear | 1% | 98% |
| right | 10% | 88% |
| left | 25% | 88% |
| top | 35% | 91% |
| total | 26% | 91% |

## Wreck
Built in Blender: `D:/Blender/BlenderProjects/BlenderTanks/Trucks/ZilWreck/build_zil_wreck.py` (previews:
`preview_zil_wreck.py`). Wreck BP components:
- `Hull` = `SM_Destroyed_Zil_Damaged` (torn and folded bed walls, hanging tailgate, caved cab roof, hub stubs, no wheels). Movable.
- `Rack` (on Hull) = `SM_Destroyed_Zil_RackFuel` / `_RackAmmo`, tag `ScavengeMeshOverride`: the scavenge mesh.
  Complex-as-simple, sockets `Scav_L1/L2` (y -340, outside the spill), `Scav_R1/R2`, `Scav_Rear`.
- `RackSpill` (on the root) = cargo that fell beside the truck; stays on the ground when the hull sags. NoCollision.
- `Wheel_L1..R3` (on Hull) = `SM_Destroyed_Zil_WheelFront/Rear`, tag `WreckWheel`, one convex hull each, NoCollision.
- The old `Cargo_*` components are gone. Old `SM_Destroyed_Zil` is kept, unreferenced.

Interchange FBX import drops `UCX_` hulls: the wheel convex came from `set_convex_decomposition_collisions(m, 1, 24, 100000)`.

## Wheel toss (C++)
`FWreckWheelToss` (`Units/Tanks/WreckTurretToss/WreckWheelToss.*`) runs from `ATankMaster::MakeWreckSpawnedCallback`
on every wreck spawn, after the death variant. A wreck with 3+ `WreckWheel` parts throws 2-4 random ones (never all)
through `UWreckPartFlightComponent` (no landing explosion) and tilts the hull (max 8 deg) toward the missing wheels
around the far wheels. Any wheeled wreck can opt in by tagging its wheel parts.

## Rack is the loot (C++)
- `AScavengeableObject::ScavengeMeshOverrideTag` (`ScavengeMeshOverride`): a tagged mesh replaces the scavenge mesh the
  Blueprint set; the old one keeps scavenge-mesh collision.
- Convoy: `FConvoyCargoSettings::bLootOnTruckWreck` (default true). A destroyed truck's own scavengeable wreck gets the
  cargo rewards, scavenge time, expiry and minimap icon (`AConvoy::TryAdoptTruckWreck`). `CacheClass` only spawns
  when no scavengeable wreck arrives within `WreckWaitSeconds` (6 s) or the wreck is already gone. On expiry the
  wreck stays and scavenging is switched off. Applies to every convoy truck, including the SovietTanker (no rack).
- The convoy learns the wreck through `ATankMaster::AddWreckSpawnedHook`, a slot `SetWreckSpawnedHook` never clears.

## Test
`Saved/AgentScripts/ConvoyTruckWreck/run_game.sh <label> [-ZilWreckHitsOnly]` (DebugGame `-game` on
`UnitTests/RTS_ToCopySmall`, `-ZilWreckAt=16796,-15808`). It checks the hit grid, wheel toss, landed wheels, rack
scavenge collision and sockets, convoy cargo on the truck wreck, and a real squad scavenge; the ammo truck dies by
cook-off. `-ZilWreckConvoy=<DA path>` picks another convoy, `-ZilWreckDestroyCargoWreck` destroys the loot wreck
(the cache class then replaces it with the same cargo). 2026-12-06: DA_Convoy_Fuel 17/17, with wreck destroy 25/26
(the miss was the test's wreck lookup, fixed), DA_Convoy_Ore_1 24/24.
Wheels land about 8-13 m out (`WreckWheelTossConstants`).
