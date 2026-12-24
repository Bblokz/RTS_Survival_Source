# Field trenches against shells

Since 2026-12-24 a trench protects the infantry in it from shells that burst outside it. Before, splash only looked at
the distance: a shell on the outer bags killed the soldier crouching behind them. Two rules, for both sides:

## Trench walls stop splash

A soldier who holds a trench spot (`ERTSCoverType::TrenchStandUp`) with the wall between him and the burst takes

| He is | Share of the splash |
|---|---|
| ducked | x0.25 |
| standing up to fire | x0.5 |

- The same shell does not suppress him either (`FHEShellKnockdown::KnockDown`). A squadmate it does reach still
  suppresses the whole squad.
- No wall in between (a shell in the channel, on the inside of the opposite wall, or bursting overhead): full damage.
- A soldier who only walks through the trench is not protected.
- `FTrenchBlastShield` traces from the soldier to the burst on `COLLISION_TRACE_LANDSCAPE`, which every kit piece blocks
  for every player.
- The collision of the old map trenches (`BP_Trench_*`) is one block round the soldier, so a trace finds a wall towards
  every burst. There the side he faces counts: a burst more than 70 cm past his spot and less than 130 cm over his feet
  is behind the wall. **A shell that lands outside behind his back does full damage there**, unlike in a kit trench.
- Sandbag rings protect to the front only.
- Only shells ask for it: `AProjectile::HandleAoe` passes `EAoeTrenchCover::WallsShieldInfantry`, so also mortar shells
  and rockets that fly as an `AProjectile`. Grenades, bombs, airbursts, mines, breach charges and nukes keep the default
  `EAoeTrenchCover::Ignore`: they are the answer to a manned trench.

## The earth bank stops shells

A shell of 45 mm or more that flies into the earth heaped against a trench bursts there, not on the bags behind it.

- The bank still has no collision. `AProjectile::TryBurstInTrenchBank` looks at each finished stretch of flight, and
  `FieldTrenchEarthBank` computes the bank's height from the profile the kit was modelled with. Rifles, firing lanes,
  placement and navigation do not notice it.
- Shells pass the banks of the shooter's own and his allies' trenches. Unowned map trenches stop everybody's.
- The bank is open where its material is (`ChannelsInBank`, see [FieldTrenchBank.md](FieldTrenchBank.md)).
- The German crest is 74 cm high, the Soviet and Steppe one 95 cm. A flat shot aimed at a soldier's chest passes over
  the German crest and still hits the bags; the bank mostly catches low, short and falling shells.
- Bends are computed as straight chords (up to 10 cm off sideways), and near the ports of the 45 degree Y junctions the
  height is up to 11 cm off. The raised lip of the Steppe kit is not computed; its core has collision.
- A changed bank profile in `generate_field_trenches.py` needs the same change in `FieldTrenchEarthBank.cpp`; the test
  compares the two.

## Tuning and test

Project Settings > Game > Field Trench Shell Protection (`UFieldTrenchShellProtectionSettings`): both rules on or off,
the two shares, and the smallest calibre the bank stops.

`Source/Tools/FieldTrenchShellProtection/run_trench_shell_protection_test.ps1` (`-TrenchShellProtectionTest`, headless);
`-MapTest <map>` checks every spot of the old trenches and sandbag rings on that map.
