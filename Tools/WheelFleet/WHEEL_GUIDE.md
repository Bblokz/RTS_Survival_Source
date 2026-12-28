# Sprung wheels for vehicles without tracks

First vehicle: the Puma, as a trial next to the regular one. The other wheeled chassis follow only after the owner has judged it, so nothing here may be Puma-only by design.
Read first: `../RunningGear/README.md` (how the springs work) and sections 1 and "Faults found" of `../TrackFleet/CONVERSION_GUIDE.md`.

## What there is
- Wheeled vehicles are `ATrackedTankMaster` too. `InitTrackedTank` already starts `UTrackSuspensionComponent` for any chassis mesh with `UTrackRunningGearData`.
  The springs, ground rays, parked grip, path following along the ground and the lean on a co-op guest therefore need no copy: they work per wheel of the layout.
- Today the wheels play fixed clips from `AnimBp_PumaChassis`, a child of `UWheeledAnimationInstance`. **Every wheeled Blueprint casts to the C++ class
  `UWheeledAnimationInstance` and calls `InitWheeledAnimationInstance`**, then `InitTrackedTank`. So the new anim class must be a child of
  `UWheeledAnimationInstance`; then no Blueprint graph has to change. `UTrackLinkAnimInstance` cannot be used: it is a child of `UTrackedAnimationInstance`.

## What it becomes
| Piece | Rule |
|---|---|
| Layout | The same `FTrackRunningGearLayout`. **Wheeled means `LinksPerSide == 0`.** Only roles `Road` (rigid) and `Steered`, first all `Road`, then all `Steered`; each group front to rear. `TrackThickness` 0. At least 2 axles. |
| New layout field | `MaxSteerAngle` (radians, default 0.55), used by the wheeled class only. |
| Anim class | `USprungWheelAnimInstance : UWheeledAnimationInstance` with its own proxy, posed on the worker thread as `FTrackLinkAnimProxy` does. No anim graph. |
| Choice of class | `UTrackRunningGearData::SetupVehicle` picks it when the layout is wheeled. |
| Per wheel | up/down on its ground sample (same clamp and smoothing as the tracks), turned by the distance **this wheel** rolled along its own rolling direction, steered when `Steered`. |

Steering, from the movement of the hull since the last pose (yaw change `w`, forward distance `f`, wheel at `x`, `y` from the pivot; +Y is right, positive yaw turns right):
- The pivot lies at the mean X of the `Road` axles; without `Road` axles (Puma: all eight wheels steer) halfway between the first and the last axle. Rear wheels then turn the other way by themselves.
- Angle = atan2(w * x, max(|f| - s * w * y, small)), with s = sign of f; in reverse the angle has the opposite sign. Clamp to `MaxSteerAngle`. The inner
  wheel turns further than the outer one. The floor on the second term matters: when the vehicle turns on the spot the wheels stay at their lock and never flip over.
- Smooth it with a rate of about 7 per second. Too little movement in a frame says nothing: keep the last angle. A parked vehicle keeps its wheels where they are.
- A wheel must never jump: not at the change from forward to reverse, not after a teleport, not when the vehicle comes back into view after seconds without updates.

## Puma facts (`Saved/WheelFleet/facts`, cm, X forward, Y right)
Mesh `SK_Puma_Wheels`, bones `PumaChasis` > `Root` (z 90.7, scale 1) > `W_L1..4`, `W_R1..4`. Axle x: 207.28, 71.26, -60.62, -192.07; y -108.06 / 108.66; z 54.65.
Tyre radius 55.9, width 44. One detail level, one material slot. Hull collision: one body on `Root` with eight spheres (radius 55, centre z about 53.5 over the ground), which slide on the ground today.
`SM_PumaHull` sits at the same origin at scale 1. Sd.Kfz. 234/3 uses the same chassis mesh, 12 Blueprints in all: **the regular `SK_Puma_Wheels`, its skeleton, physics asset and anim Blueprint must not change.**

## Rules for everyone
- Write only the files your brief gives you. No Unreal Editor, no builds, no git command that writes, nothing under `Content/`, no downloads.
  `Source/RTS_Survival` is live: code goes into the staging folder `Saved/RunningGear/src`; `Saved/RunningGear/install.py` copies it.
- Do not weaken a check or a limit to make something pass. Say what you could not verify.
- Tracked vehicles must behave exactly as before: 269 of them use this code.
- Code style: that of the files around it (`not` instead of `!`, `M_`/`bM_` members, tabs, short doc comments that say why).
- End with a hand-back of at most 30 lines: files, choices, doubts, what the quality check should look at.
