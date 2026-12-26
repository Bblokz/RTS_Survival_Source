// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawPathHeightSubsystem.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Navigation/PathFollowingComponent.h"
#include "RTS_Survival/Units/Tanks/VehicleAI/VehicleAIController.h"
#include "UObject/UObjectIterator.h"

DEFINE_LOG_CATEGORY_STATIC(LogWarsawPathHeight, Log, All);

namespace WarsawPathHeight
{
	// Also matches copies of the map made for tests.
	const TCHAR* const MapNamePrefix = TEXT("Ger_Warschau");

	// The defaults of UPathFollowingComponent.
	constexpr float EngineRadiusMultiplier = 1.1f;
	constexpr float EngineHalfHeightMultiplier = 1.05f;

	// The worst corner on the map has its path point 23 cm above the ground (Saved/Warsaw/terrain/r4/nav_corners.txt).
	float ToleranceCm = 25.f;

	void OnToleranceChanged(IConsoleVariable*)
	{
		for (TObjectIterator<UWarsawPathHeightSubsystem> It; It; ++It)
		{
			if (IsValid(*It) && It->GetWorld() != nullptr)
			{
				It->ApplyToAllVehicles();
			}
		}
	}

	FAutoConsoleVariableRef CVarTolerance(
		TEXT("rts.Warsaw.PathPointHeightToleranceCm"), ToleranceCm,
		TEXT("Ger_Warschau: how much higher than the engine allows a path point may lie above a vehicle and still count as reached. 0 = engine default."),
		FConsoleVariableDelegate::CreateStatic(&OnToleranceChanged));

	/** The vehicle blueprints may set their own radius multiplier; the engine's setter writes both values at once. */
	float GetRadiusMultiplier(const UPathFollowingComponent& PathFollowing)
	{
		const FFloatProperty* const Property = FindFProperty<FFloatProperty>(
			PathFollowing.GetClass(), TEXT("DestinationVehicleRadiusMultiplier"));
		return Property != nullptr ? Property->GetPropertyValue_InContainer(&PathFollowing) : EngineRadiusMultiplier;
	}
}

bool UWarsawPathHeightSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World != nullptr && World->IsGameWorld() &&
		UWorld::RemovePIEPrefix(World->GetMapName()).StartsWith(WarsawPathHeight::MapNamePrefix);
}

void UWarsawPathHeightSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	M_ActorSpawnedHandle = GetWorld()->AddOnActorSpawnedHandler(
		FOnActorSpawned::FDelegate::CreateUObject(this, &ThisClass::OnActorSpawned));
}

void UWarsawPathHeightSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// Vehicles placed on the map got their controller while the level loaded.
	for (TActorIterator<AVehicleAIController> It(&InWorld); It; ++It)
	{
		WatchController(*It);
	}
}

void UWarsawPathHeightSubsystem::Deinitialize()
{
	if (const UWorld* const World = GetWorld())
	{
		World->RemoveOnActorSpawnedHandler(M_ActorSpawnedHandle);
	}
	Super::Deinitialize();
}

void UWarsawPathHeightSubsystem::ApplyToAllVehicles() const
{
	for (TActorIterator<AVehicleAIController> It(GetWorld()); It; ++It)
	{
		ApplyTo(**It);
	}
}

float UWarsawPathHeightSubsystem::GetHalfHeightMultiplier(const APawn* Pawn)
{
	if (WarsawPathHeight::ToleranceCm <= 0.f || not IsValid(Pawn) || Pawn->GetRootComponent() == nullptr)
	{
		return WarsawPathHeight::EngineHalfHeightMultiplier;
	}
	const USceneComponent& Root = *Pawn->GetRootComponent();
	// The height of the vehicle on level ground: on a slope the world bounds are up to 1.6 times as high.
	const float HalfHeight = Root.GetLocalBounds().BoxExtent.Z * FMath::Abs(Root.GetComponentScale().Z);
	if (HalfHeight < 1.f)
	{
		return WarsawPathHeight::EngineHalfHeightMultiplier;
	}
	return WarsawPathHeight::EngineHalfHeightMultiplier + WarsawPathHeight::ToleranceCm / HalfHeight;
}

bool UWarsawPathHeightSubsystem::GetIsPathPointInReach(const AAIController* Controller, const FVector& PathPoint,
                                                       const float RadiusCm)
{
	const UPathFollowingComponent* const PathFollowing = IsValid(Controller)
		? Controller->GetPathFollowingComponent()
		: nullptr;
	return PathFollowing != nullptr &&
		PathFollowing->HasReached(PathPoint, EPathFollowingReachMode::ExactLocation, RadiusCm);
}

void UWarsawPathHeightSubsystem::OnActorSpawned(AActor* Actor)
{
	WatchController(Cast<AVehicleAIController>(Actor));
}

void UWarsawPathHeightSubsystem::WatchController(AVehicleAIController* Controller)
{
	if (not IsValid(Controller))
	{
		return;
	}
	Controller->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::OnPossessedPawnChanged);
	ApplyTo(*Controller);
}

void UWarsawPathHeightSubsystem::OnPossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	const AVehicleAIController* const Controller = IsValid(NewPawn)
		? Cast<AVehicleAIController>(NewPawn->GetController())
		: nullptr;
	if (Controller != nullptr)
	{
		ApplyTo(*Controller);
	}
}

void UWarsawPathHeightSubsystem::ApplyTo(const AVehicleAIController& Controller)
{
	const APawn* const Pawn = Controller.GetPawn();
	UPathFollowingComponent* const PathFollowing = Controller.GetPathFollowingComponent();
	if (not IsValid(Pawn) || not IsValid(PathFollowing))
	{
		return;
	}
	const float HalfHeightMultiplier = GetHalfHeightMultiplier(Pawn);
	PathFollowing->SetPreciseReachThreshold(WarsawPathHeight::GetRadiusMultiplier(*PathFollowing), HalfHeightMultiplier);
	UE_LOG(LogWarsawPathHeight, Verbose, TEXT("%s: half height multiplier %.3f"), *Pawn->GetName(), HalfHeightMultiplier);
}
