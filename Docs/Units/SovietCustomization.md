# Soviet customization: Troika Council and chassis conversion

Design draft, 2026-12-22. Nothing here is built. All numbers (rewards, price increases, fees) are placeholders.

The Germans pick a variant per unit type before a mission (`UnitVariants.md`) and buy field kits during it. The Soviets
get two different choices:

1. **Troika Council** (in the player profile): how much say each of the three directors has over the whole army.
2. **Chassis conversion** (during the mission): what an existing tank becomes. One choice per vehicle.

Proposal: the Council takes the place of the German variant screen and conversion the place of field kits. Unit cards
and the tech tree stay.

## Decided (owner, 2026-12-22)

- **6 seats**, filled in the player profile. More seats for a director give more of its bonuses, **6 per director**.
- **2 / 2 / 2 must be a viable strategy.**
- **Shield:** fortress and artillery.
- **Forge:** laser and arc tanks, Radixite flamethrowers, vehicle versions with APCR / HEAT rounds and the added side
  armour. Higher quality than Shield, below Harvest.
- **Seats lock units:** some special units cannot be fielded without the seats.
- **Versions:** the player picks per unit in the profile (standard, Forge or Harvest, as far as the seats allow).
  A unit can have **several Harvest versions**, and they are all trainable in the same mission: the T-34/85 has three
  (Karusel, Yozh, Rubin); the T-34/100 and SU-100 have two each. Picks:
  `Saved/Concepts/SovietDirectorVariants/PICKS.md`.
- **2 / 2 / 2** gets its own Troika bonus.
- **Harvest:** harvesters carry more and get their own look; Harvest vehicle versions (more to be designed); the **most
  expensive and most powerful** Soviet units.
- **Conversion** happens at the Soviet Repair Post, upgrades only (T-34, KV-1, SU), for the price difference with a
  minimum of 75 Radixite and 25 vehicle parts.

Reading to correct if wrong: "special harvester vehicle variants" = the Harvest director's versions of combat vehicles,
not of the harvester truck.

## 1. Troika Council

### Seats

Bonuses are cumulative: a director with 3 seats gives bonuses 1, 2 and 3. Every council holds **exactly six bonuses**,
so the choice is between depth and breadth. To keep 2 / 2 / 2 viable, each director's first two bonuses help any army
and later ones are **narrower** (they reward building around them), not simply bigger.

### Quality and price

| Director | Vehicles | Price and strength of its versions |
|---|---|---|
| Shield | Standard vehicles | Standard. Its strength is positions and guns. |
| Forge | Forge versions: side armour, APCR / HEAT, lasers, arc | Proposal: about +15% price, +10% health |
| Harvest | Harvest versions | About +30% price, +20% health |

Seats unlock versions; they do not force them. In the profile the player picks standard, Forge or Harvest for each tank
and pays that version's price. This can reuse the look of the German variant screen; what sets the Soviets apart is that
the seats decide which versions are on offer.

### Troika bonus (2 / 2 / 2 only)

A 2 / 2 / 2 council holds no lock. Instead it can call a **Troika convoy** once per mission, free: one unit from each
director. Proposed contents: a BS-3 100 mm gun crew (Shield), a T-34/76L laser tank (Forge) and a Harvest SU-85. Two of
these are units a 2 / 2 / 2 council cannot train.

### Shield (the Weapon): fortress and artillery

| Seat | Bonus | Exists today |
|---|---|---|
| 1 | Field engineering: pits and walls build 25% faster | Soviet pits and walls |
| 2 | Hardened positions: pits and bunkers +20% health | Soviet pits and bunkers |
| 3 | Gun line: towed guns and howitzers +15% range | Soviet gun crews and pits |
| 4 | Wall gun platforms can be built | `BTX_RusWallPlatform`, five designs |
| 5 | Siege batteries: B-4 203 mm and ML-20 152 mm pits can be built | `BTX_RusB4HowitzerPit`, `BTX_RusML20Pit` |
| 6 | Grand barrage: an off-map artillery commander ability | To be designed |

Seats 4 and 5 are locks: without them those buildings cannot be built.

### Forge (the Engine): armour, APCR / HEAT, energy weapons

| Seat | Bonus | Exists today |
|---|---|---|
| 1 | Side armour: Forge versions of light tanks and armoured cars | Blueprints for BT-7, T-26, T-50, T-70, MS-1, BA-11, BA-14 |
| 2 | Side armour and APCR / HEAT: Forge versions of the T-34 and SU families | Armour Blueprints exist; rounds not checked |
| 3 | Radixite flamethrowers: flame tanks and flame squads burn hotter | T-70 Flame, T-28 Flame, ROKS squad |
| 4 | Laser tanks: T-34/76L and SU-85-L | Both subtypes exist |
| 5 | Forge heavies with side armour and APCR / HEAT | Blueprints for KV-1, KV-1E, IS-1, IS-2, IS-3 |
| 6 | Arc and cyborg: KV-1 Arc and Kvarc77 laser cyborgs | Both exist |

Seats 4 and 6 are locks: without them those units cannot be fielded, although the AI fields them today. APCR and HEAT
shell types exist (`EWeaponShellType`); which Forge turrets already fire them was not checked (editor closed).

### Harvest (the Sustenance): fewer, pricier, strongest

| Seat | Bonus | Exists today |
|---|---|---|
| 1 | Harvesters carry 25% more and get the Harvest look | No Harvest version of the T-34 Breaker harvester |
| 2 | Refineries unload harvesters 25% faster | The Fast Unload kit does this for the Germans |
| 3 | SU-85 and T-34/85 Harvest versions | SU-85 on disk; T-34/85 to be designed |
| 4 | KV-1E Harvest version | Blueprint on disk |
| 5 | IS-1 and IS-2 Harvest versions | Blueprints on disk |
| 6 | IS-3 Harvest version | Blueprint on disk |

"Exists today" means a Blueprint or building was found. Its stats and weapons were not checked.

### What typical councils get

| Council | Gets |
|---|---|
| Shield 6 | Everything defensive, plus the barrage. Standard-price vehicles, so the most of them. |
| Forge 6 | Every Forge version, lasers, arc and cyborgs. |
| Harvest 6 | Richer harvesters and every Harvest version. The smallest, strongest army. |
| 4 Forge / 2 Shield | Armoured light and medium vehicles, flame and lasers, on quicker, tougher positions. |
| 3 Shield / 3 Harvest | A long-range gun line, paid for by richer harvesters, with the Harvest SU-85 and T-34/85. |
| 2 / 2 / 2 | Quicker, tougher positions; armoured light and medium vehicles with APCR / HEAT; richer harvesters; plus the Troika convoy. |

### Director vehicle versions on disk

| Director | Blueprint suffix | Content found |
|---|---|---|
| Forge | `_Forge` and `_Soviet` | 21 vehicles (`Vehicles/AddOnArmorPanels.md`, 2026-11-16) |
| Harvest | `_Harvest` | IS-1, IS-2, IS-3, KV-1E, SU-85 |

- `_Soviet` in a file name means Director of Forge, not "plain Soviet" (`Showcase/Showcase.md`).
- All five Harvest vehicles also have a Forge version; the player's per-unit pick settles which one spawns.
- A unit with no picked version spawns as its base class.
- The contents of `DA_Directoriate_UnitOverrides` were not read (editor bridge down). Counts come from docs and files.

### How the price would work

The trainer charges each player's own `FTankData::Cost` (`Game/Net/Players/RTSTrainingPrices.inl`), and the training
description reads the same function. The Council raises that entry, and health with it, for this player only at mission
start (`ACPPGameState::UpgradeTankDataForPlayer`). Base prices are not edited. Not checked: the same route for squads.

### Saving and spawning

- **Saving:** next to the variant picks: the lobby profile (`LobbyProfile.sav`) for lobby and skirmish, the campaign
  profile for the campaign. Co-op has to send the seats along with `FRTSCoopChoices`, which changes the lobby schema.
- **Co-op spawning:** `FRTSOwnerLoadout::Classes` already holds each human player's chosen classes, and the training
  queue reads it through `GetTrainingOptionClassForPlayer`.
- **Single player:** the training queue reads the shared `M_TrainingOptionMap`. It needs the same per-player lookup.
- Do not use the mission director path (`ApplyEnemyDirectorUnitOverrides`): it swaps the shared map, so a Soviet player
  and a Soviet enemy would get the same classes.
- The German variant asset refuses Soviet units (`UUnitVariantDataAsset::GetIsRussianKey`). The Council stays outside
  it.

## 2. Chassis conversion

### Flow

1. Select a tank near a Soviet Repair Post. A "Convert" ability lists its allowed targets with their prices.
2. The player pays. The tank stands still and can be hit while the work runs (proposal: 20 s).
3. The old tank is removed and the target spawns in its place, as the version picked in the profile.

This is a **new mechanic**. The Repair Post (`BTX_RusRepairPost`, `URepairPostComponent`) is three repair workers with
no queue and no conversion UI. `IdConvertToVehicle` is unrelated (it packs a truck back up).

### Rules

- The target must already be trainable. Otherwise conversion skips the tech and seat requirements.
- Only the pairs in the table below. No refunds, no conversion back.
- KV-1 can go two steps (KV-1E, then KV-1 Arc). Converted T-34s and SUs go no further: hopping between them gives odd
  prices (T-34E to T-34/85 is -25 Radixite).
- Prices are the player's own, so a Forge or Harvest target costs its raised price.
- Damage carries over as a health fraction, so conversion is not a free repair.
- Veterancy carries over as a **level**, not raw experience: experience tables differ per subtype.
- To handle on the new tank: control group, selection, per-subtype unit counts, researched technologies.

### Families and prices

Differences come from today's unit costs (`CPPGameState.cpp`, `DeveloperSettings.h`), as Radixite / vehicle parts,
before any director increase. The fee is the difference, but at least 75 / 25.

| From | To | Needs | Difference | Fee |
|---|---|---|---|---|
| T-34/76 | T-34/76L (laser) | Forge 4 | 75 / 130 | 75 / 130 |
| T-34/76 | T-34E | | 150 / 60 | 150 / 60 |
| T-34/76 | T-34/85 | | 125 / 85 | 125 / 85 |
| T-34/76 | T-34/100 | | 225 / 85 | 225 / 85 |
| KV-1 | KV-1E | | 200 / 125 | 200 / 125 |
| KV-1E | KV-1 Arc | Forge 6 | 0 / 0 | 75 / 25 |
| SU-85 | SU-100 | | 0 / 25 | 75 / 25 |
| SU-85 | SU-122 | | 50 / 70 | 75 / 70 |
| SU-85 | SU-85-L (laser) | Forge 4 | 150 / 100 | 150 / 100 |

The minimum exists for KV-1E to KV-1 Arc and SU-85 to SU-100, which would otherwise be free or nearly free.

### Look of a converted tank

Proposal: a converted tank wears the red-oxide Soviet field kit (`MI_SovietFieldKit_B`), so the player can see which
tanks were reworked. That is the Soviet add-on look already picked. Only the T-34/76 has kit meshes today, and every
conversion target would need its own.

### Specialist refits: not part of conversion

`Rus_Vehicle_T3476_Soviet_UrbanAssault`, `Rus_Vehicle_KV1_L11_Soviet_Siege`, `Rus_Vehicle_T26_Soviet_SpacedArmor` and
`Rus_Vehicle_T3476_Soviet_FieldKit` are special versions of existing tanks, by their names Forge versions. Conversion is
upgrades only, so they are not refits. They could be extra Forge versions in the per-unit pick; not decided.

## 3. Needed first (not designed here)

- A Soviet entry in `ERTSFaction`. Today it holds German factions only.
- Player-side Soviet buildings, training menu, training options and spawner rows.
- A check of code that assumes Soviets are never the local player (faction flags, pits using German Blueprints).
- Soviet player voice lines and HUD.

## 4. Build order

1. The Soviet player faction.
2. Conversion with the T-34 family.
3. Council: seats in the profile and director vehicle versions.
4. The remaining seat bonuses.
5. The KV-1 and SU conversion families.

## Not in this draft

- Whether Soviet skirmish AI uses a council or conversion.
- World-map card changes. Soviets would get unit cards but no variant cards.
- Balance passes. Base economy and unit prices stay as they are until the owner approves changes.
