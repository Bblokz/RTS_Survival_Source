#include "SkirmishEnemyController.h"

#include "SkirmishColdMortarComponent.h"
#include "SkirmishConstructionComponent.h"
#include "SkirmishDefenseLineComponent.h"
#include "SkirmishScoutingComponent.h"
#include "StrikeDivisionSkirmishComponent.h"

#include "RTS_Survival/Enemy/EnemyController/EnemyBaseTrenchComponent/EnemyBaseTrenchComponent.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/SurvivalMode/Waves/SurvivalWaveSettings.h"
#include "TimerManager.h"
#include "Components/SceneComponent.h"
#include "RTS_Survival/Enemy/StrategicAI/StochasticDecisionTree/StochasticDecisionTree.h"

ASkirmishEnemyController::ASkirmishEnemyController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	if (not GetRootComponent())
	{
		SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("SkirmishBaseAnchor")));
	}
	CreateDefaultSubobject<USkirmishConstructionComponent>(TEXT("SkirmishConstruction"));
	CreateDefaultSubobject<USkirmishScoutingComponent>(TEXT("SkirmishScouting"));
	CreateDefaultSubobject<UStrikeDivisionSkirmishComponent>(TEXT("StrikeDivisionSkirmish"));
	CreateDefaultSubobject<USkirmishDefenseLineComponent>(TEXT("SkirmishDefenseLines"));
	CreateDefaultSubobject<USkirmishColdMortarComponent>(TEXT("SkirmishColdMortar"));
	constexpr float SkirmishTrainingPointsPerMinute = 14.f;
	M_EnemyLevelTraining.TrainingPointsPerMinute = SkirmishTrainingPointsPerMinute;
	M_EnemyAIMissionSettings.bAllowBuilding = true;
	// Skirmish combat orders use contacts seen by this side. The mission tree still supplies training pressure.
	M_EnemyAIMissionSettings.bAllowDirectControlStochasticDecisionTree = false;
	M_EnemyAIMissionSettings.bUnitsAttackMoveBetweenWaypoints = true;
}

void ASkirmishEnemyController::ApplySkirmishProfile(FEnemyAIMissionSettings& Settings, const FEnemyLevelTraining& Roster, const ESkirmishPersonality Personality, const ESkirmishBuildFocus BuildFocus, const bool bStrikeDivision)
{
	Settings.bAllowDirectControlStochasticDecisionTree = false;
	switch (Personality)
	{
	case ESkirmishPersonality::Aggressive:
		Settings.StrategicAIBehaviour = EEnemyStrategicAIBehaviour::PreferAggressive;
		Settings.MinPickedUnitsForAction = 1;
		break;
	case ESkirmishPersonality::Defensive:
		Settings.StrategicAIBehaviour = EEnemyStrategicAIBehaviour::PreferDefensive;
		break;
	case ESkirmishPersonality::Steamroller:
		Settings.StrategicAIBehaviour = EEnemyStrategicAIBehaviour::PreferAggressive;
		Settings.MinPickedUnitsForAction = 6;
		Settings.MaxPickedUnitsForAction = 14;
		break;
	default:
		break;
	}
	if (BuildFocus == ESkirmishBuildFocus::HeavyTankRoller)
	{
		constexpr int32 HeavyEconomyHarvesters = 4;
		Settings.MaxHarvestersPerRefinery = FMath::Max(
			Settings.MaxHarvestersPerRefinery, HeavyEconomyHarvesters);
	}
	if (bStrikeDivision)
	{
		Settings.bAllowBuilding = false;
		Settings.bAllowUnitTraining = false;
	}
	if (not bStrikeDivision && BuildFocus == ESkirmishBuildFocus::InfantryAndArmoredCars)
	{
		Settings.RestrictTrainingToSquads = Roster.BasicInfantryOptions.TrainableSquadSubtypes;
		Settings.RestrictTrainingToSquads.Append(Roster.AdvancedInfantryOptions.TrainableSquadSubtypes);
		Settings.RestrictTrainingToSquads.Append(Roster.Tier2Options.TrainableSquadSubtypes);
		Settings.RestrictTrainingToTanks = { ETankSubtype::Tank_Ba12, ETankSubtype::Tank_Ba14, ETankSubtype::Tank_BTR152A };
	}
}

void ASkirmishEnemyController::BeginPlay()
{
	ApplySkirmishProfile(M_EnemyAIMissionSettings, M_EnemyLevelTraining, Personality, BuildFocus, bStrikeDivision);
	// The Soviet defense lines plan every trench, around the base's real approaches with pits joined to them; the
	// mission digging (a trench out of every pit, an arc facing the human HQ) would ring the base on top of them.
	// The Strike Division has no lines and keeps the mission digging.
	UEnemyBaseTrenchComponent* BaseTrenches = GetEnemyBaseTrenchComponent();
	if (not bStrikeDivision && IsValid(BaseTrenches))
	{
		BaseTrenches->SetAutomaticDigging(false, false);
	}
	BeginPlay_SetupTrenchPositions(BaseTrenches);
	if (not GetStrategicDecisionTree())
	{
		// Use the same authored training pressure definitions as survival mode.
		const auto* Settings = LoadObject<USurvivalWaveSettings>(nullptr,
			TEXT("/Game/RTS_Survival/SurvivalMode/Data/Waves/DA_SurvivalWaveSettings.DA_SurvivalWaveSettings"));
		if (Settings && IsValid(Settings->StrategicAI.DecisionTreeTemplate))
		{
			M_StochasticDecisionTree = DuplicateObject<UStochasticDecisionTree>(Settings->StrategicAI.DecisionTreeTemplate.Get(), this);
		}
	}
	Super::BeginPlay();
	if (bStrikeDivision || BuildFocus == ESkirmishBuildFocus::Normal || BuildFocus == ESkirmishBuildFocus::Turtle)
	{
		return;
	}
	ApplyTrainingPreference();
	constexpr float PreferenceIntervalSeconds = 15.f;
	GetWorldTimerManager().SetTimer(M_TrainingPreferenceTimer, this,
		&ASkirmishEnemyController::ApplyTrainingPreference, PreferenceIntervalSeconds, true);
}

void ASkirmishEnemyController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(M_TrainingPreferenceTimer);
	Super::EndPlay(EndPlayReason);
}

void ASkirmishEnemyController::ApplyTrainingPreference()
{
	UEnemyStrategicAIComponent* const Strategy = GetEnemyStrategicAIComponent();
	if (not IsValid(Strategy))
	{
		return;
	}
	auto& Training = Strategy->GetEditableEnemyTrainingState();
	const auto Prefer = [&Training](const EAITrainingFocus Focus)
	{
		constexpr float PreferredFamilyPressure = 3.f;
		FEnemyStrategicTrainingPressureContribution Contribution;
		Contribution.FocusPressure = Focus;
		Contribution.SourceDebugName = TEXT("Skirmish build focus");
		Contribution.PressureAmount = FMath::Max(0.f, PreferredFamilyPressure -
			Training.TrainingBuckets.FocusBuckets.FindRef(Focus));
		if (Contribution.PressureAmount > 0.f)
		{
			Training.AddTrainingPressureContribution(Contribution);
		}
	};
	switch (BuildFocus)
	{
	case ESkirmishBuildFocus::InfantryAndArmoredCars:
		Prefer(EAITrainingFocus::Infantry);
		Prefer(EAITrainingFocus::LightTanks);
		break;
	case ESkirmishBuildFocus::TankLover:
		Prefer(EAITrainingFocus::MediumTanks);
		break;
	case ESkirmishBuildFocus::HeavyTankRoller:
		Prefer(EAITrainingFocus::HeavyTanks);
		break;
	default:
		break;
	}
}

void ASkirmishEnemyController::BeginPlay_SetupTrenchPositions(UEnemyBaseTrenchComponent* BaseTrenches)
{
	if (not IsValid(BaseTrenches))
	{
		return;
	}
	if (bStrikeDivision)
	{
		// The German AI digs German trenches (UStrikeDivisionSkirmishComponent) and sets German positions onto them.
		BaseTrenches->SetTrenchKit(EFieldTrenchKit::German);
	}
	// A skirmish AI pays for what it builds: a trench position costs building points, and leaves enough of them
	// for the next building of the build order.
	constexpr int32 PointsKeptForBuildOrder = 8;
	BaseTrenches->SetTrenchPositionPayment(
		[WeakController = TWeakObjectPtr<ASkirmishEnemyController>(this)](const int32 BuildingPoints)
		{
			const ASkirmishEnemyController* Controller = WeakController.Get();
			UEnemyStrategicAIComponent* Strategy = IsValid(Controller)
				? Controller->GetEnemyStrategicAIComponent()
				: nullptr;
			return IsValid(Strategy) && Strategy->GetBuildingPoints() >= BuildingPoints + PointsKeptForBuildOrder &&
				Strategy->TrySpendBuildingPoints(BuildingPoints);
		});
}

void ASkirmishEnemyController::ConfigureSkirmishPlayer(const int32 Player, const bool bUseStrikeDivision,
	const ESkirmishPersonality NewPersonality, const ESkirmishBuildFocus NewFocus)
{
	if (HasActorBegunPlay() || Player < RTSPlayers::FirstAIPlayer || Player > RTSPlayers::MaxPlayers)
	{
		return;
	}
	ControlledPlayer = Player;
	bStrikeDivision = bUseStrikeDivision;
	Personality = NewPersonality;
	BuildFocus = NewFocus;
}







