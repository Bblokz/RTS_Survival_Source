// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisCrownKeeper.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "CoopParisEnemyController.h"
#include "CoopParisSovietUnits.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishBaseDefenseComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisMap.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace CoopParisCrownKeeperPrivate
{
	constexpr int32 MostGroups = 2;
	// A crown that falls after a quiet time is answered after this share of the usual wait.
	constexpr double AnswerShare = 0.5;
	constexpr double ReinforceSeconds = 60.0;
	constexpr double CircleCheckSeconds = 5.0;
	// Long enough to walk from the base to the far crown.
	constexpr double LongestGatherSeconds = 120.0;
	constexpr double LongestAttackSeconds = 240.0;
	constexpr double GatheredWithinCm = 2500.0;
	constexpr double AssemblyExtentCm = 800.0;
	// Each check searches a path, so only the best places get one.
	constexpr int32 MostAssemblyChecks = 3;
	// Where units are sent, as shares of the capture radius: well inside it, else anywhere inside.
	constexpr double StandShare = 0.35;
	constexpr double WideStandShare = 0.7;
	// An idle unit further out than this share of the radius does not count for the flag.
	constexpr double InsideShare = 0.9;
	constexpr double GarrisonRingShare = 0.6;
	constexpr double MetroGuardDistanceCm = 500.0;
	constexpr double FullCircleDegrees = 360.0;
}

// ----------------------------------------------------------------------------------------------------------- Start

void UCoopParisCrownKeeper::BeginPlay()
{
	// Skips the parent on purpose: it would start the timer that sends single units to every supply point.
	UActorComponent::BeginPlay();
}

void UCoopParisCrownKeeper::StartKeeping(const FCoopParisMap& Map, const FCoopParisEnemyPlaces& Places,
	const FCoopParisEnemyPace& Pace)
{
	M_Places = Places;
	// Before the garrisons are sent for: a class that is loaded already can bring its unit at once.
	bM_IsKeeping = true;
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		const ECoopParisCrown Crown = CoopParis::CrownAt(Index);
		ASupplyPoint* const Point = Map.GetCrown(Crown);
		M_Crowns[Index] = Point;
		if (not IsValid(Point))
		{
			RTSFunctionLibrary::ReportError(FString(TEXT("Coop Paris: the Soviets have no crown ")) + CoopParis::Name(Crown));
			continue;
		}
		// Supply points let only people capture until told otherwise.
		FSupplyPointSettings Settings = Point->GetSupplyPointSettings();
		Settings.bEnemyCanCapture = true;
		Point->SetSupplyPointSettings(Settings);
		SpawnGarrison(Crown, Pace.GetGarrisonSize(Crown));
	}
	SpawnMetroGuards(Map, Pace.MetroGuards);
	M_NextCounterattack = GetNow() + Pace.CounterattackSeconds;
	M_NextReinforcement = GetNow() + CoopParisCrownKeeperPrivate::LongestGatherSeconds;
}

void UCoopParisCrownKeeper::SpawnGarrison(const ECoopParisCrown Crown, const int32 Size)
{
	using namespace CoopParisCrownKeeperPrivate;
	ACoopParisEnemyController* const Controller = Cast<ACoopParisEnemyController>(GetOwner());
	const ASupplyPoint* const Point = M_Crowns[static_cast<int32>(Crown)].Get();
	if (not IsValid(Controller) || not IsValid(Point))
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: a crown gets no garrison."));
		return;
	}
	const FVector& Centre = M_Places.Crowns[static_cast<int32>(Crown)];
	const double Ring = Point->GetSupplyPointSettings().CaptureRadius * GarrisonRingShare;
	// The first unit stands on the side of the players, away from the base.
	const double FirstYaw = (Centre - M_Places.Base).GetSafeNormal2D().Rotation().Yaw;
	for (int32 Index = 0; Index < Size; ++Index)
	{
		const FVector Outward = FRotator(0.0, FirstYaw + FullCircleDegrees * Index / Size, 0.0).Vector();
		CoopParisSovietUnits::CallIn(*Controller, FCoopParisEnemyPlan::GetGarrisonOption(Crown, Index), Centre + Outward * Ring, Outward,
		                             CoopParisSovietUnits::GetGate(M_Places.Base, Centre),
		                             [WeakThis = TWeakObjectPtr<UCoopParisCrownKeeper>(this), Crown](AActor& Unit)
		                             {
			                             if (WeakThis.IsValid())
			                             {
				                             WeakThis->OnGarrisonUnitReady(Crown, Unit);
			                             }
		                             });
	}
}

void UCoopParisCrownKeeper::SpawnMetroGuards(const FCoopParisMap& Map, const int32 Size)
{
	using namespace CoopParisCrownKeeperPrivate;
	ACoopParisEnemyController* const Controller = Cast<ACoopParisEnemyController>(GetOwner());
	if (Map.Metro.IsZero() || not IsValid(Controller))
	{
		return;
	}
	for (int32 Index = 0; Index < Size; ++Index)
	{
		const FVector Outward = FRotator(0.0, FullCircleDegrees * Index / Size, 0.0).Vector();
		CoopParisSovietUnits::CallIn(*Controller, FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Rus_Mosin)),
		                             Map.Metro + Outward * MetroGuardDistanceCm, Outward,
		                             CoopParisSovietUnits::GetGate(M_Places.Base, Map.Metro),
		                             [WeakThis = TWeakObjectPtr<UCoopParisCrownKeeper>(this)](AActor& Unit)
		                             {
			                             if (WeakThis.IsValid())
			                             {
				                             WeakThis->OnGarrisonUnitReady({}, Unit);
			                             }
		                             });
	}
}

void UCoopParisCrownKeeper::OnGarrisonUnitReady(const TOptional<ECoopParisCrown> Crown, AActor& Unit)
{
	if (not bM_IsKeeping)
	{
		// Loaded after the Soviets broke: the retreat takes it along.
		return;
	}
	Unit.Tags.AddUnique(SkirmishSupplyCapture::CapturerTag);
	FUnits& Units = Crown.IsSet() ? M_Garrisons[static_cast<int32>(Crown.GetValue())] : M_MetroGuards;
	Units.Add(&Unit);
}

// ------------------------------------------------------------------------------------------------------------ Step

void UCoopParisCrownKeeper::Step(const FCoopParisEnemyView& View, const FCoopParisEnemyPace& Pace)
{
	if (not bM_IsKeeping)
	{
		return;
	}
	M_Nests = View.Nests;
	for (FUnits& Garrison : M_Garrisons)
	{
		ForgetDead(Garrison);
	}
	ReleaseGarrisons(View);
	StepGroups(View, Pace);
	if (GetNow() >= M_NextCircleCheck)
	{
		M_NextCircleCheck = GetNow() + CoopParisCrownKeeperPrivate::CircleCheckSeconds;
		KeepInCircles();
	}
	if (GetIsHeldHome())
	{
		return;
	}
	TryCounterattack(View, Pace);
	ReinforceGarrisons(View, Pace);
}

void UCoopParisCrownKeeper::ReleaseGarrisons(const FCoopParisEnemyView& View)
{
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		const ECoopParisCrown Crown = CoopParis::CrownAt(Index);
		if ((View.Swallowed & CoopParis::Bit(Crown)) != 0)
		{
			ReleaseAll(M_Garrisons[Index]);
			continue;
		}
		// The view can be a moment older than the flag that a group has just taken.
		const bool bIsLost = (View.PlayerFlags & CoopParis::Bit(Crown)) != 0 && M_Crowns[Index].IsValid()
			&& M_Crowns[Index]->GetOwningPlayer() != GetPlayer();
		if (bIsLost && not M_Garrisons[Index].IsEmpty())
		{
			LeaveCrown(Crown);
		}
	}
}

void UCoopParisCrownKeeper::LeaveCrown(const ECoopParisCrown Crown)
{
	using namespace CoopParisCrownKeeperPrivate;
	FUnits& Garrison = M_Garrisons[static_cast<int32>(Crown)];
	const TArray<FVector> Places = FCoopParisEnemyPlan::ListAssemblies(Crown, M_Nests, M_Places);
	int32 Leaving = 0;
	for (const TWeakObjectPtr<AActor>& Unit : Garrison)
	{
		for (int32 Index = 0; Unit.IsValid() && Index < FMath::Min(Places.Num(), MostAssemblyChecks); ++Index)
		{
			if (SkirmishUnitOrders::IssueMove(*Unit, Places[Index], AssemblyExtentCm) == ESkirmishOrderResult::Issued)
			{
				++Leaving;
				break;
			}
		}
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_PARIS garrison of %s released units=%d leaving=%d"), CoopParis::Name(Crown), Garrison.Num(), Leaving);
	ReleaseAll(Garrison);
}

void UCoopParisCrownKeeper::StepGroups(const FCoopParisEnemyView& View, const FCoopParisEnemyPace& Pace)
{
	for (int32 Index = M_Groups.Num() - 1; Index >= 0; --Index)
	{
		FCoopParisCaptureGroup& Group = M_Groups[Index];
		ForgetDead(Group.Units);
		if ((View.Swallowed & CoopParis::Bit(Group.Target)) != 0)
		{
			ReleaseAll(Group.Units);
		}
		if (TryFinishGroup(Group, Pace))
		{
			M_Groups.RemoveAt(Index);
			continue;
		}
		StepGathering(Group, View.Nests);
	}
}

bool UCoopParisCrownKeeper::TryFinishGroup(FCoopParisCaptureGroup& Group, const FCoopParisEnemyPace& Pace)
{
	const ASupplyPoint* const Point = M_Crowns[static_cast<int32>(Group.Target)].Get();
	const double Seconds = GetNow() - Group.PhaseStartedAt;
	const bool bIsTooLate = not Group.bIsGathering && Seconds > CoopParisCrownKeeperPrivate::LongestAttackSeconds;
	const bool bIsBeaten = Group.Units.IsEmpty() && Group.Awaited <= 0;
	if (bIsBeaten || not IsValid(Point) || bIsTooLate)
	{
		ReleaseAll(Group.Units);
		UE_LOG(LogTemp, Display, TEXT("RTS_PARIS counterattack on %s failed"), CoopParis::Name(Group.Target));
		return true;
	}
	if (Point->GetOwningPlayer() != GetPlayer())
	{
		return false;
	}
	FUnits& Garrison = M_Garrisons[static_cast<int32>(Group.Target)];
	while (Garrison.Num() < Pace.GetGarrisonSize(Group.Target) && not Group.Units.IsEmpty())
	{
		Garrison.Add(Group.Units.Pop());
	}
	ReleaseAll(Group.Units);
	UE_LOG(LogTemp, Display, TEXT("RTS_PARIS crown %s is Soviet again, garrison=%d"), CoopParis::Name(Group.Target),
	       Garrison.Num());
	return true;
}

void UCoopParisCrownKeeper::StepGathering(FCoopParisCaptureGroup& Group, const uint8 Nests) const
{
	using namespace CoopParisCrownKeeperPrivate;
	if (not Group.bIsGathering)
	{
		return;
	}
	const FVector Assembly = Group.Assembly.Get(M_Places.Base);
	const bool bIsMissingSomebody = Group.Awaited > 0
		|| Group.Units.ContainsByPredicate([&Assembly](const TWeakObjectPtr<AActor>& Unit)
		{
			return Unit.IsValid()
				&& FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Unit), Assembly) > GatheredWithinCm;
		});
	// Nobody waits where a nest has just woken.
	const bool bIsPlaceSafe = not FCoopParisEnemyPlan::GetIsNearNest(Assembly, Nests, M_Places);
	if (bIsMissingSomebody && bIsPlaceSafe && GetNow() - Group.PhaseStartedAt < LongestGatherSeconds)
	{
		return;
	}
	Group.bIsGathering = false;
	Group.PhaseStartedAt = GetNow();
	for (const TWeakObjectPtr<AActor>& Unit : Group.Units)
	{
		if (Unit.IsValid())
		{
			SendToCrown(*Unit, Group.Target);
		}
	}
}

void UCoopParisCrownKeeper::TryCounterattack(const FCoopParisEnemyView& View, const FCoopParisEnemyPace& Pace)
{
	using namespace CoopParisCrownKeeperPrivate;
	const double Overdue = GetNow() - M_NextCounterattack;
	if (Overdue < 0.0 || M_Groups.Num() >= MostGroups)
	{
		return;
	}
	// Passed over like a crown that a group is already on its way to.
	uint8 Busy = 0;
	for (const FCoopParisCaptureGroup& Group : M_Groups)
	{
		Busy |= CoopParis::Bit(Group.Target);
	}
	const TOptional<ECoopParisCrown> Target = FCoopParisEnemyPlan::PickTarget(View, Busy, M_Attacks, M_Places);
	if (not Target.IsSet())
	{
		AnswerWithoutTarget(View, Pace);
		return;
	}
	TArray<AActor*> Units;
	const ACoopParisEnemyController* const Controller = Cast<ACoopParisEnemyController>(GetOwner());
	if (not IsValid(Controller))
	{
		return;
	}
	// A full army sends what it has.
	const int32 FreePlaces = Controller->GetFreePlaces();
	const bool bMayCallIn = FreePlaces > 0;
	// Without a headquarters nobody comes to help: the group is what the base can spare.
	const int32 Fewest = bMayCallIn ? FMath::Max(FCoopParisEnemyPlan::GetSmallestGroup(Pace.GroupSize, Overdue) - FreePlaces, 0) : FCoopParisEnemyPlan::GetSmallestGroup(Pace.GroupSize, Overdue);
	// One place stays open for the tank that is called in.
	const int32 Most = bMayCallIn ? Pace.GroupSize - 1 : Pace.GroupSize;
	if (not CoopParisSovietUnits::TryTakeFromPool(*Controller, Fewest, Most, Units) && Fewest > 0)
	{
		return;
	}
	StartGroup(Target.GetValue(), View.Nests, Units, FMath::Min(Pace.GroupSize - Units.Num(), FreePlaces));
	M_NextCounterattack = GetNow() + Pace.CounterattackSeconds;
}

void UCoopParisCrownKeeper::AnswerWithoutTarget(const FCoopParisEnemyView& View, const FCoopParisEnemyPace& Pace)
{
	ACoopParisEnemyController* const Controller = Cast<ACoopParisEnemyController>(GetOwner());
	const TOptional<ECoopParisCrown> Spared = FCoopParisEnemyPlan::GetSparedCrown(View);
	const bool bHasRaided = Spared.IsSet() && IsValid(Controller) && Controller->TrySendRaidInstead(Spared.GetValue());
	M_NextCounterattack = GetNow() + Pace.CounterattackSeconds * (bHasRaided ? 1.0 : CoopParisCrownKeeperPrivate::AnswerShare);
}

void UCoopParisCrownKeeper::StartGroup(const ECoopParisCrown Target, const uint8 Nests, const TArray<AActor*>& Units,
	const int32 CalledIn)
{
	FCoopParisCaptureGroup& Group = M_Groups.AddDefaulted_GetRef();
	Group.Target = Target;
	Group.Id = ++M_LastGroupId;
	Group.PhaseStartedAt = GetNow();
	for (AActor* const Unit : Units)
	{
		Group.Units.Add(Unit);
		SendGroupUnit(Group, *Unit);
	}
	++M_Counterattacks;
	++M_Attacks[static_cast<int32>(Target)];
	UE_LOG(LogTemp, Display, TEXT("RTS_PARIS counterattack %d on %s units=%d called_in=%d nests=%d"), M_Counterattacks,
	       CoopParis::Name(Target), Units.Num() + CalledIn, CalledIn, Nests);
	CallInForGroup(Group, CalledIn);
}

void UCoopParisCrownKeeper::CallInForGroup(FCoopParisCaptureGroup& Group, const int32 Units)
{
	ACoopParisEnemyController* const Controller = Cast<ACoopParisEnemyController>(GetOwner());
	if (Units <= 0 || not IsValid(Controller))
	{
		return;
	}
	const FVector& Crown = M_Places.Crowns[static_cast<int32>(Group.Target)];
	const FVector Gate = CoopParisSovietUnits::GetGate(M_Places.Base, Crown);
	const int32 GroupId = Group.Id;
	// Counted first: a class that is loaded already can bring its unit at once.
	Group.Awaited = Units;
	int32 Failed = 0;
	for (int32 Index = 0; Index < Units; ++Index)
	{
		const bool bIsComing = CoopParisSovietUnits::CallIn(
			*Controller, FCoopParisEnemyPlan::GetAttackOption(Index), CoopParisSovietUnits::Spread(Gate, Index), Crown - Gate, Crown,
			[WeakThis = TWeakObjectPtr<UCoopParisCrownKeeper>(this), GroupId](AActor& Unit)
			{
				if (WeakThis.IsValid())
				{
					WeakThis->OnGroupUnitReady(GroupId, Unit);
				}
			});
		Failed += bIsComing ? 0 : 1;
	}
	Group.Awaited -= Failed;
}

void UCoopParisCrownKeeper::OnGroupUnitReady(const int32 GroupId, AActor& Unit)
{
	if (not bM_IsKeeping)
	{
		return;
	}
	Unit.Tags.AddUnique(SkirmishSupplyCapture::CapturerTag);
	FCoopParisCaptureGroup* const Group = M_Groups.FindByPredicate([GroupId](const FCoopParisCaptureGroup& Each)
	{
		return Each.Id == GroupId;
	});
	if (Group == nullptr)
	{
		Release(&Unit);
		return;
	}
	--Group->Awaited;
	Group->Units.Add(&Unit);
	SendGroupUnit(*Group, Unit);
}

void UCoopParisCrownKeeper::SendGroupUnit(FCoopParisCaptureGroup& Group, AActor& Unit) const
{
	using namespace CoopParisCrownKeeperPrivate;
	if (Group.bIsGathering && not Group.Assembly.IsSet())
	{
		Group.Assembly = FindAssembly(Group.Target, M_Nests, Unit);
		Group.bIsGathering = Group.Assembly.IsSet();
	}
	// A squad that still loads its soldiers refuses; KeepInCircles sends it again.
	if (Group.bIsGathering)
	{
		SkirmishUnitOrders::IssueAttackMove(Unit, Group.Assembly.GetValue(), AssemblyExtentCm);
		return;
	}
	SendToCrown(Unit, Group.Target);
}

void UCoopParisCrownKeeper::ReinforceGarrisons(const FCoopParisEnemyView& View, const FCoopParisEnemyPace& Pace)
{
	const ACoopParisEnemyController* const Controller = Cast<ACoopParisEnemyController>(GetOwner());
	if (GetNow() < M_NextReinforcement || not IsValid(Controller))
	{
		return;
	}
	M_NextReinforcement = GetNow() + CoopParisCrownKeeperPrivate::ReinforceSeconds;
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		const ECoopParisCrown Crown = CoopParis::CrownAt(Index);
		const int32 Missing = Pace.GetGarrisonSize(Crown) - M_Garrisons[Index].Num();
		const bool bIsHeld = (View.SovietFlags & ~View.Swallowed & CoopParis::Bit(Crown)) != 0;
		TArray<AActor*> Units;
		if (not bIsHeld || Missing <= 0 || FCoopParisEnemyPlan::GetIsNearNest(M_Places.Crowns[Index], View.Nests, M_Places)
			|| not CoopParisSovietUnits::TryTakeFromPool(*Controller, 1, Missing, Units))
		{
			continue;
		}
		for (AActor* const Unit : Units)
		{
			// One that finds no road now is sent again by KeepInCircles.
			SendToCrown(*Unit, Crown);
			M_Garrisons[Index].Add(Unit);
		}
	}
}

void UCoopParisCrownKeeper::KeepInCircles()
{
	const auto SendStragglers = [this](const FUnits& Units, const ECoopParisCrown Crown)
	{
		for (const TWeakObjectPtr<AActor>& Unit : Units)
		{
			if (Unit.IsValid() && CoopParisSovietUnits::GetIsIdle(*Unit) && not GetIsInCircle(*Unit, Crown))
			{
				SendToCrown(*Unit, Crown);
			}
		}
	};
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		SendStragglers(M_Garrisons[Index], CoopParis::CrownAt(Index));
	}
	for (FCoopParisCaptureGroup& Group : M_Groups)
	{
		if (not Group.bIsGathering)
		{
			SendStragglers(Group.Units, Group.Target);
			continue;
		}
		SendToAssembly(Group);
	}
}

void UCoopParisCrownKeeper::SendToAssembly(FCoopParisCaptureGroup& Group) const
{
	for (const TWeakObjectPtr<AActor>& Unit : Group.Units)
	{
		const bool bIsAway = Unit.IsValid() && FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Unit), Group.Assembly.Get(M_Places.Base))
			> CoopParisCrownKeeperPrivate::GatheredWithinCm;
		if (bIsAway && CoopParisSovietUnits::GetIsIdle(*Unit))
		{
			SendGroupUnit(Group, *Unit);
		}
	}
}

// ----------------------------------------------------------------------------------------------------------- Units

TOptional<FVector> UCoopParisCrownKeeper::FindAssembly(const ECoopParisCrown Target, const uint8 Nests,
	AActor& Unit) const
{
	using namespace CoopParisCrownKeeperPrivate;
	const UPurpleDeathGrowthSubsystem* const Growth = GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	int32 Checks = 0;
	for (const FVector& Place : FCoopParisEnemyPlan::ListAssemblies(Target, Nests, M_Places))
	{
		if (IsValid(Growth) && Growth->IsCoveredSoon(Place, CoopParisSovietUnits::SafeGroundSeconds))
		{
			continue;
		}
		if (Checks++ >= MostAssemblyChecks)
		{
			break;
		}
		FVector Found = FVector::ZeroVector;
		if (SkirmishUnitOrders::TryFindGatherPoint(Unit, Place, AssemblyExtentCm, M_Places.Crowns[static_cast<int32>(Target)], Found))
		{
			return Found;
		}
	}
	return {};
}

void UCoopParisCrownKeeper::Release(const TWeakObjectPtr<AActor>& Unit) const
{
	const ACoopParisEnemyController* const Controller = Cast<ACoopParisEnemyController>(GetOwner());
	if (Unit.IsValid() && IsValid(Controller))
	{
		CoopParisSovietUnits::GiveToPool(*Controller, *Unit);
	}
}

void UCoopParisCrownKeeper::ReleaseAll(FUnits& Units) const
{
	for (const TWeakObjectPtr<AActor>& Unit : Units)
	{
		Release(Unit);
	}
	Units.Reset();
}

void UCoopParisCrownKeeper::ForgetDead(FUnits& Units)
{
	Units.RemoveAll([](const TWeakObjectPtr<AActor>& Unit) { return not RTSFunctionLibrary::RTSIsValid(Unit.Get()); });
}

void UCoopParisCrownKeeper::Dismiss()
{
	bM_IsKeeping = false;
	const auto RemoveTags = [](FUnits& Units)
	{
		for (const TWeakObjectPtr<AActor>& Unit : Units)
		{
			if (Unit.IsValid())
			{
				Unit->Tags.Remove(SkirmishSupplyCapture::CapturerTag);
			}
		}
		Units.Reset();
	};
	for (FUnits& Garrison : M_Garrisons)
	{
		RemoveTags(Garrison);
	}
	RemoveTags(M_MetroGuards);
	for (FCoopParisCaptureGroup& Group : M_Groups)
	{
		RemoveTags(Group.Units);
	}
	M_Groups.Reset();
}

bool UCoopParisCrownKeeper::GetIsFightingForCrown(const AActor& Unit) const
{
	if (M_MetroGuards.Contains(&Unit))
	{
		return true;
	}
	for (const FUnits& Garrison : M_Garrisons)
	{
		if (Garrison.Contains(&Unit))
		{
			return true;
		}
	}
	return M_Groups.ContainsByPredicate([&Unit](const FCoopParisCaptureGroup& Group)
	{
		return not Group.bIsGathering && Group.Units.Contains(&Unit);
	});
}

bool UCoopParisCrownKeeper::SendToCrown(AActor& Unit, const ECoopParisCrown Crown) const
{
	using namespace CoopParisCrownKeeperPrivate;
	const ASupplyPoint* const Point = M_Crowns[static_cast<int32>(Crown)].Get();
	if (not IsValid(Point))
	{
		return false;
	}
	const double Radius = Point->GetSupplyPointSettings().CaptureRadius;
	const FVector& Centre = M_Places.Crowns[static_cast<int32>(Crown)];
	ESkirmishOrderResult Result = SkirmishUnitOrders::IssueAttackMove(Unit, Centre, Radius * StandShare);
	if (Result == ESkirmishOrderResult::OffNavmesh)
	{
		// The landmark itself can fill the middle of the circle.
		Result = SkirmishUnitOrders::IssueAttackMove(Unit, Centre, Radius * WideStandShare);
	}
	return Result == ESkirmishOrderResult::Issued;
}

bool UCoopParisCrownKeeper::GetIsInCircle(AActor& Unit, const ECoopParisCrown Crown) const
{
	const ASupplyPoint* const Point = M_Crowns[static_cast<int32>(Crown)].Get();
	return IsValid(Point) && FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(Unit), Point->GetActorLocation())
		<= Point->GetSupplyPointSettings().CaptureRadius * CoopParisCrownKeeperPrivate::InsideShare;
}

bool UCoopParisCrownKeeper::GetIsHeldHome() const
{
	const USkirmishBaseDefenseComponent* const Defense = GetOwner()->FindComponentByClass<USkirmishBaseDefenseComponent>();
	return IsValid(Defense) && Defense->GetIsHoldingUnitsHome();
}

double UCoopParisCrownKeeper::GetNow() const
{
	return GetWorld()->GetTimeSeconds();
}

int32 UCoopParisCrownKeeper::GetPlayer() const
{
	const ACoopParisEnemyController* const Controller = Cast<ACoopParisEnemyController>(GetOwner());
	return IsValid(Controller) ? Controller->GetControlledPlayer() : INDEX_NONE;
}
