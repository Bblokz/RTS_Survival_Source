// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisShaftTest.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "AIController.h"
#include "Components/SlateWrapperTypes.h"
#include "EngineUtils.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Environment/ParisCatacombs/ParisCatacombEntrance.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTarget.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisDirector.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisShaftGuard.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisStatus.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/WorldBuilder/Tests/WorldBuilderTestChecks.h"

DEFINE_LOG_CATEGORY_STATIC(LogCoopParisShaft, Log, All);

namespace CoopParisShaftTestPrivate
{
	constexpr double RimCm = 800.0;
	constexpr double AcrossCm = 2200.0;
	// Units settle and shoot; more than this would be a throw.
	constexpr double ThrowCm = 500.0;
	constexpr double ArrivedCm = 900.0;

	const TCHAR* const Squad = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/FlameSquad/Squad_Ger_FlameTroopers.Squad_Ger_FlameTroopers_C");

	void Heal(const AActor& Unit)
	{
		UHealthComponent* const Health = Unit.FindComponentByClass<UHealthComponent>();
		if (IsValid(Health))
		{
			Health->Heal(Health->GetMaxHealth());
		}
	}

	/** @return Seconds that a stage may take. */
	double GetLimit(const bool bIsCapture)
	{
		constexpr double Walk = 40.0;
		constexpr double Capture = 150.0;
		return bIsCapture ? Capture : Walk;
	}
}

TArray<ASquadUnit*> FCoopParisShaftTest::GetSoldiers() const
{
	TArray<ASquadUnit*> Soldiers;
	const ASquadController* const Squad = Cast<ASquadController>(M_Squad.Get());
	if (IsValid(Squad))
	{
		Soldiers = Squad->GetSquadUnitsForNetRoster().FilterByPredicate(
			[](ASquadUnit* const Soldier) { return RTSFunctionLibrary::RTSIsValid(Soldier); });
	}
	return Soldiers;
}

AActor* FCoopParisShaftTest::SpawnOne(UWorld& World, UClass* const UnitClass, const FVector& Shaft, const double Yaw) const
{
	using namespace CoopParisShaftTestPrivate;
	constexpr double LiftCm = 100.0;
	constexpr double TurnStep = 20.0;
	constexpr int32 Tries = 9;
	const FVector Extent(120.0, 120.0, 200.0);
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
	if (UnitClass == nullptr || not IsValid(Navigation))
	{
		return nullptr;
	}
	for (int32 Try = 0; Try < Tries; ++Try)
	{
		const FVector Outwards = FRotator(0.0, Yaw + TurnStep * Try, 0.0).Vector();
		FNavLocation Spot;
		if (Navigation->ProjectPointToNavigation(Shaft + Outwards * RimCm, Spot, Extent))
		{
			const FTransform Place(Outwards.Rotation(), Spot.Location + FVector::UpVector * LiftCm);
			return FRTSUnitOwnerSpawning::SpawnUnitForPlayer(World, UnitClass, Place, FRTSMatchSlots::Host);
		}
	}
	return nullptr;
}

bool FCoopParisShaftTest::Spawn(UWorld& World, const FVector& Shaft)
{
	const ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(&World);
	if (not IsValid(Spawner))
	{
		return false;
	}
	constexpr double SquadYaw = 0.0;
	constexpr double TankYaw = 180.0;
	const FTrainingOption Tank(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzIV_H));
	M_Squad = SpawnOne(World, TSoftClassPtr<AActor>(FSoftObjectPath(CoopParisShaftTestPrivate::Squad)).LoadSynchronous(), Shaft, SquadYaw);
	M_Tank = SpawnOne(World, Spawner->GetTrainingOptionClassForPlayer(Tank, FRTSMatchSlots::Host).LoadSynchronous(), Shaft, TankYaw);
	return M_Squad.IsValid() && M_Tank.IsValid();
}

void FCoopParisShaftTest::KeepAlive(const UWorld& World, const FVector& Shaft) const
{
	constexpr double ClearCm = 6000.0;
	TArray<AActor*> Others;
	const auto Note = [&Others, &Shaft](AActor* const Unit)
	{
		const bool bIsOther = RTSFunctionLibrary::RTSIsValid(Unit) && not Unit->IsA<ANomadicVehicle>()
			&& not FRTSPlayers::IsHumanPlayer(FRTSPlayers::GetOwningPlayerOfActor(Unit));
		if (bIsOther && FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Unit), Shaft) < ClearCm)
		{
			Others.Add(Unit);
		}
	};
	for (TActorIterator<ASquadController> It(&World); It; ++It)
	{
		Note(*It);
	}
	for (TActorIterator<ATankMaster> It(&World); It; ++It)
	{
		Note(*It);
	}
	for (AActor* const Unit : Others)
	{
		WorldBuilderTestChecks::DestroyUnit(*Unit);
	}
	for (TActorIterator<APurpleDeathNestTarget> It(&World); It; ++It)
	{
		CoopParisShaftTestPrivate::Heal(**It);
	}
	for (const ASquadUnit* const Soldier : GetSoldiers())
	{
		CoopParisShaftTestPrivate::Heal(*Soldier);
	}
	if (M_Tank.IsValid())
	{
		CoopParisShaftTestPrivate::Heal(*M_Tank);
	}
}

void FCoopParisShaftTest::StepBurst(UWorld& World, const UCoopParisDirector& Director)
{
	const FCoopParisNestRow& Nest = Director.GetStatus()->GetSnapshot().Nests[0];
	const AParisCatacombEntrance* const Entrance = Director.GetMap().Entrances[static_cast<int32>(Nest.Crown)].Get();
	if (M_Stage != EStage::Burst || Nest.Phase == ECoopParisNestPhase::Waiting || not IsValid(Entrance))
	{
		return;
	}
	M_Shaft = Entrance->GetNestTransform().GetLocation();
	KeepAlive(World, M_Shaft);
	if (Nest.Phase == ECoopParisNestPhase::Warned && M_PlacesAtBurst.IsEmpty() && not M_Squad.IsValid() && not Spawn(World, M_Shaft))
	{
		++M_Failed;
		UE_LOG(LogCoopParisShaft, Display, TEXT("RTS_PARIS_SHAFT FAILED no units at the rim"));
		M_PlacesAtBurst.Add(nullptr, M_Shaft);
	}
	TArray<AActor*> Units(GetSoldiers());
	Units.Add(M_Tank.Get());
	for (AActor* const Unit : Units)
	{
		if (not IsValid(Unit))
		{
			continue;
		}
		if (not Entrance->GetIsBurst())
		{
			M_PlacesAtBurst.Add(Unit, Unit->GetActorLocation());
			continue;
		}
		const FVector* const Before = M_PlacesAtBurst.Find(Unit);
		M_FurthestThrow = FMath::Max(M_FurthestThrow, Before ? FVector::Dist(*Before, Unit->GetActorLocation()) : 0.0);
	}
}

void FCoopParisShaftTest::MoveUnits(const FVector& Place) const
{
	for (AActor* const Unit : {M_Squad.Get(), M_Tank.Get()})
	{
		if (ICommands* const Commands = Cast<ICommands>(Unit))
		{
			constexpr bool bReplacesOrders = true;
			Commands->MoveToLocation(Place, bReplacesOrders, (Place - M_Shaft).Rotation());
		}
	}
}

void FCoopParisShaftTest::WalkStraight(const FVector& Place) const
{
	for (const ASquadUnit* const Soldier : GetSoldiers())
	{
		AAIController* const Controller = Cast<AAIController>(Soldier->GetController());
		if (IsValid(Controller))
		{
			constexpr float ReachCm = 50.f;
			constexpr bool bStopsOnOverlap = true;
			constexpr bool bUsesPathfinding = false;
			Controller->MoveToLocation(Place, ReachCm, bStopsOnOverlap, bUsesPathfinding);
		}
	}
}

void FCoopParisShaftTest::BeginStage(const UCoopParisDirector& Director, const EStage Stage, const double Seconds)
{
	using namespace CoopParisShaftTestPrivate;
	M_Stage = Stage;
	M_StageSeconds = Seconds;
	const ECoopParisCrown Crown = Director.GetStatus()->GetSnapshot().Nests[0].Crown;
	if (Stage == EStage::Pass)
	{
		// To the far side of the shaft, as seen from the squad.
		const FVector From = SkirmishUnitOrders::GetUnitLocation(*M_Squad);
		M_Across = M_Shaft + (M_Shaft - From).GetSafeNormal2D() * AcrossCm;
		MoveUnits(M_Across);
	}
	if (Stage == EStage::Capture)
	{
		Director.GetMap().GetCrown(Crown)->ForceCaptureByPlayer(FRTSMatchSlots::Soviet);
		MoveUnits(Director.GetMap().GetCrownLocation(Crown));
	}
	if (Stage == EStage::Straight)
	{
		for (ASquadUnit* const Soldier : GetSoldiers())
		{
			// From the rim, where a dodging soldier starts.
			const FVector Outwards = (Soldier->GetActorLocation() - M_Shaft).GetSafeNormal2D();
			const double Height = Soldier->GetSimpleCollisionHalfHeight();
			Soldier->TeleportTo(M_Shaft + Outwards * RimCm + FVector::UpVector * Height, Soldier->GetActorRotation(), false, true);
		}
		WalkStraight(M_Shaft);
	}
	const TArray<ASquadUnit*> Soldiers = GetSoldiers();
	if (Stage == EStage::Drop && not Soldiers.IsEmpty())
	{
		constexpr double DepthCm = 400.0;
		Soldiers[0]->TeleportTo(M_Shaft - FVector::UpVector * DepthCm, Soldiers[0]->GetActorRotation(), false, true);
	}
}

bool FCoopParisShaftTest::GetIsStageDone(const UCoopParisDirector& Director, const double Seconds) const
{
	using namespace CoopParisShaftTestPrivate;
	const ECoopParisCrown Crown = Director.GetStatus()->GetSnapshot().Nests[0].Crown;
	const double Passed = Seconds - M_StageSeconds;
	constexpr double TryStraightSeconds = 6.0;
	constexpr double LiftSeconds = 2.0;
	const auto GetIsInPit = [&Director](const ASquadUnit* const Soldier)
	{
		return FCoopParisShaftGuard::GetIsInShaft(Director.GetMap(), Soldier->GetActorLocation());
	};
	switch (M_Stage)
	{
	case EStage::Pass:
		return FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*M_Squad), M_Across) < ArrivedCm
			&& FVector::Dist2D(M_Tank->GetActorLocation(), M_Across) < ArrivedCm;
	case EStage::Capture:
		return Director.GetMap().GetCrown(Crown)->GetOwningPlayer() == FRTSMatchSlots::Host;
	case EStage::Straight:
		return Passed > TryStraightSeconds && not GetSoldiers().ContainsByPredicate(GetIsInPit);
	default:
		return Passed > LiftSeconds && not GetSoldiers().ContainsByPredicate(GetIsInPit);
	}
}

void FCoopParisShaftTest::EndStage(const UCoopParisDirector& Director, const bool bIsDone, const double Seconds)
{
	constexpr const TCHAR* Names[] = {TEXT("burst"), TEXT("pass"), TEXT("capture"), TEXT("straight"), TEXT("drop")};
	M_Failed += bIsDone ? 0 : 1;
	UE_LOG(LogCoopParisShaft, Display, TEXT("RTS_PARIS_SHAFT %s %s seconds=%.1f soldiers=%d throw=%.0f longest_stay=%.1f"),
	       Names[static_cast<int32>(M_Stage)], bIsDone ? TEXT("ok") : TEXT("FAILED"), Seconds - M_StageSeconds,
	       GetSoldiers().Num(), M_FurthestThrow, M_LongestStay);
	const EStage Next = static_cast<EStage>(static_cast<uint8>(M_Stage) + 1);
	if (Next != EStage::Done)
	{
		BeginStage(Director, Next, Seconds);
		return;
	}
	M_Stage = EStage::Done;
}

void FCoopParisShaftTest::LogCapture(const UCoopParisDirector& Director, const double Seconds)
{
	constexpr double LogSeconds = 5.0;
	constexpr double CmPerMetre = 100.0;
	if (Seconds < M_NextLog || not M_Squad.IsValid() || not M_Tank.IsValid())
	{
		return;
	}
	M_NextLog = Seconds + LogSeconds;
	const FCoopParisSnapshot& Now = Director.GetStatus()->GetSnapshot();
	const ECoopParisCrown Crown = Now.Nests[0].Crown;
	const FVector& Goal = Director.GetMap().GetCrownLocation(Crown);
	UE_LOG(LogCoopParisShaft, Display, TEXT("RTS_PARIS_SHAFT capture seconds=%.0f squad=%.0fm tank=%.0fm shaft=%.0fm overgrown=%d attacked=%d"),
	       Seconds - M_StageSeconds, FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*M_Squad), Goal) / CmPerMetre,
	       FVector::Dist2D(M_Tank->GetActorLocation(), Goal) / CmPerMetre, FVector::Dist2D(M_Shaft, Goal) / CmPerMetre,
	       (Now.Swallowed & CoopParis::Bit(Crown)) != 0 ? 1 : 0, (Now.AttackedCrowns & CoopParis::Bit(Crown)) != 0 ? 1 : 0);
}

void FCoopParisShaftTest::StepOrders(UWorld& World, const UCoopParisDirector& Director, const double Seconds)
{
	using namespace CoopParisShaftTestPrivate;
	if (M_Stage == EStage::Done)
	{
		return;
	}
	KeepAlive(World, M_Shaft);
	if (M_Stage == EStage::Capture)
	{
		// The defenders of the crown would hold up the capture; this case is about the way there.
		KeepAlive(World, Director.GetMap().GetCrownLocation(Director.GetStatus()->GetSnapshot().Nests[0].Crown));
		LogCapture(Director, Seconds);
	}
	if (not RTSFunctionLibrary::RTSIsValid(M_Squad.Get()) || not RTSFunctionLibrary::RTSIsValid(M_Tank.Get()))
	{
		++M_Failed;
		UE_LOG(LogCoopParisShaft, Display, TEXT("RTS_PARIS_SHAFT FAILED stage=%d a unit is lost"), static_cast<int32>(M_Stage));
		M_Stage = EStage::Done;
		return;
	}
	if (M_Stage == EStage::Burst)
	{
		M_StageSeconds = Seconds;
		EndStage(Director, M_FurthestThrow < ThrowCm, Seconds);
		return;
	}
	const bool bIsDone = GetIsStageDone(Director, Seconds);
	if (bIsDone || Seconds - M_StageSeconds > GetLimit(M_Stage == EStage::Capture))
	{
		EndStage(Director, bIsDone, Seconds);
	}
}

void FCoopParisShaftTest::Watch(UWorld& World, const UCoopParisDirector& Director, const double Seconds)
{
	for (TActorIterator<ASquadUnit> It(&World); It; ++It)
	{
		const bool bIsIn = RTSFunctionLibrary::RTSIsValid(*It)
			&& FCoopParisShaftGuard::GetIsInShaft(Director.GetMap(), It->GetActorLocation());
		if (not bIsIn)
		{
			M_InShaftSince.Remove(*It);
			continue;
		}
		const double Since = M_InShaftSince.FindOrAdd(*It, Seconds);
		M_LongestStay = FMath::Max(M_LongestStay, Seconds - Since);
	}
}

#endif
