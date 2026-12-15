# Grapple & Rappel

Sturm Pioniers, Burrower Scavengers and Soviet Hazmat Bazookas have the ability in action slot 9. Select a squad, activate the card and click open ground or the top of a thick wall. Shift queues the command. Cancel targeting to restore equipment. Stop during traversal returns soldiers to their launch positions.

The squad walks until its center is within 1,200 cm of the cursor hit in 3D. The grenade preview draws the approach and projected launch formation. The hook and cable animation takes 0.46 seconds including the outbound hook. On a wall the squad stays in place. Choose Grapple & Rappel again to reach nearby ground. A distant destination cannot start a walk from a wall.

## Integration

- `CPPGameState.cpp` assigns the card to copies of the three squad definitions. `CPPController`, `ICommands` and `ASquadController` handle targeting, queuing and cancellation.
- `RTSComponents/AbilityComponents/Grapple/GrappleComponent.cpp` owns the path preview, landing validation, held item visibility, travel and movement locks.
- `/Game/RTS_Survival/Blueprints/Squads/Grapple` contains both faction props, cable, hook, audio and icon. Keep this folder in the cook list and the IdGrapple row in Buttons_DataTableb. Source scripts are in `Source/Tools/Grapple`.

## Packaged regression

Build and stage the Win64 Shipping target `RTS_SurvivalShippingMapTests` with RTS_ToCopySmall, all three squads and the Soviet straight wall cooked. Run the staged binary with these arguments.

```
/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall -GrappleValidate -GrappleAt=16796,-15808 -RenderOffscreen -windowed -ResX=800 -ResY=450 -unattended -nosplash -benchmark -fps=30
```

Require exit code 0 and `GRAPPLE_TEST finished failures=0 squads=3`. The test uses a visibility trace, the aim actor and the public squad command API. It does not simulate physical mouse input or evaluate audio quality.
