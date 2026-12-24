// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetAmmoBar.h"

#include "Components/WidgetComponent.h"
#include "Containers/StaticArray.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetFeedback.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/Healthbar/AmmoHealthBar/UW_AmmoHealthBar.h"

namespace RTSNetAmmoBar
{
	using FCount = TStaticArray<uint8, Size>;

	// Host: what was logged last. Client: what arrived last, kept because a rejoin reads it back
	// even while the bar has no icon yet.
	TMap<TWeakObjectPtr<const AActor>, FCount> Counts;

	UW_AmmoHealthBar* FindBar(const AActor& Actor)
	{
		TInlineComponentArray<UWidgetComponent*> Widgets(&Actor);
		for (const UWidgetComponent* const Widget : Widgets)
		{
			auto* const Bar = IsValid(Widget) ? Cast<UW_AmmoHealthBar>(Widget->GetUserWidgetObject()) : nullptr;
			if (IsValid(Bar))
			{
				return Bar;
			}
		}
		return nullptr;
	}

	/** @return Whether this count is new. */
	bool Remember(const AActor& Actor, const TConstArrayView<uint8> Bytes)
	{
		const TWeakObjectPtr<const AActor> Key(&Actor);
		if (FCount* const Known = Counts.Find(Key))
		{
			const bool bSame = (*Known)[0] == Bytes[0] && (*Known)[1] == Bytes[1];
			(*Known)[0] = Bytes[0];
			(*Known)[1] = Bytes[1];
			return not bSame;
		}
		for (auto It = Counts.CreateIterator(); It; ++It)
		{
			if (not It.Key().IsValid())
			{
				It.RemoveCurrent();
			}
		}
		FCount& Added = Counts.Add(Key);
		Added[0] = Bytes[0];
		Added[1] = Bytes[1];
		return true;
	}

	void Proof(const AActor& Actor, const TConstArrayView<uint8> Bytes)
	{
		FRTSNetCues::Proof(&Actor, TEXT("Ammo"), FString::Printf(TEXT("%d/%d"), int32(Bytes[0]), int32(Bytes[1])));
	}

	int32 ReadHost(const AActor& Actor, const TArrayView<uint8> Out)
	{
		const UW_AmmoHealthBar* const Bar = FindBar(Actor);
		int32 Rounds = 0;
		int32 Capacity = 0;
		if (not Bar || not Bar->GetShownMagazine(Rounds, Capacity))
		{
			return 0;
		}
		// The rounds left in an unseen enemy would tell the guest that it is firing.
		if (not FRTSPlayers::AreAllied(FRTSMatchSlots::Guest, FRTSPlayers::GetOwningPlayerOfActor(&Actor))
			&& not FRTSNetFeedback::Allowed(&Actor))
		{
			return 0;
		}
		Pack(Out, Rounds, Capacity);
		if (FRTSNetCues::GetIsProofOn() && Remember(Actor, Out.Left(Size)))
		{
			Proof(Actor, Out);
		}
		return Size;
	}

	int32 Read(const AActor& Actor, const uint8 Field, const TArrayView<uint8> Out)
	{
		if (Out.Num() < Size)
		{
			return 0;
		}
		if (not FRTSNetRole::GetIsConnectedClient(Actor))
		{
			return ReadHost(Actor, Out);
		}
		const FCount* const Known = Counts.Find(TWeakObjectPtr<const AActor>(&Actor));
		if (not Known)
		{
			return 0;
		}
		Out[0] = (*Known)[0];
		Out[1] = (*Known)[1];
		return Size;
	}

	void Show(UW_AmmoHealthBar& Bar, const AActor& Actor, const TConstArrayView<uint8> Bytes)
	{
		if (Bar.NetCopy_ShowMagazine(Bytes[0], Bytes[1]))
		{
			Proof(Actor, Bytes);
		}
	}

	void Apply(AActor& Actor, const TConstArrayView<uint8> Bytes, const float Late)
	{
		if (Bytes.Num() != Size || Bytes[1] == 0 || Bytes[0] > Bytes[1] || not FRTSNetRole::GetIsConnectedClient(Actor))
		{
			return;
		}
		Remember(Actor, Bytes);
		if (UW_AmmoHealthBar* const Bar = FindBar(Actor))
		{
			Show(*Bar, Actor, Bytes);
		}
	}

	void Ready(UW_AmmoHealthBar& Bar, const AActor* Owner)
	{
		const FCount* const Known = IsValid(Owner) ? Counts.Find(TWeakObjectPtr<const AActor>(Owner)) : nullptr;
		if (Known)
		{
			const FCount Count = *Known;
			Show(Bar, *Owner, MakeArrayView(Count.GetData(), Size));
		}
	}

	const bool Registered = []()
	{
		FRTSNetLookFields::Register(ERTSNetLookField::Magazine, Read, Apply);
		return true;
	}();
}
