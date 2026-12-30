# Sound directions for the Purple Death

The owner will open one big board. In every row they hear today's sound and new directions, and pick one. You make the new directions
for your rows. Work in `D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathSoundBoard`.

**The faction:** a living growth and its creatures: viruses, bacteria and worms grown to the size of tanks. Second World War setting.
Plum-black wet flesh, black volcanic glass armour, glass heads with a dangerous red thread inside, ivory horn. Heavy, physical, threatening,
believable. Not cute, no synth beeps, no science-fiction lasers, no neon. The game is an RTS: the camera is far, dozens of units sound at once,
so a sound needs a clear shape and must bear repeating.

## The five families
| | Name | Made of |
|---|---|---|
| A | Flesh | Muscle, sinew, fluid. The path of today, but built from **recordings** (mud, leather, flesh hits, water, bones), richer than today |
| B | Glass | Volcanic glass and glass vessels: struck, rubbed, singing, cracking, shattering |
| C | Swarm | Many small hard bodies: clicks, scraping legs, rattles, insect logic |
| D | Leviathan | One huge animal far below: whale-like glides, pressure, breath, space |
| E | Stolen | What it has eaten: engines, steel, radios, bells, horns, human throats, played by something that does not understand them |

Rows marked `new` get four of the five: leave out the family that suits that row least. All others get all five.
A family keeps its character through all your rows, so the owner can take one family for the whole faction or mix.

## The one big risk
Five seeds of one recipe. Nobody can listen while you work, so guard it by construction: **the directions of a row differ in source material and
mechanism, not in parameters**. Today's sounds are all built from `thump`, `blup`, `creak`, `gurgle` of `pd_sounds.py`; a direction built mainly from those sounds like today.
Within one direction the slots must be a family but not the same sound: warning, strike and death each need their own shape.
Design each sound as a sound designer does: transient, body, tail, one detail that is remembered; pitch and rhythm that tell what happens.
Write down for yourself what the thing does second by second, then build that.

## Files
- `catalog.py`: your rows (`agent` = your number), with length, timing and what each slot is. The timing notes are hard: they are from the game.
- `kit.py`: tools (read it first). `from kit import *`. Recordings by name: `k.pick(rng, "door_creak_long*")`, `k.raw(name)`; all 640 are in
  `D:/UE5Projects/RTS_Survival/Saved/Paris/death2/sound/raw/` (list it once). Ready layers of flesh and stone are in `pd_danger.py` (`wet`, `sucking`, `leather`, `bone`, `stone`, `soil`).
- You write **one module of your own**, `dir_<your number>.py` (split it into `dir_<n>_x.py` parts if you like, joined in one `D`). Change no other file.
```python
from kit import *
D = {"nest_hit": {"B": dict(
    name="Black goblet",                                  # 2 or 3 words, unique in the row
    line="A thick glass vessel is struck; when it hurts, it cracks.",   # what the owner HEARS, one plain sentence, no jargon, no hype
    made="struck glass, cracking ice",                    # source material, a few words
    slots=dict(shielded=make1, wound=make2, ...))}}       # make(rng) -> mono array, 48 kHz; lambdas are fine
if __name__ == "__main__": render("dir_1", sys.argv[1:])
```
- `python dir_1.py [row[/family[/slot]]]` renders (6 workers) into `Saved/PurpleFaction/sounds/new/`. `python check.py <row ...> --sheet` judges, and draws `sheets/<row>.png`.
- `k.level(x, db)` / `put(buf, x, at, db)` set the loudest 50 ms of a layer: 0 is the top, -6 clearly behind, -14 a bed. The end level of the file is set for you.
- Loops: write on a ring of exactly the slot's length (`put(..., ring=True)`, `space(..., ring=True)`, `k.seamless(x, seconds)` for recordings, `ring=True` in `swarm`/`clicks`/`grains`; `freeze` is a ring already). No single event that stands out unless the timing asks for it: it comes round every few seconds.

## Done means
1. Every slot of every direction exists; `check.py <your number>` gives no FAIL and no MISSING.
2. No NEAR left between two new directions or between a direction and today's sound, unless you can say why it is right.
3. You **looked at the sheet of every row** (Read the png) and what you see fits the description: attack where it should be, a tail that dies, no wall of noise, no empty stretch, slots that differ.
4. Your description says what is really in the sound. If a direction is weak, make it again instead of praising it.

## Rules
- Nothing goes into `Content/`, no Unreal editor, no commits, no downloads, no paid services. Do not start other agents.
- Keep any one command under about a minute: render and check per row; run independent rows side by side, but never more than two renders at once (three other agents share this PC).
- Two or three rounds per row is the right amount. Finish all rows first, then improve the weakest.

Report at the end, short: rows done, what check says, the two or three directions you find strongest and those you doubt, anything odd you found.
