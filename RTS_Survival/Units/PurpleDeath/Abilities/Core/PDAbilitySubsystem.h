// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PDAbilityTypes.h"
#include "PDAbilitySubsystem.generated.h"

class UPDAbilityComponent;

/** Which actors get which ability component. */
struct FPDAbilityRegistration
{
	bool (*Matches)(const AActor& Actor) = nullptr;
	UClass* (*ComponentClass)() = nullptr;
};

/** One static instance in the .cpp of an ability; shared code never names the abilities. */
struct RTS_SURVIVAL_API FPDAbilityRegistrar
{
	FPDAbilityRegistrar(bool (*Matches)(const AActor&), UClass* (*ComponentClass)());
	static const TArray<FPDAbilityRegistration>& GetAll();
};

/**
 * @brief Gives every matching Purple Death unit its ability component and command card button, once its card exists.
 * Host and single player only.
 */
UCLASS()
class RTS_SURVIVAL_API UPDAbilitySubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

private:
	void OnActorSpawned(AActor* Actor);
	void Update();
	/** @return Whether the actor is done with: its button is on the card, or it never will be. */
	bool TryGrant(AActor& Actor, int32 Attempt);

	TArray<TPair<TWeakObjectPtr<AActor>, int32>> M_Pending;
	FDelegateHandle M_SpawnHandle;
	FTimerHandle M_Timer;
};
