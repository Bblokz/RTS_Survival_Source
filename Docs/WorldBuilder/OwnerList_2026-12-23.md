# Owner's list of 2026-12-23 (after playing the builder)

The request, word for word. Each line gets a state below it. States: open, written, built, tested.

> make sure the landscape sizes are shows as 504^2m etc
> Make sure that for selecting the landscape shader we show small textures of each layer that can be blend under neath the larger landscape preview; make this a scroll box because likely not all landscape shaders will eventually fit. (Scroll box for all landscape shaders that is; not for the layers those needs to neatly be layed out underneath their larger preview)
>
> for mirroring;  it should be a toggle on or of; if no option is set by the user auto open the mirror options.
> when on;  after each action auto mirror.
> also show with dotted lines the mirror lines on the map
>
> for the landscape ramp: allow setting two points  (first2 clicks) when the player clicks after setting them it ramps between the  set points. auto remove the points after ramping so the player can click again to place new points
>
> for the fill options in painting: add fille enclosed area;  it is a toggle and shows the bucket fill at the mouse;  when clicked we check if the area is enclosed by ramps and if so only paint that; otherwise it overflows till it finds enclosure or  the end of the map.  make sure there is a  hotkey for this toggle too.
>
> for placing objects:  < and > should rotate it also show that next to (not over) the preview.
>
> for the objects placement make an  extention  arrow on the right side of the dialog which when held with mouse allows  making it larger; so more objects can be show n in the list at the same time. also make an option to see all objects alphabetically.
>
> add marquee selection o object when the objects tab is open and the player holds  LMB and drags. also add multi delete and multi cut and multi paste and multi duplicate.
>
> for objects  when selected in object mode; add a gizmo  to move them along a selected axis of those.
>
> Under light add a  local fog panel: where we use our local admosphere squares as in the berlin map; the player can place those. make sure there are also settings per selected admosphere square to change its looks.
>
> I think a "Player / Second player / Enemy base" label on each start, with a button to swap them, would make this clearer on mission and co-op maps: like you suggested; add that.
>
> add a new units tab whith which the user can place owned buildings ,  Building exapnsions, weapon pits, barriers (and the trench system) tanks & armored cars + trucks, infantry & Team weapons, aircraft (airborne or started at ground) there need to be settings in that menu that determine who owns the placed units.
> placed units also need to be clikable opening a dialog where that can be changed (like sc2 editor)
> Important: remove the enemy objects list from the regular objects tab; those will now live in this new menu.
>
> add a decals & Doodads tab for those meshes in my game that do not have an assoiated blueprint but do live under content RTS_Survival somewhere (for now add just a few of those) and add all the different decals of the project there with categories.
>
> for the trigger editor; this should be its own large dialog that opens as a second editor screen. see the D:\UE5Projects\RTS_Survival\Source\Docs\WorldBuilder\StarCraft2TriggerEditor.md and start adding some of the trigger features we already can. also organize it in the same way the sc2 editor does.

## State

| # | Part | State |
|---|---|---|
| 1 | Sizes as 504² m | built; automatic builder test passes; checked on screen 2026-12-23 |
| 2 | Landscape picker with layer textures, scroll box | built; automatic builder test passes; checked on screen 2026-12-23 |
| 3 | Mirror toggle, auto mirror, dotted lines | built; automatic builder test passes; checked on screen 2026-12-23 |
| 4 | Ramp with two points | built; automatic builder test passes; checked on screen 2026-12-23 |
| 5 | Fill enclosed area, bucket at the mouse, hotkey | built; automatic builder test passes; checked on screen 2026-12-23 |
| 6 | Rotate with < and >, shown beside the preview | built; automatic builder test passes; checked on screen 2026-12-23 |
| 7 | Wider object list by dragging, alphabetical list | built; automatic builder test passes; checked on screen 2026-12-23 |
| 8 | Marquee; delete, cut, paste, duplicate many | built; automatic builder test passes; checked on screen 2026-12-23 |
| 9 | Move gizmo with axes | built; automatic builder test passes; checked on screen 2026-12-23 |
| 10 | Local fog under Light, settings per square | built; automatic builder test passes; checked on screen 2026-12-23 |
| 11 | Labels on starts, swap button | built; automatic builder test passes; checked on screen 2026-12-23 |
| 12 | Units tab, owners, click a unit for its dialog; enemy objects out of Objects | built; automatic builder test passes; checked on screen 2026-12-23; every entry has its picture |
| 13 | Decals and doodads tab | built; automatic builder test passes; checked on screen 2026-12-23; every entry has its picture |
| 14 | Trigger editor as its own screen, organised like StarCraft II | built; automatic builder test passes; checked on screen 2026-12-23 |
