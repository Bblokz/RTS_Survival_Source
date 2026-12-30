# Unit descriptions

One panel, `UW_UnitDescriptionPanel` (`GameUI/UnitDescription/`), describes units in three places:

| Where | Widget Blueprint | Bound C++ class |
|---|---|---|
| Hover over a training option | `BP_W_TrainingDescription` | `UW_TrainingDescription` |
| Hover over a building expansion | `W_BP_BXP_Description` | `UW_BxpDescription` |
| Hover over the info button of the selected unit | `BP_W_UnitDescription_Horizontal` | `UW_SelectedUnitDescription` |

The widgets find it by name (`DescriptionPanel`, and `TacticalIconRows` for the tactical icons under the title). When the panel
has something to show, the old text block is hidden. A unit without data keeps its old text; `-LogCmds="LogRTSUnitDescription
Verbose"` names those units and their class. All training and expansion descriptions are 640 wide and grow upward.

**Training description.** It slides out from under the left edge of the training menu while an option is hovered, and stands
just above the command card, so abilities, weapons and behaviours stay visible. For a locked option it stands left of the
requirement panel. `UW_TrainingDescription::PlaceBesideTrainingMenu` places it when the HUD starts and takes the positions
from the training menu, the requirement panel and the command card; its place in `MainGameUI_HUD` has no effect.
Slide times and distance: `FSideDescriptionSlide` (0.2 s in, 0.12 s out, 70 units). Clicks go through it.

**Expansion description.** It still takes the place of the command card: beside the training menu it would cover the list of
expansions the player is choosing from.

The info button panel has the same content in its left column and the resistance and armor tables in its right one; it
stands left of the training menu.

## What it shows

1. Tactical icons with their text (same source as the info panel: `DA_TacticalIconCatalog`, by picture).
2. Weapon block with a teal frame: weapon name, damage, penetration and fire rate as ten dots, and the icons of all weapons.
   The lit icon belongs to the shown name and dots.
3. Health, armor and speed as ten dots, and the special abilities with their names.
4. Lines with an icon for everything else. Energy and room for expansions come from the unit tables; the rest is hand-written.

With more than one weapon the block shows the next one every 4 seconds (`FUnitDescriptionWeaponCycle::SwitchIntervalSeconds`)
with a fade of 0.12 seconds (`FadeSeconds`), on the real clock, so a low frame rate does not stretch it. A hover always starts
at the main weapon.

Aircraft bombs count as a weapon; their fire rate is what the bay drops per minute, rearming included.

Trucks show no health, armor or speed. Trench weapons, obstacles and the field trench have no health row either, and expansions
never list armor and speed.

## The dots

| Row | Scale |
|---|---|
| Damage, penetration | the formula of the variant menu (`UnitVariantStatComparison`) |
| Fire rate | logarithmic, 1.5 to 600 rounds per minute, reload and pauses included |
| Health | logarithmic, 100 to 4500 (one soldier for a squad) |
| Armor | logarithmic, thickest front plate, 10 to 250 mm; none = no dots |
| Speed | linear, 5 to 70 km/h |

## Where the data comes from

`DA_UnitDescriptions` (`UUnitDescriptionCatalog`) is generated. Do not edit it by hand.

- **Measured stats.** Blueprints change weapon values after spawning, so the stats are read from spawned units:
  `-UnitDescriptionBake=<file.json>` spawns every class of the async spawner, every variant and the trench weapons, and writes
  their weapons, health, armor, speed and abilities.
- **Balance changes.** The panel multiplies the measured damage, penetration and fire rate by how far the player's weapon table
  has moved since the measurement. Table changes and research show at once. Measure again after changing a unit's Blueprint, its
  health or armor, or its weapons, and for a new unit.
- **Text.** `Source/Tools/UnitDescriptions/unit_description_notes.py` (effect lines, which abilities are ordinary orders) and
  `weapon_names.py`.

### Rules for the lines

- One fact per line, at most six or seven words, with the number where there is one.
- No opinions ("deadly", "excellent") and nothing the panel already shows.
- No rich text. The only highlight is teal, for the first part of a tactical icon's text and the weapon name.

## Updating

```
python Source/Tools/UnitDescriptions/make_icons.py                       only when an icon changed
sh Source/Tools/UnitDescriptions/bake.sh dev                             measure all units, a few minutes, no graphics card
sh Source/Tools/UnitDescriptions/save_in_shared_editor.sh                fill DA_UnitDescriptions and the icon rows
```

Every running game and editor keeps both data assets open, which makes a save fail. `save_in_shared_editor.sh` waits for a
free moment and saves inside the shared editor, so that editor keeps no older copy. When other sessions test all the time, run it
inside the queue's quiet slot (`run_locked.py quiet unit-descriptions --debuggame -- sh ...`), which waits for a pause. A new weapon needs a line in
`weapon_names.py` first: the fill reports `PROBLEM no name for weapon`.

A new picture needs a line in a plan in `Source/Tools/TacticalIconBackgrounds/plans/`, or its icon rows stay empty:

```
sh Source/Tools/UnitDescriptions/run_headless.sh list_pictures_without_icons.py      pictures without a line, reads only
sh Source/Tools/UnitDescriptions/save_in_shared_editor.sh                            after changing tactical_icon_catalog.json
```

`plans/description_rows.txt` holds the pictures that need the rows but are not engraved by a plan. Its header says how the
icons were chosen.

`place_unit_descriptions.py` put the panel in the widgets and moved them on the HUD; run it again only if a widget was reset (`UNITDESC_ONLY=unit,hud` limits it to some of them).

Pictures of any descriptions on the real HUD: `sh Source/Tools/UnitDescriptions/pictures.sh <list.txt> [width height] [dev]`
(one option or expansion name per line; `*` in front adds a picture after the weapon switch; `Field_` in front of an expansion
name shows it as the training menu does, where the field defenses are). The info button panel: `info_panel.sh`.

Tests: `RTS.UI.UnitDescription` (switch timing, fade, slide of the training description, dot scales, what is left out, and every weapon in the catalog has a name and
an icon).
