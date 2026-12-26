# Sounds that players import

Players use their own sound files in the films of the cutting room (design B with the window of A, chosen 2026-12-26). For films only;
triggers do not know them yet.

## For the player

- Tab **Mine** in the library: the imported sounds, a place to drop files, "Choose files", and how full the map is.
- Files dropped on the timeline become sounds and pieces there, one after another, as one step of undo. The row under the mouse decides
  whether a file is a voice, music or a sound; anywhere else the builder guesses it from the name, the length and the silences.
- An import trims the silence at both ends and makes the sound as loud as those of the game.
- A double click on an imported sound opens a window: trim, fade, name, row, volume. As long as the game runs it works with the file itself, so
  what was cut off can come back; later with the sound as it is in the map.
- wav, ogg, mp3, flac, m4a, aac and wma. All but wav and ogg are read by Windows; Windows N needs the Media Feature Pack.

## Data

- The sounds are **inside the map file** (`FWorldBuilderMission::OwnSounds`), so sharing a map shares them. Co-op needs the same file on
  both PCs already, so nothing is sent.
- Packed as Opus with the libOpus of the engine: packets of 20 ms, 48 kHz. Voices 48 kbit/s, music up to 112, sounds up to 96.
- Limits (`WorldBuilderOwnSoundLimits`): 24 MB for a map, 100 sounds, 10 minutes for one.
- The id is `own:` with the SHA-1 of what is heard, so the same sound is never in a map twice, and a damaged one is found on loading.
- Section 25 and file version 13, only for a map with own sounds; others are written as before. Older games refuse such a map.
- `FWorldBuilderSoundData` never changes and is shared: undo, copies of the map and films keep a pointer, not 24 MB.

## Parts

| Part | What |
|---|---|
| `Document/WorldBuilderOwnSound`, `WorldBuilderOwnSoundFile` | a sound of the map, its limits, and its section of the file |
| `Sounds/WorldBuilderSoundReader` | a file to samples; `_Windows` has Media Foundation (delay-loaded) and the file window |
| `Sounds/WorldBuilderSoundEdit` | finding silence, cutting, fades, loudness, guessing the row |
| `Sounds/WorldBuilderSoundCodec` | samples to packets, and unpacking while playing |
| `Sounds/WorldBuilderSoundImport`, `WorldBuilderSoundChange` | the work on other threads, for new files and for the window |
| `Sounds/WorldBuilderSoundFinder` | finds and plays a sound, imported or of the game; everything that has a sound id asks it |
| `Sounds/WorldBuilderOwnSoundWave`, `WorldBuilderSampleWave` | what the audio mixer plays: out of the map, and in the window |
| `Editor/WorldBuilderSoundImports` | puts finished files into the map, in order and only into the map they were meant for |
| `UI/WorldBuilderFileDrop` | takes files that are dragged out of Windows |
| `UI/W_WorldBuilderCuttingRoom_OwnSounds`, `W_WorldBuilderSoundWindow`, `WorldBuilderSoundTrim` | the tab, the window and its wave |

## Tests

Unit tests with "Sound" in the name, among them real files (`Tests/Sounds`). The builder test makes its own wav files, imports, drops, trims and
undoes them; the play test and the co-op test check that each PC can play them out of its own map. `WB_SOUND=-deterministicaudio` runs
`wb_test.sh` with the real mixer and no loudspeaker.

## Found by the review of 2026-12-26

- The window only works from the original file while that is still the recording that was imported (`FWorldBuilderSoundOrigin::Fingerprint`); otherwise from the sound in the map.
- A drop snaps at the moment of the drop, so another film or playhead does not move it while the files are read.
- A drop that finds both the map and the timeline full gives both reasons.
- A wav with two channels follows its speaker layout.

Tests: `WorldBuilderOwnSoundAttackTests.cpp`.
