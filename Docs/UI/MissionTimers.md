# Mission timers

## Show a countdown

In a mission Blueprint or `UMissionBase` subclass, call
`SpawnMissionTimerWidget(MissionTimerWidgetClass, TimerText, TimerInSeconds, LifetimeSettings)`.
Use `/Game/RTS_Survival/Blueprints/Missions/MissionUI/W_BP_MissionTimer` as the class.
Leave `M_TimerLifetimes` empty for a single countdown. Add entries for successive labels and
durations on the same clock. The widget removes itself after the last entry.

For **concurrent** countdowns, call the same function once per timer. For example, start
“Next Soviet convoy” and then “Hold the ridge”. The second call opens the side panel automatically.
Keep the returned widget if you need to call `RemoveFromParent()` early or temporarily collapse
it for a cinematic. Restore its previous visibility afterwards. Hiding a clock does not pause it.

Outside a mission, create the widget for the owning local player, add it to the viewport,
then call `InitMissionTimer`. For an externally driven clock, call `SetTimerDisplay(Label, ClockText)`
from C++ on each update and remove the widget when finished. Berlin co-op uses this path.

## Placement and maintenance

The implementation lives in `Source/RTS_Survival/Missions/MissionWidgets/`.

- `W_MissionTimer.h/.cpp` keeps visible timers in registration order for each world and local player.
  The first uses its original minimap header. Later timers share one column to the left, with the
  third below the second. Hiding or removing the first promotes the next visible timer. A restored
  timer returns to its original order.
- `W_MissionTimerPanel.h/.cpp` builds the panel in C++ on the first timer's full-screen canvas.
  This also lets the division entry panel detect its bounds. Keep that canvas root and the
  `M_TimerText` and `M_ClockText` rich-text bindings when making a timer variant.
- The panel copies the anchor and left edge of `MainGameUI_HUD.HudTopPanel`, with a seven-unit
  overlap for the rim. It uses the same Frontstahl top-panel material and Roboto Bold 14.
  It slides open or closed over 0.24 seconds as the visible count crosses two. Clock updates
  leave the animation alone. No extra widget asset, mission flag or caller offset is needed.

To check in PIE at 1280×720, start three timers, collapse and restore the first, then remove
the middle and last timers. Check the surviving clock, the seam at the minimap and the exit slide.
