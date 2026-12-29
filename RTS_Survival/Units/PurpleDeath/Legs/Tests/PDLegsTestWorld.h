// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDLegsAnimProxy.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDSquadLegsAnimInstance.h"

namespace PDLegsTestWorld
{
	/** A world with a floor and nothing else, that lives as long as this object. */
	class FFloorWorld
	{
	public:
		static constexpr double FrameSeconds = 1.0 / 60.0;

		FFloorWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("PDLegsTestWorld"));
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			AActor* const Floor = World->SpawnActor<AActor>();
			UBoxComponent* const Box = NewObject<UBoxComponent>(Floor);
			Box->SetBoxExtent(FVector(20000.0, 20000.0, 50.0));
			Box->SetCollisionProfileName(TEXT("BlockAll"));
			Floor->SetRootComponent(Box);
			Box->RegisterComponent();
			Floor->SetActorLocation(FVector(0.0, 0.0, -50.0));
		}

		~FFloorWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		USkeletalMeshComponent* AddCreature(USkeletalMesh* Mesh, UClass* AnimClass) const
		{
			AActor* const Actor = World->SpawnActor<AActor>();
			USkeletalMeshComponent* const Component = NewObject<USkeletalMeshComponent>(Actor);
			Actor->SetRootComponent(Component);
			Component->SetCollisionProfileName(TEXT("BlockAll"));
			Component->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			Component->SetSkeletalMeshAsset(Mesh);
			Component->bEnableUpdateRateOptimizations = true;
			Component->SetAnimInstanceClass(AnimClass);
			Component->RegisterComponent();
			return Component;
		}

		void Advance() const
		{
			World->TimeSeconds += FrameSeconds;
			// The legs notice by the frame number that a creature moves after its pose was made.
			++GFrameCounter;
		}

		UWorld* World = nullptr;
	};

	/** Reads the proxy of an instance of either class. */
	struct FSquadAccess : UPDSquadLegsAnimInstance
	{
		static const FPDLegsSolver& Get(const USkeletalMeshComponent& Component)
		{
			return static_cast<FSquadAccess*>(Component.GetAnimInstance())->GetProxyOnGameThread<FPDLegsAnimProxy>().GetSolver();
		}
	};

	inline void MakePose(USkeletalMeshComponent& Component)
	{
		Component.TickAnimation(FFloorWorld::FrameSeconds, false);
		Component.RefreshBoneTransforms();
	}
}

#endif
