# Replicate (Purple Swarm)

## 1. What it does
Kills charge the swarm. When full, the button splits off a small Purple Swarm. The copy hunts on its own, lives for a
short time, then thins out and dies. The copy has no charge and cannot split. Copies give no charge to anyone.

| Number | Value |
|---|---|
| Charge needed | 6 |
| Soldier / structure / vehicle kill | 1 / 2 / 4 |
| Cooldown | 1 s (the charge is the real limit) |
| Copy life | 20 s |
| Copy health | 35 % |
| Copy damage | 50 % (11 per second per soldier) |
| Copy eat radius | 60 % (228 cm) |
| Copy bodies drawn | 45 % |
| Copy actor scale (hit ball) | 0.6 |
| Split distance | 450 cm to the side |

All are constants at the top of `PDAbility_Replicate.cpp`. Only kills by the swarm's own bites count, and only hostile
ones. One charge is spent per split; kills while full are lost.

## 2. Works now (once NEEDS.md is in)
- Button and tooltip through the Purple Death ability hook. The tooltip shows "Charge: x / 6".
- The copy is the parent's own Blueprint class, with the parent's player, spawned by `PDAbilitySpawn`.
- Kills are read from the swarm's bites. The copy dies the normal swarm death (fades out).
- No socket, animation or mesh is needed: a swarm has none.

## 3. Still to do in Unreal
All optional. The ability works without them.
- `/Game/RTS_Survival/Units/PurpleDeath/Abilities/Replicate/NS_PD_Replicate_Split`: Niagara burst at the new swarm's
  spawn point (world space, one shot). Plum-black flesh and dark glass shards, about 2 m wide, no neon glow.
- `/Game/RTS_Survival/Units/PurpleDeath/Abilities/Replicate/SW_PD_Replicate_Split`: wet split sound (SoundWave or
  SoundCue saved under that name). Give it attenuation on the asset; the code passes none.
- After adding either one, check that it is in a cooked build. The code only names them by path, so nothing references
  them. Put the folder in "Additional Asset Directories to Cook" if needed.
- Button icon for Replicate on the command card, in the row or table that the ability hook ends up using for
  `IdPDAbility` subtype `Replicate`.
- Cloud material (`MI_PD_PurpleSwarm_Body`, shader in `Source/Tools/PurpleDeathUnits/clouds/cloud_shader.py`): the copy
  is only thinner, not narrower, because the cloud ignores actor scale. A "Spread" scalar that scales the rest positions
  of the bodies would let the code draw a truly small cloud.
- Optional: a charge glow, for example a material scalar that raises the red core of the glass as the charge fills.

## 4. Still to do in code
- Charge bar or button fill. The hook only offers the tooltip text; the button does not look different when full.
- AI use: the Purple Death AI does not press it. Simplest rule: press when full.
- Co-op guest: no button (the hook is host only). The copy and its cloud also need checking on a guest, and
  `SetBodyShare` is set on the host only, so a guest draws the copy full-sized in bodies.
- Saving: the charge and living copies are not saved.
- Merge: a copy cannot be merged today (only Crawler squads can give). If swarms become givers ("Purple Swarm gives
  Scour"), refuse actors with the tag `PDSmallSwarm` or with a life span, or free copies become free gifts.
- Unit counts: the copy registers as a normal unit. Check supply or unit caps, and any "units lost" statistic.
- When the copy dies, a player-owned swarm may play the normal "unit lost" radio line. A silent-death flag on
  `ATankMaster` would stop that.
- The copy inherits neither the parent's order nor its stance. It hunts from idle within the swarm's 20 m.
- Kills by the swarm give experience only for its current target (existing game behaviour, not changed here).

## 5. To test by playing
1. Put a Purple Swarm on a Jäger squad. After 6 kills the tooltip reads 6 / 6 and the button works; before that it
   does nothing.
2. Press it. A thinner swarm appears beside the parent, belongs to the same player, and attacks by itself.
3. The charge is 0 again. The copy has no Replicate button.
4. After 20 s the copy fades out. Kill the parent first once: the copy must still end after its 20 s.
5. Do the same with an AI-owned swarm (started from code): the copy must attack your units, not its own side.
6. Select two full swarms and press once: both split.
7. Split next to a wall or house: the copy must not be stuck inside it.
8. Look at the copy at spawn: its health bar is full and its cloud is clearly thinner than the parent's.
