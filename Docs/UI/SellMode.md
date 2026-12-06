# Sell mode

The player sells their own structures with the sell button in the minimap's top-left corner. The button sits opposite
the full map button, in the same position on the other side.

## What can be sold

| Target | Refund | Confirm |
|---|---|---|
| Field defense: a pit, emplacement or bunker that stands on its own (`ABuildingExpansion` without an owner) | 75% of what its HQ queue item cost (`ABuildingExpansion::GetPaidFieldDefenseCost`), or 75% of its current BXP price when it was not built from the queue | No: sold on the click |
| Non-HQ base building (`ANomadicVehicle` in `ENomadStatus::Building`) | 75% of the truck price plus 75% of every built expansion. The expansions are sold with it. The paid part of the training queue comes back in full. | Yes |
| Expansion of a non-HQ base building | 75% of its BXP price | Yes |

These targets are refused. The cursor plate shows the reason in red, and there is no outline:

- the HQ and its expansions;
- anything not fully built: a structure under construction, packing up or unpacking, or a building whose expansion is
  still being placed or built.

The sell mode ignores these completely (no outline, no refusal):

- units, including trucks;
- enemy and neutral actors;
- trenches, wire, hedgehogs and mines. These are not `ABuildingExpansion` actors and they store no price.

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
