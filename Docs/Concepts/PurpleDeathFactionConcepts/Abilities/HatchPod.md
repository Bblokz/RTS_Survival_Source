# Hatch Pod (Mortar Bloom): wiring

## 1. What it does
Point-target, one shot (not a toggle). Click a place: the Bloom walks into range if needed, stops, plants its legs
(2 s, its normal pods are held back), and lobs a hatch pod. Where it lands, two weak Crawlers of the Bloom's player
climb out. Any new order before the pod leaves calls the throw off (the cooldown is still spent). Once the pod is in
the air it lands even if the Bloom dies. The pod cannot be shot down.

| Number | Value | Where |
|---|---|---|
| Cooldown | 45 s | `PDAbility_HatchPod.cpp` |
| Range | the tube's normal range; not nearer than 35 m | same |
| Flight | 25 m/s, 1.5 to 3.5 s; arc 45% of distance, at least 12 m | `PDAbility_HatchPodParts.cpp` |
| Crawlers | 2, live 25 s, 60% health (42) and 60% sting damage (15.6), full poison | same |

## 2. Works now (after NEEDS.md is applied)
- Button, card check, cooldown, walking into range (the shared ability hook).
- Bloom legs brace and throw, tube mouth throw animation.
- Pod mesh `MortarBloom/SM_PD_SporePod`, landing mark `MortarBloom/MI_PD_PodMark` (both loaded from fixed paths).
- Crawler squad `Crawler/Squad_PD_Crawlers`, cut to two, with its own AI, selection, health bar and death.
- Landing is moved (up to 7.5 m) to walkable ground for both.
- Merging: the pack is never marked permanent, so it cannot be merged and gets no Merge button.

## 3. Still to do in Unreal
- **Socket**: `Muzzle` on `SK_PD_MortarBloom_Tube` (the normal throw uses it too). Without it the pod starts 2 m above
  the tube.
- **Effect**: hatch burst (plum-black wet flesh, ivory shards, no glow). Put its path in `HatchEffect`,
  `PDAbility_HatchPodParts.cpp`.
- **Sound**: wet burst on landing (`HatchSound`, same place). Also a falling sound and a flight trail if wanted
  (there is no slot for those yet).
- **Own pod look** (optional): a hatch pod that reads differently from the damage pod, for example with legs folded
  under the skin. Set `PodMesh` in the same file.
- **Icon** for the command card button, and the card button row if the card needs one for `IdPDAbility` / HatchPod.
- **Check `Squad_PD_Crawlers`**: the first two entries of `SquadUnitClasses` must be `BP_PD_Crawler`.

## 4. Still to do in code
- The tube does not turn to the clicked place; the pod flies there while the tube keeps its yaw. The turret has no
  "face without firing" call yet.
- Enemy AI never uses it (AI use is a later pass for all abilities).
- Co-op guest: no button, and pod, mark and Crawler weakness are not replicated (host and single player only).
- Saving: a pod in flight and the 25 s clock are not saved.
- Range circle / landing preview while aiming; shift-queue (the click happens at once or walks, it does not queue).
- A technology or veterancy change while a pack lives refills its health to a normal Crawler's (the squad re-reads
  its data).
- Other abilities that attach to every `APDCrawlerSquad` (Crawler Ambush) also appear on the hatched pair. Exclude
  actors with the tag `PDHatched` if that is not wanted.
- The pair can ride a Carrier like any pack; it withers inside.

## 5. To test by playing
1. Throw inside range, throw far outside (walks first), click nearer than 35 m (nothing happens).
2. Move the Bloom during the 2 s plant: no pod. Kill it after release: pod still hatches.
3. Exactly two Crawlers, yours, selectable, attack what is near, die after 25 s with no "squad lost" line.
4. Click on a building, rock or water edge: they appear on walkable ground.
5. Select the pair next to a Ram or Quill Walker: no Merge possible.
6. The Bloom's normal pods come back after the throw.
