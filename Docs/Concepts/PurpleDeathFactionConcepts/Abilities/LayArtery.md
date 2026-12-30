# Lay Artery (Root Runner)

## 1. What it does
A toggle. While on, the Root Runner drives slower and leaves a thin artery behind its tail. Each piece rises, lies
for a while, then sinks. It stays when the toggle is switched off or the worm dies, until it has withered.

| Number (`PDAbility_LayArtery.cpp`) | Value |
|---|---|
| Speed while laying | 60 % (about 22 of 36 km/h); turning is not slowed |
| Life of each piece | 20 s (from PurpleDeathBase.md, a proposal the owner has not confirmed) |
| Rise / sink | 1.2 s / last 3 s |
| New patch every | 3 m of the tail's way |
| Patch radius (where creatures count as on it) | 2 m |
| Cooldown, cost | none |

**For now the artery is a picture and a record only: it hurts nobody and helps nobody.** Real growth needs the growth
system (NEEDS.md 2). NEEDS.md 1 is an optional small step (quicker own Crawlers and merge feeding on it).

**Beside the gifts** (PurpleDeathMerging.md, "The gift book"): no clash of buttons or sockets (`spine_29` takes the
gift, the artery comes out at `spine_01`). The Root Runner's own gift to others, **19 Slipway**, is also a strip on
the ground (3 m, 6 s, allies 25 % faster, "no permanent growth"): the two must look clearly different.

## 2. Works now
- The shared ability component and card button (added at runtime to every `APDRootRunner`, no Blueprint work).
- `ATankMaster::SetMobilityRestriction` for the slowdown.
- The growth's own `SM_PD_ArterySegment` and `_B` meshes, drawn at 35 % thickness as spline meshes.
- Tail position from bone `spine_01` of `SK_PD_RootRunner`; 9 m behind the hull if the mesh has none.

## 3. Still to do in Unreal
| What | Detail |
|---|---|
| Socket (optional) | `ArteryOut` on `/Game/RTS_Survival/Units/PurpleDeath/RootRunner/SK_PD_RootRunner`, bone `spine_01`, at the tail tip, just under the skin. Used instead of the bone when it exists. |
| Ground decal (optional) | `/Game/RTS_Survival/Units/PurpleDeath/RootRunner/MI_PD_ArteryTrailDecal`: deferred decal, plum-black wet skin with thin veins, soft round edge (it is 4 x 4 m, every 3 m). Picked up by path, fades by `DecalLifetimeOpacity`. |
| Card icon and button | Icon and card entry for `IdPDAbility` subtype `LayArtery` (10), toggle. Should show on/off. Check that the Root Runner card has a free slot. |
| Effects (optional, no code slot yet) | Small soil spray at the tail while laying; wet tearing loop and a soft squelch per piece. |
| Animation (optional) | A slow swelling down the tail while laying. |
| Own mesh (optional) | A thinner, lower artery than the mission one; then change the two names and `CrossScale` in the `.cpp` files. |

No Blueprint property, spawner row or material parameter is needed.

## 4. Still to do in code
- **Real growth** (damage, territory, ground picture): NEEDS.md 2, then `APDAbility_LayArteryTrail::LayLivingGrowth`.
- **Co-op guest:** the trail actor is spawned on the host only, so a guest sees nothing. The growth patch row would
  solve this; until then it needs a net row with the points. The guest also gets no button (shared hook).
- **Fog of war:** the artery is drawn also where the enemy's ground is unexplored or out of sight. The growth does the
  same, but it gives away the way of the worm; decide whether that is wanted.
- **Saving / rejoin:** neither the toggle nor the artery is kept.
- **AI:** nothing switches it on. Simple rule: on while moving toward own ground it wants to extend, off in a fight.
- **UI:** no on/off look of the button yet (shared card).

## 5. To test by playing
1. Root Runner has the button; pressing it slows it, pressing again gives full speed.
2. The artery comes out at the tail, follows curves without gaps or kinks, and sits on slopes and rubble.
3. Its thickness looks right beside the worm (`CrossScale`, `SunkCm` in `PDAbility_LayArteryTrail.cpp`).
4. It stays through move and attack orders; it vanishes after 20 s, also after the worm died.
5. Turning on the spot beside prey: the tail sweeps an arc and lays artery along it. Check that this looks right.
6. With NEEDS.md 1, if added: Crawlers run quicker on your artery and not on an enemy's.
