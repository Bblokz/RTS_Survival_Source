// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawPlayerPart.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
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
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

#define LOCTEXT_NAMESPACE "WarsawPlayer"

namespace WarsawPlayerPrivate
{
	// The profile delivers the headquarters in the first seconds; after this a spare one comes.
	constexpr float WaitForProfileSeconds = 8.f;
	constexpr float LostSeconds = 1.f;
	constexpr float QuietBeforeResultSeconds = 2.f;
	// Without a sound device a line never ends.
	constexpr float MaxLastWordsSeconds = 10.f;
	constexpr float WholeMission = 36000.f;
	constexpr double LiftCm = 120.0;
	constexpr double ForceSpacingCm = 900.0;
	constexpr int32 ForceColumns = 5;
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
	WaitForResult(Seconds);
}

void UWarsawPlayerPart::WatchHeadquarters(const float Seconds)
{
	using namespace WarsawPlayerPrivate;
	if (const ANomadicVehicle* const Known = GetHeadquarters())
	{
		M_SecondsWithoutHeadquarters = 0.f;
		const bool bIsDeployed = Known->GetNomadicStatus() == ENomadStatus::Building;
		if (bIsDeployed && not GetDirector()->GetState().bIsHqDeployed)
		{
			GetDirector()->EditRules().NoteHqDeployed();
		}
		return;
	}
	const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(this);
	ANomadicVehicle* const Found = IsValid(Manager) ? Manager->GetPlayerHQ() : nullptr;
	if (RTSFunctionLibrary::RTSIsValid(Found))
	{
		M_Headquarters = Found;
		bM_HasHadHeadquarters = true;
		return;
	}
	M_SecondsWithoutHeadquarters += Seconds;
	if (bM_HasHadHeadquarters && M_SecondsWithoutHeadquarters >= LostSeconds)
	{
		GetDirector()->EditRules().NoteHqLost();
		return;
	}
	if (not bM_HasHadHeadquarters && M_SecondsWithoutHeadquarters >= WaitForProfileSeconds)
	{
		SpawnHeadquarters(bM_WantsDeployed);
	}
}

void UWarsawPlayerPart::SpawnHeadquarters(const bool bIsDeployed)
{
	bM_HasHadHeadquarters = true;
	const ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(this);
	ACPPController* const Controller = GetController();
	FVector Place;
	if (not IsValid(Spawner) || not IsValid(Controller) || not GetDirector()->TryGetGround(TEXT("hq"), Place))
	{
		return;
	}
	const FTrainingOption Option(EAllUnitType::UNType_Nomadic, static_cast<uint8>(ENomadicSubtype::Nomadic_GerHq));
	UClass* const Kind = Spawner->GetTrainingOptionClass(Option).LoadSynchronous();
	if (not IsValid(Kind) || not Kind->IsChildOf(ANomadicVehicle::StaticClass()))
	{
		RTSFunctionLibrary::ReportError(TEXT("Warsaw: no class for the headquarters."));
		return;
	}
	const FTransform Spot(FRotator::ZeroRotator, Place + FVector(0.0, 0.0, WarsawPlayerPrivate::LiftCm));
	ANomadicVehicle* const Headquarters = GetWorld()->SpawnActorDeferred<ANomadicVehicle>(
		Kind, Spot, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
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
	Headquarters->FinishSpawning(Spot);
	M_Headquarters = Headquarters;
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
	const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(this);
	ANomadicVehicle* const Delivered = IsValid(Manager) ? Manager->GetPlayerHQ() : nullptr;
	if (IsValid(Delivered) && Delivered->GetNomadicStatus() == ENomadStatus::Building)
	{
		return;
	}
	if (IsValid(Delivered))
	{
		// The profile's truck would have unfolded long ago.
		Delivered->Destroy();
	}
	constexpr bool bIsDeployed = true;
	SpawnHeadquarters(bIsDeployed);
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
		Missions->TriggerVictoryWithReason(bShowBackToMenu, FText::Format(
			LOCTEXT("Won", "{0} of the seed saved. {1} blueprints."), FText::AsPercent(State.GetSeedShare()),
			FText::AsNumber(M_Payout)));
		return;
	}
	Missions->TriggerDefeatWithReason(
		bIsVaultBurnt ? ERTSDefeatType::LostMainObjective : ERTSDefeatType::LostHQ,
		bIsVaultBurnt ? LOCTEXT("VaultBurnt", "The seed has burnt.") : LOCTEXT("HqLost", "The headquarters is lost."));
}

#undef LOCTEXT_NAMESPACE
