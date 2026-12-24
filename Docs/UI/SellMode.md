# Sell mode

The player sells their own structures with the sell button in the minimap's top-left corner. The button sits opposite
the full map button, in the same position on the other side.

## What can be sold

| Target | Refund | Confirm |
|---|---|---|
| Field defense: a pit, emplacement or bunker that stands on its own (`ABuildingExpansion` without an owner) | 75% of what its HQ queue item cost (`ABuildingExpansion::GetPaidFieldDefenseCost`), or 75% of its current BXP price when it was not built from the queue | No: sold on the click |
| Non-HQ base building (`ANomadicVehicle` in `ENomadStatus::Building`) | 75% of the truck price plus 75% of every built expansion. The expansions are sold with it. The paid part of the training queue comes back in full. | Yes |
| Expansion of a non-HQ base building | 75% of its BXP price | Yes |
| Piece of a field trench the player dug (`ARTSFieldTrench`, human-owned, fully dug) | 75% of the per-piece price (`ARTSFieldTrench::GetCostPerPiece`) for every piece that goes and was paid for when it was dug (`bWasPaidFor`): the piece sold and any cap left closing nothing. The caps a sale puts down are free and refund nothing, so selling a trench piece by piece never pays back more than 75% of what was paid. | No: sold on the click |

These targets are refused. The cursor plate shows the reason in red, and there is no outline:

- the HQ and its expansions;
- anything not fully built: a structure under construction, packing up or unpacking, or a building whose expansion is
  still being placed or built.

The sell mode ignores these completely (no outline, no refusal):

- units, including trucks;
- enemy and neutral actors;
- wire, hedgehogs and mines. These are not `ABuildingExpansion` actors and they store no price;
- trenches placed in a level or by script, and the enemy AI's trenches (no human owner).

A trench that is still being dug is refused with "under construction".

The 75% is `RTSSellRules::RefundFraction`. Each resource is rounded down separately.

A field defense placed in a level or spawned already built (a drop) never goes through owner construction. It keeps the
status `BXS_NotUnlocked` or `BXS_UnlockedButNotBuild` while it stands. `GetFieldDefenseStatusRefusal` therefore treats
those statuses as built.

Buildings and expansions are refunded from the current price, not the price that was paid. Only field defenses store
the price paid.

## Flow

1. The button calls `UMainGameUI::OnSellButtonClicked`, which calls `ACPPController::ToggleSellMode`. The controller
   first ends any other cursor mode: global ability aim, building placement or an active action button.
2. While the mode is on, `ACPPController::Tick_UpdateSellMode` passes the cursor hit to
   `USellModeComponent::TickSellMode`:
   - `RTSSellRules::ResolveSellTarget` walks from a turret, gun or attachment up to its structure. A pawn or character
     resolves to nothing.
   - `RTSSellRules::MakeQuote` prices the target.
   - A sellable target and everything sold with it (expansions, attached actors except pawns) get the outline stencil
     `ERTSOutLineTypes::SellTarget` (5, the orange slot of `M_PP_Outliner_Master`). The previous custom depth of each
     component is stored and restored afterwards.
   - `UW_SellCursorTooltip` follows the cursor and shows the same quote. It flips side near the viewport edges.
     - Over empty ground it is a small "SELL MODE" tag with the exit key.
     - Over a building that needs a confirm, it shows only the name and the refund. The confirm adds the details.
   - A crew pawn attached to a pit or bunker resolves to that structure, so the outline does not drop while the
     cursor crosses the crew.
3. Left click: `RegularPrimaryClick` gives the click to `USellModeComponent::TryHandlePrimaryClick` before the
   selection proxy redirect and before any other handling.
   - A field defense is sold at once.
   - A building or expansion opens `UW_SellConfirmDialog`: "Are you sure you want to sell the Barracks?".
     - The plate opens beside the click, to its right, or to its left near the right edge. Its buttons are never
       under the cursor.
     - The screen dims lightly, and the dialog takes all clicks.
     - For 0.35 s after it opens, the dialog ignores clicks and keys, so the second click of a double click cannot
       answer it. Double clicks are always ignored.
     - Enter or Sell confirms.
     - Esc, Cancel, a right click or a click beside the plate cancels.
   - The mode stays on after every sale, so the player can sell one structure after another.
4. Only a right click, Esc or the button again ends the mode. The right press and its release are both swallowed, so the
   release gives no move order and does not deselect.
5. The mode ends by itself when a global ability, a placement or an action button starts, and when the tech tree, the
   full map or a cinematic opens (`GetIsSellModeBlockedByOtherMode`).

The tooltip, the outline, the confirm and the sale all read one `FRTSSellQuote`. The preview therefore always matches
what the player gets. While the confirm is open, the quote is refreshed every frame. If the target dies or becomes
busy, the dialog closes.

## Storage

Selling removes storage: the building's `UResourceDropOff` capacity and the extra storage of its expansions.
- The quote computes the free space that remains after the sale. Refund that will not fit is listed in
  `RefundLostToFullStorage` and shown as a warning ("Storage full: 40 Radixite will not fit.").
- Resources held in the sold drop-off are lost. They are listed in `StoredResourcesLost` and shown as a warning.

`RTSSellRules::ExecuteSale` order:
1. Quote again.
2. Start the sink and the smoke ring (`RTSSellTeardownFx::Play`, see below) while the structure still stands.
3. Tear down. A building uses `ANomadicVehicle::SellBuilding`; an expansion uses `Destroy`.
4. Pay the refund with `UPlayerResourceManager::RefundCosts`. The storage is gone by now, so the refund cannot land in
   it.
5. Spawn the dust (`NS_Deploy_HeavyDust`, scaled to the footprint) and the rising "+ N Resource" text.

`ANomadicVehicle::SellBuilding` is the sale teardown. Unlike `UnitDies` it plays no announcer line, no death event and
no crew effects. It:
- stops the building components (training, cargo, reinforcement point, build radius, energy, airbase);
- destroys the built expansions;
- deregisters the drop-off (`UResourceDropOff::DeregisterForOwnerSale`);
- cancels the training queue with a refund (`UTrainerComponent::CancelQueueForOwnerSale`, after the drop-off
  deregistration so the refund is not lost into the sold storage);
- deregisters from the game state and destroys the actor.

### Sink and smoke ring

Every sale ends with the structure sinking straight into the ground inside a ring of smoke around its footprint.
`RTSSellTeardownFx::Play` does this. The gameplay teardown stays instant: storage, refund and selection do not wait
for the animation.
- **Copy:** the visible meshes of everything sold (`RTSSellRules::GatherActorsSoldWithTarget`: the structure, its
  expansions, turrets, attachments, a pit's crew) are copied into a temporary actor (root `SellSinkRoot`, no
  collision), with their materials, custom primitive data, instances and pose. Skeletal meshes become posed
  `UPoseableMeshComponent`s, so no animation runs.
- **Sink:** `FRTS_VerticalCollapse` moves the copy down by its height plus 1.5 m, with a small random tilt, in 2.5 to
  4.5 s (about 2.6 m/s). The copy destroys itself at the end.
- **Footprint:** the box of the copied meshes in the structure's yaw frame. A skeletal mesh counts with its imported
  bounds: the medium factory's crane reports runtime bounds about 100 m wide.
- **Smoke ring:** `NS_DestructionSmoke_Dusty` at scale 0.45, one plume about every 3.2 m along the footprint's edge,
  0.6 m outside it, 6 to 16 per wave, each snapped to the ground. A second wave between the first one's plumes starts
  at 45% of the sink.
  `NS_DestructionSmoke_Dusty` is a copy of `NS_DestructionSmoke_Large` (beside it in
  `DestructableEnvActor/Effects`) whose `User.Color Smoke` curve is dark dust, (0.12, 0.10, 0.075) at birth to
  (0.18, 0.155, 0.12) at death, instead of the original 0.66 to 0.88 grey. Python can't reach Niagara curve data
  interfaces; the curves were written through UECP's `set_object_property_path` on
  `ExposedParameters.DataInterfaces[0].RedCurve` (and Green, Blue). The editor rebuilds the shader LUT on load.

## Look

- **Button:** `UW_GlassIconButton`. Art from `UISkins/_generator/glass_buttons.py` (`Sell`: a stack of coins in amber
  glass), imported by `UISkins/_generator/import_sell_button.py` to
  `/Game/RTS_Survival/Textures/GameUI/Skins/_Shared/GlassButtons/T_GlassButton_Sell_{n,h,p,a}`. The `a` art is the
  lit state, shown while the mode is on (`SetLatched`): brighter glass and an amber ring inside the bezel
  (`LIT_RING`). Hovering the lit button brightens it a little more.
- **Cursor plate and confirm:** built in C++ from the HUD's small-panel plates and the placement panel wear. Styles
  are in `GameUI/SellMode/SellModeUIStyle`. Amounts use the HUD's resource rich text (`DT_Resources_RichText`,
  `ResourceImage_Decorator`). The accent is the button's amber, not the placement panel's cyan.
- **Outline:** only on maps that contain `BP_Outliner_World_Actor`, like every outline.

## Files

- `Player/SellMode/RTSSellTypes.h`, `RTSSellRules.*`: rules, quote, sale.
- `Player/SellMode/RTSSellTeardownFx.*`: the sink and the smoke ring.
- `Player/SellMode/SellModeComponent.*`: mode state, outline, widgets, input. A component of `ACPPController`.
- `GameUI/SellMode/W_SellCursorTooltip.*`, `W_SellConfirmDialog.*`, `SellModeUIStyle.*`: widgets.
- `GameUI/MainGameUI.cpp`: `InitMainGameUI_InitSellButton`, `PlaceSellButtonOnCanvas`.
- `Player/SellMode/Tests/SellModeTestSubsystem.*`: the `-SellModeValidate` headless check. The test map runs enemy
  AI and strafing planes, so the check makes its trucks invulnerable. A sale fails only on an error text that the
  run had not logged before it, so repeating map errors do not count.

## Field trench pieces

A trench is one actor that holds many pieces, so it is the only target that sells a part of itself. The controller
passes the hit component along with the hit actor (`USellModeComponent::TickSellMode`, `TryHandlePrimaryClick`), and
`RTSSellRules::MakeQuote(Target, HitComponent)` prices the piece that component belongs to. The outline covers only the
pieces that go (`RTSSellRules::GatherComponentsSoldWithQuote`). A sale plays the dust cloud and the refund text over
those pieces. It does not play the sinking copy, which copies whole actors.

`ARTSFieldTrench::PlanPieceSale` works out the sale without changing anything; `SellPiece` applies it:

- Picking an end cap sells the piece the cap closes. The trench gets one piece shorter and the cap comes back one piece
  further in.
- Every piece the sold piece was joined to gets a built cap on that port. The cap is offered as a trench end, so a
  later trench can continue there. A sale in the middle leaves two closed stretches in one actor.
- A cap that would close nothing goes too, and its trench end is retired (`UFieldTrenchAnchorComponent::RetirePortAnchor`):
  it is never offered again.
- A trench that continues one of this trench's ends next to the sold piece closes its own end. That end anchor is
  retired too (`OnJoinedAnchorLost`).
- Selling the piece on a pit's anchor frees the anchor, and the pit shows its plug again.
- When nothing but caps would be left, the whole trench goes. Its EndPlay caps any trench joined to it.
- Cover follows the pieces: the cover finder reads the trench again on the next tick. Soldiers on the pieces that stay
  keep their cover point, because point ids come from the socket's location. Soldiers on a sold piece lose theirs
  (revoked) and leave.

Selling a pit that a trench is joined to caps that trench's end, the same as when the pit is destroyed.

Test: `-FieldTrenchSellValidate` on `TestCover/TestFieldTrench` with `-NullRHI` (`Buildings/FieldTrench/Tests/FieldTrenchSellTestSubsystem.cpp`).
A trench is dug (free: the test map has no radixite storage, so refunds are 0 here and paid refunds are covered by
`-SellModeValidate`), a second trench continues its far end, and the map's player squad takes cover in
the first trench. Then, through `RTSSellRules`, the test sells:

1. an empty middle piece: two new caps, and soldiers on the other pieces keep their cover point;
2. the piece most soldiers hold: they leave the cover that went, stand on the navigation mesh, no soldier dies, and the
   squad still takes a move order;
3. the piece next to the joined trench: that trench caps its own end, and the far end is retired;
4. an end cap: the piece it closes goes, and the cap moves one piece in;
5. the rest, piece after piece, until the trench is gone. The joined trench stays.

After step 2 the squad is ordered back into the trench, and a soldier must walk off or take a trench point again.
After every sale the test checks the quote, the refund in stock (only paid pieces refund), the outline set, and the piece
count the plan gave. It also checks that every port of every piece is joined to a piece, the start anchor or a continuing
trench, and that every cap is a free trench end. After steps 1 and 2 every published stand-up point of the trench must sit
on a socket of a piece that is still there, and every straight left must still publish points. A trench still being dug
and a trench without an owner must be refused.

`-FieldDefenseValidateTrenchAnchor` sells the piece of its first trench that sits on the Flak 37 pit's anchor: the anchor
goes free, the neck hides and the rest of the trench is capped (`anchored_trench_piece_sold`,
`sold_anchored_piece_frees_the_anchor_and_hides_the_neck`, `sold_anchored_piece_caps_the_rest`). Later it sells the pit
itself with `RTSSellRules::ExecuteSale` (`anchor_pit_sold`, `sold_pit_caps_the_joined_end`).

`-SellModeValidate` ends with a paid trench (40 Radixite a piece) dug where the pit stood. The viewport cursor hovers a
middle piece: exactly the pieces its sale removes must be outlined, with the cursor plate shown. The click sells it at
once with the exact refund and keeps the mode on. The rest is then clicked off piece by piece; the total refund must be
above 0 and at most 75% of what the trench cost.
