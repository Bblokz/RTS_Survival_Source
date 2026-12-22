#include "RTSGuestViewPlayCheck.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Net/Orders/RTSPlacementValidator.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/RallyPointActor/RallyPoint.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/RallyPointActor/RallyPointAction.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/BuildRadiusComp/BuildRadiusComp.h"

namespace RTSGuestViewPlacement
{
	// Only this row trains one, so each machine can find its own truck without being told.
	constexpr ENomadicSubtype TruckType = ENomadicSubtype::Nomadic_GerMetalVault;
	constexpr int32 SpotRejected = 4;
	constexpr int32 SpotsPerZone = 16;
	constexpr double RadiusShare = 0.7;

	// A rejoin makes a new world; clicking again there would only add a refused order.
	bool bGuestIsDone = false;

	bool IsTruck(const ANomadicVehicle& Truck, const uint8 Player)
	{
		const auto* const Identity = Truck.GetRTSComponent();
		return IsValid(Identity) && Identity->GetSubtypeAsNomadicSubtype() == TruckType && Truck.GetIsInTruckMode()
			&& FRTSPlayers::GetOwningPlayerOfActor(&Truck) == Player;
	}

	bool HasOrder(ANomadicVehicle& Truck)
	{
		return not Truck.GetIsInTruckMode() || Truck.GetHasCommandInQueue(EAbilityID::IdCreateBuilding);
	}

	ACPPResourceMaster* FarthestField(UWorld& World, const FVector& From)
	{
		// The farthest one lies outside the player's sight, which is what the host used to refuse.
		ACPPResourceMaster* Result = nullptr;
		double Best = 0.;
		for (TActorIterator<ACPPResourceMaster> It(&World); It; ++It)
		{
			const double Distance = FVector::DistSquared2D(It->GetActorLocation(), From);
			if (Distance > Best && not It->IsHidden())
			{
				Best = Distance;
				Result = *It;
			}
		}
		return Result;
	}

	UTrainerComponent* Producer(UWorld& World, const uint8 Player)
	{
		auto* const Home = EnemyMissionPlayers::LivingHQ(&World, Player);
		auto* const Trainer = IsValid(Home) ? Home->FindComponentByClass<UTrainerComponent>() : nullptr;
		return IsValid(Trainer) && Trainer->GetIsAbleToTrain() && Trainer->GetUsesRallyPoint() ? Trainer : nullptr;
	}

	TArray<FVector> Spots(UWorld& World, const uint8 Player)
	{
		TArray<FVector> Result;
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			const auto* const Zone = It->FindComponentByClass<UBuildRadiusComp>();
			if (not IsValid(Zone) || not Zone->GetIsEnabled() || FRTSPlayers::GetOwningPlayerOfActor(*It) != Player)
			{
				continue;
			}
			for (int32 Index = 0; Index < SpotsPerZone; ++Index)
			{
				const FRotator Turn(0., 360. * Index / SpotsPerZone, 0.);
				FVector Spot = It->GetActorLocation() + Turn.Vector() * Zone->GetRadius() * RadiusShare;
				if (FRTSPlacementValidator::Ground(World, Spot))
				{
					Result.Add(Spot);
				}
			}
		}
		return Result;
	}
}

void FGuestViewSeat::GuestClicks(UWorld& World)
{
	using namespace RTSGuestViewPlacement;
	if (bGuestIsDone)
	{
		return;
	}
	constexpr float Pause = 1.f;
	constexpr float SettleIn = 15.f;
	// Longer than the host waits for a new truck, so the row has already seen it without an order.
	constexpr float SiteDelay = 5.f;
	constexpr float RallyDelay = 10.f;
	const float Now = World.GetTimeSeconds();
	if (Now < Next)
	{
		return;
	}
	Next = Now + Pause;
	FirstLook = FirstLook > 0 ? FirstLook : Now;
	if (SeenAt > 0)
	{
		auto* const Truck = Cast<ANomadicVehicle>(Units.FindRef(EUnit::Site).Get());
		if (not bClickedSite && Now >= SeenAt + SiteDelay && IsValid(Truck))
		{
			ClickSite(World, *Truck);
		}
		if (Now >= SeenAt + RallyDelay)
		{
			ClickRally(World);
			bGuestIsDone = true;
		}
		return;
	}
	for (TActorIterator<ANomadicVehicle> It(&World); It; ++It)
	{
		if (not IsTruck(**It, Player) || OldTrucks.Contains(*It))
		{
			continue;
		}
		if (Now < FirstLook + SettleIn)
		{
			// Part of the start force, not of the check.
			OldTrucks.Add(*It);
			continue;
		}
		Units.Add(EUnit::Site, *It);
		SeenAt = Now;
		return;
	}
}

void FGuestViewSeat::ClickSite(UWorld& World, ANomadicVehicle& Truck)
{
	// One click only: a second spot would hide that the host refused the first one.
	if (bClickedSite)
	{
		return;
	}
	bClickedSite = true;
	auto* const Controller = Cast<ACPPController>(World.GetFirstPlayerController());
	const auto Spots = RTSGuestViewPlacement::Spots(World, Player);
	int32 Answer = RTSGuestViewPlacement::SpotRejected;
	for (int32 Index = 0; IsValid(Controller) && Index < Spots.Num(); ++Index)
	{
		bool bNeededRadius = false;
		Answer = Controller->MapTest_ConvertNomadicAt(&Truck, Spots[Index], bNeededRadius);
		if (Answer != RTSGuestViewPlacement::SpotRejected)
		{
			break;
		}
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE GUESTVIEW click player=%d result=%d spots=%d"), Player, Answer, Spots.Num());
}

void FGuestViewSeat::ClickRally(UWorld& World)
{
	if (bClickedRally)
	{
		return;
	}
	bClickedRally = true;
	auto* const Controller = Cast<ACPPController>(World.GetFirstPlayerController());
	auto* const Trainer = RTSGuestViewPlacement::Producer(World, Player);
	auto* const Field = Trainer ? RTSGuestViewPlacement::FarthestField(World, Trainer->GetOwner()->GetActorLocation()) : nullptr;
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE GUESTVIEW rally player=%d trainer=%s target=%s"), Player,
		*GetNameSafe(Trainer), *GetNameSafe(Field));
	if (not IsValid(Controller) || not Field)
	{
		return;
	}
	FRTSPlayerCommand Command;
	Command.Type = ERTSPlayerCommandType::SetRallyPoint;
	Command.Location = Field->GetActorLocation();
	Command.Target.Actor = Field;
	Command.CustomType = int32(ERallyPointAction::HarvestResource);
	Command.SubObject.Owner.Actor = Trainer->GetOwner();
	Command.SubObject.LocalObjectPointer = Trainer;
	FRTSPlayerCommandResult Unused;
	FRTSPlayerCommandRouter::Submit(*Controller, Command, Unused);
}

void FGuestViewSeat::Placement(UWorld& World)
{
	if (not Begin(World, EUnit::Site, FTrainingOption(EAllUnitType::UNType_Nomadic,
		uint8(RTSGuestViewPlacement::TruckType))))
	{
		return;
	}
	auto* const Truck = Cast<ANomadicVehicle>(Live(EUnit::Site));
	if (not Truck)
	{
		return Finish(false, TEXT("no_truck"));
	}
	const bool bOrdered = RTSGuestViewPlacement::HasOrder(*Truck);
	if (Stage == 0)
	{
		if (bOrdered)
		{
			return Finish(false, TEXT("ordered_too_early"));
		}
		Waiting = TEXT("not_placed");
		++Stage;
		if (Player == FRTSMatchSlots::Host)
		{
			ClickSite(World, *Truck);
		}
		return;
	}
	// Only the host's own acceptance counts. A refused click leaves the truck without the order.
	if (bOrdered)
	{
		Finish(true, TEXT(""));
	}
}

void FGuestViewSeat::Rally(UWorld& World)
{
	auto* const Trainer = RTSGuestViewPlacement::Producer(World, Player);
	if (not Trainer)
	{
		return Finish(false, TEXT("no_headquarters_trainer"));
	}
	Waiting = TEXT("rally_refused");
	if (Player == FRTSMatchSlots::Host)
	{
		ClickRally(World);
	}
	const auto* const Marker = Trainer->NetCopy_EnsureRallyPoint();
	if (IsValid(Marker) && Marker->GetRallyAction() == ERallyPointAction::HarvestResource && IsValid(Marker->GetRallyTarget()))
	{
		Finish(true, TEXT(""));
	}
}
#endif
