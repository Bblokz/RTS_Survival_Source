# Airburst Frag Grenade

Add an **Airburst Frag** component to a vehicle Blueprint. Set **Preferred Ability Index** to a free card slot or -1 for automatic placement. An occupied slot falls back to the next available slot. The ability uses the standard grenade ground command, subtype 14. It snapshots the turret launch position and cast settings when the order executes. An invalid socket or out-of-range target prevents the cast. Vehicle launches use an AirburstRoof socket on a turret roof mesh. Existing components that still serialize BulletLaunch0 resolve AirburstRoofLaunch.

| Component setting | Default |
|---|---:|
| Grenade Count | 3 (1 to 32) |
| Cast Range | 3000 |
| Damage Per Grenade | 150 |
| Aoe Radius | 500 |
| Armor Pen Mm | 15 |
| Min Dispersion | 400 |
| Max Dispersion | 600 |
| Burst Height | 240 |
| Cooldown Seconds | 30 |
| Turret Socket | AirburstRoofLaunch |

Each burst applies a separate hostile-only area query at its footprint. Areas can overlap. The aiming circle shows the radius of one grenade. Distance settings use Unreal units.

A single grenade goes over the cursor. Three grenades form a randomly rotated triangle centered on the cursor with independently sampled edge lengths. For unusually wide intervals, the shortest sampled edge is limited to just over half the maximum so the triangle always closes. Other counts use a randomly rotated regular polygon. The longest diagonal stays within the maximum when possible. For counts and ranges where this is impossible, the interval applies to adjacent grenades only.

The Tiger II, KV-1E and KV-1 L11 parent Blueprints request slot 11. The Rocketeer keeps its rockets and uses a free slot for airburst. Soviet tanks use a red flight trail based on their tank subtype. The 105 and Harvest variants opt out. The Soviet and Siege derivatives inherit their parent's settings.

## Verification

Run the DebugGame editor on /Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall with `-game -AirburstValidate -RenderOffscreen -benchmark -fps=30 -unattended -nosound -nop4`. Look for `AIRTEST PASS` in the log. Captures are saved under Saved/Airburst. The test needs rendering enabled.

The Unreal Python scripts ue_airburst_sparks.py and ue_setup_airburst.py in Source/Tools/GrenadeBench create the material and install the Blueprint components and action card respectively. Run them in that order if recreating the assets.
