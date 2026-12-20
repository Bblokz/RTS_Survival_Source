// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Behaviours/Behaviour.h"
#include "RepairCrewBehaviour.generated.h"

class ULineBatchComponent;
class USkeletalMeshComponent;

/** @brief Shows a building's service area and follows its assigned workers while the icon is hovered. */
UCLASS()
class URepairCrewBehaviour : public UBehaviour
{
	GENERATED_BODY()

public:
	URepairCrewBehaviour();
	static void SetAvailable(AActor& Host, bool bAvailable);
	virtual void OnAdded(AActor* BehaviourOwner) override;
	virtual void OnRemoved(AActor* BehaviourOwner) override;
	virtual void OnBehaviorHover(bool bIsHovering) override;

	int32 GetShownRadiusId() const { return M_RadiusId; }
	int32 GetVisibleDotCount() const;

private:
	struct FPreviousOutline
	{
		bool bEnabled;
		int32 Stencil;
		int32 HoverStencil;
	};

	// Only restore meshes still using our outline. A different effect may have taken over during hover.
	TMap<TWeakObjectPtr<USkeletalMeshComponent>, FPreviousOutline> M_Outlines;
	UPROPERTY(Transient)
	TObjectPtr<ULineBatchComponent> M_Lines;
	FTimerHandle M_RefreshTimer;
	int32 M_RadiusId = INDEX_NONE;

	void RefreshCrew();
	void HideCrew();
	void ClearMissingOutlines(const TSet<USkeletalMeshComponent*>& Visible);
	void OutlineWorker(USkeletalMeshComponent& Mesh);
};
