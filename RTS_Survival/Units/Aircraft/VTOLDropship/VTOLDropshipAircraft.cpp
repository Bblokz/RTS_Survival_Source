#include "RTS_Survival/Units/Aircraft/VTOLDropship/VTOLDropshipAircraft.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"

#include "Components/SkeletalMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/Pooling/AnimatedTextWidgetPoolManager/AnimatedTextWidgetPoolManager.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Units/Aircraft/AircraftAnimInstance/AircraftAnimInstance.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Units/Aircraft/VTOLDropship/VTOLDropshipDeliveryComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace VTOLDropshipAircraftConstants
{
	constexpr float ReachedLocationTolerance = 1.f;
	constexpr float MinVerticalMoveSpeed = 1.f;
	constexpr float MinVerticalAcceleration = 1.f;
	constexpr float MinVerticalDeceleration = 1.f;
	// Requested exact projection extent for payload placement near the dropship pad.
	constexpr float PayloadNavigationProjectionExtent = 2.f;
	// What a client is told of a run: the stage, and its duration in tenths of a second.
	constexpr int32 NetStageBytes = 2;
	constexpr float NetStageTenths = 10.f;
	// The message format only reads a second byte when the first one announces it.
	constexpr uint8 NetHasSeconds = 0x80;
}

AVTOLDropshipAircraft::AVTOLDropshipAircraft(const FObjectInitializer& ObjectInitializer)
	: AAircraftMaster(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;
}

void AVTOLDropshipAircraft::InitVTOLDropshipAircraft(
	const FTransform& StartTransform,
	const FTransform& LandingTransform,
	const float LandedDuration,
	const FUnitCost& DeliveryResources,
	const TArray<TSoftClassPtr<AActor>>& ActorsToSpawnWhenLanded,
	const float ActorSpawnOffsetRadius,
	UVTOLDropshipDeliveryComponent* OwningDeliveryComponent)
{
	ConfigureDeliveryPayload(
		LandedDuration,
		DeliveryResources,
		ActorsToSpawnWhenLanded,
		ActorSpawnOffsetRadius,
		OwningDeliveryComponent);
	StartDeliveryRun(StartTransform, LandingTransform);
}

void AVTOLDropshipAircraft::StartDeliveryRun(const FTransform& StartTransform, const FTransform& LandingTransform)
{
	M_StartTransform = StartTransform;
	M_LandingTransform = LandingTransform;
	bM_DestroyAfterAscent = false;
	bM_DeliveredPayloadThisRun = false;
	M_DropshipState = EVTOLDropshipAircraftState::Descending;
	SetActorTransform(M_StartTransform);
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
	ForceNeverSelectable();
	M_CurrentVerticalSpeed = 0.f;
	M_NetStageSeconds = GetEstimatedVerticalTravelTime(M_LandingTransform.GetLocation().Z, M_DescentMovementSettings);
	if (UAircraftAnimInstance* AnimInstance = GetVTOLDropshipAnimInstance())
	{
		AnimInstance->OnStartLanding(M_NetStageSeconds);
	}
}


void AVTOLDropshipAircraft::ConfigureDeliveryPayload(
	const float LandedDuration,
	const FUnitCost& DeliveryResources,
	const TArray<TSoftClassPtr<AActor>>& ActorsToSpawnWhenLanded,
	const float ActorSpawnOffsetRadius,
	UVTOLDropshipDeliveryComponent* OwningDeliveryComponent)
{
	M_LandedDuration = FMath::Max(0.f, LandedDuration);
	M_Payload.M_DeliveryResources = DeliveryResources;
	M_Payload.M_ActorsToSpawnWhenLanded = ActorsToSpawnWhenLanded;
	M_Payload.M_ActorSpawnSpacing = FMath::Max(0.f, ActorSpawnOffsetRadius);
	CachePayloadActorClasses();
	M_OwningDeliveryComponent = OwningDeliveryComponent;
	M_ReceivingPlayer = FRTSPlayers::GetOwningPlayerOfActor(
		IsValid(OwningDeliveryComponent) ? OwningDeliveryComponent->GetOwner() : nullptr);
}

void AVTOLDropshipAircraft::AbortDeliveryAndDestroyAfterAscent()
{
	bM_DestroyAfterAscent = true;
	if (M_DropshipState == EVTOLDropshipAircraftState::Cached)
	{
		Destroy();
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_LandedTimerHandle);
		ClearResourcePolishTimers();
	}
	StartVtoPrepOrAscent();
}

void AVTOLDropshipAircraft::DestroyCachedAircraft()
{
	Destroy();
}

void AVTOLDropshipAircraft::BeginPlay()
{
	Super::BeginPlay();
	ForceNeverSelectable();
}

void AVTOLDropshipAircraft::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_LandedTimerHandle);
		ClearResourcePolishTimers();
	}
	Super::EndPlay(EndPlayReason);
}

void AVTOLDropshipAircraft::Tick(const float DeltaSeconds)
{
	// Intentionally skip AAircraftMaster::Tick so regular Bezier/idle aircraft movement
	// can never move us off the pad.
	ASelectablePawnMaster::Tick(DeltaSeconds);
	// Destroyed by splash damage: the death component flies the wreck, the delivery run is over.
	if (not IsUnitAlive())
	{
		return;
	}
	ForceNeverSelectable();
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		// The host flies it; its stage only drives the looks and sounds here.
		return;
	}

	switch (M_DropshipState)
	{
	case EVTOLDropshipAircraftState::Descending:
		TickDescending(DeltaSeconds);
		break;
	case EVTOLDropshipAircraftState::Ascending:
		TickAscending(DeltaSeconds);
		break;
	default:
		break;
	}
}

void AVTOLDropshipAircraft::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	ForceNeverSelectable();
}

void AVTOLDropshipAircraft::OnRTSUnitSpawned(
	const bool bSetDisabled,
	const float TimeNotSelectable,
	const FVector MoveTo)
{
	SetActorHiddenInGame(bSetDisabled);
	SetActorEnableCollision(not bSetDisabled);
	ForceNeverSelectable();
}

void AVTOLDropshipAircraft::ExecuteMoveCommand(const FVector MoveToLocation)
{
	ForceNeverSelectable();
}

void AVTOLDropshipAircraft::TerminateMoveCommand()
{
	ForceNeverSelectable();
}

void AVTOLDropshipAircraft::ExecuteAttackCommand(AActor* TargetActor)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	ForceNeverSelectable();
}

void AVTOLDropshipAircraft::TerminateAttackCommand()
{
	ForceNeverSelectable();
}

void AVTOLDropshipAircraft::ExecuteReturnToBase()
{
	ForceNeverSelectable();
}

void AVTOLDropshipAircraft::TerminateReturnToBase()
{
	ForceNeverSelectable();
}

void AVTOLDropshipAircraft::ForceNeverSelectable() const
{
	USelectionComponent* DropshipSelectionComponent = GetSelectionComponent();
	if (not IsValid(DropshipSelectionComponent))
	{
		return;
	}
	DropshipSelectionComponent->SetCanBeSelected(false);
	if (DropshipSelectionComponent->GetIsSelected())
	{
		DropshipSelectionComponent->SetUnitDeselected();
	}
	DropshipSelectionComponent->HideDecals();
}

void AVTOLDropshipAircraft::TickDescending(const float DeltaSeconds)
{
	MoveVerticallyTowardTargetZ(DeltaSeconds, M_LandingTransform.GetLocation().Z, M_DescentMovementSettings);
	const float DistanceToLandingZ = FMath::Abs(GetActorLocation().Z - M_LandingTransform.GetLocation().Z);
	if (DistanceToLandingZ > VTOLDropshipAircraftConstants::ReachedLocationTolerance)
	{
		return;
	}
	OnTouchdown();
}

void AVTOLDropshipAircraft::TickAscending(const float DeltaSeconds)
{
	MoveVerticallyTowardTargetZ(DeltaSeconds, M_StartTransform.GetLocation().Z, M_AscentMovementSettings);
	const float DistanceToStartZ = FMath::Abs(GetActorLocation().Z - M_StartTransform.GetLocation().Z);
	if (DistanceToStartZ > VTOLDropshipAircraftConstants::ReachedLocationTolerance)
	{
		return;
	}
	OnAscentFinished();
}

void AVTOLDropshipAircraft::MoveVerticallyTowardTargetZ(
	const float DeltaSeconds,
	const float TargetZ,
	const FVTOLDropshipVerticalMovementSettings& MovementSettings)
{
	const FVector LandingLocation = M_LandingTransform.GetLocation();
	const float CurrentZ = GetActorLocation().Z;
	const float DistanceToTarget = FMath::Abs(TargetZ - CurrentZ);
	const float SafeDeceleration = GetSafeVerticalDeceleration(MovementSettings);
	const float StoppingDistance = FMath::Square(M_CurrentVerticalSpeed) / (2.f * SafeDeceleration);
	const float TargetSpeed = StoppingDistance >= DistanceToTarget
		? 0.f
		: GetSafeVerticalMoveSpeed(MovementSettings);
	const float SpeedChangeRate = TargetSpeed > M_CurrentVerticalSpeed
		? GetSafeVerticalAcceleration(MovementSettings)
		: SafeDeceleration;
	M_CurrentVerticalSpeed = FMath::FInterpConstantTo(M_CurrentVerticalSpeed, TargetSpeed, DeltaSeconds, SpeedChangeRate);
	const float NewZ = FMath::FInterpConstantTo(CurrentZ, TargetZ, DeltaSeconds, M_CurrentVerticalSpeed);
	SetActorLocation(FVector(LandingLocation.X, LandingLocation.Y, NewZ));
	SetActorRotation(M_LandingTransform.Rotator());
}

void AVTOLDropshipAircraft::OnTouchdown()
{
	SetActorTransform(M_LandingTransform);
	M_CurrentVerticalSpeed = 0.f;
	M_DropshipState = EVTOLDropshipAircraftState::Landed;
	if (UAircraftAnimInstance* AnimInstance = GetVTOLDropshipAnimInstance())
	{
		AnimInstance->OnLandingComplete();
	}
	if (not bM_DeliveredPayloadThisRun && not bM_DestroyAfterAscent)
	{
		DeliverResources();
		SpawnPayloadActors();
		bM_DeliveredPayloadThisRun = true;
	}

	if (bM_DestroyAfterAscent || M_LandedDuration <= 0.f)
	{
		OnLandedDurationFinished();
		return;
	}

	FTimerDelegate LandedTimerDelegate;
	TWeakObjectPtr<AVTOLDropshipAircraft> WeakDropshipAircraft(this);
	LandedTimerDelegate.BindLambda([WeakDropshipAircraft]()
	{
		if (not WeakDropshipAircraft.IsValid())
		{
			return;
		}
		WeakDropshipAircraft->OnLandedDurationFinished();
	});
	GetWorldTimerManager().SetTimer(M_LandedTimerHandle, LandedTimerDelegate, M_LandedDuration, false);
}

void AVTOLDropshipAircraft::OnLandedDurationFinished()
{
	StartVtoPrepOrAscent();
}

void AVTOLDropshipAircraft::StartVtoPrepOrAscent()
{
	const float SafeVtoPrepTime = FMath::Max(0.f, M_VtoPrepTime);
	if (SafeVtoPrepTime <= 0.f)
	{
		StartAscentAfterPrep();
		return;
	}

	M_DropshipState = EVTOLDropshipAircraftState::PreparingVto;
	M_NetStageSeconds = SafeVtoPrepTime;
	if (UAircraftAnimInstance* AnimInstance = GetVTOLDropshipAnimInstance())
	{
		AnimInstance->OnPrepareVto(SafeVtoPrepTime);
	}

	FTimerDelegate VtoPrepTimerDelegate;
	TWeakObjectPtr<AVTOLDropshipAircraft> WeakDropshipAircraft(this);
	VtoPrepTimerDelegate.BindLambda([WeakDropshipAircraft]()
	{
		if (not WeakDropshipAircraft.IsValid())
		{
			return;
		}
		WeakDropshipAircraft->StartAscentAfterPrep();
	});
	GetWorldTimerManager().SetTimer(M_LandedTimerHandle, VtoPrepTimerDelegate, SafeVtoPrepTime, false);
}

void AVTOLDropshipAircraft::StartAscentAfterPrep()
{
	M_CurrentVerticalSpeed = 0.f;
	M_DropshipState = EVTOLDropshipAircraftState::Ascending;
	ForceNeverSelectable();
	M_NetStageSeconds = GetEstimatedVerticalTravelTime(M_StartTransform.GetLocation().Z, M_AscentMovementSettings);
	if (UAircraftAnimInstance* AnimInstance = GetVTOLDropshipAnimInstance())
	{
		AnimInstance->OnVtoStart(M_NetStageSeconds);
	}
}

void AVTOLDropshipAircraft::OnAscentFinished()
{
	if (bM_DestroyAfterAscent)
	{
		Destroy();
		return;
	}

	CacheAtStartLocation();
	if (GetIsValidOwningDeliveryComponent())
	{
		M_OwningDeliveryComponent->OnDropshipAircraftRunCompleted(this);
	}
}

void AVTOLDropshipAircraft::CacheAtStartLocation()
{
	M_DropshipState = EVTOLDropshipAircraftState::Cached;
	SetActorTransform(M_StartTransform);
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
	ForceNeverSelectable();
}

void AVTOLDropshipAircraft::DeliverResources()
{
	if (M_Payload.M_DeliveryResources.IsEmpty())
	{
		return;
	}

	// The cargo is for the player whose building called the dropship in.
	const int32 ReceivingPlayer = FRTSPlayers::CommandOwner(M_ReceivingPlayer);
	if (not FRTSPlayerStates::HasPlayerState(this, ReceivingPlayer))
	{
		// An AI or neutral building has no resources to add to, and its delivery is nobody else's gain.
		return;
	}

	UPlayerResourceManager* PlayerResourceManager = FRTSPlayerStates::GetResourceManagerOfPlayer(this, ReceivingPlayer);
	if (not IsValid(PlayerResourceManager))
	{
		RTSFunctionLibrary::ReportError("PlayerResourceManager not valid for VTOL dropship delivery on " + GetName());
		return;
	}

	ShowDeliveredResources();
	const bool bAddedAllResources = PlayerResourceManager->RefundCosts(M_Payload.M_DeliveryResources);
	if (not bAddedAllResources)
	{
		RTSFunctionLibrary::ReportError(
			"VTOL dropship delivery could not fit all delivered resources into storage on " + GetName());
	}
}

void AVTOLDropshipAircraft::ShowDeliveredResources()
{
	int32 ResourcePolishIndex = 0;
	for (const TPair<ERTSResourceType, int32>& DeliveredResource : M_Payload.M_DeliveryResources.ResourceCosts)
	{
		if (DeliveredResource.Value <= 0)
		{
			continue;
		}

		FTimerHandle ResourcePolishTimerHandle;
		const float PolishDelay = FMath::Max(0.f, M_ResourceDeliveryPolishSettings.DelayBetweenResourcePolish) * ResourcePolishIndex;
		TWeakObjectPtr<AVTOLDropshipAircraft> WeakDropshipAircraft(this);
		FTimerDelegate ResourcePolishTimerDelegate;
		ResourcePolishTimerDelegate.BindLambda(
			[WeakDropshipAircraft, ResourceType = DeliveredResource.Key, ResourceAmount = DeliveredResource.Value]()
		{
			if (not WeakDropshipAircraft.IsValid())
			{
				return;
			}
			WeakDropshipAircraft->ShowDeliveredResourcePolish(ResourceType, ResourceAmount);
		});
		if (PolishDelay <= 0.f)
		{
			ResourcePolishTimerDelegate.ExecuteIfBound();
		}
		else
		{
			GetWorldTimerManager().SetTimer(ResourcePolishTimerHandle, ResourcePolishTimerDelegate, PolishDelay, false);
			M_ResourcePolishTimerHandles.Add(ResourcePolishTimerHandle);
		}
		++ResourcePolishIndex;
	}
}

int32 AVTOLDropshipAircraft::NetCopy_ReadFlightMode(const TArrayView<uint8> Out) const
{
	using namespace VTOLDropshipAircraftConstants;
	if (Out.Num() < NetStageBytes || M_DropshipState == EVTOLDropshipAircraftState::Uninitialised)
	{
		return 0;
	}
	// Waiting out of sight looks like the climb that led there.
	const bool bIsCached = M_DropshipState == EVTOLDropshipAircraftState::Cached;
	NetCopy_PackStage(bIsCached ? EVTOLDropshipAircraftState::Ascending : M_DropshipState, M_NetStageSeconds, Out);
	return NetStageBytes;
}

void AVTOLDropshipAircraft::NetCopy_PackStage(const EVTOLDropshipAircraftState Stage, const float Seconds,
                                              const TArrayView<uint8> Out)
{
	using namespace VTOLDropshipAircraftConstants;
	Out[0] = static_cast<uint8>(Stage) | NetHasSeconds;
	Out[1] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(Seconds * NetStageTenths), 0, int32(MAX_uint8)));
}

void AVTOLDropshipAircraft::NetCopy_ApplyFlightMode(const TConstArrayView<uint8> Data)
{
	using namespace VTOLDropshipAircraftConstants;
	UAircraftAnimInstance* const AnimInstance = GetVTOLDropshipAnimInstance();
	if (Data.Num() != NetStageBytes || not IsUnitAlive() || not IsValid(AnimInstance))
	{
		return;
	}
	const EVTOLDropshipAircraftState Stage = static_cast<EVTOLDropshipAircraftState>(Data[0] & ~NetHasSeconds);
	if (Stage == M_DropshipState)
	{
		return;
	}
	const bool bSawItLand = M_DropshipState == EVTOLDropshipAircraftState::Descending;
	const bool bIsFirstStage = M_DropshipState == EVTOLDropshipAircraftState::Uninitialised;
	M_DropshipState = Stage;
	M_NetStageSeconds = Data[1] / NetStageTenths;
	switch (Stage)
	{
	case EVTOLDropshipAircraftState::Descending:
		AnimInstance->OnStartLanding(M_NetStageSeconds);
		break;
	case EVTOLDropshipAircraftState::Landed:
		AnimInstance->OnLandingComplete();
		if (bSawItLand)
		{
			NetCopy_ShowDelivery();
		}
		break;
	case EVTOLDropshipAircraftState::PreparingVto:
		AnimInstance->OnPrepareVto(M_NetStageSeconds);
		break;
	case EVTOLDropshipAircraftState::Ascending:
		// One that a joining guest hears of first is most likely waiting out of sight, not taking off.
		if (not bIsFirstStage)
		{
			AnimInstance->OnVtoStart(M_NetStageSeconds);
		}
		break;
	default:
		break;
	}
}

void AVTOLDropshipAircraft::NetCopy_ShowDelivery()
{
	const FUnitCost* const Delivery =
		UVTOLDropshipDeliveryComponent::NetCopy_FindDeliveryAt(*GetWorld(), GetActorLocation());
	if (Delivery == nullptr)
	{
		return;
	}
	M_Payload.M_DeliveryResources = *Delivery;
	ShowDeliveredResources();
	FRTSNetCues::ProofSome(this, TEXT("dropship_delivery"));
}

void AVTOLDropshipAircraft::CachePayloadActorClasses()
{
	M_Payload.M_LoadedActorsToSpawnWhenLanded.Reset();
	for (const TSoftClassPtr<AActor>& ActorClassSoftPtr : M_Payload.M_ActorsToSpawnWhenLanded)
	{
		TSubclassOf<AActor> LoadedActorClass;
		if (not TryLoadPayloadActorClass(ActorClassSoftPtr, LoadedActorClass))
		{
			continue;
		}
		M_Payload.M_LoadedActorsToSpawnWhenLanded.Add(LoadedActorClass);
	}
}

bool AVTOLDropshipAircraft::TryLoadPayloadActorClass(
	const TSoftClassPtr<AActor>& ActorClassSoftPtr,
	TSubclassOf<AActor>& OutActorClass) const
{
	OutActorClass = nullptr;
	if (ActorClassSoftPtr.IsNull())
	{
		RTSFunctionLibrary::ReportError("Null payload actor class on VTOL dropship: " + GetName());
		return false;
	}

	UClass* LoadedActorClass = ActorClassSoftPtr.LoadSynchronous();
	if (not IsValid(LoadedActorClass))
	{
		RTSFunctionLibrary::ReportError("Invalid payload actor class on VTOL dropship: " + GetName());
		return false;
	}

	OutActorClass = LoadedActorClass;
	return true;
}

void AVTOLDropshipAircraft::SpawnPayloadActors() const
{
	const int32 ActorAmount = M_Payload.M_LoadedActorsToSpawnWhenLanded.Num();
	for (int32 ActorIndex = 0; ActorIndex < ActorAmount; ++ActorIndex)
	{
		FVector SpawnLocation = FVector::ZeroVector;
		if (not TryGetPayloadSpawnLocation(ActorIndex, ActorAmount, SpawnLocation))
		{
			continue;
		}

		FTransform SpawnTransform = M_LandingTransform;
		SpawnTransform.SetLocation(SpawnLocation);
		SpawnPayloadActor(M_Payload.M_LoadedActorsToSpawnWhenLanded[ActorIndex], SpawnTransform);
	}
}

void AVTOLDropshipAircraft::SpawnPayloadActor(TSubclassOf<AActor> ActorClass, const FTransform& SpawnTransform) const
{
	if (not IsValid(ActorClass.Get()))
	{
		RTSFunctionLibrary::ReportError("Invalid loaded VTOL dropship payload class on " + GetName());
		return;
	}

	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	AActor* SpawnedActor = World->SpawnActor<AActor>(ActorClass, SpawnTransform, SpawnParameters);
	if (not IsValid(SpawnedActor))
	{
		RTSFunctionLibrary::ReportError("Failed to spawn VTOL dropship payload actor on " + GetName());
	}
}

bool AVTOLDropshipAircraft::TryGetPayloadSpawnLocation(
	const int32 ActorIndex,
	const int32 ActorAmount,
	FVector& OutSpawnLocation) const
{
	FVector DesiredLocation = M_LandingTransform.GetLocation();
	if (ActorAmount > 1 && M_Payload.M_ActorSpawnSpacing > 0.f)
	{
		const float AngleRadians = (TWO_PI / static_cast<float>(ActorAmount)) * static_cast<float>(ActorIndex);
		const float RingRadius = GetPayloadRingRadius(ActorAmount);
		DesiredLocation += FVector(
			FMath::Cos(AngleRadians) * RingRadius,
			FMath::Sin(AngleRadians) * RingRadius,
			0.f);
	}

	if (not TryProjectPayloadLocationToNavigation(DesiredLocation, OutSpawnLocation))
	{
		RTSFunctionLibrary::ReportError("Failed to project VTOL dropship payload spawn to navigation on " + GetName());
		return false;
	}

	return true;
}

float AVTOLDropshipAircraft::GetPayloadRingRadius(const int32 ActorAmount) const
{
	if (ActorAmount <= 2)
	{
		return M_Payload.M_ActorSpawnSpacing / 2.f;
	}

	const float HalfAngleBetweenActors = PI / static_cast<float>(ActorAmount);
	return M_Payload.M_ActorSpawnSpacing / (2.f * FMath::Sin(HalfAngleBetweenActors));
}

void AVTOLDropshipAircraft::ShowDeliveredResourcePolish(const ERTSResourceType ResourceType, const int32 ResourceAmount)
{
	FRTSVerticalSingleResourceTextSettings ResourceTextSettings;
	ResourceTextSettings.ResourceType = ResourceType;
	ResourceTextSettings.AddOrSubtractAmount = ResourceAmount;

	if (IsValid(M_ResourceDeliveryPolishSettings.DeliveredResourceSound))
	{
		UGameplayStatics::PlaySoundAtLocation(
			this,
			M_ResourceDeliveryPolishSettings.DeliveredResourceSound,
			GetActorLocation(),
			1.f,
			1.f,
			0.f,
			M_ResourceDeliveryPolishSettings.DeliveredResourceSoundAttenuation,
			M_ResourceDeliveryPolishSettings.DeliveredResourceSoundConcurrency);
	}

	UAnimatedTextWidgetPoolManager* AnimatedTextManager = FRTS_Statics::GetVerticalAnimatedTextWidgetPoolManager(this);
	if (not IsValid(AnimatedTextManager))
	{
		RTSFunctionLibrary::ReportError("AnimatedTextManager not valid for VTOL dropship delivery on " + GetName());
		return;
	}

	(void)AnimatedTextManager->ShowSingleAnimatedResourceText(
		ResourceTextSettings,
		GetActorLocation() + M_ResourceDeliveryPolishSettings.VerticalTextOffset,
		M_ResourceDeliveryPolishSettings.bAutoWrap,
		M_ResourceDeliveryPolishSettings.WrapAt,
		M_ResourceDeliveryPolishSettings.Justification,
		M_ResourceDeliveryPolishSettings.VerticalTextSettings);
}

void AVTOLDropshipAircraft::ClearResourcePolishTimers()
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		M_ResourcePolishTimerHandles.Reset();
		return;
	}

	for (FTimerHandle& ResourcePolishTimerHandle : M_ResourcePolishTimerHandles)
	{
		World->GetTimerManager().ClearTimer(ResourcePolishTimerHandle);
	}
	M_ResourcePolishTimerHandles.Reset();
}

float AVTOLDropshipAircraft::GetEstimatedVerticalTravelTime(
	const float TargetZ,
	const FVTOLDropshipVerticalMovementSettings& MovementSettings) const
{
	const float DistanceToTarget = FMath::Abs(TargetZ - GetActorLocation().Z);
	return DistanceToTarget / GetSafeVerticalMoveSpeed(MovementSettings);
}

UAircraftAnimInstance* AVTOLDropshipAircraft::GetVTOLDropshipAnimInstance() const
{
	USkeletalMeshComponent* AircraftMesh = FindComponentByClass<USkeletalMeshComponent>();
	if (not IsValid(AircraftMesh))
	{
		return nullptr;
	}
	return Cast<UAircraftAnimInstance>(AircraftMesh->GetAnimInstance());
}

float AVTOLDropshipAircraft::GetSafeVerticalMoveSpeed(const FVTOLDropshipVerticalMovementSettings& MovementSettings) const
{
	return FMath::Max(MovementSettings.MaxSpeed, VTOLDropshipAircraftConstants::MinVerticalMoveSpeed);
}

float AVTOLDropshipAircraft::GetSafeVerticalAcceleration(const FVTOLDropshipVerticalMovementSettings& MovementSettings) const
{
	return FMath::Max(MovementSettings.Acceleration, VTOLDropshipAircraftConstants::MinVerticalAcceleration);
}

float AVTOLDropshipAircraft::GetSafeVerticalDeceleration(const FVTOLDropshipVerticalMovementSettings& MovementSettings) const
{
	return FMath::Max(MovementSettings.Deceleration, VTOLDropshipAircraftConstants::MinVerticalDeceleration);
}

bool AVTOLDropshipAircraft::TryProjectPayloadLocationToNavigation(
	const FVector& DesiredLocation,
	FVector& OutProjectedLocation) const
{
	bool bWasSuccessful = false;
	const FVector ProjectionExtent(VTOLDropshipAircraftConstants::PayloadNavigationProjectionExtent);
	OutProjectedLocation = URTSBlueprintFunctionLibrary::RTSProjectLocationToNavigation(
		this,
		DesiredLocation,
		ProjectionExtent,
		bWasSuccessful);
	return bWasSuccessful;
}

bool AVTOLDropshipAircraft::GetIsValidOwningDeliveryComponent() const
{
	if (M_OwningDeliveryComponent.IsValid())
	{
		return true;
	}
	return false;
}
