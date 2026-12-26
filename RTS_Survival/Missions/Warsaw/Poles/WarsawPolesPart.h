// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/StaticArray.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawPart.h"

#include "WarsawPolesPart.generated.h"

/** One place of a pocket that a Polish squad or gun holds. */
struct FWarsawPolePost
{
	EWarsawPocket Pocket = EWarsawPocket::None;
	TSoftClassPtr<AActor> Class;
	FTransform Place;
	bool bIsGun = false;
	TWeakObjectPtr<AActor> Unit;
	bool bIsComing = false;
	bool bHasReach = false;
	// Seconds until a lost unit is replaced.
	float Wait = 0.f;
	float UntilOrder = 0.f;
};

/**
 * @brief Defenders of the pockets and the guns on the power station. They belong to the player but cannot be selected,
 * and never leave their posts. Every post follows the state: it is filled while its pocket lives (guns: has joined) and
 * emptied when the pocket falls.
 */
UCLASS()
class RTS_SURVIVAL_API UWarsawPolesPart : public UWarsawPart
{
	GENERATED_BODY()

public:
	virtual void Match(const FWarsawState& State, bool bInstant) override;
	virtual void Step(float Seconds) override;

	/** @return Whether a post is held at all in this state. Guns stand on a pocket that has joined, squads in a living one. */
	static bool GetIsPostWanted(const FWarsawPocketState& Pocket, bool bIsGun);
	/** @return Whether a lost unit may come back: nobody comes to a pocket without food. */
	static bool GetMayReplace(const FWarsawPocketState& Pocket, float SecondsToWait);

	/** @return Whether this unit holds a post of a pocket: it belongs to the player, but the player does not command it. */
	bool GetIsPole(const AActor* Unit) const;

	/** @brief The defenders of every pocket start to fight now (console). */
	void WakeAll();
	/** @return Per pocket: whether it fights, and the living men of every post (console). A squad that still loads counts 0. */
	FString Describe() const;

protected:
	virtual void OnBegin() override;

private:
	void AddPosts(EWarsawPocket Pocket, FName PointTag, const TArray<TSoftClassPtr<AActor>>& Classes, bool bIsGun);
	/** @brief Fills or empties one post. A new post is filled at once, a lost unit only after a wait. */
	void MatchPost(int32 Index);
	void EmptyPost(FWarsawPolePost& Post);
	void RequestUnit(int32 Index);
	void OnUnitArrived(int32 Index, AActor* Unit);
	void StepPost(int32 Index, float Seconds);
	void KeepAtPost(FWarsawPolePost& Post, AActor& Unit, float Seconds) const;

	bool GetIsAwake(EWarsawPocket Pocket) const { return M_IsAwake[static_cast<int32>(Pocket)]; }
	/** @return True when a unit that the player commands stands near a defender of this pocket. */
	bool GetIsPlayerNear(EWarsawPocket Pocket, const TArray<AActor*>& PlayerUnits) const;
	void WakeWherePlayerIs();
	void LetPocketsRest() const;
	/** @brief Nobody shoots at these men and they shoot at nobody. Safe to repeat: soldiers and weapons load one by one. */
	void LetRest(const FWarsawPolePost& Post) const;
	void Wake(EWarsawPocket Pocket);
	/** @brief Gives the guns of the power station the reach over the river, once their weapons exist. */
	void GiveReach(FWarsawPolePost& Post, AActor& Unit) const;

	// Never changes after the start, so an index stays the same post.
	TArray<FWarsawPolePost> M_Posts;

	// Once awake, a pocket stays awake.
	TStaticArray<bool, FWarsawState::PocketCount> M_IsAwake{InPlace, false};
	float M_SecondsToWakeCheck = 0.f;
};
