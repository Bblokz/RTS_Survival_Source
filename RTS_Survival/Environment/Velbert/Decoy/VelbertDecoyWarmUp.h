// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "VelbertDecoyWarmUp.generated.h"

class URuinLookWarmUp;

/**
 * @brief Prepares every look of the decoy works at the start of a match. A mesh or a shell hole that is drawn for the first time
 * is the engine's grey stand-in until the driver is ready, and a dummy changes its whole front at once. The ruins have the
 * tool for it (URuinLookWarmUp), but start it only on maps with falling sections; this starts it on a map with dummies.
 * @note It takes in all walls of the map with shell holes, also those of other buildings.
 */
UCLASS()
class UVelbertDecoyWarmUp : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Deinitialize() override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void StartWarmUp();
	void AddLooks(const AActor& Owner);

	/** @return True when the ruins of this map already prepare the walls. */
	bool GetIsAlreadyRunning() const;

	// Carries the small meshes far below the map while they are prepared.
	UPROPERTY()
	TObjectPtr<AActor> M_Holder;

	UPROPERTY()
	TObjectPtr<URuinLookWarmUp> M_WarmUp;
};
