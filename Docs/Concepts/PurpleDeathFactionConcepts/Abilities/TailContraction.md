# Latcher: Tail Contraction

## 1. What it does
While the Latcher sits on a vehicle, it fires its tail through the roof in one heavy punch, like a T4 bacteriophage.
The punch throws it off.

- Instant button. Works only while it is latched (not on the way up, not on the ground).
- About 250 damage to that vehicle (the sting weapon's damage spread and the target's resistances still apply). No
  armour check. A kill counts for the Latcher.
- Cooldown 25 s.
- Thrown 9 to 13 m from the middle of the vehicle (rings up to 3 m further if there is no room), backwards first.
  An ordinary letting go lands 5.5 to 8.5 m out.
- It lands on the Latcher's own navmesh, clear of other hulls, with a path back to where the vehicle stands.
  If no such place exists it gets off beside the vehicle, as it does on any order.
- The normal 4 s wait before the next leap applies. It keeps its attack order, so it comes back on its own.

Numbers are at the top of `PDAbility_TailContraction.cpp`.

## 2. Works now
- The latch, the hold and the jump off of `APDLatcher` and its procedural legs (crouch, then leap).
- Damage and kill credit through its sting weapon (`HurtThroughArmor`).
- Nav projection, path test and the vehicle avoidance test for the landing place.
- Sound: the sting's launch sound (`ContactVfx`), until it has its own.

## 3. Still to do in Unreal
Mesh: `/Game/RTS_Survival/Units/PurpleDeath/Latcher/SK_PD_Latcher` (skeleton `SKEL_PD_Latcher`).

- **Socket `Sting`** (in `mesh_table.json`: bone `body`, 60 cm above the ground in the rest pose, pointing down). The
  effect and sound are placed there. Check that the imported mesh has it; without it they sit at the Latcher's origin.
- **Punch effect** (Niagara): a burst at the roof, dark fluid, black glass chips and ivory splinters, a short puff of
  dust. No neon, no glow. Set `PunchEffect`.
- **Punch sound:** a heavy, wet metal punch. Set `PunchSound`.
- **To set those two:** make a Blueprint child of `UPDAbility_TailContraction` (for example
  `BPC_PD_TailContraction`) and add it to the Latcher Blueprint. The game then uses it in place of the plain one.
- **Icon** for the card button (subtype `EPDAbility::TailContraction`): the tail tube driven through an armour plate.
- **Card button row / spawner row:** none for the ability; it is added at runtime to every `APDLatcher`. The Latcher
  Blueprint needs a free slot on its command card.
- Data table, decal, material parameter: none needed.

## 4. Still to do in code
- **The punch as a movement.** Today the legs only crouch (0.5 s) and jump. A tail that visibly shortens and drives
  down (sheath contracting, T4 style) needs a new move in `PDLegsGrab` / the solver, and on the mesh a tail or sheath
  bone or a morph (its bones are only `root`, `body`, `head` and six legs).
- **Damage timing.** The damage comes at the button press, before the crouch shows. Delay it only once the movement
  above exists.
- **A harder throw.** It leaves with the normal crouch and arc. A recoil throw would skip the crouch, rise higher and
  tumble (`ArcPerDistance`, a "thrown" flag in `PDLegsGrab`).
- **AI use:** none yet. A simple rule: use it when the vehicle has less health than the punch does, or when the
  Latcher itself is below about a quarter.
- **Co-op guest:** no button yet (hook limit). The throw follows through attachment and `DeployedPartChannels`, but
  the punch effect and sound play only on the host; send them as a net event.
- **Saving:** only the cooldown matters; whatever saves command cards covers it.
- **Gift book:** no clash. The Latcher's gift (Hook) is a slow from a distance with its own cooldown.

## 5. To test by playing
- Button does nothing and starts no cooldown on the ground; works on the roof.
- Health of the vehicle drops by about 250 at once; heavy armour does not reduce it.
- The throw is clearly further than a normal letting go, and the mesh stays visible during it.
- Kill with the punch: the Latcher gets the experience and is not caught in the wreck.
- It lands upright on walkable ground: next to walls, buildings, water, a crowd of tanks, on a slope, on a bridge.
- The vehicle gets its speed and turning back.
- It flies cleanly to the landing place (no jump of the mesh), and can be ordered again after landing.
- Press with several latched Latchers selected: each punches.
- A dug-in vehicle and a tall one (roof height) as prey.
