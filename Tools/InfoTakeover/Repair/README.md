# Repair field manual: clip and assets

The field manual on repairing vehicles with Scavengers (`UW_RepairTakeover`, kind `Repair`, node `Show Repair
Takeover`). Built 2026-12-05 for the Intro mission, where two Scavenger squads parachute in beside the player's tanks
when "Secure the Line" starts (`Source/Docs/Campaign/GerIntroMission.md`). The facts sit left of the clip; the first one
shows the Repair command button (`T_AB_Repair`). The clip is filmed in game with the world-space health bars.

## Rebuild the clip

1. Check `nvidia-smi`, then film the clip (DebugGame build; never in the shared editor):

   ```
   powershell -File Source/Tools/InfoTakeover/Repair/capture_clip.ps1 -TimeoutMinutes 12 -Extra "-RPCamYaw=-90 -RPCamDist=2700 -RPCamPitch=-45 -RPCamFov=50 -RPLookOffset=-650,0 -RPSquadOffset1=-1250,450 -RPSquadOffset2=-1250,-500"
   ```

   It runs `-RepairClip` (`GameUI/InfoTakeover/Tests/RepairClipCapture.cpp`) on `UnitTests/RTS_ToCopySmall` at
   1280 x 720 and a fixed 24 fps:
   1. spawns a player `Ger_Vehicle_PantherD` at 0,0 and two `Squad_Ger_Scavengers` beside it;
   2. hides the game HUD, the fog post process and the squad move preview (headless, the cursor sits at the top left
      and the preview would draw the selected soldiers there), and looks through its own camera;
   3. once the scene settles, sets the Panther to 30 % health with its health bar forced visible;
   4. selects both squads at frame 12 and gives each the repair order at frame 24 (`RepairActor`, the call the Repair
      button and a right click make);
   5. saves one screenshot with the UI per frame to `Saved/InfoTakeover/Repair/Frames/Frame_<n>.png` until 3 s after
      the Panther is fully repaired.

   The `RP_CLIP` log lines (`Saved/InfoTakeover/Repair/clip.log`) give the frame of every event. Framing switches go
   in `-Extra`: `-RPTankYaw=`, `-RPSquadOffset1=X,Y`, `-RPSquadOffset2=X,Y`, `-RPLookOffset=X,Y` (tank-local cm),
   `-RPCamYaw=`, `-RPCamPitch=`, `-RPCamDist=`, `-RPCamFov=`, `-RPHealthFraction=`, `-RPTank=` / `-RPSquad=<class
   path>` and `-RPMaxFrames=30` for a quick framing check.

2. Pack the atlas with the shared packer:

   ```
   python Source/Tools/InfoTakeover/VulturesAt/make_clip_atlas.py --clip Repair --segments 10-78/2,82-310/6,314-377/3 --labels "82-310:REPAIRING  x3"
   ```

   The 2026-12-05 recording: 381 frames; selection at 12, order at 24, first repair tick at 81, full health (900 of
   900, from 270) at 309. The clip: the walk at 12 fps, the repair at 3x, the repaired Panther at 8 fps; 96 frames in
   8 x 12 cells. Change the frame ranges when a new recording moves the events.

3. Import the texture and (re)make the widget headless:

   ```
   UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript
       -script=Source/Tools/InfoTakeover/Repair/create_repair_takeover.py
       -unattended -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate
   ```

   It imports `T_Repair_ClipAtlas` (UI texture, no mips, never streamed) and makes `WBP_RepairTakeover` as a copy of
   `WBP_DigInTakeover` (Rotsignal skin), reparented, with the grid from `clip_atlas.json`. Both go to
   `GameUI/InfoTakeover/Repair`.

If the grid changes, also change `ClipColumns / ClipRows / ClipFrameCount` in `W_RepairTakeover.cpp`.

4. Archive picture: the `Repair` row of `ArchiveThumbs/make_archive_thumbs.py` (atlas frame 78), then
   `ARCHIVE_THUMBS_ONLY=Repair sh Source/Tools/InfoTakeover/ArchiveThumbs/import_archive_thumbs.sh`.

## Check

```
MSYS_NO_PATHCONV=1 UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall -game
    -RenderOffscreen -unattended -windowed -ResX=1280 -ResY=720 -nosound -DisablePlugins=Fab
    -RepairTakeoverValidate
```

Grep `REPAIR_TAKEOVER`; shots go to `Saved/InfoTakeover/Repair/<height>p/`.

## Texts

The owner's intro (2026-12-05), typed: "Scavengers can repair damaged vehicles." The three facts (Repair ability with
the button icon, At work, Done) are written from the rules in `URepairComponent`; see
`Source/Docs/UI/InfoTakeovers.md`, "Repair takeover".
