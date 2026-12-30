# Sinkhole (Reclaimer)

## 1. What it does
Click a hostile vehicle. The Reclaimer crawls to it with an attack order, takes it in its mouth and drags it about half
under the ground, leaning towards the worm. It is stuck for **5 s** (0.8 s down, 3.4 s held, 0.8 s up), then stands
exactly where it stood and carries on with its orders.

- **Its weapons keep firing** and it can still be shot; no damage from the ability itself.
- **Refused:** trains, Maus, E 100, E 75, King Tiger, Jagdtiger, KV-5, T-35 (the Ram's "cannot be rolled" list), dug-in,
  rooted or bridge-laying vehicles, deployed nomadic buildings, vehicles towing or towed, carried, under or above the
  ground, on a bridge or building, or already held (charge roll, another Sinkhole). Aircraft, soldiers and team weapons
  are not vehicles here.
- **Cooldown 45 s**, started at the order and started again at the seize.
- Gives up after 30 s of chasing. Any other order to the Reclaimer ends the use; if it already holds, the vehicle comes
  up at once. The same when the Reclaimer dies.
- Afterwards the Reclaimer drops the attack order and takes its next queued one, or idles. While it holds, its
  normal bite goes on.
- Depth: half of the height with turret, at most 0.9 of the hull without it. Numbers: `PDAbility_SinkholeNumbers.h`.

## 2. Works now
Card button through the hook, the attack order for the way there, the Reclaimer's bite reach to know when it is beside,
the worm body's surface and drag poses for the grip, command execution hold and mobility restriction on the vehicle,
navigation cut while it lies, the aim point lift (NEEDS.md), the wreck appearing at the right place when it dies down
there.

## 3. Still to do in Unreal
- Button icon for `IdPDAbility` + `Sinkhole`.
- Optional `SeizeBurst` (soil eruption round the hull) and `SeizeSound` on `UPDAbility_Sinkhole`. The component is added
  in code, so set the soft paths in its constructor. Without them nothing is shown beyond the sinking.
- A ring of broken ground or a soil decal at the hull would sell it; nothing spawns one yet.
- Reclaimer Blueprint: its mesh and `UPDWormAnimInstance`; without them the mouth does not show, the ability still works.
- No sockets needed. Check that the card has a free slot next to Scavenge and the merge gifts.

## 4. Still to do in code
- AI use, saving during a use, shift-queue (the button replaces the running order).
- Co-op guests: no button, and they do not see the vehicle sink (the host's keyframes may move it; not checked).
- Weapons that already fired keep their old aim point for up to one volley.
- A crew that escapes a vehicle destroyed while down may be placed by the sunk position when there is no wreck.
- An enemy aircraft picking the vehicle up while it is down is handled but never tried.

## 5. To test by playing
1. Medium tank standing, then driving: it is chased, sinks, fires while stuck, comes up on the same spot and drives on.
2. Do its turret shots and hull guns (StuG, casemates) still hit anything, or the soil? Do your shots hit it?
3. Kill the vehicle while it is down: wreck on the ground, not buried.
4. Kill the Reclaimer while it holds: the vehicle comes up at once. Same for a move order to the Reclaimer.
5. After it: it drives, turns, is not tilted, paths round it are right while it lies and after it has left.
6. Try a King Tiger, a dug-in tank, a train: the click does nothing.
7. Look: depth and lean on a car, a medium and a heavy; does the mouth sit on the hull?
