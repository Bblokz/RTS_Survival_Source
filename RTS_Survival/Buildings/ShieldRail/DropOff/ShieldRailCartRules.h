// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"

/** @brief What lies in one bin of a drop-off cart. */
struct FShieldRailCartLoad
{
	ERTSResourceType Resource = ERTSResourceType::Resource_None;
	int32 Amount = 0;

	bool GetIsEmpty() const { return Amount <= 0; }
};

/** @brief The two bins of a drop-off cart: each takes one full harvester load, of radixite or of metal. */
struct FShieldRailCartCargo
{
	static constexpr int32 BinCount = 2;

	int32 RadixiteLoad = 900;
	int32 MetalLoad = 450;
	FShieldRailCartLoad Bins[BinCount];

	/** @return What fits in one bin; zero for what the cart does not carry. */
	int32 GetLoadSize(ERTSResourceType Resource) const;
	int32 GetAmount(ERTSResourceType Resource) const;
	int32 GetRoom(ERTSResourceType Resource) const;
	bool GetIsEmpty() const;
	/** @return Whether both bins hold a load; the little that a last cut leaves out does not count. */
	bool GetIsFull() const;
	/** @return Which bin the next load of a resource goes to; INDEX_NONE without room. */
	int32 FindBinFor(ERTSResourceType Resource) const;
	/** @return What did not fit. */
	int32 Add(ERTSResourceType Resource, int32 Amount);
	/** @return How much was taken out. */
	int32 Take(int32 BinIndex, int32 LargestAmount);
};

enum class EShieldRailCartGoal : uint8
{
	// Where harvesters come to it.
	Stop,
	CraneYard,
	Headquarters
};

/** @brief Everything that decides where a cart goes next. */
struct FShieldRailCartView
{
	const FShieldRailCartCargo* Cargo = nullptr;
	// A harvester is being unloaded, or has reserved a place beside the cart.
	bool bIsHarvesterAtCart = false;
	bool bIsHarvesterComing = false;
	double SecondsSinceLastLoad = 0.0;
	double LongestWait = 20.0;
	// Nothing when the way there is cut or another cart is there.
	int32 CraneYardRoom = 0;
	int32 HeadquartersRadixiteRoom = 0;
	int32 HeadquartersMetalRoom = 0;
};

namespace ShieldRailCartRules
{
	/** @return Whether the cart is done waiting for more. */
	bool GetIsReadyToLeave(const FShieldRailCartView& View);
	/** @return Where the load can go; the stop when nothing has room for it, where the cart goes on taking loads. */
	EShieldRailCartGoal FindGoalOfLoad(const FShieldRailCartView& View);
}
