#include "SkirmishEnemyController.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "SkirmishColdMortarComponent.h"
#include "SkirmishConstructionComponent.h"
#include "SkirmishDefenseLineComponent.h"
#include "SkirmishScoutingComponent.h"
#include "SkirmishAttackJudgement.h"
#include "SkirmishBaseDefenseComponent.h"
#include "SkirmishSupplyCaptureComponent.h"
#include "StrikeDivisionSkirmishComponent.h"
#include "SkirmishDecisionTree.h"
#include "SkirmishPersonalitySettings.h"
#include "HarvesterEscort/SkirmishHarvesterEscortComponent.h"
#include "Difficulty/SkirmishDifficultyBonusComponent.h"
#include "Perception/SkirmishPerceptionComponent.h"
#include "Abilities/SkirmishAbilityLoadoutComponent.h"
#include "Walls/SkirmishWallComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

#include "RTS_Survival/Enemy/EnemyController/EnemyBaseTrenchComponent/EnemyBaseTrenchComponent.h"
#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirectorPlayersSubsystem.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "TimerManager.h"
#include "Components/SceneComponent.h"
#include "RTS_Survival/Enemy/StrategicAI/StochasticDecisionTree/StochasticDecisionTree.h"
#include "NavigationSystem.h"
#include "ShieldRail/SkirmishShieldRailComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Enemy/SovietRefinery/SovietRefineryComponent.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Skirmish/SkirmishMatchSubsystem.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

ASkirmishEnemyController::ASkirmishEnemyController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	if (not GetRootComponent())
	{
		SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("SkirmishBaseAnchor")));
	}
	CreateDefaultSubobject<USkirmishConstructionComponent>(TEXT("SkirmishConstruction"));
	CreateDefaultSubobject<USkirmishScoutingComponent>(TEXT("SkirmishScouting"));
	// React: nearby units defend the base while hostile units stand near it; a free unit takes the map's supply points.
	CreateDefaultSubobject<USkirmishBaseDefenseComponent>(TEXT("SkirmishBaseDefense"));
	CreateDefaultSubobject<USkirmishSupplyCaptureComponent>(TEXT("SkirmishSupplyCapture"));
	CreateDefaultSubobject<UStrikeDivisionSkirmishComponent>(TEXT("StrikeDivisionSkirmish"));
	CreateDefaultSubobject<USkirmishDefenseLineComponent>(TEXT("SkirmishDefenseLines"));
	CreateDefaultSubobject<USkirmishWallComponent>(TEXT("SkirmishWalls"));
	CreateDefaultSubobject<USkirmishColdMortarComponent>(TEXT("SkirmishColdMortar"));
	// Only for the Director of Shield (Rails).
	CreateDefaultSubobject<USkirmishShieldRailComponent>(TEXT("SkirmishShieldRail"));
	// Soviet side only: every harvester gets a dropped escort vehicle (DA_SkirmishHarvesterEscorts).
	CreateDefaultSubobject<USkirmishHarvesterEscortComponent>(TEXT("SkirmishHarvesterEscort"));
	// Both sides: income, starting points, harvesters, batches, attack tempo and veterancy per match difficulty.
	M_DifficultyBonusComponent = CreateDefaultSubobject<USkirmishDifficultyBonusComponent>(TEXT("SkirmishDifficultyBonus"));
	// Watches what the hostile players do (air strikes, their army) and steers what is built and trained.
	CreateDefaultSubobject<USkirmishPerceptionComponent>(TEXT("SkirmishPerception"));
	// Soviet side only: draws the global abilities per difficulty and says when and where they may be used.
	CreateDefaultSubobject<USkirmishAbilityLoadoutComponent>(TEXT("SkirmishAbilityLoadout"));
	PersonalitySettings = TSoftObjectPtr<USkirmishPersonalitySettings>(FSoftObjectPath(
		TEXT("/Game/RTS_Survival/Blueprints/Player/EnemySkirmish/DA_SkirmishAIPersonalities.DA_SkirmishAIPersonalities")));
	constexpr float SkirmishTrainingPointsPerMinute = 14.f;
	M_EnemyLevelTraining.TrainingPointsPerMinute = SkirmishTrainingPointsPerMinute;
	M_EnemyAIMissionSettings.bAllowBuilding = true;
	// Skirmish combat orders use contacts seen by this side. The mission tree still supplies training pressure.
	M_EnemyAIMissionSettings.bAllowDirectControlStochasticDecisionTree = false;
	M_EnemyAIMissionSettings.bUnitsAttackMoveBetweenWaypoints = true;
}

void ASkirmishEnemyController::FilterEnemyGlobalAbilityOptions(const TArray<UGlobalAbility*>& AvailableAbilities,
                                                               TArray<TTuple<UGlobalAbility*, FVector>>& InOutOptions) const
{
	const USkirmishAbilityLoadoutComponent* const Loadout = FindComponentByClass<USkirmishAbilityLoadoutComponent>();
	if (not IsValid(Loadout))
	{
		// No loadout rules: a skirmish AI sends nothing rather than every ability from the first second.
		InOutOptions.Reset();
		return;
	}
	Loadout->FilterOptions(AvailableAbilities, InOutOptions);
}

void ASkirmishEnemyController::OnEnemyGlobalAbilityExecuted(const UGlobalAbility& Ability, const FVector& TargetLocation)
{
	if (USkirmishAbilityLoadoutComponent* const Loadout = FindComponentByClass<USkirmishAbilityLoadoutComponent>())
	{
		Loadout->OnAbilityExecuted(Ability, TargetLocation);
	}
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

const FSkirmishDifficultyBonus& ASkirmishEnemyController::GetDifficultyBonus() const
{
	static const FSkirmishDifficultyBonus NoBonus;
	// Not through the validator: the scouting component asks before every attack and a missing component means no bonus.
	return IsValid(M_DifficultyBonusComponent) ? M_DifficultyBonusComponent->GetBonus() : NoBonus;
}

void ASkirmishEnemyController::ApplyDifficultyBonus(const FSkirmishDifficultyBonus& Bonus)
{
	if (Bonus.MinHarvestersPerRefinery > 0)
	{
		// A build focus that already keeps more harvesters (Heavy Tank Roller) keeps its count.
		M_EnemyAIMissionSettings.MaxHarvestersPerRefinery = FMath::Max(
			M_EnemyAIMissionSettings.MaxHarvestersPerRefinery, Bonus.MinHarvestersPerRefinery);
	}
	if (Bonus.MaxUnitsTrainedPerBatch > 0)
	{
		M_EnemyAIMissionSettings.MaxUnitsTrainedPerBatch = FMath::Max(
			M_EnemyAIMissionSettings.MinUnitsTrainedPerBatch, Bonus.MaxUnitsTrainedPerBatch);
	}
	UEnemyStrategicAIComponent* const Strategy = GetEnemyStrategicAIComponent();
	if (not IsValid(Strategy))
	{
		RTSFunctionLibrary::ReportError("Skirmish difficulty bonus: " + GetName() +
			" has no strategic AI; harvesters, batches and starting points stay as they are.");
		return;
	}
	// The running strategic AI reads its own copy of the mission settings.
	FEnemyAIMissionSettings& LiveSettings = Strategy->GetEditableStrategicAIBlackboard().StrategicAIMissionSettings;
	LiveSettings.MaxHarvestersPerRefinery = M_EnemyAIMissionSettings.MaxHarvestersPerRefinery;
	LiveSettings.MaxUnitsTrainedPerBatch = M_EnemyAIMissionSettings.MaxUnitsTrainedPerBatch;
	ApplyDifficultyBonus_StartingPoints(*Strategy, Bonus.StartingPointsMultiplier);
}

void ASkirmishEnemyController::ApplyDifficultyBonus_StartingPoints(UEnemyStrategicAIComponent& Strategy,
                                                                   const float StartingPointsMultiplier) const
{
	// The starting points themselves were given already; this adds the part of the multiplier above 1.
	const float ExtraFraction = FMath::Max(0.f, StartingPointsMultiplier - 1.f);
	if (ExtraFraction <= 0.f)
	{
		return;
	}
	int32 StartingBuildingPoints = UStrikeDivisionSkirmishComponent::StartingBuildingPoints;
	if (not bStrikeDivision)
	{
		const USkirmishConstructionComponent* const Construction = FindComponentByClass<USkirmishConstructionComponent>();
		StartingBuildingPoints = IsValid(Construction) ? Construction->GetStartingBuildingPoints() : 0;
	}
	Strategy.AddBonusTrainingPoints(FMath::RoundToInt(M_EnemyLevelTraining.TrainingPointsStart * ExtraFraction));
	Strategy.AddBuildingPoints(FMath::RoundToInt(StartingBuildingPoints * ExtraFraction));
}

bool ASkirmishEnemyController::GetIsValidDifficultyBonusComponent() const
{
	if (IsValid(M_DifficultyBonusComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_DifficultyBonusComponent",
	                                                      "GetIsValidDifficultyBonusComponent", this);
	return false;
}

void ASkirmishEnemyController::BeginPlay()
{
	// Before anything of this player can spawn.
	BeginPlay_RegisterEnemyDirector();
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
	BeginPlay_ApplyPersonalityOption();
	(void)GetIsValidDifficultyBonusComponent();
	Super::BeginPlay();
	// Normal and Turtle prefer no family of their own, but a raiding side still keeps its light tanks up (the raid
	// rule decides; Turtle never raids).
	if (bStrikeDivision)
	{
		return;
	}
	ApplyTrainingPreference();
	constexpr float PreferenceIntervalSeconds = 15.f;
	GetWorldTimerManager().SetTimer(M_TrainingPreferenceTimer, this,
		&ASkirmishEnemyController::ApplyTrainingPreference, PreferenceIntervalSeconds, true);
}

void ASkirmishEnemyController::BeginPlay_ApplyPersonalityOption()
{
	// Keeps the code default options alive while one of them is applied.
	TArray<FSkirmishPersonalityOption> CodeOptions;
	const FSkirmishPersonalityOption* Option = nullptr;
	int32 OptionIndex = INDEX_NONE;
	int32 OptionCount = 0;
	const TCHAR* Source = TEXT("asset");
	const USkirmishPersonalitySettings* const Settings = PersonalitySettings.LoadSynchronous();
	if (IsValid(Settings))
	{
		OptionCount = Settings->GetOptionCount(Personality);
		Option = Settings->PickOption(Personality, PersonalityOptionIndex, OptionIndex);
	}
	if (not Option)
	{
		Source = TEXT("code");
		CodeOptions = SkirmishDecisionTree::BuildDefaultOptions(*this, Personality);
		OptionCount = CodeOptions.Num();
		OptionIndex = USkirmishPersonalitySettings::PickWeightedIndex(CodeOptions, PersonalityOptionIndex);
		Option = CodeOptions.IsValidIndex(OptionIndex) ? &CodeOptions[OptionIndex] : nullptr;
	}
	if (not Option)
	{
		RTSFunctionLibrary::ReportError("Skirmish AI found no personality option to play; it keeps its own tree.");
		return;
	}
	const bool bKeepAuthored = bUseAuthoredDecisionTree && IsValid(GetStrategicDecisionTree());
	if (not bKeepAuthored)
	{
		// Before Super::BeginPlay: the strategic component takes the tree when it initialises.
		M_StochasticDecisionTree = SkirmishDecisionTree::BuildTree(*this, Personality, Option);
	}
	bM_HasAttackStyleOverride = Option->bOverrideAttackStyle;
	M_AttackStyleOverride = SkirmishDecisionTree::ClampAttackStyle(Personality, Option->AttackStyle);
	ApplyPersonalityUnitRules(*Option);
	UE_LOG(LogTemp, Display,
	       TEXT("RTS_SKIRMISH_PERSONALITY_OPTION player=%d personality=%s option=\"%s\" index=%d of=%d source=%s tree=%s attack=%s"),
	       GetControlledPlayer(),
	       *StaticEnum<ESkirmishPersonality>()->GetNameStringByValue(static_cast<int64>(Personality)),
	       *Option->Name.ToString(), OptionIndex, OptionCount, Source,
	       bKeepAuthored ? TEXT("authored") : TEXT("core+option"),
	       bM_HasAttackStyleOverride
		       ? *FString::Printf(TEXT("%d-%d/%.0fs"), M_AttackStyleOverride.MinUnitsPerAttack,
		                          M_AttackStyleOverride.MaxUnitsPerAttack, M_AttackStyleOverride.CooldownSeconds)
		       : TEXT("personality"));
	if (IsValid(GetStrategicDecisionTree()))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_TREE player=%d %s"), GetControlledPlayer(),
		       *SkirmishDecisionTree::Describe(*GetStrategicDecisionTree()));
	}
}

void ASkirmishEnemyController::ApplyPersonalityUnitRules(const FSkirmishPersonalityOption& Option)
{
	if (bStrikeDivision || not Option.GetHasUnitRules())
	{
		return;
	}
	if (M_EnemyAIMissionSettings.GetHasTrainingRestriction())
	{
		// The build focus (Infantry And Armored Cars) already keeps the roster small; it wins over the option.
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_PERSONALITY_OPTION player=%d units=build_focus_wins"),
		       GetControlledPlayer());
		return;
	}
	TArray<ESquadSubtype> Squads = Option.OnlyTrainSquads;
	TArray<ETankSubtype> Tanks = Option.OnlyTrainTanks;
	const FEnemyTrainingOptionsForTechLevel* const TechLevels[] = {
		&M_EnemyLevelTraining.BasicInfantryOptions, &M_EnemyLevelTraining.LightTankOptions,
		&M_EnemyLevelTraining.MediumTankOptions, &M_EnemyLevelTraining.Tier2Options,
		&M_EnemyLevelTraining.AdvancedInfantryOptions, &M_EnemyLevelTraining.Tier3Options,
		&M_EnemyLevelTraining.ExperimentalOptions
	};
	// An empty only-list means the whole roster of that kind.
	const bool bAllSquads = Squads.IsEmpty();
	const bool bAllTanks = Tanks.IsEmpty();
	for (const FEnemyTrainingOptionsForTechLevel* const TechLevel : TechLevels)
	{
		if (bAllSquads)
		{
			for (const ESquadSubtype Squad : TechLevel->TrainableSquadSubtypes)
			{
				Squads.AddUnique(Squad);
			}
		}
		if (bAllTanks)
		{
			for (const ETankSubtype Tank : TechLevel->TrainableTankSubtypes)
			{
				Tanks.AddUnique(Tank);
			}
		}
	}
	Squads.RemoveAll([&Option](const ESquadSubtype Squad) { return Option.NeverTrainSquads.Contains(Squad); });
	Tanks.RemoveAll([&Option](const ETankSubtype Tank) { return Option.NeverTrainTanks.Contains(Tank); });
	M_EnemyAIMissionSettings.RestrictTrainingToSquads = Squads;
	M_EnemyAIMissionSettings.RestrictTrainingToTanks = Tanks;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_PERSONALITY_OPTION player=%d units squads=%d tanks=%d"),
	       GetControlledPlayer(), Squads.Num(), Tanks.Num());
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
	// Tops the family's pressure up to the target, so repeated calls keep it there instead of piling it up.
	const auto PreferUpTo = [&Training](const EAITrainingFocus Focus, const float TargetPressure, const TCHAR* Source)
	{
		FEnemyStrategicTrainingPressureContribution Contribution;
		Contribution.FocusPressure = Focus;
		Contribution.SourceDebugName = Source;
		Contribution.PressureAmount = FMath::Max(0.f, TargetPressure -
			Training.TrainingBuckets.FocusBuckets.FindRef(Focus));
		if (Contribution.PressureAmount > 0.f)
		{
			Training.AddTrainingPressureContribution(Contribution);
		}
		return Contribution.PressureAmount;
	};
	const auto Prefer = [&PreferUpTo](const EAITrainingFocus Focus)
	{
		constexpr float PreferredFamilyPressure = 3.f;
		PreferUpTo(Focus, PreferredFamilyPressure, TEXT("Skirmish build focus"));
	};
	// A side that raids keeps a share of its training on light tanks until it owns its raid detachment.
	USkirmishScoutingComponent* const Scouting = FindComponentByClass<USkirmishScoutingComponent>();
	const float RaidShare = IsValid(Scouting) ? Scouting->GetRaidTrainingShare(*this) : 0.f;
	// Before a light tank is unlocked the pressure would only spend training steps on nothing.
	if (RaidShare > 0.f && Strategy->GetCanTrainTankOfFocus(EAITrainingFocus::LightTanks))
	{
		float Total = 0.f;
		for (const TPair<EAITrainingFocus, float>& Bucket : Training.TrainingBuckets.FocusBuckets)
		{
			Total += Bucket.Value;
		}
		const float BucketBefore = Training.TrainingBuckets.FocusBuckets.FindRef(EAITrainingFocus::LightTanks);
		const float TopUp = SkirmishAttackJudgement::GetTopUpForShare(BucketBefore, Total, RaidShare);
		const float Added = PreferUpTo(EAITrainingFocus::LightTanks, BucketBefore + TopUp, TEXT("Skirmish raid detachment"));
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_RAID_TRAINING player=%d share=%.2f bucket_before=%.2f total=%.2f "
			       "added=%.2f own_raid_vehicles=%d"), GetControlledPlayer(), RaidShare, BucketBefore, Total, Added,
		       Scouting->GetLastOwnRaidVehicleCount());
	}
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
	const ESkirmishPersonality NewPersonality, const ESkirmishBuildFocus NewFocus,
	const EEnemyDirector NewEnemyDirector, const bool bUseShieldRails)
{
	if (HasActorBegunPlay() || Player < RTSPlayers::FirstAIPlayer || Player > RTSPlayers::MaxPlayers)
	{
		return;
	}
	ControlledPlayer = Player;
	bStrikeDivision = bUseStrikeDivision;
	Personality = NewPersonality;
	BuildFocus = NewFocus;
	EnemyDirector = NewEnemyDirector;
	bBuildsOnShieldRails = bUseShieldRails;
}

void ASkirmishEnemyController::BeginPlay_RegisterEnemyDirector() const
{
	UEnemyDirectorPlayersSubsystem* const DirectorPlayers = GetWorld()->GetSubsystem<UEnemyDirectorPlayersSubsystem>();
	if (not IsValid(DirectorPlayers))
	{
		RTSFunctionLibrary::ReportError("Skirmish AI player " + FString::FromInt(ControlledPlayer) +
			" found no enemy director subsystem; it plays the Director of Shield units.");
		return;
	}
	// The director picks Soviet unit classes; the German side never uses one.
	DirectorPlayers->SetPlayerEnemyDirector(ControlledPlayer,
	                                        bStrikeDivision ? EEnemyDirector::DirectorOfShield : EnemyDirector);
}

namespace SkirmishStartingForce
{
	// How far in front of the base anchor the starting force stands: past the core build squares, so the first
	// buildings are not blocked by idle units.
	constexpr double DistanceFromAnchor = 4000.0;
	// Gap between neighbours on the line.
	constexpr double Spacing = 750.0;
	// The Soviet HQ truck the AI starts with: a Light Forge (light vehicles factory) in Soviet dress, Nomadic_RusHq.
	const TCHAR* const HeadquartersClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/RusHQ/Rus_HQ_Truck.Rus_HQ_Truck_C");
	// How far behind its building spot the HQ truck starts.
	constexpr double HeadquartersDriveIn = 1200.0;
	// Spawn height above the ground so the wheels settle instead of starting buried.
	constexpr double TruckSpawnLift = 100.0;
	// How far above and below the anchor the HQ's ground is searched.
	constexpr double GroundTraceHalfHeight = 5000.0;
	// The base grid's turn step.
	constexpr float GridStepDegrees = 90.f;
	const FVector NavProjectExtent(600.0, 600.0, 2000.0);

	/** The unit and its soldiers join the fog now, hidden until the human player can see them. */
	void StartFogHiddenUntilSeen(AActor* Unit)
	{
		TArray<AActor*> Actors = {Unit};
		if (ASquadController* const Squad = Cast<ASquadController>(Unit))
		{
			for (ASquadUnit* const Soldier : Squad->GetSquadUnitsChecked())
			{
				Actors.Add(Soldier);
			}
		}
		for (AActor* const Actor : Actors)
		{
			if (UFowComp* const Fow = IsValid(Actor) ? Actor->FindComponentByClass<UFowComp>() : nullptr)
			{
				Fow->StartFowNowHiddenUntilSeen();
			}
		}
	}
}

TArray<FTrainingOption> ASkirmishEnemyController::GetSovietStartingForce(const ERTSGameDifficulty Difficulty)
{
	const FTrainingOption Harvester(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_T34_Harvester));
	const FTrainingOption T34(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_T34_76));
	const FTrainingOption T70(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_T70));
	const FTrainingOption Mosin(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Rus_Mosin));
	switch (Difficulty)
	{
	case ERTSGameDifficulty::NewToRTS:
		return {Harvester, T34, Mosin};
	case ERTSGameDifficulty::Normal:
		return {Harvester, T34, Mosin, Mosin};
	case ERTSGameDifficulty::Hard:
		return {Harvester, T34, T70, Mosin, Mosin};
	case ERTSGameDifficulty::Brutal:
	case ERTSGameDifficulty::Ironman:
	default:
		return {Harvester, Harvester, T34, T70, Mosin, Mosin};
	}
}

void ASkirmishEnemyController::SpawnStartingForce(const ERTSGameDifficulty Difficulty)
{
	if (bM_HasSpawnedStartingForce || bStrikeDivision || not HasAuthority() || FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	const USkirmishMatchSubsystem* const Match = GetWorld() ? GetWorld()->GetSubsystem<USkirmishMatchSubsystem>() : nullptr;
	if (not IsValid(Match) || not Match->GetIsSkirmishMatchRunning())
	{
		return;
	}
#if !UE_BUILD_SHIPPING
	// Tests: -SkirmishNoStartForce plays the lobby match without the starting units (baseline comparisons).
	if (FParse::Param(FCommandLine::Get(), TEXT("SkirmishNoStartForce")))
	{
		return;
	}
#endif
	bM_HasSpawnedStartingForce = true;
	FRotator HQFacing = FRotator::ZeroRotator;
	GetStartingForceLocations(0, HQFacing);
	SpawnHeadquarters(HQFacing);
	ARTSAsyncSpawner* const AsyncSpawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(AsyncSpawner))
	{
		RTSFunctionLibrary::ReportError("Skirmish AI " + GetName() + " has no async spawner; it starts without units.");
		return;
	}
	const TArray<FTrainingOption> Force = GetSovietStartingForce(Difficulty);
	FRotator Facing = FRotator::ZeroRotator;
	const TArray<FVector> Locations = GetStartingForceLocations(Force.Num(), Facing);
	const TWeakObjectPtr<ASkirmishEnemyController> WeakThis(this);
	FString Names;
	for (int32 Index = 0; Index < Force.Num(); ++Index)
	{
		const FTrainingOption& Option = Force[Index];
		if (not AsyncSpawner->GetHasClassForTrainingOption(Option))
		{
			RTSFunctionLibrary::ReportError("Skirmish AI start: no spawner class for " + Option.GetTrainingName() + ".");
			continue;
		}
		// The controller's player picks the director classes (Forge). Trained units keep the usual owner override;
		// the harvester always names this player, as its Blueprint's default owner is not guaranteed to be the AI's
		// (same as USovietRefineryComponent's harvesters).
		const bool bIsHarvester = Option.UnitType == EAllUnitType::UNType_Tank
			&& static_cast<ETankSubtype>(Option.SubtypeValue) == ETankSubtype::Tank_T34_Harvester;
		const int32 OwnerOverride = bIsHarvester ? GetControlledPlayer() : GetSpawnOwnerOverride();
		const bool bStarted = AsyncSpawner->AsyncSpawnOptionForPlayer(
			GetControlledPlayer(), Option, Locations[Index], TWeakObjectPtr<UObject>(this), Index,
			[WeakThis](const FTrainingOption& SpawnedOption, AActor* SpawnedActor, const int32 /*ID*/)
			{
				if (WeakThis.IsValid())
				{
					WeakThis->OnStartingUnitSpawned(SpawnedOption, SpawnedActor);
				}
			}, Facing, OwnerOverride);
		if (not bStarted)
		{
			RTSFunctionLibrary::ReportError("Skirmish AI start: could not start the spawn of " +
				Option.GetTrainingName() + ".");
			continue;
		}
		Names += Option.GetTrainingName() + TEXT(" ");
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_START player=%d difficulty=%s units=%s"), GetControlledPlayer(),
	       *StaticEnum<ERTSGameDifficulty>()->GetNameStringByValue(static_cast<int64>(Difficulty)), *Names);
}

TArray<FVector> ASkirmishEnemyController::GetStartingForceLocations(const int32 NumUnits, FRotator& OutFacing) const
{
	using namespace SkirmishStartingForce;
	const FVector Anchor = GetActorLocation();
	// Toward the middle of the starts this side would search (its enemies); the anchor's facing without a setup.
	FVector Toward = GetActorForwardVector();
	if (const USkirmishMatchSubsystem* const Match = GetWorld()->GetSubsystem<USkirmishMatchSubsystem>())
	{
		const TArray<FVector> EnemyStarts = Match->GetStartLocationsToSearch(GetControlledPlayer());
		if (not EnemyStarts.IsEmpty())
		{
			FVector Centre = FVector::ZeroVector;
			for (const FVector& Start : EnemyStarts)
			{
				Centre += Start;
			}
			Centre /= EnemyStarts.Num();
			const FVector Direction = (Centre - Anchor).GetSafeNormal2D();
			if (not Direction.IsNearlyZero())
			{
				Toward = Direction;
			}
		}
	}
	Toward = Toward.GetSafeNormal2D();
	OutFacing = FRotator(0.0, Toward.Rotation().Yaw, 0.0);
	const FVector Across(-Toward.Y, Toward.X, 0.0);
	const FVector LineCentre = Anchor + Toward * DistanceFromAnchor;
	const UNavigationSystemV1* const Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	TArray<FVector> Locations;
	Locations.Reserve(NumUnits);
	for (int32 Index = 0; Index < NumUnits; ++Index)
	{
		const double Offset = (Index - (NumUnits - 1) * 0.5) * Spacing;
		const FVector Desired = LineCentre + Across * Offset;
		FNavLocation Projected;
		Locations.Add(IsValid(Nav) && Nav->ProjectPointToNavigation(Desired, Projected, NavProjectExtent)
			              ? Projected.Location
			              : Desired);
	}
	return Locations;
}

void ASkirmishEnemyController::SpawnHeadquarters(const FRotator& Facing)
{
	using namespace SkirmishStartingForce;
	UClass* const HQClass = LoadClass<ANomadicVehicle>(nullptr, HeadquartersClassPath);
	if (not IsValid(HQClass))
	{
		RTSFunctionLibrary::ReportError("Skirmish AI " + GetName() + ": no Soviet HQ class at " + FString(HeadquartersClassPath));
		return;
	}
	const FVector Anchor = GetActorLocation();
	FVector Ground = Anchor;
	FHitResult Hit;
	const FCollisionObjectQueryParams GroundQuery(ECC_WorldStatic);
	if (GetWorld()->LineTraceSingleByObjectType(Hit, Anchor + FVector(0.0, 0.0, GroundTraceHalfHeight),
	                                            Anchor - FVector(0.0, 0.0, GroundTraceHalfHeight), GroundQuery))
	{
		Ground = Hit.ImpactPoint;
	}
	// Square to the base grid (world axes) like the AI's other core buildings and the wall rings.
	float Yaw = FMath::RoundToFloat(Facing.Yaw / GridStepDegrees) * GridStepDegrees;
	if (USkirmishShieldRailComponent* const Rails = USkirmishShieldRailComponent::FindActive(this))
	{
		Yaw = Rails->PlaceHeadquarters(Ground, Yaw);
	}
	const FRotator BuildRotation(0.f, Yaw, 0.f);
	// The truck sets out a little behind its spot and drives onto it, as a player's HQ would.
	const FVector TruckStart = Ground - BuildRotation.Vector() * HeadquartersDriveIn + FVector(0.0, 0.0, TruckSpawnLift);
	ANomadicVehicle* const HQ = Cast<ANomadicVehicle>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*GetWorld(), HQClass,
		FTransform(BuildRotation, TruckStart), static_cast<uint8>(GetControlledPlayer()),
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn));
	if (not IsValid(HQ))
	{
		RTSFunctionLibrary::ReportError("Skirmish AI " + GetName() + " could not spawn its HQ truck.");
		return;
	}
	// The Light Forge parent's graph names it a German light factory; the AI's truck is the Soviet HQ (crew, sell
	// and HQ checks go by this subtype). Set after spawning, as the graph sets it in BeginPlay.
	HQ->InitializeSovietHeadquarters();
	const ECommandQueueError Error = HQ->CreateBuildingAtLocation(Ground, BuildRotation, true);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_START hq player=%d actor=%s at=(%.0f,%.0f,%.0f) yaw=%.0f order=%d"),
	       GetControlledPlayer(), *HQ->GetName(), Ground.X, Ground.Y, Ground.Z, Yaw, static_cast<int32>(Error));
}

void ASkirmishEnemyController::OnStartingUnitSpawned(const FTrainingOption& Option, AActor* SpawnedActor)
{
	if (not IsValid(SpawnedActor))
	{
		return;
	}
	LogSpawnedUnitOwnerMismatch(SpawnedActor);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_START spawned player=%d unit=%s actor=%s at=(%.0f,%.0f,%.0f)"),
	       GetControlledPlayer(), *Option.GetTrainingName(), *SpawnedActor->GetName(),
	       SpawnedActor->GetActorLocation().X, SpawnedActor->GetActorLocation().Y, SpawnedActor->GetActorLocation().Z);
	SkirmishStartingForce::StartFogHiddenUntilSeen(SpawnedActor);
	if (Option.UnitType == EAllUnitType::UNType_Tank
		&& static_cast<ETankSubtype>(Option.SubtypeValue) == ETankSubtype::Tank_T34_Harvester)
	{
		// Waits beside the base until the first refinery starts and takes it, wherever that refinery stands.
		SpawnedActor->Tags.AddUnique(SovietRefinery::StartingHarvesterTag);
		return;
	}
	if (ASquadController* const Squad = Cast<ASquadController>(SpawnedActor);
		Squad && not Squad->GetIsSquadFullyLoadedAndInitialized())
	{
		// Soldiers that did not exist yet join the fog once the squad has loaded.
		Squad->OnSquadFullyLoaded.AddWeakLambda(this, [](ASquadController* LoadedSquad)
		{
			SkirmishStartingForce::StartFogHiddenUntilSeen(LoadedSquad);
		});
	}
	if (UEnemyStrategicAIComponent* const Strategy = GetEnemyStrategicAIComponent())
	{
		// Same path as dropped units: the AI's direct control picks them up (a squad once it has loaded).
		Strategy->RegisterDroppedUnitWithBlackboardWhenReady(SpawnedActor);
	}
}
