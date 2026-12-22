#include "RTSGuestViewPlayCheck.h"

#if RTS_WITH_MAP_TESTS
#include "Engine/World.h"
#include "EngineUtils.h"
#include "UObject/UnrealType.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventTypes.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/TurretSwapComponent/TurretSwapComp.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/RifleGrenadeVolley/RifleGrenadeVolleyAimAbilityComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/Net/RTSNetFittings.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace RTSGuestViewParts
{
	using EUnit = EGuestFixture;
	using EExpansion = EBuildingExpansionType;

	constexpr ETechnology Kits[] =
	{
		ETechnology::Tech_LightTank_RadixiteArmor,
		ETechnology::Tech_FieldKit_SperberNightSight,
		ETechnology::Tech_FieldKit_HatchGunnerMG42,
		ETechnology::Tech_FieldKit_RifleGrenadeGunner
	};

	bool Ready(const UPlayerTechManager& Manager)
	{
		for (const auto Kit : Kits)
		{
			if (not Manager.HasTechResearched(Kit))
			{
				return false;
			}
		}
		return true;
	}

	int32 GrantKits(UPlayerTechManager& Manager)
	{
		int32 Requested = 0;
		for (const auto Kit : Kits)
		{
			if (Manager.GetIsTechnologyResearchedOrPending(Kit))
			{
				continue;
			}
			Manager.OnTechResearched(Kit);
			++Requested;
		}
		return Requested;
	}

	bool Fleet(FGuestViewSeat& Seat, UWorld& World, const bool bNew)
	{
		const bool bLight = Seat.Tank(World, bNew ? EUnit::NewLight : EUnit::Light, ETankSubtype::Tank_Pz38t);
		const bool bPanther = Seat.Tank(World, bNew ? EUnit::NewPanther : EUnit::Panther, ETankSubtype::Tank_PantherG);
		const bool bAssault = Seat.Tank(World, bNew ? EUnit::NewAssault : EUnit::Assault, ETankSubtype::Tank_Stug);
		return bLight && bPanther && bAssault;
	}

	bool Fitted(const AActor* const Unit, const uint8 Hull, const uint8 Mount)
	{
		if (not IsValid(Unit))
		{
			return false;
		}
		RTSNetFittings::FLayout Layout;
		const auto Bytes = FGuestViewSeat::Look(*Unit, ERTSNetLookField::Fittings);
		if (not Layout.Unpack(Bytes) || (Layout.Flags & Hull) != Hull)
		{
			return false;
		}
		return Layout.Slots.ContainsByPredicate([Mount](const RTSNetFittings::FSlot& Slot)
		{
			return (Slot.Flags & Mount) == Mount;
		});
	}

	bool Complete(const FGuestViewSeat& Seat, const bool bNew)
	{
		const auto* const Light = Seat.Live(bNew ? EUnit::NewLight : EUnit::Light);
		const auto* const Panther = Seat.Live(bNew ? EUnit::NewPanther : EUnit::Panther);
		const auto* const Assault = Seat.Live(bNew ? EUnit::NewAssault : EUnit::Assault);
		return Fitted(Light, RTSNetFittings::Armor, RTSNetFittings::Rider)
			&& Fitted(Panther, 0, RTSNetFittings::Lamp) && Fitted(Assault, 0, RTSNetFittings::Rider)
			&& IsValid(Assault->FindComponentByClass<URifleGrenadeVolleyAimAbilityComponent>());
	}

	// A lobby variant may change the mounts. Inspect the seat's actual Flak classes before spawning one.
	constexpr EExpansion Positions[] =
	{
		EExpansion::BXT_88mmFlak, EExpansion::BTX_GerFlak88Pit, EExpansion::BTX_GerFlak88Bunker,
		EExpansion::BXT_GerFLakBunker, EExpansion::BTX_37mmFlak, EExpansion::BTX_GerFlak37Pit
	};
	constexpr ETankSubtype Vehicles[] =
	{
		ETankSubtype::Tank_PzIII_AA, ETankSubtype::Tank_Sdkfz9_37mm, ETankSubtype::Tank_Sdkfz_7_Flakvierling,
		ETankSubtype::Tank_Sdkfz_140, ETankSubtype::Tank_KeugelT38, ETankSubtype::Tank_Jaguar
	};
	constexpr int32 FirstTank = UE_ARRAY_COUNT(Positions);
	constexpr int32 End = FirstTank + UE_ARRAY_COUNT(Vehicles);

	FSoftObjectPath Candidate(const ARTSAsyncSpawner& Spawner, const uint8 Player, const int32 Index)
	{
		if (Index >= FirstTank)
		{
			const FTrainingOption Option(EAllUnitType::UNType_Tank, uint8(Vehicles[Index - FirstTank]));
			return Spawner.GetTrainingOptionClassForPlayer(Option, Player).ToSoftObjectPath();
		}
		// Expansions have no public equivalent of GetTrainingOptionClassForPlayer.
		using FClasses = TMap<EExpansion, TSoftClassPtr<ABuildingExpansion>>;
		const auto* const Map = FindFProperty<FMapProperty>(Spawner.GetClass(), TEXT("BuildingExpansionMap"));
		const auto* const Classes = Map ? Map->ContainerPtrToValuePtr<FClasses>(&Spawner) : nullptr;
		return Classes ? Classes->FindRef(Positions[Index]).ToSoftObjectPath() : FSoftObjectPath();
	}

	bool Select(FGuestViewSeat& Seat, UWorld& World)
	{
		const auto* const Spawner = FRTS_Statics::GetAsyncSpawner(&World);
		if (not IsValid(Spawner) || Seat.Before < 0 || Seat.Before >= End)
		{
			Seat.Finish(false, TEXT("no_swap_mount"));
			return false;
		}
		const auto Path = Candidate(*Spawner, Seat.Player, Seat.Before);
		if (not Seat.Load && Path.IsValid())
		{
			Seat.Load = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path, FStreamableDelegate());
		}
		if (Seat.Load && not Seat.Load->HasLoadCompleted())
		{
			return false;
		}
		auto* const Class = Seat.Load ? Cast<UClass>(Seat.Load->GetLoadedAsset()) : nullptr;
		if (not IsValid(Class) || not AActor::GetActorClassDefaultComponent<UTurretSwapComp>(Class))
		{
			Seat.Load.Reset();
			++Seat.Before;
			return false;
		}
		return true;
	}
}

void FGuestViewSeat::Swap(UWorld& World)
{
	using namespace RTSGuestViewParts;
	if (not Units.Contains(EUnit::Swap) && not RTSGuestViewParts::Select(*this, World))
	{
		return;
	}
	if (Before < 0 || Before >= End)
	{
		return Finish(false, TEXT("invalid_swap_option"));
	}
	const bool bReady = Before < FirstTank ? Expansion(World, EUnit::Swap, Positions[Before])
		: Tank(World, EUnit::Swap, Vehicles[Before - FirstTank]);
	if (not bReady)
	{
		return;
	}
	Load.Reset();
	auto* const Unit = Live(EUnit::Swap);
	auto* const Mount = Unit->FindComponentByClass<UTurretSwapComp>();
	if (not IsValid(Mount) || Mount->NetVariant() == RTSNetFittings::Unknown)
	{
		return Finish(false, TEXT("unbound_turret"));
	}
	if (Stage == 0)
	{
		if (Mount->NetVariant() != RTSNetFittings::Original)
		{
			return Finish(false, TEXT("already_swapped"));
		}
		++Stage;
		Waiting = TEXT("swap_timeout");
		Mount->ExecuteTurretSwap();
		bSawSwapBar = IsValid(Unit) && not Look(*Unit, ERTSNetLookField::Timer).IsEmpty();
		return;
	}
	if (Mount->NetVariant() == RTSNetFittings::Alternate)
	{
		Finish(true, nullptr);
	}
}

void FGuestViewSeat::Research(UWorld& World)
{
	using namespace RTSGuestViewParts;
	auto* const Manager = FRTSPlayerStates::GetTechManagerOfPlayer(&World, Player);
	if (not IsValid(Manager))
	{
		return Finish(false, TEXT("no_tech_manager"));
	}
	if (Stage == 0)
	{
		if (not Fleet(*this, World, false))
		{
			return;
		}
		Before = GrantKits(*Manager);
		++Stage;
		Waiting = TEXT("research_timeout");
		return;
	}
	if (not Ready(*Manager))
	{
		return;
	}
	Waiting = TEXT("missing_fittings");
	if (Fleet(*this, World, true) && Complete(*this, false) && Complete(*this, true))
	{
		Finish(Before > 0, TEXT("already_researched"));
	}
}
#endif
