#include "RTS_Survival/Units/Tanks/Net/RTSNetWreck.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "Engine/NetDriver.h"
#include "NiagaraFunctionLibrary.h"
#include "Engine/NetConnection.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostUnits.h"
#include "RTS_Survival/Audio/RTSVoiceLineHelpers/RTS_VoiceLineHelpers.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/AddOnArmorPanels/AddOnArmorPanelsComponent.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/CrewEscape/VehicleCrewEscapeSubsystem.h"
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckAirFallComponent.h"
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckDeathVariantSubsystem.h"
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckRolls.h"
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckWheelToss.h"

namespace TankWreckTurretToss
{
	bool GetHasComponentNamed(const AActor* Wreck, FName ComponentName);
}

namespace WreckNet
{
	constexpr uint8 TypeMask = 3;
	constexpr uint8 Cooking = 4;
	constexpr uint8 Burning = 8;
	constexpr uint8 Blast = 16;
	constexpr uint8 Toss = 32;
	constexpr uint8 Directed = 64;
	constexpr uint8 WheelDirection = 128;
	constexpr float SpeedSteps = 16.f;
	constexpr int32 SpeedMask = WheelDirection - 1;

	FVector Direction(const uint8 Flags, const uint8 Yaw)
	{
		return (Flags & Directed) ? FRotator(0., FRotator::DecompressAxisFromByte(Yaw), 0.).Vector()
			: FVector::ZeroVector;
	}

	void Dress(AActor& Wreck, const FRTSNetDressingBlock& Block, const TFunction<void(AActor*, uint8, float)>& Inner)
	{
		FRandomStream Stream(Block.Seed);
		FRandomStream WheelStream(int32(HashCombineFast(Stream.GetUnsignedInt(), Block.Seed)));
		TGuardValue<FRandomStream*> Scope(WreckRolls::Active, &Stream);
		if (Inner)
		{
			Inner(&Wreck, GetDeathVariant(Block.Variant), (Block.Flags & SpeedMask) / SpeedSteps);
		}
		// Local camera culling of a Niagara burst must never change which wheels come off.
		TGuardValue<FRandomStream*> WheelScope(WreckRolls::Active, &WheelStream);
		FWreckWheelToss::StartOnWreck(&Wreck, Direction((Block.Flags & WheelDirection) ? Directed : 0, Block.Yaw));
	}

	/** The copy of a wreck on a client; the host moves it when it falls from the air. */
	void DressCopy(AActor& Copy, const FRTSNetDressingBlock& Block, const TFunction<void(AActor*, uint8, float)>& Inner)
	{
		// Before the dressing: the death effects ask whether the wreck falls.
		UWreckAirFallComponent* const AirFall = (Block.Variant & FallsFromAir) != 0
			? UWreckAirFallComponent::AddToWreck(&Copy) : nullptr;
		Dress(Copy, Block, Inner);
		if (IsValid(AirFall))
		{
			AirFall->FollowHost();
		}
	}

	void Apply(AActor& Wreck, const FRTSNetDressingBlock& Block)
	{
		auto* const State = Wreck.GetWorld()->GetSubsystem<UWreckDeathVariantSubsystem>();
		TFunction<void(AActor*, uint8, float)> Inner;
		if (not State)
		{
			return;
		}
		if (State->PendingWreckLooks.RemoveAndCopyValue(Block.Source.Id, Inner))
		{
			DressCopy(Wreck, Block, Inner);
			return;
		}
		for (auto Entry = State->EarlyWrecks.CreateIterator(); Entry; ++Entry)
		{
			if (not Entry.Value().Copy.IsValid())
			{
				Entry.RemoveCurrent();
			}
		}
		FEarlyTankWreck& Early = State->EarlyWrecks.FindOrAdd(Block.Source.Id);
		Early.Copy = &Wreck;
		Early.Dressing = Block;
	}
}

void ATankMaster::NoteTankDeath(const ERTSDeathType DeathType)
{
	if (not (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld())))
	{
		return;
	}
	M_WreckSeed = uint16(FMath::RandRange(0, int32(MAX_uint16)));
	FRTSNetDeathLook Look;
	Look.Flags = uint8(DeathType) | (bM_DiedWhileAmmoCookingOff ? WreckNet::Cooking : 0)
		| (bM_DiedWhileEngineBurning ? WreckNet::Burning : 0)
		| (M_DiedBlastToss.GetIsSet() ? WreckNet::Blast : 0)
		| (M_TurretTossSettings.bTossTurretOnCookOffDeath ? WreckNet::Toss : 0)
		| (M_KillShotDirection.IsNearlyZero() ? 0 : WreckNet::Directed);
	const FVector& Launch = M_DiedBlastToss.GetIsSet() ? M_DiedBlastToss.SideDirection : M_KillShotDirection;
	Look.Yaw = FRotator::CompressAxisToByte(Launch.Rotation().Yaw);
	Look.Seed = M_WreckSeed;
	FRTSNetEventNotes::NoteDeath(*this, Look);
}

void ATankMaster::NetCopy_PlayDeath(const FRTSNetDeathLook& Look, const float)
{
	const ERTSDeathType DeathType = ERTSDeathType(Look.Flags & WreckNet::TypeMask);
	bM_DiedWhileAmmoCookingOff = (Look.Flags & WreckNet::Cooking) != 0;
	bM_DiedWhileEngineBurning = (Look.Flags & WreckNet::Burning) != 0;
	M_TurretTossSettings.bTossTurretOnCookOffDeath = (Look.Flags & WreckNet::Toss) != 0;
	M_KillShotDirection = WreckNet::Direction(Look.Flags, Look.Yaw);
	M_WreckSeed = Look.Seed;
	if (Look.Flags & WreckNet::Blast)
	{
		M_DiedBlastToss.SideDirection = M_KillShotDirection;
		M_DiedBlastToss.SpeedScale = 1.f;
	}
	if (not GetIsSilentDeath())
	{
		FRTS_VoiceLineHelpers::PlayUnitDeathVoiceLineOnRadio(this);
	}
	OnUnitDies_AnnouncerDeathVoiceLine();
	NetCopy_ApplyBurning(0);
	HideCrewRepairProgressBar();
	SetUnitDying();
	StopNetworkPawnParticipation();
	OnUnitDies_DisableWeapons();
	for (UAddOnArmorPanelsComponent* const AddOnArmorPanels : TInlineComponentArray<UAddOnArmorPanelsComponent*>(this))
	{
		if (not bM_IsSwallowed)
		{
			AddOnArmorPanels->BlowOffIntactPanelsOnDeath(M_KillShotDirection);
		}
	}
	if (DeathType != ERTSDeathType::Scavenging && GetCanThrowCrewOnDeath() && IsValid(DeathBlastVariant.ExtraExplosion))
	{
		// The host shows it together with the damage of the blast, which is not dealt here.
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, DeathBlastVariant.ExtraExplosion, GetActorLocation(),
			FRotator::ZeroRotator, FVector(DeathBlastVariant.ExtraExplosionScale));
	}
	OnUnitDies_WreckCameraShake(DeathType);
	OnUnitDies_ThrowCrewBodies(DeathType);
	OnUnitDies_CallBpWithWreckCapture(DeathType);
}

TFunction<void(AActor*)> ATankMaster::MakeWreckSpawnedCallback(TFunction<void(AActor*, uint8, float)> Inner,
	const uint8 Variant) const
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		auto* const State = GetWorld()->GetSubsystem<UWreckDeathVariantSubsystem>();
		const UNetDriver* const Driver = GetWorld()->GetNetDriver();
		if (State && Driver && Driver->ServerConnection)
		{
			const auto Source = FRTSNetHostUnits::GetUnitIdOfActor(*Driver->ServerConnection, *this);
			FEarlyTankWreck Early;
			if (State->EarlyWrecks.RemoveAndCopyValue(Source.Value, Early) && Early.Copy.IsValid())
			{
				WreckNet::DressCopy(*Early.Copy, Early.Dressing, Inner);
				return nullptr;
			}
			State->PendingWreckLooks.Add(Source.Value, MoveTemp(Inner));
		}
		return nullptr;
	}
	// The wreck may load async: no wreck-less crew escape for this death.
	if (M_CrewEscapeRequest.IsValid())
	{
		M_CrewEscapeRequest->bWreckSpawnPending = true;
	}
	FRTSNetDressingBlock Block;
	const bool bMatch = (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()));
	Block.Variant = Variant | (bMatch && M_AirCargoDeathVelocity.IsSet() ? WreckNet::FallsFromAir : 0);
	Block.Seed = M_WreckSeed;
	Block.Flags = M_KillShotDirection.IsNearlyZero() ? 0 : WreckNet::WheelDirection;
	if (bMatch && M_DiedBlastToss.GetIsSet())
	{
		Block.Flags |= uint8(FMath::Clamp(FMath::RoundToInt(M_DiedBlastToss.SpeedScale * WreckNet::SpeedSteps),
			0, WreckNet::SpeedMask));
	}
	Block.Yaw = FRotator::CompressAxisToByte(M_KillShotDirection.Rotation().Yaw);
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		Block.Source = FRTSNetEventNotes::AddressOf(*this);
	}
	// Read now: the tank may be destroyed before the wreck class finished loading.
	const FName HullName = Variant == WreckNet::Turret ? M_TurretTossSettings.HullComponentName :
		(Variant == WreckNet::Engine ? M_EngineFireDeathSettings.HullComponentName : M_RegularDeathSettings.HullComponentName);
	return [Inner = MoveTemp(Inner), Block, HullName, bMatch, Variant, Direction = M_KillShotDirection,
			Speed = M_DiedBlastToss.SpeedScale, Hook = M_WreckSpawnedHook, AddedHooks = M_AddedWreckSpawnedHooks,
			CrewEscape = M_CrewEscapeRequest, FallVelocity = M_AirCargoDeathVelocity](AActor* SpawnedActor)
	{
		// Before the dressing: the death effects ask whether the wreck falls.
		UWreckAirFallComponent* const AirFall = FallVelocity.IsSet()
			? UWreckAirFallComponent::AddToWreck(SpawnedActor) : nullptr;
		if (not bMatch)
		{
			if (Inner)
			{
				Inner(SpawnedActor, Variant, Speed);
			}
			FWreckWheelToss::StartOnWreck(SpawnedActor, Direction);
		}
		else if (IsValid(SpawnedActor))
		{
			// Auxiliary actors from the same collapse must not consume the hull's pending dressing.
			if (Block.Source.Id && TankWreckTurretToss::GetHasComponentNamed(SpawnedActor, HullName))
			{
				FRTSNetRemnantDressing::Set(*SpawnedActor, Block);
			}
			WreckNet::Dress(*SpawnedActor, Block, Inner);
		}
		if (Hook)
		{
			Hook(SpawnedActor);
		}
		for (const TFunction<void(AActor*)>& AddedHook : AddedHooks)
		{
			AddedHook(SpawnedActor);
		}
		// Last: the hooks above may throw the turret or add parts the hatches sit on.
		if (CrewEscape.IsValid())
		{
			UVehicleCrewEscapeSubsystem::OnWreckActorSpawned(SpawnedActor, CrewEscape.ToSharedRef());
		}
		if (IsValid(AirFall))
		{
			AirFall->StartFall(FallVelocity.GetValue());
		}
	};
}
