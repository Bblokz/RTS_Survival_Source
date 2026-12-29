// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertCommandsPart.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertDeathLink.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertSitesPart.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "UObject/UObjectIterator.h"

namespace VelbertCommandsPrivate
{
	constexpr float LookSeconds = 0.5f;
	const FName ZonePath = TEXT("dark_zone");
	const FName BridgePoint = TEXT("broken_bridge");

	FName GetBasketTag(const int32 Basket)
	{
		return UVelbertSitesPart::MakeTag(TEXT("Demeter"), Basket + 1);
	}
}

void UVelbertCommandsPart::OnBegin()
{
	if (const FVelbertPath* const Zone = GetDirector()->GetLayout().FindPath(VelbertCommandsPrivate::ZonePath))
	{
		M_Zone = Zone->Points;
	}
}

// ----- Money -----

bool UVelbertCommandsPart::GetCanPay(const TMap<ERTSResourceType, int32>& Cost) const
{
	const UPlayerResourceManager* const Resources = FRTS_Statics::GetPlayerResourceManager(this);
	return IsValid(Resources) && Resources->GetCanPayForCost(Cost) == EPlayerError::Error_None;
}

bool UVelbertCommandsPart::Pay(const TMap<ERTSResourceType, int32>& Cost) const
{
	UPlayerResourceManager* const Resources = FRTS_Statics::GetPlayerResourceManager(this);
	return IsValid(Resources) && Resources->PayForCosts(Cost);
}

const TMap<ERTSResourceType, int32>& UVelbertCommandsPart::GetDummyCost() const
{
	return GetDirector()->GetTuning().World.DummyCost;
}

const TMap<ERTSResourceType, int32>& UVelbertCommandsPart::GetBridgeCost() const
{
	return GetDirector()->GetTuning().World.BridgeCost;
}

// ----- Switches -----

void UVelbertCommandsPart::OrderBlackout(const bool bIsDark)
{
	GetDirector()->EditRules().OrderBlackout(bIsDark);
}

EVelbertRefusal UVelbertCommandsPart::AskSwitchLie(const int32 Lie) const
{
	if (not GetDirector()->GetState().GetIsSiteDone(EVelbertSite::ControlBunker))
	{
		return EVelbertRefusal::NoPanel;
	}
	return GetDirector()->GetRules().GetCanSwitchLie(Lie) ? EVelbertRefusal::None : EVelbertRefusal::NotNow;
}

bool UVelbertCommandsPart::SwitchLie(const int32 Lie, const bool bIsLit)
{
	return GetDirector()->EditRules().SwitchLie(Lie, bIsLit);
}

EVelbertRefusal UVelbertCommandsPart::AskRaiseDummy(const int32 Lie, const int32 Dummy) const
{
	if (const EVelbertRefusal Refusal = AskSwitchLie(Lie); Refusal != EVelbertRefusal::None)
	{
		return Refusal;
	}
	if (not GetDirector()->GetRules().GetCanRaiseDummy(Lie, Dummy))
	{
		return EVelbertRefusal::NotNow;
	}
	return GetCanPay(GetDummyCost()) ? EVelbertRefusal::None : EVelbertRefusal::TooExpensive;
}

bool UVelbertCommandsPart::RaiseDummy(const int32 Lie, const int32 Dummy)
{
	if (AskRaiseDummy(Lie, Dummy) != EVelbertRefusal::None || not Pay(GetDummyCost()))
	{
		return false;
	}
	return GetDirector()->EditRules().RaiseDummy(Lie, Dummy);
}

// ----- Bridge -----

EVelbertRefusal UVelbertCommandsPart::AskMendBridge() const
{
	const FVelbertState& State = GetDirector()->GetState();
	if (State.bIsBridgeMended || State.GetIsOver())
	{
		return EVelbertRefusal::NotNow;
	}
	FVector Bridge;
	const float Radius = GetDirector()->GetTuning().World.BridgeRadius;
	const bool bIsSomebodyThere = GetDirector()->TryGetGround(VelbertCommandsPrivate::BridgePoint, Bridge)
		&& GetDirector()->GetSites()->CountUnits(UVelbertSitesPart::HumanPlayer, Bridge, Radius) > 0;
	if (not bIsSomebodyThere)
	{
		return EVelbertRefusal::NobodyThere;
	}
	return GetCanPay(GetBridgeCost()) ? EVelbertRefusal::None : EVelbertRefusal::TooExpensive;
}

bool UVelbertCommandsPart::MendBridge()
{
	if (AskMendBridge() != EVelbertRefusal::None || not Pay(GetBridgeCost()))
	{
		return false;
	}
	GetDirector()->EditRules().NoteBridgeMended();
	return true;
}

// ----- Baskets of the Purple Death -----

bool UVelbertCommandsPart::GetHasBasket(const int32 Basket) const
{
	const FVelbertState& State = GetDirector()->GetState();
	return State.GetActiveLie() == Basket && State.GetIsSiteDone(EVelbertSite::ControlBunker)
		&& IsValid(GetDirector()->FindTagged(VelbertCommandsPrivate::GetBasketTag(Basket)));
}

bool UVelbertCommandsPart::GetIsBasketLit(const int32 Basket) const
{
	const TArray<bool>& Baskets = GetDirector()->GetState().LitBaskets;
	return Baskets.IsValidIndex(Basket) && Baskets[Basket];
}

bool UVelbertCommandsPart::SwitchBasket(const int32 Basket, const bool bIsLit)
{
	AActor* const Actor = GetDirector()->FindTagged(VelbertCommandsPrivate::GetBasketTag(Basket));
	return GetHasBasket(Basket) && VelbertDeathLink::SetBasketLit(Actor, bIsLit);
}

void UVelbertCommandsPart::Match(const FVelbertState& State, const bool bInstant)
{
	if (not bInstant)
	{
		return;
	}
	// A checkpoint: the baskets of earlier stages are burnt out.
	constexpr int32 DeadHusk = 3;
	for (int32 Index = 0; Index < FVelbertState::BasketCount; ++Index)
	{
		const bool bIsBehind = State.Lies[Index].bHasFallen || State.bIsLieBroken;
		GetDirector()->SetTaggedState(VelbertCommandsPrivate::GetBasketTag(Index), bIsBehind ? DeadHusk : 0, bInstant);
	}
}

void UVelbertCommandsPart::Hear(const FVelbertEvent& Event)
{
	if (Event.Type == EVelbertEventType::ColumnAnnounced)
	{
		VelbertDeathLink::EndAll(*GetWorld());
	}
	if (Event.Type == EVelbertEventType::BlackoutChanged)
	{
		MatchProduction();
	}
}

// ----- Production in the dark valley -----

bool UVelbertCommandsPart::GetIsInZone(const FVector& Place) const
{
	bool bIsInside = false;
	for (int32 Index = 0, Last = M_Zone.Num() - 1; Index < M_Zone.Num(); Last = Index++)
	{
		const FVector2D& Corner = M_Zone[Index];
		const FVector2D& Before = M_Zone[Last];
		const bool bCrosses = (Corner.Y > Place.Y) != (Before.Y > Place.Y)
			&& Place.X < (Before.X - Corner.X) * (Place.Y - Corner.Y) / (Before.Y - Corner.Y) + Corner.X;
		bIsInside = bCrosses ? not bIsInside : bIsInside;
	}
	return bIsInside;
}

void UVelbertCommandsPart::Step(const float Seconds)
{
	M_UntilNext -= Seconds;
	if (M_UntilNext > 0.f)
	{
		return;
	}
	M_UntilNext = VelbertCommandsPrivate::LookSeconds;
	MatchProduction();
}

void UVelbertCommandsPart::LetGo()
{
	for (const TWeakObjectPtr<UTrainerComponent>& Trainer : M_Held)
	{
		if (Trainer.IsValid())
		{
			Trainer->SetPauseQueue(false);
		}
	}
	M_Held.Reset();
}

void UVelbertCommandsPart::MatchProduction()
{
	const FVelbertState& State = GetDirector()->GetState();
	if (not State.bIsDark || State.GetIsOver())
	{
		LetGo();
		return;
	}
	for (TObjectIterator<UTrainerComponent> It; It; ++It)
	{
		const AActor* const Building = It->GetWorld() == GetWorld() ? It->GetOwner() : nullptr;
		const bool bIsOurs = IsValid(Building)
			&& FRTSPlayers::GetOwningPlayerOfActor(Building) == UVelbertSitesPart::HumanPlayer;
		// A queue that the player has paused stays the player's. One that is held already is held again: an order into an empty queue starts its clock
		// although it is paused, and the clock counts whole seconds, so nothing is trained between two looks.
		const bool bIsHeld = M_Held.Contains(*It);
		if (bIsOurs && GetIsInZone(Building->GetActorLocation()) && (bIsHeld || not It->GetIsPaused()))
		{
			It->SetPauseQueue(true);
			M_Held.Add(*It);
		}
	}
}
