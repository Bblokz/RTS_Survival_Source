# Factory quick access panel

A small panel under the minimap and resource panel. It has one button per expanded training building (HQ,
barracks, mechanical depot, light forge, ...). It is shown while the selected unit has no training menu, so the
player can always reach their factories. It takes the training menu's place: the training menu opens in the same
spot, and the panel uses the training menu's plate and button art.

## Behaviour

- **When it shows:** when the training UI is closed, no action, weapon or unit-info description is hovered, and the
  player has at least one expanded building that can train. This applies when a non-trainer is primary-selected
  and, by default, when nothing is selected (`bM_ShowWhileNothingSelected` on the panel in `MainGameUI_HUD`).
  A truck that is not expanded counts as a non-trainer.
- **Which buttons:** the training layout's quick navigation entries (`UTrainingLayoutSubsystem::GetQuickNavEntries`),
  which are also the buttons at the top of the training menu. A button is collapsed while the player has no expanded
  building of its type. With no button left, the panel stays closed.
- **Refresh:** every 0.5 s while the panel is wanted, because buildings are expanded, packed up and destroyed
  without a selection change. The same lookup as the training menu is used
  (`UTrainingMenuManager::GetTrainingBuildingsOfPlayer`).
- **Click:** selects the player's first building of the type (`UTrainingMenuManager::OnQuickNavButtonClicked`).
  The training menu then opens and the panel leaves.
- **Right click:** moves the camera to the next building of the type and keeps the selection. Repeated right clicks
  go through all buildings of the type. The click is handled, so it is not also sent to the game as a move order.
- **Button details:** the building icon (or its initials), a count badge from 2 buildings up, and a thin gold strip
  at the bottom showing the progress of the furthest training among the buildings of that type.
- **World hover:** the panel is a world-hover-blocking panel, so tooltips and outlines don't show through it.

## Animations (C++, `NativeTick`)

| What | How |
|---|---|
| Panel opens | Slides down 70 units from under the minimap panel's rim (z 99 under `HudTopPanel` z 100) and fades in, 0.3 s ease-out cubic. |
| Panel closes | Slides back up and fades out in 0.16 s, then collapses. It can't be clicked while it closes. |
| Training UI opens / description hovered | The panel hides at once, because the training UI or description takes the same spot. After a hover it returns at once, like the training UI does. |
| Buttons when the panel opens | Pop in one after another: 0.12 s delay, then 0.05 s apart, 0.24 s ease-out-back from 55% scale. |
| A building type expanded while the panel is open | Its button pops in and flashes gold twice (1.1 s). |
| Hover | The button grows 7%. |

Render transforms go back to identity when an animation ends, so nothing at rest is drawn at fractional pixels
(see [Skins/ShippingReadyUI.md](Skins/ShippingReadyUI.md)).

## Files

- `Source/RTS_Survival/GameUI/FactoryQuickAccess/W_FactoryQuickAccessPanel.*`: the panel. It builds its own widget
  tree: a 316-wide plate with a wrap box of buttons and no header, to keep the panel short (one row of buttons
  is about 72 units high).
- `Source/RTS_Survival/GameUI/FactoryQuickAccess/W_FactoryQuickAccessButton.*`: one building type.
- `UMainGameUI`: binds `M_FactoryQuickAccessPanel` (BindWidgetOptional), initialises it with the training menu
  manager, and decides when it is wanted (`UpdateFactoryQuickAccessPanel`, called from `SetTrainingUIVisibility`
  and `OnHoverInfoWidget_HandleTrainingUI`).
- `Source/Tools/FactoryQuickAccess/place_factory_quick_access.py`: adds the panel to `MainGameUI_HUD` (canvas slot
  top-right at y 368, auto size, z 99) and sets its art. Run it headless; set `FACTORY_QUICK_ACCESS_SAVE=1` to
  save. It saves only when the HUD compiles with 0 errors.

## Tweaking

The art is set on the panel instance in `MainGameUI_HUD` (Details > Factory Quick Access): the plate
(`MI9_RTS_T_Sidebar_TrainingPanel_128x128_u_n`), the button states (`MI9_Theme02_T_Btn_SceneItem_*_32x32`), the
width, padding, button size and gap, and whether the panel shows with nothing selected. If an art
slot is empty, the panel loads the same instances by path. The HUD's training menu also uses them, so they are
always cooked.

## Testing

Use the offscreen HUD capture with `-UISnapshotNonTrainer`. In the units step it selects one player unit without a
training menu (on `Test_TrainingUI`, a truck that trains nothing, such as the metal vault), so the panel shows. The
trainer step should show the training menu without the panel:

```
UnrealEditor-Cmd.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/Test_TrainingUI -game -unattended -nosound -RenderOffscreen -windowed -ResX=1920 -ResY=1080 -UISnapshot -UISnapshotFinishTruckAnims -UISnapshotDelay=35 -UISnapshotNonTrainer
```

Add `-UISnapshotHoverAction` to check that the panel hides while an action button is hovered.

Every capture logs `UISNAPSHOT factory quick access panel visible 0/1`. On a map without player trucks, such as
`/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall`, it must say 0 with a soldier selected and with nothing
selected.
