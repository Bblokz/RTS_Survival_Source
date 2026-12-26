// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisClosedGround.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "Components/BoxComponent.h"
#include "EngineUtils.h"
#include "NavAreas/NavArea_Null.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace CoopParisClosedGroundPrivate
{
	// The site check looks from just above the ground upwards; a flat box would lie under it.
	constexpr double LeastHalfHeightCm = 300.0;
	// The site check adds 260 cm to every side of a building. The boxes give some of that back, so that the base keeps more
	// ground; a corner moves inwards by 1.41 times this, which has to stay below those 260 cm.
	constexpr double InsetCm = 180.0;
	constexpr double LeastHalfWidthCm = 20.0;
}

void FCoopParisClosedGround::Start(UWorld& World)
{
	if (M_Holder.IsValid())
	{
		return;
	}
	AActor* const Holder = World.SpawnActor<AActor>();
	if (not IsValid(Holder))
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: the Soviet base may stand on houses."));
		return;
	}
	M_Holder = Holder;
	for (TActorIterator<ADestructableEnvActor> It(&World); It; ++It)
	{
		TInlineComponentArray<UBoxComponent*> Boxes(*It);
		for (const UBoxComponent* const Source : Boxes)
		{
			if (IsValid(Source) && GetClosesGround(*Source))
			{
				M_Blocks.Add({Source, CoverSource(*Holder, *Source)});
			}
		}
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_PARIS closed ground: %d boxes keep the Soviet base off the houses"), M_Blocks.Num());
}

void FCoopParisClosedGround::Step()
{
	for (int32 Index = M_Blocks.Num() - 1; Index >= 0; --Index)
	{
		const UBoxComponent* const Source = M_Blocks[Index].Source.Get();
		if (IsValid(Source) && GetClosesGround(*Source))
		{
			continue;
		}
		if (UBoxComponent* const Box = M_Blocks[Index].Box.Get())
		{
			Box->DestroyComponent();
		}
		M_Blocks.RemoveAtSwap(Index);
	}
}

bool FCoopParisClosedGround::GetClosesGround(const UBoxComponent& Box)
{
	const TSubclassOf<UNavAreaBase> Area = Box.GetDesiredAreaClass();
	return Box.bDynamicObstacle && Box.CanEverAffectNavigation() && Area && Area->IsChildOf<UNavArea_Null>();
}

UBoxComponent* FCoopParisClosedGround::CoverSource(AActor& Holder, const UBoxComponent& Source)
{
	using namespace CoopParisClosedGroundPrivate;
	const FVector Closed = Source.GetScaledBoxExtent();
	const FVector Extent(FMath::Max(Closed.X - InsetCm, LeastHalfWidthCm), FMath::Max(Closed.Y - InsetCm, LeastHalfWidthCm),
	                     FMath::Max(Closed.Z, LeastHalfHeightCm));
	return AddBox(Holder, FTransform(Source.GetComponentQuat(), Source.GetComponentLocation()), Extent);
}

UBoxComponent* FCoopParisClosedGround::AddBox(AActor& Holder, const FTransform& Place, const FVector& Extent)
{
	UBoxComponent* const Box = NewObject<UBoxComponent>(&Holder);
	Box->SetBoxExtent(Extent, false);
	Box->SetWorldLocationAndRotation(Place.GetLocation(), Place.GetRotation());
	Box->SetMobility(EComponentMobility::Static);
	Box->SetHiddenInGame(true);
	Box->SetCanEverAffectNavigation(false);
	Box->SetGenerateOverlapEvents(false);
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	// A search by object type finds the box all the same; for any other trace it is not there.
	Box->SetCollisionObjectType(COLLISION_OBJ_BUILDING_PLACEMENT);
	Box->SetCollisionResponseToAllChannels(ECR_Ignore);
	Box->RegisterComponent();
	return Box;
}
