#include "RTSGuestViewPlayCheck.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/Orders/RTSPlacementValidator.h"
#include "RTS_Survival/Game/Net/Start/RTSStartGate.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/Coop/RTSOwnerView.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/RallyPointActor/RallyPoint.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/RallyPointActor/RallyPointAction.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/BuildRadiusComp/BuildRadiusComp.h"

namespace RTSGuestViewPlacement
{
	// Only this row trains one, so each machine can find its own truck without being told.
	constexpr ENomadicSubtype TruckType = ENomadicSubtype::Nomadic_GerMetalVault;
	constexpr int32 SpotRejected = 4;
	constexpr int32 AnswerPending = 5;
	constexpr int32 SpotsPerRing = 16;
	constexpr double RingShares[] = {0.7, 0.5, 0.85, 0.35};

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

	/** @brief Both machines log each finished building once, so the comparison sees that it stands on both. */
	void ReportSites(UWorld& World)
	{
		static TSet<TWeakObjectPtr<AActor>> Reported;
		for (TActorIterator<ANomadicVehicle> It(&World); It; ++It)
		{
			const auto* const Identity = It->GetRTSComponent();
			if (not IsValid(Identity) || Identity->GetSubtypeAsNomadicSubtype() != TruckType
				|| It->GetNomadicStatus() != ENomadStatus::Building || Reported.Contains(*It))
			{
				continue;
			}
			Reported.Add(*It);
			const FVector Place = It->GetActorLocation();
			FRTSNetCues::Proof(*It, TEXT("site"), FString::Printf(TEXT("%d/%.0f/%.0f"),
				FRTSPlayers::GetOwningPlayerOfActor(*It), Place.X, Place.Y));
		}
	}

	/** @brief Short sounds and texts are not sent to a guest whose camera is far away, so a stray one fails rows. */
	void KeepCameraHome(UWorld& World, const uint8 Player)
	{
		constexpr double Leash = 5000.;
		const auto* const Controller = Cast<ACPPController>(World.GetFirstPlayerController());
		const auto* const Home = EnemyMissionPlayers::LivingHQ(&World, Player);
		if (not IsValid(Controller) || not IsValid(Home))
		{
			return;
		}
		if (auto* const Camera = Controller->FindComponentByClass<UPlayerCameraController>())
		{
			// An offscreen window still reads the desktop's cursor and would scroll away with it.
			Camera->SetIsEdgeScrollSuppressed(true);
		}
		FVector Eye;
		FRotator Look;
		Controller->GetPlayerViewPoint(Eye, Look);
		const double Distance = FVector::Dist2D(Eye, Home->GetActorLocation());
		if (Distance <= Leash)
		{
			return;
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE GUESTVIEW camera_away distance=%.0f at=%s"), Distance,
			*Eye.ToCompactString());
		Controller->FocusCameraOnLocation(Home->GetActorLocation());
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

	TArray<UBuildRadiusComp*> Zones(UWorld& World, const uint8 Player)
	{
		// The copy's own component never hears that it was switched on. The guest's preview asks this view as well.
		if (const auto* const View = FRTSOwnerView::Guest(&World))
		{
			return View->Zones(&World);
		}
		TArray<UBuildRadiusComp*> Result;
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			auto* const Zone = It->FindComponentByClass<UBuildRadiusComp>();
			if (IsValid(Zone) && Zone->GetIsEnabled() && FRTSPlayers::GetOwningPlayerOfActor(*It) == Player)
			{
				Result.Add(Zone);
			}
		}
		return Result;
	}

	void AddRing(UWorld& World, const UBuildRadiusComp& Zone, const double Share, TArray<FVector>& OutSpots)
	{
		for (int32 Index = 0; Index < SpotsPerRing; ++Index)
		{
			const FRotator Turn(0., 360. * Index / SpotsPerRing, 0.);
			FVector Spot = Zone.GetOwner()->GetActorLocation() + Turn.Vector() * Zone.GetRadius() * Share;
			if (FRTSPlacementValidator::Ground(World, Spot))
			{
				OutSpots.Add(Spot);
			}
		}
	}

	TArray<FVector> Spots(UWorld& World, const TArray<UBuildRadiusComp*>& Zones)
	{
		TArray<FVector> Result;
		for (const double Share : RingShares)
		{
			for (const auto* const Zone : Zones)
			{
				AddRing(World, *Zone, Share, Result);
			}
		}
		return Result;
	}

	const TCHAR* Failure(const int32 Answer)
	{
		// The numbers of ACPPController::MapTest_ConvertNomadicAt.
		constexpr const TCHAR* Reasons[] = {TEXT("no_controller_or_preview"), nullptr, TEXT("not_a_truck"),
			TEXT("no_preview"), TEXT("every_spot_rejected"), TEXT("click_not_taken")};
		return Answer >= 0 && Answer < int32(UE_ARRAY_COUNT(Reasons)) ? Reasons[Answer] : TEXT("unknown_answer");
	}
}

void FGuestViewSeat::GuestClicks(UWorld& World)
{
	using namespace RTSGuestViewPlacement;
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
	ReportSites(World);
	const bool bInFilm = FRTSStartGate::CoopBlocked(&World);
	if (not bInFilm)
	{
		// Also after the clicks: the later rows need the camera as well.
		KeepCameraHome(World, Player);
	}
	if (bGuestIsDone)
	{
		return;
	}
	FirstLook = FirstLook > 0 ? FirstLook : Now;
	if (bInFilm)
	{
		// The host refuses every order during a film. Its rows wait as well, see the tick.
		SeenAt = SeenAt > 0 ? SeenAt + Pause : SeenAt;
		return;
	}
	SelectTank(World, Now < FirstLook + SettleIn);
	if (SeenAt > 0)
	{
		auto* const Truck = Cast<ANomadicVehicle>(Units.FindRef(EUnit::Site).Get());
		if (not bClickedSite && Now >= SeenAt + SiteDelay && IsValid(Truck) && Select(World, *Truck))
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

bool FGuestViewSeat::Select(UWorld& World, AActor& Unit)
{
	auto* const Controller = Cast<ACPPController>(World.GetFirstPlayerController());
	if (not IsValid(Controller))
	{
		return false;
	}
	Controller->SelectSingleUnitFromUI(&Unit);
	return Controller->GetPrimarySelectedUnit() == &Unit;
}

void FGuestViewSeat::SelectTank(UWorld& World, const bool bOnlyRemember)
{
	for (TActorIterator<ATankMaster> It(&World); It; ++It)
	{
		const auto* const Identity = It->GetRTSComponent();
		if (not IsValid(Identity) || KnownTanks.Contains(*It)
			|| Identity->GetSubtypeAsTankSubtype() != ETankSubtype::Tank_PzIV_H
			|| not It->IsUnitAlive() || FRTSPlayers::GetOwningPlayerOfActor(*It) != Player)
		{
			continue;
		}
		if (bOnlyRemember)
		{
			// Part of the start force, not of the check.
			KnownTanks.Add(*It);
			continue;
		}
		const bool bSelected = Select(World, **It);
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE GUESTVIEW select tank=%s ok=%d"), *GetNameSafe(*It), int32(bSelected));
		if (bSelected)
		{
			KnownTanks.Add(*It);
		}
		return;
	}
}

const TCHAR* FGuestViewSeat::ClickSite(UWorld& World, ANomadicVehicle& Truck)
{
	// One click only: a second spot would hide that the host refused the first one.
	if (bClickedSite)
	{
		return nullptr;
	}
	bClickedSite = true;
	auto* const Controller = Cast<ACPPController>(World.GetFirstPlayerController());
	const auto Zones = RTSGuestViewPlacement::Zones(World, Player);
	const auto Spots = RTSGuestViewPlacement::Spots(World, Zones);
	int32 Answer = RTSGuestViewPlacement::SpotRejected;
	int32 Rejected = 0;
	for (int32 Index = 0; IsValid(Controller) && Index < Spots.Num(); ++Index)
	{
		bool bNeededRadius = false;
		Answer = Controller->MapTest_ConvertNomadicAt(&Truck, Spots[Index], bNeededRadius);
		if (Answer != RTSGuestViewPlacement::SpotRejected)
		{
			break;
		}
		++Rejected;
	}
	const TCHAR* const NoPlace = Zones.IsEmpty() ? TEXT("no_zone") : TEXT("no_ground_in_zone");
	const TCHAR* const Why = Spots.IsEmpty() ? NoPlace : RTSGuestViewPlacement::Failure(Answer);
	// click_not_taken is normal in a match: the truck only gets the order once the host's rules have answered.
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE GUESTVIEW click player=%d result=%d why=%s zones=%d spots=%d rejected=%d"),
		Player, Answer, Why ? Why : TEXT("ordered"), Zones.Num(), Spots.Num(), Rejected);
	return Answer == RTSGuestViewPlacement::AnswerPending ? nullptr : Why;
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
	FRTSPlayerCommandResult Answer;
	FRTSPlayerCommandRouter::Submit(*Controller, Command, Answer);
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE GUESTVIEW rally_answer player=%d pending=%u accepted=%u result=%d"),
		Player, Answer.PendingId, Answer.NumAccepted, int32(Answer.bActionResult));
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
		if (Player == FRTSMatchSlots::Host && not Select(World, *Truck))
		{
			Waiting = TEXT("truck_not_selectable");
			return;
		}
		Waiting = Player == FRTSMatchSlots::Host ? TEXT("host_not_placed") : TEXT("guest_not_placed");
		++Stage;
		const TCHAR* const Why = Player == FRTSMatchSlots::Host ? ClickSite(World, *Truck) : nullptr;
		if (Why)
		{
			Finish(false, Why);
		}
		return;
	}
	RTSGuestViewPlacement::ReportSites(World);
	// Only the host's own acceptance counts. A refused click leaves the truck without the order.
	if (bOrdered && Stage == 1)
	{
		Waiting = Player == FRTSMatchSlots::Host ? TEXT("host_not_built") : TEXT("guest_not_built");
		SeenAt = World.GetTimeSeconds();
		++Stage;
	}
	if (Truck->GetNomadicStatus() == ENomadStatus::Building)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE GUESTVIEW built player=%d seconds_from_order=%.1f"), Player,
			World.GetTimeSeconds() - SeenAt);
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
