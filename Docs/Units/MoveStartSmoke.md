# Vehicle move-start smoke

`ATrackedTankMaster` coalesces stationary move orders in the 0.4 s nav settle window. Tracked and wheeled chassis, including trucks and
harvesters, share `PlayEngineGasSoundEffect`. It requests one pair of puffs before checking for audio. The guest uses the existing
`EngineStart` one-shot. End-state playback skips the whole transient. At 0.4 s late or later the guest skips smoke and keeps audio unchanged.

## Local visibility

Standard co-op shares allied sight through the friendly mask. Each machine uses its own `FRTSVisionBindings` picture and vehicle
`bShown`, including the guest's first-sample gate. A missing match picture or entry suppresses the effect. Solo uses actor and chassis
visibility plus the passive enemy fog tag. A friendly unit's exposure to enemy vision has no bearing on its smoke.

Death, attachment during delivery, a hidden chassis, enemy stealth and the two active tank ambush behaviours suppress smoke.
The controller's hidden-component pass checks live bursts after vehicle fog. Once hidden, both primitive IDs stay hidden until expiry.
The pair stays at its original ground contacts even as the vehicle moves.

## Tuning and checks

Project Settings → Game → RTS Move Start Smoke controls the soft system reference, size multipliers, minimum projected width (24 px),
starts per frame (up to 8 vehicles) and total outstanding pairs (48). `rts.MoveStartSmoke 0` disables the effect. A missing system logs once.
At the end of each world tick with queued work, the nearest orders to screen centre go first. The dispatcher checks vision and
framing again and yields after 0.55 ms of game-thread work, including enqueue time. A pair always finishes together. Unserved
orders expire at 0.4 s including network lateness and any wait for the first asynchronous asset load.
The match report gives both the peak frame and the sum for 30 orders. It flags peaks at or above the 0.8 ms target.
Each pair holds two manual Niagara pool leases for 2.6 s, released by one world timer. Keep the system a self-ending burst under 2.5 s.

The default is `/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/TrackSmoke/MoveStart/NS_MoveStartSmoke`.
X faces forward, Y points outwards and Z follows each ground normal. The left component mirrors Y. Chassis bounds set width and rear
placement, cached per chassis mesh. Wheeled layouts use the rearmost axle where available.
Custom primitive data slots 0–3 carry GroundSurface RGBA minus white. `User.SizeScale` (Vector2D) and component scale
use the hull width and the tracked or wheeled multiplier.

Run `Automation RunTests RTS.MoveStartSmoke` and `Automation RunTests RTS.Net.Events.TankAudio`. In rendered co-op, check an enemy
crossing the fog boundary during a burst, a silent truck on a slope, an aircraft delivery and a 30-vehicle order on mixed ground.

The look comes from `Source/Tools/MoveStartSmoke/move_recipe.py` (`PICK = "B"`, the middle of three strengths; an empty PICK makes all three as trials).
`match.sh null`, `match.sh gpu` and `match.sh lan` in the same folder test it in a match, with pictures, and with two players.
2026-12-28: all pass; 30 starting vehicles cost at most 0.7 ms on the game thread and about 1.5 ms on the graphics card while the smoke is there.
