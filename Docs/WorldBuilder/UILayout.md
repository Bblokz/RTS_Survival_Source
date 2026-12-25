# World builder: screen layout and buttons

The layout follows what players of the StarCraft 2 editor know: one row of picture buttons on top, a column on the left
with the minimap over the settings of the chosen tool, the map on the right and a status bar at the bottom. All pictures are
our own. Units are those of the 1920x1080 layout; at 1280x720 everything is drawn at 0.666. Mockups:
`Saved/WorldBuilder/ui_design/`.

Texts in **bold** are the exact texts on screen. Everything that needs new code is listed under "Needs new code"; that
list is from before the building began, so some of it exists by now.

## Rule: no text that explains the obvious (owner, 2026-12-23)

A panel or dialog has no sentences that say what its buttons do. A clear name and a tooltip are enough. Text is allowed for:
values and counts, names, problems, a question before something is lost, and the key hints of the status bar. Parts of this
document that still ask for a "note" are from before this rule. The two tutorials are the exception (`UI/WorldBuilderTutorial*.cpp`): change a chapter
when its tool changes.

## Regions

| Region | Position and size | Anchor | Compared with today |
|---|---|---|---|
| Toolbar | 0, 0, full width x 74 | top, stretched | same |
| Left column | 8, 78, 498 x 938 (`PanelSize(3, 140)`) | top left | same frame |
| Map | everything else | | |
| Status bar | 0, 1048, full width x 32 | bottom, stretched | replaces the floating line of key hints |
| Message plate | centre at 62 % of the width, bottom edge 44 above the bottom of the screen, size of its text | bottom | the green or red line that used to sit over the hints, now on its own and only while there is a message (5 s) |
| Dialogs | centre of the screen, screen shaded behind them | fill | same |

The status bar covers 61,000 square units; the line of hints it replaces covers up to about 29,000. That is 1.6 % of the
screen more. It buys a fixed place at the edge for point, tool and count, and no box over the map any more.

The status bar must take the mouse like the toolbar does: add it to `GetIsMouseOverPanel()`, or a click on it shapes the
ground behind it.

**No menu bar.** Every function has a button or a key, so a menu would only repeat them. It would take 28 more units from
the map, it needs popups that the steel skin does not have, and a full-screen game has no window that a menu bar belongs to.

## Toolbar

- Frame: the band of today. Padding left and right 34 instead of 24, so the first button stays clear of the slanted end;
  top 10, bottom 12.
- Button: 52 x 52, picture 48 x 48 in its middle (32 x 32 pixels at 720p). 2 between buttons of a group, 16 between
  groups with a line of `DividerColour`, 2 wide and 36 high, in the middle of the gap.
- The buttons carry no text. The tooltip starts with the name, so it must be readable: do not use `SetToolTipText`, whose text
  is small. Give the button a tooltip widget (`SetToolTip`): a `RoundedBrush` plate, opaque, padding 12 and 7, Roboto `SmallSize`,
  bright.
- Build the row once. After that change only visibility, enabled state and look. Today `RefreshToolbar` makes every button
  anew on each change of the map, which would close an open tooltip.

| # | Group | Button | Picture | x | Tooltip | Key | Enabled when | Shown on |
|---|---|---|---|---|---|---|---|---|
| 1 | File | New | `T_WB_New` | 34 | **New map (Ctrl + N)** | Ctrl + N | always | all |
| 2 | | Open | `T_WB_Open` | 88 | **Open a map (Ctrl + O)** | Ctrl + O | always | all |
| 3 | | Save | `T_WB_Save` | 142 | **Save the map (Ctrl + S)** | Ctrl + S | always | all |
| 4 | Edit | Undo | `T_WB_Undo` | 210 | **Undo (Ctrl + Z)** | Ctrl + Z | `GetCanUndo()` | all |
| 5 | | Redo | `T_WB_Redo` | 264 | **Redo (Ctrl + Y)** | Ctrl + Y, Ctrl + Shift + Z | `GetCanRedo()` | all |
| 6 | Selection | Copy | `T_WB_Copy` | 332 | **Copy the selected objects (Ctrl + D)** | Ctrl + D: the copy appears beside them at once | `GetSelection()` is not empty | all |
| 7 | | Delete | `T_WB_Delete` | 386 | **Delete what is selected (Del)** | Del | on the Enemy tool `GetMission().GetSelectedKey()` is a force; otherwise `GetSelection()` is not empty or `GetSelectedStart()` is a start | all |
| 7b | | Mirroring | `T_WB_Mirror` | 440 | **Mirroring (M): while it is on, every change is copied onto the other sides** | M | always; active while it is on | all |
| 7c | | View | `T_WB_View` | 494 | **View (V): Pathing, grid and layers**; opens the panel described under *View panel* | V | always; active while the panel is open | all |
| 8 | Map tools | Terrain | `T_WB_Terrain` | 454 | **Terrain (1): shape the ground** | 1 | always | all |
| 9 | | Paint | `T_WB_Paint` | 508 | **Paint (2): Paint the landscape** | 2 | always | all |
| 10 | | Objects | `T_WB_Objects` | 562 | **Objects (3): place and change objects** | 3 | always | all |
| 10c | | Units | `T_WB_Units` | | **Units (4): buildings, defences, vehicles, infantry and aircraft with an owner** | 4 | always | all |
| 10d | | Decals and doodads | `T_WB_Doodads` | | **Decals and doodads (5): marks on the ground and props that only look nice** | 5 | always | all |
| 10b | | Roads | `T_WB_Roads` | 616 | **Roads (6): lay streets and paths** | 6 | always | all |
| 11 | | Starts | `T_WB_Starts` | 670 | **Starts (7): place the start positions** | 7 | always | all |
| 12 | | Light | `T_WB_Light` | 724 | **Light and Fog (8)** | 8 | always | all |
| 13 | | Map | `T_WB_Map` | 778 | **Map settings (9): name, kind, landscape and player settings** | 9 | always | all |
| 13b | Enemy tools | Points | `T_WB_Points` | 846 | **Points (0): named places and regions, for forces and objectives** | 0 | always | mission, co-op |
| 14 | | Enemy | `T_WB_Enemy` | 900 | **Forces (-): guards, patrols, attack waves, air drops and units of the player** | - | always | mission, co-op |
| 15 | | Objectives | `T_WB_Objectives` | 954 | **Objectives (O): what the player must do to win** | O | always | mission, co-op |
| 16 | | Enemy AI | `T_WB_EnemyAI` | 1008 | **Enemy AI (I): how the enemy base plays** | I | always | mission, co-op |
| 16b | | Triggers | `T_WB_Triggers` | 1062 | **Triggers (T): messages, attacks and more when something happens**; opens the trigger screen | T | always | mission, co-op |
| 16c | | Films | `T_WB_Intro` | 1116 | **Films (=): Make the intro, and films that triggers play** | = | always | mission, co-op |
| | | map name | | 1170 to 1694, centred | | | | all |
| 17 | Test | Check | `T_WB_Check` | 1712 | **Check the map for problems** | none | always | all |
| 18 | | Play | `T_WB_Play` | 1766 | **Save and play the map**; co-op: **Save the map. Two players start it from the co-op lobby** | none | always | all |
| 19 | Leave | Exit | `T_WB_Exit` | 1834 | **Back to the main menu** | none | always | all |

- **Check** has a badge on its corner, on the trigger screen too: `T_WB_BadgeCritical` when a match cannot begin, `T_WB_BadgeError` for any other problem, none when
  the list is empty. `UW_WorldBuilder::TickCheck` looks again 0.7 s after the last change, not while the mouse is held, and rests longer after a slow check.
- **Tutorial** `T_WB_Tutorial` stands after Play. It opens on the chapter of the present tool. The trigger screen has its own button for its own tutorial.
- From 8 on, every x is larger than in the table: Mirroring, View, Units and Doodads take 54 each.
- The order of 8 to 16c is that of `WorldBuilderTools::Get`, and the number keys follow it from 1 to 0 (owner, 2026-12-23); objectives, enemy AI and triggers have a letter. And the enemy group is the
  last one: when it disappears, no other button moves.
- **Active**: tools only, `GetSettings().Tool` is the tool of the button. The other buttons never stay pressed. Play loses its
  permanent red.
- Map name: `StatusSize` bold, ` *` behind it while there are unsaved changes, ellipsis when it does not fit.

### Look of a picture button

The steel button of the lobbies cannot be used: its corners are 34 wide, so at 52 they overlap. Use rounded brushes like
`MakeTile` does. Only the frame and the tint change, never the picture.

| State | Fill | Rim | Picture tint |
|---|---|---|---|
| Normal, toolbar | none | none | 0.92 grey |
| Normal, in the column | `PlainFill` | `PlainRim` | 0.92 grey |
| Hovered | 0.06, 0.065, 0.07, 0.95 | 0.7, 0.7, 0.65 | white |
| Pressed | `PlainFill` | 0.7, 0.7, 0.65 | 0.75 grey |
| Active | 0.045, 0.038, 0.022, 0.95 | 1, 0.72, 0.1 (2 wide) | white |
| Active and hovered | 0.09, 0.078, 0.045, 0.95 | 1, 0.72, 0.1 (2 wide) | white |
| Disabled | none | none | 0.45 grey, opacity 0.35 |

(Values are linear, as in the code.) `RoundedBrush` draws a rim of 1; the active one needs 2, because 1 is under a pixel at
720p. The dark red of `ConfirmButton` is not used behind pictures: enemy and target are red themselves and sink into it.

### Keys

| Key | What it does |
|---|---|
| 1 to 9, 0, -, O, I, T, = | the tools, see the table above |
| Hold **R** | what is selected turns to the mouse; Shift: steps of 15 degrees |
| Hold **S** | it grows and shrinks with the mouse |
| Hold **G** | it follows the mouse |
| R, F while placing, or on a force, fog or lamp | turn in steps of 15 degrees |
| , and . | turn the selection in steps |
| [ and ] | smaller and larger |
| Page up, Page down | lift and sink |
| W, A, S, D and the arrows | move the camera; S does not while it scales |
| Ctrl + N, O, S, Z, Y, X, C, V, D | as everywhere; Ctrl + V pastes at the mouse |
| V | open or close the view panel |
| P, L, N | pathing, grid lines, snap to the grid: on and off |
| Hold **Alt** | place and move freely while snapping is on |
| F1 to F4, with Ctrl | move to a camera view of this map; Ctrl saves the present one |
| Tab | hide the column |
| Esc or the right mouse button | while a handle, a held key or a row is busy: puts everything back |

The keys of enemy tools do nothing on a skirmish map.

## View panel

Top right, 8 from the edge and 78 from the top, 388 x 498 (`PanelSize(2, 60)`); while the window of a unit is open it stands
left of that. Checks **Pathing**, **Grid**, **Snap to grid**, one row with the sizes 1, 2, 5, 10 and 20 m, heading **Layers** and
a check per layer in two columns. The keys are in the tooltips. Code: `UI/W_WorldBuilder_View.cpp`.

## Left column

Frame, title band and note on the right of the band stay (**Objects**, `361 / 6,000`). The body is 430 wide (42 to 472) and
runs from y 158 to 982. With a scroll bar 412 are left; the rows below are 408 wide, so nothing moves when the bar appears.

### Overview, the same for every tool (y 158 to 358, does not scroll)

| Part | Position | Content |
|---|---|---|
| Minimap | 42, 158, 200 x 200 | `UWorldBuilderMinimap` inside a rim of `PlainRim`, in a size box: it has no size of its own. A click or drag moves the camera |
| Kind | 256, 158 | picture `T_WB_KindSkirmish`, `T_WB_KindCoop` or `T_WB_KindMission`, 40 x 40, beside it **Skirmish**, **Co-op** or **Mission**, `ValueSize` bold |
| Facts | 256, 206, 216 wide | three lines, `SmallSize`, muted: name of the landscape, **756² m**, **Starts: 2**, or **Starts: 1, needs 2** in the warning colour while there are too few. Needed is `GetMinStarts()`, but 2 on a mission with `GetHasEnemyBase()`: `GetMinStarts()` says 1 there and only the map check knows better |
| Selection | 256, 300 | **Selection** muted, below it the value in bright: **None**, the name of the one selected object, **12 objects**, **Start 2**, **Guard 1**; ellipsis |

Make the overview once, above `M_PanelBody` and not in it: `RefreshPanel` empties that box, and the minimap spawns a capture camera
each time it is made and destroys it when it goes. Afterwards only set its texts.

The tool's own part is a scroll box from y 368 to 982 (614 high). To give back the height that the minimap takes, the tool
buttons became picture tiles in one row and the object categories fold away.

Two sizes of buttons with pictures:
- **Tool tile**: picture 48, name below in Roboto 12, height 82. Width from the row: six of 66 with 2.4 between them, or four of 98 with 5.
- **Picture and text**: `MakeButton` with a picture of 28 left of its text, height 44.

### Terrain (**Terrain**)
1. Eight tool tiles in two rows of four: **Raise** `T_WB_Raise`, **Lower** `T_WB_Lower`, **Smooth** `T_WB_Smooth`, **Flatten** `T_WB_Flatten`,
   **Roughen** `T_WB_Roughen`, **Ramp** `T_WB_Ramp`, **Cliff up** `T_WB_CliffUp`, **Cliff down** `T_WB_CliffDown`. Active: `SculptMode`. The cliffs have a slider for their height (2 to 15 m) and no strength or soft edge. The notes of Ramp and Flatten stay. The ramp takes two clicks for its ends and a third one that lays it.
2. Heading **Brush**, sliders **Brush size**, **Strength**, **Soft edge**, then two picture and text buttons **Round**
   `T_WB_RoundBrush` and **Square** `T_WB_SquareBrush`. Active: `Shape`. The outline on the ground has the same shape.
3. Heading **Whole map**: **Flatten the map** `T_WB_FlattenAll`; below it **Mirroring on** or **Mirroring off** `T_WB_Mirror` and
   **Mirror options** `T_WB_MirrorOptions`, which opens the dialog, with a note that says what the button does now.

### Paint (**Paint the ground**)
1. The ground tiles, five in a row: picture 64, tile 77 wide, name of two lines.
2. Heading **Paint with**: **Brush** or **Fill area (K)** `T_WB_Fill`. The brush has the sliders of Terrain, with **Round** and
   **Square**; the bucket has a note and the slider **Stops at slopes steeper than**, and its picture follows the mouse.
3. Heading **Whole map**: **Fill the map** `T_WB_Fill`, **Paint slopes** `T_WB_Slopes`, slider **Slopes steeper than**.

### Objects, Units, Decals and doodads (`361 / 6,000`)
The three share one panel (`UI/W_WorldBuilder_Objects.cpp`); each has its own categories and remembers the open one.
- Arrow **>>** at the right edge of the column: hold and drag to widen it by whole rivet gaps of 110, up to nine. The other
  tools have the usual width.
- **All, A to Z** on top of the list of categories shows everything of the panel, sorted by name.
- Below the row of picture buttons of a selection: **Cut**, **Copy**, **Paste**, **Duplicate**, **Delete**. Paste also shows without a selection
  once something was copied; it pastes in the middle of the view.
- Units start with **New units belong to** and a button for each owner, and **Starts in the air** for aircraft.
- With units selected a window stands at the top right (388 wide): **Belongs to**, **Starts in the air**, turn, duplicate, delete.
- On the map: the gizmo on a selection (`Editor/WorldBuilderGizmo`). Arrows move, arcs turn, blocks stretch one side and the
  white block in the middle scales everything. One prop has all of them; units and a group of things turn only around the
  upright axis. The start positions have the same gizmo, without height. **Reset shape** takes the tilt, stretch and lift away.
- Holding the left mouse button while placing makes a row along the line of the mouse (`Editor/WorldBuilderRow`): walls, fences
  and other long things join end to end, turn with the line and lean with the slope; other things keep their distance. Shift
  makes a straight row. A row that begins at the free end of a wall of the same kind goes on from there.
- On the map as well: the marquee, and the keys **<** and **>** left and right of the object at the mouse.

1. With a selection: one row of seven picture buttons of 54 x 54 (picture 48) with tooltips: **Turn left** `T_WB_TurnLeft`,
   **Turn right** `T_WB_TurnRight`, **Bigger** `T_WB_Bigger`, **Smaller** `T_WB_Smaller`, **Lift** `T_WB_Lift`, **Sink**
   `T_WB_Sink`, **Deselect** `T_WB_Deselect`. Copy and Delete are in the toolbar. Tooltips with keys: **Turn left (F: small step)**,
   **Turn right (R: small step)**, **Bigger (])**, **Smaller ([)**, **Lift (Page up: small step)**, **Sink (Page
   down: small step)**, **Deselect (Esc)**. The buttons turn by 45 degrees, scale by 1.25 and lift by 25 cm; the keys by 15 degrees, 1.1
   and 10 cm.
2. While placing: heading **Placing: Fir**, then the checks and sliders of today.
3. Category field, 408 x 38, look of the lobby's dropdown (`Skin.Combo`): **Category: Trees**. A click opens the list of
   categories below it inside the column, three in a row as today; picking one closes it. No popup is needed. Whether the list is open must
   be part of `MakePanelKey()`, or the panel does not rebuild. **Enemy** is only in the list on mission and co-op maps.
4. The object tiles, four in a row, as today.

### Starts (**Start positions**, `2 / 4`)
1. No note. On the map the chosen start has the gizmo.
2. The starts in their colours, by name: **Player**, **Second player**, **Enemy base**, or **Start 1** on a skirmish map. The same names
   stand over them on the map.
3. With a selected start: heading **Selected: Enemy base** and picture buttons **Turn left**, **Turn right**.
4. Heading **Swap places** with a button for each pair, such as **Player / Enemy base**. The placed units of two players
   stay with the base where they stand; units of the enemy stay the enemy's.

### Light (**Light and Fog**)
Four sections that fold: **Sun and fog**, **Lights**, **Light Function (fake clouds)**, **Local fog**.

**Local fog** has its count in the heading (`3 / 40`): **Place fog** `T_WB_LocalFog` and six
ready-made looks, which count for the selected square or the next one. With a square selected: **Copy**, **Delete**, ten
colours, and sliders for density, gaps, size of the clouds, soft edge, height, brightness, glow, wind, wind direction, length,
width and direction. On the map: dashed frames; the selected one is yellow and thick, with rings on the corners and an arrow
for the wind.

### Map settings (**Map settings**)
1. **Name**, **Description** as today.
2. Heading **Kind of map**, three tiles of 132 x 82 in one row, picture 48: **Skirmish** `T_WB_KindSkirmish`, **Co-op**
   `T_WB_KindCoop`, **Mission** `T_WB_KindMission`. Same order as in the new map dialog. Below it the notes of today.
3. Heading **Landscape**, cards in two columns: picture 188, name, and below it the textures of all layers, five in a row, with
   their names as tooltips. The new map dialog has the same cards with pictures of 212, in a scroll box. Then the note of today. The size is in the overview now.

### Enemy (**Forces**, `4 / 40`; the tool was called Enemy until M5.14)
1. Four tool tiles of 98: **Guard** `T_WB_Guard`, **Patrol** `T_WB_Patrol`, **Attack wave** `T_WB_AttackWave`, **Air drop**
   `T_WB_AirDrop`. Active: `GetClick()` is `PlaceGroup` and `GetPlacedType()` is the tile's type. Notes as today.
2. The selected force: heading, note, route button, timing as today. Every kind of unit on one line instead of two:
   **2 x T-34/85**, and at the right end two buttons of 40 x 34 with the frame of a
   picture button, **-** and **+** in Roboto bold 14 (tooltips **One less**, **One more**).
   Then **Click a unit to add it.** and the unit tiles.
3. **Delete this force** stays at the end; the toolbar's Delete does the same (or removes the selected route point first).
4. **On this map**: the list of forces, each line with the 28 picture of its type.

### Objectives (**Objectives**, `1 / 10`)
The list, then for the chosen objective: **Title** (one line), **Description** (several lines), **What to do** with a button for each kind (the
tooltip explains it), what that kind needs, the check **Bonus objective** and **Remove this objective**. For **Decided by a trigger** there are no
text boxes, because the trigger sets them: **Trigger** lists its trigger and those that have no objective, with **New trigger** or **Open the
trigger**.

### Map settings of a mission or co-op map
Above the settings of the players: **Match** with the check **No unit limit**.

### Roads (**Roads**)
The number of roads on the band (`3 / 60`), six tiles with a picture of each kind (`T_WB_Road<Kind>`, cut from the road
textures by `wb_road_tiles.py`) and the slider **Width**. With a road selected: **Level the ground** `T_WB_LevelRoad` and
**Delete road**. On the map: rings on the points of the selected road, yellow on the selected one, and a line to the mouse
while the next click makes the road longer.

### Enemy AI (**Enemy AI**)
As today, with the text buttons. The check **The enemy builds a base** is on missions only, as today.

### Triggers (**Triggers**)
The tool opens the trigger screen, see "Trigger screen" below. While a place is picked on the map, the column says what to click.

### Films (**Films**)
One line per film, the intro first: **Enemy reinforcements · 3 shots · 12 s**. A click opens it: its shots with captions and lengths, **Add a shot from this view**
and **Play**. Below the films **New film**. Then the selected shot: caption, length, **Start with this view** and **End with this view**, **Go to the start** and
**Go to the end**, **Play this shot**, **Move it up** and **Remove this shot**. On the map, for the shots of the open film: a large ring where a shot starts, a line to a
small ring where it ends, and a short line towards the side where the camera stands; yellow for the selected shot, grey for the others. While shots are shown,
everything but the caption is off the screen.

## Status bar

Fill `PlainFill`, a line of `DividerColour` on top, Roboto 14, text 7 below the top. Fields from left to right, with a divider
between them. Ellipsis in every field.

| Field | x | Width | Text |
|---|---|---|---|
| Point | 16 | 200 | **Position: 123, -45 m**; **Position: none** when the mouse is not on the ground |
| Tool | 232 | 180 | **Tool: Objects** |
| Count | 428 | 230 | **Objects: 361 / 6,000**; with the enemy tools **Forces: 4 / 40** |
| Placing | 674 | 230 | **Placing: Fir**, **Placing: Patrol**, or **Placing: nothing** |
| Key hints | 920 | rest | the hints of today, `GetHintText()`, aligned right; the shortest useful form, the longest is 777 wide |

Without the Point field the others move 216 to the left.

## Kinds of map

What the code uses, by kind:

| | Skirmish | Mission | Co-op |
|---|---|---|---|
| Terrain, Paint, Objects, Light, Map | yes | yes | yes |
| Starts needed (`GetMinStarts`) | 2 | 1; 2 with an enemy base | 3 |
| Enemy forces | ignored | yes | yes |
| Objectives | ignored | at least 1 | optional: without them the enemy base must fall |
| Enemy AI | ignored, the lobby decides | yes, base can be off | yes, base is always there |
| Category **Enemy** in Objects | hidden, such buildings do not appear in a match | yes | yes |
| **Mirror the map** | yes | yes, starts and forces off at first | the same as a mission |
| Play | opens the skirmish lobby | opens the skirmish lobby | only saves and shows a message |

So hidden on **skirmish**: Points, Enemy, Objectives, Enemy AI, Triggers, Intro and the category Enemy. That is already how `WorldBuilderTools::Get` and
the palette work. Mission and co-op show the same tools, only Intro is for missions alone; their differences are inside the panels.

**Mirror** is on every kind of map since the dialog lets the player choose what it copies (owner, 2026-12-22). On mission and co-op
maps it leaves the starts and enemy forces alone until the player ticks them. An objective loses the targets that mirroring removes.

### Changing the kind of a map
1. Nothing is deleted. Forces, objectives, enemy AI settings and enemy buildings stay in the file and work again after changing
   back. The map check already says so on a skirmish map.
2. From mission or co-op to skirmish, when the map has any forces, objectives or enemy buildings, ask first:
   - Title **Change to a skirmish map?**
   - Text **This map has {0} enemy forces, {1} objectives and {2} enemy buildings. A skirmish map does not use them. They stay in
     the file and work again when you change the kind back.**
   - Buttons **Change the kind** and **Cancel**
3. All other changes happen at once. When starts are missing afterwards, show a message: **This kind of map needs {0} starts. Place
   them with Starts.** Nothing is placed by itself.
4. The buttons of the toolbar appear and disappear at once. The Map tool is on every kind of map, so the open tool stays valid.
5. After a change to skirmish a chosen enemy building must be put down (`PlaceId`, done in `SetMapType`) and the palette must leave
   the category Enemy (`M_Category`, in the widget).
6. Changing the kind is not an undo step today. With the question of point 2 that is acceptable.

## New map dialog

The two steps are already in the code (`BuildMapTypeDialog`, `BuildNewMapDialog`). This is how they should look. Both steps use
`PanelSize(5, 66)` = 718 x 531, so the frame does not jump. Its body is 417 high; step 1 needs about 406, step 2 about 413
(calculated, not measured). If a row touches the frame, give both steps `PanelSize(5, 72)`, 33 higher. Before step 1 the question **Save your changes?** comes as today.

**Step 1**, title **New map**
- Heading **What kind of map do you want to make?**
- Three rows of 650 x 100, 8 apart. The whole row is the button: at the left a round mark (the chosen one filled in the active
  gold), a picture of 80, then the name in `StatusSize` bold and one line or two of explanation in `SmallSize`, muted. The chosen row has the active
  rim. The chosen kind is that of the open map; skirmish for the first map.

| Row | Picture | Name | Explanation |
|---|---|---|---|
| 1 | `T_WB_KindSkirmish` | **Skirmish** | **One player against AI commanders. Every side builds its own base.** |
| 2 | `T_WB_KindCoop` | **Co-op** | **Two players together against an enemy base. You decide how the enemy AI behaves.** |
| 3 | `T_WB_KindMission` | **Mission** | **One player against enemy forces that you place, with your own objectives.** |

- Buttons **Back** (disabled), **Next** (confirm look), **Cancel**. A click on a row only chooses.

**Step 2**, title **New skirmish map**, **New co-op map** or **New mission map**
- **Name** with its field, **Size** with three buttons (**Small, 504 m**, **Medium, 756 m**, **Large, 1008 m**), **Landscape** with the
  five tiles in one row: picture 110, 10 between the tiles, room for one line of text (24) instead of three. In two rows, as today, they push the buttons over the frame.
- Buttons **Back**, **Create map** (confirm look), **Cancel**. Back keeps everything that was filled in.

Esc closes either step.

## Trigger screen
A second screen over the whole builder, ordered as the trigger editor of StarCraft II. The map stays loaded behind it. Opened with the
button Triggers or the key T, closed with Esc, T or its last button. Code: `UI/W_WorldBuilderTriggers*.cpp`, one widget.

| Part | x | y | w | h | What |
|---|---|---|---|---|---|
| Bar | 0 | 0 | 1920 | 74 | one row of picture buttons, tooltip with key, title on the right |
| **Triggers** | 8 | 78 | 388 | 998 | search, then folders with their triggers; grey = off, a mark = a problem of the map check; below them **Variables** with their start values and a + |
| Content | 396 | 78 | 1048 | 509 | the chosen trigger as a tree: **Events**, **Conditions**, **Actions**, each line a sentence |
| Detail | 396 | 587 | 1048 | 487 | the values of the chosen line, trigger, folder or variable; what a line does is the tooltip of its title |
| **Problems** | 1444 | 78 | 388 | 998 | every error and advice of the map check about triggers, errors first: the name of the trigger and what is missing. A click chooses the trigger and its line. **No problems** when there are none |

The trigger of an objective has another content (`W_WorldBuilderTriggers_Objective.cpp`): its objective, **Objective starts when**, and below that
three columns: **Complete Objective**, **Fail Objective**, **On Objective Start**. The first two begin with the fixed line **Objective is active**. The
lines of the columns wrap. The keys for new lines add to the part of the chosen line. Its icon in the list is that of the objectives.

A line that gives values, such as an event about an attack or an action that creates units, has a button with their number. It folds them out below
the line: icon, name, type and how often each is used; units green, places yellow. With such a value under the mouse the actions that use it are marked.
Beside the fields of an action stands the box **From the event**: what fits the action, each with **Use**. A question mark beside an action
says that a value is unknown after one of the events, so that the action may be skipped; **If unknown** gives it something else to use.

Triggers and folders of the list can be dragged into a folder and to another place. **Variables** below them have a type: number, yes or no, text,
point, unit, timer. The detail of a trigger has **Maximum number of runs**; off means every time.

**Wait until** and the four kinds of **Repeat** are trees like the If. The sign beside a number opens the ways to calculate it. In the search for new
lines the tab **Regions** has every event and condition about a region. On the map the names of the triggers stand smaller and in another colour under the regions and
points that they use, unless **Trigger names** in the view settings is off.

An If/Then/Else is an indented tree: the If with its conditions, **Then**, **Else**; an empty part shows **Add a condition** or **Add an action**. A new
line goes below the chosen one; with If chosen a condition goes into it and an action behind it, with Then or Else chosen into that part. Cut, copy, move
and delete take a whole If with everything in it. Moving a line steps into and out of an If. Below a text is **Insert a variable**.

Every time has a slider and two boxes, minutes and seconds (to 99 : 59), every amount a slider and one box: `WorldBuilderNumberRow`,
also used by the panels Forces, Objectives and Enemy AI. A typed value counts after Enter or a click elsewhere; Esc or a wrong text
brings the old one back. The slider may end earlier than what can be typed (`FWorldBuilderFieldInfo::SliderMax`, `SliderMin` for numbers below zero). While the player
types in a box, the panel of the tool is not built again (`GetIsTyping`).

Units are chosen with buttons for their kind beside the search (**All**, **Tanks**, **Armoured cars**, **Infantry**, **Team
weapons**, **Aircraft**), only for kinds that the list has: `WorldBuilderUnitFilters`, also above the units of a force.

Values in a sentence can be clicked and open their picker. Pickers and the list of new events, conditions and actions are a dialog
over the screen, with a search, categories, and Up, Down, Enter and Esc. A value that is a place or thing on the map can also be
picked **on the map**: the screen steps aside and comes back after the click. The right mouse button opens a menu with the commands.

The search finds a trigger by its name, comment, objective and by the words of its lines, so also by the regions, forces and variables in them. While it
is on, folders without a hit are away and the others open. The buttons under **Triggers that use it** (region, point, force, objective) and **Used by**
(variable) open a trigger with the list cut down to the users of that thing: a line **Uses: ...** with an x stands on top. Esc or an x shows all
again; the next Esc closes the screen. New triggers, folders, variables and templates empty the search, so that they can be seen; a
pasted trigger only when the search would hide it. After deleting a trigger the next one of the short list is chosen.

After a match from the builder the right panel has two buttons, **Problems** and **Last match**, and opens once on the second: time, trigger and what
happened; for a trigger that did not run the condition that was false. The names are those of the match. A click chooses the trigger if it is still there, and the condition if it is still the same. The menu
of the right mouse button and the detail of a trigger have **Play, starting with this trigger** (mission maps).

The bar ends with save, check, test and close; test is the same command as on the toolbar of the map (`UW_WorldBuilder::TestPlay`).

| Keys | |
|---|---|
| Ctrl + T, Ctrl + G, Ctrl + / | new trigger, new folder, write a comment |
| Ctrl + E, Ctrl + K, Ctrl + R, Ctrl + B | new event, condition, action, variable |
| Ctrl + X, C, V, Del, F2 | cut, copy, paste, delete, rename |
| Ctrl + I, Ctrl + Shift + I | on or off; on or off at the start of the match |
| Ctrl + Up, Ctrl + Down | move the chosen line, trigger, folder or variable |
| Ctrl + Z, Ctrl + Y, Ctrl + S | undo, redo, save |

## Pictures

`Source/Tools/WorldBuilder/EditorIcons/Icons/T_WB_<Name>.png`, 128 x 128, transparent; made by the scripts beside it, see the
README there.

**Import them with mips.** `wb_import_icons.py` sets `TMGS_NO_MIPMAPS`. A picture of 128 that is drawn at 48 or 32 without mips
skips pixels and gets ragged edges. Use `TMGS_SIMPLE_AVERAGE` for these; 128 is a power of two, so nothing else changes. Keep
`TEXTUREGROUP_UI` and `never_stream`. The script reads `Saved/WorldBuilder/icons`; point it at the folder above for these.

None of the names is used by a picture of the catalogue today. Put them in their own folder all the same, for example
`/Game/RTS_Survival/WorldBuilder/EditorIcons`, so that a new object called `ramp` cannot overwrite one.

| Used in | Names |
|---|---|
| Toolbar (19) | New, Open, Save, Undo, Redo, Copy, Delete, Terrain, Paint, Objects, Starts, Light, Map, Enemy, Objectives, EnemyAI, Check, Play, Exit |
| Terrain and Paint (12) | Raise, Lower, Smooth, Flatten, Roughen, Ramp, RoundBrush, SquareBrush, FlattenAll, Mirror, Fill, Slopes |
| Selected objects (7) | TurnLeft, TurnRight, Bigger, Smaller, Lift, Sink, Deselect |
| Forces (5) | Guard, Patrol, AttackWave, AirDrop, PlayerUnits (its button stands below the other four) |
| Light (1) | LocalFog |
| Kind of map (3) | KindSkirmish, KindCoop, KindMission |
| Check and tutorial (3) | BadgeCritical, BadgeError, Tutorial |
| Trigger screen (18, and some of the toolbar) | TriggerNew, TriggerFolder, TriggerComment, TriggerEvent, TriggerCondition, TriggerAction, TriggerTemplates, TriggerCut, TriggerPaste, TriggerEnable, TriggerUp, TriggerDown, TriggerVariable; in the lists TriggerBranch, TriggerTime, TriggerUnits, TriggerResources, TriggerMessage |

## Needs new code

The functions behind the buttons all exist. New are the parts of the screen.

### Needed for this layout

| What | Size |
|---|---|
| Picture button and tool tile: states, 2 wide rim, tint, built once and then updated | medium |
| Tooltip widget | small |
| Overview: minimap placed, kind, facts, name of the selection | small |
| Status bar with Tool, Count and Placing; `GetIsMouseOverPanel()`; message plate | small |
| Point under the mouse. The controller has it every frame (`ReadPointer`, private); the widget needs a way to ask for it | small |
| Picture beside the text of a steel button | small |
| `MakeTile` with a name of one or two lines; its 48 for three lines is fixed now | small |
| Category list that folds | small |
| Units on one line with - and + | small |
| New map dialog: rows as picture buttons, Back in step 1, a title for each kind, five landscapes in one row | small |
| Texts by kind of map: starts note, objectives note, message for missing starts | small |
| Question before changing to skirmish, a dialog like `AskDelete` | small |
| Reset `PlaceId` and `M_Category` when the kind hides them | small |
| `wb_import_icons.py`: other source and target folder, mips | small |

### Extra, the layout works without them

| What | Size | Remark |
|---|---|---|
| Search in the object palette | small to medium | Right half of the category row: category 206 wide, field **Search** 196 wide. Matches the names of all categories. Rebuild only the tiles while typing, or the field loses the keyboard |
| Large picture of the chosen object | small | The picture of the tile at 160 |
| 3D preview of the chosen object | large | The object already hangs at the mouse while placing |
| List of placed objects | medium | 6,000 lines need `UListView`. A click on the map does the same |
| Menu bar | medium | Not recommended, see "Regions" |
