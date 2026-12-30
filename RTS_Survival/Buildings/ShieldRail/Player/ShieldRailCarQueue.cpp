// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailCarQueue.h"

#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/ShieldRail/DropOff/ShieldRailCartComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Magazine/ShieldRailShellCartComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBays.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTrafficComponent.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "ShieldRailDepot.h"
#include "ShieldRailPlacementTexts.h"

namespace ShieldRailCarQueuePrivate
{
	EBuildingExpansionType GetType(const FTrainingOption& Option)
	{
		return static_cast<EBuildingExpansionType>(Option.SubtypeValue);
	}

	AShieldRailBase* FindBase(const UTrainerComponent& Trainer)
	{
		return AShieldRailBase::FindForPlayer(
			Trainer.GetWorld(), FRTSPlayers::GetOwningPlayerOfActor(Trainer.GetOwner()));
	}

	/** @return Why there is no room for one more car beside those on the track and the queued ones; empty with room. */
	FText GetRoomRefusal(AShieldRailBase& Base, const EShieldRailDepotItem Item, const int32 QueuedCount)
	{
		using namespace ShieldRailPlacementTexts;
		switch (Item)
		{
		case EShieldRailDepotItem::GunCar:
			{
				const int32 Count = Base.GetTraffic()->GetGunCarCount() + QueuedCount;
				const int32 Limit = Base.GetTraffic()->GetGunCarLimit();
				return Count < Limit ? FText::GetEmpty() : GetNoRoomForCarText(Count, Limit);
			}
		case EShieldRailDepotItem::DropCart:
			{
				const int32 Limit = Base.GetCarts()->GetCartLimit();
				return Base.GetCarts()->GetCartCount() + QueuedCount < Limit ? FText::GetEmpty() : GetNoMoreCartsText(Limit);
			}
		case EShieldRailDepotItem::WheelCart:
			{
				const int32 Limit = UShieldRailCartComponent::GetWheelCartLimit();
				return Base.GetCarts()->GetWheelCartCount() + QueuedCount < Limit
					       ? FText::GetEmpty()
					       : GetNoMoreWheelCartsText(Limit);
			}
		default:
			{
				const int32 Limit = UShieldRailShellCartComponent::GetCartLimit();
				return UShieldRailShellCartComponent::FindOrAdd(Base)->GetCartCount() + QueuedCount < Limit
					       ? FText::GetEmpty()
					       : GetNoMoreShellCartsText(Limit);
			}
		}
	}

	bool TryAddCar(AShieldRailBase& Base, const EBuildingExpansionType Type)
	{
		switch (ShieldRailDepot::GetItem(Type))
		{
		case EShieldRailDepotItem::GunCar:
			return IsValid(Base.GetTraffic()->AddGunCar(ShieldRailDepot::GetGunDesign(Type)));
		case EShieldRailDepotItem::DropCart:
			return IsValid(Base.GetCarts()->AddCart());
		case EShieldRailDepotItem::WheelCart:
			return IsValid(Base.GetCarts()->AddWheelCart());
		default:
			return IsValid(UShieldRailShellCartComponent::FindOrAdd(Base)->AddCart());
		}
	}

	bool GetIsReady(const AShieldRailBase* Base)
	{
		return IsValid(Base) && IsValid(Base->GetTraffic()) && IsValid(Base->GetCarts());
	}
}

bool ShieldRailCarQueue::GetIsCar(const FTrainingOption& Option)
{
	return Option.UnitType == EAllUnitType::UNType_BuildingExpansion &&
		ShieldRailDepot::GetIsCar(ShieldRailCarQueuePrivate::GetType(Option));
}

int32 ShieldRailCarQueue::CountQueued(const TMap<FTrainingOption, int32>& QueueCounts, const EShieldRailDepotItem Item)
{
	int32 Count = 0;
	for (const TPair<FTrainingOption, int32>& Queued : QueueCounts)
	{
		const bool bIsSameKind =
			GetIsCar(Queued.Key) && ShieldRailDepot::GetItem(ShieldRailCarQueuePrivate::GetType(Queued.Key)) == Item;
		Count += bIsSameKind ? Queued.Value : 0;
	}
	return Count;
}

FText ShieldRailCarQueue::GetQueueRefusal(const UTrainerComponent& Trainer, const FTrainingOption& Option)
{
	AShieldRailBase* Base = ShieldRailCarQueuePrivate::FindBase(Trainer);
	if (not ShieldRailCarQueuePrivate::GetIsReady(Base))
	{
		return ShieldRailPlacementTexts::GetBayRefusalText(EShieldRailBayRefusal::NoHeadquarters);
	}
	int32 ActiveIndex = INDEX_NONE;
	int32 SecondsLeft = 0;
	bool bIsShort = false;
	const EShieldRailDepotItem Item = ShieldRailDepot::GetItem(ShieldRailCarQueuePrivate::GetType(Option));
	const int32 QueuedCount = CountQueued(Trainer.GetCurrentTrainingQueueState(ActiveIndex, SecondsLeft, bIsShort), Item);
	const FText Refusal = ShieldRailCarQueuePrivate::GetRoomRefusal(*Base, Item, QueuedCount);
	if (Refusal.IsEmpty() && Item == EShieldRailDepotItem::WheelCart && not Base->GetCarts()->GetHasOreAtTrack())
	{
		return ShieldRailPlacementTexts::GetNoOreText();
	}
	return Refusal;
}

EShieldRailCarDelivery ShieldRailCarQueue::Deliver(
	const UTrainerComponent& Trainer, const FTrainingOption& Option, FText& OutRefusal)
{
	AShieldRailBase* Base = ShieldRailCarQueuePrivate::FindBase(Trainer);
	if (not ShieldRailCarQueuePrivate::GetIsReady(Base))
	{
		return EShieldRailCarDelivery::Waiting;
	}
	const EBuildingExpansionType Type = ShieldRailCarQueuePrivate::GetType(Option);
	// Track may have been lost since it was queued.
	constexpr int32 NoOthers = 0;
	const FText Refusal = ShieldRailCarQueuePrivate::GetRoomRefusal(*Base, ShieldRailDepot::GetItem(Type), NoOthers);
	if (not Refusal.IsEmpty())
	{
		OutRefusal = Refusal;
		return EShieldRailCarDelivery::Refused;
	}
	return ShieldRailCarQueuePrivate::TryAddCar(*Base, Type)
		       ? EShieldRailCarDelivery::Delivered
		       : EShieldRailCarDelivery::Waiting;
}
