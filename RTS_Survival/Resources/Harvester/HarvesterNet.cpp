#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/Harvester/HarvesterInterface/HarvesterInterface.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/Events/RTSNetFeedback.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Resources/Harvester/HarvesterScavenge/HarvesterScavengeComponent.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "TimerManager.h"

/** What a harvester carries and what a building stores, with the harvester's unload bar. */
struct FRTSNetStock
{
	// Its length, the resource the harvester works on, and the unload bar. Then the slots.
	static constexpr int32 HeaderBytes = 3;
	static constexpr int32 SlotBytes = 5;
	static constexpr int32 MaxSlots = 5;
	static constexpr uint8 NoUnloadBar = MAX_uint8;
	// The bar moves in steps this fine; each step is one message.
	static constexpr float UnloadSteps = 40.f;
	using FSlots = TMap<ERTSResourceType, FHarvesterCargoSlot>;

	static void PutNumber(const TArrayView<uint8> Out, const int32 At, const int32 Value)
	{
		const uint16 Sent = uint16(FMath::Clamp(Value, 0, int32(MAX_uint16)));
		Out[At] = uint8(Sent);
		Out[At + 1] = uint8(Sent >> 8);
	}

	static int32 TakeNumber(const TConstArrayView<uint8> Bytes, const int32 At)
	{
		return Bytes[At] | (int32(Bytes[At + 1]) << 8);
	}

	static int32 Pack(const FSlots& Slots, const ERTSResourceType Works, const float Unload, const TArrayView<uint8> Out)
	{
		TArray<ERTSResourceType> Types;
		Slots.GetKeys(Types);
		// The two games may have filled the map in another order.
		Types.Sort([](const ERTSResourceType A, const ERTSResourceType B) { return uint8(A) < uint8(B); });
		Types.SetNum(FMath::Min(Types.Num(), MaxSlots));
		const int32 Size = HeaderBytes + Types.Num() * SlotBytes;
		if (Types.IsEmpty() || Out.Num() < Size)
		{
			return 0;
		}
		Out[0] = uint8(Size - 1);
		Out[1] = uint8(Works);
		Out[2] = Unload < 0.f ? NoUnloadBar : uint8(FMath::RoundToInt32(FMath::Clamp(Unload, 0.f, 1.f) * UnloadSteps));
		for (int32 Index = 0; Index < Types.Num(); ++Index)
		{
			const int32 At = HeaderBytes + Index * SlotBytes;
			const FHarvesterCargoSlot& Slot = Slots[Types[Index]];
			Out[At] = uint8(Types[Index]);
			PutNumber(Out, At + 1, Slot.CurrentAmount);
			PutNumber(Out, At + 3, Slot.MaxCapacity);
		}
		return Size;
	}

	static int32 Read(const AActor& Actor, const uint8, const TArrayView<uint8> Out)
	{
		// What an unseen enemy carries is nothing the guest may know.
		if (not FRTSNetRole::GetIsConnectedClient(Actor)
			&& not FRTSPlayers::AreAllied(FRTSMatchSlots::Guest, FRTSPlayers::GetOwningPlayerOfActor(&Actor))
			&& not FRTSNetFeedback::Allowed(&Actor))
		{
			return 0;
		}
		if (const auto* const Harvester = Actor.FindComponentByClass<UHarvester>())
		{
			return Pack(Harvester->M_CargoSpace, Harvester->M_TargetResourceType, Harvester->NetCopy_GetUnloadFill(), Out);
		}
		const auto* const Store = Actor.FindComponentByClass<UResourceDropOff>();
		constexpr float NeverUnloads = -1.f;
		return Store ? Pack(Store->M_ResourceDropOffCapacity, ERTSResourceType::Resource_None, NeverUnloads, Out) : 0;
	}

	/** @brief Writes one received slot. @return Whether its fill changed. */
	static bool Fill(FSlots& Slots, const TConstArrayView<uint8> Bytes, ERTSResourceType& OutType)
	{
		OutType = ERTSResourceType(Bytes[0]);
		FHarvesterCargoSlot& Slot = Slots.FindOrAdd(OutType, FHarvesterCargoSlot(OutType, 0));
		const int32 Before = Slot.GetPercentageFilled();
		Slot.CurrentAmount = TakeNumber(Bytes, 1);
		Slot.MaxCapacity = TakeNumber(Bytes, 3);
		return Slot.GetPercentageFilled() != Before;
	}

	static void ShowHarvester(UHarvester& Harvester, const TConstArrayView<uint8> Bytes)
	{
		Harvester.M_TargetResourceType = ERTSResourceType(Bytes[1]);
		for (int32 At = HeaderBytes; At < Bytes.Num(); At += SlotBytes)
		{
			ERTSResourceType Type;
			if (Fill(Harvester.M_CargoSpace, Bytes.Slice(At, SlotBytes), Type) && Harvester.GetIsValidOwnerHarvesterInterface())
			{
				Harvester.M_IOwnerHarvesterInterface->OnResourceStorageChanged(Harvester.GetPercentageCapacityFilled(Type), Type);
			}
		}
		Harvester.NetCopy_ShowUnloadFill(Bytes[2] == NoUnloadBar ? -1.f : Bytes[2] / UnloadSteps);
	}

	static void Apply(AActor& Actor, const TConstArrayView<uint8> Bytes, const float)
	{
		if (Bytes.Num() <= HeaderBytes || Bytes.Num() != Bytes[0] + 1 || (Bytes.Num() - HeaderBytes) % SlotBytes != 0
			|| not FRTSNetRole::GetIsConnectedClient(Actor))
		{
			return;
		}
		if (auto* const Harvester = Actor.FindComponentByClass<UHarvester>())
		{
			ShowHarvester(*Harvester, Bytes);
			return;
		}
		auto* const Store = Actor.FindComponentByClass<UResourceDropOff>();
		if (not IsValid(Store))
		{
			return;
		}
		for (int32 At = HeaderBytes; At < Bytes.Num(); At += SlotBytes)
		{
			ERTSResourceType Type;
			Fill(Store->M_ResourceDropOffCapacity, Bytes.Slice(At, SlotBytes), Type);
			// Always: the owner's own numbers may have come first, and those do not move the piles.
			Store->UpdateDropOffVisuals(Type);
		}
	}
};

namespace
{
	const bool StockRegistered = []
	{
		FRTSNetLookFields::Register(ERTSNetLookField::Stock, FRTSNetStock::Read, FRTSNetStock::Apply);
		return true;
	}();
}

void UHarvester::NetCopy_ShowUnloadFill(const float Fill)
{
	if (Fill < 0.f)
	{
		if (M_UnloadProgress.bIsActive)
		{
			StopUnloadProgressBar();
		}
		return;
	}
	if (not M_UnloadProgress.bIsActive)
	{
		StopUnloadProgressBar();
		M_UnloadProgress.bIsActive = true;
		const AActor* const Owner = GetOwner();
		if (auto* const Health = IsValid(Owner) ? Owner->FindComponentByClass<UHealthComponent>() : nullptr)
		{
			Health->SetHealthBarForcedVisible(true);
			M_UnloadProgress.ForcedHealthComponent = Health;
		}
	}
	M_UnloadProgress.Fill = Fill;
	ShowUnloadProgressFill();
}

bool UHarvester::NetCopy_ReadHarvesting() const
{
	if (bM_NetHarvesting)
	{
		return true;
	}
	const UWorld* const World = GetWorld();
	return World && World->GetTimerManager().IsTimerActive(M_HarvestAnimationWatchdog);
}

void UHarvester::NetCopy_RepeatHarvesting()
{
	UWorld* const World = GetWorld();
	if (not bM_NetHarvesting || not IsValid(World))
	{
		return;
	}
	// Next tick: the Blueprint is still finishing the last montage and clears its saw sound and sparks right after this.
	World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		if (bM_NetHarvesting && GetIsValidOwnerHarvesterInterface())
		{
			M_IOwnerHarvesterInterface->Execute_PlayHarvesterAnimation(GetOwner());
			FRTSNetCues::ProofSome(GetOwner(), TEXT("harvest_repeat"));
		}
	}));
}

void UHarvester::NetCopy_ApplyHarvesting(const bool bWorking)
{
	if (not GetIsValidOwnerHarvesterInterface())
	{
		return;
	}
	bM_NetHarvesting = bWorking;
	SetOwnerKeepsMontagesTicking(bWorking);
	OnHarvestAnimation.Broadcast(bWorking);
	if (bWorking)
	{
		M_IOwnerHarvesterInterface->Execute_PlayHarvesterAnimation(GetOwner());
		return;
	}
	M_IOwnerHarvesterInterface->Execute_StopHarvesterAnimation(GetOwner());
}
