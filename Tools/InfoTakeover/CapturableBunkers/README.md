# Capturable Bunkers field manual: clip and assets

The field manual on capturing abandoned buildings and vehicles with infantry (`UW_CapturableBunkersTakeover`, kind
`CapturableBunkers`, node `Show Capturable Bunkers Takeover`). Built 2026-11-29 for the abandoned Flak 88 bunker on
Ger_Berlin (`BP_CaptureGerBunker_Flak88`). The clip is filmed in game with the UI, because the capture progress bar is
a screen-space widget that a scene capture does not see.

## Rebuild the clip

1. Check `nvidia-smi`, then film the clip (DebugGame build; never in the shared editor):

   ```
   powershell -File Source/Tools/InfoTakeover/CapturableBunkers/capture_clip.ps1
   ```

   It runs `-CapturableBunkerClip` (`GameUI/InfoTakeover/Tests/CapturableBunkerClipCapture.cpp`) on
   `UnitTests/RTS_ToCopySmall` at 1280 x 720 and a fixed 24 fps:
   1. starts the game and spawns the abandoned bunker at 0,0 (yaw 90: doors and stairs to the lit +Y side, the
      owner's screenshot angle) and a player `Squad_Ger_JagerTrupp` (4 men, what the bunker needs) in front of it;
   2. hides the game HUD and looks through its own camera;
   3. selects the squad at frame 12 and gives it the capture order at frame 24 (`CaptureActor`, the call a right click
      on the bunker makes);
   4. saves one screenshot with the UI per frame to `Saved/InfoTakeover/CapturableBunkers/Frames/Frame_<n>.png`
      until 3 s after the manned `Ger_BXP_Flak88Bunker` appears.

   The `CB_CLIP` log lines (`Saved/InfoTakeover/CapturableBunkers/clip.log`) give the frame of every event: the
   order, the men leaving the squad, the manned bunker. Switches for the framing go in `-Extra`: `-CBBunkerYaw=`,
   `-CBSquadOffset=X,Y` and `-CBLookOffset=X,Y` (bunker-local cm), `-CBCamYaw=`, `-CBCamPitch=`, `-CBCamDist=`,
   `-CBCamFov=`, `-CBSquad=<class path>` and `-CBMaxFrames=30` for a quick framing check.
2. Pack the atlas with the shared packer (see the segments used in `clip_atlas.json`):

   ```
   python Source/Tools/InfoTakeover/VulturesAt/make_clip_atlas.py --clip CapturableBunkers --segments "0-70/2,72-660/20,672-730/2" --labels "0-70:RIGHT CLICK: THE SQUAD ENTERS,72-660:CAPTURING (SPED UP),672-730:CAPTURED: BUNKER MANNED"
   ```

   The 2026-11-29 recording: 742 frames; order at 24, the four men gone at 70, bunker manned at 670 (25 s later,
   the bunker's CaptureDuration). The clip: the walk at 12 fps, the 25 s bar every 20th frame, the manned bunker at
   12 fps; 96 frames in 8 x 12 cells. Change the frame ranges when a new recording moves the events.

3. Import the texture and (re)make the widget headless:

   ```
   UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript
       -script=Source/Tools/InfoTakeover/CapturableBunkers/create_capturable_bunkers_takeover.py
       -unattended -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate
   ```

   It imports `T_CapturableBunkers_ClipAtlas` (UI texture, no mips, never streamed) and makes
   `WBP_CapturableBunkersTakeover` as a copy of `WBP_DigInTakeover` (Rotsignal skin), reparented, with the grid from
   `clip_atlas.json`. Both go to `GameUI/InfoTakeover/CapturableBunkers`.

If the grid changes, also change `ClipColumns / ClipRows / ClipFrameCount` in `W_CapturableBunkersTakeover.cpp`.

## Check

```
MSYS_NO_PATHCONV=1 UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall -game
    -RenderOffscreen -unattended -windowed -ResX=1280 -ResY=720 -nosound -DisablePlugins=Fab
    -CapturableBunkersTakeoverValidate
```

Grep `CAPTURABLE_BUNKERS_TAKEOVER`; shots go to `Saved/InfoTakeover/CapturableBunkers/<height>p/`. PASS 2026-11-29
(DebugGame, 720p). From Git Bash keep `MSYS_NO_PATHCONV=1`, or the `/Game/...` map path is rewritten and the game quits.

## Texts

The owner's text (2026-11-29), no red labels:
- **Title:** Capturable Bunkers. **Kind label:** INFANTRY - ABANDONED POSITIONS.
- **Typed intro:** "Infantry can capture abandoned buildings and vehicles when they have the right amount of men in
  their squad."
- **Right panel:** Enter (heading added by the owner's pick), Progress bar, Control.

No numbers in the text: the Flak 88 bunker needs 4 men for 25 s, other capture objects differ.
