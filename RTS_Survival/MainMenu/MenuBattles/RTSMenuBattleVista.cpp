// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSMenuBattleVista.h"

#include "Components/BillboardComponent.h"

ARTSMenuBattleVista::ARTSMenuBattleVista()
{
	PrimaryActorTick.bCanEverTick = false;
	M_VistaRoot = CreateDefaultSubobject<USceneComponent>(TEXT("VistaRoot"));
	RootComponent = M_VistaRoot;
#if WITH_EDITORONLY_DATA
	M_Billboard = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("Billboard"));
	if (M_Billboard != nullptr)
	{
		M_Billboard->SetupAttachment(M_VistaRoot);
	}
#endif
}

void ARTSMenuBattleVista::GetPose(const float Alpha, FVector& OutLocation, FVector& OutLookAt) const
{
	// Ease in and out: the move starts and ends at rest, like a crane or dolly move on a set.
	const float Eased = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(Alpha, 0.f, 1.f));
	const FTransform& Transform = GetActorTransform();
	OutLocation = Transform.TransformPosition(FMath::Lerp(M_CameraStart, M_CameraEnd, Eased));
	OutLookAt = Transform.TransformPosition(FMath::Lerp(M_LookStart, M_LookEnd, Eased));
}
