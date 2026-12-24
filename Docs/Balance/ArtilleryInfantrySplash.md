# Artillery and KwK 37 splash vs infantry (2026-12-02)

Goal: artillery and the Pz IV F1 should clear infantry. Before this pass the light guns could not kill a basic
soldier (160 HP) even with a shell landing on him, and the heavy guns' radius was small.

## Mechanics

- Splash radius = calibre x `ShrapnelRangePerMM` (2 cm), HE fires it x1.5.
- New per-weapon field `FWeaponData::ShrapnelVsInfantryMlt` (default 1). The projectile reads it at launch and passes
  it to `FRTS_AOE::DealDamageVsRearArmorInRadiusAsync`, which multiplies the splash only on `ASquadUnit` victims.
  Vehicles, buildings, grenades and mortars are unchanged.

## Changes

| What | Constant | Value |
|---|---|---|
| Artillery splash radius | `ArtilleryShrapnelRangeMlt` | x1.5 |
| Artillery splash on infantry | `ArtilleryShrapnelVsInfantryMlt` | x1.5 |
| KwK 37 splash radius | `KwK37ShrapnelRangeMlt` | x2 |
| KwK 37 splash damage | `KwK37ShrapnelDamageMlt` | x2.5 |
| KwK 37 splash on infantry | `KwK37ShrapnelVsInfantryMlt` | x1.5 |

Artillery list (`ACPPGameState::ApplyArtilleryAoeBonus`, runs once after all initializers and variant clones):
leFH 18 (+TW), Wespe radixite leFH, sIG 33, sFH 18 (TW, Bollwerk), StuH 43, Mörser 18, M-1938, KV-1 L-14 arc,
T-44/155, ML-20 (TW, pit), B-4 (TW, pit). Mortars and Katyusha keep `MortarAOEMlt` and are not in the list.

KwK 37 weapons: `KwK37_75MM` (Pz IV F1), `KwK37_75MM_HE_Sdkfz250` and the clone `KwK37_75MM_Napalm` (Sd.Kfz. 234/3).

## Fired values (HE)

| Gun | Radius before -> after | Centre dmg on infantry before -> after |
|---|---|---|
| KwK 37 APHE | 1.5 m -> 3.0 m | 37 -> 137 |
| KwK 37 HE | 2.25 m -> 4.5 m | 55 -> 205 |
| leFH 18 | 3.15 m -> 4.7 m | 148 -> 222 |
| M-1938 | 3.7 m -> 5.5 m | 190 -> 285 |
| sIG 33 / sFH 18 / StuH 43 | 4.5 m -> 6.75 m | 202 -> 303 |
| T-44/155 | 4.65 m -> 7.0 m | 283 -> 425 |
| ML-20 | 4.6 m -> 6.8 m | 1182 -> 1773 |
| B-4 / Mörser | 6.1-6.3 m -> 9.1-9.5 m | 1200 -> 1800 |

Soldiers behind a trench wall take x0.25 (ducked) or x0.5 (standing) of these since 2026-12-24, see
[FieldTrenchShellProtection.md](../Environment/FieldTrenchShellProtection.md).

Rollback: set the five constants in `DeveloperSettings.h` (GameBalance::Weapons) to 1.
