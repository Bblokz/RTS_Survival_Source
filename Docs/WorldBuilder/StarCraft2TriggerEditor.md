# The StarCraft II trigger editor

A reference for our own World Builder: what the trigger editor in Blizzard's StarCraft II (Galaxy) editor can do, how a mapper moves through it, which ready-made parts need almost no input, and how it ties into the rest of the editor.

The images are in [StarCraft2TriggerEditor_Images](StarCraft2TriggerEditor_Images/). [Section 12](#12-image-index) lists them all.

## Contents

1. [Where this comes from](#1-where-this-comes-from)
2. [The window: where each panel lives](#2-the-window-where-each-panel-lives)
3. [What a trigger is made of](#3-what-a-trigger-is-made-of)
4. [Ways to move around](#4-ways-to-move-around)
5. [Filling in a statement](#5-filling-in-a-statement)
6. [Ready-made parts that need little or no input](#6-ready-made-parts-that-need-little-or-no-input)
7. [Making your own shortcuts](#7-making-your-own-shortcuts)
8. [How it ties into the other modules](#8-how-it-ties-into-the-other-modules)
9. [Testing and debugging](#9-testing-and-debugging)
10. [Keyboard shortcuts](#10-keyboard-shortcuts)
11. [What our World Builder can take from this](#11-what-our-world-builder-can-take-from-this)
12. [Image index](#12-image-index)
13. [Sources](#13-sources)
14. [Appendix: ready-made actions by category](#appendix-ready-made-actions-by-category)

---

## 1. Where this comes from

I did not run the editor for this. Three kinds of source stand behind the text:

- **Blizzard's own tutorials**, now kept by the SC2Mapster community. The screenshots come from there. They show an older version of the editor on Windows 7, so small details may have changed.
- **The game's trigger library files**, in a community mirror. These files define every built-in event and action, with its fields and default values. All counts and defaults below come from a script I ran over them, so they describe that mirror. The newest patch may differ.
- **The SC2Mapster wiki**, for the flags and the library rules.

Where I infer something from a screenshot, the text says so. I found no source for these points:

- whether you can drag an object from the terrain into a trigger
- what the **Jump To** submenu holds
- what **View Selection** (Ctrl+Space) shows, or what **Copy As Text** puts on the clipboard
- whether the editor has a "find references" command (the Trigger Explorer, in section 4.6, shows the opposite direction: what an element uses)

---

## 2. The window: where each panel lives

![The trigger editor with its panels numbered](StarCraft2TriggerEditor_Images/01_panel_map_annotated.png)

The columns on the right give each panel's position and size as a share of the window, measured from this screenshot. Left and top are the position of the panel's upper-left corner.

| No. | Panel | What it does | Left | Top | Width | Height |
|---|---|---|---|---|---|---|
| 1 | Menu bar | File, Edit, View, Data, Map, Modules, Window, Help | 0% | 2.5% | 100% | 2.3% |
| 2 | Utility bar | New, Open, Save, Undo, Redo, Cut, Copy, Paste | 0% | 5% | 18% | 3.5% |
| 3 | Trigger bar | Back, Forward, view switches, one button for each kind of new element | 18% | 5% | 47% | 3.5% |
| 4 | Navigation bar | One button for each editor module, then **Test Document** | 65% | 5% | 21% | 3.5% |
| 5 | Libraries panel | The trigger libraries this map can use | 0% | 9% | 19% | 34% |
| 6 | Triggers panel | The map's own triggers, variables and folders, as a tree | 0% | 44% | 19% | 56% |
| 7 | Content panel | The open trigger as a tree: Events, Local Variables, Conditions, Actions. Has tabs | 19% | 9% | 81% | 42% |
| 8 | Parameter list | The fields of the selected statement | 19% | 51% | 81% | 36% |
| 9 | Sentence view | The same statement as a sentence, with the fields underlined | 19% | 88% | 81% | 8% |
| 10 | Hint text | One or two lines on what the statement does | 19% | 96% | 81% | 4% |

The layout follows one rule. The left column answers "which trigger?", the upper right answers "which line in it?", and the lower right answers "which values does that line use?". You work from left to right, then down.

A campaign map with many folders looks like this:

![Full window with a campaign map open](StarCraft2TriggerEditor_Images/02_full_window_campaign_map.png)

### Panels you can switch on and off

| Panel or view | Where to switch it | What changes |
|---|---|---|
| Libraries panel | View ▸ Show Libraries, or the Trigger bar | Hidden, the Triggers panel gets the whole left column |
| Libraries below | View ▸ Library On Bottom | Swaps the two left panels |
| Left column | View ▸ Show List Panel | Shows or hides the whole column |
| Subviews | Trigger bar ▸ Use Subviews | On: panels 8 to 10 sit below the content. Off: a double-click opens the statement in its own window |
| Groups | View ▸ Show Groups ▸ Smart, 1, 2 or 3 | Splits the content area into up to three columns, each with its own tabs |
| Raw data | Trigger bar ▸ View Raw Data | Shows each line as a call to the Galaxy script function behind it |
| Trigger Explorer | An option; the tutorial does not say which menu holds it | Adds a panel under the Triggers panel that lists what the selected element uses |

Two groups side by side, with the Libraries panel hidden:

![Two groups and several tabs](StarCraft2TriggerEditor_Images/03_full_window_two_groups_and_tabs.png)

### The right side changes with the selection

When you select a variable, the right side becomes a form: name, type, constant, array, starting value.

![A variable selected](StarCraft2TriggerEditor_Images/04_full_window_variable_selected.png)

---

## 3. What a trigger is made of

A trigger has four parts, always in the same order:

| Part | Question it answers | Notes |
|---|---|---|
| Events | When does it run? | Several events mean "any of these" |
| Local Variables | What does it need to remember while it runs? | Gone when the trigger ends |
| Conditions | Should it run this time? | All must hold, unless you wrap them in **Or** |
| Actions | What happens? | Run from top to bottom |

The editor turns all of this into a script in Blizzard's own language, Galaxy. The map stores the result as `MapScript.galaxy`.

### All element kinds

The left tree can hold more than triggers:

| Element | What it is for |
|---|---|
| Trigger | Events, conditions and actions |
| Variable | A value the whole map can read. Can be a constant or an array |
| Record | A group of variables under one name |
| Preset Type and Preset Value | A named list of choices that shows up as a dropdown |
| Function | Takes parameters and gives back a value |
| Action Definition | Your own action, built from other actions, which then appears in the action picker |
| Condition Definition | Your own condition, made the same way |
| Event Definition | Your own event |
| Sub-function Type | A slot inside your own definition that holds further actions, as **If Then Else** has |
| Custom Script | Galaxy code typed by hand |
| Comment and Folder | Notes and grouping |
| Label | An icon and colour for sorting elements |
| Library | A set of elements that other maps can use |

![Label icons and colours](StarCraft2TriggerEditor_Images/15_labels_icons_and_colours.png)

### Flags on an element

You set these by right-click. According to the SC2Mapster wiki:

| Flag | Effect |
|---|---|
| Enabled | Off means the trigger never runs, even when another trigger calls it. Single events, conditions and actions have this flag too, so you can switch off one line for a test |
| Initially On | Off means its events do nothing until another trigger uses **Turn Trigger On/Off**. **Run Trigger** still runs it |
| Template | Marks the element as a starting point to copy |
| Internal | Other libraries cannot use it |
| Deprecated | Out of date. Do not use it in new work |
| Not Yet Implemented | Unfinished. Shows as orange with `[NYI]` |

### Flow control

The built-in actions include If Then Else, If Then Else-If, Switch, loops over a count, loops over the units in a group or the players in a group, While, Wait, Wait For Condition, and Action Group (a folder for actions). Conditions include Comparison, And, Or, Not and Within Bounds.

---

## 4. Ways to move around

### 4.1 By module: from anywhere in the editor

- **Function key.** F6 opens the trigger editor. Terrain is F5, Data F7, Text F8, Importer F9.
- **Navigation bar.** Every module window shows the same row of module buttons (panel 4).
- **Modules menu.** The same list as text.

Each module has its own window, so terrain and triggers can stand side by side.

### 4.2 By tree: click through the left column

Click an element in the Triggers panel and its content opens on the right. Folders open and close. Drag an element to move it into another folder or change its order. The content panel works the same way: drag an action to move it, or drop it into an **If** block.

![The Triggers panel with the Trigger Explorer below it](StarCraft2TriggerEditor_Images/06_triggers_panel_with_explorer.png)

### 4.3 By right-click menu

The right-click menu holds nearly every command that fits the selection: New, clipboard, order, flags, labels, Library, and the find commands. The shortcut stands beside each command, so the menu also teaches the keys.

![Right-click menu in the Triggers panel](StarCraft2TriggerEditor_Images/13_context_menu_triggers_panel.png)

![Right-click menu in the content panel](StarCraft2TriggerEditor_Images/14_context_menu_content_panel.png)

### 4.4 By toolbar

The Trigger bar has one button per element kind. Buttons turn grey when they do not fit the selection: **New Parameter**, for example, only works inside a definition or function.

![The Trigger bar](StarCraft2TriggerEditor_Images/05_trigger_toolbar.png)

### 4.5 By history, tabs and groups

- **Back** and **Forward** step through the elements you viewed, as in a web browser.
- Select several elements and press **Enter** to open each in its own tab.
- **Show Groups** splits the content area, so you can copy actions from one trigger to another while seeing both.

### 4.6 By link: from one element to another

- **Trigger Explorer** lists the triggers, variables and other elements that the selected one uses.
- **Jump To Selection** (Ctrl+Shift+Space) makes the item you picked in the Trigger Explorer the main selection.
- **Overview Manager** (F12, or F1 on an element) lists content from every module in one window.

### 4.7 By search: inside every picker

You add an event, condition or action through a picker window. It gives four ways to find something:

1. **Label list** on the left. Click a category such as Unit, Camera or UI.
2. **Find box** on top. Typing `end` leaves only actions with "end" in the name.
3. **Columns** for name, label and source. Click a heading to sort.
4. **Hint text** at the bottom, which explains the selected action before you add it.

![The action picker](StarCraft2TriggerEditor_Images/08_action_picker.png)

![The action picker with a search](StarCraft2TriggerEditor_Images/09_action_picker_search.jpg)

### 4.8 By keyboard

A practised mapper can build a trigger with few clicks: Ctrl+T for the trigger, Ctrl+E for an event, Ctrl+R for an action, type part of the name, Enter. [Section 10](#10-keyboard-shortcuts) has the full table. **File ▸ Configure Controls** changes any key, shows conflicts, and can export the set.

![Configure Controls](StarCraft2TriggerEditor_Images/21_configure_controls.png)

---

## 5. Filling in a statement

### 5.1 The sentence is the form

Every statement shows as an English sentence with the fields underlined, for example:

> Create **1** **Marine** for player **1** at **Point 001** facing **Point 002** (**No Options**)

You can fill the same field in two places: click the underlined word in the sentence, or double-click the row in the parameter list. Both open the same value picker.

![Parameter list, sentence and hint](StarCraft2TriggerEditor_Images/07_parameter_subview.png)

### 5.2 Colour shows what is missing

- **Red:** the field has no value. The statement and its trigger get a red mark in the tree as well, so you can spot a broken trigger without opening it.
- **Blue:** the field has a value, either yours or the default.
- **Green:** seems to mark the word for the selected row. This is my reading of the screenshots.

A new action arrives with every default filled in. Only the red words need work.

### 5.3 The value picker filters by type

A field that needs a unit only offers units. The **Source** buttons at the top choose where the value comes from:

| Source | Gives you | Example |
|---|---|---|
| Function | A value worked out when the trigger runs | Triggering Unit, Last Created Unit |
| Preset | A choice from a fixed list | Victory, Any Unit, Black Mask |
| Variable | One of your variables | `Boss` |
| Value | A thing you point at or type | A placed unit, a region, a number, a text |
| Expression | A sum, for number fields | `Wave * 2 + 1` |
| Custom Script | One line of Galaxy | |

Functions that do not fit the trigger's event appear grey. In the image below, **Triggering Unit** is black because the event is about a unit, while **Triggering Cargo Unit** and others like it are grey.

![Value picker with functions](StarCraft2TriggerEditor_Images/10_value_picker_function.jpg)

### 5.4 Hints name the right follow-up

The hint text of an event names the functions that go with it. Pick **Unit Dies** and the hint tells you which functions return the unit that died, the unit that killed it and the player who owns each. A mapper does not have to look them up.

---

## 6. Ready-made parts that need little or no input

The library gives nearly every field a default, so many actions work as soon as you add them.

### 6.1 The numbers

I sorted the 1,475 actions a normal mapper sees by how much input they need. Hidden, internal and deprecated actions are left out.

| Input needed | Actions | Share |
|---|---|---|
| None: works anywhere | 269 | 18% |
| None: a container you put other actions in (If, loops, groups) | 16 | 1% |
| None if the trigger supplies the unit, dialog and so on | 293 | 20% |
| Compiles, but a default such as "None" means it does nothing useful yet | 176 | 12% |
| One field | 430 | 29% |
| Two or more fields | 291 | 20% |

So about two in five actions need no typing or picking, and seven in ten need one field at most, not counting the 176 with an empty stand-in.

Of the 110 events, 90 work as they come, 8 have an empty stand-in, and 12 need one field.

The editor has four ways to cut down input:

1. **A sensible default:** Wait is 2 seconds, Pan Camera takes 2 seconds, End Game For Player means victory for player 1.
2. **A default from context:** Kill Unit starts with **Triggering Unit**. Set Objective State starts with **Last Created Objective**.
3. **A dropdown instead of typing:** 622 actions have at least one field with a fixed list of choices.
4. **An action that does a whole job:** Start Campaign AI For Player gives an enemy a working computer player.

### 6.2 Best value: zero input, large effect

#### Four actions make a playable match

A new melee map holds one trigger, **Melee Initialization**. Its event is Map Initialization, and it has four actions with no fields at all:

![The default melee trigger](StarCraft2TriggerEditor_Images/23_default_melee_trigger.png)

| Action | What it does |
|---|---|
| Set Starting Resources For All Players | Gives each player the normal starting money |
| Set Starting Units For All Players | Places each player's base and workers at their start location |
| Start Melee AI For All Players | Starts a computer player in every computer slot |
| Set Default Melee Options For All Players | Applies the standard match rules |

#### Enemy AI and attack waves

| Action | Default |
|---|---|
| Start Campaign AI For All Players | No fields |
| Start Campaign AI For Player | Player 2 |
| Send Attack Wave | Player 2, 180 seconds, wait for it |
| Set Target Melee For Attack Waves | Waves pick their own targets, as in a normal match |
| Set Target Melee Harass For Attack Waves | Waves raid instead (player 1; the other wave actions start at player 2) |
| Set Target Player For Attack Waves | Waves go for one player |
| Set Target Patrol For Attack Waves | Waves walk a route |
| Set Attack Wave Gather Point | Where waves form up |
| Global Suicide | All of the AI's units attack |

A wave needs only one more action, and that has one empty field: **Add Attack Wave Unit Types**. You pick the unit type. So a working attack takes two actions and one choice. The action also has a separate count for each difficulty. All four start at 1, so raise them to make harder settings send more.

#### Game flow

| Action | Default |
|---|---|
| End Game For Player | Player 1, victory, show the end screen and the score |
| Restart Game | Ready |
| Pause/Unpause All Units | Pause |
| Wait | 2 seconds of game time |
| Turn Trigger On/Off | This trigger, off |
| Skip Remaining Actions | Stops the trigger here |
| Set Alliance | Player 1 to player 2, allied with shared vision |
| Modify Player Property | Player 1, minerals set to 1,000 |
| Set Production Cap For Player | Player 1, one Marine |

Added as it comes, **Turn Trigger On/Off** makes its own trigger run only once.

#### Camera and cinematics

| Action | Default |
|---|---|
| Cinematic Mode | On, for all players. Hides the game UI and brings it back as it was when you turn the mode off |
| Fade In/Out | Fade in over 1 second, black, wait until done |
| Pan Camera | Player 1, map centre, 2 seconds |
| Zoom Camera | Default distance, 1.5 seconds |
| Shake Camera Using Preset | Medium, 5 seconds |
| Save Camera and Restore Camera | Ready |
| Lock Camera Input | Ready |
| Set Camera Bounds | All players, the playable area, minimap included |

**Shake Camera Using Preset** exists beside the full version with number fields. The preset version asks for "Medium" and leaves the numbers to the editor.

#### Screen, light and sound

Show/Hide Game UI, Set Screen Mode, Show/Hide World, Show/Hide Mouse Cursor, Clear Text Messages, Set Time Of Day, Pause/Unpause Time Of Day, Enable/Disable Visibility, Stop All Trigger Sounds, Stop All Transmissions and Create Dialog (500 by 400, centred) all work as they come.

### 6.3 Actions that take their subject from context

These work without input when the trigger supplies the subject.

| Action | Takes by default | Works when |
|---|---|---|
| Kill, Remove, Revive or Rescue Unit | Triggering Unit | The event is about a unit |
| Change Owner | Triggering Unit, to player 1, change its colour | The same |
| Make Unit Invulnerable | Triggering Unit | The same |
| Issue Order | Triggering Unit, replace its orders | The same; the order itself starts as a generic one you will want to change |
| Set Objective State | Last Created Objective, completed | You made an objective just before |
| Create Dialog Item | Last Created Dialog, a button | You made a dialog just before |
| Attach Text Tag To Unit | Last Created Text Tag, Triggering Unit | You made a text tag just before |
| Pick Each Unit In Unit Group | Last Created Units | You made units just before |

Context comes from three families of functions:

- **"Triggering ..."**: what set off the event. The library has 74 of these.
- **"Last ..."**: what the previous action made. There are 49, such as Last Created Unit, Last Created Dialog and Last Started Timer.
- **"Picked ..."**: the current item in a loop.

The "Last ..." family matters most for a simple editor. It lets a mapper write "create a unit, then order it to attack" without ever naming the unit or making a variable.

### 6.4 Actions with one field to fill

| Action | You fill in | Already set |
|---|---|---|
| Text Message | The message | All players, subtitle area |
| Create Objective | The title | Active, main objective |
| Reveal Area | The region | Player 1, 2 seconds |
| Ping Minimap | The point | All players, 2 seconds, red |
| Run Trigger | The trigger | Check its conditions, do not wait |
| Start Timer | The timer | 5 seconds, once |
| Create Timer Window | The title | Last Started Timer, visible, shows the time left |
| Create Leaderboard | The name | 2 columns, 2 rows |
| Play Sound | The sound | All players, full volume |
| Replace Unit | The new unit type | Triggering Unit, placed as the old one stood |
| Allow/Disallow Unit For Player | The unit type | Player 1, allow |
| Set Target Point For Attack Waves | The point | Player 2 |
| Send Transmission (Simple) | The sound | Speaker, portrait and length |

**Create Units With Default Facing** needs two fields, the type and the point. It makes 1 unit for player 1.

### 6.5 Events that work as they come

| Event | Default |
|---|---|
| Map Initialization | No fields |
| Unit Dies, Unit Is Attacked, Unit Takes Damage | Any unit |
| Unit Enters/Leaves Region | Any unit enters the entire map |
| Periodic Event | Every 5 seconds |
| Time Elapsed | After 5 seconds |
| Unit Construction, Training or Research Progress | Completed |
| Dialog Item Is Used | Any item, clicked |
| Player Leaves Game, Unit Is Selected, Unit Becomes Idle | Ready |

Compare **Any Unit** with an empty field. The trigger works at once for every unit, and the mapper narrows it down later with a condition or a chosen unit. An empty field would have blocked the first test.

The events that need one choice are the ones with no fair guess: which timer, which chat text, which ability, which point.

### 6.6 Whole triggers you can copy

Blizzard's Campaign library has a **Templates** folder with full triggers for a mission. The wiki explains the idea: you copy a template into your map and change it. It names another set in the co-op library, which needs the Co-Op Mission dependency. I found no source that lists the exact menu steps for the copy.

| Group | Templates |
|---|---|
| Start-up | **Initialization** runs seven triggers in order: technology, players, units, music, environment, difficulties, help. Then it starts the game |
| Enemy | Start AI. Zerg Attack Waves, which sends waves every 240 seconds with a count for each difficulty and repeats for good. AI Give Minerals/Gas |
| Objectives | Main objective and bonus objective, each with a create, complete and failed trigger |
| Victory and defeat | Victory, Defeat, defeat when the base is dead, defeat when the main objective fails, and cheats that test both |
| Cinematics | Briefing, intro, midgame and victory. The victory one has separate set-up, play, end and clean-up triggers |
| Extras | Hints, tips, tension music, a combat check, a repeating minimap ping, a transmission, an ambush |

Names such as `Destroy Dominion Base` sit in `{braces}` in the template. I read that as "replace this with your own".

The numbered start-up triggers also show a new mapper in what order to set up a mission.

### 6.7 Presets: dropdowns instead of typing

A **preset** in this editor is a named choice in a dropdown. Of the 3,765 fields on all actions, 754 use one. The most common lists are plain pairs: Show/Hide, Enable/Disable, On/Off.

Presets help in three ways:

- **No wrong input.** You cannot mistype "Victory".
- **Readable sentences.** The sentence says "Turn (Current Trigger) **Off**", where code would say "false".
- **One action for two jobs.** Show and hide share an action, so the picker list stays shorter.

A field can also offer a suggested preset next to other sources. **Any Unit** is one of those: it stands in the same picker as your placed units.

### 6.8 Small helps worth copying

- **Cut, copy and paste** work in both the trigger tree and the content panel, so you can copy a whole trigger or a single line.
- **New Element** (Ctrl+W) makes another of whatever kind you have selected.
- **Skipping a cutscene** is one action, Allow Trigger To Be Skipped. It is set to Esc and all players. You can also name a trigger to run on a skip, for clean-up.
- **Comments** take one key press, Ctrl+/.
- **Broken triggers** show red in the tree at once, so you see them before a test.

---

## 7. Making your own shortcuts

When a mapper repeats the same five actions, the editor lets them build one action from those five.

**Action Definition** (Ctrl+Alt+R) has these parts:

- **Parameters**, each with a type and a default value. Number fields can have a lowest and highest value.
- **Grammar text**, the sentence that shows in the editor, with the parameters inside it.
- **Hint text** for the picker.
- **Actions**, or Galaxy script.
- **Create Thread**, which lets the action run beside the caller, so its waits do not hold the caller up.
- **Sub-functions**, slots for further actions.

The result appears in the action picker beside Blizzard's own and looks the same. With good defaults it needs no input either. Condition definitions, event definitions and functions work the same way.

![Inside a condition definition](StarCraft2TriggerEditor_Images/24_definition_contents.png)

**Preset Type** (Ctrl+P) makes your own dropdown, such as Easy, Normal, Hard. Any parameter or variable can then use it as its type.

**Labels** (Data ▸ Modify Labels) give your own actions an icon, a colour and a place in the picker's category list.

**Libraries** carry all of this to other maps. See section 8.7.

---

## 8. How it ties into the other modules

| Module | Key | What triggers take from it | What triggers do to it |
|---|---|---|---|
| Terrain | F5 | Points, regions, cameras, placed units, doodads | Move, make and remove units; change fog, light and water |
| Data | F7 | Unit types, abilities, upgrades, models, sounds | Change values during play; send messages to actors |
| Text | F8 | Styled text and translations | Every text you type in a trigger is stored there |
| Importer | F9 | Your own sounds, models and pictures | |
| AI | Shift+F5 | Custom computer players | Start, stop and steer them |
| UI | Shift+F6 | Layout files and frames | Show, hide and hook them |
| Cutscene | Shift+F7 | Finished scenes | Play, stop, react to bookmarks |
| Overview Manager | F12 | A list of content from all modules | |

### 8.1 Terrain

Everything a mapper places in the terrain gets a name, and that name shows up in the trigger's value picker under **Source: Value**.

![Placed units in the value picker](StarCraft2TriggerEditor_Images/11_value_picker_placed_unit.jpg)

Two buttons join the windows:

- **Choose...** lets you pick the unit, point or region on the map itself.
- **View** shows you where the listed one stands.

The list itself gives only a name, a player and a position, so on a map with ten Marines these buttons are the quick way to find the right one.

![Region picker over a trigger](StarCraft2TriggerEditor_Images/16_region_picker_over_trigger.png)

What each terrain layer gives to triggers:

| Layer | Key | Used for |
|---|---|---|
| Units | U | Heroes, bosses, targets |
| Doodads | D | Props to show, hide or animate |
| Points | P | Spawn places, move targets, start locations, sounds. A point can attach to a unit and move with it |
| Regions | R | "Unit enters" events, reveals, spawn areas. Shapes are rectangle, circle and diamond, and you can add shapes together or cut one from another |
| Cameras | C | Saved views for Pan Camera and cutscenes |

| Points | Regions | Cameras |
|---|---|---|
| ![Points](StarCraft2TriggerEditor_Images/17_terrain_points_palette.png) | ![Regions](StarCraft2TriggerEditor_Images/18_terrain_regions_palette.png) | ![Cameras](StarCraft2TriggerEditor_Images/19_terrain_cameras_palette.png) |

For a camera, you move the view until it looks right, then press a button to save it. You never type an angle.

![The terrain window](StarCraft2TriggerEditor_Images/20_terrain_editor_window.png)

### 8.2 Data

A field for a unit type, ability, model or sound is a **Game Link**, a link to an entry in the Data module. Its picker shows the whole catalogue with a search box and three views: buttons with pictures, a tree, or a list.

![Game Link picker](StarCraft2TriggerEditor_Images/12_value_picker_game_link.jpg)

If you add a new unit in the Data module, it appears in every such picker. Triggers can also read and change data values during play, for example to raise a unit's damage for one player, and can send a message to an actor (the visible side of a unit) to change its colour, size or animation.

### 8.3 Text

A text field in a trigger opens a small styled editor with font styles, colour and a preview. The Text module stores the strings, so a translator can work there and never open a trigger.

### 8.4 Cutscenes, conversations and sound

- **Send Transmission (Simple)** takes one conversation line. The speaker and the subtitle come from the conversation's data.
- Cutscenes made in the Cutscene module play through an action. A bookmark in the scene can fire an event, so a trigger can act at that moment.
- Sound and music actions use entries from the Data module, including files you brought in with the Importer.

### 8.5 UI

Triggers can build a dialog from scratch: Create Dialog, then Create Dialog Item for each button or label, then the event Dialog Item Is Used. They can also hook on to frames that the UI module defines, and hide or show parts of the normal game screen.

### 8.6 AI and map settings

The campaign AI actions depend on **Map ▸ Player Properties**. A player needs to be a computer player with a start location before **Start Campaign AI For Player** has a base to work with.

### 8.7 Libraries and mods

- **Make one:** right-click in the Triggers panel ▸ Library ▸ New Library.
- **A mod file needs one.** Triggers in a mod must sit in a library. A map can hold them outside.
- **Use one:** File ▸ Dependencies ▸ Add Other, pick the mod, OK. Then turn on View ▸ Show Libraries.
- Its actions appear in the pickers next to the built-in ones. The **Source** column tells you which library each comes from.
- Its triggers run in your map. You cannot disable them by right-click. Use the action Turn Trigger On/Off.
- You can also export a library to a file and import it in another map through the same Library menu.

### 8.8 Galaxy script

A **Custom Script** element holds code. An action definition can hold code in place of actions, and marking it as a native function gives a script function a face in the editor. **Data ▸ View Script** shows the code the editor made from your triggers, which is a good way to learn the language.

---

## 9. Testing and debugging

**Test Document** (Ctrl+F9, or the last button of the Navigation bar) starts the game with the current map. Every module window has the button.

**The debugger** opens in three ways:

- File ▸ Preferences ▸ Test Document ▸ Show Trigger Debugging Window
- typing `trigdebug` in the game's chat during a test
- the action Open or Close Debug Window, which is the only one that works in an online test

The game must run in a window.

| Tab | Shows |
|---|---|
| Variables | Current values |
| Triggers | All triggers. Right-click one to run it at once |
| Threads | What is running or waiting |
| Queue | The action queue |
| Trigger and Function Profiling | How much time each one costs |
| Activity | A log of what fired |
| Script Code | The code, with breakpoints, stepping, watches and the call stack |

![The debugger at a breakpoint](StarCraft2TriggerEditor_Images/22_debugger_breakpoint.png)

**Debug Message** prints a line during a test. It has 16 message types, and you can give each a name, a colour and a log file.

**A warning from the tutorials:** events for player input (key pressed, mouse moved, mouse clicked) can fire hundreds of times in seconds. They advise turning such a trigger off when you do not need it.

---

## 10. Keyboard shortcuts

Read from the menus in the screenshots, except where noted. All of them can be changed under File ▸ Configure Controls.

| Group | Command | Key |
|---|---|---|
| Edit | Cut, Copy, Paste | Ctrl+X, Ctrl+C, Ctrl+V |
| | Copy As Text | Ctrl+Shift+C |
| | Clear | Delete |
| | Select All | Ctrl+A |
| | Rename | F2 |
| Order | Move Up, Move Down | Ctrl+Up, Ctrl+Down |
| | Move In, Move Out | Ctrl+Right, Ctrl+Left |
| Flags | Enabled | Ctrl+I |
| | Initially On | Ctrl+Shift+I |
| Go to | Element Properties | Ctrl+Enter |
| | View Selection | Ctrl+Space |
| | Jump To Selection | Ctrl+Shift+Space |
| | View In Overview Manager | F1 |
| | Open the selected elements as tabs | Enter |
| | Close Tab, Close All Tabs | Ctrl+Shift+A, Ctrl+Alt+A |
| New, in the tree | Element of the same kind | Ctrl+W |
| | Trigger | Ctrl+T |
| | Variable | Ctrl+B |
| | Folder | Ctrl+G |
| | Comment | Ctrl+/ |
| | Preset Type | Ctrl+P |
| | Record | Ctrl+U |
| | Function | Ctrl+Alt+F (one tutorial page says Ctrl+F) |
| | Action Definition | Ctrl+Alt+R |
| | Condition Definition | Ctrl+Alt+K |
| | Event Definition | Ctrl+Alt+E |
| | Custom Script | Ctrl+Alt+T |
| New, in the content | Event | Ctrl+E |
| | Condition | Ctrl+K |
| | Action | Ctrl+R |
| | Parameter | Ctrl+M |
| | Preset Value | Ctrl+Q |
| | Sub-function Type | Ctrl+J |
| Test | Test Document | Ctrl+F9 |

The keys follow a pattern. Plain Ctrl plus E, K or R adds an event, condition or action. Add Alt to the same letter and you define a new kind of one.

---

## 11. What our World Builder can take from this

Our trigger today has one cause and any number of results. It fires once, and it has no conditions (see `MissionsAndCoop.md` on the `world-builder` branch). That is simpler than a StarCraft II trigger, and most of the help above fits it without making it harder. These are my suggestions, in the order I would build them. I worked from our documents and did not check the World Builder's screen, so some of this may exist already.

1. **Give every new cause and result a working default.** Region entered: any player unit. Time passed: a set time. Show a message: all players. Only things with no fair guess, such as which region, should start empty.
2. **Show each trigger as a sentence** with clickable words, red when empty. A player reads "When **any unit** enters **Region 3**, send **6 T-34s** to **player 1's base**" faster than a form.
3. **Pick on the map.** Copy Choose... and View for regions, targets and spawn points.
4. **Offer a Templates list:** ambush at a region, bonus objective with a reward, reinforcements at a set time, warning and wave when a target falls. A wave that repeats would first need a trigger that can fire more than once.
5. **Mark broken triggers in the list** as well as in the Map check.
6. **Add "the one just made" and "the one that set this off"** as choices, before we think of variables.
7. **Put a "Run now" button** on each trigger during a test.

For the layout, I would keep the three-part split: the list on the left, the trigger's lines at the upper right, the selected line's fields, sentence and hint at the lower right. Leave out the Libraries panel, groups, script, and raw data. They serve mappers who write code.

---

## 12. Image index

All screenshots come from Blizzard's StarCraft II editor tutorials. I added the numbers and frames to the first one. The tutorial repository states no licence, so keep them as an internal reference and out of anything we publish.

| File | Shows |
|---|---|
| [01](StarCraft2TriggerEditor_Images/01_panel_map_annotated.png) | Panel map with numbers |
| [02](StarCraft2TriggerEditor_Images/02_full_window_campaign_map.png) | Full window, campaign map |
| [03](StarCraft2TriggerEditor_Images/03_full_window_two_groups_and_tabs.png) | Two groups with tabs |
| [04](StarCraft2TriggerEditor_Images/04_full_window_variable_selected.png) | A variable selected |
| [05](StarCraft2TriggerEditor_Images/05_trigger_toolbar.png) | Trigger bar |
| [06](StarCraft2TriggerEditor_Images/06_triggers_panel_with_explorer.png) | Triggers panel and Trigger Explorer |
| [07](StarCraft2TriggerEditor_Images/07_parameter_subview.png) | Parameter list, sentence, hint |
| [08](StarCraft2TriggerEditor_Images/08_action_picker.png) | Action picker |
| [09](StarCraft2TriggerEditor_Images/09_action_picker_search.jpg) | Action picker with a search |
| [10](StarCraft2TriggerEditor_Images/10_value_picker_function.jpg) | Value picker: functions |
| [11](StarCraft2TriggerEditor_Images/11_value_picker_placed_unit.jpg) | Value picker: placed units |
| [12](StarCraft2TriggerEditor_Images/12_value_picker_game_link.jpg) | Value picker: data entries |
| [13](StarCraft2TriggerEditor_Images/13_context_menu_triggers_panel.png) | Right-click menu, Triggers panel |
| [14](StarCraft2TriggerEditor_Images/14_context_menu_content_panel.png) | Right-click menu, content panel |
| [15](StarCraft2TriggerEditor_Images/15_labels_icons_and_colours.png) | Labels |
| [16](StarCraft2TriggerEditor_Images/16_region_picker_over_trigger.png) | Region picker over a trigger |
| [17](StarCraft2TriggerEditor_Images/17_terrain_points_palette.png) | Terrain: points |
| [18](StarCraft2TriggerEditor_Images/18_terrain_regions_palette.png) | Terrain: regions |
| [19](StarCraft2TriggerEditor_Images/19_terrain_cameras_palette.png) | Terrain: cameras |
| [20](StarCraft2TriggerEditor_Images/20_terrain_editor_window.png) | Terrain window |
| [21](StarCraft2TriggerEditor_Images/21_configure_controls.png) | Hotkey window |
| [22](StarCraft2TriggerEditor_Images/22_debugger_breakpoint.png) | Debugger |
| [23](StarCraft2TriggerEditor_Images/23_default_melee_trigger.png) | Default melee trigger |
| [24](StarCraft2TriggerEditor_Images/24_definition_contents.png) | Inside a definition |

---

## 13. Sources

- [StarCraft II editor guides](https://s2editor-guides.readthedocs.io/): Blizzard's tutorials. Mainly the introduction (pages 003, 007), terrain objects (019, 023 to 025), the trigger editor (032 to 060) and font styles (078), plus the four parts of the classic Trigger Module guide.
- [SC2Mapster/blizzard-tutorials](https://github.com/SC2Mapster/blizzard-tutorials): the text and image files of those guides.
- [SC2Mapster/SC2GameData](https://github.com/SC2Mapster/SC2GameData): the trigger library files behind all counts, defaults and templates.
- [SC2Mapster wiki: Triggers](https://sc2mapster.wiki.gg/wiki/Triggers): flags, libraries, templates.
- [SC2Mapster wiki: Willu's guide to the trigger editor](https://sc2mapster.wiki.gg/wiki/Tutorials/Willu's_Guide_To_The_Trigger_Editor): unfinished, 2017.
- [ASLBen: exporting triggers](https://aslben.weebly.com/blog/exporting-triggers-in-starcraft-2-editor): library export and import.
- [Creating mods](https://s2editor-guides.readthedocs.io/New_Tutorials/01_Introduction/007_Creating_Mods/): libraries and dependencies.
- [UI events](https://s2editor-guides.readthedocs.io/New_Tutorials/03_Trigger_Editor/049_UI_Events/): the warning on input events.

---

## Appendix: ready-made actions by category

A script made this list from the library files. **No input** means every field has a working default, or the action is a container. **Uses context** means it starts with something like Triggering Unit or Last Created Dialog. **One field** names the empty field in brackets.

The list holds 679 actions. It leaves out those that need more input, and some specialist categories: banks, catalogues, behaviours, conversations, cutscenes, unit groups, player groups, talents and story mode, among others. It is therefore shorter than the counts in section 6.1.

### AI

- **No input:** Global Suicide; Init Campaign Harvesting; Init Campaign Towns; Limit Bully Rebuild To Nearest Town; Limit Bully Wave Gather To Nearest Town; Pause AI Time; Remove All Bullies; Send Attack Wave; Set Attack Wave Gather Early No Replace; Set Attack Wave Gather Point; Set Attack Wave Keep Alive; Set Target Melee For Attack Waves; Set Target Melee Harass For Attack Waves; Set Target Patrol For Attack Waves; Set Target Player For Attack Waves; Start Campaign AI For All Players; Start Campaign AI For Player
- **Uses context:** Cancel Attack Wave; Enable/Disable Script Control For Unit; Enable/Disable Suicide For Unit; Enable/Disable Suicide For Unit Group; Enable/Disable Wave Use For Unit; Issue AI Order; Set Attack Wave Bully Percent; Set Bully Rebuild Delay; Set Rebuild Count (Default); Set Target Merge For Attack Waves
- **One field:** Activate/Deactivate Bullies In Region (*Region*); Add Attack Wave Unit Types (Liberty) (*Type*); Add Attack Wave Unit Types (Swarm) (*Type*); Add Attack Wave Waypoint (*Waypoint*); Add Unit Group To Attack Wave (*UnitGroup*); Add Unit To Attack Wave (*Unit*); Enable/Disable Script Control For Unit Group (*Group*); Enable/Disable Wave Use For Unit Group (*Group*); Remove Unit From All Waves (*Unit*); Remove Unit From All Waves And Set Home (*Unit*); Remove Unit Group From All Waves (*Group*); Remove Unit Group From All Waves And Set Home (*Group*); Reset Bully Rebuild Counts In Region (*Region*); Set Minimum Bully Count (*Unit Type*); Set Rebuild Count (Specific) (*Unit Type*); Set Target Escort For Attack Waves (*EscortGroup*); Set Target Escort For Attack Waves, No Leashing (*EscortGroup*); Set Target Gather Defense For Attack Waves (*Town*); Set Target Gather Offense For Attack Waves (*Town*); Set Target Point For Attack Waves (*Point*); Set Target Region For Attack/Defense Waves (*Region*); Set Target Unit For Attack Waves (*Unit*); Set Target UnitArea For Attack Waves (*Unit*); Set Target UnitGroup For Attack Waves (*UnitGroup*)

### Ability

- **One field:** Enable/Disable Ability For Unit (*Ability*); Show/Hide Ability For Unit (*Ability*)

### Camera

- **No input:** Apply Camera Object; Clear Camera Channel; Force Follow Unit Group with Camera; Lock Camera Input; Lock Camera Mouse Relative Mode On/Off; Make Camera Look At; Pan Camera; Restore Camera; Save Camera; Set Camera Bounds; Set Camera Data; Set Camera Mouse Rotation Speed; Shake Camera; Shake Camera Using Preset; Stop Shaking Camera; Turn Camera Height Displacement On/Off; Turn Camera Height Smoothing On/Off; Turn Camera Mouse Rotation On/Off; Turn Camera Vertical Field Of View On/Off; Zoom Camera
- **Uses context:** Follow Unit Group with Camera; Use Model Camera
- **One field:** Apply Camera Property (*Value*); Clear Camera Channel On Portrait (*Portrait*); Set Camera Object Target (*CameraObject*)

### Cinematics

- **No input:** Cinematic Mode; Fade In/Out; Global Cinematic Setting; Global Cinematic Setting (Fixed Seed On/Off); Set Cinematic Transition Style; Stop Cinematic
- **One field:** Overlay Image (*Image*); Run Cinematic (*Cinematic*)

### Dialog

- **No input:** Clear Subtitle Position Dialog; Clear Subtitle Position Dialog Item; Create Dialog; Destroy All Dialogs; Flash Screen Button; Pulse Screen Image; Set Screen Button Border Image; Set Screen Button Flashing Border Image; Show/Hide Screen Button; Show/Hide Screen Image; Show/Hide Screen Label; Stop Flashing Screen Button; Stop Pulsing Screen Image
- **Uses context:** Clear List Selection; Create Dialog Item; Create Dialog Item In Panel; Destroy Dialog; Dialog Item Force Transition; Dialog Item Request Focus; Enable/Disable Dialog Item; Move Dialog; Move Dialog Item; Position Subtitle to Dialog; Position Subtitle to Dialog Item; Remove All Graph Data Points; Remove All List Items; Remove List Item; Select List Item; Set Dialog Enabled; Set Dialog Item Accept Mouse; Set Dialog Item Animation; Set Dialog Item Animation Duration; Set Dialog Item Animation Index; Set Dialog Item Animation Time; Set Dialog Item Background Visible; Set Dialog Item Blend Mode; Set Dialog Item Border Color; Set Dialog Item Border Visible; Set Dialog Item Checked; Set Dialog Item Click On Down; Set Dialog Item Color; Set Dialog Item Current Value; Set Dialog Item Desaturated; Set Dialog Item Desaturation Color; Set Dialog Item Fill Color; Set Dialog Item Force Visible; Set Dialog Item Image Type; Set Dialog Item Maximum Value; Set Dialog Item Minimum Value; Set Dialog Item Muted; Set Dialog Item Observed Type; Set Dialog Item Paused; Set Dialog Item PlayerId; Set Dialog Item Render Priority; Set Dialog Item Render Type; Set Dialog Item Rotation; Set Dialog Item Size; Set Dialog Item Size to Parent; Set Dialog Item State Index; Set Dialog Item Style; Set Dialog Item Team Color; Set Dialog Item Team Color Index; Set Dialog Item Tiled; Set Dialog Item Tint Color; Set Dialog Item Toggled; Set Dialog Item Use Transition; Set Dialog Item to Use Aspect Uncorrection; Set Dialog Observed Type; Set Dialog Offscreen; Set Dialog Size; Set Dialog Transparency; Show/Hide Dialog; Show/Hide Dialog Background; Show/Hide Dialog Item
- **One field:** Add List Item (*Text*); Anchor Dialog To Unit (*Unit*); Attach Dialog Item To Dialog Item (*Relative Item*); Attach Dialog To Dialog (*Relative Dialog*); Attach Dialog To Unit (*Unit*); Create Dialog Item (Achievement) (*Achievement*); Create Dialog Item (Button) (*Button Text*); Create Dialog Item (Image) (*Image*); Create Dialog Item (Label) (*Text*); Create Dialog Item From Template (*Template*); Create Dialog Item In Panel From Template (*Template*); Destroy All Dialog Items (*Dialog*); Destroy Dialog Item (*Dialog Item*); Display Screen Button (*Text*); Display Screen Image (*Image*); Display Screen Label (*Label*); Fade Dialog Item Transparency (*Time*); Hookup Dialog Item (*Name*); Hookup Standard Dialog Item (*Name*); Set Dialog Fullscreen (*Fullscreen*); Set Dialog Item Achievement (*Achievement*); Set Dialog Item Allowed Mouse Buttons (*Allowed Buttons*); Set Dialog Item Alpha Mask (*Image*); Set Dialog Item Border Image (*Image*); Set Dialog Item Camera (*Camera*); Set Dialog Item Cutscene (*Cutscene*); Set Dialog Item Edit Value (*Value*); Set Dialog Item Flash (*Flash*); Set Dialog Item Hotkey (*Hotkey*); Set Dialog Item Hover Image (*Image*); Set Dialog Item Image (*Image*); Set Dialog Item Text (*Text*); Set Dialog Item Text Writeout (*Writeout*); Set Dialog Item Text Writeout Duration (*Duration*); Set Dialog Item Tooltip (*Tooltip*); Set Dialog RTT Channel (*Channel*); Set Dialog Render Priority (*Render Priority*); Set Dialog Title (*Title*); Set Graph Data Color (*Color*); Set Graph Data Name (*Text*); Set Graph Maximum X Visible (*MaxXValue*); Set Graph Maximum Y Visible (*MaxYValue*); Set Graph Minimum X Visible (*MinXValue*); Set Graph Minimum Y Visible (*MinYValue*)

### Environment

- **No input:** Enable/Disable Fog; Enable/Disable Fog At Ultra; Pause/Unpause Time Of Day; Set Creep Speed; Set Day Length; Set Fog Color; Set Fog Color Over Time; Set Fog Density; Set Fog Density Over Time; Set Fog Falloff; Set Fog Falloff Over Time; Set Fog Start Height; Set Fog Start Height Over Time; Set Time Of Day; Set Time Of Day (Hours, Minutes, Seconds); Set Time Of Day (Seconds); Show/Hide Environment
- **Uses context:** Modify Creep
- **One field:** Create Explosion At Point (*Point*); Destroy Effects (*Position*); Pause/Unpause Water Transition (*Water Type*); Set Background Model (*Model*); Set Lighting (*Light*); Set Lighting For Player (*Light*); Set Time of Day Lighting (*Light*); Set Time of Day Lighting For Player (*Light*); Set Water State (*Water State*); Show/Hide Terrain (*Area*)

### Game

- **No input:** Allow Cheat; Disable Achievements; End Game For Player; GameSetNextCampaignIndex; Pause Mission Time; Pause/Unpause All Charges For Game; Pause/Unpause All Cooldowns For Game; Restart Game; Set Game Pausing Allowed; Set Game Speed; Set Global Time Scale; Set Minimum Game Speed; Set Random Seed; Turn Fixed Random Seed On/Off
- **One field:** Add Charge Full Regen Time For Game (*Charge*); Add Charge Remaining Regen Time For Game (*Charge*); Add Charge Used For Game (*Charge*); Add Cooldown For Game (*Cooldown*); Console Command (*Text*); Lock Game Speed (*Lock/Unlock*); Remove Charge Used For Game (*Charge*); Remove Cooldown For Game (*Cooldown*); Set Next Map (*Map*); Set Transition Map (*Transition*)

### General

- **No input:** Action Group; Break; Continue; Critical Section; Custom Script; Do - While; If Then Else; If Then Else-If; Pick Each Integer; Repeat; Repeat Forever; Skip Remaining Actions; Wait; Wait For Condition; Wait For Condition With Maximum Duration; While
- **Uses context:** Wait For Timer
- **One field:** For Each Integer (*Variable*); For Each Real (*Variable*); Modify Variable (Integer) (*Variable*); Modify Variable (Real) (*Variable*); Return (*Value*); Switch (*Value*)

### Leaderboard

- **No input:** Show/Hide All Leaderboards
- **Uses context:** Add Player To Leaderboard; Anchor Leaderboard; Minimize Leaderboard; Move Leaderboard; Remove Player From Leaderboard; Reset Leaderboard Position; Set Leaderboard Column Width; Set Leaderboard Columns; Set Leaderboard Group For Row; Set Leaderboard Groups; Set Leaderboard Item Alignment; Set Leaderboard Item Background Color; Set Leaderboard Item Font Size; Set Leaderboard Item Progress Color; Set Leaderboard Item Progress Range; Set Leaderboard Item Progress Value; Set Leaderboard Item Sort Order; Set Leaderboard Item Text Color; Set Leaderboard Minimize Button Color; Set Leaderboard Player Column; Set Leaderboard Rows; Set Leaderboard Sort Column; Show/Hide Leaderboard; Show/Hide Leaderboard Item Progress Bar; Show/Hide Leaderboard Minimize Button; Turn Leaderboard Minimize Button On/Off
- **One field:** Create Leaderboard (*Name*); Destroy Leaderboard (*Board*); Enable/Disable Leaderboard State (*Players*); Set Leaderboard Item Icon (*Icon*); Set Leaderboard Item Text (*Text*); Set Leaderboard Name (*Text*)

### Melee

- **No input:** Enable/Disable Melee Option For Player; Set Default Melee Options For All Players; Set Starting Resources For All Players; Set Starting Units For All Players; Start Melee AI For All Players
- **One field:** Set Starting Resources For Player (*Race*)

### Objective

- **No input:** Destroy All Objectives
- **Uses context:** Move Objective to Beginning; Move Objective to End; Set Objective Priority; Set Objective State; Set Objective Type
- **One field:** Create Objective (*Text*); Create Objective For Players (*Text*); Destroy Objective (*Objective*); Move Objective to after Objective (*After Objective*); Move Objective to before Objective (*Before Objective*); Set Objective Description (*Description*); Set Objective Players (*Players*); Set Objective Text (*Text*); Show/Hide Objective (*Objective*)

### Ping

- **No input:** Destroy All Pings; Show/Hide Player Pings
- **Uses context:** Attach Ping To Unit; Destroy Ping; Make Ping Face Angle; Set Ping Color; Set Ping Depth; Set Ping Duration; Set Ping Observer Display; Set Ping Scale; Set Ping Use Player Vision; Set Ping Use Unit Team Color; Set Ping Use Unit Visibility; Show/Hide Ping
- **One field:** Move Ping (*Position*); Ping Minimap (*Position*); Set Ping Model (*Model*); Set Ping Players (*Players*); Set Ping Tooltip (*Tooltip*)

### Player

- **No input:** Clear Player Response; Modify Player Property (Integer); Modify Player Property (Real); Pause/Unpause All Charges For Player; Pause/Unpause All Cooldowns For Player; Player Remove All Labels; Set Alliance; Set Alliance (One-Way); Set Alliance Aspect; Set Player Commander Level; Set Player Commander Mastery Level; Set Player Death Timer; Turn Player Flag On/Off
- **One field:** Override Player Option (*Option*); Set Alliance Aspect For Player Group (*Players*); Set Alliance For Player Group (*Players*)

### Portrait

- **No input:** Clear Portrait Animation; Destroy All Portraits; Play Portrait Animation; Set Portrait Mouse Target; Show/Hide Portrait
- **Uses context:** Force Portrait Transition On/Off; Mute/Unmute Portrait; Pause/Unpause Portrait; Set Portrait Channel; Set Portrait Render Type; Set Portrait Size; Set Portrait Team Color; Set Portrait Tint Color; Turn Portrait Background On/Off; Turn Portrait Border On/Off; Turn Portrait Fullscreen On/Off; Turn Portrait Offscreen On/Off; Turn Portrait Transition On/Off
- **One field:** Destroy Portrait (*Portrait*); Hide All Cinematic Portraits (*Players*); Set Portrait Border Texture (*Texture*); Set Portrait Camera (*Camera*); Set Portrait Light (*Light*); Set Portrait Model (*Model*); Set Portrait Model And Play Animation (*Model*); Set Portrait Transition Model (*Model*); Wait For Portrait To Load (*Portrait*)

### Selection

- **No input:** Clear Control Group; Clear Unit Selection; Restore Unit Selection; Select Next Subgroup; Select Previous Subgroup; Store Unit Selection
- **Uses context:** Add Unit Group To Control Group; Add Unit To Control Group; Copy Unit Control Groups; Remove Unit From Control Group; Remove Unit Group From Control Group; Select/Deselect Unit; Select/Deselect Unit Group
- **One field:** Flash Unit Selection (*Unit*)

### Sound

- **No input:** Enable/Disable Soundtrack Continuous; Enable/Disable Soundtrack Shuffle; Mute/Unmute Sound Channel; Pause Sound Channel; Pause Soundtrack; Set All Sound Channel Volumes; Set Sound Channel Volume; Set Sound Factors; Set Soundtrack Delay; Stop All Model Sounds; Stop All Trigger Sounds; Stop Sound Channel; Stop Soundtrack (Current & Queued); Stop Soundtrack (Current); Wait For Sound Durations
- **Uses context:** Pause Sound; Set Sound Volume; Skip To Sound Offset; Stop Sound; Wait For Sound
- **One field:** Insert Sound Channel Digital Effect (*DSP*); Mark Sound For Duration Preload (*Info*); Move Sound (*Position*); Play Sound (*Sound Link*); Play Sound On Unit (*Sound Link*); Play Soundtrack (*Soundtrack ID*); Query Sound Duration (*Info*); Remove Sound Channel Digital Effect (*DSP*); Set Default Soundtrack (*Soundtrack ID*); Set Sound Listener Gender (*Sound Link*); Wait For Soundtrack (*Soundtrack*)

### Tech Tree

- **No input:** Enable/Disable Tech Tree Requirements; Enable/Disable Tech Tree Restrictions; Set Production Cap For Player
- **One field:** Add Upgrade Level For Player (*Upgrade*); Allow/Disallow Ability For Player (*Ability Command*); Allow/Disallow Behavior For Player (*Behavior*); Allow/Disallow Unit For Player (*Unit*); Allow/Disallow Upgrade For Player (*Upgrade*); Set Upgrade Level For Player (*Upgrade*)

### Text Tag

- **Uses context:** Attach Text Tag To Unit; Attach Text Tag To Unit Attach Point; Destroy Text Tag; Pause/Unpause Text Tag; Set Alignment Of Text Tag; Set Background Border Size Of Text Tag; Set Background Image Of Text Tag; Set Background Offset Of Text Tag; Set Color Of Text Tag; Set Enforce Fog Of War Of Text Tag; Set Faded Transparency Of Text Tag; Set Font Size Of Text Tag; Set Gravity Of Text Tag; Set Maximum Size Of Text Tag; Set Position Of Text Tag; Set Text Alignment Of Text Tag; Set Time Of Text Tag; Set Velocity Of Text Tag; Set Visibility Type Of Text Tag; Show/Hide Background For Text Tag; Show/Hide Text Shadow For Text Tag; Show/Hide Text Tag
- **One field:** Create Text Tag (*Text*); Set Edge Image Of Text Tag (*Image*); Set Text Of Text Tag (*Text*)

### Timer

- **No input:** Set Score Timer
- **Uses context:** Anchor Timer Window; Destroy Timer Window; Move Timer Window; Pause/Unpause Timer; Reset Timer Window Position; Set Gap Width For Timer Window; Set Height For Timer Window; Set Style For Timer Window; Set Time Format For Timer Window; Set Timer For Timer Window; Set Timer Window Color; Set Timer Window Image Type; Set Timer Window Progress Color; Show/Hide Timer Window; Show/Hide Timer Window Border; Show/Hide Timer Window Progress Bar; Stop Timer
- **One field:** Create Timer Window (*Title*); Restart Timer (*Timer*); Set Title For Timer Window (*Title*); Start Timer (*Timer*)

### Transmission

- **No input:** Stop All Transmissions; Stop Group Transmissions; Turn Transmission Option On/Off
- **Uses context:** Stop Transmission; Transmission Is Complete; Wait For Transmission
- **One field:** Send Transmission (Simple) (*Sound*); Transmission Comment (Conversation) (*Conversation Line*); Transmission Comment (Sound) (*Sound*)

### Trigger

- **No input:** Add Actions To Action Queue; Clear Action Queue; Pause/Unpause Action Queue; Register Events; Turn Trigger On/Off
- **One field:** Current Trigger Thread SetFlags (*On*); Destroy Trigger (*Trigger*); Run Trigger (*Trigger*); Run Trigger By Name (*Trigger Name*); Send Generic Event (*Event Name*); Stop Trigger (*Trigger*); Wait For Trigger (*Trigger*)

### UI

- **No input:** Add/Remove UI Frame Type For Global Filter List; Clear Alerts; Clear All Tip Alerts; Clear BattleNet Button Offset; Clear Text Messages; Destroy All Tips; Destroy All Tutorials; Destroy HelpItem; Destroy Path Displays For Players; Display Help Page; Enable/Disable Command Type; Enable/Disable Drag Selection; Enable/Disable Help Panel Tech Glossary Button; Enable/Disable Help Panel Tech Tree Button; Enable/Disable Mouse Cursor Auto Hide; Enable/Disable Selection Type; Hide All Custom Menu Dialog Items; Hide Cinematic Text; Hide Text Crawl; Lock Ally Color Setting; Move Boss Bar; Refresh Boss Bar; Set BattleNet Button Offset; Set Boss Bar Current Value; Set Boss Bar Maximum Value; Set Boss Bar Race; Set Help Panel Default Visibility; Set Hero Leader Panel Enabled; Set Minimap Background Color; Set Minimap Bounds; Set Minimum Letterbox Height; Set Next Loading Screen Image Scale; Set Next Loading Screen Text Position; Set Resource Trade Countdown Time; Set Resource Trading Allowed; Set Resource Trading Major Step; Set Resource Trading Minor Step; Set Screen Mode; Show Standard Menu; Show/Hide Achievement Panel; Show/Hide Alert Type; Show/Hide Boss Bar; Show/Hide Game UI; Show/Hide Message Log; Show/Hide Minimap Camera Field of View; Show/Hide Mouse Cursor; Show/Hide UI Frame; Show/Hide World; Unlock Ally Color Setting; Unlock Flyer Helper Display; Unlock Status Bar Display
- **Uses context:** Clear Path Display Waypoints; Create Path Display For Unit; Destroy Path Display; Set Boss Bar Boss; Set Help Item Darkened When Viewed; Set Path Display Color; Set Path Display Destination Unit; Set Path Display Line Tile Length; Set Path Display Line Width; Set Path Display Minimum Linear Distance; Set Path Display Minimum Travel Distance; Set Path Display Minimum Turn Count; Set Path Display Step Midpoint; Set Path Display Step Model Scale; Set Path Display Visibility
- **One field:** Add Path Display Waypoint (*Way Point*); Create Alert At Point (*Point*); For Each UI Frame (*Variable*); Lock Flyer Helper Display (*Display*); Lock Status Bar Display (*Display*); Set Command Type Disabled Message (*TextMessage*); Set Custom Menu Dialog Item Shortcut (*Menu Item*); Set Custom Menu Dialog Item Text (*Menu Item*); Set Game Menu Dialog Item Shortcut (*Menu Item*); Set Game Menu Dialog Item Text (*Menu Item*); Set Next Movie (*Movie*); Set Path Display Abil Class Filter (*Abil Class*); Set Path Display Destination Point (*Destination*); Set Path Display Source Point (*Source*); Set Path Display Source Unit (*Source*); Set Restart Loading Screen Tip (*Help*); Show/Hide Custom Menu Dialog Item (*Menu Item*); Show/Hide Game Menu Dialog Item (*Menu Item*); Show/Hide Help For Unit (*Unit*); Show/Hide Resource (*Resource Type*); Text Message (*Message*); Turn Ability Highlight On/Off (*Command*); Turn Button Highlight On/Off (*Button*)

### Unit

- **No input:** Pause/Unpause All Units
- **Uses context:** Change Owner; Change Unit Damage; Change Unit Height; Clear Cooldowns For Unit; Clear Unit Info; Enable/Disable Experience Gain For Unit; Hide Unit Status Bar; Issue Order; Kill Unit; Load Unit Model; Make Unit Face Angle; Make Unit Face Point; Make Unit Invulnerable; Move Blockers From Unit For Unit Type; Move Inventory Item; Pause/Resume/Cancel Unit Progress Bar; Pause/Unpause Unit; Remove Inventory Item; Remove Unit; Rescue Unit; Reset Movement Speed; Reset Unit Info Button - Item Tooltip; Reset Unit Seed; Revive Unit; Set Unit Custom Value; Set Unit Highlight Cursor; Set Unit Ping Cursor; Set Unit Progress; Set Unit Property; Set Unit Scale; Set Weapon Cooldown Remaining; Share Vision of Unit; Show Unit Status Bar; Show/Hide Unit; Sleep/WakeUp Unit; Unload Unit Model; Wait Until Unit Becomes Idle; Wait Until Unit Group Becomes Idle
- **One field:** Activate Ability Cooldowns (*Ability Command*); Add Ammo To Magazine (*Ability*); Add Item To Inventory (*Item*); Create Cargo Units (*Type*); Create Inventory Item (*Item Type*); Issue Order To Unit Group (*Group*); Make Unit Uncommandable (*Unit*); Move Unit Instantly (*Point*); Open Inventory Container (*Container*); Remove Weapon From Unit (*Weapon*); Replace Unit (*Unit-Type*); Rescue Unit Group (*Units*); Reset Ability Cooldowns (*Ability Command*); Set State Of Unit Filter (*Filter*); Set Unit Command Button Tooltip (*Text*); Set Unit Info Button - Ability Tooltip (*Text*); Set Unit Info Button - Button Tooltip (*Text*); Set Unit Info Button - Item Tooltip (*Text*); Set Unit Info SubTip (*SubTip*); Set Unit Info Text (*Text*); Set Unit Info Tip (*Tip*); Set Unit Model Variation (*Model*); Set Unit State (*Unit*)

### Visibility

- **No input:** Enable/Disable Visibility; Reset Fog of War Alpha; Set Fog of War Alpha; Show/Hide Placement Models
- **Uses context:** Destroy Revealer; Enable/Disable Revealer; Update Revealer
- **One field:** Create Revealer (*Area*); Explore/Unexplore Area (*Area*); Fill Area Visibility (*Area*); Reveal Area (*Area*)
