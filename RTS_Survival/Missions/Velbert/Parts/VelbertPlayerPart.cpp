// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertPlayerPart.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "EngineUtils.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Missions/Defeat/RTSDefeatType.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertUnits.h"
#include "RTS_Survival/Missions/Velbert/Hud/VelbertScreenPart.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertSitesPart.h"
#include "RTS_Survival/Missions/Velbert/Rules/VelbertHeadquartersRule.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

#define LOCTEXT_NAMESPACE "VelbertPlayer"

namespace VelbertPlayerPrivate
{
	// When the log gets the number of headquarters: the first after the profile's usual delivery, the last after the
	// longest wait for it.
	constexpr float CountSeconds[] = {12.f, 45.f};
	constexpr int32 NumCounts = UE_ARRAY_COUNT(CountSeconds);
	constexpr float QuietBeforeResultSeconds = 2.f;
	constexpr float RescueSeconds = 90.f;
	// One soldier alone counts as none.
	constexpr int32 LeastSoldiers = 2;
	// Without a sound device a line never ends.
	constexpr float MaxLastWordsSeconds = 10.f;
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
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT headquarters taken away %s"), *Truck.GetName());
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
			const int32 Missing = Room ? FVelbertHeadquartersRule::GetMissingRoom(Slot.Value.MaxCapacity, Room->MaxCapacity) : 0;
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

ACPPController* UVelbertPlayerPart::GetController() const
{
	return FRTS_Statics::GetRTSController(this);
}

ANomadicVehicle* UVelbertPlayerPart::GetHeadquarters() const
{
	return RTSFunctionLibrary::RTSIsValid(M_Headquarters.Get()) ? M_Headquarters.Get() : nullptr;
}

void UVelbertPlayerPart::OnBegin()
{
	bM_WantsDeployed = GetDirector()->GetState().bIsHqDeployed;
	if (URTSGameInstance* const Game = Cast<URTSGameInstance>(GetWorld()->GetGameInstance()))
	{
		Game->OnWorldMissionResultReporting.AddWeakLambda(this, [this](FWorldMissionResult& Result)
		{
			Result.BonusBlueprints = M_Payout;
		});
	}
}

void UVelbertPlayerPart::Step(const float Seconds)
{
	WatchHeadquarters(Seconds);
	CountHeadquarters(Seconds);
	WatchForRescue(Seconds);
	WaitForResult(Seconds);
}

void UVelbertPlayerPart::WatchForRescue(const float Seconds)
{
	const FVelbertState& State = GetDirector()->GetState();
	const bool bNeedsInfantry = State.Stage == EVelbertStageId::DarkStart && not State.GetIsSiteDone(EVelbertSite::ControlBunker);
	if (bM_HasBeenRescued || not bNeedsInfantry || GetHasInfantry() || GetCanTrainInfantry())
	{
		M_HelplessSeconds = 0.f;
		return;
	}
	M_HelplessSeconds += Seconds;
	const TArray<FEnemyPlacementUnit>& Squad = GetDirector()->GetForces().RescueSquad.Units;
	if (M_HelplessSeconds < VelbertPlayerPrivate::RescueSeconds || Squad.IsEmpty() || M_LastPlace.IsZero())
	{
		return;
	}
	bM_HasBeenRescued = true;
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT rescue_squad helpless=%.0f"), M_HelplessSeconds);
	constexpr bool bLooksThere = false;
	SpawnForceAt(Squad, M_LastPlace + FVector(GetDirector()->GetTuning().World.StartViewOffset, 0.0), bLooksThere);
	GetDirector()->GetScreen()->Say(TEXT("Velbert_Rescue"));
}

bool UVelbertPlayerPart::GetHasInfantry() const
{
	const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(Manager))
	{
		return true;
	}
	int32 Soldiers = 0;
	for (const ASquadUnit* const Soldier : Manager->GetSquadUnitsOfPlayerView(static_cast<uint8>(UVelbertSitesPart::HumanPlayer)))
	{
		Soldiers += IsValid(Soldier) ? 1 : 0;
	}
	return Soldiers >= VelbertPlayerPrivate::LeastSoldiers;
}

bool UVelbertPlayerPart::GetCanTrainInfantry() const
{
	for (TActorIterator<ANomadicVehicle> Truck(GetWorld()); Truck; ++Truck)
	{
		const URTSComponent* const Identity = Truck->FindComponentByClass<URTSComponent>();
		const UTrainerComponent* const Trainer = Truck->FindComponentByClass<UTrainerComponent>();
		const bool bIsMine = IsValid(Identity) && Identity->GetOwningPlayer() == UVelbertSitesPart::HumanPlayer;
		if (not bIsMine || not IsValid(Trainer) || not VelbertUnits::GetIsLiving(*Truck))
		{
			continue;
		}
		const bool bTrainsSquads = Trainer->GetTrainingOptions().ContainsByPredicate(
			[](const FTrainingOption& Option) { return Option.UnitType == EAllUnitType::UNType_Squad; });
		if (bTrainsSquads)
		{
			return true;
		}
	}
	return false;
}

void UVelbertPlayerPart::WatchHeadquarters(const float Seconds)
{
	if (ANomadicVehicle* const Known = GetHeadquarters())
	{
		M_SecondsWithoutHeadquarters = 0.f;
		M_LastPlace = Known->GetActorLocation();
		// The lines about the headquarters are anchored to this tag.
		Known->Tags.AddUnique(TEXT("VEL_HQ"));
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
		LookAtStart(Found[0]->GetActorLocation());
		bM_HasHadHeadquarters = true;
		return;
	}
	M_SecondsWithoutHeadquarters += Seconds;
	switch (FVelbertHeadquartersRule::GetNeed(bM_HasHadHeadquarters, GetIsProfileDone(), M_SecondsWithoutHeadquarters))
	{
	case EVelbertHeadquartersNeed::Lost:
		GetDirector()->EditRules().NoteHqLost();
		break;
	case EVelbertHeadquartersNeed::Spare:
		PlaceHeadquarters(bM_WantsDeployed);
		break;
	default:
		break;
	}
}

bool UVelbertPlayerPart::TryGetLastHeadquartersPlace(FVector& OutPlace) const
{
	OutPlace = M_LastPlace;
	return bM_HasHadHeadquarters && not M_LastPlace.IsZero();
}

bool UVelbertPlayerPart::GetIsProfileDone() const
{
	// Our own headquarters sets the same mark, so it only counts before that one stands.
	const ACPPController* const Controller = GetController();
	return not bM_HasPlacedOwn && IsValid(Controller) && Controller->GetHasPlayerProfileLoaded();
}

TArray<ANomadicVehicle*> UVelbertPlayerPart::FindAllHeadquarters() const
{
	TArray<ANomadicVehicle*> Found;
	for (TActorIterator<ANomadicVehicle> It(GetWorld()); It; ++It)
	{
		const URTSComponent* const Kind = It->GetRTSComponent();
		const bool bIsOne = RTSFunctionLibrary::RTSIsValid(*It) && IsValid(Kind)
			&& Kind->GetSubtypeAsNomadicSubtype() == ENomadicSubtype::Nomadic_GerHq
			&& FRTSPlayers::GetOwningPlayerOfActor(*It) == UVelbertSitesPart::HumanPlayer;
		if (bIsOne)
		{
			Found.Add(*It);
		}
	}
	return Found;
}

void UVelbertPlayerPart::RemoveLateTruck(ANomadicVehicle& Kept)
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
		const VelbertPlayerPrivate::FStock Stock = VelbertPlayerPrivate::TakeAway(*Truck);
		// The end of the profile's loading may have made that truck the player's headquarters.
		Controller->RegisterPlayerHQ(&Kept);
		VelbertPlayerPrivate::GiveStock(Kept, Stock);
	}
	LogHeadquarters();
}

void UVelbertPlayerPart::CountHeadquarters(const float Seconds)
{
	using namespace VelbertPlayerPrivate;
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

void UVelbertPlayerPart::LogHeadquarters() const
{
	const UPlayerResourceManager* const Resources = FRTS_Statics::GetPlayerResourceManager(this);
	const auto GetStock = [Resources](const ERTSResourceType Type)
	{
		return IsValid(Resources) ? Resources->GetResourceAmount(Type) : 0;
	};
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT headquarters count=%d own=%d after=%.0f radixite=%d metal=%d parts=%d"),
	       FindAllHeadquarters().Num(), bM_HasPlacedOwn, M_SecondsSinceStart, GetStock(ERTSResourceType::Resource_Radixite),
	       GetStock(ERTSResourceType::Resource_Metal), GetStock(ERTSResourceType::Resource_VehicleParts));
}

void UVelbertPlayerPart::PlaceHeadquarters(const bool bIsDeployed)
{
	bM_HasHadHeadquarters = true;
	UClass* const Kind = VelbertPlayerPrivate::LoadHeadquartersClass(*this);
	FVector2D Point;
	if (not IsValid(Kind) || not IsValid(GetController()) || not GetDirector()->GetLayout().TryGetPoint(TEXT("hq"), Point))
	{
		RTSFunctionLibrary::ReportError(TEXT("Velbert: no class or no place for the headquarters."));
		return;
	}
	// Only now, because loading the class can bring in the profile's truck.
	TArray<VelbertPlayerPrivate::FStock> Stocks;
	for (ANomadicVehicle* const Delivered : FindAllHeadquarters())
	{
		Stocks.Add(VelbertPlayerPrivate::TakeAway(*Delivered));
	}
	SpawnHeadquarters(*Kind, GetDirector()->GetGround(Point), bIsDeployed);
	const ANomadicVehicle* const Headquarters = GetHeadquarters();
	if (not Headquarters)
	{
		return;
	}
	for (const VelbertPlayerPrivate::FStock& Stock : Stocks)
	{
		VelbertPlayerPrivate::GiveStock(*Headquarters, Stock);
	}
}

void UVelbertPlayerPart::SpawnHeadquarters(UClass& Kind, const FVector& Place, const bool bIsDeployed)
{
	const FTransform Spot(FRotator::ZeroRotator, Place + FVector(0.0, 0.0, VelbertPlayerPrivate::LiftCm));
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
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT headquarters spawned deployed=%d"), bIsDeployed);
}

void UVelbertPlayerPart::ApplyCheckpoint(const FVelbertCheckpoint& Checkpoint)
{
	if (Checkpoint.bIsHqDeployed)
	{
		DeployHeadquartersNow();
	}
	SpawnForce(Checkpoint.Force, Checkpoint.ForcePoint);
}

AActor* UVelbertPlayerPart::GetHeadquartersActor() const
{
	return GetHeadquarters();
}

void UVelbertPlayerPart::DeployHeadquartersNow()
{
	const ANomadicVehicle* const Known = GetHeadquarters();
	if (Known && Known->GetNomadicStatus() == ENomadStatus::Building)
	{
		return;
	}
	constexpr bool bIsDeployed = true;
	PlaceHeadquarters(bIsDeployed);
}

void UVelbertPlayerPart::SpawnForce(const TArray<FEnemyPlacementUnit>& Units, const FName Point)
{
	FVector Base;
	if (not Units.IsEmpty() && GetDirector()->TryGetGround(Point, Base))
	{
		SpawnForceAt(Units, Base);
	}
}

void UVelbertPlayerPart::SpawnForceAt(const TArray<FEnemyPlacementUnit>& Units, const FVector& Base, const bool bLooksThere)
{
	using namespace VelbertPlayerPrivate;
	ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(Spawner))
	{
		return;
	}
	// A unit alone stands on the point itself.
	const int32 Columns = FMath::Clamp(Units.Num(), 1, ForceColumns);
	for (int32 Index = 0; Index < Units.Num(); ++Index)
	{
		const FVector2D Offset((Index / Columns) * ForceSpacingCm,
		                       (Index % Columns - Columns / 2) * ForceSpacingCm);
		const FTrainingOption Option = Units[Index].ToTrainingOption();
		const FVector Ground = GetDirector()->GetGround(FVector2D(Base) + Offset);
		const FVector Place = Option.UnitType == EAllUnitType::UNType_Squad ? VelbertUnits::FindRoom(*this, Ground) : Ground;
		// First, because a unit whose class is loaded may answer at once.
		++M_ForceComing;
		const bool bIsStarted = Spawner->AsyncSpawnOptionAtLocation(
			Option, Place + FVector(0.0, 0.0, LiftCm), this, Index,
			[WeakThis = MakeWeakObjectPtr(this)](const FTrainingOption& Made, AActor* const Unit, const int32 Id)
			{
				UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT force %d %s"), Id, *GetNameSafe(Unit));
				if (WeakThis.IsValid())
				{
					--WeakThis->M_ForceComing;
				}
			}, FRotator::ZeroRotator, UVelbertSitesPart::HumanPlayer);
		M_ForceComing -= bIsStarted ? 0 : 1;
	}
	if (bLooksThere)
	{
		MoveCamera(Base);
	}
}

void UVelbertPlayerPart::LookAtStart(const FVector& Headquarters) const
{
	// A later stage puts the camera at its own units.
	if (bM_HasHadHeadquarters || GetDirector()->GetState().Stage != EVelbertStageId::DarkStart)
	{
		return;
	}
	const FVector Place = Headquarters + FVector(GetDirector()->GetTuning().World.StartViewOffset, 0.0);
	MoveCamera(Place);
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT start_view at=%s"), *Place.ToCompactString());
}

void UVelbertPlayerPart::MoveCamera(const FVector& Place) const
{
	if (const ACPPController* const Controller = GetController())
	{
		Controller->FocusCameraOnLocation(Place);
	}
}

void UVelbertPlayerPart::Hear(const FVelbertEvent& Event)
{
	const bool bIsEnd = Event.Type == EVelbertEventType::Won || Event.Type == EVelbertEventType::Lost;
	if (bIsEnd)
	{
		EndMission();
	}
}

void UVelbertPlayerPart::EndMission()
{
	const FVelbertState& State = GetDirector()->GetState();
	M_Payout = State.bIsWon ? GetDirector()->GetTuning().GetPayout(State) : 0;
	bM_WaitsForResult = true;
	M_QuietSeconds = 0.f;
}

void UVelbertPlayerPart::WaitForResult(const float Seconds)
{
	if (not bM_WaitsForResult)
	{
		return;
	}
	// The stage starts its film in answer to the same event, so a short quiet means there is none (any more).
	const bool bIsFilmPlaying = GetDirector()->GetIsFilmPlaying();
	M_LastWordsSeconds = bIsFilmPlaying ? 0.f : M_LastWordsSeconds + Seconds;
	const bool bAreWordsLeft = GetDirector()->GetScreen()->GetIsAnybodySpeaking()
		&& M_LastWordsSeconds < VelbertPlayerPrivate::MaxLastWordsSeconds;
	M_QuietSeconds = bIsFilmPlaying || bAreWordsLeft ? 0.f : M_QuietSeconds + Seconds;
	if (M_QuietSeconds >= VelbertPlayerPrivate::QuietBeforeResultSeconds)
	{
		bM_WaitsForResult = false;
		ShowResult();
	}
}

void UVelbertPlayerPart::ShowResult() const
{
	const FVelbertState& State = GetDirector()->GetState();
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT result won=%d liebroken=%d mills=%d blueprints=%d hqlost=%d"), State.bIsWon,
	       State.bIsLieBroken, State.CountStandingMills(), M_Payout, State.bIsHqLost);
	AMissionManager* const Missions = FRTS_Statics::GetGameMissionManager(this);
	if (not IsValid(Missions))
	{
		return;
	}
	if (State.bIsWon)
	{
		// Only Continue brings the result to the world map; the menu button would throw the blueprints away.
		constexpr bool bShowBackToMenu = false;
		const FText Reason = State.bIsLieBroken ? LOCTEXT("WonHeld", "The workshop got away. {0} mills saved. {1} blueprints.")
		                                        : LOCTEXT("WonLie", "He believes it. {0} mills saved. {1} blueprints.");
		Missions->TriggerVictoryWithReason(bShowBackToMenu, FText::Format(
			Reason, FText::AsNumber(State.CountStandingMills()), FText::AsNumber(M_Payout)));
		return;
	}
	Missions->TriggerDefeatWithReason(
		State.bIsHqLost ? ERTSDefeatType::LostHQ : ERTSDefeatType::LostMainObjective,
		State.bIsHqLost ? LOCTEXT("HqLost", "The headquarters is lost.") : LOCTEXT("MillsLost", "All three mills are destroyed."));
}

#undef LOCTEXT_NAMESPACE
