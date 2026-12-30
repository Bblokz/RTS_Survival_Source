// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDReclaimer.h"

#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"
#include "Navigation/PathFollowingComponent.h"
#include "PDWormNumbers.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/GameState/GameResourceManager/GameResourceManager.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/NavCollision/RTSNavCollision.h"
#include "RTS_Survival/Resources/Harvester/HarvesterScavenge/HarvesterScavengeComponent.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDWormAnimInstance.h"
#include "RTS_Survival/Units/Tanks/AITankMaster.h"

DEFINE_LOG_CATEGORY_STATIC(LogPDReclaimer, Log, All);

namespace PDReclaimerStatics
{
	// Two deployed parts for the guests: it is up beside a wreck, and it drags it.
	constexpr int32 IsUpPart = DeployedPartChannels::External;
	constexpr int32 DragsPart = DeployedPartChannels::External + 1;

	constexpr float LookSeconds = 0.1f;
	constexpr float HalfLengthCm = 240.f;
	// From the edge of the wreck to the bow when it takes it.
	constexpr float GrabGapCm = 220.f;
	constexpr float DriveGapCm = 120.f;
	constexpr float AcceptanceCm = 120.f;
	constexpr int32 MaxTries = 3;
	// Coming up takes little over a second; a body that never reports it does not hold the work up.
	constexpr float LongestGrabSeconds = 5.f;
	// It gets a grip before it pulls; on guests the body stands a little later.
	constexpr float HoldsFirstSeconds = 0.6f;
	constexpr float MostFootprintCm = 900.f;
	constexpr float HandleHeightCm = 70.f;
	constexpr float HandleOfFootprint = 0.7f;
	// Nests stand on what no vehicle can enter; this far from their middle there is ground again.
	constexpr float NestEdgeCm = 700.f;
	constexpr float NestAcceptanceCm = 300.f;
	constexpr float GuestSearchCm = 1300.f;
	constexpr float TraceUp = 400.f;
	constexpr float TraceDown = 1000.f;

	float GetFootprint(const AScavengeableObject& Wreck)
	{
		return FMath::Min(Wreck.GetScavengeFootprintRadius(), MostFootprintCm);
	}

	/** Its parts may have been placed as things that never move. */
	void MakeMovable(const AActor& Wreck)
	{
		for (USceneComponent* const Part : TInlineComponentArray<USceneComponent*>(&Wreck))
		{
			if (Part->Mobility != EComponentMobility::Movable)
			{
				Part->SetMobility(EComponentMobility::Movable);
			}
		}
	}
}

APDReclaimer::APDReclaimer(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	Scavenging = CreateDefaultSubobject<UHarvesterScavengeComponent>(TEXT("Scavenging"));
}

FPDHull APDReclaimer::GetHull() const
{
	using namespace PDWormNumbers::Reclaimer;
	return {ETankSubtype::Tank_PD_Reclaimer, ArmorFront, ArmorSide, ArmorRear};
}

FPDWormBite APDReclaimer::GetBiteNumbers() const
{
	using namespace PDWormNumbers::Reclaimer;
	FPDWormBite Numbers;
	Numbers.Weapon = TEXT("PD_ReclaimerBite");
	Numbers.ReachCm = BiteReachCm;
	Numbers.WindUpSeconds = StrikeSeconds * UPDWormAnimInstance::GetStrikeHitFraction();
	return Numbers;
}

float APDReclaimer::GetHuntRange() const
{
	return PDWormNumbers::Reclaimer::HuntRangeCm;
}

bool APDReclaimer::GetNeedsPoseNow() const
{
	return M_Reclaim != EPDReclaim::Idle || GetIsPartDeployed(PDReclaimerStatics::IsUpPart) || Super::GetNeedsPoseNow();
}

void APDReclaimer::SetupWeapons(const int32 OwningPlayer)
{
	Super::SetupWeapons(OwningPlayer);
	if (IsValid(Scavenging))
	{
		Scavenging->EnableScavenging();
	}
}

void APDReclaimer::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	LetGo();
	Super::EndPlay(EndPlayReason);
}

void APDReclaimer::UnitDies(const ERTSDeathType DeathType)
{
	LetGo();
	Super::UnitDies(DeathType);
}

void APDReclaimer::OnBiteStrikes(const FVector& WorldTarget)
{
	PlayStrike(WorldTarget, PDWormNumbers::Reclaimer::StrikeSeconds);
}

void APDReclaimer::SetStep(const EPDReclaim Step)
{
	UE_LOG(LogPDReclaimer, Verbose, TEXT("PD_RECLAIM %s step %d -> %d wreck %s after %.1f s"), *GetName(),
	       static_cast<int32>(M_Reclaim), static_cast<int32>(Step), *GetNameSafe(M_Wreck.Get()), M_SecondsInStep);
	M_Reclaim = Step;
	M_SecondsInStep = 0.f;
	M_SecondsUp = 0.f;
	const bool bIsWithWreck = Step == EPDReclaim::Grabbing || Step == EPDReclaim::Dragging || Step == EPDReclaim::Feeding;
	SetDeployedPart(PDReclaimerStatics::IsUpPart, bIsWithWreck);
	SetDeployedPart(PDReclaimerStatics::DragsPart, Step == EPDReclaim::Dragging);
}

// ---------------------------------------------------------------------------------------------------- order

void APDReclaimer::ExecuteScavengeObject(AActor* TargetObject)
{
	AScavengeableObject* const Wreck = Cast<AScavengeableObject>(TargetObject);
	if (not IsValid(Wreck) || not Wreck->GetCanHarvesterScavenge() || not GetIsValidAIController())
	{
		DoneExecutingCommand(EAbilityID::IdScavenge);
		return;
	}
	// The same as for the scavenging harvesters: it drives close to things on purpose.
	if (IsValid(RTSNavCollision))
	{
		RTSNavCollision->EnableAffectNavmesh(false);
	}
	AITankController->SetHarvesterMoveBlockDetectionSuppressed(true);
	M_Wreck = Wreck;
	M_NumTries = 0;
	SetStep(EPDReclaim::ToWreck);
	DriveToWreck();
}

void APDReclaimer::TerminateScavengeObject()
{
	if (M_Reclaim != EPDReclaim::Idle && IsValid(AITankController))
	{
		AITankController->StopMovement();
	}
	LetGo();
	if (IsValid(AITankController))
	{
		AITankController->SetHarvesterMoveBlockDetectionSuppressed(false);
	}
}

void APDReclaimer::FinishOrder()
{
	// The command layer answers with TerminateScavengeObject, which lets go of the wreck.
	if (GetActiveCommandID() == EAbilityID::IdScavenge)
	{
		DoneExecutingCommand(EAbilityID::IdScavenge);
		return;
	}
	TerminateScavengeObject();
}

void APDReclaimer::LetGo()
{
	StopTow();
	if (M_Reclaim == EPDReclaim::Idle)
	{
		return;
	}
	const EPDReclaim Before = M_Reclaim;
	AScavengeableObject* const Wreck = M_Wreck.Get();
	SetStep(EPDReclaim::Idle);
	M_Wreck.Reset();
	ClearMobilityRestriction(this);
	if (not IsValid(Wreck) || Wreck->GetIsScavengedOrDestroyed())
	{
		return;
	}
	if (Before == EPDReclaim::Feeding)
	{
		Wreck->PauseHarvesterScavenging(Scavenging);
		return;
	}
	if (Before != EPDReclaim::ToWreck)
	{
		Wreck->SetIsScavengeEnabled(true);
	}
}

// ---------------------------------------------------------------------------------------------------- steps

void APDReclaimer::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (not IsUnitAlive() || not IsValid(Bite) || not IsValid(GetWormBody()))
	{
		return;
	}
	UpdateTow();
	M_SecondsInStep += DeltaSeconds;
	M_SecondsToLook -= DeltaSeconds;
	if (M_SecondsToLook > 0.f)
	{
		return;
	}
	M_SecondsToLook = PDReclaimerStatics::LookSeconds;
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		LookOnGuest();
		return;
	}
	LookOnHost();
}

void APDReclaimer::LookOnHost()
{
	Bite->SetHoldsBack(M_Reclaim != EPDReclaim::Idle || not GetWormBody()->GetIsRaised());
	if (M_Reclaim != EPDReclaim::Idle && not GetHasWreck())
	{
		FinishOrder();
		return;
	}
	switch (M_Reclaim)
	{
	case EPDReclaim::Idle: return LookForFight();
	case EPDReclaim::ToWreck: return LookToWreck();
	case EPDReclaim::Grabbing: return LookGrabbing();
	case EPDReclaim::Dragging: return LookDragging();
	case EPDReclaim::Feeding: return LookFeeding();
	}
}

void APDReclaimer::LookForFight()
{
	const AActor* const Target = Bite->GetPreyBeside();
	if (IsValid(Target) && GetMayStartFight())
	{
		RaiseBeside(*Target);
	}
}

bool APDReclaimer::GetHasWreck() const
{
	return M_Wreck.IsValid() && not M_Wreck->GetIsScavengedOrDestroyed();
}

bool APDReclaimer::GetIsBesideWreck() const
{
	using namespace PDReclaimerStatics;
	const float Distance = FVector::Dist2D(GetActorLocation(), M_Wreck->GetActorLocation());
	return Distance <= GetFootprint(*M_Wreck) + HalfLengthCm + GrabGapCm;
}

void APDReclaimer::DriveToWreck()
{
	using namespace PDReclaimerStatics;
	++M_NumTries;
	const FVector Wreck = M_Wreck->GetActorLocation();
	const FVector Away = (GetActorLocation() - Wreck).GetSafeNormal2D(UE_KINDA_SMALL_NUMBER, FVector::ForwardVector);
	// Every try goes closer.
	const float Gap = DriveGapCm / static_cast<float>(M_NumTries);
	(void)DriveTo(Wreck + Away * (GetFootprint(*M_Wreck) + HalfLengthCm + Gap), AcceptanceCm);
}

bool APDReclaimer::DriveTo(const FVector& Place, const float AcceptanceCm)
{
	return GetIsValidAIController()
		&& AITankController->MoveToLocation(Place, AcceptanceCm) != EPathFollowingRequestResult::Failed;
}

bool APDReclaimer::GetHasArrived() const
{
	return not IsValid(AITankController) || AITankController->GetMoveStatus() == EPathFollowingStatus::Idle;
}

void APDReclaimer::LookToWreck()
{
	using namespace PDReclaimerStatics;
	if (not M_Wreck->GetCanHarvesterScavenge())
	{
		// Somebody else was first.
		FinishOrder();
		return;
	}
	if (GetIsBesideWreck())
	{
		AITankController->StopMovement();
		M_Wreck->SetIsScavengeEnabled(false);
		SetStep(EPDReclaim::Grabbing);
		return;
	}
	if (not GetHasArrived())
	{
		return;
	}
	if (M_NumTries >= MaxTries)
	{
		UE_LOG(LogPDReclaimer, Verbose, TEXT("PD_RECLAIM %s cannot reach %s"), *GetName(), *M_Wreck->GetName());
		FinishOrder();
		return;
	}
	DriveToWreck();
}

void APDReclaimer::LookGrabbing()
{
	using namespace PDReclaimerStatics;
	RaiseBeside(*M_Wreck);
	const bool bIsLate = M_SecondsInStep > LongestGrabSeconds;
	M_SecondsUp = GetWormBody()->GetIsRaised() ? M_SecondsUp + LookSeconds : 0.f;
	if (M_SecondsUp < HoldsFirstSeconds && not bIsLate)
	{
		return;
	}
	M_Home = FindHome();
	if (not M_Home.bIsFound)
	{
		UE_LOG(LogPDReclaimer, Log, TEXT("PD_RECLAIM %s of player %d has no nest and no drop-off for %s"), *GetName(),
		       FRTSPlayers::GetOwningPlayerOfActor(this), *M_Wreck->GetName());
		FinishOrder();
		return;
	}
	StartTow();
	SetStep(EPDReclaim::Dragging);
	SetMobilityRestriction(this, PDWormNumbers::Reclaimer::DragSpeedMlt, 1.f);
	M_NumTries = 1;
	(void)DriveTo(M_Home.Place, NestAcceptanceCm);
}

void APDReclaimer::LookDragging()
{
	using namespace PDReclaimerStatics;
	if (not GetHasArrived())
	{
		return;
	}
	const bool bIsThere = FVector::Dist2D(GetActorLocation(), M_Home.Place) <= NestEdgeCm + NestAcceptanceCm;
	if (not bIsThere && M_NumTries < MaxTries)
	{
		++M_NumTries;
		(void)DriveTo(M_Home.Place, NestAcceptanceCm);
		return;
	}
	if (not bIsThere)
	{
		UE_LOG(LogPDReclaimer, Log, TEXT("PD_RECLAIM %s cannot bring %s home"), *GetName(), *M_Wreck->GetName());
		FinishOrder();
		return;
	}
	StopTow();
	ClearMobilityRestriction(this);
	SetStep(EPDReclaim::Feeding);
	// The game's own end of scavenging pays its owner and removes the wreck, also on guests.
	M_Wreck->SetIsScavengeEnabled(true);
	if (not M_Wreck->StartHarvesterScavengeTimer(Scavenging, PDWormNumbers::Reclaimer::FeedSeconds))
	{
		FinishOrder();
	}
}

void APDReclaimer::LookFeeding()
{
	// Shortly before the end, because the wreck and with it this order end by themselves.
	if (M_Home.Nest.IsNone() || M_SecondsInStep < PDWormNumbers::Reclaimer::HealAtSeconds)
	{
		return;
	}
	UPurpleDeathGrowthSubsystem* const Growth = GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	if (IsValid(Growth))
	{
		(void)Growth->HealBody(M_Home.Nest, PDWormNumbers::Reclaimer::NestHealShare);
	}
	M_Home.Nest = NAME_None;
}

// ---------------------------------------------------------------------------------------------------- home

FPDWreckHome APDReclaimer::FindHome() const
{
	const FPDWreckHome Nest = FindNest();
	const FPDWreckHome DropOff = FindDropOff();
	if (not Nest.bIsFound || not DropOff.bIsFound)
	{
		return Nest.bIsFound ? Nest : DropOff;
	}
	const FVector Here = GetActorLocation();
	return FVector::DistSquared2D(Here, Nest.Place) <= FVector::DistSquared2D(Here, DropOff.Place) ? Nest : DropOff;
}

FPDWreckHome APDReclaimer::FindNest() const
{
	FPDWreckHome Home;
	const UPurpleDeathGrowthSubsystem* const Growth = GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	if (not IsValid(Growth) || Growth->GetGrowthOwner() != FRTSPlayers::GetOwningPlayerOfActor(this))
	{
		return Home;
	}
	double NearestSquared = TNumericLimits<double>::Max();
	const FVector Here = GetActorLocation();
	for (int32 Source = 0; Source < Growth->GetField().GetNumSources(); ++Source)
	{
		const FName Id = Growth->FindBodyOfSource(Source);
		const FPurpleDeathBody* const Body = Growth->FindBody(Id);
		if (Body == nullptr || not Body->GetIsAlive() || Body->Kind == EPurpleDeathBodyKind::Artery)
		{
			continue;
		}
		const double DistanceSquared = FVector::DistSquared2D(Here, Body->Location);
		if (DistanceSquared < NearestSquared)
		{
			NearestSquared = DistanceSquared;
			const FVector Out = (Here - Body->Location).GetSafeNormal2D(UE_KINDA_SMALL_NUMBER, FVector::ForwardVector);
			Home = {Body->Location + Out * PDReclaimerStatics::NestEdgeCm, Id, true};
		}
	}
	return Home;
}

FPDWreckHome APDReclaimer::FindDropOff() const
{
	FPDWreckHome Home;
	const ACPPGameState* const State = GetWorld()->GetGameState<ACPPGameState>();
	const UGameResourceManager* const Resources = IsValid(State) ? State->GetGameResourceManager() : nullptr;
	if (not IsValid(Resources))
	{
		return Home;
	}
	double NearestSquared = TNumericLimits<double>::Max();
	const FVector Here = GetActorLocation();
	const int32 Player = FRTSPlayers::GetOwningPlayerOfActor(this);
	for (const TWeakObjectPtr<UResourceDropOff>& DropOff : Resources->GetCopyOfResourceDropOffsOfPlayer(Player))
	{
		FVector Place;
		if (not DropOff.IsValid() || not DropOff->GetProjectedBackupDropOffLocation(Here, Place))
		{
			continue;
		}
		const double DistanceSquared = FVector::DistSquared2D(Here, Place);
		if (DistanceSquared < NearestSquared)
		{
			NearestSquared = DistanceSquared;
			Home = {Place, NAME_None, true};
		}
	}
	return Home;
}

// ---------------------------------------------------------------------------------------------------- tow

FVector APDReclaimer::GetHandle() const
{
	using namespace PDReclaimerStatics;
	const FVector Wreck = M_Wreck->GetActorLocation();
	const FVector ToUnit = (GetActorLocation() - Wreck).GetSafeNormal2D();
	return Wreck + ToUnit * (HandleOfFootprint * GetFootprint(*M_Wreck)) + FVector::UpVector * HandleHeightCm;
}

bool APDReclaimer::FindGround(const FVector& Place, float& OutHeight) const
{
	using namespace PDReclaimerStatics;
	FHitResult Hit;
	const FCollisionQueryParams Params(FName(TEXT("PDReclaimer")), false, this);
	if (not GetWorld()->LineTraceSingleByChannel(Hit, Place + FVector::UpVector * TraceUp,
		Place - FVector::UpVector * TraceDown, COLLISION_TRACE_LANDSCAPE, Params))
	{
		return false;
	}
	OutHeight = Hit.ImpactPoint.Z;
	return true;
}

void APDReclaimer::StartTow()
{
	PDReclaimerStatics::MakeMovable(*M_Wreck);
	// It passes over kerbs and between units, and leaves no hole in the paths where it lay.
	M_Wreck->SetActorEnableCollision(false);
	M_Tow.Start(GetActorLocation(), M_Wreck->GetActorTransform());
	float Ground = 0.f;
	if (FindGround(M_Wreck->GetActorLocation(), Ground))
	{
		M_Tow.SetGroundAtStart(Ground);
	}
	bM_IsTowing = true;
	bM_MouthHolds = false;
	TakeHold();
}

void APDReclaimer::TakeHold()
{
	UPDWormAnimInstance* const Body = GetWormBody();
	if (bM_MouthHolds || not IsValid(Body))
	{
		return;
	}
	bM_MouthHolds = Body->StartDrag(GetHandle());
	if (not bM_MouthHolds)
	{
		// On a guest its unit may drive off before the body stands, and then the body goes down again.
		RaiseBeside(*M_Wreck);
	}
}

void APDReclaimer::UpdateTow()
{
	if (not bM_IsTowing || not M_Wreck.IsValid())
	{
		return;
	}
	const FVector Place = M_Tow.Update(GetActorLocation()).GetLocation();
	float Ground = 0.f;
	if (FindGround(Place, Ground))
	{
		M_Tow.SetGround(Ground);
	}
	M_Wreck->SetActorTransform(M_Tow.GetLoad(), false, nullptr, ETeleportType::TeleportPhysics);
	TakeHold();
	GetWormBody()->MoveDragged(GetHandle());
}

void APDReclaimer::StopTow()
{
	if (not bM_IsTowing)
	{
		return;
	}
	bM_IsTowing = false;
	if (UPDWormAnimInstance* const Body = GetWormBody())
	{
		Body->StopDrag();
	}
	if (M_Wreck.IsValid())
	{
		M_Wreck->SetActorEnableCollision(true);
	}
}

void APDReclaimer::LookOnGuest()
{
	using namespace PDReclaimerStatics;
	UPDWormAnimInstance* const Body = GetWormBody();
	const bool bDrags = GetIsPartDeployed(DragsPart);
	if (bM_IsTowing && not bDrags)
	{
		StopTow();
		M_Wreck.Reset();
		return;
	}
	if (bM_IsTowing || not GetIsPartDeployed(IsUpPart))
	{
		return;
	}
	AScavengeableObject* Nearest = nullptr;
	double NearestSquared = FMath::Square(GuestSearchCm);
	for (TActorIterator<AScavengeableObject> It(GetWorld()); It; ++It)
	{
		const double DistanceSquared = FVector::DistSquared2D(It->GetActorLocation(), GetActorLocation());
		if (DistanceSquared < NearestSquared && not It->GetIsScavengedOrDestroyed())
		{
			Nearest = *It;
			NearestSquared = DistanceSquared;
		}
	}
	if (not IsValid(Nearest))
	{
		return;
	}
	RaiseBeside(*Nearest);
	if (bDrags && IsValid(Body))
	{
		M_Wreck = Nearest;
		StartTow();
	}
}
