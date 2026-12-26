// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "ShieldRailMagazineCycle.h"
#include "ShieldRailMagazineRig.h"
#include "ShieldRailMagazineComponent.generated.h"

class ABuildingExpansion;
class AShieldRailBase;
class AShieldRailCar;

/**
 * @brief Makes a building of a rail base a sunken magazine: it fills shell carts with the kind of shell that is chosen. At rest
 * it is a closed bunker. The base adds it when the building is placed; it starts to work when the building stands.
 *
 * It stays open only as long as somebody asks for it again and again (ExpectCart, or a cart at its place that is not full).
 * So whatever goes wrong - cut track, a lost cart, no way to the HQ - it puts everything away and closes by itself.
 */
UCLASS()
class RTS_SURVIVAL_API UShieldRailMagazineComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UShieldRailMagazineComponent();

	static UShieldRailMagazineComponent* FindOrAdd(AActor& Building, AShieldRailBase& Base, int32 RegionId);

	EShieldRailShellKind GetKind() const { return M_Kind; }
	/** Chooses what the next cart gets. */
	void SetKind(EShieldRailShellKind Kind);

	/** @return Whether it stands and has a way to the HQ. */
	bool GetCanWork() const;
	/** @return Where a cart stands to be filled. */
	FVector GetCartPlace() const;
	/** Opens for a cart that is near. Ask again within a second, or it closes. */
	void ExpectCart();
	/**
	 * @brief Fills the cart that stands at its place, until LetCartGo.
	 * @param Trays How many trays it already has, and of which kind.
	 */
	void TakeCart(AShieldRailCar& Car, int32 Trays, EShieldRailShellKind Kind);
	void LetCartGo(const AShieldRailCar& Car);
	/** @return How many trays the cart at its place has now. */
	int32 GetTraysOnCart() const { return M_TraysOnCart; }
	EShieldRailShellKind GetKindOnCart() const { return M_KindOnCart; }
	bool GetIsClosed() const { return M_Cycle.GetIsClosed(); }
	const FShieldRailMagazinePose& GetPose() const { return M_Cycle.GetPose(); }
	const FShieldRailMagazineRig& GetRig() const { return M_Rig; }

	virtual void TickComponent(
		float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	TWeakObjectPtr<AShieldRailBase> M_Base;
	TWeakObjectPtr<AShieldRailCar> M_Car;
	FShieldRailMagazineCycle M_Cycle;
	FShieldRailMagazineRig M_Rig;
	double M_ExpectedUntil = 0.0;
	int32 M_RegionId = INDEX_NONE;
	int32 M_TraysOnCart = 0;
	EShieldRailShellKind M_Kind = EShieldRailShellKind::ArmourPiercing;
	EShieldRailShellKind M_KindOnCart = EShieldRailShellKind::ArmourPiercing;
	bool bM_WasClosed = false;

	ABuildingExpansion* GetBuilding() const;
	/** Swaps the closed mesh of the building for the hollow bunker with its moving parts. */
	void Raise();
	void AdvanceCycle(double Seconds);
	void ShowPose();
	/** Closed armour lets less damage through than open hatches. */
	void UpdateProtection();
	UFUNCTION()
	void OnBuildingDies();
};
