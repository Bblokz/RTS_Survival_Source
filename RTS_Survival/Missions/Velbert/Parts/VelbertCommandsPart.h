// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertPart.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"

#include "VelbertCommandsPart.generated.h"

class UTrainerComponent;

/** Why a button of the control panel does nothing. */
UENUM(BlueprintType)
enum class EVelbertRefusal : uint8
{
	None,
	// The control bunker is not ours.
	NoPanel,
	// Fallen, already done, or not in this stage.
	NotNow,
	TooExpensive,
	// No own unit at the bridge.
	NobodyThere
};

/**
 * @brief The control panel: every decision of the player for this mission goes through here, from the tactical map and
 * from the console. Takes the price, and holds production in the dark valley.
 */
UCLASS()
class RTS_SURVIVAL_API UVelbertCommandsPart : public UVelbertPart
{
	GENERATED_BODY()

public:
	void OrderBlackout(bool bIsDark);

	EVelbertRefusal AskSwitchLie(int32 Lie) const;
	bool SwitchLie(int32 Lie, bool bIsLit);

	EVelbertRefusal AskRaiseDummy(int32 Lie, int32 Dummy) const;
	/** @brief Takes the price and raises the dummy. */
	bool RaiseDummy(int32 Lie, int32 Dummy);
	const TMap<ERTSResourceType, int32>& GetDummyCost() const;

	EVelbertRefusal AskMendBridge() const;
	bool MendBridge();
	const TMap<ERTSResourceType, int32>& GetBridgeCost() const;

	/** @return True when the map has this basket and its stage is running: only then the panel shows a button. */
	bool GetHasBasket(int32 Basket) const;
	bool GetIsBasketLit(int32 Basket) const;
	bool SwitchBasket(int32 Basket, bool bIsLit);

	/** @return How many production queues stand still because of the blackout. */
	int32 CountHeldQueues() const { return M_Held.Num(); }

	virtual void Match(const FVelbertState& State, bool bInstant) override;
	virtual void Hear(const FVelbertEvent& Event) override;
	virtual void Step(float Seconds) override;

protected:
	virtual void OnBegin() override;

private:
	bool GetCanPay(const TMap<ERTSResourceType, int32>& Cost) const;
	bool Pay(const TMap<ERTSResourceType, int32>& Cost) const;
	/** @brief Holds every queue in the zone while it is dark and lets it go afterwards. */
	void MatchProduction();
	void LetGo();
	bool GetIsInZone(const FVector& Place) const;

	// The dark zone on the ground.
	TArray<FVector2D> M_Zone;
	TSet<TWeakObjectPtr<UTrainerComponent>> M_Held;
	float M_UntilNext = 0.f;
};
