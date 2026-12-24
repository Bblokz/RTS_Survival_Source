# World builder: what to try (24 December 2026)

**Start:** `D:\UE5Projects\RR_WorldBuilder\StagedBuilds\Windows\RTS_SurvivalShippingMapTests.exe`, then WORLD BUILDER in the main menu.

Everything is committed on the branch `world-builder`. Nothing is pushed or merged.

## New this night

**Triggers**
- Fly the camera in the middle of a match (make the flight under Intro: "Part of" a flight), and show a title
- Set the text of the end screen
- Drop a crate with resources for a player
- Call a minefield, flare curtain, fire barrage or paratroopers
- Give a player a strike as a button
- React when something is captured, or check who holds it

**Trigger screen**
- Search, and "Uses": which triggers use this region, force or variable
- Copy triggers to another map
- New templates: hold out, escort, hidden enemies, boss wave
- "Play, starting with this trigger", and afterwards "Last match": what ran, when, and which condition was false

**Objects:** 56 new ones, such as ore stations, a power station, a field hospital, ice blocks and glasshouse props

## Please try these yourself

1. Open a mission map, choose a trigger, press **Play, starting with this trigger**, play a little and go back. Is "Last match" useful?
2. Put a camera flight and a title in a match: is the pace right?
3. Look at a minefield, a fire barrage and paratroopers called by a trigger. The tests see that they work, but nobody has looked at them.
4. Place some of the 56 new objects. The tests place them all; whether they look good is up to you.

Everything above was also tested automatically: 516 unit tests, whole matches in the package, and matches with two players.

## Good to know

- Flights, titles and given strikes work on mission maps, not on co-op maps. Skirmish maps have no triggers.
- The Soviets have no flare curtain and no fire barrage; the map check says so.
- Parachuted squads do not patrol; other landed units do.
- In co-op both players need the same map file.
- I listed lookout towers and trenches as new, but they were already in the palette.
- Left out: giving units to another side, and giving technologies.

## Seen in the game itself, not changed

- The large radixite crystal, the radixite crater, the broken water tank and the five-storey block die but do not fall down.
- Berlin co-op cannot start when another program uses network port 7777. The fix is on the world builder branch only, not in main.
