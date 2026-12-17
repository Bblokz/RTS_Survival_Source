// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/RTSComponents/AOEBehaviourComponent/AOEBehaviourComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "Async/Async.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalIcons/AnimatedIconWidgetPoolManager.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/Pooling/AnimatedTextWidgetPoolManager/AnimatedTextWidgetPoolManager.h"

UAOEBehaviourComponent::UAOEBehaviourComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	AOEBehaviourSettings.IntervalSeconds = AOEBehaviourComponentConstants::DefaultIntervalSeconds;
	AOEBehaviourSettings.Radius = AOEBehaviourComponentConstants::DefaultRadius;
	AOEBehaviourSettings.TextSettings.TextOffset =
		FVector(0.f, 0.f, AOEBehaviourComponentConstants::DefaultTextOffsetZ);
	AOEBehaviourSettings.TextSettings.InWrapAt = AOEBehaviourComponentConstants::DefaultWrapAt;
}

void UAOEBehaviourComponent::SetAOEEnabled(const bool bEnabled)
{
	bM_AOEEnabled = bEnabled;

	if (not bM_AOEEnabled)
	{
		UWorld* World = GetWorld();
		if (not IsValid(World))
		{
			return;
		}

		World->GetTimerManager().ClearTimer(M_AOEIntervalTimerHandle);
		return;
	}

	BeginPlay_StartAoeTimer();
}

void UAOEBehaviourComponent::BeginPlay()
{
	Super::BeginPlay();

	AActor* Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return;
	}

	M_RTSComponent = Owner->FindComponentByClass<URTSComponent>();
	(void)GetIsValidRTSComponent();

	BeginPlay_SetupAnimatedFeedbackWidgetPoolManager();
	BeginPlay_StartAoeTimer();
}

void UAOEBehaviourComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (const TWeakObjectPtr<UBehaviourComp>& BehaviourComponent : M_TrackedBehaviourComponents)
	{
		if (not BehaviourComponent.IsValid())
		{
			continue;
		}

		RemoveBehavioursFromTarget(*BehaviourComponent.Get());
	}

	M_TrackedBehaviourComponents.Empty();

	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		Super::EndPlay(EndPlayReason);
		return;
	}

	World->GetTimerManager().ClearTimer(M_AOEIntervalTimerHandle);

	Super::EndPlay(EndPlayReason);
}

void UAOEBehaviourComponent::OnTickComponentsInRange(const TArray<UBehaviourComp*>& BehaviourComponentsInRange)
{
	if (AOEBehaviourSettings.ApplyStrategy != EInAOEBehaviourApplyStrategy::ApplyEveryTick)
	{
		return;
	}
	for (auto* BehaviourComponent : BehaviourComponentsInRange)
	{
		if (not IsValid(BehaviourComponent))
		{
			continue;
		}
		ApplyBehavioursToTarget(*BehaviourComponent);
	}
}

void UAOEBehaviourComponent::OnNewlyEnteredRadius(const TArray<UBehaviourComp*>& NewlyAffected)
{
	static_cast<void>(NewlyAffected);
}

void UAOEBehaviourComponent::OnLeftRadius(const TArray<UBehaviourComp*>& NoLongerAffected)
{
	static_cast<void>(NoLongerAffected);
}

bool UAOEBehaviourComponent::IsValidTarget(AActor* ValidActor) const
{
	static_cast<void>(ValidActor);
	return true;
}

float UAOEBehaviourComponent::GetAOERadius() const
{
	return AOEBehaviourSettings.Radius;
}

const FAOEBehaviourSettings& UAOEBehaviourComponent::GetAoeBehaviourSettings() const
{
	return AOEBehaviourSettings;
}

void UAOEBehaviourComponent::BeginPlay_SetupAnimatedFeedbackWidgetPoolManager()
{
	if (AOEBehaviourSettings.IconSettings.bUseIcons)
	{
		if (AOEBehaviourSettings.IconSettings.IconType == ERTSVerticalAnimatedIcon::None)
		{
			return;
		}

		M_AnimatedIconWidgetPoolManager = FRTS_Statics::GetVerticalAnimatedIconWidgetPoolManager(this);
		if (not GetIsValidAnimatedIconWidgetPoolManager())
		{
			AOEBehaviourSettings.IconSettings.bUseIcons = false;
			AOEBehaviourSettings.TextSettings.bUseText = false;
		}
		return;
	}

	if (not AOEBehaviourSettings.TextSettings.bUseText)
	{
		return;
	}

	M_AnimatedTextWidgetPoolManager = FRTS_Statics::GetVerticalAnimatedTextWidgetPoolManager(this);
	if (not GetIsValidAnimatedTextWidgetPoolManager())
	{
		AOEBehaviourSettings.TextSettings.bUseText = false;
	}
}

void UAOEBehaviourComponent::BeginPlay_StartAoeTimer()
{
	// A client applies no area behaviours by itself: the host decides who is buffed.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (not bM_AOEEnabled)
	{
		return;
	}

	if (not GetIsValidSettings())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}

	World->GetTimerManager().SetTimer(
		M_AOEIntervalTimerHandle,
		this,
		&UAOEBehaviourComponent::HandleApplyTick,
		AOEBehaviourSettings.IntervalSeconds,
		true);
}

void UAOEBehaviourComponent::HandleApplyTick()
{
	if (not GetIsValidSettings())
	{
		return;
	}

	AActor* Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return;
	}

	const FVector Epicenter = Owner->GetActorLocation();
	StartAsyncSphereSweep(Owner, Epicenter, AOEBehaviourSettings.Radius);
}

void UAOEBehaviourComponent::StartAsyncSphereSweep(
	AActor* InstigatorActor,
	const FVector& Epicenter,
	const float Radius)
{
	if (Radius <= 0.f || Radius < AOEBehaviourComponentConstants::MinimumSweepRadius)
	{
		return;
	}

	if (not IsValid(InstigatorActor))
	{
		return;
	}

	UWorld* World = InstigatorActor->GetWorld();
	if (not IsValid(World))
	{
		return;
	}

	const ETriggerOverlapLogic OverlapLogic = GetOverlapLogicForOwner();
	const FCollisionObjectQueryParams ObjectQueryParams = BuildObjectQueryParams(OverlapLogic);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(RTS_AOE_Behaviour_SphereSweep), false, InstigatorActor);
	QueryParams.AddIgnoredActor(InstigatorActor);

	const FCollisionShape SphereShape = FCollisionShape::MakeSphere(Radius);
	const TWeakObjectPtr<UAOEBehaviourComponent> WeakThis(this);

	FTraceDelegate TraceDelegate;
	TraceDelegate.BindLambda(
		[WeakThis](const FTraceHandle& /*TraceHandle*/, FTraceDatum& TraceDatum)
		{
			TArray<FHitResult> HitResults = MoveTemp(TraceDatum.OutHits);
			AsyncTask(
				ENamedThreads::GameThread,
				[WeakThis, HitResults = MoveTemp(HitResults)]() mutable
				{
					if (not WeakThis.IsValid())
					{
						return;
					}

					WeakThis->HandleSweepComplete(MoveTemp(HitResults));
				});
		});

	World->AsyncSweepByObjectType(
		EAsyncTraceType::Multi,
		Epicenter,
		Epicenter,
		FQuat::Identity,
		ObjectQueryParams,
		SphereShape,
		QueryParams,
		&TraceDelegate,
		/*UserData*/ 0u);
}

FCollisionObjectQueryParams UAOEBehaviourComponent::BuildObjectQueryParams(
	const ETriggerOverlapLogic OverlapLogic)
{
	FCollisionObjectQueryParams ObjectQueryParams;
	if (OverlapLogic == ETriggerOverlapLogic::OverlapEnemy || OverlapLogic == ETriggerOverlapLogic::OverlapBoth)
	{
		ObjectQueryParams.AddObjectTypesToQuery(COLLISION_OBJ_ENEMY);
	}

	if (OverlapLogic == ETriggerOverlapLogic::OverlapPlayer || OverlapLogic == ETriggerOverlapLogic::OverlapBoth)
	{
		ObjectQueryParams.AddObjectTypesToQuery(COLLISION_OBJ_PLAYER);
	}

	if (AOEBehaviourSettings.bAddDestructiblesToOverlap)
	{
		ObjectQueryParams.AddObjectTypesToQuery(ECC_Destructible);
	}

	return ObjectQueryParams;
}


void UAOEBehaviourComponent::FilterUniqueActorsInPlace(TArray<FHitResult>& InOutHitResults)
{
	TSet<TWeakObjectPtr<const AActor>> SeenActors;
	TArray<FHitResult> UniqueResults;
	UniqueResults.Reserve(InOutHitResults.Num());

	for (const FHitResult& HitResult : InOutHitResults)
	{
		const AActor* const HitActor = HitResult.GetActor();
		if (not IsValid(HitActor))
		{
			continue;
		}

		const TWeakObjectPtr<const AActor> WeakHitActor(HitActor);
		if (SeenActors.Contains(WeakHitActor))
		{
			continue;
		}

		SeenActors.Add(WeakHitActor);
		UniqueResults.Add(HitResult);
	}

	InOutHitResults = MoveTemp(UniqueResults);
}

void UAOEBehaviourComponent::HandleSweepComplete(TArray<FHitResult>&& HitResults)
{
	FilterUniqueActorsInPlace(HitResults);

	TSet<TWeakObjectPtr<UBehaviourComp>> CurrentTargets;
	CurrentTargets.Reserve(HitResults.Num());

	TArray<UBehaviourComp*> BehaviourComponentsInRange;
	BehaviourComponentsInRange.Reserve(HitResults.Num());

	for (const FHitResult& Hit : HitResults)
	{
		AActor* const HitActor = Hit.GetActor();
		if (not IsValid(HitActor))
		{
			continue;
		}

		if (not GetIsHitInSearchedRelation(Hit) || not IsValidTarget(HitActor))
		{
			continue;
		}

		UBehaviourComp* const BehaviourComponent = TryGetBehaviourCompForHitActor(HitActor);
		if (not IsValid(BehaviourComponent))
		{
			continue;
		}

		CurrentTargets.Add(BehaviourComponent);
		BehaviourComponentsInRange.Add(BehaviourComponent);
	}

	TArray<UBehaviourComp*> AddedTargets;
	TArray<UBehaviourComp*> RemovedTargets;
	UpdateTrackedComponents(CurrentTargets, AddedTargets, RemovedTargets);

	if (AOEBehaviourSettings.ApplyStrategy == EInAOEBehaviourApplyStrategy::ApplyOnlyOnEnter)
	{
		ApplyBehavioursToAddedTargets(AddedTargets);
	}

	RemoveBehavioursFromRemovedTargets(RemovedTargets);

	OnNewlyEnteredRadius(AddedTargets);
	OnLeftRadius(RemovedTargets);
	OnTickComponentsInRange(BehaviourComponentsInRange);
	ApplyAnimatedFeedbackForTargets(BehaviourComponentsInRange);

	M_TrackedBehaviourComponents = MoveTemp(CurrentTargets);
}

void UAOEBehaviourComponent::ApplyBehavioursToTarget(UBehaviourComp& BehaviourComponent) const
{
	for (const TSubclassOf<UBehaviour>& BehaviourClass : AOEBehaviourSettings.BehaviourTypes)
	{
		if (not BehaviourClass)
		{
			continue;
		}

		BehaviourComponent.AddBehaviour(BehaviourClass);
	}
}

void UAOEBehaviourComponent::RemoveBehavioursFromTarget(UBehaviourComp& BehaviourComponent) const
{
	for (const TSubclassOf<UBehaviour>& BehaviourClass : AOEBehaviourSettings.BehaviourTypes)
	{
		if (not BehaviourClass)
		{
			continue;
		}

		BehaviourComponent.RemoveBehaviour(BehaviourClass);
	}
}

void UAOEBehaviourComponent::UpdateTrackedComponents(
	const TSet<TWeakObjectPtr<UBehaviourComp>>& CurrentTargets,
	TArray<UBehaviourComp*>& OutAddedTargets,
	TArray<UBehaviourComp*>& OutRemovedTargets)
{
	for (const TWeakObjectPtr<UBehaviourComp>& BehaviourComponent : CurrentTargets)
	{
		if (not BehaviourComponent.IsValid())
		{
			continue;
		}

		if (not M_TrackedBehaviourComponents.Contains(BehaviourComponent))
		{
			OutAddedTargets.Add(BehaviourComponent.Get());
		}
	}

	for (const TWeakObjectPtr<UBehaviourComp>& BehaviourComponent : M_TrackedBehaviourComponents)
	{
		if (not BehaviourComponent.IsValid())
		{
			continue;
		}

		if (not CurrentTargets.Contains(BehaviourComponent))
		{
			OutRemovedTargets.Add(BehaviourComponent.Get());
		}
	}
}

void UAOEBehaviourComponent::ApplyAnimatedFeedbackForTargets(
	const TArray<UBehaviourComp*>& BehaviourComponentsInRange) const
{
	if (AOEBehaviourSettings.IconSettings.bUseIcons)
	{
		ApplyIconsForTargets(BehaviourComponentsInRange);
		return;
	}

	ApplyTextForTargets(BehaviourComponentsInRange);
}

void UAOEBehaviourComponent::ApplyTextForTargets(const TArray<UBehaviourComp*>& BehaviourComponentsInRange) const
{
	if (not AOEBehaviourSettings.TextSettings.bUseText)
	{
		return;
	}

	if (not GetIsValidAnimatedTextWidgetPoolManager())
	{
		return;
	}

	for (UBehaviourComp* BehaviourComponent : BehaviourComponentsInRange)
	{
		if (not IsValid(BehaviourComponent))
		{
			continue;
		}

		AActor* TargetActor = BehaviourComponent->GetOwner();
		if (not IsValid(TargetActor))
		{
			continue;
		}

		M_AnimatedTextWidgetPoolManager->ShowAnimatedTextAttachedToActor(
			AOEBehaviourSettings.TextSettings.TextOnSubjects,
			TargetActor,
			AOEBehaviourSettings.TextSettings.TextOffset,
			AOEBehaviourSettings.TextSettings.bAutoWrap,
			AOEBehaviourSettings.TextSettings.InWrapAt,
			AOEBehaviourSettings.TextSettings.InJustification,
			AOEBehaviourSettings.TextSettings.InSettings);
	}
}

void UAOEBehaviourComponent::ApplyIconsForTargets(
	const TArray<UBehaviourComp*>& BehaviourComponentsInRange) const
{
	const FBehaviourIconSettings& IconSettings = AOEBehaviourSettings.IconSettings;
	if (IconSettings.IconType == ERTSVerticalAnimatedIcon::None)
	{
		return;
	}

	if (not GetIsValidAnimatedIconWidgetPoolManager())
	{
		return;
	}

	for (UBehaviourComp* BehaviourComponent : BehaviourComponentsInRange)
	{
		ApplyIconForTarget(BehaviourComponent);
	}
}

void UAOEBehaviourComponent::ApplyIconForTarget(UBehaviourComp* BehaviourComponent) const
{
	if (not IsValid(BehaviourComponent))
	{
		return;
	}

	AActor* TargetActor = BehaviourComponent->GetOwner();
	if (not IsValid(TargetActor))
	{
		return;
	}

	const FBehaviourIconSettings& IconSettings = AOEBehaviourSettings.IconSettings;
	if (IconSettings.bOverrideAnimationSettings)
	{
		M_AnimatedIconWidgetPoolManager->ShowAnimatedIconAttachedToActorWithSettings(
			IconSettings.IconType,
			TargetActor,
			IconSettings.LocalOffset,
			IconSettings.AnimationSettings);
		return;
	}

	M_AnimatedIconWidgetPoolManager->ShowAnimatedIconAttachedToActor(
		IconSettings.IconType,
		TargetActor,
		IconSettings.LocalOffset);
}

bool UAOEBehaviourComponent::GetIsValidRTSComponent() const
{
	if (not IsValid(M_RTSComponent))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
			this,
			"M_RTSComponent",
			"GetIsValidRTSComponent",
			this);
		return false;
	}

	return true;
}

bool UAOEBehaviourComponent::GetIsValidAnimatedTextWidgetPoolManager() const
{
	if (not M_AnimatedTextWidgetPoolManager.IsValid())
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
			this,
			"M_AnimatedTextWidgetPoolManager",
			"GetIsValidAnimatedTextWidgetPoolManager",
			this);
		return false;
	}

	return true;
}

bool UAOEBehaviourComponent::GetIsValidAnimatedIconWidgetPoolManager() const
{
	if (not M_AnimatedIconWidgetPoolManager.IsValid())
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
			this,
			"M_AnimatedIconWidgetPoolManager",
			"GetIsValidAnimatedIconWidgetPoolManager",
			this);
		return false;
	}

	return true;
}

bool UAOEBehaviourComponent::GetIsValidSettings() const
{
	if (AOEBehaviourSettings.IntervalSeconds <= 0.f)
	{
		RTSFunctionLibrary::ReportError(TEXT("AOEBehaviourComponent: IntervalSeconds must be > 0."));
		return false;
	}

	if (AOEBehaviourSettings.Radius <= 0.f)
	{
		RTSFunctionLibrary::ReportError(TEXT("AOEBehaviourComponent: Radius must be > 0."));
		return false;
	}

	if (AOEBehaviourSettings.Radius < AOEBehaviourComponentConstants::MinimumSweepRadius)
	{
		RTSFunctionLibrary::ReportError(TEXT("AOEBehaviourComponent: Radius is below minimum async sweep size."));
		return false;
	}

	if (AOEBehaviourSettings.BehaviourTypes.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(TEXT("AOEBehaviourComponent: BehaviourTypes must have at least one entry."));
		return false;
	}

	return true;
}

ETriggerOverlapLogic UAOEBehaviourComponent::GetOverlapLogicForOwner() const
{
	if (not GetIsValidRTSComponent())
	{
		return ETriggerOverlapLogic::OverlapEnemy;
	}
	if (AOEBehaviourSettings.bSearchForBothAlliesAndEnemies)
	{
		return ETriggerOverlapLogic::OverlapBoth;
	}
	const int32 OwningPlayer = M_RTSComponent->GetOwningPlayer();
	if (AOEBehaviourSettings.bSearchForEnemies)
	{
		// search for enemies.
		return FRTSPlayerCollision::GetOverlapLogicForHostilesOf(OwningPlayer);
	}
	//  search for allies.
	return FRTSPlayerCollision::GetOverlapLogicForAlliesOf(OwningPlayer);
}

bool UAOEBehaviourComponent::GetIsHitInSearchedRelation(const FHitResult& Hit) const
{
	if (AOEBehaviourSettings.bSearchForBothAlliesAndEnemies || not IsValid(M_RTSComponent))
	{
		return true;
	}
	const UPrimitiveComponent* HitComponent = Hit.GetComponent();
	// Destructibles are only swept when the settings ask for them and belong to no side.
	if (IsValid(HitComponent) && HitComponent->GetCollisionObjectType() == ECC_Destructible)
	{
		return true;
	}
	const int32 OwningPlayer = M_RTSComponent->GetOwningPlayer();
	if (AOEBehaviourSettings.bSearchForEnemies)
	{
		return FRTSPlayerCollision::IsHitDamageableByPlayer(Hit.GetActor(), HitComponent, OwningPlayer);
	}
	return FRTSPlayerCollision::IsHitAlliedToPlayer(Hit.GetActor(), HitComponent, OwningPlayer);
}

UBehaviourComp* UAOEBehaviourComponent::GetBehaviourCompOfSquadController(AActor* ValidHitActor) const
{
	const ASquadUnit* SquadUnit = Cast<ASquadUnit>(ValidHitActor);
	if( not IsValid(SquadUnit))
	{
		return nullptr;
	}
	const ASquadController* SquadController = SquadUnit->GetSquadControllerChecked();
	if(not SquadController)
	{
		return nullptr;
	}
	return SquadController->GetBehaviourComponentOfSquad();
}

UBehaviourComp* UAOEBehaviourComponent::TryGetBehaviourCompForHitActor(AActor* HitActor) const
{
	if (not IsValid(HitActor))
	{
		return nullptr;
	}

	UBehaviourComp* BehaviourComponent = HitActor->FindComponentByClass<UBehaviourComp>();
	if (IsValid(BehaviourComponent))
	{
		return BehaviourComponent;
	}

	if (not AOEBehaviourSettings.bAffectSquadControllers)
	{
		return nullptr;
	}

	return GetBehaviourCompOfSquadController(HitActor);
}

void UAOEBehaviourComponent::ApplyBehavioursToAddedTargets(const TArray<UBehaviourComp*>& AddedTargets) const
{
	for (UBehaviourComp* BehaviourComponent : AddedTargets)
	{
		if (not IsValid(BehaviourComponent))
		{
			continue;
		}

		ApplyBehavioursToTarget(*BehaviourComponent);
	}
}

void UAOEBehaviourComponent::RemoveBehavioursFromRemovedTargets(const TArray<UBehaviourComp*>& RemovedTargets) const
{
	for (UBehaviourComp* BehaviourComponent : RemovedTargets)
	{
		if (not IsValid(BehaviourComponent))
		{
			continue;
		}

		RemoveBehavioursFromTarget(*BehaviourComponent);
	}
}
