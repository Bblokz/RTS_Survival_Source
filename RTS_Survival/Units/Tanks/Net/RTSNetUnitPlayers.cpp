#include "RTS_Survival/Units/Tanks/Net/RTSNetUnitValues.h"
#include "RTS_Survival/Weapons/Net/WeaponPlayers.h"
#include "RTS_Survival/Environment/Net/RTSNetWorldPlayers.h"
#include "RTS_Survival/MasterObjects/HealthBase/HpPawnMaster.h"

#include "RTS_Survival/Units/Tanks/Net/RTSNetWreck.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventWire.h"
#include "RTS_Survival/MasterObjects/HealthBase/HpCharacterObjectsMaster.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/ShieldComponent/ShieldComponent.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceComponent.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/Harvester/HarvesterScavenge/HarvesterScavengeComponent.h"
#include "RTS_Survival/Units/Tanks/CrewEscape/VehicleCrewEscapeSubsystem.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/Aircraft/AircraftDeath/AircraftDeathComponent.h"

namespace RTSNetUnitPlayers
{
	// Mode of a harvester: 0 still, 1 harvesting, 2 sawing a wreck apart.
	constexpr uint8 HarvesterSaws = 2;

	using Field = ERTSNetLookField;
	using Bytes = TConstArrayView<uint8>;
	using Output = TArrayView<uint8>;

	UHealthComponent* HealthOf(const AActor& Actor)
	{
		if (const auto* const Soldier = Cast<ACharacterObjectsMaster>(&Actor))
		{
			return Soldier->GetHealthComponent();
		}
		if (const auto* const Pawn = Cast<AHpPawnMaster>(&Actor))
		{
			return Pawn->GetHealthComponent();
		}
		return Actor.FindComponentByClass<UHealthComponent>();
	}

	int32 ReadPoints(const AActor& Actor, const uint8 Bit, const Output Out)
	{
		const auto* const Health = HealthOf(Actor);
		if (not IsValid(Health))
		{
			return 0;
		}
		const float Points = Field(Bit) == Field::Health ? Health->GetCurrentHealth() : Health->GetMaxHealth();
		return RTSNetUnitValues::WriteHealth(Points, Out);
	}

	template<bool bMaximum>
	void ApplyPoints(AActor& Actor, const Bytes Data, const float)
	{
		auto* const Health = HealthOf(Actor);
		const int32 Points = RTSNetUnitValues::ReadHealth(Data);
		if (IsValid(Health) && Points >= 0)
		{
			Health->NetCopy_ApplyHealth(float(Points), bMaximum);
		}
	}

	int32 ReadShield(const AActor& Actor, const uint8, const Output Out)
	{
		const auto* const Shield = Actor.FindComponentByClass<UShieldComponent>();
		if (not Shield || Out.IsEmpty())
		{
			return 0;
		}
		Out[0] = Shield->GetIsShieldActive()
			? uint8(FMath::Clamp(FMath::RoundToInt(Shield->GetShieldPercentage() * MAX_uint8), 1, int32(MAX_uint8))) : 0;
		return 1;
	}

	void ApplyShield(AActor& Actor, const Bytes Data, const float)
	{
		auto* const Shield = Actor.FindComponentByClass<UShieldComponent>();
		if (Shield && Data.Num() == 1)
		{
			Shield->NetCopy_ApplyShield(Data[0]);
		}
	}

	int32 ReadModules(const AActor& Actor, const uint8, const Output Out)
	{
		const auto* const Tank = Cast<ATankMaster>(&Actor);
		return Tank ? Tank->NetCopy_ReadModuleLook(Out) : 0;
	}

	void ApplyModules(AActor& Actor, const Bytes Data, const float)
	{
		if (auto* const Tank = Cast<ATankMaster>(&Actor))
		{
			Tank->NetCopy_ApplyModules(Data);
		}
	}

	int32 ReadBurning(const AActor& Actor, const uint8, const Output Out)
	{
		const auto* const Tank = Cast<ATankMaster>(&Actor);
		if (not Tank || Out.IsEmpty())
		{
			return 0;
		}
		Out[0] = Tank->NetCopy_ReadBurning();
		return 1;
	}

	void ApplyBurning(AActor& Actor, const Bytes Data, const float)
	{
		auto* const Tank = Cast<ATankMaster>(&Actor);
		if (Tank && Data.Num() == 1)
		{
			Tank->NetCopy_ApplyBurning(Data[0]);
		}
	}

	URTSExperienceComp* ExperienceOf(const AActor& Actor)
	{
		// Expansions already have slice 6 veterancy. Squads have their own registered reader.
		return Actor.IsA<ATankMaster>() || Actor.IsA<AAircraftMaster>()
			? Actor.FindComponentByClass<URTSExperienceComp>() : nullptr;
	}

	int32 ReadLevel(const AActor& Actor, const uint8, const Output Out)
	{
		const auto* const Experience = ExperienceOf(Actor);
		if (not Experience || Out.IsEmpty())
		{
			return 0;
		}
		Out[0] = uint8(Experience->GetCurrentLevel() + 1);
		return 1;
	}

	void ApplyLevel(AActor& Actor, const Bytes Data, const float)
	{
		auto* const Experience = ExperienceOf(Actor);
		if (not Experience || Data.Num() != 1)
		{
			return;
		}
		const int32 Level = int32(Data[0]) - 1;
		const bool bPromoted = Experience->NetCopy_ApplyLevel(Level);
		if (Level < 0)
		{
			return;
		}
		if (auto* const Tracked = Cast<ATrackedTankMaster>(&Actor))
		{
			Tracked->NetCopy_ApplyRank(Level, Experience->GetVeterancyIconSet(), bPromoted);
			return;
		}
		if (auto* const Health = HealthOf(Actor))
		{
			Health->UpdateRankIcon(Level, Experience->GetVeterancyIconSet());
		}

	}

	int32 ReadMode(const AActor& Actor, const uint8, const Output Out)
	{
		if (Out.IsEmpty())
		{
			return 0;
		}
		if (const auto* const Aircraft = Cast<AAircraftMaster>(&Actor))
		{
			return Aircraft->NetCopy_ReadFlightMode(Out);
		}
		if (const auto* const Truck = Cast<ANomadicVehicle>(&Actor))
		{
			return Truck->NetCopy_ReadNomadMode(Out);
		}
		const auto* const Tank = Cast<ATankMaster>(&Actor);
		if (not Tank)
		{
			return 0;
		}
		// PostInitializeComponents already identified harvesters. Avoid scanning every combat tank.
		if (Tank->GetHasHarvesterComponent())
		{
			const auto* const Harvester = Actor.FindComponentByClass<UHarvester>();
			if (IsValid(Harvester))
			{
				const auto* const Scavenge = Actor.FindComponentByClass<UHarvesterScavengeComponent>();
				const bool bSaws = IsValid(Scavenge)
					&& Scavenge->GetScavengeState() == EHarvesterScavengeState::Scavenging;
				Out[0] = bSaws ? HarvesterSaws : uint8(Harvester->NetCopy_ReadHarvesting());
				return 1;
			}
		}
		if (const auto* const Tracked = Cast<ATrackedTankMaster>(&Actor))
		{
			Out[0] = Tracked->NetCopy_ReadDigIn();
			return 1;
		}
		return 0;
	}

	void ApplyMode(AActor& Actor, const Bytes Data, const float LateSeconds)
	{
		if (Data.IsEmpty())
		{
			return;
		}
		if (auto* const Aircraft = Cast<AAircraftMaster>(&Actor))
		{
			Aircraft->NetCopy_ApplyFlightMode(Data);
			return;
		}
		if (auto* const Truck = Cast<ANomadicVehicle>(&Actor))
		{
			Truck->NetCopy_ApplyNomadMode(Data, LateSeconds);
			return;
		}
		if (not Actor.IsA<ATankMaster>())
		{
			return;
		}
		if (auto* const Harvester = Actor.FindComponentByClass<UHarvester>())
		{
			// The two share one animation, so what stops goes first.
			auto* const Scavenge = Actor.FindComponentByClass<UHarvesterScavengeComponent>();
			if (IsValid(Scavenge) && Data[0] != HarvesterSaws)
			{
				Scavenge->NetCopy_ShowSaw(false);
			}
			if (Harvester->NetCopy_ReadHarvesting() != (Data[0] == 1))
			{
				Harvester->NetCopy_ApplyHarvesting(Data[0] == 1);
			}
			if (IsValid(Scavenge) && Data[0] == HarvesterSaws)
			{
				Scavenge->NetCopy_ShowSaw(true);
			}
			return;
		}
		if (auto* const Tracked = Cast<ATrackedTankMaster>(&Actor))
		{
			Tracked->NetCopy_ApplyDigIn(Data[0]);
		}
	}

	int32 ReadTimer(const AActor& Actor, const uint8, const Output Out)
	{
		const auto* const Tank = Cast<ATankMaster>(&Actor);
		return Tank ? Tank->NetCopy_ReadCrewTimer(Out) : 0;
	}

	void ApplyTimer(AActor& Actor, const Bytes Data, const float LateSeconds)
	{
		if (auto* const Tank = Cast<ATankMaster>(&Actor))
		{
			Tank->NetCopy_ApplyCrewTimer(Data, LateSeconds);
		}
	}

	void PlayImpact(const FRTSNetEventPlayArgs& Args)
	{
		RTSWeaponReplay::OneShot(Args);
		FRTSNetEventBytes Reader(Args.Body, Args.NumBytes);
		if (not IsValid(Args.Target) || Reader.Take() != uint8(ERTSNetOneShot::CrashImpact))
		{
			return;
		}
		Reader.Skip(1);
		const FVector Point = Reader.ReadPoint();
		auto* const Death = Args.Target->FindComponentByClass<UAircraftDeathComponent>();
		if (Death && Reader.Good())
		{
			Death->NetCopy_CrashImpact(Point);
		}
	}

	bool Register()
	{
		FRTSNetLookFields::Register(Field::Health, ReadPoints, ApplyPoints<false>);
		FRTSNetLookFields::Register(Field::MaxHealth, ReadPoints, ApplyPoints<true>);
		FRTSNetLookFields::Register(Field::Shield, ReadShield, ApplyShield);
		FRTSNetLookFields::Register(Field::Modules, ReadModules, ApplyModules);
		FRTSNetLookFields::Register(Field::Burning, ReadBurning, ApplyBurning);
		FRTSNetLookFields::Register(Field::Level, ReadLevel, ApplyLevel);
		FRTSNetLookFields::Register(Field::Mode, ReadMode, ApplyMode);
		FRTSNetLookFields::Register(Field::Timer, ReadTimer, ApplyTimer);
		FRTSNetRemnantDressing::Register(nullptr, WreckNet::Apply);
		for (const auto Kind : {ERTSNetAddressKind::Runtime, ERTSNetAddressKind::Pawn, ERTSNetAddressKind::Map})
		{
			FRTSNetEventPlayers::Register(ERTSNetEventType::CrewEscape, Kind, UVehicleCrewEscapeSubsystem::NetCopy_PlayEscape);
		}
		FRTSNetEventPlayers::Register(ERTSNetEventType::OneShot, ERTSNetAddressKind::Pawn, PlayImpact);
		return true;
	}

	const bool Registered = Register();
}
