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
3. Left click: `RegularPrimaryClick` gives the click to `USellModeComponent::TryHandlePrimaryClick` before the
   selection proxy redirect and before any other handling.
   - A field defense is sold at once. The mode then ends, unless Shift is held.
   - A building or expansion opens `UW_SellConfirmDialog`: "Are you sure you want to sell the Barracks?". The dialog
     dims the screen and takes all clicks. Enter or Sell confirms. Esc, Cancel, a right click or a click beside the
     plate cancels. A sale through the confirm always ends the mode.
4. Right click, Esc or the button again ends the mode. The right press and its release are both swallowed, so the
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
2. Tear down. A building uses `ANomadicVehicle::SellBuilding`; an expansion uses `Destroy`.
3. Pay the refund with `UPlayerResourceManager::RefundCosts`. The storage is gone by now, so the refund cannot land in
   it.
4. Spawn the dust (`NS_Deploy_HeavyDust`, scaled to the footprint) and the rising "+ N Resource" text.

`ANomadicVehicle::SellBuilding` is the sale teardown. Unlike `UnitDies` it plays no announcer line, no death event and
no crew effects. It:
- stops the building components (training, cargo, reinforcement point, build radius, energy, airbase);
- destroys the built expansions;
- deregisters the drop-off (`UResourceDropOff::DeregisterForOwnerSale`);
- cancels the training queue with a refund (`UTrainerComponent::CancelQueueForOwnerSale`, after the drop-off
  deregistration so the refund is not lost into the sold storage);
- deregisters from the game state and destroys the actor.

## Look

- **Button:** `UW_GlassIconButton`. Art from `UISkins/_generator/glass_buttons.py` (`Sell`: a stack of coins in amber
  glass), imported by `UISkins/_generator/import_sell_button.py` to
  `/Game/RTS_Survival/Textures/GameUI/Skins/_Shared/GlassButtons/T_GlassButton_Sell_{n,h,p,a}`. The `a` art is the
  lit state, shown while the mode is on (`SetLatched`).
- **Cursor plate and confirm:** built in C++ from the HUD's small-panel plates and the placement panel wear. Styles
  are in `GameUI/SellMode/SellModeUIStyle`. Amounts use the HUD's resource rich text (`DT_Resources_RichText`,
  `ResourceImage_Decorator`). The accent is the button's amber, not the placement panel's cyan.
- **Outline:** only on maps that contain `BP_Outliner_World_Actor`, like every outline.

## Files

- `Player/SellMode/RTSSellTypes.h`, `RTSSellRules.*`: rules, quote, sale.
- `Player/SellMode/SellModeComponent.*`: mode state, outline, widgets, input. A component of `ACPPController`.
- `GameUI/SellMode/W_SellCursorTooltip.*`, `W_SellConfirmDialog.*`, `SellModeUIStyle.*`: widgets.
- `GameUI/MainGameUI.cpp`: `InitMainGameUI_InitSellButton`, `PlaceSellButtonOnCanvas`.
- `Player/SellMode/Tests/SellModeTestSubsystem.*`: the `-SellModeValidate` headless check.
