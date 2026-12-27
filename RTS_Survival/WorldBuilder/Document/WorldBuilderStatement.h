// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/GameUI/Portrait/RTSPortraitTypes.h"
#include "WorldBuilderOwner.h"
#include "WorldBuilderPlace.h"

enum class ETechnology : uint8;

/** Where in a trigger a statement stands. */
enum class EWorldBuilderStatementRole : uint8
{
	Event,
	Condition,
	Action,
	// Where a step of a calculated number gets its number: FWorldBuilderNumberStep.
	Number
};

/** Everything that a trigger can wait for, ask or do. Written into saved maps: add new ones at the end, before Count. */
enum class EWorldBuilderStatementKind : uint8
{
	// Events.
	MatchStarts,
	TimePassed,
	EveryMinutes,
	UnitsEnter,
	UnitsLeave,
	TargetDestroyed,
	ForceArrived,
	BaseAttacked,
	ObjectiveCompleted,
	ObjectiveFailed,
	TriggerRan,
	ResourceReached,
	// Conditions.
	ObjectiveIsDone,
	ObjectiveIsOpen,
	TargetIsAlive,
	TargetIsDestroyed,
	UnitsInRegion,
	TimeIsAfter,
	TimeIsBefore,
	DifficultyIsAtLeast,
	TriggerHasRun,
	HasResource,
	Chance,
	// Actions.
	ShowMessage,
	PlayLine,
	SendForce,
	CreateUnits,
	OrderAttack,
	DestroyTarget,
	EndQuietTime,
	StartObjective,
	CompleteObjective,
	FailObjective,
	RevealRegion,
	GiveResource,
	TakeResource,
	PingPlace,
	MarkPlace,
	UnmarkPlace,
	MoveCamera,
	Wait,
	RunTrigger,
	TurnTriggerOn,
	TurnTriggerOff,
	WinMatch,
	LoseMatch,
	SetObjectiveTitle,
	SetObjectiveDescription,
	// Only in the trigger of an objective, and about that objective.
	CompleteThisObjective,
	FailThisObjective,
	SetThisTitle,
	SetThisDescription,
	// Variables: an event, a condition and two actions.
	VariableReaches,
	VariableIs,
	SetVariable,
	ChangeVariable,
	// The marks of an If/Then/Else in a list of actions, always all four of them (WorldBuilderBlocks).
	IfBlock,
	ThenBlock,
	ElseBlock,
	EndBlock,
	// The rest came in one go; events, conditions and actions stand together by what they are about.
	CallStrike,
	SideLostAll,
	SideHasUnits,
	SideHasKind,
	TargetWeakened,
	TargetIsWeakened,
	TargetFights,
	TargetIsFighting,
	OrderRetreat,
	OrderDigIn,
	AddObjectiveTime,
	SetEnemyIncome,
	SetEnemyArmyLimit,
	ShowReinforcements,
	ShowRoute,
	FlyInUnits,
	AllowUnits,
	BlockUnits,
	ShowCountdown,
	HideCountdown,
	DeliverBuilding,
	PlayMusic,
	StopMusic,
	MarkTarget,
	UnmarkTarget,
	CraneTaken,
	CraneIsHeld,
	SquadEntersBuilding,
	SquadIsInBuilding,
	// How the map looks and sounds.
	PlayAmbience,
	StopAmbience,
	BattleMusic,
	ChangeLight,
	TurnLightsOn,
	TurnLightsOff,
	ShowFog,
	RemoveFog,
	ShowExplosion,
	ShakeCamera,
	ShowFire,
	HoldCamera,
	PromoteTarget,
	RepairTarget,
	StopTarget,
	ResourcesUsedUp,
	ResourcesRunLow,
	ResourcesAreUsedUp,
	ResourcesAreLow,
	EnergyRunsShort,
	EnergyIsShort,
	VehicleDugOut,
	// Films, gifts and capture points.
	FlyCamera,
	ShowTitle,
	SetEndText,
	DropCrate,
	GrantStrike,
	CaptureTaken,
	CaptureIsHeld,
	// Variables that hold something else than a number, and which event it was.
	SetSwitchVariable,
	SetTextVariable,
	SetPointVariable,
	SetUnitVariable,
	ForgetVariable,
	SwitchVariableChanges,
	SwitchVariableIs,
	VariableIsKnown,
	EventWas,
	MatchingUnitsInRegion,
	// Sources of a calculated number.
	FixedNumber,
	NumberInVariable,
	RandomNumber,
	NumberOfUnits,
	NumberOfUnitType,
	NumberOfMatching,
	NumberInStorage,
	NumberByDifficulty,
	NumberOfSeconds,
	NumberOfTimer,
	NumberOfRuns,
	NumberOfRound,
	// Two numbers, both from wherever the player wants.
	NumbersCompare,
	// Timers.
	TimerEnds,
	TimerIs,
	TimerHasLeft,
	StartTimer,
	ControlTimer,
	AddTimerTime,
	ShowTimer,
	HideTimer,
	// More marks of WorldBuilderBlocks: a wait for conditions and the loops. Each ends with an EndBlock.
	WaitUntil,
	RepeatTimes,
	RepeatWhile,
	RepeatForever,
	RepeatForUnits,
	LeaveLoop,
	NextRound,
	WaitRanOut,
	OrderMove,
	OrderPatrol,
	OrderAttackTarget,
	OrderEnter,
	OrderStop,

	// Events about any unit of a side, also one that is made in the match. Each unit counts by itself.
	AnyLost,
	AnyAttacked,
	AnyEnters,
	AnyLeaves,
	// Events about what the players do.
	BuildingBuilt,
	UnitTrained,
	TechResearched,
	Scavenged,
	StrikeCalled,
	// A condition about what set the trigger off.
	UnitFits,
	// Keep last: the number of kinds.
	Count
};

/** The blanks that a statement can have. Written into saved maps: add new ones at the end, before Count. */
enum class EWorldBuilderField : uint8
{
	Minutes,
	Seconds,
	// Of units.
	Number,
	Percent,
	Amount,
	// A point with an area around it.
	Region,
	// Any point, also one without an area.
	Place,
	// A building or unit on the map, or a force.
	Target,
	// A force that comes by itself or by a trigger.
	Force,
	// A force of the enemy, whenever it comes.
	Attackers,
	Objective,
	Trigger,
	Side,
	Resource,
	Compare,
	Difficulty,
	Speaker,
	Line,
	Text,
	Unit,
	// Whose bases: any of the players and the enemy.
	Bases,
	Variable,
	// Of a variable; the only number that can be below zero.
	Value,
	// How many of its conditions an If/Then/Else needs.
	Needs,
	Strike,
	UnitKind,
	Building,
	Music,
	// On the minimap.
	Icon,
	Ambience,
	// On or off.
	Switch,
	ExplosionSize,
	FireSize,
	// Degrees.
	SunYaw,
	SunHeight,
	// Of what the landscape has, in percent.
	SunBrightness,
	MapFog,
	// Below a title: a date, or any other short line. Shows no variables.
	DateText,
	// Shots that belong together (WorldBuilderFilmList). In files it is still a Number.
	Film,
	// How an action finds its place, and what that needs: FWorldBuilderPlace.
	PlaceKind,
	SecondPoint,
	NearKind,
	NearPoint,
	PlacedUnit,
	SearchSide,
	SearchType,
	SearchUnit,
	// Empty for the whole map.
	SearchRegion,
	SearchState,
	SearchHealth,
	SearchPick,
	// A variable of one type; Variable is for numbers.
	SwitchVariable,
	TextVariable,
	PointVariable,
	UnitVariable,
	// Of any type that can be empty: a text, point or unit.
	FilledVariable,
	// A building, unit or force, or the units just created.
	AnyUnits,
	// An event of the same trigger. In the event itself: the number by which conditions name it.
	Event,
	// What an action takes when its event does not know the place, the units or a word in its text. Empty: it is skipped.
	ElsePlace,
	ElseTarget,
	ElseAttackers,
	ElseText,
	// How numbers of the statement are worked out: FWorldBuilderStatement::Numbers.
	Numbers,
	// The other end of a random number, or the other side of a comparison.
	SecondValue,
	// A number for each difficulty.
	ValueNew,
	ValueNormal,
	ValueHard,
	ValueBrutal,
	ValueIronman,
	// A variable that is a timer.
	TimerVariable,
	TimerOrder,
	TimerState,
	TimerRepeat,
	TimerPart,
	// What units attack: a unit, building or force.
	Foe,
	OrderTiming,
	Stage,
	BuiltKind,
	Technology,
	CalledStrike,
	// A force of which the way can be shown; also a patrol. In files it is still a Force.
	Route,
	// Keep last: the number of fields.
	Count
};

/** What a field holds. */
enum class EWorldBuilderFieldType : uint8
{
	Number,
	// Something of the map: a point, force, building, objective, trigger or variable.
	Key,
	Choice,
	Text,
	Unit,
	// Any number of owners.
	Owners,
	// FWorldBuilderStatement::Numbers.
	Steps
};

/** Whose units, or whose resources. */
enum class EWorldBuilderTriggerSide : uint8
{
	// Everybody who plays: one person in a mission, two in co-op.
	Players,
	FirstPlayer,
	SecondPlayer,
	Enemy,
	// The players and the enemy; only for lines about one unit, whoever has it.
	Everybody,
	Count
};

enum class EWorldBuilderTriggerResource : uint8
{
	Radixite,
	Metal,
	VehicleParts,
	Count
};

enum class EWorldBuilderCompare : uint8
{
	AtLeast,
	AtMost,
	Exactly,
	Count
};

enum class EWorldBuilderTimerOrder : uint8
{
	Pause,
	Resume,
	// From the time that it was started with.
	Restart,
	Stop,
	Count
};

enum class EWorldBuilderTimerState : uint8
{
	Running,
	Paused,
	// Never started, stopped or at zero.
	Stopped,
	Count
};

enum class EWorldBuilderTimerRepeat : uint8
{
	Once,
	// Starts again by itself each time that it reaches zero.
	Again,
	Count
};

enum class EWorldBuilderTimerPart : uint8
{
	Left,
	Passed,
	Count
};

/** What happens with the orders that units have already. */
enum class EWorldBuilderOrderTiming : uint8
{
	Instead,
	After,
	Count
};

/** How far something is that takes time. Written into saved maps: add new ones at the end. */
enum class EWorldBuilderStage : uint8
{
	Finished,
	Started,
	Cancelled,
	Count
};

/** What a step of a calculated number does with the number before it. Written into saved maps: add new ones at the end. */
enum class EWorldBuilderOperation : uint8
{
	Plus,
	Minus,
	Times,
	Divide,
	// What is left after dividing: every third wave has a remainder of 0.
	Remainder,
	// Not less than.
	AtLeast,
	// Not more than.
	AtMost,
	Count
};

enum class EWorldBuilderNeeds : uint8
{
	AllConditions,
	AnyCondition,
	Count
};

namespace WorldBuilderFields
{
	/** @return The bit of an owner in a field of the type Owners. Written into saved maps. */
	constexpr uint8 GetOwnerBit(const EWorldBuilderOwner Owner) { return static_cast<uint8>(1u << static_cast<uint8>(Owner)); }

	// Also those that the map does not have, so that a map without this field, or with more players later, means all of them.
	inline constexpr uint8 EveryPlayer = GetOwnerBit(EWorldBuilderOwner::Player1) | GetOwnerBit(EWorldBuilderOwner::Player2)
		| GetOwnerBit(EWorldBuilderOwner::Player3) | GetOwnerBit(EWorldBuilderOwner::Player4);
	inline constexpr uint8 EveryOwner = EveryPlayer | GetOwnerBit(EWorldBuilderOwner::Enemy);
}

/** Lines of the German announcer that fit a mission. */
enum class EWorldBuilderTriggerLine : uint8
{
	Reinforcements,
	HarvesterUnderFire,
	LowEnergy,
	EnergyRestored,
	ResearchComplete,
	NewBuilding,
	HarvesterLost,
	HeavyVehicleLost,
	RadixiteFull,
	Count
};

/** Strikes from the air and from far away. The players get the German one, and the enemy the Soviet one. */
enum class EWorldBuilderStrike : uint8
{
	ReconFlight,
	Strafing,
	GroundAttack,
	CarpetBombing,
	Barrage,
	LargeBarrage,
	RadixiteRocket,
	// The same for everybody.
	FreezeStrike,
	Minefield,
	// Only the Germans have this one and the next.
	FlareCurtain,
	FireBarrage,
	Paratroopers,
	Count
};

namespace WorldBuilderStrikes
{
	/** @return Whether an army has a strike at all: the game has some of them for the Germans only. */
	bool GetHasArmy(EWorldBuilderStrike Strike, bool bIsSoviet);
	/** @return Whether the players can get a button for it. The freeze strike belongs to the map, not to a commander. */
	bool GetCanBeGiven(EWorldBuilderStrike Strike);
}

/** German buildings that a plane can bring. */
enum class EWorldBuilderBuilding : uint8
{
	Refinery,
	MetalVault,
	GammaFacility,
	Barracks,
	LightFactory,
	MechanizedDepot,
	Armory,
	TrainingCentre,
	TankFactory,
	CommunicationCenter,
	Airbase,
	ExperimentalFactory,
	Count
};

/** What is built. Written into saved maps. */
enum class EWorldBuilderBuiltKind : uint8
{
	Any,
	BaseBuilding,
	Expansion,
	FieldDefense,
	// From here on each EWorldBuilderBuilding, in its order.
	FirstBuilding,
	Count = FirstBuilding + static_cast<uint8>(EWorldBuilderBuilding::Count)
};

enum class EWorldBuilderMusic : uint8
{
	Calm,
	Tension,
	Combat,
	OrchestraTension,
	OrchestraCombat,
	Count
};

enum class EWorldBuilderMarkIcon : uint8
{
	// The only one of older games.
	Warning,
	Objective,
	Target,
	StrongEnemy,
	Convoy,
	Tanks,
	Supplies,
	Train,
	Count
};

/** The background sounds that the game has. Written into saved maps: add new ones at the end, before Count. */
enum class EWorldBuilderAmbience : uint8
{
	// Only of a map, no choice of a statement.
	None,
	Desert,
	RuinedCity,
	Horror,
	Greenhouse,
	Count
};

enum class EWorldBuilderSwitch : uint8
{
	On,
	Off,
	Count
};

enum class EWorldBuilderExplosionSize : uint8
{
	Small,
	Medium,
	Large,
	Huge,
	Count
};

enum class EWorldBuilderFireSize : uint8
{
	Small,
	Medium,
	Large,
	Count
};

// Of the rules for the players: WorldBuilderMission.h.
enum class EWorldBuilderUnitKind : uint8;
struct FWorldBuilderNumberStep;

/**
 * @brief One line of a trigger: an event, a condition or an action. It has a place for every kind of value; the kind
 * decides which of them it uses (WorldBuilderStatements::Get), and the others keep what they start with.
 */
struct FWorldBuilderStatement
{
	EWorldBuilderStatementKind Kind = EWorldBuilderStatementKind::MatchStarts;
	// Off: the match skips this line.
	bool bIsEnabled = true;
	// Conditions only: the opposite must be true.
	bool bIsNegated = false;

	float Minutes = 1.f;
	float Seconds = 5.f;
	int32 Number = 1;
	int32 Percent = 50;
	int32 Amount = 200;
	// Region and Place; a Place can be WorldBuilderFields::Cause.
	int32 PointKey = INDEX_NONE;
	// Target, Force and Attackers: a building or a group, or WorldBuilderFields::JustCreated or Cause.
	int32 TargetKey = INDEX_NONE;
	// A place in the list of objectives.
	int32 Objective = INDEX_NONE;
	// FWorldBuilderTrigger::Id.
	int32 TriggerId = INDEX_NONE;
	EWorldBuilderTriggerSide Side = EWorldBuilderTriggerSide::Players;
	EWorldBuilderTriggerResource Resource = EWorldBuilderTriggerResource::Radixite;
	EWorldBuilderCompare Compare = EWorldBuilderCompare::AtLeast;
	ERTSGameDifficulty Difficulty = ERTSGameDifficulty::Hard;
	ERTSPortraitTypes Speaker = ERTSPortraitTypes::GermanAnnouncer;
	EWorldBuilderTriggerLine Line = EWorldBuilderTriggerLine::Reinforcements;
	FString Text;
	// One of the catalog's units.
	FName UnitId;
	// WorldBuilderFields::GetOwnerBit of each owner.
	uint8 Bases = WorldBuilderFields::EveryPlayer;
	// FWorldBuilderVariable::Id.
	int32 VariableId = INDEX_NONE;
	int32 Value = 1;
	EWorldBuilderNeeds Needs = EWorldBuilderNeeds::AllConditions;
	EWorldBuilderStrike Strike = EWorldBuilderStrike::Barrage;
	// Starts with the first one, infantry.
	EWorldBuilderUnitKind UnitKind = static_cast<EWorldBuilderUnitKind>(0);
	EWorldBuilderBuilding Building = EWorldBuilderBuilding::Barracks;
	EWorldBuilderMusic Music = EWorldBuilderMusic::Tension;
	EWorldBuilderMarkIcon Icon = EWorldBuilderMarkIcon::Warning;
	EWorldBuilderAmbience Ambience = EWorldBuilderAmbience::Desert;
	EWorldBuilderSwitch Switch = EWorldBuilderSwitch::On;
	EWorldBuilderExplosionSize ExplosionSize = EWorldBuilderExplosionSize::Medium;
	EWorldBuilderFireSize FireSize = EWorldBuilderFireSize::Medium;
	int32 SunYaw = 0;
	int32 SunHeight = 45;
	int32 SunBrightness = 100;
	int32 MapFog = 100;
	FString DateText;
	// With PointKey as its first point.
	FWorldBuilderPlace Place;
	// Events and actions that bring units: the own number, or INDEX_NONE while no line names it. The condition EventWas: the number of
	// that event.
	int32 EventId = INDEX_NONE;
	// Instead of what the match does not know, or INDEX_NONE to skip the action then.
	int32 ElsePlaceKey = INDEX_NONE;
	int32 ElseTargetKey = INDEX_NONE;
	FString ElseText;
	int32 SecondValue = 10;
	// By ERTSGameDifficulty.
	int32 DifficultyValues[5] = {1, 2, 3, 4, 5};
	EWorldBuilderTimerOrder TimerOrder = EWorldBuilderTimerOrder::Pause;
	EWorldBuilderTimerState TimerState = EWorldBuilderTimerState::Running;
	EWorldBuilderTimerRepeat TimerRepeat = EWorldBuilderTimerRepeat::Once;
	EWorldBuilderTimerPart TimerPart = EWorldBuilderTimerPart::Left;
	// Like TargetKey.
	int32 FoeKey = INDEX_NONE;
	EWorldBuilderOrderTiming OrderTiming = EWorldBuilderOrderTiming::Instead;
	EWorldBuilderStage Stage = EWorldBuilderStage::Finished;
	EWorldBuilderBuiltKind BuiltKind = EWorldBuilderBuiltKind::Any;
	// The first one, "none", stands for any.
	ETechnology Technology = static_cast<ETechnology>(0);
	// 0 for any; otherwise one more than its EWorldBuilderStrike.
	uint8 CalledStrike = 0;
	// The steps of every number that is worked out in the match, those of one field in their order (WorldBuilderNumbers). A field
	// without steps has the number above.
	TArray<FWorldBuilderNumberStep> Numbers;

	/** @return The value of a field of the type Number, or 0 for other fields. */
	float GetNumber(EWorldBuilderField Field) const;
	void SetNumber(EWorldBuilderField Field, float NewNumber);
	/** @return The value of a field of the type Key: a key, a place in the list of objectives or the id of a trigger or variable. */
	int32 GetKey(EWorldBuilderField Field) const;
	void SetKey(EWorldBuilderField Field, int32 NewKey);
	/** @return The value of a field of the type Choice as a number. */
	uint8 GetChoice(EWorldBuilderField Field) const;
	/** Takes only values that WorldBuilderFields::GetIsChoice knows. */
	void SetChoice(EWorldBuilderField Field, uint8 Choice);
	/** @return The words of a field of the type Text. */
	const FString& GetText(EWorldBuilderField Field) const { return const_cast<FWorldBuilderStatement*>(this)->EditText(Field); }
	FString& EditText(EWorldBuilderField Field);
	/** @return The unit in a field of the type Unit. */
	FName GetUnit(EWorldBuilderField Field) const { return Field == EWorldBuilderField::SearchUnit ? Place.UnitId : UnitId; }
	FName& EditUnit(EWorldBuilderField Field) { return Field == EWorldBuilderField::SearchUnit ? Place.UnitId : UnitId; }

	bool operator==(const FWorldBuilderStatement& Other) const;
};

/** One step of a calculated number, such as "x 2". The steps run from the first to the last; none goes before another. */
struct FWorldBuilderNumberStep
{
	// Of the statement: the number that this step helps to work out.
	EWorldBuilderField Field = EWorldBuilderField::Count;
	// Means nothing for the first step of a field.
	EWorldBuilderOperation Operation = EWorldBuilderOperation::Plus;
	// Of the role Number.
	FWorldBuilderStatement Source;

	bool operator==(const FWorldBuilderNumberStep& Other) const = default;
};

namespace WorldBuilderFields
{
	// In a field of the type Attackers: what the trigger itself has created or sent last. The things of a map count from 1.
	inline constexpr int32 JustCreated = 0;
	// The units or the building that the event of the trigger was about. Above every key that a map can have.
	inline constexpr int32 Cause = 100000001;
	// The region of a search that is gone. Without a region the search looks at the whole map, which nobody has asked for then.
	inline constexpr int32 LostRegion = 100000002;
	// Who attacked the units or the building that the event was about.
	inline constexpr int32 Attacker = 100000003;
	// The unit of this round, in a loop that runs once for each unit.
	inline constexpr int32 Picked = 100000004;
	// With FWorldBuilderStatement::EventId of an action added: the units that this action has brought.
	inline constexpr int32 FirstMade = 150000000;
	// With the id of a variable added: the point or units in that variable.
	inline constexpr int32 FirstVariable = 200000000;

	/** @return What a field holds once the thing that it named is gone. */
	inline int32 GetLost(const EWorldBuilderField Field, const int32 Key)
	{
		return Field == EWorldBuilderField::SearchRegion && Key != INDEX_NONE ? LostRegion : INDEX_NONE;
	}

	/** @return Whether the field holds the id of a variable, of whatever type. */
	inline bool GetIsVariable(const EWorldBuilderField Field)
	{
		return Field == EWorldBuilderField::Variable || Field == EWorldBuilderField::TimerVariable
			|| (Field >= EWorldBuilderField::SwitchVariable && Field <= EWorldBuilderField::FilledVariable);
	}
	/** @return Whether the field is for what an action takes when the match does not know what it names. */
	inline bool GetIsElse(const EWorldBuilderField Field)
	{
		return Field >= EWorldBuilderField::ElsePlace && Field <= EWorldBuilderField::ElseText;
	}
	/** @return Whether the field names who gets an order: a unit or force of the map, or units of the trigger itself. */
	inline bool GetIsAttackers(const EWorldBuilderField Field)
	{
		return Field == EWorldBuilderField::Attackers || Field == EWorldBuilderField::ElseAttackers;
	}
	/** @return Whether the field does not name a thing of the map but the units of the trigger itself. */
	inline bool GetIsJustCreated(const EWorldBuilderField Field, const int32 Key)
	{
		return (Field == EWorldBuilderField::Attackers || Field == EWorldBuilderField::AnyUnits) && Key == JustCreated;
	}
	/** @return Whether the field names a point or a region that serves as one. */
	inline bool GetIsPlace(const EWorldBuilderField Field)
	{
		return Field == EWorldBuilderField::Place || Field == EWorldBuilderField::SecondPoint || Field == EWorldBuilderField::NearPoint
			|| Field == EWorldBuilderField::ElsePlace;
	}
	/** @return Whether the field names a region, and nothing else will do. */
	inline bool GetIsRegion(const EWorldBuilderField Field)
	{
		return Field == EWorldBuilderField::Region || Field == EWorldBuilderField::SearchRegion;
	}
	/** @return Whether the field names a unit, building or force of the map. */
	inline bool GetIsTarget(const EWorldBuilderField Field)
	{
		return Field == EWorldBuilderField::Target || Field == EWorldBuilderField::PlacedUnit || Field == EWorldBuilderField::AnyUnits
			|| Field == EWorldBuilderField::ElseTarget || Field == EWorldBuilderField::Foe;
	}
	/** @return Whether the field can name what only the match knows: a value of the event, or of a variable. */
	inline bool GetCanBeOfMatch(const EWorldBuilderField Field)
	{
		return GetIsTarget(Field) || GetIsAttackers(Field) || GetIsPlace(Field);
	}
	/** @return Whether the field does not name a thing of the map but what the event was about: Cause or Attacker. */
	inline bool GetIsCause(const EWorldBuilderField Field, const int32 Key)
	{
		return (Key == Cause || Key == Attacker) && GetCanBeOfMatch(Field);
	}
	/** @return The number of the action whose units the key stands for, or INDEX_NONE for another key. */
	inline int32 GetMadeOf(const int32 Key) { return Key > FirstMade && Key < FirstVariable ? Key - FirstMade : INDEX_NONE; }
	inline int32 GetKeyOfMade(const int32 Id) { return FirstMade + Id; }
	/** @return Whether the field names the units that an action of the same trigger has brought, or their place. */
	inline bool GetIsMade(const EWorldBuilderField Field, const int32 Key)
	{
		return GetMadeOf(Key) != INDEX_NONE && GetCanBeOfMatch(Field);
	}
	/** @return Whether the field names the unit of this round, or its place. */
	inline bool GetIsPicked(const EWorldBuilderField Field, const int32 Key) { return Key == Picked && GetCanBeOfMatch(Field); }
	/** @return Whether the field names something that an event, an action or a loop gives to other lines. */
	inline bool GetIsValue(const EWorldBuilderField Field, const int32 Key)
	{
		return GetIsCause(Field, Key) || GetIsMade(Field, Key) || GetIsPicked(Field, Key);
	}
	/** @return The id of the variable whose point or units the key stands for, or INDEX_NONE for another key. */
	inline int32 GetVariableOf(const int32 Key) { return Key > FirstVariable ? Key - FirstVariable : INDEX_NONE; }
	inline int32 GetKeyOfVariable(const int32 Id) { return FirstVariable + Id; }
	/** @return Whether the field names the point or the units in a variable. */
	inline bool GetIsOfVariable(const EWorldBuilderField Field, const int32 Key)
	{
		return Key > FirstVariable && GetCanBeOfMatch(Field);
	}
	/** @return Whether the field names something that only the match knows, so it is not looked for on the map. */
	inline bool GetIsOfMatch(const EWorldBuilderField Field, const int32 Key)
	{
		return GetIsJustCreated(Field, Key) || GetIsValue(Field, Key) || GetIsOfVariable(Field, Key);
	}
	EWorldBuilderFieldType GetType(EWorldBuilderField Field);
	/** @return Whether the field holds a key of an object, force or point. */
	bool GetIsMapKey(EWorldBuilderField Field);
	/** @return How many numbers the choices of a field run to; not every number has to be a choice. */
	int32 GetChoiceCount(EWorldBuilderField Field);
	bool GetIsChoice(EWorldBuilderField Field, int32 Value);
}
