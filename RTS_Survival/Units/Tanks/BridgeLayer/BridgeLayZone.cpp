// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BridgeLayZone.h"

#include "Components/BoxComponent.h"
#include "LaidAssaultBridge.h"

ABridgeLayZone::ABridgeLayZone()
{
	PrimaryActorTick.bCanEverTick = false;
	ZoneBox = CreateDefaultSubobject<UBoxComponent>(TEXT("ZoneBox"));
	ZoneBox->SetBoxExtent(FVector(400.f, 300.f, 400.f));
	ZoneBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ZoneBox->SetCanEverAffectNavigation(false);
	SetRootComponent(ZoneBox);
}

bool ABridgeLayZone::GetContains(const FVector& Location) const
{
	if (not IsValid(ZoneBox))
	{
		return false;
	}
	const FVector Local = GetActorTransform().InverseTransformPosition(Location);
	const FVector Extent = ZoneBox->GetUnscaledBoxExtent();
	return FMath::Abs(Local.X) <= Extent.X && FMath::Abs(Local.Y) <= Extent.Y;
}

void ABridgeLayZone::NoteBridgeLaid(ALaidAssaultBridge* Bridge)
{
	M_Bridge = Bridge;
	OnBridgeLaid.Broadcast(Bridge);
}

void ABridgeLayZone::NoteBridgeGone(ALaidAssaultBridge* Bridge)
{
	if (M_Bridge.Get() != Bridge)
	{
		return;
	}
	M_Bridge.Reset();
	OnBridgeGone.Broadcast(Bridge);
}
