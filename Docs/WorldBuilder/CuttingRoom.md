# The cutting room

The Films tool of the world builder is a full screen with a horizontal timeline (sketch D, chosen 2026-12-26). It replaces the
narrow Films panel.

## The screen (1920 x 1080)

`UW_WorldBuilderCuttingRoom` lies between the toolbar (76 high) and the status bar (34) of the builder. The panels are steel frames with a gap of 6.

- Left (462 wide) the **Library**: a search box, a button for each row of the timeline, and one list with titles, voices, music, sounds and
  effects. A sound has a play button. A line is dragged to the timeline, or to the picture for an explosion or a fire at that place; a double
  click adds it at the playhead.
- Middle **the picture**: the game itself, drawn only in this part of the screen (`ULocalPlayer::Origin` and `Size`,
  `UWorldBuilderPictureFrame`), in the shape of the whole screen, with the titles of the film over it. The camera flies here as elsewhere
  in the builder. A yellow rim means that it shows the film.
- Right (462 wide) a small **map** with the numbered cameras (`UWorldBuilderFilmMap`), and below it the settings of what is chosen. The
  numbers and the places of effects can be dragged, on the map and in the picture; Shift moves only the end of a shot.
- Below (424 high): the open film and the list of films, the tools, and **the timeline**: ruler with flags, Camera, Titles, Voices, Music,
  Sounds, World, and a bar with the whole film. Pieces that overlap lie below each other, and their row takes height from the others,
  so that each keeps its name. "Show all" and the bar end with the film: a long music track that goes on does not count.

`Restore` gives the game the whole screen again. It runs when the tool changes, when something else needs the screen, while a map is saved
(the preview picture), and when the builder closes: the player and with it the small picture would outlive the level.

The camera stays where it is when the screen opens, because a new shot begins with what the player sees. It follows the film after
playing, scrubbing or adding something, until the player moves it.

| Key | What |
|---|---|
| Space, Shift + Space | stops a sound of the list that is heard, otherwise play or stop; play on the whole screen |
| V, B, N | arrow, blade, magnet (Alt: without the magnet for now) |
| C, F | new shot from this view, flag at the playhead |
| K | cut at the playhead: the chosen piece, or else the shot there |
| [ and ] | start or end the chosen shot with this view |
| Home, End, Page Up, Page Down | to the start, the end, the edge before or after |
| Delete, Ctrl + D, Ctrl + Z, Ctrl + Y | as elsewhere |
| Escape, short right click | closes a menu, ends a drag, stops a sound of the list, stops playing, puts the blade away, lets go of what is chosen |
| Wheel, Shift + wheel, middle button on the timeline | zoom, scroll, drag along |

## Data

- A film is still not saved as such. Its shots have its number (`FWorldBuilderShot::Flight`), and so have its pieces
  (`FWorldBuilderMission::FilmClips`) and flags (`FilmMarkers`).
- Shots follow each other without gaps; the film lasts as long as they do. Pieces have a start of their own and stay there when shots
  change. What goes on behind the last shot is not played.
- `BlendSeconds` of a shot is how long the camera comes over from the shot before it; 0 is a hard cut.
- The blade gives each half of a shot its part of the way (`WayStart`, `WayEnd`), so that together they move as the whole did.
  The map, the pictures and the settings show the views that such a half really begins and ends with (`WorldBuilderShots::GetStartView`,
  `GetEndView`). Changing one of them first gives the half a way of its own (`MakeWhole`).
- The file gets a new section and version 12 only when a map uses something of this: `WorldBuilderFilmClips::GetNeedsTimelineGame`.
  Older games refuse such a map instead of playing it wrongly. Other maps are written as before.
- A sound is saved by its id in `DA_WorldBuilderSounds`. Sounds of the player: `OwnSounds.md`. A map with a sound that the game does not have plays without it.

## Playing

- `UWorldBuilderFilmShow` plays everything but the camera, from a clock that somebody else keeps: the preview of the builder, or the
  camera tour of the game in a match. In co-op each PC plays from its own copy of the map, as with the camera.
- Light and fog of a film last until the film ends. What has to stay is for triggers, which co-op can tell to a player who comes later.
- Skipping a film stops its sounds and brings the light back.
- A paused game stops the camera tour, so it stops the rest too; both go on at the time that the clock has reached by then.
- The music of the game is silent while a film has music of its own. Sounds keep their sound class, so the volume settings count.

## Parts

| Part | What |
|---|---|
| `Document/WorldBuilderFilmClip` | pieces, flags, limits, and what they do at a time |
| `Document/WorldBuilderFilmTimeline` | the edits as plain functions: magnet, blade, trim, move, lanes |
| `Editor/WorldBuilderFilmEditor` | what is open and chosen, drags, commands with undo |
| `Editor/WorldBuilderTimelineView` | zoom and scroll |
| `Editor/WorldBuilderFilmLibrary` | the list at the left and its search |
| `Catalog/WorldBuilderSoundList` | the sounds, with lengths and wave shapes; `Tools/WorldBuilder/wb_sound_list.py` fills it |
| `Play/WorldBuilderFilmCues`, `WorldBuilderFilmShow` | playing |
| `Play/W_WorldBuilderFilmTitles`, `WorldBuilderTitleText` | the titles |
| `UI/WorldBuilderTimeline` | draws the timeline and turns the mouse into commands |
| `UI/W_WorldBuilderCuttingRoom` | the screen; `_Layout`, `_Library`, `_Popup` and `_Settings` are its parts |
| `UI/WorldBuilderPictureFrame`, `WorldBuilderShotPictures`, `WorldBuilderFilmMap` | the small picture of the game, the pictures on the shots, the small map |
| `Editor/WorldBuilderFilmPreview` | the film at the playhead: view, titles, light, sounds and effects in the builder |
| `Editor/WorldBuilderFilmHandles` | what can be dragged in the picture and on the small map |
| `Editor/WorldBuilderController_Film` | keys and mouse of the cutting room, and a film on the whole screen |
| `Play/WorldBuilderMatchFilm` | the film in a match, on the clock of the camera tour |

## Tests

- Unit tests: `RTS.WorldBuilder.Film*`, `RTS.WorldBuilder.Films.*`, `RTS.WorldBuilder.Timeline*`, `RTS.WorldBuilder.TitleText*`.
- The builder test opens the screen, searches, adds a piece of every kind, cuts, plays and leaves (`WorldBuilderEditorTest_CuttingRoom.cpp`);
  the play test then sees that film as the intro of the mission.

## Icons and sounds

- `Tools/WorldBuilder/EditorIcons/wb_film_icons.py` draws the flat icons; `wb_import_icons.py` with `build_buttons("Film")` imports them.
- `Tools/WorldBuilder/wb_sound_list.py` chooses the sounds by rules and measures them; run `audit()` first, then `build()`. New sounds need
  the ids of the old ones to stay: an id is made from the path, so a moved sound is a new one.

## Stopping sounds

Always stop a sound of a film with `WorldBuilderSoundFinder::Stop`. The engine makes the world settings the owner of a sound without a place, and
`DestroyComponent` lets a sound with an owner play on to its end: sounds went on behind the end of the film and stacked with every replay.
Sounds stop at the end of the last shot, in the builder and in a match (0.2 s fade there), also when their piece is longer.
`RTS.WorldBuilder.FilmSound` asks the mixer itself; it needs `WB_SOUND=-deterministicaudio` and says so without it. The builder and mission
tests check the same with that switch.
