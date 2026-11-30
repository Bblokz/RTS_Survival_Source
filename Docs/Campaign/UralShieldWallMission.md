# Ural Shield Wall

The Resistance starts in a crater west of the Shield. Engineers extend the old ore siding to Gustav’s platform. The player then escorts two shell convoys from the depot to the railhead. Gustav opens the central gate, and the breakthrough force passes through it. The northern magnetite shelf and the southern claim beside the hostile Free Miners give the player two expansion choices. [Editable mission layout](../../../MapDesigner/maps/ural_shield_wall.layout.json)

## Tank traps and minefields

Three separate Soviet hedgehog formations mark the approach to the Shield. The northern battery curve has 15 large tank traps, the central curve has 13, and the shorter stretch above the south gate has six. Each trap's placement point is 50 m from the nearest outer face of the Shield. Gaps between formations preserve access to the gates and the Free Miners' routes.

On the Resistance side of each formation, amber markers on the mission overview identify Soviet light anti-tank minefields. Each marker has a corresponding `Rus_AnitTank_LightMineField` actor in the Unreal level. The layout uses the catalogued large hedgehog for the visible trap and its ground footprint. Damage and clearance still need a gameplay test. [Updated mission overview](../../../MapDesigner/out/ural_shield_wall/mission_overview.png)

## Pillar positions on the Shield

Five concrete pillars project from the Resistance-facing side of the wall. Each supports a sandbagged deck **3 m below the wall crown**. From the middle of the sandbag line, the defenders can turn back toward the wall and reach a ladder at the rear centre of the deck. Its upper landing opens onto the crown and connects to the **6 m patrol walkway**. Defenders can use the ladder in either direction. There is no ground entrance to a pillar.

| Position, north to south | Where to look | Deck and occupants |
|---|---|---|
| North bazooka pillar | Between the north garrison tower and the north B‑4 battery | Large deck with four Hazmat bazooka soldiers |
| North DShK pillar | Between the north wicket and the central garrison tower | Small deck with one DShK and one Mosin rifleman behind it |
| Central bazooka pillar | Between Gustav’s gate and the central B‑4 battery | Large deck with four Hazmat bazooka soldiers |
| South DShK pillar | South of the south gate | Small deck with one DShK and one Mosin rifleman behind it |
| South bazooka pillar | Between the south DShK pillar and the south B‑4 battery | Large deck with four Hazmat bazooka soldiers |

The **large deck** has 21 m of frontage and projects 11 m. Two sandbag sections shelter four individually placed Soviet Hazmat bazooka soldiers, two on each side of the centreline. The **small deck** has 12.2 m of frontage and projects 10.4 m. The DShK pit sits forward, behind a sandbag section. One Mosin soldier stands behind the pit and to the side of the ladder landing. Across all five positions this gives **12 Hazmat soldiers, two DShKs, two Mosin riflemen and five ladders**. [Pillar plans and ladder section](UralShieldWallPillars.png)

## Crown patrols and wall batteries

The Shield is about 20 m wide. Three garrison towers extend its Soviet side. Each has a 42 × 44 m roof, two concrete barracks and separate rally points. A request for a replacement patrol uses an idle barracks. Six Mosin soldiers muster and move onto the walkway three abreast. The patrol route follows the three battery curves and crosses above the gate passages. Once Gustav destroys the central span, patrols turn back at the breach.

Each of the three semicircular batteries holds two concrete B‑4 pits with a rifle squad split between two sandbag positions. The batteries open onto Soviet ground. The platform marker for Gustav is 180 m from the nearest Shield face, 231 m from the central gate and 244 m from the nearest B‑4 pit. The pit’s base game range is 121 m.

A dedicated Soviet railway enters from the south border, 23 m west of the tank works track and 46 m west of the flight camp track. It runs parallel to both, then makes one broad curve toward the central battery. The 845.5 m route ends at a buffer stop directly behind the two B‑4 pits. In the Unreal Outliner, select `Train route battery_artillery_rail` to inspect the movement spline. [Railway and neighbouring freight lines](UralShieldWallArtilleryRoute.png)

The final 160 m are level and straight. An editor fit check connected the game's `BP_Train_Soviet_Howitzer` to the saved spline and measured 64.1 m across its locomotive and gun wagon. At the berth marker, the locomotive has 18.5 m to the buffer and the wagon has 77.4 m to the rear limit. The starting berth is empty. [Howitzer train fit check](UralShieldWallArtilleryFit.png)

## Bases behind the wall

The motor rifle depot has two train berths. The heavy tank works and northern flight camp have three each. Every berth provides 160 m of straight track for a 148 m train. Two travelling gantries per station unload the flatcars onto the base-side platform. The motor depot receives vehicle spares, the works receive steel and machine parts, and the flight camp receives aircraft supplies. Its freight line skirts the eastern shore of the tundra pool.

### Flight camp landing pads

South of the polar runway, the flight camp has a separate 100 × 92 m fenced apron for six Soviet transport pads. Each pad uses the intro mission’s 21 × 21 m `SM_LandingPad_Soviet` mesh. The north row is A1–A3 and the south row B1–B3, west to east. Each row reuses the intro’s painted numbers 1–3. A branch from the camp road enters a 9.5 m opening in the west airport wire fence and runs between the rows. The MapDesigner layout records the mesh, material and arrival marker for each pad. [Airfield close-up](UralShieldWallAirfield.png) · [Intro mission asset placement](../../Tools/IntroMission/landing/landing_build.py)

## Implementation status

Open `/Game/RTS_Survival/Maps/GerMissions/Ger_UralShieldWall` in Unreal. The level was built from `RTS_ToCopyMap`. Its 1,631 × 1,127 m landscape uses `M_UralShield_Tundra` for heath, slate, thaw mud and ballast. The map contains the wall and towers, five crewed pillar decks with two-way ladder links, six B‑4 pits, three freight stations with six cranes, and six fenced landing pads.

The editor checks cover saved geometry, rail alignment and rolling-stock clearance. In-game train dispatch, animated cargo transfers, patrol replacement, ladder traversal with a full crew and the scripted Gustav breach still need gameplay verification or mission scripting.
