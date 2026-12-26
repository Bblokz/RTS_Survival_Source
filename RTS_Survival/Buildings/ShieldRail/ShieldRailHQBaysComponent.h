// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "ShieldRailHQBaysComponent.generated.h"

class ABuildingExpansion;
class AShieldRailBase;
enum class EBuildingExpansionType : uint8;
enum class ERTSResourceType : uint8;

/** Why a bay cannot be bought now. */
enum class EShieldRailBayRefusal : uint8
{
	None,
	// The HQ does not stand (any more).
	NoHeadquarters,
	// One of each per HQ, standing or going up.
	AlreadyThere,
	// Its Blueprint is not in the game.
	NotInGame
};

/**
 * @brief The bays on the plate of one rail HQ: puts a bought bay straight onto its place, one of each, and takes them down
 * with the HQ. They are no tenants of the rail base, because they share the HQ's platform. The player's Depot and the AI
 * use the same calls; paying is up to the caller.
 */
UCLASS()
class RTS_SURVIVAL_API UShieldRailHQBaysComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	static UShieldRailHQBaysComponent* FindOrAdd(AShieldRailBase& Base);

	EShieldRailBayRefusal GetRefusal(EBuildingExpansionType Type) const;
	/**
	 * @brief Starts to build a bay at its place; a crane car at the HQ makes it go faster.
	 * @param Type Bay.
	 * @param PaidCosts What a sale or a cancelled building gives back a share of, or all.
	 * @return Null when it is refused; then nothing was placed.
	 */
	ABuildingExpansion* StartBay(EBuildingExpansionType Type, const TMap<ERTSResourceType, int32>& PaidCosts);
	/**
	 * @brief Takes away a bay that is still going up.
	 * @param Type Bay.
	 * @param OutPaidCosts What was paid for it, to give back.
	 * @return False when it already stands or was never started.
	 */
	bool CancelBay(EBuildingExpansionType Type, TMap<ERTSResourceType, int32>& OutPaidCosts);

	/** @return The bay that stands or goes up; null without one. */
	ABuildingExpansion* FindBay(EBuildingExpansionType Type) const;
	/** @return A bay that is still going up, for the crane; null without one. */
	ABuildingExpansion* FindUnfinishedBay() const;

	/** The HQ was destroyed: its bays go with it. */
	void LoseBays();

private:
	struct FSlot
	{
		EBuildingExpansionType Type = static_cast<EBuildingExpansionType>(0);
		TWeakObjectPtr<ABuildingExpansion> Bay;
	};

	// At most one of each kind; lost and sold ones are cleared with the next purchase.
	TArray<FSlot> M_Slots;

	AShieldRailBase* GetBase() const;
	ABuildingExpansion* SpawnBay(EBuildingExpansionType Type) const;
};
