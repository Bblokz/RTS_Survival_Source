#include "RTSOwnerView.h"
#include "RTS_Survival/Game/Net/Start/RTSStartGate.h"
#include "RTS_Survival/Game/Net/Resume/RTSResumeBindings.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/BuildRadiusComp/BuildRadiusComp.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/RallyPointActor/RallyPoint.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"

#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/Players/RTSOwnerSession.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderResolver.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuManager.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

namespace RTSOwnerReadbackLog
{
	/** Test builds name the owner field the returning guest could not read back as the host sent it. */
	static bool Refuse(const TCHAR* Reason, const FOwnerKey& Key)
	{
#if RTS_WITH_MAP_TESTS
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE owner refused reason=%s field=%u address=%llu id=%u sub=%u"),
			Reason, uint32(Key.Field), Key.Address, Key.Id, Key.Sub);
#endif
		return false;
	}
}

// The HUD reads immutable catalogue and timer metadata from Frame. Read the mutable
// fields back from the objects consumed by input, command widgets and the wallet.
bool FRTSOwnerView::ObserveInstalled(FRTSMatchStart& Start, FOwnerFrame& Out) const
{
	auto* const Controller = FRTSPlayerStates::GetControllerOfPlayer(Start.World.Get(), FRTSMatchSlots::Guest);
	auto* const Stream = Start.Channel.Get();
	if (not Stream || not IsValid(Controller) || not Controller->IsLocalController())
	{
		return RTSOwnerReadbackLog::Refuse(TEXT("controller"), FOwnerKey());
	}
	const auto* const Resources = Controller->GetPlayerResourceManager();
	const auto* const Tech = Controller->GetPlayerTechManager();
	const auto* const Manager = Controller->GetGlobalAbilitiesManager();
	if (not IsValid(Resources) || not IsValid(Tech) || not IsValid(Manager))
	{
		return false;
	}
	Out = Frame;
	auto& Energy = Out.Values.FindOrAdd({EOwnerField::Energy});
	Energy.Amount = Resources->M_EnergySupply;
	Energy.Capacity = Resources->M_EnergyDemand;
	for (const auto& Pair : Frame.Values)
	{
		const auto& Key = Pair.Key;
		auto& Value = Out.Values.FindChecked(Key);
		if (Key.Field == EOwnerField::Resource)
		{
			const auto* const Slot = Resources->M_PlayerResources.Find(ERTSResourceType(Key.Id));
			if (not Slot)
			{
				return RTSOwnerReadbackLog::Refuse(TEXT("resource"), Key);
			}
			Value.Amount = Slot->Amount;
			Value.Capacity = Slot->Storage;
		}
		if (Key.Field == EOwnerField::Research && not Tech->M_ResearchedTechs.Contains(ETechnology(Key.Id)))
		{
			return RTSOwnerReadbackLog::Refuse(TEXT("research"), Key);
		}
		if (Key.Field == EOwnerField::Pending && not (Value.Timer.Duration
			? Tech->M_ResearchesInProgress.Contains(ETechnology(Key.Id))
			: Tech->M_TechnologiesWaitingForEffectLoad.Contains(ETechnology(Key.Id))))
		{
			return RTSOwnerReadbackLog::Refuse(TEXT("pending"), Key);
		}
		if (Key.Address)
		{
			auto* const Actor = Resolve(*Stream, Key.Address);
			if (not IsValid(Actor))
			{
				return RTSOwnerReadbackLog::Refuse(TEXT("missing"), Key);
			}
			if (Key.Field == EOwnerField::Headquarters && Controller->GetPlayerHq() != Actor)
			{
				return RTSOwnerReadbackLog::Refuse(TEXT("headquarters"), Key);
			}
			if (not ObserveActor(*Actor, *Stream, Key, Out))
			{
				return RTSOwnerReadbackLog::Refuse(*GetNameSafe(Actor), Key);
			}
		}
	}
	if (not ObserveGlobals(*Manager, Out))
	{
		return RTSOwnerReadbackLog::Refuse(TEXT("globals"), FOwnerKey());
	}
#if RTS_WITH_MAP_TESTS
	for (const auto& Pair : Out.Values)
	{
		const auto* const Sent = Frame.Values.Find(Pair.Key);
		if (Sent && *Sent == Pair.Value)
		{
			continue;
		}
		const auto& Got = Pair.Value;
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE owner differs field=%u address=%llu id=%u sub=%u host=%d,%d,%d,%d,%d,%llu,%u guest=%d,%d,%d,%d,%d,%llu,%u"),
			uint32(Pair.Key.Field), Pair.Key.Address, Pair.Key.Id, Pair.Key.Sub,
			Sent ? Sent->Amount : -1, Sent ? Sent->Capacity : -1, Sent ? Sent->Reserved : -1, Sent ? Sent->Income : -1,
			Sent ? Sent->Drain : -1, Sent ? Sent->Target : 0ull, Sent ? Sent->Timer.Duration : 0u,
			Got.Amount, Got.Capacity, Got.Reserved, Got.Income, Got.Drain, Got.Target, Got.Timer.Duration);
	}
#endif
	return true;
}

bool FRTSOwnerView::ObserveGlobals(const UGlobalAbilitiesManager& Manager, FOwnerFrame& Out) const
{
	const auto& Abilities = Manager.GetLoadedAbilities();
	for (auto& Pair : Out.Values)
	{
		const bool bPrice = Pair.Key.Field == EOwnerField::Price && not Pair.Key.Address;
		if (not bPrice && Pair.Key.Field != EOwnerField::Global)
		{
			continue;
		}
		const auto* const Found = Abilities.FindByPredicate([&Pair](const auto& Item)
		{
			return IsValid(Item) && uint32(Item->GetAbilityType()) == Pair.Key.Id;
		});
		if (not Found)
		{
			return false;
		}
		if (bPrice)
		{
			const auto* const Price = (*Found)->M_AbilityCosts.Costs.ResourceCosts.Find(ERTSResourceType(Pair.Key.Sub));
			if (not Price)
			{
				return false;
			}
			Pair.Value.Amount = *Price;
			continue;
		}
		Pair.Value.Reserved = int32((*Found)->M_AbilityState);
		Pair.Value.Amount = (*Found)->M_RemainingCharges;
		Pair.Value.Capacity = (*Found)->M_AbilityCosts.CoolDownTime;
	}
	return true;
}

bool FRTSOwnerView::ObserveActor(AActor& Actor, ARTSNetStateChannel& Stream, const FOwnerKey& Key, FOwnerFrame& Out) const
{
	auto& Value = Out.Values.FindChecked(Key);
	if (FRTSOrderResolver::Owner(Actor) != FRTSMatchSlots::Guest)
	{
		return false;
	}
	if (Key.Field == EOwnerField::Rally)
	{
		const auto Producers = FRTSOrderResolver::Trainers(Actor);
		const auto* const Producer = Producers.IsValidIndex(int32(Key.Id)) ? Producers[int32(Key.Id)] : nullptr;
		const auto* const Marker = IsValid(Producer) ? Producer->M_RallyPointActor.Get() : nullptr;
		constexpr double MarkerToleranceCm = 1.;
		const FVector Expected(Value.Amount, Value.Capacity, Value.Reserved);
		if (not IsValid(Marker) || not Marker->GetActorLocation().Equals(Expected, MarkerToleranceCm)
			|| (Value.Target && not Resolve(Stream, Value.Target)) || Marker->GetRallyTarget() != Resolve(Stream, Value.Target))
		{
			return false;
		}
		Value.Income = int32(Marker->GetRallyAction());
		return true;
	}
	if (Key.Field == EOwnerField::Producer)
	{
		const auto Producers = FRTSOrderResolver::Trainers(Actor);
		return Producers.IsValidIndex(int32(Key.Id)) && IsValid(Producers[int32(Key.Id)])
			&& ObserveQueue(*Producers[int32(Key.Id)], Key, Out);
	}
	if (Key.Field == EOwnerField::Ammo)
	{
		const auto Weapons = FRTSOrderResolver::Weapons(Actor);
		if (not Weapons.IsValidIndex(int32(Key.Id)) || not IsValid(Weapons[int32(Key.Id)]))
		{
			return false;
		}
		const auto* const Weapon = Weapons[int32(Key.Id)];
		if (not Weapon->HasNetMagazine())
		{
			return false;
		}
		Value.Timer = Weapon->M_NetMagazine->Timer;
		Value.Amount = Weapon->GetCurrentMagCapacity();
		Value.Capacity = Weapons[int32(Key.Id)]->GetRawWeaponData().MagCapacity;
	}
	if (Key.Field == EOwnerField::Storage)
	{
		const auto* const Storage = Actor.FindComponentByClass<UResourceDropOff>();
		const auto* const Slot = Storage ? Storage->M_ResourceDropOffCapacity.Find(ERTSResourceType(Key.Id)) : nullptr;
		if (not Slot)
		{
			return false;
		}
		Value.Amount = Slot->CurrentAmount;
		Value.Capacity = Slot->MaxCapacity;
	}
	return ObserveCommands(Actor, Stream, Key, Out);
}

bool FRTSOwnerView::ObserveCommands(AActor& Actor, ARTSNetStateChannel& Stream, const FOwnerKey& Key, FOwnerFrame& Out) const
{
	auto& Value = Out.Values.FindChecked(Key);
	if (Key.Field != EOwnerField::Price && Key.Field != EOwnerField::Choice && Key.Field != EOwnerField::Order && Key.Field != EOwnerField::Command)
	{
		return true;
	}
	auto* const Commands = Cast<ICommands>(&Actor);
	const auto* const Data = Commands ? Commands->GetIsValidCommandData() : nullptr;
	if (not IsValid(Data))
	{
		return false;
	}
	if (Key.Field == EOwnerField::Choice)
	{
		Value.Amount = Data->M_Abilities.Num();
		Value.Capacity = Data->CurrentIndex >= 0;
		return true;
	}
	if (Key.Field == EOwnerField::Order)
	{
		if (Value.Reserved < 0 || Value.Reserved >= Data->NumCommands || Value.Reserved >= Data->MAX_COMMANDS)
		{
			return false;
		}
		const auto& Order = Data->M_TCommands[Value.Reserved];
		Value.Amount = int32(Order.CommandType);
		Value.Capacity = Order.CustomType;
		Value.Income = Order.bIsAttackMove;
		auto* const Pose = Out.Values.Find({EOwnerField::OrderPose, Key.Address, Key.Id, Key.Sub});
		if (not Pose || (Value.Target && not Resolve(Stream, Value.Target)) || Order.TargetActor.Get() != Resolve(Stream, Value.Target))
		{
			return false;
		}
		Pose->Amount = FMath::RoundToInt32(Order.TargetLocation.X);
		Pose->Capacity = FMath::RoundToInt32(Order.TargetLocation.Y);
		Pose->Reserved = FMath::RoundToInt32(Order.TargetLocation.Z);
		Pose->Drain = Order.OrderKind;
		Pose->Income = FRotator::CompressAxisToShort(Order.TargetRotator.Yaw);
		Pose->Target = uint64(FRotator::CompressAxisToShort(Order.TargetRotator.Pitch))
			| (uint64(FRotator::CompressAxisToShort(Order.TargetRotator.Roll)) << 16);
		return Order.OwnerSerial == (uint64(Key.Id) | (uint64(Key.Sub) << 32));
	}
	if (not Data->M_Abilities.IsValidIndex(int32(Key.Id)))
	{
		return false;
	}
	const auto& Ability = Data->M_Abilities[int32(Key.Id)];
	if (Key.Field == EOwnerField::Price)
	{
		const auto* const Price = Ability.Costs.ResourceCosts.Find(ERTSResourceType(Key.Sub));
		if (not Price)
		{
			return false;
		}
		Value.Amount = *Price;
		return true;
	}
	Value.Amount = int32(Ability.AbilityId);
	Value.Capacity = Ability.CustomType;
	Value.Reserved = Ability.CooldownDuration;
	return true;
}

bool FRTSOwnerView::ObserveQueue(UTrainerComponent& Trainer, const FOwnerKey& Key, FOwnerFrame& Out) const
{
	auto& Flags = Out.Values.FindChecked(Key);
	Flags.Amount = Trainer.M_TrainingEnabled.bIsAbleToTrain;
	Flags.Capacity = Trainer.M_TrainingEnabled.bIsQueueOnPause;
	Flags.Reserved = int32(Trainer.M_ActiveItemShortfall);
	TArray<FTrainingQueueItem> Installed;
	FTrainingQueueItem Item;
	while (Trainer.M_TTrainingQueue.Dequeue(Item))
	{
		Installed.Add(MoveTemp(Item));
	}
	for (const auto& Copy : Installed)
	{
		Trainer.M_TTrainingQueue.Enqueue(Copy);
	}
	int32 Count = 0;
	for (auto It = M_ByActor.CreateConstKeyIterator(Key.Address); It; ++It)
	{
		const auto& Job = It.Value();
		if (Job.Field != EOwnerField::Job || Job.Sub != Key.Id)
		{
			continue;
		}
		++Count;
		auto& Value = Out.Values.FindChecked(Job);
		if (not Installed.IsValidIndex(Value.Capacity))
		{
			return false;
		}
		const auto& Actual = Installed[Value.Capacity];
		if (Actual.OwnerJob != Job.Id)
		{
			return false;
		}
		Value.Amount = int32((uint32(Actual.ItemID.UnitType) << 8) | Actual.ItemID.SubtypeValue);
		for (const auto& Cost : Actual.TotalResourceCosts)
		{
			const uint32 Sub = (Key.Id << 8) | uint8(Cost.Key);
			auto* const Paid = Out.Values.Find({EOwnerField::Paid, Key.Address, Job.Id, Sub});
			const auto* const Remaining = Actual.RemainingResourceCosts.Find(Cost.Key);
			if (not Paid || not Remaining)
			{
				return false;
			}
			Paid->Capacity = Cost.Value;
			Paid->Amount = Cost.Value - *Remaining;
		}
		Value.Reserved = Actual.WidgetIndex;
		Value.Drain = Actual.FieldDefenseId;
		Value.Income = Trainer.M_HeldOptions.Contains(Actual.ItemID);
	}
	return Count == Installed.Num() && Trainer.M_LastOwnerJob == Frame.Revision;
}
