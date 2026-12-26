// Copyright (C) Bas Blokzijl - All rights reserved.

// What the tutorial of the editor says.

#include "WorldBuilderTutorial.h"

#define LOCTEXT_NAMESPACE "WorldBuilderEditorTutorial"

namespace WorldBuilderEditorTutorialPrivate
{
	FWorldBuilderTutorialChapter MakeScreen()
	{
		return {LOCTEXT("Screen", "The screen"), NullOpt, {
			{TEXT("View"), LOCTEXT("ScreenLookAround", "Look around"),
				LOCTEXT("ScreenLookAroundText",
				        "W, A, S, D, the arrows or the right mouse button move the camera. Q, E or the middle mouse "
				        "button turn it. The wheel zooms. A click on the small map takes you there.")},
			{TEXT("Tutorial"), LOCTEXT("ScreenTheParts", "The parts"),
				LOCTEXT("ScreenThePartsText",
				        "On top are the tools and commands. On the left are the settings of the chosen tool. The bar at "
				        "the bottom shows what the mouse and the keys do at this moment. Tab hides the left side.")},
			{TEXT("View"), LOCTEXT("ScreenViewV", "View (V)"),
				LOCTEXT("ScreenViewVText",
				        "Shows where vehicles cannot drive (P), grid lines (L), and hides layers such as objects or "
				        "lights. With Snap to grid (N) things land on the grid; hold Alt to place one freely.")},
			{TEXT("Map"), LOCTEXT("ScreenCameraPlaces", "Camera places"),
				LOCTEXT("ScreenCameraPlacesText",
				        "Ctrl + F1 to F4 remembers a view of this map, and F1 to F4 goes back to it.")},
			{TEXT("Undo"), LOCTEXT("ScreenUndoAndRedo", "Undo and redo"),
				LOCTEXT("ScreenUndoAndRedoText",
				        "Ctrl + Z takes back what you did on the map, one step at a time. Ctrl + Y does it again.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeFirstMap()
	{
		return {LOCTEXT("FirstMap", "Your first map"), NullOpt, {
			{TEXT("New"), LOCTEXT("FirstMapNewMap", "1. New map"),
				LOCTEXT("FirstMapNewMapText",
				        "Choose the kind of map first. Skirmish: every side has a base. Co-op: two players against the "
				        "base of an enemy whose faction you choose. Mission: one player against forces and with "
				        "objectives that you make.")},
			{TEXT("Terrain"), LOCTEXT("FirstMapGround", "2. Ground"),
				LOCTEXT("FirstMapGroundText",
				        "Shape hills with Terrain, then paint the ground with Paint.")},
			{TEXT("Starts"), LOCTEXT("FirstMapStarts", "3. Starts"),
				LOCTEXT("FirstMapStartsText",
				        "Place a start for every side. The map check tells you how many the map needs, and what each "
				        "start needs near it.")},
			{TEXT("Objects"), LOCTEXT("FirstMapThings", "4. Things"),
				LOCTEXT("FirstMapThingsText",
				        "Place trees, houses, resource fields and roads. Keep room for the bases and ways for tanks.")},
			{TEXT("Check"), LOCTEXT("FirstMapCheckAndPlay", "5. Check and play"),
				LOCTEXT("FirstMapCheckAndPlayText",
				        "The check lists what is missing. Play saves the map and starts it.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeTerrain()
	{
		return {LOCTEXT("Terrain", "Terrain"), EWorldBuilderTool::Sculpt, {
			{TEXT("Raise"), LOCTEXT("TerrainRaiseAndLower", "Raise and lower"),
				LOCTEXT("TerrainRaiseAndLowerText",
				        "Hold the left mouse button on the ground. Shift does the opposite, Ctrl smooths. Ctrl + wheel "
				        "changes the size of the brush.")},
			{TEXT("Flatten"), LOCTEXT("TerrainSmoothFlattenRoughen", "Smooth, flatten, roughen"),
				LOCTEXT("TerrainSmoothFlattenRoughenText",
				        "Flatten makes the ground as high as the place where you begin the stroke. Bases need flat "
				        "ground.")},
			{TEXT("Ramp"), LOCTEXT("TerrainRamp", "Ramp"),
				LOCTEXT("TerrainRampText",
				        "Click both ends of the ramp. The third click lays it. The right mouse button starts over.")},
			{TEXT("CliffUp"), LOCTEXT("TerrainCliffs", "Cliffs"),
				LOCTEXT("TerrainCliffsText",
				        "Lift or sink the ground by a set height, with steep sides that vehicles cannot climb. Make a "
				        "ramp to give them a way up.")},
			{TEXT("SquareBrush"), LOCTEXT("TerrainRoundOrSquare", "Round or square"),
				LOCTEXT("TerrainRoundOrSquareText",
				        "The outline on the ground shows what the brush touches.")},
			{TEXT("FlattenAll"), LOCTEXT("TerrainFlattenTheMap", "Flatten the map"),
				LOCTEXT("TerrainFlattenTheMapText",
				        "Makes the whole map flat again. Ctrl + Z brings the hills back.")}
		}};
	}

	FWorldBuilderTutorialChapter MakePaint()
	{
		return {LOCTEXT("Paint", "Paint"), EWorldBuilderTool::Paint, {
			{TEXT("Paint"), LOCTEXT("PaintBrush", "Brush"),
				LOCTEXT("PaintBrushText",
				        "Choose a ground and paint with the left mouse button. Each landscape has its own grounds; choose "
				        "the landscape in Map settings.")},
			{TEXT("Fill"), LOCTEXT("PaintFillAreaK", "Fill area (K)"),
				LOCTEXT("PaintFillAreaKText",
				        "Fills the ground up to the slopes around it with one click. The slider sets how steep a slope "
				        "must be to stop it.")},
			{TEXT("Slopes"), LOCTEXT("PaintPaintSlopes", "Paint slopes"),
				LOCTEXT("PaintPaintSlopesText",
				        "Gives every slope of the map that is steeper than the slider the chosen ground, such as rock.")},
			{TEXT("Fill"), LOCTEXT("PaintFillTheMap", "Fill the map"),
				LOCTEXT("PaintFillTheMapText",
				        "Paints everything with the chosen ground. A good first step.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeObjects()
	{
		return {LOCTEXT("Objects", "Objects"), EWorldBuilderTool::Objects, {
			{TEXT("Objects"), LOCTEXT("ObjectsPlace", "Place"),
				LOCTEXT("ObjectsPlaceText",
				        "Click a picture, then the map. Drag for a row: walls and fences join end to end. Shift makes the "
				        "row straight. The right mouse button stops.")},
			{TEXT("Deselect"), LOCTEXT("ObjectsSelect", "Select"),
				LOCTEXT("ObjectsSelectText",
				        "Click a thing, or drag a box around several. Select alike takes everything of the same kind.")},
			{TEXT("TurnRight"), LOCTEXT("ObjectsChange", "Change"),
				LOCTEXT("ObjectsChangeText",
				        "Hold R to turn, S to scale, G to move. The arrows, arcs and blocks around the thing do the same "
				        "with the mouse.")},
			{TEXT("Copy"), LOCTEXT("ObjectsCopyCutAndPaste", "Copy, cut and paste"),
				LOCTEXT("ObjectsCopyCutAndPasteText",
				        "Ctrl + C, X and V. Paste puts it at the mouse. Ctrl + D places a second one at once. This also "
				        "works for lights and local fog.")},
			{TEXT("Paint"), LOCTEXT("ObjectsScatter", "Scatter"),
				LOCTEXT("ObjectsScatterText",
				        "Ctrl + click several pictures to paint with all of them, for a forest for example. Shift erases. "
				        "Save set keeps the choice.")},
			{TEXT("FactCrushHeavy"), LOCTEXT("ObjectsSignsOnThePictures", "Signs on the pictures"),
				LOCTEXT("ObjectsSignsOnThePicturesText",
				        "They show whether a thing can be destroyed, whether it gives cover, and which vehicles drive "
				        "over it.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeUnits()
	{
		return {LOCTEXT("Units", "Units"), EWorldBuilderTool::Units, {
			{TEXT("Units"), LOCTEXT("UnitsBuildingsDefencesAndUnits", "Buildings, defences and units"),
				LOCTEXT("UnitsBuildingsDefencesAndUnitsText",
				        "They stand on the map when the match begins. Choose first who the new ones belong to.")},
			{TEXT("PlayerUnits"), LOCTEXT("UnitsOwner", "Owner"),
				LOCTEXT("UnitsOwnerText",
				        "Select a unit to change its owner. In a skirmish the units of a player come only when somebody "
				        "plays at that start.")},
			{TEXT("KindMission"), LOCTEXT("UnitsEnemy", "Enemy"),
				LOCTEXT("UnitsEnemyText",
				        "On mission and co-op maps units can also belong to the enemy. Objectives and triggers can name "
				        "each of them.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeDoodads()
	{
		return {LOCTEXT("Doodads", "Decals and doodads"), EWorldBuilderTool::Doodads, {
			{TEXT("Doodads"), LOCTEXT("DoodadsOnlyToLookAt", "Only to look at"),
				LOCTEXT("DoodadsOnlyToLookAtText",
				        "Marks on the ground and small props make a place look used. They do not stop units and give no "
				        "cover.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeRoads()
	{
		return {LOCTEXT("Roads", "Roads"), EWorldBuilderTool::Roads, {
			{TEXT("Roads"), LOCTEXT("RoadsLayARoad", "Lay a road"),
				LOCTEXT("RoadsLayARoadText",
				        "Choose a kind of road and click its points. The right mouse button finishes it. Shift + click "
				        "begins on another road and joins it.")},
			{TEXT("RoadCobbles"), LOCTEXT("RoadsChangeARoad", "Change a road"),
				LOCTEXT("RoadsChangeARoadText",
				        "Click a road to select it and drag its points. Click it again to add a point. Del deletes the "
				        "chosen point.")},
			{TEXT("LevelRoad"), LOCTEXT("RoadsLevelTheGround", "Level the ground"),
				LOCTEXT("RoadsLevelTheGroundText",
				        "Makes the ground under the road even, so that it does not follow every bump.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeStarts()
	{
		return {LOCTEXT("Starts", "Start positions"), EWorldBuilderTool::Starts, {
			{TEXT("Starts"), LOCTEXT("StartsPlace", "Place"),
				LOCTEXT("StartsPlaceText",
				        "Click the map for each start and turn it with R. The headquarters appears there and needs flat, "
				        "free ground around it.")},
			{TEXT("PlayerUnits"), LOCTEXT("StartsWhoStartsWhere", "Who starts where"),
				LOCTEXT("StartsWhoStartsWhereText",
				        "The names over the starts say whose they are. On a co-op map the first two are the players and "
				        "the third is the enemy base. Swap places changes two of them.")},
			{TEXT("Check"), LOCTEXT("StartsResources", "Resources"),
				LOCTEXT("StartsResourcesText",
				        "Harvesters need fields near each start. The map check says when a start lacks them.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeLight()
	{
		return {LOCTEXT("Light", "Light and fog"), EWorldBuilderTool::Light, {
			{TEXT("Light"), LOCTEXT("LightSunAndFog", "Sun and fog"),
				LOCTEXT("LightSunAndFogText",
				        "Direction, height and brightness of the sun, and the fog over the whole map. Reset goes back to "
				        "the light of the landscape.")},
			{TEXT("Light"), LOCTEXT("LightLights", "Lights"),
				LOCTEXT("LightLightsText",
				        "Lamps, searchlights and fires. They can flicker or pulse. One that is off at the start waits for "
				        "a trigger.")},
			{TEXT("LocalFog"), LOCTEXT("LightLocalFog", "Local fog"),
				LOCTEXT("LightLocalFogText",
				        "A patch of fog, smoke or dust with its own colour and wind. Drag its corners to change its size.")},
			{TEXT("View"), LOCTEXT("LightFakeCloudsAndSounds", "Fake clouds and sounds"),
				LOCTEXT("LightFakeCloudsAndSoundsText",
				        "Shadows of clouds that move over the ground, and sounds in the background.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeMapSettings()
	{
		return {LOCTEXT("MapSettings", "Map settings"), EWorldBuilderTool::Map, {
			{TEXT("Map"), LOCTEXT("MapSettingsNameAndDescription", "Name and description"),
				LOCTEXT("MapSettingsNameAndDescriptionText",
				        "Players see them in the list of maps.")},
			{TEXT("KindSkirmish"), LOCTEXT("MapSettingsKindOfMap", "Kind of map"),
				LOCTEXT("MapSettingsKindOfMapText",
				        "You can change it later. Nothing is lost: what the new kind does not use stays in the file.")},
			{TEXT("Paint"), LOCTEXT("MapSettingsLandscape", "Landscape"),
				LOCTEXT("MapSettingsLandscapeText",
				        "The kind of ground and light. Changing it keeps the shape of your map.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeMirror()
	{
		return {LOCTEXT("Mirror", "Mirroring"), NullOpt, {
			{TEXT("Mirror"), LOCTEXT("MirrorMirroringM", "Mirroring (M)"),
				LOCTEXT("MirrorMirroringMText",
				        "While it is on, what you do is copied to the other sides, for a fair map. Mirror options says what is copied.")},
			{TEXT("MirrorOptions"), LOCTEXT("MirrorMirrorOptions", "Mirror options"),
				LOCTEXT("MirrorMirrorOptionsText",
				        "Choose how the sides are copied: turned or flipped, two or four. Mirror once copies the finished "
				        "half of a map to the rest.")}
		}};
	}

	FWorldBuilderTutorialChapter MakePoints()
	{
		return {LOCTEXT("Points", "Points and regions"), EWorldBuilderTool::Points, {
			{TEXT("Points"), LOCTEXT("PointsWhatTheyAreFor", "What they are for"),
				LOCTEXT("PointsWhatTheyAreForText",
				        "Forces, objectives and triggers use them to know where something is. Give them clear names. "
				        "Players only see the name when an objective or a mark uses it.")},
			{TEXT("RoundBrush"), LOCTEXT("PointsRegions", "Regions"),
				LOCTEXT("PointsRegionsText",
				        "A point can be a circle or a box. Then it is a region, and the map can notice who is in it. Drag "
				        "its edge to change its size.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeForces()
	{
		return {LOCTEXT("Forces", "Forces"), EWorldBuilderTool::Enemy, {
			{TEXT("Guard"), LOCTEXT("ForcesGuard", "Guard"),
				LOCTEXT("ForcesGuardText",
				        "Stands at its place and defends it.")},
			{TEXT("Patrol"), LOCTEXT("ForcesPatrol", "Patrol"),
				LOCTEXT("ForcesPatrolText",
				        "Walks between its stops. Choose Click stops, then click them on the map.")},
			{TEXT("AttackWave"), LOCTEXT("ForcesAttackWave", "Attack wave"),
				LOCTEXT("ForcesAttackWaveText",
				        "Comes to the players at a set time, once or again and again.")},
			{TEXT("AirDrop"), LOCTEXT("ForcesAirDrop", "Air drop"),
				LOCTEXT("ForcesAirDropText",
				        "Units that are flown in.")},
			{TEXT("PlayerUnits"), LOCTEXT("ForcesUnitsOfThePlayer", "Units of the player"),
				LOCTEXT("ForcesUnitsOfThePlayerText",
				        "Help for the players, there at the start or later.")},
			{TEXT("TriggerTime"), LOCTEXT("ForcesTimingAndDifficulty", "Timing and difficulty"),
				LOCTEXT("ForcesTimingAndDifficultyText",
				        "A force can come later, repeat, or appear only at a higher difficulty. A trigger can also send "
				        "it; then the trigger decides when.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeObjectives()
	{
		return {LOCTEXT("Objectives", "Objectives"), EWorldBuilderTool::Objectives, {
			{TEXT("Objectives"), LOCTEXT("ObjectivesWhatThePlayerMustDo", "What the player must do"),
				LOCTEXT("ObjectivesWhatThePlayerMustDoText",
				        "Destroy, survive, reach a region, hold a region or protect. Click the targets or the region on "
				        "the map.")},
			{TEXT("Check"), LOCTEXT("ObjectivesWinAndLose", "Win and lose"),
				LOCTEXT("ObjectivesWinAndLoseText",
				        "The match is won when all objectives are completed. A bonus objective is not needed to win.")},
			{TEXT("Triggers"), LOCTEXT("ObjectivesDecidedByATrigger", "Decided by a trigger"),
				LOCTEXT("ObjectivesDecidedByATriggerText",
				        "A trigger says when it is completed or fails. While (!) stands behind the objective it still "
				        "needs one: make it or choose it under Trigger.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeEnemyAI()
	{
		return {LOCTEXT("EnemyAI", "Enemy AI"), EWorldBuilderTool::EnemyAI, {
			{TEXT("EnemyAI"), LOCTEXT("EnemyAITheEnemyBase", "The enemy base"),
				LOCTEXT("EnemyAITheEnemyBaseText",
				        "On a mission map the enemy can build a base or have only the forces that you place. A co-op map "
				        "always has a base.")},
			{TEXT("Units"), LOCTEXT("EnemyAIFaction", "Its faction"),
				LOCTEXT("EnemyAIFactionText",
				        "Soviets, Strike Division or Breakthrough. It decides which units you can choose for the enemy, also "
				        "in triggers. Forces that you placed before get units of the new faction.")},
			{TEXT("Enemy"), LOCTEXT("EnemyAIBehaviourAndStrength", "Behaviour and strength"),
				LOCTEXT("EnemyAIBehaviourAndStrengthText",
				        "Choose how it plays. Quiet at the start gives the players time to build. Economy "
				        "and the number of units make it stronger or weaker.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeTriggers()
	{
		return {LOCTEXT("Triggers", "Triggers"), EWorldBuilderTool::Triggers, {
			{TEXT("Triggers"), LOCTEXT("TriggersWhatTheyDo", "What they do"),
				LOCTEXT("TriggersWhatTheyDoText",
				        "A trigger makes something happen when something else happens: a message when the players enter a "
				        "village, an attack after ten minutes.")},
			{TEXT("Tutorial"), LOCTEXT("TriggersLearnMore", "Learn more"),
				LOCTEXT("TriggersLearnMoreText",
				        "The trigger editor opens with T and has a tutorial of its own behind the same button.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeFilms()
	{
		return {LOCTEXT("Films", "Films"), EWorldBuilderTool::Intro, {
			{TEXT("Intro"), LOCTEXT("FilmsIntro", "Intro"),
				LOCTEXT("FilmsIntroText",
				        "The players see this film before the match begins.")},
			{TEXT("FilmAddShot"), LOCTEXT("FilmsAddShots", "Shots"),
				LOCTEXT("FilmsAddShotsText",
				        "Move the camera in the picture and press C for a new shot. Move on and press ], and the camera glides "
				        "from the first view to the second. The numbers on the small map can be dragged.")},
			{TEXT("FilmSound"), LOCTEXT("FilmsLibrary", "Sounds, titles and explosions"),
				LOCTEXT("FilmsLibraryText",
				        "Search the list at the left and drag a line to the timeline, or double-click it to add it at the "
				        "playhead. Drop an explosion on the picture to choose its place.")},
			{TEXT("FilmBlade"), LOCTEXT("FilmsTimeline", "The timeline"),
				LOCTEXT("FilmsTimelineText",
				        "Drag pieces to move them and their edges to make them longer or shorter. The blade cuts a piece in "
				        "two. Space plays the film from the playhead.")},
			{TEXT("FilmFlag"), LOCTEXT("FilmsFlags", "Flags"),
				LOCTEXT("FilmsFlagsText",
				        "F puts a flag at the playhead, for a beat in the music or a note to yourself. Pieces stick to it "
				        "while the magnet is on. Players never see flags.")},
			{TEXT("Play"), LOCTEXT("FilmsOtherFilms", "Other films"),
				LOCTEXT("FilmsOtherFilmsText",
				        "New film in the list of films makes one for later in the mission. The caption of its first shot is its name. The "
				        "trigger action Fly the camera plays it.")}
		}};
	}

	FWorldBuilderTutorialChapter MakeCheckPlay()
	{
		return {LOCTEXT("CheckPlay", "Check, save and play"), NullOpt, {
			{TEXT("BadgeCritical"), LOCTEXT("CheckPlayTheCheckFoundSomethingCritical", "The check found something critical"),
				LOCTEXT("CheckPlayTheCheckFoundSomethingCriticalText",
				        "A match on this map cannot begin. Click the button to see what to fix, and "
				        "Show on the map to go there.")},
			{TEXT("BadgeError"), LOCTEXT("CheckPlayTheCheckFoundOtherProblems", "The check found other problems"),
				LOCTEXT("CheckPlayTheCheckFoundOtherProblemsText",
				        "The map can be played, but something on it does not work or could be better.")},
			{TEXT("Play"), LOCTEXT("CheckPlayPlay", "Play"),
				LOCTEXT("CheckPlayPlayText",
				        "Saves the map and opens the lobby. Afterwards you come back here. Two players start a co-op map "
				        "from the co-op lobby, and both need the same map file.")},
			{TEXT("Save"), LOCTEXT("CheckPlaySave", "Save"),
				LOCTEXT("CheckPlaySaveText",
				        "Ctrl + S. The builder also keeps a copy while you work, and offers it when the game was not "
				        "closed as usual.")}
		}};
	}
}

TArray<FWorldBuilderTutorialChapter> WorldBuilderTutorials::MakeForEditor()
{
	using namespace WorldBuilderEditorTutorialPrivate;
	return {
		MakeScreen(),
		MakeFirstMap(),
		MakeTerrain(),
		MakePaint(),
		MakeObjects(),
		MakeUnits(),
		MakeDoodads(),
		MakeRoads(),
		MakeStarts(),
		MakeLight(),
		MakeMapSettings(),
		MakeMirror(),
		MakePoints(),
		MakeForces(),
		MakeObjectives(),
		MakeEnemyAI(),
		MakeTriggers(),
		MakeFilms(),
		MakeCheckPlay()
	};
}

#undef LOCTEXT_NAMESPACE
