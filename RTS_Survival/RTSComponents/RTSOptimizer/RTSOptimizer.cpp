// Copyright (C) Bas Blokzijl - All rights reserved.


#include "RTSOptimizer.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "RTSOptimizationDistance.h"
#include "RTS_Survival/RTSComponents/VehicleFireFeedbackComponent/VehicleFireFeedbackComponent.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Game/Players/RTSPlayerViewsSubsystem.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"


URTSOptimizer::URTSOptimizer()
{
	PrimaryComponentTick.bCanEverTick = false;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void URTSOptimizer::SetOptimizationEnabled(const bool bEnable)
{
	if (not GetWorld())
	{
		return;
	}
	if (bEnable && GetWorld()->GetTimerManager().IsTimerActive(M_OptimizationTimer))
	{
		RTSFunctionLibrary::PrintString("Optimization already active! Will not enable again.", FColor::Red);
		return;
	}
	if (bEnable)
	{
		const float InitialDelay = FMath::RandRange(0.01f, 0.1f);
		M_OptimizeInterval = FMath::RandRange(0.25f, 0.5f);
		GetWorld()->GetTimerManager().SetTimer(M_OptimizationTimer,
		                                       this,
		                                       &URTSOptimizer::OptimizeTick,
		                                       M_OptimizeInterval,
		                                       true,
		                                       InitialDelay);
	}
	else
	{
		GetWorld()->GetTimerManager().ClearTimer(M_OptimizationTimer);
		// Set all components to be as if in FOV.
		InFOVUpdateComponents();
		// reset.
		M_PreviousOptimizationDistance = ERTSOptimizationDistance::None;
		// Nobody refreshes it from here on. Already false in a game without views of other machines.
		bM_IsInRemoteView = false;
	}
}

ERTSOptimizationDistance URTSOptimizer::GetCurrentOptimizationDistance() const
{
	return M_PreviousOptimizationDistance;
}

bool URTSOptimizer::GetIsInFOV() const
{
	return M_PreviousOptimizationDistance == ERTSOptimizationDistance::InFOV;
}

void URTSOptimizer::SetKeepMontagesTicking(const bool bKeepTicking)
{
	if (bM_KeepMontagesTicking == bKeepTicking)
	{
		return;
	}
	bM_KeepMontagesTicking = bKeepTicking;
	// In view and close out of view the skeletons tick anyway; only the far settings depend on this flag.
	if (M_PreviousOptimizationDistance != ERTSOptimizationDistance::OutFOVFar)
	{
		return;
	}
	UpdateSkeletonsForOutFovFar();
}


void URTSOptimizer::BeginPlay()
{
	Super::BeginPlay();
	if (not GetWorld())
	{
		return;
	}
	BeginPlay_SetPlayerController();
	BeginPlay_SetPlayerViewsSubsystem();
	BeginPlay_SetupComponentReferences();
	SetOptimizationEnabled(true);
}

void URTSOptimizer::DetermineOwnerOptimization(AActor* ValidOwner)
{
}

void URTSOptimizer::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);
	SetOptimizationEnabled(false);
}

void URTSOptimizer::BeginDestroy()
{
	Super::BeginDestroy();
	SetOptimizationEnabled(false);
}

void URTSOptimizer::OptimizeTick()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(RTSOptimizer_Tick);
	if (not GetOwner())
	{
		return;
	}
	const bool bRemoteViewChanged = RefreshIsInRemoteView();
	const auto NewOptimizationDistance = GetOptimizationDistanceToCamera();
	if (NewOptimizationDistance == M_PreviousOptimizationDistance)
	{
		if (bRemoteViewChanged)
		{
			UpdateMovementForRemoteView(bM_IsInRemoteView);
		}
		return;
	}
	M_PreviousOptimizationDistance = NewOptimizationDistance;
	switch (NewOptimizationDistance)
	{
	case ERTSOptimizationDistance::None:
		break;
	case ERTSOptimizationDistance::InFOV:
		if constexpr (DeveloperSettings::Debugging::GOptimComponent_Compile_DebugSymbols)
		{
			DrawDebugString(GetWorld(), GetOwner()->GetActorLocation() + FVector(0, 0, 300),
			                "In FOV!", nullptr, FColor::Red, M_OptimizeInterval);
		}
		InFOVUpdateComponents();
		break;
	case ERTSOptimizationDistance::OutFOVClose:

		if constexpr (DeveloperSettings::Debugging::GOptimComponent_Compile_DebugSymbols)
		{
			DrawDebugString(GetWorld(), GetOwner()->GetActorLocation() + FVector(0, 0, 300),
			                "Out of FOV close!", nullptr, FColor::Orange, M_OptimizeInterval);
		}
		OutFovCloseUpdateComponents();
		break;
	case ERTSOptimizationDistance::OutFOVFar:
		if constexpr (DeveloperSettings::Debugging::GOptimComponent_Compile_DebugSymbols)
		{
			DrawDebugString(GetWorld(), GetOwner()->GetActorLocation() + FVector(0, 0, 300),
			                "Out of FOV far!", nullptr, FColor::Yellow, M_OptimizeInterval);
		}
		OutFovFarUpdateComponents();
		break;
	}
	if (bM_IsInRemoteView)
	{
		// The level just set the movement to its own settings.
		UpdateMovementForRemoteView(true);
	}
}

bool URTSOptimizer::RefreshIsInRemoteView()
{
	const bool bWasInRemoteView = bM_IsInRemoteView;
	// Zero stored views is every single-player game: nothing is looked up for the owner then.
	bM_IsInRemoteView = M_PlayerViewsSubsystem && M_PlayerViewsSubsystem->GetNumRemoteViews() > 0
		&& M_PlayerViewsSubsystem->GetIsInAnyRemoteView(GetOwner()->GetActorLocation());
	return bM_IsInRemoteView != bWasInRemoteView;
}

void URTSOptimizer::UpdateMovementForRemoteView(const bool bIsInRemoteView)
{
	const ERTSOptimizationDistance Level = M_PreviousOptimizationDistance;
	for (const FRTSTickingComponent& EachTicking : M_TickingComponentsNotSkeletal)
	{
		if (not EachTicking.bCarriesMovement || not EachTicking.TickingComponent)
		{
			continue;
		}
		float Interval = EachTicking.BaseTickInterval;
		if (not bIsInRemoteView && Level == ERTSOptimizationDistance::OutFOVClose)
		{
			Interval = EachTicking.CloseOutFovInterval;
		}
		if (not bIsInRemoteView && Level == ERTSOptimizationDistance::OutFOVFar)
		{
			Interval = EachTicking.FarOutFovInterval;
		}
		if (bIsInRemoteView)
		{
			// With the cooldown: a unit that is looked at from now on must not first sit out its old, long wait.
			EachTicking.TickingComponent->SetComponentTickIntervalAndCooldown(Interval);
			continue;
		}
		// Without: the longer wait starts after a step of the short one.
		EachTicking.TickingComponent->SetComponentTickInterval(Interval);
	}
}

void URTSOptimizer::InFOVUpdateComponents()
{
	UpdateVehicleFireFeedbackComponentsForInFOV();

	for (auto EachTicking : M_TickingComponentsNotSkeletal)
	{
		if (not EachTicking.TickingComponent)
		{
			continue;
		}
		EachTicking.TickingComponent->SetComponentTickInterval(EachTicking.BaseTickInterval);
	}
	for (auto EachSkeleton : M_SkeletalMeshComponents)
	{
		if (not EachSkeleton.Skeleton)
		{
			continue;
		}
		EachSkeleton.Skeleton->VisibilityBasedAnimTickOption = EachSkeleton.BasedAnimTickOption;
		EachSkeleton.Skeleton->bPauseAnims = EachSkeleton.bPauseAnimations;
		EachSkeleton.Skeleton->SetComponentTickEnabled(true);
		EachSkeleton.Skeleton->SetCastContactShadow(EachSkeleton.bCastContactShadow);
		EachSkeleton.Skeleton->SetCastShadow(EachSkeleton.bCastDynamicShadow);
	}
	for (auto EachPrimitive : M_PrimitiveComponents)
	{
		if (not EachPrimitive.PrimitiveComponent)
		{
			continue;
		}
		EachPrimitive.PrimitiveComponent->SetCastContactShadow(EachPrimitive.bCastContactShadow);
		EachPrimitive.PrimitiveComponent->SetCastShadow(EachPrimitive.bCastDynamicShadow);
	}
}

void URTSOptimizer::OutFovCloseUpdateComponents()
{
	UpdateVehicleFireFeedbackComponentsForInFOV();

	for (auto EachTicking : M_TickingComponentsNotSkeletal)
	{
		if (not EachTicking.TickingComponent)
		{
			continue;
		}
		EachTicking.TickingComponent->SetComponentTickInterval(EachTicking.CloseOutFovInterval);
	}

	for (auto EachSkeleton : M_SkeletalMeshComponents)
	{
		if (not EachSkeleton.Skeleton)
		{
			continue;
		}
		EachSkeleton.Skeleton->VisibilityBasedAnimTickOption =
			EVisibilityBasedAnimTickOption::OnlyTickMontagesWhenNotRendered;
		EachSkeleton.Skeleton->SetComponentTickEnabled(true);
		EachSkeleton.Skeleton->SetCastContactShadow(false);
		EachSkeleton.Skeleton->SetCastShadow(false);
	}
	for (auto EachPrimitive : M_PrimitiveComponents)
	{
		if (not EachPrimitive.PrimitiveComponent)
		{
			continue;
		}
		EachPrimitive.PrimitiveComponent->SetCastContactShadow(false);
		EachPrimitive.PrimitiveComponent->SetCastShadow(false);
	}
}

void URTSOptimizer::OutFovFarUpdateComponents()
{
	UpdateVehicleFireFeedbackComponentsForOutFOVFar();

	for (auto EachTicking : M_TickingComponentsNotSkeletal)
	{
		if (not EachTicking.TickingComponent)
		{
			continue;
		}
		EachTicking.TickingComponent->SetComponentTickInterval(EachTicking.FarOutFovInterval);
	}

	UpdateSkeletonsForOutFovFar();
}

void URTSOptimizer::UpdateSkeletonsForOutFovFar()
{
	for (const FSkeletonOptimizationSettings& EachSkeleton : M_SkeletalMeshComponents)
	{
		if (not EachSkeleton.Skeleton)
		{
			continue;
		}
		if (bM_KeepMontagesTicking)
		{
			// Not rendered out here, so only montages advance; their end events still fire.
			EachSkeleton.Skeleton->VisibilityBasedAnimTickOption =
				EVisibilityBasedAnimTickOption::OnlyTickMontagesWhenNotRendered;
			EachSkeleton.Skeleton->SetComponentTickEnabled(true);
			continue;
		}
		EachSkeleton.Skeleton->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
		EachSkeleton.Skeleton->SetComponentTickEnabled(false);
	}
}

void URTSOptimizer::DetermineCharMovtOptimization(UCharacterMovementComponent* CharacterMovementComponent)
{
	// Used in squad unit optimization.
}

void URTSOptimizer::DetermineChildActorCompOptimization(UChildActorComponent* ChildActorComponent)
{
	if (not ChildActorComponent)
	{
		return;
	}
	AActor* ChildActor = ChildActorComponent->GetChildActor();
	if (not ChildActor)
	{
		return;
	}
	auto Components = ChildActor->GetComponents();
	for (auto EachComponent : Components)
	{
		if (USkeletalMeshComponent* Skeleton = Cast<USkeletalMeshComponent>(EachComponent))
		{
			AddSkeletonToOptimize(Skeleton);
			continue;
		}
		if (UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(EachComponent))
		{
			AddPrimitiveComponentToOptimize(Primitive);
		}
		if (EachComponent->IsA(UChildActorComponent::StaticClass()))
		{
			DetermineChildActorCompOptimization(Cast<UChildActorComponent>(EachComponent));
			continue;
		}
		if (EachComponent->PrimaryComponentTick.bCanEverTick)
		{
			TickingComponentDetermineOptimizedTicks(EachComponent);
		}
	}
}

void URTSOptimizer::AddSkeletonToOptimize(USkeletalMeshComponent* Skeleton)
{
	if (not Skeleton)
	{
		return;
	}
	FSkeletonOptimizationSettings Entry;
	Entry.Skeleton = Skeleton;
	Entry.BasedAnimTickOption = Skeleton->VisibilityBasedAnimTickOption;
	Entry.bCastDynamicShadow = Skeleton->bCastDynamicShadow;
	Entry.bCastContactShadow = Skeleton->bCastContactShadow;
	Entry.bPauseAnimations = Skeleton->bPauseAnims;

	Skeleton->bDisableClothSimulation = true;
	Skeleton->bDisableMorphTarget = true;

	M_SkeletalMeshComponents.Add(Entry);
}

void URTSOptimizer::StopSkeletalMeshAnimations()
{
	for (const FSkeletonOptimizationSettings& SkeletonSettings : M_SkeletalMeshComponents)
	{
		if (not SkeletonSettings.Skeleton)
		{
			continue;
		}

		SkeletonSettings.Skeleton->bPauseAnims = true;
		SkeletonSettings.Skeleton->VisibilityBasedAnimTickOption =
			EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
		SkeletonSettings.Skeleton->SetComponentTickEnabled(false);
	}
}

bool URTSOptimizer::ShouldAlwaysConsiderOwnerInFOVAtCloseRange() const
{
	return true;
}

void URTSOptimizer::AddPrimitiveComponentToOptimize(UPrimitiveComponent* PrimitiveComponent)
{
	if (not PrimitiveComponent)
	{
		return;
	}
	FRTSOptimizePrimitive Entry;
	Entry.PrimitiveComponent = PrimitiveComponent;
	Entry.bCastContactShadow = PrimitiveComponent->bCastContactShadow;
	Entry.bCastDynamicShadow = PrimitiveComponent->bCastDynamicShadow;
	M_PrimitiveComponents.Add(Entry);
}


ERTSOptimizationDistance URTSOptimizer::GetOptimizationDistanceToCamera() const
{
	if (not M_PlayerViewsSubsystem)
	{
		return ERTSOptimizationDistance::InFOV;
	}
	const FRTSPlayerViewList& PlayerViews = M_PlayerViewsSubsystem->RefreshAndGetLocalView(M_PlayerController);
	if (PlayerViews.NumViews <= 0)
	{
		// Without a known view nothing may be throttled.
		return ERTSOptimizationDistance::InFOV;
	}

	const FVector OwnerLocation = GetOwner()->GetActorLocation();
	ERTSOptimizationDistance NearestOutOfFOVDistance = ERTSOptimizationDistance::OutFOVFar;
	for (int32 ViewIndex = 0; ViewIndex < PlayerViews.NumViews; ++ViewIndex)
	{
		const ERTSOptimizationDistance DistanceToView = GetOptimizationDistanceToView(
			PlayerViews.Views[ViewIndex], OwnerLocation);
		if (DistanceToView == ERTSOptimizationDistance::InFOV)
		{
			return ERTSOptimizationDistance::InFOV;
		}
		if (DistanceToView == ERTSOptimizationDistance::OutFOVClose)
		{
			NearestOutOfFOVDistance = ERTSOptimizationDistance::OutFOVClose;
		}
	}
	return NearestOutOfFOVDistance;
}

ERTSOptimizationDistance URTSOptimizer::GetOptimizationDistanceToView(const FRTSPlayerView& PlayerView,
                                                                      const FVector& OwnerLocation) const
{
	const FVector ToActor = (OwnerLocation - PlayerView.Location).GetSafeNormal();

	// if the dot-product is above cos(halfFov), actor is inside the view cone
	const bool InFOV = FVector::DotProduct(PlayerView.Forward, ToActor) >= PlayerView.CosHalfFov;

	const float SquaredDistanceToCamera = FVector::DistSquared(OwnerLocation, PlayerView.Location);
	if (not InFOV)
	{
		if (ShouldAlwaysConsiderOwnerInFOVAtCloseRange() &&
			SquaredDistanceToCamera <= DeveloperSettings::Optimization::DistanceAlwaysConsiderUnitInFOVSquared)
		{
			return ERTSOptimizationDistance::InFOV;
		}
		if (SquaredDistanceToCamera >= DeveloperSettings::Optimization::OutOfFOVConsideredFarAwayUnitSquared)
		{
			return ERTSOptimizationDistance::OutFOVFar;
		}
		return ERTSOptimizationDistance::OutFOVClose;
	}
	return ERTSOptimizationDistance::InFOV;
}

void URTSOptimizer::BeginPlay_SetPlayerController()
{
	M_PlayerController = FRTS_Statics::GetRTSController(this);
	if (not M_PlayerController && not FRTSNetRole::GetIsConnectedClient(*this) && not FRTS_Statics::GetIsInPreGameHangar(this))
	{
		RTSFunctionLibrary::ReportError("Failed to set player controller for URTSOptimizer!");
	}
}

void URTSOptimizer::BeginPlay_SetPlayerViewsSubsystem()
{
	const UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}
	M_PlayerViewsSubsystem = World->GetSubsystem<URTSPlayerViewsSubsystem>();
	if (not M_PlayerViewsSubsystem)
	{
		RTSFunctionLibrary::ReportError("Failed to set player views subsystem for URTSOptimizer!");
	}
}

void URTSOptimizer::BeginPlay_SetupComponentReferences()
{
	if (not GetOwner())
	{
		return;
	}
	DetermineOwnerOptimization(GetOwner());
	auto AllComponents = GetOwner()->GetComponents();
	for (auto EachComponent : AllComponents)
	{
		if (USkeletalMeshComponent* Skeleton = Cast<USkeletalMeshComponent>(EachComponent))
		{
			AddSkeletonToOptimize(Skeleton);
			continue;
		}
		if (UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(EachComponent))
		{
			AddPrimitiveComponentToOptimize(Primitive);
			// Do not continue as this component may tick too.
		}
		if (EachComponent->IsA(UChildActorComponent::StaticClass()))
		{
			DetermineChildActorCompOptimization(Cast<UChildActorComponent>(EachComponent));
			continue;
		}
		// Check if component is ticking.
		if (EachComponent->PrimaryComponentTick.bCanEverTick)
		{
			TickingComponentDetermineOptimizedTicks(EachComponent);
		}
	}
	if constexpr (DeveloperSettings::Debugging::GOptimComponent_Compile_DebugSymbols)
	{
		const FString OwnerName = GetOwner()->GetName();
		FString Message = "\n\n" + OwnerName + "Found the following ticking components:";
		for (const auto EachComp : M_TickingComponentsNotSkeletal)
		{
			Message += "\n - " + EachComp.TickingComponent->GetName() + " with tick interval: " +
				FString::SanitizeFloat(EachComp.BaseTickInterval);
		}
		Message += "\n Found the following skeletal mesh components:";
		for (const auto EachSkeletal : M_SkeletalMeshComponents)
		{
			const FString TickOptionEnumAsString = UEnum::GetValueAsString(
				EachSkeletal.Skeleton->VisibilityBasedAnimTickOption);
			Message += "\n - " + EachSkeletal.Skeleton->GetName() + " with tick option: " +
				TickOptionEnumAsString;
		}
		Message += "\n Found the following primitive components:";
		for (const auto EachPrimitive : M_PrimitiveComponents)
		{
			Message += "\n - " + EachPrimitive.PrimitiveComponent->GetName();
		}
		RTSFunctionLibrary::PrintString(Message);
	}
}


void URTSOptimizer::UpdateVehicleFireFeedbackComponentsForInFOV() const
{
	for (const auto EachFeedbackComponent : M_VehicleFireFeedbackComponents)
	{
		if (not EachFeedbackComponent.FireFeedbackComponent)
		{
			continue;
		}

		EachFeedbackComponent.FireFeedbackComponent->SetComponentTickInterval(EachFeedbackComponent.BaseTickInterval);
	}
}

void URTSOptimizer::UpdateVehicleFireFeedbackComponentsForOutFOVFar() const
{
	for (const auto EachFeedbackComponent : M_VehicleFireFeedbackComponents)
	{
		if (not EachFeedbackComponent.FireFeedbackComponent)
		{
			continue;
		}

		EachFeedbackComponent.FireFeedbackComponent->ForceResetRecoilAndSleep();
	}
}

void URTSOptimizer::TickingComponentDetermineOptimizedTicks(UActorComponent* TickingComponent)
{
	if (UVehicleFireFeedbackComponent* FireFeedbackComponent = Cast<UVehicleFireFeedbackComponent>(TickingComponent))
	{
		FRTSVehicleFireFeedbackOptimizationSettings Entry;
		Entry.FireFeedbackComponent = FireFeedbackComponent;
		Entry.BaseTickInterval = FireFeedbackComponent->GetComponentTickInterval();
		M_VehicleFireFeedbackComponents.Add(Entry);
		return;
	}

	FRTSTickingComponent Entry;
	const bool bIsCharacterMovement = TickingComponent->IsA<UCharacterMovementComponent>();
	const float TickTimeBase = TickingComponent->GetComponentTickInterval();
	Entry.TickingComponent = TickingComponent;
	Entry.BaseTickInterval = TickTimeBase;
	Entry.bCarriesMovement = TickingComponent->IsA<UMovementComponent>();
	if (bIsCharacterMovement)
	{
		DetermineCharMovtOptimization(Cast<UCharacterMovementComponent>(TickingComponent));
		return;
	}
	if (FMath::IsNearlyZero(TickTimeBase))
	{
		// A nearly zero tick time identifies the component as important.
		Entry.CloseOutFovInterval = DeveloperSettings::Optimization::ImportantTickCompOutOfFOVCloseTickRate;
		Entry.FarOutFovInterval = DeveloperSettings::Optimization::ImportantTickCompOutOfFOVFarTickRate;
		M_TickingComponentsNotSkeletal.Add(Entry);
		return;
	}
	// If the tick time is not zero, we can use the tick time to determine the intervals.
	Entry.CloseOutFovInterval = TickTimeBase * DeveloperSettings::Optimization::OutofFOVCloseTickTimeMlt;
	Entry.FarOutFovInterval = TickTimeBase * DeveloperSettings::Optimization::OutofFOVFarTickTimeMlt;
	M_TickingComponentsNotSkeletal.Add(Entry);
}
