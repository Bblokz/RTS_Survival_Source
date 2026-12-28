# Sprung wheels for the whole wheeled fleet

The owner approved the trial Puma on 2026-12-28. All 13 wheeled chassis now get its system **in place**: the data goes onto the existing chassis mesh, so every
Blueprint that uses the mesh gets it and no Blueprint changes. Read `WHEEL_GUIDE.md` first for how it works and for the rules (your files only, no Unreal, no builds,
no git writes, nothing in `Content/`, no downloads, never bend a check).

## What a gear needs: `gears/<Gear>/gear.json` (measured drafts exist) and `NOTES.md`
- `axles`: `Road` (rigid) first, then `Steered`; each group front to rear (+X is the front; go by place, not by bone name: on the Opel `FL` is a rear wheel).
  Which axles steer follows the real vehicle. Give the source of that in NOTES.md, and say so where you are not sure.
- `radius`: outer radius of the tyre in the mesh. A flat or round-off error under 1.5 cm between wheels is fine. `ground_z`: where the tyres touch, in mesh space.
- `max_steer_angle` in radians: the real lock, usually 25 to 35 degrees for a steered front axle, 20 for vehicles that steer all wheels. The old clips' locks are in
  `Saved/WheelFleet/facts/old_clips.json`.
- `max_compression`, `max_droop`: Puma 6 and 12. A heavy truck may use 8 and 14, a small car 5 and 8. The compression must stay above 4: the hull's collision
  spheres are raised by it, and less travel makes bumps hard.
- `tuning`: the Puma's values unless you can show why not (light car: the springs are scaled by mass already).
- `inboard_contact_y`: where the wheel arch begins; metal closer to the middle than this counts as "behind the skin".
- `bodies`: every vehicle on this chassis; do not remove one. `accept`: `{"<Body_... wheel>": "reason"}` for a rule that fails for a good reason.

`python Source/Tools/WheelFleet/check_wheels.py <Gear>` prints per vehicle and wheel how deep the tyre enters the bodywork at full travel and lock, beside the same for the old
clips. Allowed: as deep as on the approved Puma (8.5 cm behind the skin, 4 cm at the mudguard), or as deep as the old clips. A wheel that already stands in the metal at rest (old value
also large) may go up to 1.5 cm deeper: use `accept`. It writes `side.png` and `top.png`: look at both. If a check fails, first find out what the metal is (an axle or spring in the
same mesh is not a mudguard), then reduce lock or travel. Several gears can be checked at once.

Scale: some vehicles use the mesh at 0.93; write all lengths in mesh space, the code scales them.

NOTES.md, at most 40 lines: the real vehicle (steered axles, lock, drive), choices, doubts, what I should look at in the game. End with a hand-back of at most 15 lines per gear.

## Commands and traps (after the conversion of 2026-12-28)
- `build_fleet.sh` builds from the untouched meshes in `Saved/WheelFleet/backup`; `way_back.py old|new|check` switches between old and new, `way_back.py keep` records the present files as new.
- The Kuebel's mesh has two sections but had one material slot, so half its tyres were plain grey, also before the conversion. `kubel_second_slot.py` adds the slot.
  A new build from the backup loses it: run the script again, then `way_back.py keep`.
- The Opel's folding fences play only with a graphics card and on the course (`-RGDeploy -RGFolds`), not without rendering.
