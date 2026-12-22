// Copyright (C) Bas Blokzijl - All rights reserved.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Buildings/BarbedWireLine/RTSBarbedWireLine.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BXPConstructionRules/BXPConstructionRules.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/BuildingExpansion/Interface/BuildingExpansionOwner.h"
#include "RTS_Survival/Buildings/FieldTrench/FieldTrenchLayout.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/GameUI/BuildingExpansion/WidgetBxpOptionState/BxpOptionData.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/ConstructionPreview/CPPConstructionPreview.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldConstruction.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace RTSCrashSuite::Vehicles::Nomad
{
	constexpr int32 HumanPlayer = 1;
	constexpr int32 GrantedResources = 1000000;
	constexpr int32 SocketSlot = 1;
	constexpr int32 OriginSlot = 2;
	constexpr float SettleSeconds = 1.5f;
	constexpr float ShortSeconds = 0.5f;
	constexpr float ConvertDelaySeconds = 1.f;
	constexpr float WorkSeconds = 3.f;
	constexpr float AfterKillSeconds = 2.f;
	constexpr float EventTimeoutSeconds = 40.f;
	constexpr float PackUpTimeoutSeconds = 60.f;
	constexpr float BuildTimeoutSeconds = 200.f;
	constexpr float FastBuildTimeDilation = 10.f;
	constexpr int32 MaxForceFinishCalls = 5;
	constexpr float DriveToSiteDistance = 1500.f;
	constexpr float LineStartForward = 800.f;
	constexpr float LineEndForward = 2400.f;
	constexpr float WirePieceLength = 400.f;
	constexpr float FastDigSecondsPerMetre = 0.4f;
	constexpr float TrenchYaw = 90.f;

	const TCHAR* const HqTruck = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/SKDFZ-7/"
		"Ger_HQ_Truck.Ger_HQ_Truck_C");

	const ERTSResourceType AllResources[] = {
		ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal,
		ERTSResourceType::Resource_VehicleParts, ERTSResourceType::Resource_Fuel, ERTSResourceType::Resource_Ammo,
		ERTSResourceType::Blueprint_Weapon, ERTSResourceType::Blueprint_Vehicle,
		ERTSResourceType::Blueprint_Energy, ERTSResourceType::Blueprint_Construction
	};

	struct FBase
	{
		TWeakObjectPtr<ANomadicVehicle> Hq;
		TArray<TWeakObjectPtr<ABuildingExpansion>> Expansions;
		TArray<FBxpOptionData> Options;
		TMap<ERTSResourceType, int32> ResourcesBefore;
		int32 PendingSlot = SocketSlot;
	};

	using FState = TSharedRef<FBase>;

	void GrantResources(const FScenario& Scenario, const FState& State)
	{
		UPlayerResourceManager* Manager = FRTS_Statics::GetPlayerResourceManager(&Scenario.GetWorld());
		if (not IsValid(Manager))
		{
			return;
		}
		for (const ERTSResourceType Resource : AllResources)
		{
			State->ResourcesBefore.Add(Resource, Manager->GetResourceAmount(Resource));
			// Raises storage and amount alike.
			Manager->CheatAddStorage(Resource, GrantedResources);
		}
	}

	void RestoreResources(const FScenario& Scenario, const FState& State)
	{
		UPlayerResourceManager* Manager = FRTS_Statics::GetPlayerResourceManager(&Scenario.GetWorld());
		if (not IsValid(Manager))
		{
			return;
		}
		for (const TPair<ERTSResourceType, int32>& Before : State->ResourcesBefore)
		{
			Manager->CheatAddStorage(Before.Key, -GrantedResources);
			(void)Manager->AddResource(Before.Key, Before.Value - Manager->GetResourceAmount(Before.Key));
		}
	}

	ANomadicVehicle* GetLivingHq(const FState& State)
	{
		ANomadicVehicle* Hq = State->Hq.Get();
		return Hq && RTSFunctionLibrary::RTSIsValid(Hq) ? Hq : nullptr;
	}

	TArray<AActor*> HqVictim(const FState& State)
	{
		TArray<AActor*> Victims;
		if (State->Hq.IsValid())
		{
			Victims.Add(State->Hq.Get());
		}
		return Victims;
	}

	TArray<AActor*> ExpansionVictims(const FState& State)
	{
		TArray<AActor*> Victims;
		const ANomadicVehicle* Hq = State->Hq.Get();
		if (not Hq)
		{
			return Victims;
		}
		for (const FBuildingExpansionItem& Item : Hq->GetBuildingExpansions())
		{
			if (IsValid(Item.Expansion))
			{
				Victims.Add(Item.Expansion);
			}
		}
		return Victims;
	}

	void SpawnHq(FScenario& Scenario, const FState& State)
	{
		Scenario.Do(TEXT("spawn hq truck"), [&Scenario, State]
		{
			GrantResources(Scenario, State);
			State->Hq = Scenario.SpawnUnitAs<ANomadicVehicle>(HqTruck, HumanPlayer, Scenario.GetArena());
			(void)Scenario.Check(State->Hq.IsValid(), TEXT("hq_spawned"));
		});
		Scenario.Wait(SettleSeconds);
	}

	void OrderDeploy(FScenario& Scenario, const FState& State, const float Forward)
	{
		ANomadicVehicle* Hq = GetLivingHq(State);
		if (not Hq)
		{
			return;
		}
		const FVector Site = Forward > 0.f ? Scenario.GetGround(FVector(Forward, 0.f, 0.f)) : Hq->GetActorLocation();
		const ECommandQueueError Error = Hq->CreateBuildingAtLocation(Site, FRotator::ZeroRotator, true);
		(void)Scenario.Check(Error == ECommandQueueError::NoError, TEXT("deploy_ordered"));
	}

	/** Deploys where the truck stands; montages and the deploy animation need rendering, so they are skipped. */
	void Deploy(FScenario& Scenario, const FState& State)
	{
		Scenario.Do(TEXT("order deploy"), [&Scenario, State] { OrderDeploy(Scenario, State, 0.f); });
		Scenario.Wait(ConvertDelaySeconds);
		Scenario.WaitUntil(TEXT("deployed"), [State]
		{
			ANomadicVehicle* Hq = GetLivingHq(State);
			if (not Hq || Hq->GetNomadicStatus() == ENomadStatus::Building)
			{
				return true;
			}
			(void)Hq->ShippingTest_ForceFinishConversionToBuilding();
			return Hq->GetNomadicStatus() == ENomadStatus::Building;
		}, EventTimeoutSeconds);
	}

	bool GetBxpOwner(const FState& State, TScriptInterface<IBuildingExpansionOwner>& OutOwner)
	{
		ANomadicVehicle* Hq = GetLivingHq(State);
		if (not Hq)
		{
			return false;
		}
		OutOwner.SetObject(Hq);
		OutOwner.SetInterface(static_cast<IBuildingExpansionOwner*>(Hq));
		return true;
	}

	const FBxpOptionData* FindOption(const FState& State, const int32 Slot)
	{
		const EBxpConstructionType Wanted = Slot == SocketSlot
			                                    ? EBxpConstructionType::Socket
			                                    : EBxpConstructionType::AtBuildingOrigin;
		return State->Options.FindByPredicate([Wanted](const FBxpOptionData& Option)
		{
			return Option.BxpConstructionRules.ConstructionType == Wanted;
		});
	}

	/** The click on the build option of the command card: starts the async load of the expansion. */
	void RequestExpansion(FScenario& Scenario, const FState& State, const int32 Slot)
	{
		TScriptInterface<IBuildingExpansionOwner> Owner;
		ACPPController* Controller = Scenario.GetPlayer();
		if (not IsValid(Controller) || not GetBxpOwner(State, Owner))
		{
			return;
		}
		State->Options = State->Hq->GetUnlockedBuildingExpansionTypes();
		State->PendingSlot = Slot;
		const FBxpOptionData* Option = FindOption(State, Slot);
		if (not Scenario.Check(Option != nullptr, TEXT("hq_offers_expansion")))
		{
			return;
		}
		Controller->ExpandBuildingWithBxpAndStartPreview(*Option, Owner, Slot, false);
	}

	bool GetPlacementLocation(const FState& State, FVector& OutLocation)
	{
		ANomadicVehicle* Hq = GetLivingHq(State);
		const UStaticMeshComponent* Mesh = Hq ? Hq->GetAttachToMeshComponent() : nullptr;
		if (not Mesh)
		{
			return false;
		}
		OutLocation = Mesh->GetComponentLocation();
		if (State->PendingSlot != SocketSlot)
		{
			return true;
		}
		const TArray<UStaticMeshSocket*> Sockets = Hq->GetFreeSocketList(SocketSlot);
		if (Sockets.IsEmpty())
		{
			return false;
		}
		OutLocation = Mesh->GetSocketLocation(Sockets[0]->SocketName);
		return true;
	}

	/** The placement click. With a dead owner the preview is still open, so the click still happens. */
	bool ClickPlaceExpansion(FScenario& Scenario, const FState& State)
	{
		ACPPController* Controller = Scenario.GetPlayer();
		if (not IsValid(Controller) || not Controller->MapTest_GetIsBxpWaitingForPlacement())
		{
			return false;
		}
		FVector Location = Scenario.GetArena();
		(void)GetPlacementLocation(State, Location);
		if (not IsValid(Controller->CPPConstructionPreviewRef))
		{
			return false;
		}
		(void)Controller->CPPConstructionPreviewRef->ShippingTest_PrimeBxpPlacementAtLocation(Location);
		return Controller->MapTest_PlaceLoadedBxpAtLocation(Location);
	}

	void AddExpansion(FScenario& Scenario, const FState& State, const int32 Slot)
	{
		Scenario.Do(TEXT("pick expansion"), [&Scenario, State, Slot] { RequestExpansion(Scenario, State, Slot); });
		Scenario.WaitUntil(TEXT("expansion loaded"), [&Scenario]
		{
			const ACPPController* Controller = Scenario.GetPlayer();
			return IsValid(Controller) && Controller->MapTest_GetIsBxpWaitingForPlacement();
		}, EventTimeoutSeconds);
		Scenario.Do(TEXT("place expansion"), [&Scenario, State]
		{
			const bool bPlaced = ClickPlaceExpansion(Scenario, State);
			(void)Scenario.Check(bPlaced || Scenario.GetHasKilled(), TEXT("expansion_placed"));
		});
		Scenario.Wait(ShortSeconds);
	}

	void CancelPreview(FScenario& Scenario, const FState& State)
	{
		TScriptInterface<IBuildingExpansionOwner> Owner;
		ACPPController* Controller = Scenario.GetPlayer();
		const FBxpOptionData* Option = FindOption(State, State->PendingSlot);
		// The preview outlives its owner, so it is cancelled with a dead one, or with none once it is freed.
		if (ANomadicVehicle* Hq = State->Hq.Get())
		{
			Owner.SetObject(Hq);
			Owner.SetInterface(static_cast<IBuildingExpansionOwner*>(Hq));
		}
		if (IsValid(Controller) && Option)
		{
			Controller->OnClickedCancelBxpPlacement(Owner, false, Option->ExpansionType);
		}
	}

	void OrderPackUp(FScenario& Scenario, const FState& State)
	{
		ACPPController* Controller = Scenario.GetPlayer();
		if (ANomadicVehicle* Hq = GetLivingHq(State); Hq && IsValid(Controller))
		{
			Controller->ConvertBackToVehicle(Hq);
		}
	}

	void WaitUntilTruck(FScenario& Scenario, const FState& State)
	{
		Scenario.WaitUntil(TEXT("packed up"), [State]
		{
			const ANomadicVehicle* Hq = GetLivingHq(State);
			return not Hq || Hq->GetNomadicStatus() == ENomadStatus::Truck;
		}, PackUpTimeoutSeconds);
	}

	void Finish(FScenario& Scenario, const FState& State)
	{
		Scenario.Wait(AfterKillSeconds);
		Scenario.Do(TEXT("restore resources"), [&Scenario, State]
		{
			const ACPPController* Controller = Scenario.GetPlayer();
			if (IsValid(Controller) && Controller->MapTest_GetIsBxpWaitingForPlacement())
			{
				CancelPreview(Scenario, State);
			}
			(void)Scenario.Check(
				not IsValid(Controller) || not Controller->MapTest_GetIsBxpWaitingForPlacement(),
				TEXT("no_preview_left_open"));
			RestoreResources(Scenario, State);
		});
	}

	void WaitForPreview(FScenario& Scenario)
	{
		Scenario.WaitUntil(TEXT("expansion loaded"), [&Scenario]
		{
			const ACPPController* Controller = Scenario.GetPlayer();
			return IsValid(Controller) && Controller->MapTest_GetIsBxpWaitingForPlacement();
		}, EventTimeoutSeconds);
	}

	bool GetAreExpansionsBuilt(const FState& State)
	{
		const TArray<AActor*> Expansions = ExpansionVictims(State);
		for (AActor* Actor : Expansions)
		{
			const ABuildingExpansion* Expansion = Cast<ABuildingExpansion>(Actor);
			if (Expansion && Expansion->GetBuildingExpansionStatus() != EBuildingExpansionStatus::BXS_Built)
			{
				return false;
			}
		}
		return not Expansions.IsEmpty();
	}

	/** Paid construction takes long, so the game runs faster until both expansions stand. */
	void WaitUntilBuilt(FScenario& Scenario, const FState& State)
	{
		Scenario.Do(TEXT("speed up"), [&Scenario]
		{
			UGameplayStatics::SetGlobalTimeDilation(&Scenario.GetWorld(), FastBuildTimeDilation);
		});
		Scenario.WaitUntil(TEXT("expansions built"), [State]
		{
			return not GetLivingHq(State) || GetAreExpansionsBuilt(State);
		}, BuildTimeoutSeconds);
		Scenario.Do(TEXT("normal speed"), [&Scenario]
		{
			UGameplayStatics::SetGlobalTimeDilation(&Scenario.GetWorld(), 1.f);
		});
	}

	// ---- Barriers and trenches.

	struct FLine
	{
		TWeakObjectPtr<ARTSBarbedWireLine> Wire;
		TWeakObjectPtr<ARTSFieldTrench> Trench;
	};

	TArray<AActor*> WirePieces(const TSharedRef<FLine>& State)
	{
		TArray<AActor*> Pieces;
		const ARTSBarbedWireLine* Wire = State->Wire.Get();
		if (not Wire)
		{
			return Pieces;
		}
		for (const FBarbedWirePieceRuntime& Piece : Wire->GetPieces())
		{
			if (AFieldConstruction* WireActor = Piece.WireActor.Get())
			{
				Pieces.Add(WireActor);
			}
		}
		return Pieces;
	}

	void TrackWirePieces(FScenario& Scenario, const TSharedRef<FLine>& State)
	{
		for (AActor* Piece : WirePieces(State))
		{
			Scenario.Track(Piece);
		}
	}

	void StartWire(FScenario& Scenario, const TSharedRef<FLine>& State)
	{
		ARTSBarbedWireLine* Wire = Scenario.GetWorld().SpawnActor<ARTSBarbedWireLine>();
		if (not Scenario.Check(IsValid(Wire), TEXT("wire_spawned")))
		{
			return;
		}
		Scenario.Track(Wire);
		State->Wire = Wire;
		const FVector Start = Scenario.GetGround(FVector(LineStartForward, 0.f, 0.f));
		const FVector End = Scenario.GetGround(FVector(LineEndForward, 0.f, 0.f));
		const TArray<FVector2D> Path = {FVector2D(Start), FVector2D(End)};
		Wire->SetPlannedPieces(
			ARTSBarbedWireLine::PlanAlongPath(Path, WirePieceLength, LineEndForward, false), Start.Z);
		Wire->StartConstruction(HumanPlayer, TMap<ERTSResourceType, int32>());
		(void)Scenario.Check(Wire->GetPieceCount() > 1, TEXT("wire_planned"));
	}

	void StartTrench(FScenario& Scenario, const TSharedRef<FLine>& State)
	{
		const FVector Start = Scenario.GetGround(FVector(LineStartForward, 0.f, 0.f));
		TArray<FFieldTrenchPiecePlacement> Pieces;
		FFieldTrenchOpenPort OpenPort;
		FFieldTrenchOpenPort UnusedExit;
		OpenPort.Location = FVector2D(Start);
		OpenPort.Yaw = FRotator::NormalizeAxis(TrenchYaw + 180.f);
		FieldTrenchLayout::PlacePieceOnPort(
			EFieldTrenchPiece::End, 0, OpenPort, Pieces.AddDefaulted_GetRef(), UnusedExit);
		OpenPort.Yaw = TrenchYaw;
		for (const EFieldTrenchPiece Straight : {EFieldTrenchPiece::Straight_500_A, EFieldTrenchPiece::Straight_250_A})
		{
			FieldTrenchLayout::PlacePieceOnPort(Straight, 0, OpenPort, Pieces.AddDefaulted_GetRef(), OpenPort);
		}
		FieldTrenchLayout::PlacePieceOnPort(
			EFieldTrenchPiece::End, 0, OpenPort, Pieces.AddDefaulted_GetRef(), UnusedExit);
		for (FFieldTrenchPiecePlacement& Piece : Pieces)
		{
			Piece.Location.Z = Start.Z;
		}
		ARTSFieldTrench* Trench = Scenario.GetWorld().SpawnActor<ARTSFieldTrench>(
			ARTSFieldTrench::StaticClass(), FTransform(Start));
		if (not Scenario.Check(IsValid(Trench), TEXT("trench_spawned")))
		{
			return;
		}
		Scenario.Track(Trench);
		State->Trench = Trench;
		Trench->SetDigSecondsPerMetre(FastDigSecondsPerMetre);
		Trench->StartConstruction(Pieces, HumanPlayer, TMap<ERTSResourceType, int32>());
	}
}

using namespace RTSCrashSuite;

// The truck drives to the site, turns and plays its montage; it dies in each of those.
RTS_CRASH_SCENARIO(FVehiclesDeploy, "Vehicles.Nomad.Deploy", EGroup::Field,
                   TEXT("driving"), TEXT("converting"), TEXT("montage"), TEXT("deployed"))
{
	using namespace Vehicles::Nomad;
	const FState State = MakeShared<FBase>();
	SpawnHq(Scenario, State);
	Scenario.Do(TEXT("order deploy away"), [&Scenario, State] { OrderDeploy(Scenario, State, DriveToSiteDistance); });
	Scenario.Wait(ShortSeconds);
	Scenario.KillPoint(TEXT("driving"), [State] { return HqVictim(State); });
	Scenario.WaitUntil(TEXT("converting"), [State]
	{
		const ANomadicVehicle* Hq = GetLivingHq(State);
		return not Hq || Hq->GetNomadicStatus() != ENomadStatus::Truck;
	}, EventTimeoutSeconds);
	Scenario.KillPoint(TEXT("converting"), [State] { return HqVictim(State); });
	Scenario.Wait(WorkSeconds);
	Scenario.KillPoint(TEXT("montage"), [State] { return HqVictim(State); });
	Scenario.Do(TEXT("finish deploy"), [State]
	{
		if (ANomadicVehicle* Hq = GetLivingHq(State))
		{
			(void)Hq->ShippingTest_ForceFinishConversionToBuilding();
		}
	});
	Scenario.KillPoint(TEXT("deployed"), [State] { return HqVictim(State); });
	Finish(Scenario, State);
}

// A deploy is cancelled half way and ordered again; timers and montage callbacks of the first one must be gone.
RTS_CRASH_SCENARIO(FVehiclesDeployCancel, "Vehicles.Nomad.DeployCancel", EGroup::Field,
                   TEXT("cancelled"), TEXT("redeploying"))
{
	using namespace Vehicles::Nomad;
	const FState State = MakeShared<FBase>();
	SpawnHq(Scenario, State);
	Scenario.Do(TEXT("order deploy"), [&Scenario, State] { OrderDeploy(Scenario, State, 0.f); });
	Scenario.Wait(ConvertDelaySeconds);
	Scenario.Do(TEXT("cancel"), [State]
	{
		if (ANomadicVehicle* Hq = GetLivingHq(State))
		{
			(void)Hq->StopCommand();
		}
	});
	Scenario.KillPoint(TEXT("cancelled"), [State] { return HqVictim(State); });
	Scenario.Wait(ShortSeconds);
	Scenario.Do(TEXT("order deploy again"), [&Scenario, State] { OrderDeploy(Scenario, State, 0.f); });
	Scenario.Wait(ShortSeconds);
	Scenario.KillPoint(TEXT("redeploying"), [State] { return HqVictim(State); });
	Scenario.Wait(WorkSeconds);
	Finish(Scenario, State);
}

RTS_CRASH_SCENARIO(FVehiclesPackUp, "Vehicles.Nomad.PackUp", EGroup::Field,
                   TEXT("packing"), TEXT("cancelled"), TEXT("packing_again"), TEXT("truck"))
{
	using namespace Vehicles::Nomad;
	const FState State = MakeShared<FBase>();
	SpawnHq(Scenario, State);
	Deploy(Scenario, State);
	Scenario.Do(TEXT("pack up"), [&Scenario, State] { OrderPackUp(Scenario, State); });
	Scenario.KillPoint(TEXT("packing"), [State] { return HqVictim(State); });
	Scenario.Wait(ShortSeconds);
	Scenario.Do(TEXT("cancel pack up"), [&Scenario, State]
	{
		ACPPController* Controller = Scenario.GetPlayer();
		if (ANomadicVehicle* Hq = GetLivingHq(State); Hq && IsValid(Controller))
		{
			Controller->CancelVehicleConversion(Hq);
		}
	});
	Scenario.KillPoint(TEXT("cancelled"), [State] { return HqVictim(State); });
	Scenario.Wait(ShortSeconds);
	Scenario.Do(TEXT("pack up again"), [&Scenario, State] { OrderPackUp(Scenario, State); });
	Scenario.Wait(WorkSeconds);
	Scenario.KillPoint(TEXT("packing_again"), [State] { return HqVictim(State); });
	WaitUntilTruck(Scenario, State);
	Scenario.KillPoint(TEXT("truck"), [State] { return HqVictim(State); });
	Finish(Scenario, State);
}

// The owner dies while the expansion class loads or while its preview waits, and the player still clicks.
RTS_CRASH_SCENARIO(FVehiclesBxpPreviewPlace, "Vehicles.Bxp.PreviewThenPlace", EGroup::Field,
                   TEXT("loading"), TEXT("previewing"), TEXT("placed"))
{
	using namespace Vehicles::Nomad;
	const FState State = MakeShared<FBase>();
	SpawnHq(Scenario, State);
	Deploy(Scenario, State);
	Scenario.Do(TEXT("pick expansion"), [&Scenario, State] { RequestExpansion(Scenario, State, SocketSlot); });
	Scenario.KillPoint(TEXT("loading"), [State] { return HqVictim(State); });
	Scenario.WaitUntil(TEXT("expansion loaded"), [&Scenario]
	{
		const ACPPController* Controller = Scenario.GetPlayer();
		return IsValid(Controller) && Controller->MapTest_GetIsBxpWaitingForPlacement();
	}, EventTimeoutSeconds);
	Scenario.KillPoint(TEXT("previewing"), [State] { return HqVictim(State); });
	Scenario.Wait(ShortSeconds);
	Scenario.Do(TEXT("click place"), [&Scenario, State]
	{
		const bool bPlaced = ClickPlaceExpansion(Scenario, State);
		(void)Scenario.Check(bPlaced || Scenario.GetHasKilled(), TEXT("expansion_placed"));
	});
	Scenario.KillPoint(TEXT("placed"), [State] { return ExpansionVictims(State); });
	Finish(Scenario, State);
}

// The preview is cancelled instead: before the load returns and after the owner died.
RTS_CRASH_SCENARIO(FVehiclesBxpPreviewCancel, "Vehicles.Bxp.PreviewThenCancel", EGroup::Field,
                   TEXT("previewing"), TEXT("cancelled"))
{
	using namespace Vehicles::Nomad;
	const FState State = MakeShared<FBase>();
	SpawnHq(Scenario, State);
	Deploy(Scenario, State);
	Scenario.Do(TEXT("pick and cancel at once"), [&Scenario, State]
	{
		RequestExpansion(Scenario, State, OriginSlot);
		CancelPreview(Scenario, State);
		RequestExpansion(Scenario, State, SocketSlot);
	});
	WaitForPreview(Scenario);
	Scenario.KillPoint(TEXT("previewing"), [State] { return HqVictim(State); });
	Scenario.Do(TEXT("cancel"), [&Scenario, State] { CancelPreview(Scenario, State); });
	Scenario.KillPoint(TEXT("cancelled"), [State] { return HqVictim(State); });
	Finish(Scenario, State);
}

// Two expansions in paid construction: the ticking pair walks the owner's item list while it shrinks.
RTS_CRASH_SCENARIO(FVehiclesBxpConstruction, "Vehicles.Bxp.Construction", EGroup::Field,
                   TEXT("owner"), TEXT("expansion"), TEXT("after_cancel"))
{
	using namespace Vehicles::Nomad;
	const FState State = MakeShared<FBase>();
	SpawnHq(Scenario, State);
	Deploy(Scenario, State);
	AddExpansion(Scenario, State, SocketSlot);
	AddExpansion(Scenario, State, OriginSlot);
	Scenario.KillPoint(TEXT("owner"), [State] { return HqVictim(State); });
	Scenario.KillPoint(TEXT("expansion"), [State] { return ExpansionVictims(State); });
	Scenario.Wait(WorkSeconds);
	Scenario.Do(TEXT("cancel first construction"), [&Scenario, State]
	{
		TScriptInterface<IBuildingExpansionOwner> Owner;
		ACPPController* Controller = Scenario.GetPlayer();
		const TArray<AActor*> Expansions = ExpansionVictims(State);
		if (not Expansions.IsEmpty() && IsValid(Controller) && GetBxpOwner(State, Owner))
		{
			Controller->CancelBuildingExpansionConstruction(Owner, Cast<ABuildingExpansion>(Expansions[0]), false);
		}
	});
	Scenario.KillPoint(TEXT("after_cancel"), [State] { return HqVictim(State); });
	Scenario.Wait(WorkSeconds);
	Scenario.Do(TEXT("sell hq"), [State]
	{
		if (ANomadicVehicle* Hq = GetLivingHq(State))
		{
			(void)Hq->SellBuilding();
		}
	});
	Finish(Scenario, State);
}

// Packing up while the expansions are still paid for refunds and destroys them instead of packing them.
RTS_CRASH_SCENARIO(FVehiclesBxpPackUnbuilt, "Vehicles.Bxp.PackUpUnbuilt", EGroup::Field,
                   TEXT("packing_owner"), TEXT("packing_expansion"), TEXT("packed"))
{
	using namespace Vehicles::Nomad;
	const FState State = MakeShared<FBase>();
	SpawnHq(Scenario, State);
	Deploy(Scenario, State);
	AddExpansion(Scenario, State, SocketSlot);
	AddExpansion(Scenario, State, OriginSlot);
	Scenario.Do(TEXT("pack up"), [&Scenario, State] { OrderPackUp(Scenario, State); });
	Scenario.KillPoint(TEXT("packing_owner"), [State] { return HqVictim(State); });
	Scenario.KillPoint(TEXT("packing_expansion"), [State] { return ExpansionVictims(State); });
	WaitUntilTruck(Scenario, State);
	Scenario.KillPoint(TEXT("packed"), [State] { return HqVictim(State); });
	Finish(Scenario, State);
}

// Pack up with expansions and redeploy: the batch load of the packed ones returns a frame after its owner died.
RTS_CRASH_SCENARIO(FVehiclesBxpRedeploy, "Vehicles.Bxp.PackUpRedeploy", EGroup::Field,
                   TEXT("packing"), TEXT("expansion_packing"), TEXT("packed"), TEXT("replacing"),
                   TEXT("packing_replaced"))
{
	using namespace Vehicles::Nomad;
	const FState State = MakeShared<FBase>();
	SpawnHq(Scenario, State);
	Deploy(Scenario, State);
	AddExpansion(Scenario, State, SocketSlot);
	AddExpansion(Scenario, State, OriginSlot);
	WaitUntilBuilt(Scenario, State);
	Scenario.Do(TEXT("pack up"), [&Scenario, State] { OrderPackUp(Scenario, State); });
	Scenario.KillPoint(TEXT("packing"), [State] { return HqVictim(State); });
	Scenario.KillPoint(TEXT("expansion_packing"), [State] { return ExpansionVictims(State); });
	WaitUntilTruck(Scenario, State);
	Scenario.KillPoint(TEXT("packed"), [State] { return HqVictim(State); });
	Scenario.Do(TEXT("order redeploy"), [&Scenario, State] { OrderDeploy(Scenario, State, 0.f); });
	Scenario.Wait(ConvertDelaySeconds);
	// The kill below runs in the same tick, so the packed expansions are still loading.
	Scenario.Do(TEXT("finish redeploy"), [&Scenario, State]
	{
		ANomadicVehicle* Hq = GetLivingHq(State);
		if (not Hq)
		{
			return;
		}
		for (int32 Call = 0; Call < MaxForceFinishCalls && Hq->GetNomadicStatus() != ENomadStatus::Building; ++Call)
		{
			(void)Hq->ShippingTest_ForceFinishConversionToBuilding();
		}
		(void)Scenario.Check(Hq->GetIsAsyncBatchLoadingAttachedPackedExpansions(), TEXT("packed_bxps_loading"));
	});
	Scenario.KillPoint(TEXT("replacing"), [State] { return HqVictim(State); });
	Scenario.Wait(WorkSeconds);
	Scenario.Do(TEXT("pack up replaced"), [&Scenario, State] { OrderPackUp(Scenario, State); });
	Scenario.Wait(ShortSeconds);
	Scenario.KillPoint(TEXT("packing_replaced"), [State] { return HqVictim(State); });
	Finish(Scenario, State);
}

// The line builds piece by piece while pieces or the whole line disappear; it removes itself on the next tick.
RTS_CRASH_SCENARIO(FVehiclesBarbedWire, "Vehicles.Barrier.BarbedWire", EGroup::Field,
                   TEXT("stringing"), TEXT("first_piece"), TEXT("line"))
{
	using namespace Vehicles::Nomad;
	const TSharedRef<FLine> State = MakeShared<FLine>();
	Scenario.Do(TEXT("start wire"), [&Scenario, State] { StartWire(Scenario, State); });
	Scenario.Wait(ShortSeconds);
	Scenario.KillPoint(TEXT("stringing"), [State] { return TArray<AActor*>{State->Wire.Get()}; });
	Scenario.WaitUntil(TEXT("first piece"), [&Scenario, State]
	{
		TrackWirePieces(Scenario, State);
		return not State->Wire.IsValid() || not WirePieces(State).IsEmpty();
	}, EventTimeoutSeconds);
	Scenario.KillPoint(TEXT("first_piece"), [State] { return WirePieces(State); });
	Scenario.Wait(WorkSeconds);
	Scenario.Do(TEXT("track pieces"), [&Scenario, State] { TrackWirePieces(Scenario, State); });
	Scenario.KillPoint(TEXT("line"), [State] { return TArray<AActor*>{State->Wire.Get()}; });
	Scenario.Wait(AfterKillSeconds);
}

// The trench digs, is sold from and goes away with its deferred cover refresh still pending.
RTS_CRASH_SCENARIO(FVehiclesTrench, "Vehicles.Barrier.FieldTrench", EGroup::Field,
                   TEXT("digging"), TEXT("dug"), TEXT("sold_piece"))
{
	using namespace Vehicles::Nomad;
	const TSharedRef<FLine> State = MakeShared<FLine>();
	const FVictimGetter Victims = [State] { return TArray<AActor*>{State->Trench.Get()}; };
	Scenario.Do(TEXT("start trench"), [&Scenario, State] { StartTrench(Scenario, State); });
	Scenario.Wait(ShortSeconds);
	Scenario.KillPoint(TEXT("digging"), Victims);
	Scenario.WaitUntil(TEXT("dug"), [State]
	{
		return not State->Trench.IsValid() || not State->Trench->GetHasUnbuiltPieces();
	}, EventTimeoutSeconds);
	Scenario.KillPoint(TEXT("dug"), Victims);
	Scenario.Do(TEXT("sell a piece"), [&Scenario, State]
	{
		if (ARTSFieldTrench* Trench = State->Trench.Get())
		{
			(void)Scenario.Check(Trench->SellPiece(1), TEXT("piece_sold"));
		}
	});
	Scenario.KillPoint(TEXT("sold_piece"), Victims);
	Scenario.Wait(AfterKillSeconds);
}

#endif // RTS_WITH_CRASH_SUITE
