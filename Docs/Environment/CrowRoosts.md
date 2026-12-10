# Crow roosts: crows that scatter from units and can be shot

`ACrowRoost` (`Source/RTS_Survival/Environment/Birds/CrowRoost.h/.cpp`) is one actor that owns up to 16 crows. They
sit on perch points or on the ground, take off when a unit comes near, flee, circle and come back when the units
have left. Each crow has a small hit body, so weapons can kill it. First used on SK_Domruine (2026-12-09).
The ambient flocks that only circle are a different class, see `DesertBirdFlocks.md`.

## How it works

- **Drawing.** Three instanced meshes per roost: sitting crows (static mesh), flying crows (the VAT crow of the
  ambient flock, `M_Bird_VAT`), dead crows. Set them in `Visuals` (`FCrowRoostVisuals`); an empty entry is not drawn.
- **Trigger.** The roost polls for living infantry and vehicles within `TriggerSettings.TriggerRadius` (900 cm) of
  the **actor's location**, not of each crow. Where perches are spread out, raise the radius by the spread
  (`dom_map_build.step_roosts` does this).
- **Perches.** `PerchPoints`, or `SetPerchPointsFromWorldLocations` from a build script. Crows without a perch sit
  on the ground inside `GroundRadius`.
- **Hit bodies.** One `ACrowHitProxy` per crow: a 28 cm sphere on the two weapon trace channels and nothing else.
  The proxy implements `IAimOffsetProvider` with zero offsets, so units aim at the bird and not 1 m above it.
- **Clicks.** Crow bodies block no cursor trace. A clickable sphere in the visibility channel was tried first and
  removed: move orders, building placement, the minimap and the camera trace that channel for the ground, so a
  flying flock caught them. Instead the attack button looks for a crow itself:
  `ACPPController::ActionButtonAttack_PickCrowUnderCursor` calls `ACrowHitProxy::FindCrowOnRay` with the cursor ray.
  It takes the nearest living crow the ray passes within `ClickRadius` (60 cm), not further away than what the
  cursor hit. A click on an enemy unit always stays on that unit.
- **Orders.** `PlayerCommandTypeDecoder::Decode_DestructibleEnv` accepts a crow proxy like a destructible prop: the
  attack order on a crow works, units never pick crows on their own. A plain right-click never targets a crow.
- **Death.** A hit crow drops as the dead mesh and stays. The proxy is hidden at once, which ends the attack order,
  and it returns non-zero damage so no kill is credited.
- **`bKilledByAreaDamage`** (default on). On: explosions kill crows, but the bodies are then "destructible" objects
  that the cover finder and AI sweeps also see. Off: only direct hits kill. SK_Domruine has 222 crows and sets it off
  in `BP_DOM_CrowRoost`.

## Sound

- **When.** A caw plays when crows of a roost newly take off (sitting crows scatter, or returning crows turn back)
  and when a crow is hit. The unit poll calls `ScatterFrom` every 0.25 s while a unit stays near; those calls are
  silent because no crow newly takes off. "Shot at" means hit: a miss changes nothing for the crows.
- **What.** `Sounds.ScatterSounds` (`FCrowRoostSounds`): one picked at random, never the same one twice in a row in a
  world. Played at the actor (scatter) or at the hit crow, with `Sounds.Attenuation`, optional `Sounds.Concurrency`,
  pitch 0.92 to 1.08.
- **Limits, so it is never too much.**
  - `RoostCooldownSeconds` (20 s): a roost that cawed stays silent this long, whatever scares or hits its crows.
  - `WorldMinGapSeconds` (8 s): no crow sound of any roost starts within this time of the last one in the same world.
  - A caw out of hearing range of the listener (attenuation max distance, measured from the ground ear) is skipped
    and takes neither cooldown, so far-off fights do not mute the roosts near the camera.
- **SK_Domruine.** `BP_DOM_CrowRoost` plays `Horror_SmallAmbient_Crow_1` / `_2`
  (`/Game/RTS_Survival/Sounds/Ambience/Horror/Shorts/`, stereo, 3.7 s and 1.6 s) with `Att_BerlinSpot` (full volume
  within 30 m, silent at 70 m). Both waves are on `RTS_SClass_Ambience`, so the Ambience slider and the Shorts mute
  cover them.

## Test

`-CrowRoostTest` on a `-game` run of a DebugGame or Development editor build (`UCrowRoostTestSubsystem`, needs
`RTS_WITH_MAP_TESTS`). `-CrowRoostTestAt=X,Y` picks the roost nearest that spot, or the spot for a spawned roost
when the map has none. Use a roost in open ground: the test puts a Pz IV H next to it.

```powershell
& "D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame-Cmd.exe" "D:\UE5Projects\RTS_Survival\RTS_Survival.uproject" /Game/RTS_Survival/Maps/Skirmish/SK_Domruine -game -unattended -nop4 -nosound -nullrhi -CrowRoostTest "-CrowRoostTestAt=-21000,-6000" "-abslog=D:\UE5Projects\RTS_Survival\Saved\SkirmishMaps\Domruine\crow_test\run.log"
```

It logs `RTS_CROW_ROOST CHECK PASS|FAIL <name>` lines and `RTS_CROW_ROOST RESULT`. Checks: crows sit, scatter
from the vehicle, are picked by the cursor ray and ignored by the ground trace, take the attack order, block both
weapon channels, the hit crow and only it dies,
no kill credit. Sound checks (map roosts only, a spawned roost has no sounds): the roost has sounds and an
attenuation, one caw on scatter, no caw while the vehicle stays or for a hit inside the cooldown, a second roost
scared inside the world gap stays silent, and the real-fire watch caws no more than the cooldown allows. With
`-nosound` there is no audio device, so every caw counts as heard. Then it orders the vehicle onto crows for 30 s and logs how many its real fire killed
(`RTS_CROW_ROOST INFO real_fire kills=`). That line is a measurement, not a check.

Results 2026-12-09: RTS_ToCopySmall 11 of 11, real fire 2 kills of 4 crows in 30 s; SK_Domruine 11 of 11, real fire
2 of 5 (1 of 5 in an earlier run). With the sound checks (2026-12-09 18:35, DebugGame): SK_Domruine 16 of 16, two caws in 30 s of real
fire (cooldown limit 2).

## Not done

- No feather puff effect is set (`Visuals.FeatherPuff`).
- The flying and dead meshes were never looked at in a rendered game: all tests ran headless.
- The cursor pick in the player controller was not run with a real cursor; the test calls `FindCrowOnRay` itself.
- Units do not lead a flying crow. That is on purpose: crows should be hard to hit.
