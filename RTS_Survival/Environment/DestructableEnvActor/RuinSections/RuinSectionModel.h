// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

struct FRuinSectionRow;
class URuinFallSettings;

/** Strength numbers of the model, copied from URuinFallSettings. */
struct FRuinSectionRules
{
	float BaseHealth = 250.f;
	float HealthPerSquareMetre = 22.f;
	float MinHealth = 350.f;
	float MaxHealth = 1000.f;
	float FootFactor = 1.35f;
	float MinStandingShare = 0.5f;
	float MaxOverhang = 300.f;
	float MaxStub = 150.f;

	static FRuinSectionRules From(const URuinFallSettings& Settings);
};

/**
 * @brief Health and support of the sections of one house, without world or components.
 * The host owns the health; a guest only uses which sections stand.
 */
class FRuinSectionModel
{
public:
	/** @brief Every section stands with full health. The rows must outlive the model (they live in a data asset). */
	void Init(TConstArrayView<FRuinSectionRow> Rows, const FRuinSectionRules& Rules);

	int32 Num() const { return M_States.Num(); }
	bool GetIsStanding(int32 Section) const;
	bool GetIsWallStanding(int32 Section) const;
	bool GetHasStandingWall() const;
	bool GetHasAllStanding() const;
	float GetHealth(int32 Section) const;
	float GetMaxHealth(int32 Section) const { return M_States.IsValidIndex(Section) ? M_States[Section].MaxHealth : 0.f; }
	float GetHealthLeft() const;
	float GetTotalHealth() const { return M_TotalHealth; }

	/** @return Standing share of the walls by wall area, 0 to 1. */
	float GetStandingShare() const;

	/**
	 * @brief A hit on one section; neighbours that touch it take a part, spread by contact area.
	 * @param Section Struck section; a heap passes the hit to nobody.
	 * @param LocalZ Height of the hit, for the foot factor.
	 * @param Damage Damage after the owner's reduction.
	 * @param SpillShare Part of the damage the neighbours share.
	 * @return Health taken from all sections.
	 */
	float ApplyHit(int32 Section, float LocalZ, float Damage, float SpillShare);

	/** @brief Takes health from one section only. @return Health taken. */
	float TakeHealth(int32 Section, float Damage);

	/** @return Standing walls without health. */
	TArray<int32> GetBroken() const;

	/**
	 * @return Standing walls with too little below them: less than half of their length stands, or too long an end hangs.
	 * Counted in squares of the ground plan, down to the ground. A short stub may hang on a wall beside it that stands.
	 */
	TArray<int32> GetUnsupported() const;

	/** @return In house space, from the standing end of a section towards the end that hangs; zero without such an end. */
	FVector GetOpenSide(int32 Section) const;

	void SetFallen(int32 Section);

	/**
	 * @brief The section growth wears down: high and free walls first, the nearest of equals. Stays the same until it
	 * has fallen.
	 * @param LocalPoint Middle of the growth in house space.
	 * @param Radius Reach; zero or nothing in reach means the whole house.
	 * @return INDEX_NONE when no wall stands.
	 */
	int32 PickForWear(const FVector& LocalPoint, float Radius);

	/** @brief The same choice without remembering it. */
	int32 PeekForWear(const FVector& LocalPoint, float Radius) const;

private:
	struct FState
	{
		float Health = 0.f;
		float MaxHealth = 0.f;
		bool bStanding = true;
		// Every section it touches, below and beside.
		TArray<int32> Touching;
	};

	// Per section the squares of the plan that stand on something, down to the ground.
	using FFooting = TArray<TSet<int32>>;

	void InitTouching();
	bool GetIsCarryingWall(int32 Section) const;
	/** @param bWholeHouse As if nothing had fallen. */
	FFooting GetFooting(bool bWholeHouse) const;
	static bool GetIsSquareCarried(const TSet<int32>& Below, int32 Square);
	float GetStandingLength(int32 Section, const FFooting& Footing) const;
	/** @brief Whether a wall stands by itself. @param OutHanging Length that lost what was below it, cm. */
	bool GetStandsFirm(int32 Section, const FFooting& Now, const FFooting& Whole, float& OutHanging) const;

	TConstArrayView<FRuinSectionRow> M_Rows;
	TArray<FState> M_States;
	FRuinSectionRules M_Rules;
	float M_TotalHealth = 0.f;
	int32 M_WearSection = INDEX_NONE;
};
