// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawPart.h"

#include "WarsawSitesPart.generated.h"

/** One place the director watches for own units. */
struct FWarsawWatch
{
	FName Point;
	FVector Place = FVector::ZeroVector;
	float Radius = 0.f;
	float HeldSeconds = 0.f;
	bool bIsDone = false;
};

/**
 * @brief Eyes of the director: which units stand where, and the WAR_ actors. Keeps the look of every switchable actor
 * equal to the state and reports landings, side targets, the breach and the vault.
 */
UCLASS()
class RTS_SURVIVAL_API UWarsawSitesPart : public UWarsawPart
{
	GENERATED_BODY()

public:
	virtual void Match(const FWarsawState& State, bool bInstant) override;
	virtual void Step(float Seconds) override;

	AActor* FindTagged(FName Tag) const;
	/** @return slip_n, slip_m or slip_s: the landing that was held; None before that and after a checkpoint. */
	FName GetLandingPoint() const { return M_LandingPoint; }
	static FName GetPocketTag(EWarsawPocket Pocket);

	/** @return Living units (squads and vehicles) of a player whose centre lies in the circle. */
	int32 CountUnits(int32 Player, const FVector& Place, float Radius) const;
	/** @return True when the player has a unit there and no enemy stands in it. */
	bool GetIsHeld(const FVector& Place, float Radius) const;

	static constexpr int32 HumanPlayer = 1;

protected:
	virtual void OnBegin() override;

private:
	void Observe();
	void ObserveLandings();
	void ObserveSites();
	/** @return True when shells have already done the job of a side target. */
	bool GetIsDestroyed(EWarsawSite Site) const;
	void ObserveCitadel();
	/** @return True once, when the place has been held long enough. */
	bool Hold(FWarsawWatch& Watch, bool bIsHeldNow) const;
	void ReadUnits();
	void MatchPockets(const FWarsawState& State, bool bInstant) const;
	void MatchPurpleDeath(const FWarsawState& State, bool bInstant);

	// Position of every living unit, by player; read once per observation.
	TMap<int32, TArray<FVector>> M_Units;
	TMap<FName, TWeakObjectPtr<AActor>> M_Tagged;

	TArray<FWarsawWatch> M_Landings;
	TMap<EWarsawSite, FWarsawWatch> M_Sites;
	FVector M_Citadel = FVector::ZeroVector;
	FVector M_Vault = FVector::ZeroVector;
	FVector M_Breach = FVector::ZeroVector;
	FVector M_SecondBreach = FVector::ZeroVector;
	FName M_LandingPoint;
	bool bM_HasHeadquartersGround = false;
	float M_UntilNext = 0.f;
};
