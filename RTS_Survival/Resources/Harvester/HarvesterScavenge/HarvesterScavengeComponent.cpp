// Copyright (C) Bas Blokzijl - All rights reserved.

#include "HarvesterScavengeComponent.h"

#include "AIController.h"
#include "AITypes.h"
#include "Kismet/KismetMathLibrary.h"
#include "Navigation/PathFollowingComponent.h"
#include "TimerManager.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/Harvester/HarvesterInterface/HarvesterInterface.h"
#include "RTS_Survival/RTSComponents/RTSOptimizer/RTSOptimizer.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSHarvesterScavenge, Log, All);

namespace HarvesterScavengeSettings
{
	// The harvester may start sawing once its own footprint plus this much reaches the object's footprint edge.
	constexpr float ReachSlackCm = 180.f;
	// Where the approach point sits outside the object, as a share of the harvester's footprint radius. Tracked
	// movement can stop a little before the acceptance radius, so a second, closer approach follows when the first
	// one ends just out of reach.
	constexpr float ApproachDistanceHarvesterShare = 0.8f;
	constexpr float RetryApproachDistanceHarvesterShare = 0.4f;
	constexpr int32 MaxApproachAttempts = 2;
	constexpr float ApproachAcceptanceRadiusCm = 120.f;
	// Footprints larger than this are clamped: a long wreck must not let the harvester saw from far away.
	constexpr float MaxFootprintRadiusCm = 900.f;
	// The harvest montage is about 12 s at play rate 1 (UHarvester's watchdog uses the same value).
	constexpr float NominalSawMontageSeconds = 12.f;
	constexpr float MinimumSawPlayRate = 0.05f;
	constexpr float MinimumValidMultiplier = 0.01f;
}

UHarvesterScavengeComponent::UHarvesterScavengeComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UHarvesterScavengeComponent* UHarvesterScavengeComponent::FindOrCreate(ATankMaster* Tank)
{
	if (not IsValid(Tank) || not IsValid(Tank->FindComponentByClass<UHarvester>()))
	{
		return nullptr;
	}
	if (UHarvesterScavengeComponent* Existing = Tank->FindComponentByClass<UHarvesterScavengeComponent>())
	{
		return Existing;
	}
	UHarvesterScavengeComponent* Created = NewObject<UHarvesterScavengeComponent>(Tank,
		TEXT("HarvesterScavengeComponent"));
	if (not IsValid(Created))
	{
		RTSFunctionLibrary::ReportError("Harvester Scavenging: could not create the scavenge component on "
			+ Tank->GetName());
		return nullptr;
	}
	Created->RegisterComponent();
	Tank->AddInstanceComponent(Created);
	return Created;
}

void UHarvesterScavengeComponent::EnableScavenging()
{
	bM_IsScavengingEnabled = true;
	ICommands* const Commands = Cast<ICommands>(GetOwner());
	if (Commands == nullptr || Commands->HasAbility(EAbilityID::IdScavenge))
	{
		return;
	}
	Commands->AddAbility(EAbilityID::IdScavenge);
}

bool UHarvesterScavengeComponent::GetCanScavengeObject(const AScavengeableObject* ScavengeObject) const
{
	return bM_IsScavengingEnabled && IsValid(ScavengeObject) && ScavengeObject->GetCanHarvesterScavenge();
}

void UHarvesterScavengeComponent::ApplyScavengeSpeedMultiplier(const float SpeedMultiplier)
{
	if (SpeedMultiplier <= HarvesterScavengeSettings::MinimumValidMultiplier)
	{
		RTSFunctionLibrary::ReportError("Invalid harvester scavenge speed multiplier on " + GetNameSafe(GetOwner()));
		return;
	}
	M_ScavengeSpeedMultiplier *= SpeedMultiplier;
}

void UHarvesterScavengeComponent::ApplyScavengeRewardMultiplier(const float RewardMultiplier)
{
	if (RewardMultiplier <= HarvesterScavengeSettings::MinimumValidMultiplier)
	{
		RTSFunctionLibrary::ReportError("Invalid harvester scavenge reward multiplier on " + GetNameSafe(GetOwner()));
		return;
	}
	M_ScavengeRewardMultiplier *= RewardMultiplier;
}

void UHarvesterScavengeComponent::BeginPlay()
{
	Super::BeginPlay();
	BindOwnerDeath();
}

void UHarvesterScavengeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Never leave an object locked to a harvester that is gone.
	TerminateScavengeCommand();
	Super::EndPlay(EndPlayReason);
}

void UHarvesterScavengeComponent::BindOwnerDeath()
{
	if (bM_HasBoundOwnerDeath)
	{
		return;
	}
	ATankMaster* const Tank = Cast<ATankMaster>(GetOwner());
	if (not IsValid(Tank))
	{
		return;
	}
	Tank->OnUnitDies.AddUObject(this, &UHarvesterScavengeComponent::OnOwnerDies);
	bM_HasBoundOwnerDeath = true;
}

void UHarvesterScavengeComponent::OnOwnerDies()
{
	TerminateScavengeCommand();
	bM_IsScavengingEnabled = false;
}

void UHarvesterScavengeComponent::ExecuteScavengeCommand(AScavengeableObject* ScavengeObject)
{
	ResetScavengeState();
	if (not GetCanScavengeObject(ScavengeObject))
	{
		UE_LOG(LogRTSHarvesterScavenge, Log, TEXT("RTS_HARVESTER_SCAVENGE %s cannot scavenge %s (enabled=%d)"),
		       *GetNameSafe(GetOwner()), *GetNameSafe(ScavengeObject), bM_IsScavengingEnabled ? 1 : 0);
		FinishScavengeCommand();
		return;
	}
	M_TargetScavengeObject = ScavengeObject;
	M_ScavengeState = EHarvesterScavengeState::MoveToObject;
	M_ApproachAttempts = 0;
	const float ReachCm = GetHarvesterFootprintRadius() + HarvesterScavengeSettings::ReachSlackCm;
	if (GetDistanceToObjectEdge(*ScavengeObject) <= ReachCm)
	{
		StartScavenging(*ScavengeObject);
		return;
	}
	MoveToObject(*ScavengeObject);
}

void UHarvesterScavengeComponent::TerminateScavengeCommand()
{
	switch (M_ScavengeState)
	{
	case EHarvesterScavengeState::None:
		break;
	case EHarvesterScavengeState::MoveToObject:
		StopMoveToObject();
		break;
	case EHarvesterScavengeState::Scavenging:
		StopSaw();
		if (M_TargetScavengeObject.IsValid())
		{
			// Keeps the time already spent and makes the object available again.
			M_TargetScavengeObject->PauseHarvesterScavenging(this);
		}
		break;
	}
	ResetScavengeState();
}

void UHarvesterScavengeComponent::OnScavengingComplete()
{
	if (M_ScavengeState != EHarvesterScavengeState::Scavenging)
	{
		return;
	}
	UE_LOG(LogRTSHarvesterScavenge, Log, TEXT("RTS_HARVESTER_SCAVENGE %s finished %s"), *GetNameSafe(GetOwner()),
	       *GetNameSafe(M_TargetScavengeObject.Get()));
	StopSaw();
	ResetScavengeState();
	FinishScavengeCommand();
}

void UHarvesterScavengeComponent::OnScavengeObjectLost()
{
	if (M_ScavengeState == EHarvesterScavengeState::None)
	{
		return;
	}
	StopSaw();
	StopMoveToObject();
	ResetScavengeState();
	FinishScavengeCommand();
}

AAIController* UHarvesterScavengeComponent::GetOwnerAIController() const
{
	const APawn* const OwnerPawn = Cast<APawn>(GetOwner());
	return IsValid(OwnerPawn) ? Cast<AAIController>(OwnerPawn->GetController()) : nullptr;
}

void UHarvesterScavengeComponent::MoveToObject(AScavengeableObject& ScavengeObject)
{
	using namespace HarvesterScavengeSettings;
	AAIController* const AIController = GetOwnerAIController();
	if (not IsValid(AIController))
	{
		RTSFunctionLibrary::ReportError("Harvester Scavenging: no AI controller to drive " + GetNameSafe(GetOwner()));
		ResetScavengeState();
		FinishScavengeCommand();
		return;
	}
	const FVector ObjectLocation = ScavengeObject.GetActorLocation();
	FVector Away = GetOwner()->GetActorLocation() - ObjectLocation;
	Away.Z = 0.f;
	const FVector Direction = Away.GetSafeNormal(UE_KINDA_SMALL_NUMBER, FVector::ForwardVector);
	const float HarvesterShare = M_ApproachAttempts == 0
		                             ? ApproachDistanceHarvesterShare
		                             : RetryApproachDistanceHarvesterShare;
	++M_ApproachAttempts;
	const float ApproachDistance = GetObjectFootprintRadius(ScavengeObject)
		+ GetHarvesterFootprintRadius() * HarvesterShare;
	const FVector ApproachLocation = ObjectLocation + Direction * ApproachDistance;

	const EPathFollowingRequestResult::Type MoveResult = AIController->MoveToLocation(
		ApproachLocation, ApproachAcceptanceRadiusCm);
	if (MoveResult == EPathFollowingRequestResult::RequestSuccessful)
	{
		if (UPathFollowingComponent* PathFollowing = AIController->GetPathFollowingComponent())
		{
			PathFollowing->OnRequestFinished.RemoveAll(this);
			PathFollowing->OnRequestFinished.AddUObject(this, &UHarvesterScavengeComponent::OnMoveToObjectFinished);
			return;
		}
	}
	// AlreadyAtGoal or a failed request: start when close enough, else give up.
	OnMoveToObjectFinished(FAIRequestID(), FPathFollowingResult(
		                       MoveResult == EPathFollowingRequestResult::AlreadyAtGoal
			                       ? EPathFollowingResult::Success
			                       : EPathFollowingResult::Invalid));
}

void UHarvesterScavengeComponent::OnMoveToObjectFinished(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
	StopMoveToObject();
	if (M_ScavengeState != EHarvesterScavengeState::MoveToObject)
	{
		return;
	}
	AScavengeableObject* const ScavengeObject = M_TargetScavengeObject.Get();
	if (not GetCanScavengeObject(ScavengeObject))
	{
		// Scavenged by someone else or destroyed on the way.
		ResetScavengeState();
		FinishScavengeCommand();
		return;
	}
	const float ReachCm = GetHarvesterFootprintRadius() + HarvesterScavengeSettings::ReachSlackCm;
	const float EdgeDistance = GetDistanceToObjectEdge(*ScavengeObject);
	const bool bMoveSucceeded = Result.Code == EPathFollowingResult::Success;
	if (EdgeDistance > ReachCm && bMoveSucceeded && M_ApproachAttempts < HarvesterScavengeSettings::MaxApproachAttempts)
	{
		// Stopped short of the approach point; drive in closer once more.
		MoveToObject(*ScavengeObject);
		return;
	}
	if (EdgeDistance > ReachCm)
	{
		UE_LOG(LogRTSHarvesterScavenge, Log,
		       TEXT("RTS_HARVESTER_SCAVENGE %s could not reach %s (edge %.0f cm, reach %.0f cm, move result %d)"),
		       *GetNameSafe(GetOwner()), *GetNameSafe(ScavengeObject), EdgeDistance, ReachCm,
		       static_cast<int32>(Result.Code));
		ResetScavengeState();
		FinishScavengeCommand();
		return;
	}
	StartScavenging(*ScavengeObject);
}

void UHarvesterScavengeComponent::StopMoveToObject() const
{
	AAIController* const AIController = GetOwnerAIController();
	if (not IsValid(AIController))
	{
		return;
	}
	UPathFollowingComponent* const PathFollowing = AIController->GetPathFollowingComponent();
	if (not IsValid(PathFollowing))
	{
		return;
	}
	const bool bWasOurMove = PathFollowing->OnRequestFinished.IsBoundToObject(this);
	PathFollowing->OnRequestFinished.RemoveAll(this);
	if (bWasOurMove && M_ScavengeState == EHarvesterScavengeState::MoveToObject)
	{
		AIController->StopMovement();
	}
}

float UHarvesterScavengeComponent::GetDistanceToObjectEdge(const AScavengeableObject& ScavengeObject) const
{
	const float CentreDistance = FVector::Dist2D(GetOwner()->GetActorLocation(), ScavengeObject.GetActorLocation());
	return FMath::Max(0.f, CentreDistance - GetObjectFootprintRadius(ScavengeObject));
}

float UHarvesterScavengeComponent::GetObjectFootprintRadius(const AScavengeableObject& ScavengeObject) const
{
	return FMath::Min(ScavengeObject.GetScavengeFootprintRadius(), HarvesterScavengeSettings::MaxFootprintRadiusCm);
}

float UHarvesterScavengeComponent::GetHarvesterFootprintRadius() const
{
	FVector Origin;
	FVector Extent;
	constexpr bool bOnlyCollidingComponents = true;
	GetOwner()->GetActorBounds(bOnlyCollidingComponents, Origin, Extent);
	return FMath::Min(FMath::Max(Extent.X, Extent.Y), HarvesterScavengeSettings::MaxFootprintRadiusCm);
}

void UHarvesterScavengeComponent::StartScavenging(AScavengeableObject& ScavengeObject)
{
	const float ScavengeDuration = ScavengeObject.GetScavengeTime() / FMath::Max(
		M_ScavengeSpeedMultiplier, HarvesterScavengeSettings::MinimumValidMultiplier);
	if (not ScavengeObject.StartHarvesterScavengeTimer(this, ScavengeDuration))
	{
		ResetScavengeState();
		FinishScavengeCommand();
		return;
	}
	M_ScavengeState = EHarvesterScavengeState::Scavenging;
	UE_LOG(LogRTSHarvesterScavenge, Log, TEXT("RTS_HARVESTER_SCAVENGE %s started %s for %.1f s"),
	       *GetNameSafe(GetOwner()), *GetNameSafe(&ScavengeObject), ScavengeDuration);
	StartSaw(ScavengeObject);
}

void UHarvesterScavengeComponent::StartSaw(const AScavengeableObject& ScavengeObject)
{
	AActor* const Owner = GetOwner();
	if (AAIController* const AIController = GetOwnerAIController())
	{
		AIController->StopMovement();
	}
	// Same turn-in-place as UHarvester::RotateTowardsTargetLocation: the saw sits at the front.
	FRotator OwnerRotation = Owner->GetActorRotation();
	OwnerRotation.Yaw = UKismetMathLibrary::FindLookAtRotation(Owner->GetActorLocation(),
	                                                           ScavengeObject.GetActorLocation()).Yaw;
	Owner->SetActorRotation(OwnerRotation, ETeleportType::TeleportPhysics);

	StartSawLoop();
}

void UHarvesterScavengeComponent::StartSawLoop()
{
	SetOwnerKeepsMontagesTicking(true);
	PlaySawAnimation();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(M_SawLoopTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			PlaySawAnimation();
		}), GetSawLoopSeconds(), true);
	}
}

void UHarvesterScavengeComponent::PlaySawAnimation() const
{
	AActor* const Owner = GetOwner();
	if (not IsValid(Owner) || not Owner->GetClass()->ImplementsInterface(UHarvesterInterface::StaticClass()))
	{
		return;
	}
	// UHarvester ignores the montage's end report while it runs no harvest action (OnHarvestAnimationFinished).
	IHarvesterInterface::Execute_PlayHarvesterAnimation(Owner);
}

void UHarvesterScavengeComponent::NetCopy_ShowSaw(const bool bSaws)
{
	if (bSaws == (M_ScavengeState == EHarvesterScavengeState::Scavenging))
	{
		return;
	}
	if (not bSaws)
	{
		StopSaw();
		M_ScavengeState = EHarvesterScavengeState::None;
		return;
	}
	M_ScavengeState = EHarvesterScavengeState::Scavenging;
	StartSawLoop();
}

void UHarvesterScavengeComponent::StopSaw()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_SawLoopTimer);
	}
	if (M_ScavengeState != EHarvesterScavengeState::Scavenging)
	{
		return;
	}
	SetOwnerKeepsMontagesTicking(false);
	AActor* const Owner = GetOwner();
	if (IsValid(Owner) && Owner->GetClass()->ImplementsInterface(UHarvesterInterface::StaticClass()))
	{
		IHarvesterInterface::Execute_StopHarvesterAnimation(Owner);
	}
}

void UHarvesterScavengeComponent::SetOwnerKeepsMontagesTicking(const bool bKeepTicking) const
{
	const AActor* const Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return;
	}
	if (URTSOptimizer* Optimizer = Owner->FindComponentByClass<URTSOptimizer>())
	{
		Optimizer->SetKeepMontagesTicking(bKeepTicking);
	}
}

float UHarvesterScavengeComponent::GetSawLoopSeconds() const
{
	using namespace HarvesterScavengeSettings;
	const UHarvester* const Harvester = IsValid(GetOwner()) ? GetOwner()->FindComponentByClass<UHarvester>() : nullptr;
	const float PlayRate = IsValid(Harvester) ? Harvester->GetHarvestAnimationPlayRate() : 1.f;
	return NominalSawMontageSeconds / FMath::Max(PlayRate, MinimumSawPlayRate);
}

void UHarvesterScavengeComponent::ResetScavengeState()
{
	M_ScavengeState = EHarvesterScavengeState::None;
	M_TargetScavengeObject.Reset();
}

void UHarvesterScavengeComponent::FinishScavengeCommand()
{
	if (ICommands* const Commands = Cast<ICommands>(GetOwner()))
	{
		Commands->DoneExecutingCommand(EAbilityID::IdScavenge);
	}
}
