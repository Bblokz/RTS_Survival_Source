// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "PDRipple.h"
#include "PDRippleComponent.generated.h"

/**
 * @brief Shows the ripple of a unit that travels under the ground, to everybody who sees the unit. It runs by itself on
 * every machine and reads only where its owner is. Its owner makes it when it has a root, see SetLook.
 */
UCLASS()
class RTS_SURVIVAL_API UPDRippleComponent : public UInstancedStaticMeshComponent
{
	GENERATED_BODY()

public:
	UPDRippleComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** @param bPushes False lets the mounds sink, and no new one comes. */
	void SetPushes(bool bPushes);
	/** @param Head Where the soil is pushed up; it is put on the ground. */
	void SetHead(const FVector& Head) { M_Head = Head; }
	/**
	 * @param Mound One mound with its origin on the ground.
	 * @param MoundScale Makes it about 220 cm wide and 55 cm high.
	 * @param Stones Shows what lies loose on the mounds; with its own mesh, of any size around a brick. May be null.
	 */
	void SetLook(UStaticMesh* Mound, const FVector& MoundScale, UInstancedStaticMeshComponent* Stones);
	const FPDRipple& GetRipple() const { return M_Ripple; }

	/** Neither solid nor part of the paths, and it stays where it is while the unit goes on. */
	static void SetupLoose(UInstancedStaticMeshComponent& Part);

private:
	UPROPERTY()
	TWeakObjectPtr<UInstancedStaticMeshComponent> M_Stones;

	FPDRipple M_Ripple;
	FVector M_MoundScale = FVector::OneVector;
	bool bM_Pushes = true;
	// Empty until its owner tells: then it is above the owner.
	TOptional<FVector> M_Head;

	bool FindGround(FVector& OutPlace) const;
	void DrawMounds();
	void DrawStones() const;
	static void Draw(UInstancedStaticMeshComponent& Part, const TArray<FTransform>& Places);
};
