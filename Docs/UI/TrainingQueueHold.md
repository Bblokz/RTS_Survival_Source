# Training queue: hold per option and stall display

The training menu holds one option at a time, not the trainer's whole queue. The player can hold the field defenses and keep queueing harvesters.

## Controls

On a training item:
- **Right click, option queued and not held:** puts the option on hold. Every queued item of that option waits. Announcer line `OnHold`.
- **Right click, option held:** cancels the last queued item of that option and refunds what it paid. Announcer line `Cancelled`.
- **Left click, option held:** releases the hold. Nothing new is queued; the next click queues more.
- **Left click, option not held:** queues it, as before.

## Queue rules (`UTrainerComponent`)

- `M_HeldOptions` holds the held options. `GetIsOptionOnHold` also asks for at least one queued item, so an option whose last item finished or was cancelled is not held. A newly queued first item of that option starts released.
- The head of the queue is the item that trains. When the head waits on hold, `BringFirstReleasedItemToFront` moves the first item that does not wait to the front. Everything else keeps its order.
- A held item keeps its progress and the resources it paid. A held field defense keeps its pit standing, and the pit's bar and construction animation stand still.
- A released option trains after the item that trains now. Releasing never interrupts the item in training.
- When every queued item is held, nothing trains and nothing is paid. The trainer's bar and the menu clock hold still until the player releases an option or queues another one.
- A unit item that already started spawning (the last `TimeRemainingStartAsyncLoading` seconds) is not held back. Its spawn belongs to the head of the queue, so it finishes. The option's other items wait.
- `SetPauseQueue` (the HQ packing up) still stops the whole queue, as before.

## Stall display

`FTrainingWidgetState::QueueStatus` drives a marker that `UW_TrainingItem` builds in C++ over its own size box content. The Blueprint layout needs no change.
- `QS_OnHold`: the icon dims and a dark plate across the middle says **ON HOLD** in amber.
- `QS_ShortOfResources`: only on the item in training while it cannot pay its next second. A dark plate along the top names the missing resource in orange (**NO RADIXITE**, **NO METAL**, **NO PARTS**, **NO FUEL**, and so on). It comes from `UTrainerComponent::GetActiveItemShortfall`, so it changes when another resource runs out.
  - The plate sits at the top so the queue count in the bottom corner stays readable.
  - The icon is not tinted red, because the menu already tints items locked by a requirement red.
- The label uses Roboto Bold 10. The HUD's display face smears into its speed streaks at this size.
- The label sits in a `UScaleBox` (scale to fit, down only), so it shrinks rather than clips on a small tile. The veil and the plate are `HitTestInvisible`, so clicks and hover still reach the item's button.

The menu sets the status in `CreateWidgetStateForOption` on every refresh. `UpdateUIClockAtInsufficientResources` sets it right away on the item in training.

## Testing

`-FieldDefenseValidate` covers the hold controls with the `HoldingOptions` phase; see [FieldDefenses.md](FieldDefenses.md). Add `-FieldDefenseCapture=<folder>` to get the menu screenshots and the item renders in `TrainingItemLooks/`.
