// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawHudModel.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "RTS_Survival/Missions/Warsaw/Parts/WarsawTrucksPart.h"

#define LOCTEXT_NAMESPACE "WarsawHudModel"

namespace WarsawHudModelPrivate
{
	constexpr float Percent = 100.f;
	constexpr int32 SecondsPerMinute = 60;
	// A raid needs about this long to its goal; after that the "blocked" mark tells whether it got through.
	constexpr float RaidMarkSeconds = 150.f;

	struct FSideTarget
	{
		EWarsawSite Site;
		const TCHAR* Point;
	};

	// The palm house and the boats are finds: they get no mark.
	constexpr FSideTarget SideTargets[] = {
		{EWarsawSite::WeighStation, TEXT("weigh")},
		{EWarsawSite::AmmoDump, TEXT("dump")},
		{EWarsawSite::RailJunction, TEXT("junction")}
	};

	struct FRaidGoal
	{
		EWarsawRaidTarget Target;
		const TCHAR* MarkId;
	};

	// Raids on a pocket change the mark of the pocket instead: both would lie on the same spot.
	constexpr FRaidGoal CrossingGoals[] = {
		{EWarsawRaidTarget::IslandNorth, TEXT("Warsaw_Raid_IslandNorth")},
		{EWarsawRaidTarget::IslandSouth, TEXT("Warsaw_Raid_IslandSouth")},
		{EWarsawRaidTarget::Praga, TEXT("Warsaw_Raid_Praga")}
	};

	/** Rounded up, so that "0" always means over. */
	int32 ToWhole(const float Value)
	{
		return Value < 0.f ? FWarsawHudModel::None : FMath::CeilToInt32(Value);
	}

	EWarsawHudMode GetMode(const FWarsawState& State)
	{
		if (State.GetIsOver())
		{
			return EWarsawHudMode::Hidden;
		}
		return State.bIsBreached ? EWarsawHudMode::Vault : EWarsawHudMode::Pockets;
	}

	void AddRows(FWarsawHudModel& Model, const FWarsawHudInput& Input)
	{
		for (int32 Index = 0; Index < Input.State.Pockets.Num(); ++Index)
		{
			const FWarsawPocketState& Pocket = Input.State.Pockets[Index];
			FWarsawPocketRow& Row = Model.Rows.AddDefaulted_GetRef();
			Row.Pocket = static_cast<EWarsawPocket>(Index);
			Row.Life = Pocket.Life;
			Row.FoodPercent = FMath::Clamp(ToWhole(Pocket.Food * Percent), 0, static_cast<int32>(Percent));
			Row.Trucks = Pocket.Trucks;
			Row.TrucksToJoin = Input.Numbers.TrucksToJoin;
			Row.bIsBlocked = Pocket.GetIsAlive() && Pocket.bIsBlocked;
			// From the food, not from the flag: a checkpoint may start below the limit without the event.
			Row.bIsStarving = Pocket.GetIsAlive() && Pocket.Food <= Input.Numbers.StarvingFood;
		}
	}

	EWarsawTruckTrouble GetTrouble(const FWarsawTruck& Truck)
	{
		if (Truck.Pocket == EWarsawPocket::None)
		{
			return EWarsawTruckTrouble::NoPocket;
		}
		// The bloom comes first: it is what the truck stands in front of.
		if (Truck.bWaitsForBloom)
		{
			return EWarsawTruckTrouble::PurpleDeath;
		}
		switch (Truck.State)
		{
		case EWarsawTruckState::WaitsForLanding: return EWarsawTruckTrouble::NoLanding;
		case EWarsawTruckState::WaitsForRoad: return EWarsawTruckTrouble::RoadBlocked;
		default: return EWarsawTruckTrouble::None;
		}
	}

	void AddTrucks(FWarsawHudModel& Model, const FWarsawHudInput& Input)
	{
		for (const FWarsawTruck& Truck : Input.Trucks)
		{
			Model.Trucks.Add({Truck.Number, Truck.Pocket, GetTrouble(Truck)});
		}
	}

	void AddConvoys(FWarsawHudModel& Model, const FWarsawHudInput& Input)
	{
		Model.bShowsConvoys = Input.State.GetIsHungerRunning();
		if (not Model.bShowsConvoys)
		{
			return;
		}
		Model.SecondsToConvoy = ToWhole(Input.SecondsToConvoy);
		Model.ConvoysLeft = FMath::Max(0, Input.Numbers.ConvoyCount - Input.State.ConvoysSent);
		if (Input.State.GetIsSiteDone(EWarsawSite::WeighStation))
		{
			Model.NextRoad = Input.State.NextRoad;
		}
	}

	void AddVault(FWarsawHudModel& Model, const FWarsawState& State)
	{
		Model.VaultSeconds = FMath::Max(0, ToWhole(State.VaultLeft));
		const float Share = State.VaultTotal > 0.f ? State.VaultLeft / State.VaultTotal : 0.f;
		Model.VaultPercent = FMath::Clamp(FMath::CeilToInt32(Share * Percent), 0, static_cast<int32>(Percent));
		for (int32 Silo = 0; Silo < FWarsawState::SiloCount; ++Silo)
		{
			Model.Silos.Add(State.GetSiloState(Silo));
		}
	}

	bool GetIsRaidOnItsWay(const EWarsawRaidTarget Target, const FWarsawState& State, const FWarsawRaidClocks& RaidClocks)
	{
		const float* const LeftAt = RaidClocks.Find(Target);
		return LeftAt != nullptr && State.Clock - *LeftAt < RaidMarkSeconds;
	}

	EWarsawRaidTarget GetRaidOnPocket(const EWarsawPocket Pocket)
	{
		switch (Pocket)
		{
		case EWarsawPocket::Brewery: return EWarsawRaidTarget::Brewery;
		case EWarsawPocket::Power: return EWarsawRaidTarget::Power;
		default: return EWarsawRaidTarget::OldTown;
		}
	}

	void AddPocketMarks(TArray<FWarsawMark>& Marks, const FWarsawState& State, const FWarsawRaidClocks& RaidClocks)
	{
		for (int32 Index = 0; Index < State.Pockets.Num(); ++Index)
		{
			if (not State.Pockets[Index].GetIsAlive())
			{
				continue;
			}
			const EWarsawPocket Pocket = static_cast<EWarsawPocket>(Index);
			const bool bIsRaided = GetIsRaidOnItsWay(GetRaidOnPocket(Pocket), State, RaidClocks);
			const EMinimapIconType Calm = bIsRaided ? EMinimapIconType::IncomingWaveBadge : EMinimapIconType::Objective;
			const FName Point = WarsawHudModel::GetPointOfPocket(Pocket);
			FWarsawMark& Mark = Marks.AddDefaulted_GetRef();
			Mark.Id = FName(TEXT("Warsaw_") + Point.ToString());
			Mark.Point = Point;
			// The Warning icon has no size in the icon set, so it cannot be shown.
			Mark.Icon = State.Pockets[Index].bIsBlocked ? EMinimapIconType::SupplyFlag_DirectorOfHarvest : Calm;
		}
	}

	void AddCrossingMarks(TArray<FWarsawMark>& Marks, const FWarsawState& State, const FWarsawNumbers& Numbers,
	                      const FWarsawRaidClocks& RaidClocks)
	{
		for (const FRaidGoal& Goal : CrossingGoals)
		{
			const FWarsawRaidRow* const Row = Numbers.Raids.FindByPredicate([&Goal](const FWarsawRaidRow& Candidate)
			{
				return Candidate.Target == Goal.Target;
			});
			// Praga may have no row of its own; its probe drives to the headquarters.
			const bool bIsPraga = Goal.Target == EWarsawRaidTarget::Praga;
			const bool bHasPlace = Row != nullptr && not Row->Place.IsZero();
			if (not GetIsRaidOnItsWay(Goal.Target, State, RaidClocks) || (not bHasPlace && not bIsPraga))
			{
				continue;
			}
			FWarsawMark& Mark = Marks.AddDefaulted_GetRef();
			Mark.Id = FName(Goal.MarkId);
			Mark.Icon = EMinimapIconType::IncomingWaveBadge;
			Mark.Point = bHasPlace ? FName() : FName(TEXT("hq"));
			Mark.Place = bHasPlace ? Row->Place : FVector2D::ZeroVector;
		}
	}

	void AddSiteMarks(TArray<FWarsawMark>& Marks, const FWarsawState& State)
	{
		if (not State.GetIsLandingHeld())
		{
			return;
		}
		for (const FSideTarget& Target : SideTargets)
		{
			if (State.GetIsSiteDone(Target.Site))
			{
				continue;
			}
			FWarsawMark& Mark = Marks.AddDefaulted_GetRef();
			Mark.Id = FName(FString(TEXT("Warsaw_")) + Target.Point);
			Mark.Icon = EMinimapIconType::AttackTarget;
			Mark.Point = Target.Point;
		}
	}
}

FWarsawHudModel WarsawHudModel::Make(const FWarsawHudInput& Input)
{
	using namespace WarsawHudModelPrivate;
	FWarsawHudModel Model;
	Model.Mode = GetMode(Input.State);
	if (Model.Mode == EWarsawHudMode::Hidden)
	{
		return Model;
	}
	Model.bIsCalm = Input.State.HungerClock < 0.f;
	Model.SecondsToLateDivision = ToWhole(Input.SecondsToLateDivision);
	if (Model.Mode == EWarsawHudMode::Vault)
	{
		AddVault(Model, Input.State);
		return Model;
	}
	AddRows(Model, Input);
	AddTrucks(Model, Input);
	AddConvoys(Model, Input);
	return Model;
}

TArray<FWarsawMark> WarsawHudModel::MakeMarks(const FWarsawState& State, const FWarsawNumbers& Numbers,
                                              const FWarsawRaidClocks& RaidClocks)
{
	using namespace WarsawHudModelPrivate;
	TArray<FWarsawMark> Marks;
	if (GetMode(State) != EWarsawHudMode::Pockets)
	{
		return Marks;
	}
	AddPocketMarks(Marks, State, RaidClocks);
	AddCrossingMarks(Marks, State, Numbers, RaidClocks);
	AddSiteMarks(Marks, State);
	return Marks;
}

FName WarsawHudModel::GetPointOfPocket(const EWarsawPocket Pocket)
{
	switch (Pocket)
	{
	case EWarsawPocket::Brewery: return TEXT("pocket_brewery");
	case EWarsawPocket::Power: return TEXT("pocket_power");
	case EWarsawPocket::OldTown: return TEXT("pocket_oldtown");
	default: return NAME_None;
	}
}

FText WarsawHudModel::GetPocketName(const EWarsawPocket Pocket)
{
	switch (Pocket)
	{
	case EWarsawPocket::Brewery: return LOCTEXT("Brewery", "Brewery");
	case EWarsawPocket::Power: return LOCTEXT("Power", "Power station");
	case EWarsawPocket::OldTown: return LOCTEXT("OldTown", "Old Town");
	default: return FText();
	}
}

FText WarsawHudModel::GetShortPocketName(const EWarsawPocket Pocket)
{
	return Pocket == EWarsawPocket::Power ? LOCTEXT("PowerShort", "Power") : GetPocketName(Pocket);
}

FText WarsawHudModel::GetGiftText(const EWarsawPocket Pocket)
{
	switch (Pocket)
	{
	case EWarsawPocket::Brewery: return LOCTEXT("BreweryGift", "Trucks feed more");
	case EWarsawPocket::Power: return LOCTEXT("PowerGift", "Guns at the river");
	case EWarsawPocket::OldTown: return LOCTEXT("OldTownGift", "Second way in");
	default: return FText();
	}
}

FText WarsawHudModel::GetAlarmText(const FWarsawPocketRow& Row)
{
	if (Row.bIsBlocked && Row.bIsStarving)
	{
		return LOCTEXT("StarvingBlocked", "Starving, road blocked");
	}
	if (Row.bIsBlocked)
	{
		return LOCTEXT("Blocked", "Road blocked");
	}
	return Row.bIsStarving ? LOCTEXT("Starving", "Starving") : FText();
}

FText WarsawHudModel::GetProgressText(const FWarsawPocketRow& Row)
{
	if (not Row.GetIsAlive())
	{
		return LOCTEXT("Fallen", "Fallen");
	}
	if (Row.Life == EWarsawPocketLife::Joined)
	{
		return LOCTEXT("Joined", "Joined");
	}
	return FText::Format(LOCTEXT("Trucks", "{0}/{1} trucks"), FMath::Min(Row.Trucks, Row.TrucksToJoin), Row.TrucksToJoin);
}

FText WarsawHudModel::GetTruckText(const FWarsawTruckRow& Row)
{
	switch (Row.Trouble)
	{
	case EWarsawTruckTrouble::NoLanding: return LOCTEXT("TruckLanding", "Waits for a landing");
	case EWarsawTruckTrouble::NoPocket: return LOCTEXT("TruckNowhere", "Nobody left to feed");
	case EWarsawTruckTrouble::RoadBlocked: return LOCTEXT("TruckBlocked", "Road blocked");
	case EWarsawTruckTrouble::PurpleDeath: return LOCTEXT("TruckBloom", "Purple Death ahead");
	default: return LOCTEXT("TruckDrives", "On its way");
	}
}

FText WarsawHudModel::GetConvoyText(const FWarsawHudModel& Model)
{
	if (Model.SecondsToConvoy < 0)
	{
		return LOCTEXT("NoConvoys", "No more convoys");
	}
	const FText Time = GetTimeText(Model.SecondsToConvoy);
	switch (Model.NextRoad)
	{
	case EWarsawRoad::South:
		return FText::Format(LOCTEXT("ConvoySouth", "Convoy in {0}, south road"), Time);
	case EWarsawRoad::River:
		return FText::Format(LOCTEXT("ConvoyRiver", "Convoy in {0}, river road"), Time);
	default:
		return FText::Format(LOCTEXT("Convoy", "Convoy in {0}"), Time);
	}
}

FText WarsawHudModel::GetSiloText(const int32 SiloState)
{
	switch (SiloState)
	{
	case 0: return LOCTEXT("Whole", "Whole");
	case 1: return LOCTEXT("Burning", "Burning");
	default: return LOCTEXT("Burnt", "Burnt");
	}
}

FText WarsawHudModel::GetTimeText(const int32 Seconds)
{
	using namespace WarsawHudModelPrivate;
	const int32 Left = FMath::Max(0, Seconds);
	return FText::FromString(FString::Printf(TEXT("%d:%02d"), Left / SecondsPerMinute, Left % SecondsPerMinute));
}

#undef LOCTEXT_NAMESPACE
