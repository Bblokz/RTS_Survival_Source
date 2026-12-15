# Breach Charge

Add **Breach Charge** to a squad controller Blueprint with **Add Component**. Under **Charge Settings**, set
**Preferred Ability Index** to a free card slot, or leave it at -1 to use the next available slot. Compile
the Blueprint. The component adds its own entry and can coexist with a regular grenade.

Select the charge on the card and click a ground location. The squad walks to the point. Cancelling during
the approach leaves the ability ready. A living soldier must reach placement range. Once planted, the charge
stays at the selected point even if the player sends the squad elsewhere. A numeral over the charge and the
grenade fuse ring show the time remaining. The ring marks the damage radius.

| Setting | Default | Effect |
|---|---:|---|
| Countdown Seconds | 4 | Time from placement to blast |
| Cooldown Seconds | 200 | Time from placement until the charge is ready again |
| Placement Range | 200 cm | Maximum soldier distance when planting |
| Damage | 350 | Shrapnel damage at the centre |
| Damage Radius | 500 cm | Shrapnel and countdown ring radius |
| Damage Falloff Exponent | 1 | Linear damage falloff at the default value |
| Armor Penetration | 30 | Full damage through this rear armour rating, zero above |
| Shock Radius | 800 cm | Exposed enemy infantry are thrown flat, delaying orders and preventing movement and fire |
| Infantry Throw Scale | 2 | Ragdoll speed multiplier for soldiers killed by the blast |

The blast uses the placing player's hostile target filter. Knockdown uses the game's standard fall, lying and
stand-up sequence and recovery window, with friendly knockdown disabled independently of shell settings.
The charge mesh, detonation effect and sound can be replaced in the same settings.

## Squad loadouts

| Squad Blueprint | Preferred index | Other abilities |
|---|---:|---|
| Squad_Ger_Scavengers | 13 | Replaces barbed wire. Hedgehogs remain available. |
| Rus_Squad_HazmatEngineers | 7 | Keeps hedgehogs and mines. |
| Rus_Squad_HazmatBazooka | 7 | Keeps hedgehogs, mines and Grapple. |

## Verification

Run the DebugGame editor on `/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall` with
`-game -ChargePlacementValidate -ChargeAt=16796,-15808 -benchmark -fps=30 -RenderOffscreen`.
The test loads all three squad Blueprints, checks the card slots and orders Scavengers to plant near
friendly Engineers and enemy infantry. The test raises enemy health so it can observe knockdown after
damage. Look for `CHARGE_PLACEMENT RESULT PASS`. Add `-ChargePictures` to capture the countdown and
aftermath in `Saved/ChargePlacement`. Add `-ChargeEarlyArrival` to report a formation member arriving
before any soldier is close enough. The squad must keep approaching and plant only at the selected point.

### Win64 Shipping

Use the `RTS_SurvivalShippingMapTests` target with the Shipping configuration. Cook the test map, the
three squad Blueprints above, `Squad_Ger_Faust`, `Rus_Squad_Mosin` and `Buttons_DataTableb` together.
Pass a cook output path ending in `Windows` to BuildCookRun so staging finds the package metadata.
Run the staged executable on the same map with the placement switches above, then repeat with
`-ChargeEarlyArrival`. Run the benchmark separately with `-GrenadeBenchmark -GrenadeBenchOnly=BreachCharge`.
Check for exit code 0 and the appropriate `CHARGE_PLACEMENT RESULT PASS` or
`RTS_GRENADE_BENCH RESULT PASS failed_checks=0` log line. The retail target excludes these validators.

### Editor benchmark

Run `Tools/GrenadeBench/run_bench.sh BreachCheck -GrenadeBenchOnly=BreachCharge` on the test map.
The benchmark adds the component to a player Faust squad for this run, sets a preferred slot and issues
the location order. Its log records placement, timer and warning checks, friendly health and suppression,
enemy knockdown, damage and the cooldown. The fuse capture is in `Saved/GrenadeBench/BreachCheck`.

The card uses key 12 under `IdThrowGrenade` and `IdCancelThrowGrenade` in `Buttons_DataTableb`.
`Tools/GrenadeBench/ue_setup_breach_charge.py` installs the entries through Unreal Python and checks
the other table entries before saving.
