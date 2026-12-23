#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventTypes.h"

#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Behaviours/Derived/Damage/AmmoCookOff/AmmoCookOffBehaviour.h"
#include "RTS_Survival/Behaviours/Derived/Damage/TankEngineFire/TankEngineFireBehaviour.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/AddOnArmorPanels/AddOnArmorPanelsComponent.h"

namespace RTSNetVehicleDamage
{
	constexpr uint8 Fire = 1;
	constexpr uint8 CookOff = 2;
	constexpr uint8 FuelFireBit = 4;
	constexpr uint8 Leak = 8;

	void SetEffect(UBehaviourComp& Behaviours, const TSubclassOf<UBehaviour> Effect, const bool bActive)
	{
		if (not Effect || (Behaviours.GetBehaviourByClass(Effect) != nullptr) == bActive)
		{
			return;
		}
		if (bActive)
		{
			// Only the next host state or death ends a copy's effect.
			Behaviours.AddBehaviourWithDuration(Effect, MAX_flt);
			return;
		}
		Behaviours.RemoveBehaviour(Effect);
	}

	float DecodeShare(const uint8 Packed, const EVehicleModuleTypes Type)
	{
		using namespace VehicleModuleBalance;
		constexpr uint8 MaxShare = 63;
		const float Fraction = float(Packed >> 2) / MaxShare;
		const EVehicleModuleState State = EVehicleModuleState(Packed & 3);
		if (GetModuleStateForHealth01(Type, Fraction) == State)
		{
			return Fraction;
		}
		// Quantisation must never repair a failed module or destroy a damaged one.
		constexpr float Margin = 0.0001f;
		if (State == EVehicleModuleState::Damaged)
		{
			return FMath::Clamp(Fraction, GetDestroyedHealthThreshold01(Type) + Margin, CompletedHealth01 - Margin);
		}
		return State == EVehicleModuleState::Healthy ? CompletedHealth01 :
			FMath::Max(0.f, GetDestroyedHealthThreshold01(Type) - Margin);
	}
}

void ATankMaster::SetIsEngineBurning(const bool bIsBurning)
{
	bM_IsEngineBurning = bIsBurning;
	if (not bIsBurning)
	{
		bM_NetFuelFire = false;
		bM_NetFuelLeak = false;
	}
}

uint8 ATankMaster::NetCopy_ReadBurning() const
{
	return (bM_IsEngineBurning ? RTSNetVehicleDamage::Fire : 0)
		| (bM_NetFuelFire ? RTSNetVehicleDamage::FuelFireBit : 0)
		| (bM_NetFuelLeak ? RTSNetVehicleDamage::Leak : 0)
		| (bM_IsAmmoCookingOff ? RTSNetVehicleDamage::CookOff : 0);
}

void ATankMaster::NetCopy_ApplyBurning(const uint8 Flags)
{
	using namespace RTSNetVehicleDamage;
	if (not bM_AreVehicleModulesInitialized)
	{
		M_PendingBurning = Flags;
		return;
	}
	const bool bWasWatching = bM_ReceivedBurning;
	bM_ReceivedBurning = true;
	if (not IsUnitAlive() || NetCopy_ReadBurning() == Flags || not GetIsValidBehaviourComponent())
	{
		return;
	}
	if (bWasWatching && (Flags & Fire) && not bM_IsEngineBurning)
	{
		ShowModuleFirePopup((Flags & FuelFireBit) ? TEXT("FUEL FIRE") : TEXT("ENGINE FIRE"));
	}
	if (bWasWatching && (Flags & CookOff) && not bM_IsAmmoCookingOff)
	{
		ShowModuleFirePopup(TEXT("AMMO COOK OFF"));
	}
	bM_NetFuelLeak = (Flags & Leak) != 0;
	bM_NetFuelFire = (Flags & FuelFireBit) != 0;
	SetEffect(*BehaviourComponent, GetEngineFireBehaviourClass(), (Flags & Fire) != 0);
	SetEffect(*BehaviourComponent, GetAmmoCookOffBehaviourClass(), (Flags & CookOff) != 0);
	bM_IsEngineBurning = (Flags & Fire) != 0;
	bM_IsAmmoCookingOff = (Flags & CookOff) != 0;
}

void ATankMaster::NetCopy_ApplyModules(const TConstArrayView<uint8> Bytes)
{
	if (not IsUnitAlive() || Bytes.IsEmpty() || Bytes.Num() != Bytes[0] + 1
		|| Bytes.Num() > FRTSNetEvent::Capacity)
	{
		return;
	}
	if (not bM_AreVehicleModulesInitialized)
	{
		M_NetModuleBytes.Reset();
		M_NetModuleBytes.Append(Bytes.GetData(), Bytes.Num());
		return;
	}
	if (not GetIsValidModuleArmor())
	{
		return;
	}
	// The public import path calls SetModuleHealth for each installed slot and commits one batch.
	FVehicleModuleSaveData State = M_ModuleArmor->ExportModuleState();
	if (State.Modules.Num() != Bytes[0])
	{
		return;
	}
	FModuleChangeBatch Changes;
	for (int32 Index = 0; Index < State.Modules.Num(); ++Index)
	{
		auto& Module = State.Modules[Index];
		const auto Old = M_ModuleArmor->GetModuleSnapshot(Module.ModuleId);
		Module.HealthFraction = RTSNetVehicleDamage::DecodeShare(Bytes[Index + 1], Module.Type);
		const auto NewState = VehicleModuleBalance::GetModuleStateForHealth01(Module.Type, Module.HealthFraction);
		if (Old.State == NewState)
		{
			continue;
		}
		FModuleStateChange Change;
		Change.ModuleId = Module.ModuleId;
		Change.SlotIndex = M_ModuleArmor->GetModuleSlotById(Module.ModuleId);
		Change.Type = Module.Type;
		Change.PreviousState = Old.State;
		Change.NewState = NewState;
		Change.MaxHp = Old.MaxHp;
		Change.CurrentHp = Old.MaxHp * Module.HealthFraction;
		Changes.AddOrMerge(Change);
	}
	if (not M_ModuleArmor->ImportModuleState(State) || not IsUnitAlive())
	{
		return;
	}
	if (not Changes.IsEmpty())
	{
		M_ModuleArmor->ShowModuleStateChangePopups(Changes);
		AnnounceModuleTransitions(Changes);
		PublishModuleBlueprintEvents(Changes);
	}
	// A hit takes plates off without changing the state of their zone, which stays damaged until the last one goes.
	for (UAddOnArmorPanelsComponent* const AddOnArmorPanels : TInlineComponentArray<UAddOnArmorPanelsComponent*>(this))
	{
		AddOnArmorPanels->SyncAllZonesFromModuleState(true);
	}
}

int32 ATankMaster::NetCopy_ReadModuleLook(const TArrayView<uint8> Out) const
{
	if (not bM_AreVehicleModulesInitialized || not GetIsValidModuleArmor())
	{
		return 0;
	}
	const uint32 Revision = M_ModuleArmor->GetModuleChangeCounter();
	if (M_NetModuleBytes.IsEmpty() || Revision != M_NetModuleRevision)
	{
		const int32 Size = M_ModuleArmor->NetCopy_ReadModules(Out);
		if (Size <= 0 || Size > Out.Num())
		{
			return 0;
		}
		M_NetModuleRevision = Revision;
		M_NetModuleBytes.Reset();
		M_NetModuleBytes.Append(Out.GetData(), Size);
		return Size;
	}
	if (Out.Num() < M_NetModuleBytes.Num())
	{
		return 0;
	}
	FMemory::Memcpy(Out.GetData(), M_NetModuleBytes.GetData(), M_NetModuleBytes.Num());
	return M_NetModuleBytes.Num();
}

void ATankMaster::NetCopy_FlushModuleLook()
{
	const TArray<uint8> Pending = MoveTemp(M_NetModuleBytes);
	if (not Pending.IsEmpty())
	{
		NetCopy_ApplyModules(Pending);
	}
	NetCopy_ApplyBurning(M_PendingBurning);
}
