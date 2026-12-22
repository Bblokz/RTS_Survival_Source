#include "CoopEnemyPolicy.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"
#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Game/Net/Lobby/RTSCoopMatchSetup.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Enemy/TrainingAndUnitCreation/EnemyBuildingTrainer/EnemyBuildingTrainerComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishDecisionTree.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"

FCoopEnemyPolicy* FCoopEnemyPolicy::Active = nullptr;

bool FCoopEnemyPolicy::Owns(const UObject* Context) const
{
	const auto* World = M_MatchWorld.Get();
	return World && Context && Context->GetWorld() == World;
}

FCoopEnemyPolicy::~FCoopEnemyPolicy()
{
	Stop();
}

bool FCoopEnemyPolicy::Start(UWorld& World, const FRTSCoopMatchSetup& Setup, FCoopEnemyBindings Bindings)
{
	if (Active || World.GetNetMode() != NM_ListenServer || not Setup.Legal()
		|| (Setup.Shared.Map != ERTSCoopMap::Berlin && not RTSLobby::Fixture())
		|| not Bindings.Bounds.IsInsideOrOn(Bindings.Home.GetLocation()) || Bindings.Starts.Num() != 2
		|| not Bindings.RollTank || not Bindings.Resolve || not Bindings.HQ || not Bindings.AliveMask || not Bindings.Value
		|| not Bindings.Route || not Bindings.Phase || not Bindings.Fault || not Bindings.AlarmRaised
		|| not Bindings.AcceptedSequence || FRTSPlayers::EnemySeat() != CoopEnemy::Soviet
		|| not Bindings.LessThreatened || not Bindings.AtForecourt
		|| not Bindings.StrikeCV || not Bindings.SourceEnded
		|| not Bindings.RequestFilm || not Bindings.RunnerSet || not Bindings.RailProgress)
	{
		return false;
	}
	if (Bindings.Sources.IsEmpty() || not ValidSources(Bindings.Sources))
	{
		return false;
	}
	return Spawn(World,Setup,MoveTemp(Bindings));
}

bool FCoopEnemyPolicy::ValidSources(const TArray<FCoopSourceSpec>& Sources)
{
	TSet<FName> Unique;
	for (const auto& Spec : Sources)
	{
		if (Spec.Id.IsNone() || Unique.Contains(Spec.Id) || Spec.Delay < 0
			|| (Spec.Count != 1 && Spec.Interval <= 0)
			|| (Spec.Kind == ECoopSource::Muster && (Spec.Gather <= 0 || Spec.TankGap <= 0)))
		{
			return false;
		}
		Unique.Add(Spec.Id);
	}
	return true;
}

bool FCoopEnemyPolicy::Spawn(UWorld& World, const FRTSCoopMatchSetup& Setup, FCoopEnemyBindings Bindings)
{
	M_Map = MoveTemp(Bindings);
	M_Limits = {Setup.Shared.Difficulty,Setup.Shared.Personality};
	M_Seed = Setup.Seed;
	M_Random.Initialize(static_cast<int32>(M_Seed));
	UClass* Type = M_Map.ControllerClass.Get();
	if (not Type || not Type->IsChildOf(ASkirmishEnemyController::StaticClass()))
	{
		return false;
	}
	M_MatchWorld = &World;
	Active = this;
	ASkirmishEnemyController* Controller = World.SpawnActorDeferred<ASkirmishEnemyController>(
		Type, M_Map.Home, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	M_Controller = Controller;
	if (not GetIsValidController() || not Configure(*Controller))
	{
		Stop();
		return false;
	}
	bM_Running = true;
	M_Pressure.Retarget(M_Map.AliveMask());
	Controller->FinishSpawning(M_Map.Home);
	if (not GetIsValidController())
	{
		Stop();
		return false;
	}
	Opening(*Controller);
	M_Map.Phase(Alarm().Phase, Alarm().Fact);
	for (const auto& Source : M_Map.Sources)
	{
		if (Source.Kind == ECoopSource::Air)
		{
			StartSource(Source.Id,1,Source.Delay);
		}
	}
	return true;
}

bool FCoopEnemyPolicy::Configure(ASkirmishEnemyController& Controller)
{
	Controller.ConfigureSkirmishPlayer(CoopEnemy::Soviet, false, M_Limits.Personality,
		ESkirmishBuildFocus::Normal, EEnemyDirector::DirectorOfShield);
	Controller.bUseAuthoredDecisionTree = false;
	const auto* Asset = Controller.PersonalitySettings.LoadSynchronous();
	const int32 Count = Asset ? Asset->GetOptionCount(M_Limits.Personality) : 0;
	TArray<FSkirmishPersonalityOption> Options;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		int32 Selected = INDEX_NONE;
		const auto* Option = Asset->PickOption(M_Limits.Personality, Index, Selected);
		if (Option)
		{
			Options.Add(*Option);
		}
	}
	if (Options.IsEmpty())
	{
		Options = SkirmishDecisionTree::BuildDefaultOptions(Controller, M_Limits.Personality);
	}
	float Total = 0;
	for (const auto& Option : Options)
	{
		Total += FMath::Max(0.f, Option.Weight);
	}
	float Roll = M_Random.FRand() * Total;
	Controller.PersonalityOptionIndex = INDEX_NONE;
	for (int32 Index = 0; Index < Options.Num(); ++Index)
	{
		if (Options[Index].Weight <= 0)
		{
			continue;
		}
		Controller.PersonalityOptionIndex = Index;
		Roll -= Options[Index].Weight;
		if (Roll < 0)
		{
			break;
		}
	}
	return Controller.PersonalityOptionIndex != INDEX_NONE;
}

void FCoopEnemyPolicy::Opening(ASkirmishEnemyController& Controller)
{
	Controller.bM_HasSpawnedStartingForce = true;
	Controller.SpawnHeadquarters(M_Map.Home.Rotator());
	if (auto* Strategy = Controller.GetEnemyStrategicAIComponent())
	{
		Clamp(Strategy->GetEditableEnemyTrainingState().TrainingPoints);
	}
	TSet<TWeakObjectPtr<AActor>> Registered;
	const auto Buildings = M_Map.Buildings;
	for (const auto& Building : Buildings)
	{
		if (Building.IsValid() && not Registered.Contains(Building))
		{
			Registered.Add(Building);
			RecordBuilding(*Building.Get());
		}
	}
	const auto Force = Controller.GetSovietStartingForce(Difficulty());
	FRotator Facing;
	const auto Locations = Controller.GetStartingForceLocations(Force.Num(), Facing);
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(&Controller);
	for (int32 Index = 0; Index < Force.Num(); ++Index)
	{
		const auto Option = Force[Index];
		if (Option.UnitType != EAllUnitType::UNType_Tank || Option.SubtypeValue != static_cast<uint8>(ETankSubtype::Tank_T34_Harvester))
		{
			M_Opening.Add(Option);
			continue;
		}
		const auto Weak = M_Controller;
		if (not IsValid(Spawner) || not Locations.IsValidIndex(Index) || not Spawner->AsyncSpawnOptionForPlayer(
			CoopEnemy::Soviet,Option,Locations[Index],TWeakObjectPtr<UObject>(&Controller),Index,
			[Weak](const FTrainingOption& Type,AActor* Unit,int32)
			{
				if (Weak.IsValid())
				{
					Weak->OnStartingUnitSpawned(Type,Unit);
				}
			},Facing,CoopEnemy::Soviet))
		{
			M_Map.Fault(TEXT("Opening"),TEXT("Harvester spawn refused"));
		}
	}
}

void FCoopEnemyPolicy::BuyOpening()
{
	if (M_Opening.IsEmpty() || not GetIsValidController())
	{
		return;
	}
	auto* Strategy = M_Controller->GetEnemyStrategicAIComponent();
	if (not IsValid(Strategy))
	{
		return;
	}
	Strategy->Training_RefreshBuildingTrainers();
	const FTrainingOption Option = M_Opening[0];
	auto* Trainer = Strategy->Training_PickBuildingTrainer(Option);
	const int32 Cost = Strategy->Training_GetTrainingOptionCost(Option);
	if (not IsValid(Trainer) || not Strategy->Training_TrySpendTrainingPoints(Cost))
	{
		return;
	}
	if (not Trainer->EnqueueTraining(Option,Cost,Strategy))
	{
		Strategy->RefundTrainingPoints(Cost);
	}
	M_Opening.RemoveAt(0);
}

void FCoopEnemyPolicy::Stop()
{
	if (Active != this)
	{
		return;
	}
	bM_Running = false;
	M_FirstMoves.Reset();
	bM_IssuingMoves = false;
	M_Routing.Reset();
	M_Routes.Reset();
	M_Departures.Reset();
	M_ReviewKeys.Reset();
	DisconnectAbilities();
	if (auto* Controller = M_Controller.Get())
	{
		if (auto* Fallback = UEnemyFallbackSubsystem::GetEnemyFallbackSubsystem(Controller))
		{
			Fallback->StopFallbackWatch();
		}
		Controller->Destroy();
	}
	M_Controller.Reset();
	Active = nullptr;
}

bool FCoopEnemyPolicy::GetIsValidController() const
{
	if (M_Controller.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("Coop Berlin has no live Soviet controller");
	return false;
}

void FCoopEnemyPolicy::Freeze(const bool bFrozen)
{
	bM_Frozen = bFrozen;
}

void FCoopEnemyPolicy::BeginStep(const int64 Ms, const uint64 Tick)
{
	RTS_COOP_COST(Policy);
	if (not bM_Running || bM_Frozen || Ms < M_Now || Tick < M_Tick)
	{
		return;
	}
	M_Now = Ms;
	M_Tick = Tick;
	M_Pressure.Retarget(M_Map.AliveMask());
	if (Alarm().Phase == ECoopEnemyPhase::AlarmRaised && Tick > Alarm().Fact.Tick)
	{
		M_Map.Alarm.Phase = ECoopEnemyPhase::ActiveWar;
		M_Map.Phase(Alarm().Phase, Alarm().Fact);
	}
	M_Pressure.Limit = Quiet() ? 0 : M_Limits.Pressure(M_Now - Alarm().Fact.Ms);
	if (M_Now >= M_NextReview)
	{
		constexpr int64 ReviewMs = 250;
		M_NextReview = Ms + ReviewMs;
		if (M_ReviewKeys.IsEmpty())
		{
			M_Claims.Rows.GetKeys(M_ReviewKeys);
		}
		ReviewEffects();
		BuyOpening();
	}
	constexpr int32 ReviewsPerFrame = 4;
	for (int32 Count = 0; Count < ReviewsPerFrame && not M_ReviewKeys.IsEmpty(); ++Count)
	{
		Review(M_ReviewKeys.Pop(EAllowShrinking::No));
	}
	AdvanceRoute();
	TrainStep();
	Schedule();
}

void FCoopEnemyPolicy::EndStep()
{
	RTS_COOP_COST(Policy);
	if (not bM_Running || bM_Frozen)
	{
		return;
	}
	PollRunners();
	if (M_Map.Alarm.CheckDue(M_Now))
	{
		CheckPatrols();
	}
	const auto Retry = MoveTemp(M_Handoff.Retry);
	for (const uint64 Key : Retry)
	{
		Transfer(Key);
	}
	PublishRail();
}

bool FCoopEnemyPolicy::ReserveJob(UEnemyBuildingTrainerComponent& Trainer, const int32 Job, const FTrainingOption& Option)
{
	RTS_COOP_COST(Policy);
	const int32 CV = M_Map.Value(Option);
	if (not bM_Running || bM_Frozen || CV <= 0 || (Quiet() && CV > M_Limits.Army(M_Now) - M_Claims.ArmyCV))
	{
		if (M_Now >= M_NextTrainingNotice)
		{
			constexpr int64 NoticeMs = 30000;
			M_NextTrainingNotice = M_Now + NoticeMs;
			UE_LOG(LogTemp, Log, TEXT("COOP_ENEMY training held value=%d army=%d limit=%d"),
				CV, M_Claims.ArmyCV, M_Limits.Army(M_Now));
		}
		return false;
	}
	FCoopClaim Claim;
	Claim.Charge.CV = CV;
	Claim.Type = Option;
	Claim.Issuer = ECoopIssuer::Army;
	Claim.bPurchased = true;
	Claim.Source = TEXT("Training");
	M_Paid.Add({TWeakObjectPtr<UEnemyBuildingTrainerComponent>(&Trainer),Job}, M_Claims.Allocate(Claim));
	return true;
}

void FCoopEnemyPolicy::FinishJob(const TWeakObjectPtr<UEnemyBuildingTrainerComponent> Trainer, const int32 Job, AActor* Unit)
{
	RTS_COOP_COST(Policy);
	uint64 Key = 0;
	if (not M_Paid.RemoveAndCopyValue({Trainer,Job}, Key))
	{
		return;
	}
	if (not M_Claims.Bind(Key, Unit))
	{
		M_Claims.Remove(Key);
		return;
	}
	++M_Stats.Trained;
}

void FCoopEnemyPolicy::Clamp(int32& Points) const
{
	if (Quiet())
	{
		Points = FMath::Min(Points, CoopEnemy::BankLimit);
	}
}

ERTSGameDifficulty FCoopEnemyPolicy::Difficulty() const
{
	return M_Limits.Difficulty;
}

bool FCoopEnemyPolicy::War() const
{
	return bM_Running && not bM_Frozen && Alarm().Phase == ECoopEnemyPhase::ActiveWar;
}

bool FCoopEnemyPolicy::Quiet() const
{
	return Alarm().Phase == ECoopEnemyPhase::Undetected;
}

const FCoopBerlinAlarm& FCoopEnemyPolicy::Alarm() const
{
	return M_Map.Alarm;
}

const FCoopPressureLedger& FCoopEnemyPolicy::Pressure() const
{
	return M_Pressure;
}

const TArray<FVector>& FCoopEnemyPolicy::Starts() const
{
	return M_Map.Starts;
}
