// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawPlayerPart.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "EngineUtils.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/ReconFlight/GlobalAbilityVisionBubble.h"
#include "RTS_Survival/Missions/Defeat/RTSDefeatType.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/Missions/Warsaw/Data/WarsawData.h"
#include "RTS_Survival/Missions/Warsaw/Director/WarsawDirector.h"
#include "RTS_Survival/Missions/Warsaw/Enemy/WarsawUnits.h"
#include "RTS_Survival/Missions/Warsaw/Hud/WarsawScreenPart.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawSitesPart.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawTrucksPart.h"
#include "RTS_Survival/Missions/Warsaw/Rules/WarsawHeadquartersRule.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

#define LOCTEXT_NAMESPACE "WarsawPlayer"

namespace WarsawPlayerPrivate
{
	// When the log gets the number of headquarters: the first after the profile's usual delivery, the last after the
	// longest wait for it.
	constexpr float CountSeconds[] = {12.f, 45.f};
	constexpr int32 NumCounts = UE_ARRAY_COUNT(CountSeconds);
	constexpr float QuietBeforeResultSeconds = 2.f;
	// Without a sound device a line never ends.
	constexpr float MaxLastWordsSeconds = 10.f;
	constexpr float WholeMission = 36000.f;
	constexpr double LiftCm = 120.0;
	constexpr double ForceSpacingCm = 900.0;
	constexpr int32 ForceColumns = 5;

	using FStock = TMap<ERTSResourceType, FHarvesterCargoSlot>;

	/** @return What lay in the truck; the player's totals no longer count it. */
	FStock TakeAway(ANomadicVehicle& Truck)
	{
		FStock Stock;
		if (UResourceDropOff* const Store = Truck.GetResourceDropOff(); IsValid(Store))
		{
			Stock = Store->GetResourceDropOffCapacity();
			// The totals only follow while the truck still belongs to the player, so before it goes.
			Store->DeregisterForOwnerSale();
		}
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW headquarters taken away %s"), *Truck.GetName());
		Truck.Destroy();
		return Stock;
	}

	/** @brief Hands on what lay in the other truck: the mission's starting resources, when it was the first one. */
	void GiveStock(const ANomadicVehicle& Headquarters, const FStock& Stock)
	{
		UResourceDropOff* const Store = Headquarters.GetResourceDropOff();
		UPlayerResourceManager* const Resources = FRTS_Statics::GetPlayerResourceManager(&Headquarters);
		if (not IsValid(Store) || not IsValid(Resources))
		{
			return;
		}
		const FStock Own = Store->GetResourceDropOffCapacity();
		for (const TPair<ERTSResourceType, FHarvesterCargoSlot>& Slot : Stock)
		{
			const FHarvesterCargoSlot* const Room = Own.Find(Slot.Key);
			const int32 Missing = Room ? FWarsawHeadquartersRule::GetMissingRoom(Slot.Value.MaxCapacity, Room->MaxCapacity) : 0;
			if (Missing > 0)
			{
				Store->AddExpansionStorage(Slot.Key, Missing);
			}
			if (Slot.Value.CurrentAmount > 0)
			{
				(void)Resources->AddResource(Slot.Key, Slot.Value.CurrentAmount);
			}
		}
	}

	UClass* LoadHeadquartersClass(const UObject& Context)
	{
		const ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(&Context);
		if (not IsValid(Spawner))
		{
			return nullptr;
		}
		const FTrainingOption Option(EAllUnitType::UNType_Nomadic, static_cast<uint8>(ENomadicSubtype::Nomadic_GerHq));
		UClass* const Kind = Spawner->GetTrainingOptionClass(Option).LoadSynchronous();
		return IsValid(Kind) && Kind->IsChildOf(ANomadicVehicle::StaticClass()) ? Kind : nullptr;
	}
}

ACPPController* UWarsawPlayerPart::GetController() const
{
	return FRTS_Statics::GetRTSController(this);
}

ANomadicVehicle* UWarsawPlayerPart::GetHeadquarters() const
{
	return RTSFunctionLibrary::RTSIsValid(M_Headquarters.Get()) ? M_Headquarters.Get() : nullptr;
}

void UWarsawPlayerPart::OnBegin()
{
	bM_WantsDeployed = GetDirector()->GetState().bIsHqDeployed;
	ShowVault();
	if (URTSGameInstance* const Game = Cast<URTSGameInstance>(GetWorld()->GetGameInstance()))
	{
		Game->OnWorldMissionResultReporting.AddWeakLambda(this, [this](FWorldMissionResult& Result)
		{
			Result.BonusBlueprints = M_Payout;
		});
	}
	if (not GetDirector()->GetState().bIsGrainTruckCaptured)
	{
		SpawnStrandedTruck();
	}
}

void UWarsawPlayerPart::ShowVault() const
{
	FVector Vault;
	if (not GetDirector()->TryGetGround(TEXT("vision"), Vault))
	{
		return;
	}
	AGlobalAbilityVisionBubble* const Bubble = GetWorld()->SpawnActor<AGlobalAbilityVisionBubble>(
		Vault, FRotator::ZeroRotator);
	if (IsValid(Bubble))
	{
		Bubble->StartVision(GetDirector()->GetTuning().World.VaultVisionRadius, WarsawPlayerPrivate::WholeMission,
		                    static_cast<uint8>(UWarsawSitesPart::HumanPlayer));
	}
}

void UWarsawPlayerPart::SpawnStrandedTruck()
{
	FVector Place;
	if (GetDirector()->TryGetGround(TEXT("truck"), Place))
	{
		constexpr bool bIsCaptured = false;
		const float* const Yaw = GetDirector()->GetLayout().Yaws.Find(TEXT("truck"));
		GetDirector()->GetTrucks()->SpawnTruck(Place, Yaw ? *Yaw : 0.f, bIsCaptured);
	}
}

void UWarsawPlayerPart::Step(const float Seconds)
{
	WatchHeadquarters(Seconds);
	CountHeadquarters(Seconds);
	WaitForResult(Seconds);
}

void UWarsawPlayerPart::WatchHeadquarters(const float Seconds)
{
	if (ANomadicVehicle* const Known = GetHeadquarters())
	{
		M_SecondsWithoutHeadquarters = 0.f;
		const bool bIsDeployed = Known->GetNomadicStatus() == ENomadStatus::Building;
		if (bIsDeployed && not GetDirector()->GetState().bIsHqDeployed)
		{
			GetDirector()->EditRules().NoteHqDeployed();
		}
		RemoveLateTruck(*Known);
		return;
	}
	const TArray<ANomadicVehicle*> Found = FindAllHeadquarters();
	if (not Found.IsEmpty())
	{
		M_Headquarters = Found[0];
		bM_HasHadHeadquarters = true;
		return;
	}
	M_SecondsWithoutHeadquarters += Seconds;
	switch (FWarsawHeadquartersRule::GetNeed(bM_HasHadHeadquarters, GetIsProfileDone(), M_SecondsWithoutHeadquarters))
	{
	case EWarsawHeadquartersNeed::Lost:
		GetDirector()->EditRules().NoteHqLost();
		break;
	case EWarsawHeadquartersNeed::Spare:
		PlaceHeadquarters(bM_WantsDeployed);
		break;
	default:
		break;
	}
}

bool UWarsawPlayerPart::GetIsProfileDone() const
{
	// Our own headquarters sets the same mark, so it only counts before that one stands.
	const ACPPController* const Controller = GetController();
	return not bM_HasPlacedOwn && IsValid(Controller) && Controller->GetHasPlayerProfileLoaded();
}

TArray<ANomadicVehicle*> UWarsawPlayerPart::FindAllHeadquarters() const
{
	TArray<ANomadicVehicle*> Found;
	for (TActorIterator<ANomadicVehicle> It(GetWorld()); It; ++It)
	{
		const URTSComponent* const Kind = It->GetRTSComponent();
		const bool bIsOne = RTSFunctionLibrary::RTSIsValid(*It) && IsValid(Kind)
			&& Kind->GetSubtypeAsNomadicSubtype() == ENomadicSubtype::Nomadic_GerHq
			&& FRTSPlayers::GetOwningPlayerOfActor(*It) == UWarsawSitesPart::HumanPlayer;
		if (bIsOne)
		{
			Found.Add(*It);
		}
	}
	return Found;
}

void UWarsawPlayerPart::RemoveLateTruck(ANomadicVehicle& Kept)
{
	if (not bM_HasPlacedOwn)
	{
		return;
	}
	TArray<ANomadicVehicle*> Late = FindAllHeadquarters();
	Late.Remove(&Kept);
	ACPPController* const Controller = GetController();
	if (Late.IsEmpty() || not IsValid(Controller))
	{
		return;
	}
	for (ANomadicVehicle* const Truck : Late)
	{
		const WarsawPlayerPrivate::FStock Stock = WarsawPlayerPrivate::TakeAway(*Truck);
		// The end of the profile's loading may have made that truck the player's headquarters.
		Controller->RegisterPlayerHQ(&Kept);
		WarsawPlayerPrivate::GiveStock(Kept, Stock);
	}
	LogHeadquarters();
}

void UWarsawPlayerPart::CountHeadquarters(const float Seconds)
{
	using namespace WarsawPlayerPrivate;
	M_SecondsSinceStart += Seconds;
	if (M_CountsLogged >= NumCounts || M_SecondsSinceStart < CountSeconds[M_CountsLogged])
	{
		return;
	}
	const bool bIsLastCount = ++M_CountsLogged == NumCounts;
	// None yet can only be a fault after the longest wait, and a lost one has its own line.
	const bool bMayBeNone = bM_HasHadHeadquarters || not bIsLastCount;
	if (GetHeadquarters() || not bMayBeNone)
	{
		LogHeadquarters();
	}
}

void UWarsawPlayerPart::LogHeadquarters() const
{
	const UPlayerResourceManager* const Resources = FRTS_Statics::GetPlayerResourceManager(this);
	const auto GetStock = [Resources](const ERTSResourceType Type)
	{
		return IsValid(Resources) ? Resources->GetResourceAmount(Type) : 0;
	};
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW headquarters count=%d own=%d after=%.0f radixite=%d metal=%d parts=%d"),
	       FindAllHeadquarters().Num(), bM_HasPlacedOwn, M_SecondsSinceStart, GetStock(ERTSResourceType::Resource_Radixite),
	       GetStock(ERTSResourceType::Resource_Metal), GetStock(ERTSResourceType::Resource_VehicleParts));
}

void UWarsawPlayerPart::PlaceHeadquarters(const bool bIsDeployed)
{
	bM_HasHadHeadquarters = true;
	UClass* const Kind = WarsawPlayerPrivate::LoadHeadquartersClass(*this);
	FVector2D Point;
	if (not IsValid(Kind) || not IsValid(GetController()) || not GetDirector()->GetLayout().TryGetPoint(TEXT("hq"), Point))
	{
		RTSFunctionLibrary::ReportError(TEXT("Warsaw: no class or no place for the headquarters."));
		return;
	}
	// Only now, because loading the class can bring in the profile's truck.
	TArray<WarsawPlayerPrivate::FStock> Stocks;
	for (ANomadicVehicle* const Delivered : FindAllHeadquarters())
	{
		Stocks.Add(WarsawPlayerPrivate::TakeAway(*Delivered));
	}
	SpawnHeadquarters(*Kind, GetDirector()->GetGround(Point), bIsDeployed);
	const ANomadicVehicle* const Headquarters = GetHeadquarters();
	if (not Headquarters)
	{
		return;
	}
	for (const WarsawPlayerPrivate::FStock& Stock : Stocks)
	{
		WarsawPlayerPrivate::GiveStock(*Headquarters, Stock);
	}
}

void UWarsawPlayerPart::SpawnHeadquarters(UClass& Kind, const FVector& Place, const bool bIsDeployed)
{
	const FTransform Spot(FRotator::ZeroRotator, Place + FVector(0.0, 0.0, WarsawPlayerPrivate::LiftCm));
	ANomadicVehicle* const Headquarters = GetWorld()->SpawnActorDeferred<ANomadicVehicle>(
		&Kind, Spot, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not IsValid(Headquarters))
	{
		return;
	}
	// Protected on the vehicle; AMissionTestStartAtStage sets it the same way.
	const FBoolProperty* const StartsDeployed = FindFProperty<FBoolProperty>(
		ANomadicVehicle::StaticClass(), TEXT("bStartAsConvertedToBuilding"));
	if (bIsDeployed && StartsDeployed)
	{
		StartsDeployed->SetPropertyValue_InContainer(Headquarters, true);
	}
	bM_HasPlacedOwn = true;
	Headquarters->FinishSpawning(Spot);
	M_Headquarters = Headquarters;
	ACPPController* const Controller = GetController();
	Controller->RegisterPlayerHQ(Headquarters);
	Controller->MissionOnHqSpawned(FUnitCost());
	MoveCamera(Place);
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW headquarters spawned deployed=%d"), bIsDeployed);
}

void UWarsawPlayerPart::ApplyCheckpoint(const FWarsawCheckpoint& Checkpoint)
{
	if (Checkpoint.bIsHqDeployed)
	{
		DeployHeadquartersNow();
	}
	SpawnForce(Checkpoint.Force, Checkpoint.ForcePoint);
}

AActor* UWarsawPlayerPart::GetHeadquartersActor() const
{
	return GetHeadquarters();
}

void UWarsawPlayerPart::DeployHeadquartersNow()
{
	const ANomadicVehicle* const Known = GetHeadquarters();
	if (Known && Known->GetNomadicStatus() == ENomadStatus::Building)
	{
		return;
	}
	constexpr bool bIsDeployed = true;
	PlaceHeadquarters(bIsDeployed);
}

void UWarsawPlayerPart::SpawnForce(const TArray<FEnemyPlacementUnit>& Units, const FName Point)
{
	FVector Base;
	if (not Units.IsEmpty() && GetDirector()->TryGetGround(Point, Base))
	{
		SpawnForceAt(Units, Base);
	}
}

void UWarsawPlayerPart::SpawnForceAt(const TArray<FEnemyPlacementUnit>& Units, const FVector& Base)
{
	using namespace WarsawPlayerPrivate;
	ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(Spawner))
	{
		return;
	}
	for (int32 Index = 0; Index < Units.Num(); ++Index)
	{
		const FVector2D Offset((Index / ForceColumns) * ForceSpacingCm,
		                       (Index % ForceColumns - ForceColumns / 2) * ForceSpacingCm);
		const FTrainingOption Option = Units[Index].ToTrainingOption();
		const FVector Ground = GetDirector()->GetGround(FVector2D(Base) + Offset);
		const FVector Place = Option.UnitType == EAllUnitType::UNType_Squad ? WarsawUnits::FindRoom(*this, Ground) : Ground;
		(void)Spawner->AsyncSpawnOptionAtLocation(
			Option, Place + FVector(0.0, 0.0, LiftCm), this, Index,
			[](const FTrainingOption& Made, AActor* const Unit, const int32 Id)
			{
				UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW force %d %s"), Id, *GetNameSafe(Unit));
			}, FRotator::ZeroRotator, UWarsawSitesPart::HumanPlayer);
	}
	MoveCamera(Base);
}

void UWarsawPlayerPart::MoveCamera(const FVector& Place) const
{
	if (const ACPPController* const Controller = GetController())
	{
		Controller->FocusCameraOnLocation(Place);
	}
}

void UWarsawPlayerPart::Hear(const FWarsawEvent& Event)
{
	const bool bIsEnd = Event.Type == EWarsawEventType::Won || Event.Type == EWarsawEventType::Lost;
	if (bIsEnd)
	{
		EndMission(Event);
	}
}

void UWarsawPlayerPart::EndMission(const FWarsawEvent& Event)
{
	if (Event.Type == EWarsawEventType::Won)
	{
		M_Payout = GetDirector()->GetTuning().GetPayout(GetDirector()->GetState().GetSeedShare());
	}
	bM_WaitsForResult = true;
	M_QuietSeconds = 0.f;
}

void UWarsawPlayerPart::WaitForResult(const float Seconds)
{
	if (not bM_WaitsForResult)
	{
		return;
	}
	// The stage starts its film in answer to the same event, so a short quiet means there is none (any more).
	const bool bIsFilmPlaying = GetDirector()->GetIsFilmPlaying();
	M_LastWordsSeconds = bIsFilmPlaying ? 0.f : M_LastWordsSeconds + Seconds;
	const bool bAreWordsLeft = GetDirector()->GetScreen()->GetIsAnybodySpeaking()
		&& M_LastWordsSeconds < WarsawPlayerPrivate::MaxLastWordsSeconds;
	M_QuietSeconds = bIsFilmPlaying || bAreWordsLeft ? 0.f : M_QuietSeconds + Seconds;
	if (M_QuietSeconds >= WarsawPlayerPrivate::QuietBeforeResultSeconds)
	{
		bM_WaitsForResult = false;
		ShowResult();
	}
}

void UWarsawPlayerPart::ShowResult() const
{
	const FWarsawState& State = GetDirector()->GetState();
	const bool bIsVaultBurnt = State.GetIsVaultBurnt();
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW result won=%d seed=%.2f blueprints=%d vaultburnt=%d"), State.bIsWon,
	       State.GetSeedShare(), M_Payout, bIsVaultBurnt);
	AMissionManager* const Missions = FRTS_Statics::GetGameMissionManager(this);
	if (not IsValid(Missions))
	{
		return;
	}
	if (State.bIsWon)
	{
		// Only Continue brings the result to the world map; the menu button would throw the seed away.
		constexpr bool bShowBackToMenu = false;
		constexpr float FullPercent = 100.f;
		Missions->TriggerVictoryWithReason(bShowBackToMenu, FText::Format(
			LOCTEXT("Won", "{0} of the seed saved. {1} blueprints."), FText::AsPercent(State.GetShownSeedPercent() / FullPercent),
			FText::AsNumber(M_Payout)));
		return;
	}
	Missions->TriggerDefeatWithReason(
		bIsVaultBurnt ? ERTSDefeatType::LostMainObjective : ERTSDefeatType::LostHQ,
		bIsVaultBurnt ? LOCTEXT("VaultBurnt", "The seed has burnt.") : LOCTEXT("HqLost", "The headquarters is lost."));
}

#undef LOCTEXT_NAMESPACE
