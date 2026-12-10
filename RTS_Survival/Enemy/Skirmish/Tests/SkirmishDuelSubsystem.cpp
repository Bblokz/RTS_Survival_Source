#include "SkirmishDuelSubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "RTS_Survival/Utils/RTSMapTests/DamageHooks/DamageMapTestHooks.h"

#if RTS_WITH_MAP_TESTS
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "EngineUtils.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishScoutingComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishConstructionComponent.h"
#include "RTS_Survival/Enemy/Skirmish/StrikeDivisionSkirmishComponent.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/RTSTrenchModification.h"
#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirector.h"
#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirectorUnitOverrideSettings.h"
#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirectorUnitOverridesDataAsset.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace SkirmishDuel
{
	// Enough for the opening build order and the trench line beside it.
	constexpr int32 StrikeTrenchRunBuildingPoints = 200;

	// -SkirmishDuelStrikeTrench: the duel also waits for the Strike Division's own trench line and a position on it.
	bool IsStrikeTrenchRun()
	{
		return FParse::Param(FCommandLine::Get(), TEXT("SkirmishDuelStrikeTrench"));
	}

	// -SkirmishDuelForge: the Soviet side (player 3) plays the Director of Forge.
	bool IsForgeRun()
	{
		return FParse::Param(FCommandLine::Get(), TEXT("SkirmishDuelForge"));
	}

	constexpr int32 SovietPlayer = 3;
	constexpr double ForgeUnitScanIntervalSeconds = 5.0;
}
#endif

bool USkirmishDuelSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("SkirmishDuel"));
#else
	return false;
#endif
}

TStatId USkirmishDuelSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USkirmishDuelSubsystem, STATGROUP_Tickables);
}

void USkirmishDuelSubsystem::Deinitialize()
{
#if RTS_WITH_MAP_TESTS
	FDamageMapTestHooks::OnDamageApplied().RemoveAll(this);
#endif
	Super::Deinitialize();
}

void USkirmishDuelSubsystem::Tick(float DeltaSeconds)
{
#if RTS_WITH_MAP_TESTS
	if (bM_Finished)
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (M_FirstTick == 0)
	{
		M_FirstTick = Now;
	}
	if (Now - M_FirstTick < 5)
	{
		return;
	}
	if (ACPPController* Player = Cast<ACPPController>(GetWorld()->GetFirstPlayerController()); Player && Player->GetIsGameOnPause())
	{
		Player->PauseAndLockGame(false);
		Player->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	if (M_StartedAt == 0)
	{
		if (not StartDuel())
		{
			Finish(false);
			return;
		}
		M_StartedAt = Now;
	}
	if (Now - M_LastStatusAt >= 30)
	{
		M_LastStatusAt = Now;
		CheckSideObjectives(true);
	}
	if (SkirmishDuel::IsForgeRun() && Now - M_LastForgeScanAt >= SkirmishDuel::ForgeUnitScanIntervalSeconds)
	{
		M_LastForgeScanAt = Now;
		RecordForgeSideUnits();
	}
	const bool bExchangedFire = M_PlayerThreeDamage > 0 && M_PlayerFourDamage > 0;
	const bool bHasTrenchPosition = not SkirmishDuel::IsStrikeTrenchRun() || CountStrikeTrenchPositions(false) > 0;
	const bool bForgeUnitsMet = not SkirmishDuel::IsForgeRun() ||
		(M_SeenForgeUnits.Num() > 0 && M_SeenReplacedBaseUnits.Num() == 0);
	const bool bObjectivesMet = bExchangedFire && bHasTrenchPosition && bForgeUnitsMet && CheckSideObjectives(false);
	if (bObjectivesMet || Now - M_StartedAt > 600)
	{
		Finish(bObjectivesMet);
	}
#endif
}

#if RTS_WITH_MAP_TESTS
bool USkirmishDuelSubsystem::StartDuel()
{
	if (URTSGameInstance* Instance = GetWorld()->GetGameInstance<URTSGameInstance>(); Instance && not Instance->GetHasPlayerFaction())
	{
		Instance->SetPlayerFaction(ERTSFaction::GerStrikeDivision);
	}
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (not Player)
	{
		return false;
	}
	if (auto* Start = Player->FindComponentByClass<UPlayerStartGameControl>())
	{
		if (Start->GetIsWaitingForPlayerToStart())
		{
			Start->PlayerStartedGame();
		}
	}
	// The map already owns player 2. Use its flat combat test field and the two free AI slots.
	for (int32 Slot = 3; Slot <= 4; ++Slot)
	{
		const FVector Anchor(16796 + (Slot == 3 ? -6500 : 6500), -15808, 0);
		FHitResult Hit;
		const FVector Trace(0, 0, 50000);
		if (not GetWorld()->LineTraceSingleByChannel(Hit, Anchor + Trace, Anchor - Trace, COLLISION_TRACE_LANDSCAPE))
		{
			return false;
		}
		if (not SpawnResourceSites(Hit.ImpactPoint))
		{
			return false;
		}
		const FTransform Transform(FRotator::ZeroRotator, Hit.ImpactPoint);
		auto* Controller = GetWorld()->SpawnActorDeferred<ASkirmishEnemyController>(
			ASkirmishEnemyController::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (not Controller)
		{
			return false;
		}
		// The Forge run puts the Soviet side on tanks too: the T-34 family has Forge overrides.
		const bool bForgeSovietSide = Slot == SkirmishDuel::SovietPlayer && SkirmishDuel::IsForgeRun();
		const ESkirmishBuildFocus SovietFocus = bForgeSovietSide
			                                        ? ESkirmishBuildFocus::TankLover
			                                        : ESkirmishBuildFocus::InfantryAndArmoredCars;
		Controller->ConfigureSkirmishPlayer(Slot, Slot == 4, ESkirmishPersonality::Aggressive,
			Slot == SkirmishDuel::SovietPlayer ? SovietFocus : ESkirmishBuildFocus::TankLover,
			bForgeSovietSide ? EEnemyDirector::DirectorOfForge : EEnemyDirector::DirectorOfShield);
		Controller->FinishSpawning(Transform);
		UEnemyStrategicAIComponent* Economy = Controller->GetEnemyStrategicAIComponent();
		if (Slot == 4 && SkirmishDuel::IsStrikeTrenchRun() && IsValid(Economy))
		{
			Economy->AddBuildingPoints(SkirmishDuel::StrikeTrenchRunBuildingPoints);
		}
	}
	FDamageMapTestHooks::OnDamageApplied().AddUObject(this, &USkirmishDuelSubsystem::RecordDamage);
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 2.f);
	return not SkirmishDuel::IsForgeRun() || CollectForgeClassPaths();
}

bool USkirmishDuelSubsystem::CollectForgeClassPaths()
{
	const FEnemyDirectorUnitOverrides* const ForgeOverrides =
		UEnemyDirectorUnitOverrideSettings::FindDirectorUnitOverrides(EEnemyDirector::DirectorOfForge);
	const ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(GetWorld());
	if (ForgeOverrides == nullptr || not IsValid(Spawner))
	{
		UE_LOG(LogTemp, Error, TEXT("RTS_SKIRMISH_DUEL forge: no Forge overrides asset or no async spawner."));
		return false;
	}
	TMap<FTrainingOption, TSoftClassPtr<AActor>> ForgeClasses;
	ForgeOverrides->CollectUnitClasses(ForgeClasses);
	for (const TPair<FTrainingOption, TSoftClassPtr<AActor>>& ForgeClass : ForgeClasses)
	{
		const TSoftClassPtr<AActor> BaseClass = Spawner->GetTrainingOptionClass(ForgeClass.Key);
		if (BaseClass.IsNull() || BaseClass == ForgeClass.Value)
		{
			continue;
		}
		M_ForgeClassPaths.Add(ForgeClass.Value.ToString());
		M_ReplacedBaseClassPaths.Add(BaseClass.ToString());
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_DUEL forge: %d unit types have a Forge class"), M_ForgeClassPaths.Num());
	return M_ForgeClassPaths.Num() > 0;
}

void USkirmishDuelSubsystem::RecordForgeSideUnits()
{
	for (TActorIterator<AActor> Actor(GetWorld()); Actor; ++Actor)
	{
		if (FRTSPlayers::GetOwningPlayerOfActor(*Actor) != SkirmishDuel::SovietPlayer)
		{
			continue;
		}
		const FString ClassPath = Actor->GetClass()->GetPathName();
		if (M_ForgeClassPaths.Contains(ClassPath) && not M_SeenForgeUnits.Contains(Actor->GetName()))
		{
			M_SeenForgeUnits.Add(Actor->GetName());
			UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_DUEL forge unit %s"), *ClassPath);
		}
		if (M_ReplacedBaseClassPaths.Contains(ClassPath) && not M_SeenReplacedBaseUnits.Contains(Actor->GetName()))
		{
			M_SeenReplacedBaseUnits.Add(Actor->GetName());
			UE_LOG(LogTemp, Warning, TEXT("RTS_SKIRMISH_DUEL forge: base class %s spawned for the Forge side"),
			       *ClassPath);
		}
	}
}

void USkirmishDuelSubsystem::RecordDamage(const FMapTestDamageReport& Damage)
{
	if (Damage.AttackingPlayer == 3 && Damage.VictimOwner == 4)
	{
		M_PlayerThreeDamage += Damage.AppliedDamage;
	}
	if (Damage.AttackingPlayer == 4 && Damage.VictimOwner == 3)
	{
		M_PlayerFourDamage += Damage.AppliedDamage;
	}
}

bool USkirmishDuelSubsystem::SpawnResourceSites(const FVector& Anchor)
{
	const TCHAR* Paths[] = {
		TEXT("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Radixite/Resource_Radixite_Crystal_NoDecal.Resource_Radixite_Crystal_NoDecal_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Metal/Resource_Metal_Barrels.Resource_Metal_Barrels_C")
	};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Paths); ++Index)
	{
		const FVector Site = Anchor + FVector(Index == 0 ? -800 : 800, -3200, 0);
		FHitResult Hit;
		const FVector Height(0, 0, 5000);
		UClass* Resource = LoadClass<AActor>(nullptr, Paths[Index]);
		if (not Resource || not GetWorld()->LineTraceSingleByChannel(Hit, Site + Height, Site - Height, COLLISION_TRACE_LANDSCAPE)
			|| not GetWorld()->SpawnActor<AActor>(Resource, Hit.ImpactPoint, FRotator::ZeroRotator))
		{
			return false;
		}
	}
	return true;
}

bool USkirmishDuelSubsystem::CheckSideObjectives(const bool bLog) const
{
	int32 ReadySides = 0;
	for (TActorIterator<ASkirmishEnemyController> Side(GetWorld()); Side; ++Side)
	{
		const auto* Scout = Side->FindComponentByClass<USkirmishScoutingComponent>();
		const auto* Construction = Side->FindComponentByClass<USkirmishConstructionComponent>();
		const auto* Strike = Side->FindComponentByClass<UStrikeDivisionSkirmishComponent>();
		if (not Scout || not Construction || not Strike)
		{
			continue;
		}
		const int32 Buildings = Side->GetIsStrikeDivision() ? Strike->GetDeployedBuildingCount() : Construction->GetConstructedBuildingCount();
		const int32 Units = Side->GetIsStrikeDivision() ? Strike->GetProducedUnitCount() :
			Side->GetEnemyStrategicAIComponent()->GetAliveBuildingTrainedUnitCount();
		if (bLog)
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_DUEL P%d buildings=%d produced=%d scouts=%d contacts=%d attacks=%d"),
				Side->GetControlledPlayer(), Buildings, Units, Scout->GetScoutMoveCount(), Scout->GetObservedHostileBaseCount(),
				Scout->GetAttackOrderCount());
		}
		const int32 RequiredBuildings = Side->GetIsStrikeDivision() ? 2 : 1;
		const int32 Opponent = Side->GetControlledPlayer() == 3 ? 4 : 3;
		const bool bHasMilitaryProducer = not Side->GetIsStrikeDivision() || Strike->GetMilitaryProducerCount() > 0;
		if (Buildings >= RequiredBuildings && bHasMilitaryProducer && Units > 0 && Scout->HasOrderedAttackAgainstPlayer(Opponent))
		{
			++ReadySides;
		}
	}
	return ReadySides == 2;
}

int32 USkirmishDuelSubsystem::CountStrikeTrenchPositions(const bool bLog) const
{
	int32 Lines = 0;
	int32 Positions = 0;
	int32 MannedPositions = 0;
	for (TActorIterator<ASkirmishEnemyController> Side(GetWorld()); Side; ++Side)
	{
		const auto* Strike = Side->FindComponentByClass<UStrikeDivisionSkirmishComponent>();
		if (not Strike || not Side->GetIsStrikeDivision())
		{
			continue;
		}
		for (const TWeakObjectPtr<ARTSFieldTrench>& Line : Strike->GetTrenchLines())
		{
			if (not Line.IsValid())
			{
				continue;
			}
			++Lines;
			CountPositionsOfLine(*Line, Positions, MannedPositions);
		}
	}
	if (bLog)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_DUEL strike_trench lines=%d positions=%d manned=%d"),
			Lines, Positions, MannedPositions);
	}
	return Positions;
}

void USkirmishDuelSubsystem::CountPositionsOfLine(const ARTSFieldTrench& Line, int32& OutPositions, int32& OutManned) const
{
	for (int32 PieceIndex = 0; PieceIndex < Line.GetPieces().Num(); ++PieceIndex)
	{
		const ARTSTrenchModification* Position = Line.GetModificationOfPiece(PieceIndex);
		if (not IsValid(Position))
		{
			continue;
		}
		++OutPositions;
		OutManned += Position->GetIsManned() ? 1 : 0;
	}
}

void USkirmishDuelSubsystem::Finish(const bool bPassed)
{
	bM_Finished = true;
	CheckSideObjectives(true);
	if (SkirmishDuel::IsStrikeTrenchRun())
	{
		CountStrikeTrenchPositions(true);
	}
	if (SkirmishDuel::IsForgeRun())
	{
		RecordForgeSideUnits();
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_DUEL forge forge_units=%d replaced_base_units=%d"),
		       M_SeenForgeUnits.Num(), M_SeenReplacedBaseUnits.Num());
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_DUEL RESULT %s P3_damage=%.1f P4_damage=%.1f"),
		bPassed ? TEXT("PASS") : TEXT("FAIL"), M_PlayerThreeDamage, M_PlayerFourDamage);
	FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
}
#endif









