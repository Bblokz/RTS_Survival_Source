#include "BerlinRun.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshSocket.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Player/PlayerBuildRadiusManager/PlayerBuildRadiusManager.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/BuildRadiusComp/BuildRadiusComp.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"
#include "RTS_Survival/Game/Net/Players/RTSOwnerSession.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

namespace BerlinCheck
{
	static bool Confirmed(const FBerlinFrame& Frame, ATankMaster* Unit, uint8 Owner);

	constexpr auto Platform = EBuildingExpansionType::BTX_GerHQPlatform;
	constexpr int32 PlatformSlot = 0;

	static bool LocalConstruction(const FBerlinFrame& Frame, const ANomadicVehicle& Base, const uint8 Owner)
	{
		auto* const Controller = FRTSPlayerStates::GetControllerOfPlayer(&Frame.World, Owner);
		auto* const Manager = IsValid(Controller) ? Controller->GetPlayerBuildRadiusManager() : nullptr;
		auto* const Radius = Base.FindComponentByClass<UBuildRadiusComp>();
		return IsValid(Manager) && IsValid(Radius) && Radius->GetRadius() > 0.f
			&& Manager->GetBuildRadiiForConstruction().Contains(Radius)
			&& Controller->GetPlayerHq() == &Base && IsValid(Controller->GetMainMenuUI());
	}

	static bool Registered(const FBerlinFrame& Frame, const UGameUnitManager& Units, ANomadicVehicle& Base,
		const uint8 Owner, const bool bLocal)
	{
		if (not Frame.Context.Start.Orders || not Base.IsBuildingAbleToExpand()
			|| FRTSPlayers::GetOwningPlayerOfActor(&Base) != Owner
			|| not Units.GetTanksOfPlayerView(Owner).Contains(&Base) || not Confirmed(Frame, &Base, Owner))
		{
			return false;
		}
		if (Frame.Context.Start.bHost)
		{
			const auto* Seat = Frame.Context.Players.Arrival.Seat(Owner);
			const auto* Radius = Base.FindComponentByClass<UBuildRadiusComp>();
			if (not Seat || Seat->Base.Get() != &Base || not Seat->bGranted || not IsValid(Radius) || not Radius->GetIsEnabled())
			{
				return false;
			}
		}
		if (Frame.Context.Start.bHost || bLocal)
		{
			const auto* Wallet = FRTSPlayerStates::GetResourceManagerOfPlayer(&Frame.World, Owner);
			if (not IsValid(Wallet) || not Wallet->GetIsHQDropOffReadyForResources()
				|| not FRTSPlayerStates::GetTechManagerOfPlayer(&Frame.World, Owner))
			{
				return false;
			}
		}
		return not bLocal || (LocalConstruction(Frame, Base, Owner) && Units.GetPlayerHQ() == &Base
			&& FRTS_Statics::GetPlayerHq(&Frame.World) == &Base
			&& URTSBlueprintFunctionLibrary::GetPlayerHQ(&Frame.World) == &Base);
	}

	static uint32 SubmitPlatform(ACPPController& Controller, ANomadicVehicle& Base)
	{
		const auto* const Item = Base.GetBuildingExpansionItemAtIndex(PlatformSlot);
		const auto* const Mesh = Base.GetAttachToMeshComponent();
		const auto Options = Base.GetUnlockedBuildingExpansionTypes();
		if (not Item || IsValid(Item->Expansion) || Item->ExpansionStatus != EBuildingExpansionStatus::BXS_UnlockedButNotBuild
			|| not IsValid(Mesh) || not Options.ContainsByPredicate([](const FBxpOptionData& Option)
			{
				return Option.ExpansionType == Platform && Option.BxpConstructionRules.ConstructionType == EBxpConstructionType::Socket;
			}))
		{
			return 0;
		}
		const auto Sockets = Base.GetFreeSocketList(PlatformSlot);
		for (const auto* Socket : Sockets)
		{
			if (not IsValid(Socket))
			{
				continue;
			}
			FRTSPlayerCommand Command;
			Command.Type = ERTSPlayerCommandType::StartBxpConstruction;
			Command.Target.Actor = &Base;
			Command.PieceIndex = PlatformSlot;
			Command.CustomType = uint8(Platform);
			Command.Location = Mesh->GetSocketLocation(Socket->SocketName);
			Command.Rotation = Mesh->GetSocketRotation(Socket->SocketName);
			return FRTSOrderSession::SubmitIntent(Controller, Command);
		}
		return 0;
	}

	static uint64 PlatformKey(const FBerlinFrame& Frame, const ABuildingExpansion& Building)
	{
		if (Frame.Context.Start.bHost)
		{
			const auto Address = Frame.Stream.OrderAddress(Building);
			return Address.Kind == ERTSNetAddressKind::Runtime && Address.Id ? Address.Key() : 0;
		}
		uint64 Key = 0;
		Frame.Stream.GetClientWorld().GetRuntimeActors().ForEachCopy(
			[&Building, &Key](const AActor& Actor, const uint32 Id, ERTSNetRuntimeActorKind, const FRTSNetRuntimeActorState&)
			{
				if (&Actor == &Building && Id)
				{
					Key = FRTSNetAddress{Id, ERTSNetAddressKind::Runtime}.Key();
				}
			});
		return Key;
	}

	static bool Built(const UGameUnitManager& Units, const ANomadicVehicle& Base, const uint8 Owner)
	{
		const auto* const Item = Base.GetBuildingExpansionItemAtIndex(PlatformSlot);
		auto* const Building = Item ? Item->Expansion : nullptr;
		return IsValid(Building) && Building->IsUnitAlive() && Item->ExpansionType == Platform
			&& not Item->BxpConstructionRules.SocketName.IsNone()
			&& Building->GetBuildingExpansionType() == Platform && Building->GetBuildingExpansionOwner().GetObject() == &Base
			&& FRTSPlayers::GetOwningPlayerOfActor(Building) == Owner && Units.GetPlayerBxps(Owner).Contains(Building)
			&& Building->GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_Built
			&& Item->ExpansionStatus == EBuildingExpansionStatus::BXS_Built;
	}

	static bool Force(const FCoopOpening& Seat, const FRTSCoopMatchSetup& Setup)
	{
		auto Expected = UCoopBerlinArrival::Reviewed(Setup.Row(Seat.Owner).Choices.Faction == ERTSFaction::GerStrikeDivision);
		Expected.Insert(EBerlinArrivalUnit::HQ, 0);
		if (Expected.Num() != Seat.Slots.Num() || Seat.Phase != ECoopHQPhase::Ready || not Seat.Base.Get())
		{
			return false;
		}
		TSet<FObjectKey> Seen;
		for (int32 Index = 0; Index < Expected.Num(); ++Index)
		{
			const auto& Slot = Seat.Slots[Index];
			auto* Actor = Slot.Actor.Get();
			if (not Actor || not Slot.bOrdered || Slot.Unit != Expected[Index]
				|| FRTSPlayers::GetOwningPlayerOfActor(Actor) != Seat.Owner)
			{
				return false;
			}
			Seen.Add(FObjectKey(Actor));
		}
		return Seen.Num() == Expected.Num();
	}

	static ATankMaster* Tank(UWorld& World, const uint8 Owner)
	{
		for (TActorIterator<ATankMaster> Unit(&World); Unit; ++Unit)
		{
			if (Unit->IsUnitAlive() && FRTSPlayers::GetOwningPlayerOfActor(*Unit) == Owner
				&& not Unit->IsA<ANomadicVehicle>() && not Unit->FindComponentByClass<UHarvester>())
			{
				return *Unit;
			}
		}
		return nullptr;
	}

	/** @return Whether the host confirmed this owner; before that a guest only knows the owner its class starts with. */
	static bool Confirmed(const FBerlinFrame& Frame, ATankMaster* Unit, const uint8 Owner)
	{
		auto& Resolver = Frame.Context.Start.Orders->Resolver;
		FRTSOrderAddress Key;
		const auto* Binding = Unit && Resolver.Lookup(Frame.Stream, Unit, Key) ? Resolver.Bindings.Find(Key.Address.Key()) : nullptr;
		return Binding && Binding->Owner == Owner;
	}

	static bool Move(const FBerlinFrame& Frame, ATankMaster* Unit, FRTSOrderIntent& Intent)
	{
		if (not Unit)
		{
			return false;
		}
		constexpr double OffsetCm = 350;
		FRTSPlayerCommand Command;
		Command.Type = ERTSPlayerCommandType::MoveUnits;
		Command.SetFlag(RTSPlayerCommandFlags::ResetQueue, true);
		Command.Location = Unit->GetActorLocation() + Unit->GetActorForwardVector() * OffsetCm;
		auto& Source = Command.Units.AddDefaulted_GetRef();
		Source.Unit.Actor = Unit;
		Source.Location = Command.Location;
		Source.Rotation = Command.Rotation;
		return Frame.Context.Start.Orders->Resolver.Build(&Frame.Stream, Command, Intent);
	}
}

void FBerlinRun::Opening(const FBerlinFrame& Frame, const uint8 Owner)
{
	using namespace BerlinCheck;
	using Resource = ERTSResourceType;
	const auto* Seat = Frame.Context.Players.Arrival.Seat(Owner);
	const auto* Wallet = FRTSPlayerStates::GetResourceManagerOfPlayer(&Frame.World, Owner);
	if (not Seat || not Seat->bGranted || not IsValid(Wallet))
	{
		return;
	}
	auto& State = Wallets.FindOrAdd(Owner);
	const int32 Radixite = Wallet->GetResourceAmount(Resource::Resource_Radixite);
	if (not State.bInitial)
	{
		const int32 Metal = Wallet->GetResourceAmount(Resource::Resource_Metal);
		const int32 Parts = Wallet->GetResourceAmount(Resource::Resource_VehicleParts);
		State.bInitial = true;
		Check(FString::Printf(TEXT("wallet%d"), Owner), Radixite == Seat->Radixite && Metal == Seat->Metal
			&& Parts == Seat->Parts, FString::Printf(TEXT("resources=%d,%d,%d"), Radixite, Metal, Parts));
	}
	for (const auto& Slot : Seat->Slots)
	{
		auto* Unit = Slot.Actor.Get();
		auto* Gatherer = Unit ? Unit->FindComponentByClass<UHarvester>() : nullptr;
		if (Gatherer && Slot.Unit == EBerlinArrivalUnit::Harvester && Gatherer->MapTest_GetCargo(Resource::Resource_Radixite) > 0
			&& FRTSPlayers::GetOwningPlayerOfActor(Unit) == Owner)
		{
			State.Loaded.Add(FObjectKey(Unit));
		}
	}
	const FString ForceName = FString::Printf(TEXT("force%d"), Owner);
	if (Seat->Settled() && not Passed.Contains(ForceName))
	{
		Check(ForceName, Seat->Owner == Owner && Force(*Seat, Frame.Setup), FString::Printf(TEXT("units=%d"), Seat->Slots.Num()));
	}
	State.bIncome |= Radixite > Seat->Radixite;
	if (State.bIncome && State.Loaded.Num() == Harvesters)
	{
		Check(FString::Printf(TEXT("gather%d"), Owner), true, FString::Printf(TEXT("loaded=%d"), State.Loaded.Num()));
	}
	if (Passed.Contains(TEXT("gather1")) && Passed.Contains(TEXT("gather2")))
	{
		Check(TEXT("harvest"), true);
	}
}

void FBerlinRun::Orders(const FBerlinFrame& Frame)
{
	using namespace BerlinCheck;
	auto& Start = Frame.Context.Start;
	auto* Player = Cast<ACPPController>(Frame.World.GetFirstPlayerController());
	if (Start.CoopBlocked() || not Player || not Start.Orders)
	{
		return;
	}
	// Enqueue skips the player's own input gate, and the host drops a link that orders before that gate opens.
	if (not Start.Owner || Start.Owner->Local.Phase != EOwnerPhase::Interactive)
	{
		return;
	}
	FRTSOrderIntent Own;
	FRTSOrderIntent Foreign;
	auto* Mine = Tank(Frame.World, bHost ? Host : Guest);
	auto* Theirs = Tank(Frame.World, bHost ? Guest : Host);
	if (not Confirmed(Frame, Mine, bHost ? Host : Guest) || not Confirmed(Frame, Theirs, bHost ? Guest : Host)
		|| not Move(Frame, Mine, Own) || not Move(Frame, Theirs, Foreign))
	{
		return;
	}
	bSent = true;
	const uint32 OwnId = Start.Orders->Enqueue(Start, Own, Player);
	const uint32 ForeignId = Start.Orders->Enqueue(Start, Foreign, Player);
	Requests.Add(OwnId, true);
	Requests.Add(ForeignId, false);
	Check(TEXT("submitted"), OwnId && ForeignId && OwnId != ForeignId);
}

void FBerlinRun::Construction(const FBerlinFrame& Frame)
{
	using namespace BerlinCheck;
	const FString& Step = Steps[Index];
	const bool bHQ = Step == TEXT("hq1") || Step == TEXT("hq2");
	if (Passed.Contains(Step) || (not bHQ && Step != TEXT("build1") && Step != TEXT("build2")))
	{
		return;
	}
	const uint8 Owner = Step == TEXT("hq1") || Step == TEXT("build1") ? Host : Guest;
	const bool bLocal = Owner == (bHost ? Host : Guest);
	const auto* Units = FRTS_Statics::GetGameUnitManager(&Frame.World);
	auto* Base = IsValid(Units) ? Units->GetHQForPlayer(Owner) : nullptr;
	if (not IsValid(Base) || not Registered(Frame, *Units, *Base, Owner, bLocal))
	{
		return;
	}
	if (bHQ)
	{
		Check(Step, true, FString::Printf(TEXT("owner=%u local=%d"), Owner, bLocal));
		return;
	}
	// The host starts first. Its rendezvous keeps both wallets untouched until both income checks pass.
	if (bLocal && not BuildRequest)
	{
		if (bHost && not Passed.Contains(TEXT("harvest")))
		{
			return;
		}
		auto* Controller = FRTSPlayerStates::GetControllerOfPlayer(&Frame.World, Owner);
		BuildRequest = IsValid(Controller) ? SubmitPlatform(*Controller, *Base) : 0;
		if (not BuildRequest)
		{
			Check(Step, false, TEXT("reason=submit"));
		}
		return;
	}
	if ((bLocal && not bBuildAccepted) || not Built(*Units, *Base, Owner))
	{
		return;
	}
	const auto* const Building = Base->GetBuildingExpansionAtIndex(PlatformSlot);
	const uint64 Key = IsValid(Building) ? PlatformKey(Frame, *Building) : 0;
	if (Key)
	{
		Check(Step, true, FString::Printf(TEXT("owner=%u parent=%d slot=%d built=1 request=%u actor=%llu"),
			Owner, FRTSPlayers::GetOwningPlayerOfActor(Base), PlatformSlot, bLocal ? BuildRequest : 0, Key));
	}
}

void FBerlinRun::Receipt(UWorld& World, const FRTSOrderIntent& Intent, const FRTSOrderReceipt& Result)
{
	bool bOwn = false;
	const auto* Match = FRTSMatchStart::Find(&World);
	if (not Match || not Match->Coop || not Match->Coop->Berlin || Match->bHost != bHost
		|| not Result.Tick)
	{
		return;
	}
	const bool bAccepted = Result.Accepted == 1 && Result.Reason == ERTSOrderReason::None;
	if (BuildRequest && Result.Id == BuildRequest && Intent.Type == ERTSPlayerCommandType::StartBxpConstruction)
	{
		bBuildAccepted = bAccepted;
		if (not bAccepted)
		{
			Check(bHost ? TEXT("build1") : TEXT("build2"), false,
				FString::Printf(TEXT("id=%u reason=%u"), Result.Id, uint32(Result.Reason)));
		}
		return;
	}
	if (not Requests.RemoveAndCopyValue(Result.Id, bOwn))
	{
		return;
	}
	const bool bRefused = not Result.Accepted && Result.Reason == ERTSOrderReason::Foreign;
	Check(bOwn ? TEXT("own") : TEXT("foreign"), bOwn ? bAccepted : bRefused,
		FString::Printf(TEXT("id=%u accepted=%u reason=%u"), Result.Id, Result.Accepted, uint32(Result.Reason)));
}
#endif
