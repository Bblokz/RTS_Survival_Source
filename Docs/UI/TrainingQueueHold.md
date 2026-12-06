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

`FTrainingWidgetState::QueueStatus` drives a marker that `UW_TrainingItem` builds in C++ over its own size box content in `NativeOnInitialized`, before Slate builds the item. Wrapping it later would rebuild the button and the cooldown clock. The Blueprint layout needs no change.
- `QS_OnHold`: the icon dims (35% black veil, inset 3 units so the frame gutter stays clear) and a dark plate across the middle says **ON HOLD** in amber.
- `QS_Waiting`: the option is queued and not held, but an item of another option trains first. The same dark plate across the middle says **WAITING** in the same amber, with no veil: the item trains on its own once the items ahead finish. The option that trains now is never marked waiting, even when more of its own items are queued. With nothing in training (empty queue), no item shows it.
- `QS_ShortOfResources`: only on the item in training while it cannot pay its next second. A dark plate along the top names the missing resource in orange (**NO RADIXITE**, **NO METAL**, **NO PARTS**, **NO FUEL**, **NO AMMO**, **NO INTEL**). It comes from `UTrainerComponent::GetActiveItemShortfall`, so it changes when another resource runs out.
  - Blueprint shortfalls show **NO PLANS**; anything else shows **NO FUNDS**. The menu maps blueprint errors itself, in `TrainingMenuQueueStatus::GetShortResourceOfQueueShortfall`.
  - The plate sits at the top so the queue count in the bottom corner stays readable.
  - The icon is not tinted red, because the menu already tints items locked by a requirement red.
- The label uses Roboto Bold Condensed 10 with no drop shadow. The HUD's display face smears into its speed streaks at this size. The condensed cut fits the longest label, NO RADIXITE, across the tile at full size.
- Keep labels short. The label sits in a `UScaleBox` (scale to fit, down only), so it shrinks rather than clips, but a long label shrinks below a readable size at 720p, where the tile is about 61x57 px. The veil and the plate are `HitTestInvisible`, so clicks and hover still reach the item's button.

The menu sets the status in `CreateWidgetStateForOption` on every refresh. `UpdateUIClockAtInsufficientResources` sets it right away on the item in training.

## Menu clock

The clock on the item in training (`UW_CoolDownItem`, material `M_CooldownClock` on `MPC_Time.WorldTime`) sweeps continuously, but the queue pays and counts down in whole seconds. The menu also refreshes every second from `CheckRequirementsAndRefreshUI`, on its own timer, and every refresh restarts the clock.
- Restart the clock from `UTrainerComponent::GetActiveItemClockSecondsLeft`, never from `RemainingTrainingTime`. Whole seconds set the clock back by the part of the second it already showed, so it stepped back and swept the same arc again every second.
  - The getter subtracts how far the queue timer is into its current second. Inside the queue's own tick it wraps that to 0, because the timer reports a full second until it reschedules.
  - During a resource stall it returns one second less than the whole seconds left: the clock already swept the unpaid second, and the next paid second continues from there.
- The clock is paused whenever `GetIsActiveItemCountingDown` is false: queue paused, stalled, held, waiting for the asset, or a field defense whose pit is not standing yet.
- Pausing the whole queue (`SetPauseQueue`) still restarts its current second when it resumes, so the clock can step back once at that moment.

## Testing

`-FieldDefenseValidate` covers the hold controls with the `HoldingOptions` phase; see [FieldDefenses.md](FieldDefenses.md). That phase also reads the active item's clock every frame, while the released pit and then the harvester train (`active_clock_never_steps_back`). Any reading that goes up for the same item fails the check. Add `-FieldDefenseCapture=<folder>` to get the menu screenshots and the item renders in `TrainingItemLooks/`. `*_real.png` is drawn at the item's DPI scale on screen, so it shows true pixel size at the run's resolution; `*_x1` and `*_x3` are for reading the layout.
