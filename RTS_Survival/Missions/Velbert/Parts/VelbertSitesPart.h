// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertPart.h"

#include "VelbertSitesPart.generated.h"

class ATankMaster;

/** One place the director watches for own units. */
struct FVelbertWatch
{
	FName Point;
	FName Tag;
	// A real capture point: only its own state counts.
	bool bIsCaptured = false;
	FVector Place = FVector::ZeroVector;
	float Radius = 0.f;
	float HeldSeconds = 0.f;
};

/** The ring of one lie on the ground. */
struct FVelbertRingPlace
{
	FVector Middle = FVector::ZeroVector;
	float Radius = 0.f;
};

/**
 * @brief Eyes of the director: which units stand where, and the VEL_ actors. Keeps the look of every switchable actor
 * equal to the state and reports captures, burnt dummies and mills, wrecks and who stands in the rings.
 */
UCLASS()
class RTS_SURVIVAL_API UVelbertSitesPart : public UVelbertPart
{
	GENERATED_BODY()

public:
	virtual void Match(const FVelbertState& State, bool bInstant) override;
	virtual void Step(float Seconds) override;

	AActor* FindTagged(FName Tag) const;
	/** @return VEL_<Kind>_<Number>, for example VEL_Mill_2. */
	static FName MakeTag(const TCHAR* Kind, int32 Number);
	/** @return VEL_Dummy_<Lie + 1>_<Dummy + 1>. */
	static FName MakeDummyTag(int32 Lie, int32 Dummy);

	/** @return The state the actor reports, or INDEX_NONE without such an actor. */
	int32 ReadState(FName Tag) const;

	const FVelbertRingPlace& GetRing(int32 Lie) const { return M_RingPlaces[Lie]; }
	/** @return Living units (soldiers and vehicles) of a player whose centre lies in the circle. */
	int32 CountUnits(int32 Player, const FVector& Place, float Radius) const;
	/** @return True when the player has a unit there and no enemy stands in it. */
	bool GetIsHeld(const FVector& Place, float Radius) const;
	/** @return Where every living unit of a player stood at the last look (twice a second). */
	const TArray<FVector>& GetUnitPlaces(int32 Player) const;

	static constexpr int32 HumanPlayer = 1;
	static constexpr int32 ShieldPlayer = 2;

protected:
	virtual void OnBegin() override;

private:
	void Observe();
	void ObserveSites();
	void ObserveActors() const;
	void ObserveRings() const;
	void ObserveWrecks();
	/** @brief Mills and dummies that stand are targets of Shield; an empty plot, a burnt hall or a ruin is none. */
	void OfferTargets();
	void OfferTarget(FName Tag, bool bIsTarget);
	void ReadUnits();
	/** @brief Like SetTaggedState, but never raises what was shot since the last look. */
	void MatchMortal(FName Tag, int32 State, int32 Destroyed, bool bInstant) const;

	// Position of every living unit, by player; read once per observation.
	TMap<int32, TArray<FVector>> M_Units;
	TMap<FName, TWeakObjectPtr<AActor>> M_Tagged;

	// Vehicles that were alive at the last look, with the lie in whose ring they stood.
	TMap<TWeakObjectPtr<ATankMaster>, int32> M_VehiclesInRings;

	TMap<EVelbertSite, FVelbertWatch> M_Sites;
	FVelbertRingPlace M_RingPlaces[FVelbertState::LieCount];
	float M_UntilNext = 0.f;
	// Tags of the actors that Shield may shoot at now.
	TSet<FName> M_Offered;
};
