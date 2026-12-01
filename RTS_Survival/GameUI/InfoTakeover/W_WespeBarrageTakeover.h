// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "W_ClipInfoTakeover.h"

#include "W_WespeBarrageTakeover.generated.h"

enum class ERTSFaction : uint8;

/** The artillery vehicle the Barrage field manual is about; the player's division decides which one they field. */
UENUM()
enum class EBarrageTakeoverVehicle : uint8
{
	// Strike Division: the Wespe's 105 mm leFH 18.
	Wespe,
	// Breakthrough and the other divisions: the Brummbar's 150 mm StuH 43.
	Brummbar
};

/**
 * @brief The field manual on Barrage, an aimed artillery ability: a short looping in-game clip of a battery firing a
 * barrage and the shells landing on a T-26 and a rifle squad, next to how the ability works. Strike Division players
 * see the Wespe version, every other division the Brummbar version (own texts and clip).
 * Opened by UInfoTakeoverSubsystem::QueueWespeBarrageTakeover from the Show Wespe Barrage Takeover node.
 * @note Fill M_Style in the Blueprint child's class defaults (WBP_WespeBarrageTakeover copies the spaced armour one).
 */
UCLASS()
class RTS_SURVIVAL_API UW_WespeBarrageTakeover : public UW_ClipInfoTakeover
{
	GENERATED_BODY()

public:
	UW_WespeBarrageTakeover(const FObjectInitializer& ObjectInitializer);

	/** Sets the texts and builds the body for the given vehicle; call before OpenTakeover. */
	void SetupWespeBarrage(const EBarrageTakeoverVehicle Vehicle);

	/** @return The vehicle the player's division fields: the Wespe for the Strike Division, else the Brummbar. */
	static EBarrageTakeoverVehicle GetBarrageVehicleForFaction(const ERTSFaction Faction);

	/** @return The vehicle of the player's division (see GetBarrageVehicleForFaction). */
	static EBarrageTakeoverVehicle GetBarrageVehicleForPlayer(const UObject* WorldContextObject);

	static FText GetWespeBarrageTitle();

	/** @return What the vehicle's barrage does and when to use it, in plain paragraphs, for the archive entry. */
	static FText GetWespeBarrageSummary(const EBarrageTakeoverVehicle Vehicle);

	EBarrageTakeoverVehicle GetShownVehicle() const { return M_Vehicle; }

protected:
	virtual TArray<FClipTakeoverFact> MakeFacts() const override;
	virtual FText GetClipCaption() const override;
	virtual FClipTakeoverClip GetPageClip(const int32 PageIndex) const override;

	// The Brummbar battery's clip; the Wespe's is the M_Clip* class defaults. C++ defaults match the atlas that
	// Source/Tools/InfoTakeover/BrummbarBarrage made.
	UPROPERTY(EditDefaultsOnly, Category = "Clip")
	FClipTakeoverClip M_BrummbarClip;

private:
	EBarrageTakeoverVehicle M_Vehicle = EBarrageTakeoverVehicle::Wespe;

	TArray<FClipTakeoverFact> MakeWespeFacts() const;
	TArray<FClipTakeoverFact> MakeBrummbarFacts() const;
};
