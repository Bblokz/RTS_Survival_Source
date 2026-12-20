// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "NomadicBuildingDecorComponent.generated.h"

class ANomadicVehicle;

/**
 * @brief Added to a nomadic vehicle whose expanded building carries extra scene components (camo nets, guards,
 * gun bases) parented to the building mesh. The nomad hides only the building mesh itself while it is a truck, so
 * those children would ride along on the truck; this component shows every component tagged M_DecorTag only while
 * the vehicle is a fully expanded building, and hides them again when packing up starts.
 * @note Tag each decoration component with M_DecorTag (component tags, not actor tags).
 */
UCLASS(ClassGroup = (RTS), meta = (BlueprintSpawnableComponent))
class UNomadicBuildingDecorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UNomadicBuildingDecorComponent();

	/** @brief A network guest hears of the conversion from the host, without the vehicle's own delegates. */
	void NetCopy_ShowExpanded(const bool bExpanded) const { SetDecorVisible(bExpanded); }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(EditAnywhere, Category = "Nomadic Building Decor")
	FName M_DecorTag = TEXT("NomadicBuildingDecor");

	UPROPERTY()
	TWeakObjectPtr<ANomadicVehicle> M_NomadOwner;

	FDelegateHandle M_FinishedBuildingHandle;
	FDelegateHandle M_PackUpStartedHandle;
	FDelegateHandle M_PackUpCancelledHandle;

	bool GetIsValidNomadOwner() const;

	void HandleBuildingExpanded();
	void HandlePackUpStarted();
	void SetDecorVisible(bool bVisible) const;
};
