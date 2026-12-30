// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbilitySpawn.h"

#include "Engine/World.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"

UClass* PDAbilitySpawn::LoadUnitClass(const TCHAR* BlueprintPath)
{
	const FString Path(BlueprintPath);
	FString Name = Path;
	Path.Split(TEXT("/"), nullptr, &Name, ESearchCase::CaseSensitive, ESearchDir::FromEnd);
	return LoadClass<AActor>(
		nullptr, *FString::Printf(TEXT("/Game/RTS_Survival/Units/PurpleDeath/%s.%s_C"), *Path, *Name));
}

AActor* PDAbilitySpawn::SpawnShortLived(AActor& Parent, UClass* UnitClass, const FVector& Location, const float Scale,
                                        const float LifeSeconds)
{
	UWorld* World = Parent.GetWorld();
	const URTSComponent* ParentRTS = Parent.FindComponentByClass<URTSComponent>();
	if (World == nullptr || UnitClass == nullptr || ParentRTS == nullptr)
	{
		return nullptr;
	}
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	AActor* Spawned = World->SpawnActor<AActor>(UnitClass, FTransform(Parent.GetActorRotation(), Location), Parameters);
	if (not IsValid(Spawned))
	{
		return nullptr;
	}
	if (URTSComponent* RTS = Spawned->FindComponentByClass<URTSComponent>())
	{
		RTS->SetOwningPlayerRuntime(ParentRTS->GetOwningPlayer());
	}
	Spawned->SetActorScale3D(FVector(Scale));
	Spawned->SetLifeSpan(LifeSeconds);
	return Spawned;
}
