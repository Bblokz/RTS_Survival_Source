# Crawler pack: Ambush (EPDAbility::CrawlerAmbush, subtype 4)

## 1. What it does
A toggle on the Crawler pack. It is not the merge gift number 7, which is also called "Ambush"; the button names clash, the code does not.

- Press: the pack stops, holds position and sinks low (1.5 s), then hides. Enemies cannot see or target it.
- An enemy soldier or vehicle within **6.5 m** of any Crawler, seen by your side: the pack shows itself, lunges and attacks.
- Damage while hidden or folding also uncovers it.
- After the spring it goes for any enemy within 12 m. It chases no further.
- **4 s** with no enemy within 12 m and no damage: it folds and hides again. (Chosen over staying visible: the owner asked for invisible while not engaging and in Ambush mode.)
- Pressing again, any other order, or boarding a Carrier ends it and gives back the old stance.
- Cooldown 20 s, counted from the press.

## 2. Works now (no new art)
- Hiding: `UFowComp::SetHiddenFromHostilesUntil` on every Crawler and on the squad, renewed every 0.25 s. The Spore Fog uses the same.
- Folded look: the legs' `SetBraced(true)` (body sinks between the claws). Spring: `PlayLunge` at the prey.
- Your own pack stays visible to you, crouched, so you can select it.
- Button, cooldown and toggle: the shared ability component.

## 3. Still to do in Unreal
All optional. Put them at these exact paths (folder `/Game/RTS_Survival/Units/PurpleDeath/Crawler/`) and the code picks them up:

| Asset | What |
|---|---|
| `SM_PD_CrawlerBoil` (static mesh) | The dormant boil, one per Crawler, replaces its mesh while hidden. Pivot at ground centre, about 1.6 x 1.8 m, 0.6 m high (Crawler is 2.1 x 2.5 m). Plum-black wet flesh, ivory horn tips, no neon, no collision. |
| `NS_PD_CrawlerAmbushBurst` (Niagara, one shot, auto destroy) | Flesh and soil thrown up at each Crawler when it springs. |
| `SC_PD_CrawlerAmbush` (sound cue with attenuation) | One wet tearing snap per spring. |

- **Cooking:** these are loaded by path, so nothing references them. Add the folder to the cooked directories or reference them from `BP_PD_Crawler`, then run `find_uncooked_references.py`.
- No socket is needed: the boil sits where the mesh stands, the effect at the actor.
- Card button: icon and card row for `IdPDAbility` subtype 4 (boils closing over a claw).
- A real fold/unfold animation would replace `SetBraced` (needs a new call in `UPDSquadLegsAnimInstance`).
- No Blueprint property, spawner row, decal or material parameter.

## 4. Still to do in code
- **Co-op / matches (visibility gap):** targeting respects the hide (`RTSVisionView::TargetMask` and the host grid read call `GetMaskThroughHiding`). The match view that decides what is drawn (`FRTSVisionBindings::Show`) does not, so in any game with vision bindings the other side may still SEE a hidden pack on screen and minimap, though its weapons will not target it. The same is likely true of the Spore Fog. Fix belongs in `Game/Net/Vision`.
- Co-op guest: no button yet (shared hook), and the crouch and boils are not sent to guests.
- Maps without a fog of war manager: nothing is hidden; the pack only crouches and springs.
- AI use: the enemy AI never presses it.
- Saving, UI preview of the 6.5 m ring, shift-queue: not done.
- Attack-move packs: nothing hides them by themselves.

## 5. To test by playing
1. Press it with no enemy near: after about 2 s an enemy unit or AI loses the pack (test both as your pack and, via an enemy-owned pack, that it vanishes from your screen and minimap).
2. Walk infantry and a tank past: it springs at about 6.5 m, is visible at once or within one fog update, and attacks.
3. Kill the prey, wait 4 s: it folds and vanishes again.
4. Order a move while hidden, and while fighting: the mode ends, stance is aggressive again, the pack reacts normally.
5. Shell it while hidden: it shows itself.
6. Board a Carrier while in the mode.
7. Spore Fog over a sprung or hidden pack: neither breaks the other.
8. Check the health bar and selection of your own hidden pack, and that the enemy gets no health bar or mouse-over on an invisible one.
9. Tune: 6.5 m, 12 m, 4 s, 1.5 s, 20 s are constants at the top of `PDAbility_Ambush.cpp`.
