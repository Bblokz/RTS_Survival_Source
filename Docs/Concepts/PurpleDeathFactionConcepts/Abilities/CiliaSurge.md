# Cilia Surge (Burster): wiring

## 1. What it does
A short sprint in which the Burster can hardly turn. Instant, no target.

| Number | Value |
|---|---|
| Duration | 3 s |
| Speed | x1.8 (34 to 61 km/h, about 50 m in one sprint) |
| Turning | 20 % (80 to 16 degrees a second, about 60 m turning radius) |
| Cooldown | 25 s |

- It keeps running through new move and attack orders, so it can be steered and used in a charge.
- It ends early when the Burster starts to swell, dies, is swallowed or leaves the ground.
- It is refused, without cooldown, in the first 2 s of the unit's life and while swelling.
- Reverse speed is not raised.

Numbers are at the top of `PDAbility_CiliaSurge.cpp`.

## 2. Works now
- The component and its button are added at runtime by `UPDAbilitySubsystem` to every `APDBurster`.
- Speed: `UTrackPathFollowingComponent::SetDesiredSpeed`, taken off again as Radix Fuel Injection does it.
- Turning: `ATankMaster::SetMobilityRestriction` under the component's own name. Growth, roots and the swelling
  keep their own entries.
- The hairs are animated from the creature's movement (`PDLegsFringe.cpp`), but their beat is capped at 3.6 strokes a
  second, probably already reached at normal speed.
- Gift book: no gift cast is a sprint or has this name, and a Burster only gives, so it never casts one.
- No Blueprint property, socket or asset is needed for the gameplay.

## 3. Still to do in Unreal
- **Socket** `PD_CiliaSurge` on `/Game/RTS_Survival/Units/PurpleDeath/Burster/SK_PD_Burster` (skeleton
  `SKEL_PD_Burster`, which has no sockets yet): parent bone `tail_01` (at X -122, Z 62 in the mesh). Place it at the
  rear end of the body at hair height, about X -180, Y 0, Z 40 in the mesh, +X pointing forward. Without it the trail
  sits 150 cm behind and 40 cm above the actor's middle.
- **Blueprint property** `TrackForceMultiplier` on `BP_PD_Burster`: it is the speed at full throttle in cm/s
  (class default 3200) and must stay above the sprint speed of 1700.
- **Trail effect** (Niagara, none exists yet): wet dirt and plum-black droplets kicked back by the hairs, no glow. It
  must stop emitting on Deactivate. Put its path in `TrailEffectPath`.
- **Sound**: a short wet rushing flutter, about 3 s, with its own attenuation set on the asset. Put its path in
  `SurgeSoundPath`.
- After setting either path, check that the asset is in the cook (the path is set in C++):
  run `find_uncooked_references.py` after the next cook.
- **Card button**: a `Buttons` data table row and icon for Purple Death ability subtype `CiliaSurge`, as the other
  Purple Death abilities get theirs.
- **Animation** (optional): a faster, stronger beat of the `cilia_l_*` / `cilia_r_*` bones during the sprint. It needs
  a way to raise the beat cap for that time.

## 4. Still to do in code
- **Button press**: `PDAbilityInput::Press` had no caller when this was written; the ability core has to be connected
  to the command card. Check then that pressing an instant ability does not stop the running move order.
- **AI use**: the enemy never presses it. A rule such as "sprint when the target is 15 to 40 m ahead" would do.
- **Co-op guest**: no button, and the trail and sound play on the host only. A guest sees the faster movement.
- **Saving**: a sprint in progress is not saved. Not checked: what speed a unit has that is loaded mid-sprint.
- **Rotate order**: the turn limit covers driving along a path only. A Rotate command turns at the full rate.
- **UI**: nothing shows that the sprint is running, apart from the cooldown on the button.
- **Gift Slipway** (not built): the gift book says overlapping speed bonuses count only as the larger one. When it is
  built, its 25 % must not stack on top of this sprint.

## 5. To test by playing
- Does it get near 61 km/h within the 3 s? The throttle control was not checked. If not, raise `SurgeSeconds` or
  `SpeedMultiplier`, or look at the Blueprint's `TrackForceMultiplier`.
- The button shows on a Burster, and it gets clearly faster for 3 s, then drives as before.
- Turning: order a 180 degree turn during a sprint. It should swing wide, not stop, spin in place or circle for long.
- Driving round a building during a sprint: does it snag on the corner?
- Sprint straight at a tank: it should stop beside it and burst, not slide past. Its braking was not checked.
- Sprint at soldiers.
- Press it while standing, then order a move at once.
- Sprint on growth and under Lasher roots (those limits stay in force).
