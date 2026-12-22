// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderGameMode.h"

#include "Engine/Brush.h"
#include "Engine/Light.h"
#include "Engine/PostProcessVolume.h"
#include "EngineUtils.h"
#include "GameFramework/Info.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "LandscapeProxy.h"
#include "NavigationData.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderCameraPawn.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderController.h"
#include "VT/RuntimeVirtualTextureVolume.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSWorldBuilderGameMode, Log, All);

AWorldBuilderGameMode::AWorldBuilderGameMode()
{
	DefaultPawnClass = AWorldBuilderCameraPawn::StaticClass();
	PlayerControllerClass = AWorldBuilderController::StaticClass();
	HUDClass = nullptr;
}

void AWorldBuilderGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	if (UGameplayStatics::HasOption(Options, TEXT("bare")))
	{
		// Only the level, for tests and pictures that edit the landscape themselves.
		PlayerControllerClass = APlayerController::StaticClass();
	}
	RemoveMatchActors();
}

void AWorldBuilderGameMode::RemoveMatchActors() const
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	TArray<AActor*> MatchActors;
	for (const ULevel* Level : World->GetLevels())
	{
		for (AActor* Actor : Level->Actors)
		{
			if (IsValid(Actor) && not GetIsKeptInBuilder(*Actor))
			{
				MatchActors.Add(Actor);
			}
		}
	}
	for (AActor* Actor : MatchActors)
	{
		UE_LOG(LogRTSWorldBuilderGameMode, Display, TEXT("builder removes %s"), *Actor->GetName());
		World->DestroyActor(Actor);
	}
}

bool AWorldBuilderGameMode::GetIsKeptInBuilder(const AActor& Actor)
{
	const UClass* const KeptClasses[] = {
		AInfo::StaticClass(), ALandscapeProxy::StaticClass(), ALight::StaticClass(), APostProcessVolume::StaticClass(),
		ARuntimeVirtualTextureVolume::StaticClass(), ANavigationData::StaticClass(), ANavMeshBoundsVolume::StaticClass(),
		APlayerStart::StaticClass()
	};
	for (const UClass* KeptClass : KeptClasses)
	{
		if (Actor.IsA(KeptClass))
		{
			return true;
		}
	}
	// The level's own builder brush; ABrush subclasses are volumes and are judged above.
	return Actor.GetClass() == ABrush::StaticClass();
}
