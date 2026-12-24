// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/GameUI/Portrait/RTSPortraitTypes.h"
#include "WorldBuilderOwner.h"

/** Where in a trigger a statement stands. */
enum class EWorldBuilderStatementRole : uint8
{
	Event,
	Condition,
	Action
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
	Owners
};

/** Whose units, or whose resources. */
enum class EWorldBuilderTriggerSide : uint8
{
	// Everybody who plays: one person in a mission, two in co-op.
	Players,
	FirstPlayer,
	SecondPlayer,
	Enemy,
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
	// Only the players have this one and the next.
	FlareCurtain,
	FireBarrage,
	Paratroopers,
	Count
};

namespace WorldBuilderStrikes
{
	/** @return Whether a side has a strike at all: the game has some of them for the Germans only. */
	bool GetHasSide(EWorldBuilderStrike Strike, bool bIsEnemy);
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
	const FString& GetText(EWorldBuilderField Field) const { return Field == EWorldBuilderField::DateText ? DateText : Text; }
	FString& EditText(EWorldBuilderField Field) { return Field == EWorldBuilderField::DateText ? DateText : Text; }

	bool operator==(const FWorldBuilderStatement& Other) const;
};

namespace WorldBuilderFields
{
	// In a field of the type Attackers: what the trigger itself has created or sent last. The things of a map count from 1.
	inline constexpr int32 JustCreated = 0;
	// The units or the building that the event of the trigger was about. Above every key that a map can have.
	inline constexpr int32 Cause = 100000001;

	/** @return Whether the field does not name a thing of the map but the units of the trigger itself. */
	inline bool GetIsJustCreated(const EWorldBuilderField Field, const int32 Key)
	{
		return Field == EWorldBuilderField::Attackers && Key == JustCreated;
	}
	/** @return Whether the field does not name a thing of the map but what set the trigger off. */
	inline bool GetIsCause(const EWorldBuilderField Field, const int32 Key)
	{
		return Key == Cause
			&& (Field == EWorldBuilderField::Target || Field == EWorldBuilderField::Attackers || Field == EWorldBuilderField::Place);
	}
	/** @return Whether the field names something that only the match knows, so it is not looked for on the map. */
	inline bool GetIsOfMatch(const EWorldBuilderField Field, const int32 Key)
	{
		return GetIsJustCreated(Field, Key) || GetIsCause(Field, Key);
	}
	EWorldBuilderFieldType GetType(EWorldBuilderField Field);
	/** @return Whether the field holds a key of an object, force or point. */
	bool GetIsMapKey(EWorldBuilderField Field);
	/** @return How many numbers the choices of a field run to; not every number has to be a choice. */
	int32 GetChoiceCount(EWorldBuilderField Field);
	bool GetIsChoice(EWorldBuilderField Field, int32 Value);
}
