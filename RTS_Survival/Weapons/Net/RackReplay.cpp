// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Weapons/Net/RackReplay.h"

#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/Events/RTSNetFeedback.h"
#include "RTS_Survival/Game/Net/Events/RTSNetHostEvents.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AttachedRockets/HideableInstancedStaticMeshComponent/RTSHidableInstancedStaticMeshComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Weapons/Net/WeaponPlayers.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

namespace RTSRackReplay
{
	using FRack = URTSHidableInstancedStaticMeshComponent;
	using FRacks = TArray<FRack*, TInlineAllocator<4>>;

	void Append(const AActor& Actor, FRacks& Racks)
	{
		TInlineComponentArray<FRack*> Local(&Actor);
		Local.RemoveAll([](const FRack* Rack)
		{
			return not IsValid(Rack) || Rack->GetInstanceCount() == 0;
		});
		// Native instancers share a class. Use the source component or socket tag before generated object names.
		Local.Sort([](const FRack& Left, const FRack& Right)
		{
			const FName LeftKey = Left.ComponentTags.IsEmpty() ? Left.GetFName() : Left.ComponentTags.Last();
			const FName RightKey = Right.ComponentTags.IsEmpty() ? Right.GetFName() : Right.ComponentTags.Last();
			return LeftKey == RightKey ? Left.GetFName().LexicalLess(Right.GetFName()) : LeftKey.LexicalLess(RightKey);
		});
		for (FRack* const Rack : Local)
		{
			Racks.AddUnique(Rack);
		}
	}

	void AppendTank(const ATankMaster& Tank, FRacks& Racks)
	{
		bool bPastEnd = false;
		for (int32 Index = 0; not bPastEnd; ++Index)
		{
			const auto* const Mount = Cast<AActor>(ACPPTurretsMaster::NetMountAt(Tank, Index, &bPastEnd));
			if (IsValid(Mount))
			{
				Append(*Mount, Racks);
			}
		}
	}

	void AppendBuilding(const ABuildingExpansion& Building, FRacks& Racks)
	{
		for (int32 Index = 0; ; ++Index)
		{
			const auto* const Turret = Building.NetMountAt(Index);
			if (not IsValid(Turret))
			{
				return;
			}
			Append(*Turret, Racks);
		}
	}

	void WriteRack(const FRack& Rack, int32& Slot, const int32 Slots, const TArrayView<uint8> Out)
	{
		for (int32 Index = 0; Index < Rack.GetInstanceCount() && Slot < Slots; ++Index, ++Slot)
		{
			if (Rack.GetIsInstanceHidden(Index))
			{
				WriteHidden(Out, Slot);
			}
		}
	}

	void ApplyRack(FRack& Rack, int32& Slot, const int32 Slots, const TConstArrayView<uint8> Bytes)
	{
		for (int32 Index = 0; Index < Rack.GetInstanceCount() && Slot < Slots; ++Index, ++Slot)
		{
			const bool bHidden = Hidden(Bytes, Slot);
			if (bHidden != Rack.GetIsInstanceHidden(Index))
			{
				Rack.SetInstanceHidden(Index, bHidden);
			}
		}
	}

	int32 Gather(const AActor& Actor, FRacks& Racks)
	{
		Append(Actor, Racks);
		// A turret owns its meshes but the unit owns the network address.
		if (const auto* const Tank = Cast<ATankMaster>(&Actor))
		{
			AppendTank(*Tank, Racks);
		}
		if (const auto* const Building = Cast<ABuildingExpansion>(&Actor))
		{
			AppendBuilding(*Building, Racks);
		}
		int32 Slots = 0;
		for (const FRack* const Rack : Racks)
		{
			Slots += Rack->GetInstanceCount();
		}
		// The same deterministic prefix fits on both peers. Excess slots keep their initial presentation.
		return FMath::Min(Slots, MaxSlots);
	}

	void Proof(const AActor& Actor, const TConstArrayView<uint8> Bytes)
	{
		if (not FRTSNetCues::GetIsProofOn())
		{
			return;
		}
		const FString Value = BytesToHex(Bytes.GetData(), Bytes.Num());
		// Host polling repeats even when no visual changed.
		static TMap<TWeakObjectPtr<const AActor>, FString> Last;
		const TWeakObjectPtr<const AActor> Key(&Actor);
		if (const FString* const Previous = Last.Find(Key); Previous && *Previous == Value)
		{
			return;
		}
		for (auto It = Last.CreateIterator(); It; ++It)
		{
			if (not It.Key().IsValid())
			{
				It.RemoveCurrent();
			}
		}
		Last.Add(Key, Value);
		FRTSNetCues::Proof(&Actor, TEXT("Racks"), Value);
	}

	int32 Capture(const AActor& Actor, const TArrayView<uint8> Out)
	{
		FRacks Racks;
		const int32 Slots = Gather(Actor, Racks);
		const int32 Length = Size(Slots);
		if (not Length || Length > Out.Num())
		{
			return 0;
		}
		const bool bGuest = FRTSNetRole::GetIsConnectedClient(Actor);
		if (not bGuest && not FRTSPlayers::AreAllied(FRTSMatchSlots::Guest, FRTSPlayers::GetOwningPlayerOfActor(&Actor))
			&& not FRTSNetFeedback::Allowed(&Actor))
		{
			return 0;
		}
		FMemory::Memzero(Out.GetData(), Length);
		Out[0] = uint8(Length - Prefix);
		int32 Slot = 0;
		for (const FRack* const Rack : Racks)
		{
			WriteRack(*Rack, Slot, Slots, Out);
		}
		if (not bGuest)
		{
			Proof(Actor, Out.Left(Length));
		}
		return Length;
	}

	// Keep the received field across a mount replacement. Rejoin reads this synchronously even if
	// another Look handler is rebuilding the unit. Proof always reads the actual instances.
	using FMask = TArray<uint8, TInlineAllocator<MaxBytes>>;
	TMap<TWeakObjectPtr<const AActor>, FMask> Received;

	int32 Read(const AActor& Actor, const uint8 Field, const TArrayView<uint8> Out)
	{
		if (not FRTSNetRole::GetIsConnectedClient(Actor))
		{
			return Capture(Actor, Out);
		}
		const auto* const Mask = Received.Find(TWeakObjectPtr<const AActor>(&Actor));
		if (not Mask || Mask->Num() > Out.Num())
		{
			return 0;
		}
		FMemory::Memcpy(Out.GetData(), Mask->GetData(), Mask->Num());
		return Mask->Num();
	}

	void Show(const AActor& Actor, const TConstArrayView<uint8> Bytes)
	{
		FRacks Racks;
		const int32 Slots = Gather(Actor, Racks);
		if (Size(Slots) != Bytes.Num())
		{
			return;
		}
		int32 Slot = 0;
		for (FRack* const Rack : Racks)
		{
			ApplyRack(*Rack, Slot, Slots, Bytes);
		}
		if (FRTSNetCues::GetIsProofOn())
		{
			uint8 Shown[MaxBytes];
			const int32 Length = Capture(Actor, MakeArrayView(Shown));
			if (Length == Bytes.Num() && FMemory::Memcmp(Shown, Bytes.GetData(), Length) == 0)
			{
				Proof(Actor, MakeArrayView(Shown, Length));
			}
		}
	}

	void ForgetDestroyed()
	{
		for (auto It = Received.CreateIterator(); It; ++It)
		{
			if (not It.Key().IsValid())
			{
				It.RemoveCurrent();
			}
		}
	}

	void Apply(AActor& Actor, const TConstArrayView<uint8> Bytes, const float Late)
	{
		if (not FRTSNetRole::GetIsConnectedClient(Actor) || Bytes.Num() <= Prefix
			|| Bytes.Num() > MaxBytes || Bytes[0] != Bytes.Num() - Prefix)
		{
			return;
		}
		const TWeakObjectPtr<const AActor> Key(&Actor);
		if (not Received.Contains(Key))
		{
			ForgetDestroyed();
		}
		auto& Mask = Received.FindOrAdd(Key);
		Mask.Reset();
		Mask.Append(Bytes.GetData(), Bytes.Num());
		Show(Actor, Bytes);
	}

	void Ready(const AActor* Owner)
	{
		if (not IsValid(Owner) || not FRTSNetRole::GetIsConnectedClient(*Owner))
		{
			return;
		}
		const auto* const Mask = Received.Find(TWeakObjectPtr<const AActor>(Owner));
		if (Mask)
		{
			const FMask Snapshot = *Mask;
			Show(*Owner, MakeArrayView(Snapshot));
		}
	}

	void WeaponReady(const UWeaponState& Weapon)
	{
		if (FRTSPlayerStates::NetworkWorlds && not Received.IsEmpty())
		{
			Ready(RTSWeaponReplay::Source(Weapon).Owner);
		}
	}

	void Changed(const AActor* Owner)
	{
		if (not IsValid(Owner) || not FRTSNetRole::GetIsNetworkedMatch(Owner->GetWorld()) || FRTSNetRole::GetIsConnectedClient(*Owner))
		{
			return;
		}
		// The public health hook marks the whole source dirty, including the slow Look fields.
		if (const auto* const Root = Owner->GetRootComponent())
		{
			FRTSNetHostEvents::HealthChanged(*Root);
		}
	}

	void WeaponChanged(const UWeaponState& Weapon)
	{
		if (FRTSPlayerStates::NetworkWorlds)
		{
			Changed(RTSWeaponReplay::Source(Weapon).Owner);
		}
	}

	const bool Registered = []()
	{
		FRTSNetLookFields::Register(ERTSNetLookField::Racks, Read, Apply);
		return true;
	}();
}
