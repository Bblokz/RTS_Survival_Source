// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

// Selection pointer test (-SelectionPointerTest): repeats the crash of the hover command icon on co-op Berlin. The
// player selects two units of one type, takes the primary one out of the selection with a shift marquee, that unit is
// destroyed and garbage is collected. Before the fix the game UI kept a pointer to the destroyed unit and handed it to
// the hover icon, whose IsValid check passed on the freed memory.
// In a co-op match the host runs the rounds with its own units and also spawns and destroys units of the guest. A guest
// with the switch runs the same rounds on its copies of those units and waits until the host destroys the one it left.
// Outside a match it ends with the delayed dig-in order of a mission: tanks die and are collected before the timer fires.
// Writes RTS_SELECTION_POINTER RESULT PASS|FAIL ...; compiled wherever the map tests are (never the plain Shipping exe).

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectableActorObjectsMaster.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectablePawnMaster.h"
#include "RTS_Survival/Missions/MissionClasses/DontLoseCommanderMission/DontLoseCommanderMission.h"
#include "RTS_Survival/Player/CommandTypeDecoder/PlayerCommandTypeDecoder.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/HoverCommandIcon/HoverCommandIconComponent.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "Tickable.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogSelectionPointerTest, Log, All);

namespace SelectionPointerTest
{
	const TCHAR* const UnitClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H."
		"Ger_Vehicle_PanzerIV_H_C");
	// Without weapons: the weapon panel keeps the guns of the main selected unit, and with them that whole unit, in memory. A
	// tank is therefore never freed while it is still the main unit, which hides a stale pointer to it.
	const TCHAR* const UnarmedUnitClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/Panzer1/Ger_Harvester_Panzer1."
		"Ger_Harvester_Panzer1_C");
	const FName ShiftPropertyName(TEXT("bIsHoldingShift"));
	constexpr int32 UnitCount = 2;
	constexpr float UnitSpacing = 1200.f;
	constexpr float SpawnHeight = 100.f;
	// Spots are used again: a match only selects units that the player can see, so they must stay near the camera.
	constexpr int32 SpawnSpots = 6;
	// The player's start, its UI and the unit card data load in this time.
	constexpr float StartDelaySeconds = 15.f;
	constexpr float SettleSeconds = 2.f;
	// The hover icon keeps a prediction for a moment; it has to ask for a new one with the unit gone.
	constexpr float HoverSeconds = 5.f;
	constexpr int32 Rounds = 6;
	// Outside a match this many rounds use the unarmed unit; the tanks follow.
	constexpr int32 UnarmedRounds = 4;
	// Enemies of the map can kill a unit during a round; such a round is run again.
	constexpr int32 MaxInterruptedRounds = 30;
	// The camera pawn and the guest's first units can arrive late in a match.
	constexpr float MaxWaitForUnitsSeconds = 180.f;
	constexpr float RetrySeconds = 1.f;
	// The host destroys one unit of the guest this long after both stood ready, long enough to select and deselect.
	constexpr float GuestUnitLifeSeconds = 12.f;
	constexpr float MaxWaitForHostKillSeconds = 45.f;
	// More than one, because a freed tank is not always noticed: its memory can still look intact.
	constexpr int32 DoomedDigInTanks = 5;
	// Something else in the game can keep a destroyed unit in memory for a while; the danger starts when it is really freed.
	constexpr float MaxWaitForCollectionSeconds = 5.f;
	constexpr float DigInDelaySeconds = 6.f;
	// Blocks of the size of a unit that are filled after a collection, as the rest of a real match would do.
	constexpr int32 MaxReuseBlocks = 16384;
	// Reads as the index of an object that always exists, so IsValid on the freed unit can pass.
	constexpr int32 ReusePattern = 5;
	const FName DigInFunctionName(TEXT("DiginFortifyVehicleOverTime"));

	enum class EStep : uint8
	{
		WaitForStart,
		SelectBoth,
		DeselectPrimary,
		DestroyDeselected,
		CollectGarbage,
		CheckAfterHover,
		StartDigIn,
		CheckDigIn,
		Done
	};

	/** @brief Runs the rounds on one game world; made when a world initialises with the switch on the command line. */
	class FRunner final : public FTickableGameObject
	{
	public:
		explicit FRunner(UWorld& InWorld)
			: M_World(&InWorld)
		{
		}

		virtual void Tick(float DeltaTime) override;
		virtual TStatId GetStatId() const override
		{
			RETURN_QUICK_DECLARE_CYCLE_STAT(FSelectionPointerTestRunner, STATGROUP_Tickables);
		}
		virtual bool IsTickable() const override
		{
			return M_World.IsValid() && (M_Step != EStep::Done || bM_ServesGuest);
		}
		virtual bool IsTickableWhenPaused() const override { return true; }

		bool GetIsForWorld(const UWorld* World) const { return M_World.Get() == World; }

	private:
		ACPPController* GetController() const;
		void KeepGameRunning(ACPPController& Controller) const;
		void RunStep(ACPPController& Controller);
		bool GetIsGuest() const { return FRTSNetRole::GetIsConnectedClient(M_World.Get()); }
		void WaitForUnits(const ACPPController& Controller);
		bool SpawnUnits(const ACPPController& Controller);
		bool FindGuestUnits();
		void ServeGuest(const ACPPController& Controller, float DeltaTime);
		void WaitForHostKill();
		static void RemoveDeadUnits(TArray<TWeakObjectPtr<ASelectablePawnMaster>>& Units);
		bool FillUnits(const ACPPController& Controller, const TCHAR* ClassPath, uint8 Player, float SideSpacing,
		               TArray<TWeakObjectPtr<ASelectablePawnMaster>>& Units);
		void SelectUnits(ACPPController& Controller, const TArray<ASelectablePawnMaster*>& Pawns, bool bWithShift) const;
		void SelectBoth(ACPPController& Controller);
		void DeselectPrimary(ACPPController& Controller);
		void DestroyDeselected();
		void ReuseFreedMemory();
		void HoverOverLivingUnit(ACPPController& Controller) const;
		void CheckPrimary(const ACPPController& Controller, const TCHAR* Name);
		void CheckPrimaryIsSelectedOrNone(const ACPPController& Controller);
		void LogSelection(const ACPPController& Controller, const TCHAR* Moment) const;
		ASelectablePawnMaster* GetLivingSelectedUnit() const;
		void StartDigIn(ACPPController& Controller);
		void CheckDigIn();
		void EndRound();
		void EndRound(bool bIsInterrupted);
		void GoTo(EStep Step, float DelaySeconds);
		void Check(bool bPassed, const TCHAR* Name);
		void Finish(const TCHAR* Reason);

		TWeakObjectPtr<UWorld> M_World;
		TArray<TWeakObjectPtr<ASelectablePawnMaster>> M_Units;
		// Units of the second player that the host spawns and destroys for the guest's rounds.
		TArray<TWeakObjectPtr<ASelectablePawnMaster>> M_GuestUnits;
		TWeakObjectPtr<ASelectablePawnMaster> M_Deselected;
		// Only compared, never read: the unit is gone when it is used.
		const void* M_FreedAddress = nullptr;
		int32 M_FreedSize = 0;
		TArray<TUniquePtr<int32[]>> M_ReuseBlocks;
		bool M_bIsMemoryReused = false;
		float M_WaitedForCollection = 0.f;
		int32 M_CollectedUnits = 0;
		bool M_bUsesUnarmedUnits = false;
		EStep M_Step = EStep::WaitForStart;
		float M_SecondsToNextStep = StartDelaySeconds;
		int32 M_Round = 0;
		int32 M_SpawnedUnits = 0;
		int32 M_InterruptedRounds = 0;
		TStrongObjectPtr<UMissionBase> M_DigInMission;
		TWeakObjectPtr<ASelectablePawnMaster> M_DigInSurvivor;
		float M_WaitedSeconds = 0.f;
		float M_SecondsToGuestKill = GuestUnitLifeSeconds;
		int32 M_GuestKills = 0;
		bool bM_ServesGuest = false;
		int32 M_ChecksPassed = 0;
		int32 M_ChecksFailed = 0;
	};

	ACPPController* FRunner::GetController() const
	{
		const UWorld* World = M_World.Get();
		return IsValid(World) ? Cast<ACPPController>(World->GetFirstPlayerController()) : nullptr;
	}

	void FRunner::KeepGameRunning(ACPPController& Controller) const
	{
		UPlayerStartGameControl* StartGameControl = Controller.FindComponentByClass<UPlayerStartGameControl>();
		if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
		{
			StartGameControl->PlayerStartedGame();
		}
		if (Controller.GetIsGameOnPause())
		{
			Controller.PauseAndLockGame(false);
			Controller.PauseGame(ERTSPauseGameOptions::ForceUnpause);
		}
	}

	void FRunner::Tick(const float DeltaTime)
	{
		ACPPController* Controller = GetController();
		if (not IsValid(Controller))
		{
			return;
		}
		const FRTSMatchStart* Match = FRTSMatchStart::Find(M_World.Get());
		if (Match == nullptr)
		{
			KeepGameRunning(*Controller);
		}
		else if (not Match->bReleased)
		{
			return;
		}
		else if (not GetIsGuest())
		{
			ServeGuest(*Controller, DeltaTime);
		}
		M_SecondsToNextStep -= DeltaTime;
		if (M_SecondsToNextStep <= 0.f && M_Step != EStep::Done)
		{
			RunStep(*Controller);
		}
	}

	void FRunner::RunStep(ACPPController& Controller)
	{
		switch (M_Step)
		{
		case EStep::WaitForStart:
			WaitForUnits(Controller);
			return;
		case EStep::SelectBoth:
			M_Step = EStep::DeselectPrimary;
			M_SecondsToNextStep = SettleSeconds;
			// Goes back to the start of a round when the selection is not complete.
			SelectBoth(Controller);
			return;
		case EStep::DeselectPrimary:
			DeselectPrimary(Controller);
			GoTo(EStep::DestroyDeselected, SettleSeconds);
			return;
		case EStep::DestroyDeselected:
			if (GetIsGuest())
			{
				WaitForHostKill();
				return;
			}
			DestroyDeselected();
			GoTo(EStep::CollectGarbage, SettleSeconds);
			return;
		case EStep::CollectGarbage:
			CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS, true);
			// Not IsStale: that is also true for a destroyed unit which is still in memory.
			if (M_Deselected.Get(true) != nullptr && M_WaitedForCollection < MaxWaitForCollectionSeconds)
			{
				M_WaitedForCollection += 1.f;
				GoTo(EStep::CollectGarbage, 1.f);
				return;
			}
			UE_LOG(LogSelectionPointerTest, Display, TEXT("RTS_SELECTION_POINTER COLLECTED freed=%d unarmed=%d waited=%.0f round=%d"),
			       M_Deselected.Get(true) == nullptr ? 1 : 0, M_bUsesUnarmedUnits ? 1 : 0, M_WaitedForCollection, M_Round);
			M_WaitedForCollection = 0.f;
			M_CollectedUnits += M_Deselected.Get(true) == nullptr ? 1 : 0;
			if (not M_bIsMemoryReused)
			{
				ReuseFreedMemory();
			}
			CheckPrimary(Controller, TEXT("primary_is_selected_after_collection"));
			GoTo(EStep::CheckAfterHover, HoverSeconds);
			return;
		case EStep::CheckAfterHover:
			HoverOverLivingUnit(Controller);
			CheckPrimary(Controller, TEXT("primary_is_selected_after_hover"));
			EndRound();
			return;
		case EStep::StartDigIn:
			StartDigIn(Controller);
			return;
		case EStep::CheckDigIn:
			CheckDigIn();
			return;
		case EStep::Done:
			return;
		}
	}

	void FRunner::StartDigIn(ACPPController& Controller)
	{
		// The function's parameters in the order of its declaration; it is protected, so it is called by name.
		struct FDigInParameters
		{
			ATankMaster* Tank = nullptr;
			float Delay = DigInDelaySeconds;
			int32 ID = 0;
		};
		UMissionBase* Mission = NewObject<UDontLoseCommanderMission>(&Controller);
		UFunction* DigInFunction = IsValid(Mission) ? Mission->FindFunction(DigInFunctionName) : nullptr;
		Check(DigInFunction && DigInFunction->ParmsSize == sizeof(FDigInParameters), TEXT("dig_in_function_found"));
		if (DigInFunction == nullptr || DigInFunction->ParmsSize != sizeof(FDigInParameters))
		{
			Finish(TEXT("no_dig_in_function"));
			return;
		}
		M_DigInMission.Reset(Mission);
		TArray<TWeakObjectPtr<ASelectablePawnMaster>> Tanks;
		for (int32 TankIndex = 0; TankIndex <= DoomedDigInTanks; ++TankIndex)
		{
			TArray<TWeakObjectPtr<ASelectablePawnMaster>> Pair;
			(void)FillUnits(Controller, UnitClassPath, RTSPlayers::HumanPlayer, UnitSpacing, Pair);
			Tanks.Append(Pair);
		}
		for (const TWeakObjectPtr<ASelectablePawnMaster>& Tank : Tanks)
		{
			FDigInParameters Parameters;
			Parameters.Tank = Cast<ATankMaster>(Tank.Get());
			Mission->ProcessEvent(DigInFunction, &Parameters);
		}
		M_DigInSurvivor = Tanks.IsEmpty() ? nullptr : Tanks.Pop();
		int32 Destroyed = 0;
		for (const TWeakObjectPtr<ASelectablePawnMaster>& Tank : Tanks)
		{
			Destroyed += Tank.IsValid() && Tank->Destroy() ? 1 : 0;
		}
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS, true);
		const bool bAllCollected = not Tanks.ContainsByPredicate([](const TWeakObjectPtr<ASelectablePawnMaster>& Tank)
		{
			return Tank.Get(true) != nullptr;
		});
		Check(Destroyed > DoomedDigInTanks && bAllCollected, TEXT("dig_in_tanks_are_collected_before_the_timer"));
		GoTo(EStep::CheckDigIn, DigInDelaySeconds + SettleSeconds);
	}

	void FRunner::CheckDigIn()
	{
		ASelectablePawnMaster* Survivor = M_DigInSurvivor.Get();
		const UDigInComponent* DigIn = IsValid(Survivor) ? Survivor->FindComponentByClass<UDigInComponent>() : nullptr;
		UE_LOG(LogSelectionPointerTest, Display, TEXT("RTS_SELECTION_POINTER DIG_IN tank_alive=%d has_component=%d movable=%d"),
		       RTSFunctionLibrary::RTSIsValid(Survivor) ? 1 : 0, IsValid(DigIn) ? 1 : 0,
		       IsValid(DigIn) && DigIn->GetIsMovable() ? 1 : 0);
		if (not RTSFunctionLibrary::RTSIsValid(Survivor) && ++M_InterruptedRounds < MaxInterruptedRounds)
		{
			// Killed on the map before the timer fired; the doomed tanks have passed, only the living one is missing.
			GoTo(EStep::StartDigIn, 0.f);
			return;
		}
		Check(IsValid(DigIn) && DigIn->GetIsDiggingInOrDugIn(), TEXT("living_tank_digs_in"));
		Finish(TEXT("complete"));
	}

	void FRunner::EndRound()
	{
		EndRound(GetLivingSelectedUnit() == nullptr);
	}

	void FRunner::EndRound(const bool bIsInterrupted)
	{
		bIsInterrupted ? ++M_InterruptedRounds : ++M_Round;
		if (M_Round >= Rounds || M_InterruptedRounds >= MaxInterruptedRounds)
		{
			Check(M_CollectedUnits > 0, TEXT("a_destroyed_unit_was_really_freed"));
			if (M_Round >= Rounds && FRTSMatchStart::Find(M_World.Get()) == nullptr)
			{
				GoTo(EStep::StartDigIn, 0.f);
				return;
			}
			Finish(M_Round >= Rounds ? TEXT("complete") : TEXT("units_keep_dying"));
			return;
		}
		GoTo(EStep::WaitForStart, 0.f);
	}

	void FRunner::WaitForUnits(const ACPPController& Controller)
	{
		if (GetIsGuest() ? FindGuestUnits() : SpawnUnits(Controller))
		{
			M_WaitedSeconds = 0.f;
			GoTo(EStep::SelectBoth, SettleSeconds);
			return;
		}
		M_WaitedSeconds += RetrySeconds;
		if (M_WaitedSeconds >= MaxWaitForUnitsSeconds)
		{
			Finish(TEXT("no_units"));
			return;
		}
		GoTo(EStep::WaitForStart, RetrySeconds);
	}

	bool FRunner::SpawnUnits(const ACPPController& Controller)
	{
		const bool bUseUnarmed = FRTSMatchStart::Find(M_World.Get()) == nullptr && M_Round < UnarmedRounds;
		if (M_bUsesUnarmedUnits && not bUseUnarmed)
		{
			// A harvester leaves a selection that also has tanks, so the last one must not stay.
			for (const TWeakObjectPtr<ASelectablePawnMaster>& Unit : M_Units)
			{
				if (Unit.IsValid())
				{
					Unit->Destroy();
				}
			}
			M_Units.Reset();
		}
		M_bUsesUnarmedUnits = bUseUnarmed;
		return FillUnits(Controller, bUseUnarmed ? UnarmedUnitClassPath : UnitClassPath, RTSPlayers::HumanPlayer, UnitSpacing,
		                 M_Units);
	}

	void FRunner::RemoveDeadUnits(TArray<TWeakObjectPtr<ASelectablePawnMaster>>& Units)
	{
		Units.RemoveAll([](const TWeakObjectPtr<ASelectablePawnMaster>& Unit)
		{
			return not RTSFunctionLibrary::RTSIsValid(Unit.Get());
		});
	}

	bool FRunner::FillUnits(const ACPPController& Controller, const TCHAR* ClassPath, const uint8 Player, const float SideSpacing,
	                        TArray<TWeakObjectPtr<ASelectablePawnMaster>>& Units)
	{
		UWorld* World = M_World.Get();
		UClass* UnitClass = LoadClass<ASelectablePawnMaster>(nullptr, ClassPath);
		const APawn* CameraPawn = Controller.GetPawn();
		if (not IsValid(World) || not IsValid(UnitClass) || not IsValid(CameraPawn))
		{
			return false;
		}
		RemoveDeadUnits(Units);
		while (Units.Num() < UnitCount)
		{
			// Every round spawns beside the units of the rounds before it.
			const FVector Location = CameraPawn->GetActorLocation()
				+ FVector(0.f, SideSpacing * (M_SpawnedUnits % SpawnSpots + 1), SpawnHeight);
			ASelectablePawnMaster* Unit = Cast<ASelectablePawnMaster>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
				*World, UnitClass, FTransform(Location), Player, ESpawnActorCollisionHandlingMethod::AlwaysSpawn));
			if (not IsValid(Unit))
			{
				return false;
			}
			// Enemies of the map must not end a round.
			Unit->SetCanBeDamaged(false);
			Units.Add(Unit);
			++M_SpawnedUnits;
		}
		return true;
	}

	bool FRunner::FindGuestUnits()
	{
		const UClass* UnitClass = LoadClass<ASelectablePawnMaster>(nullptr, UnitClassPath);
		if (not IsValid(UnitClass))
		{
			return false;
		}
		M_Units.Reset();
		for (TActorIterator<ASelectablePawnMaster> It(M_World.Get()); It && M_Units.Num() < UnitCount; ++It)
		{
			if (It->IsA(UnitClass) && RTSFunctionLibrary::RTSIsValid(*It)
				&& FRTSPlayers::GetOwningPlayerOfActor(*It) == FRTSPlayerStates::GetLocalPlayer(*It))
			{
				M_Units.Add(*It);
			}
		}
		return M_Units.Num() == UnitCount;
	}

	void FRunner::ServeGuest(const ACPPController& Controller, const float DeltaTime)
	{
		bM_ServesGuest = true;
		M_SecondsToGuestKill -= DeltaTime;
		if (M_SecondsToGuestKill > 0.f)
		{
			return;
		}
		M_SecondsToGuestKill = GuestUnitLifeSeconds;
		RemoveDeadUnits(M_GuestUnits);
		if (M_GuestUnits.Num() == UnitCount)
		{
			// Taken in turns, because the host does not know which one the guest took out of its selection.
			M_GuestUnits[M_GuestKills++ % UnitCount]->Destroy();
			return;
		}
		(void)FillUnits(Controller, UnitClassPath, FRTSMatchSlots::Guest, -UnitSpacing, M_GuestUnits);
	}

	void FRunner::WaitForHostKill()
	{
		if (not RTSFunctionLibrary::RTSIsValid(M_Deselected.Get()))
		{
			M_WaitedSeconds = 0.f;
			GoTo(EStep::CollectGarbage, SettleSeconds);
			return;
		}
		M_WaitedSeconds += RetrySeconds;
		if (GetLivingSelectedUnit() == nullptr || M_WaitedSeconds >= MaxWaitForHostKillSeconds)
		{
			// The host destroyed the other unit, or none in time: this round says nothing.
			M_WaitedSeconds = 0.f;
			EndRound(true);
			return;
		}
		GoTo(EStep::DestroyDeselected, RetrySeconds);
	}

	void FRunner::SelectUnits(ACPPController& Controller, const TArray<ASelectablePawnMaster*>& Pawns,
	                          const bool bWithShift) const
	{
		// The shift state is set by the input Blueprint and has no C++ setter.
		const FBoolProperty* ShiftProperty = FindFProperty<FBoolProperty>(ACPPController::StaticClass(), ShiftPropertyName);
		if (ShiftProperty == nullptr)
		{
			UE_LOG(LogSelectionPointerTest, Error, TEXT("RTS_SELECTION_POINTER no shift property on the controller"));
			return;
		}
		ShiftProperty->SetPropertyValue_InContainer(&Controller, bWithShift);
		Controller.SelectUnitsFromMarquee(TArray<ASquadUnit*>(), TArray<ASelectableActorObjectsMaster*>(), Pawns);
		ShiftProperty->SetPropertyValue_InContainer(&Controller, false);
	}

	void FRunner::SelectBoth(ACPPController& Controller)
	{
		TArray<ASelectablePawnMaster*> Pawns;
		for (const TWeakObjectPtr<ASelectablePawnMaster>& Unit : M_Units)
		{
			if (RTSFunctionLibrary::RTSIsValid(Unit.Get()))
			{
				Pawns.Add(Unit.Get());
			}
		}
		SelectUnits(Controller, Pawns, false);
		LogSelection(Controller, TEXT("select_both"));
		CheckPrimaryIsSelectedOrNone(Controller);
		if (Controller.TSelectedPawnMasters.Num() < UnitCount)
		{
			// A match does not select a unit that the player cannot see.
			EndRound(true);
			return;
		}
		const AActor* Primary = Controller.GetPrimarySelectedUnit();
		Check(Pawns.IsEmpty() ? Primary == nullptr : Pawns.Contains(Primary), TEXT("one_of_both_units_is_primary"));
	}

	void FRunner::DeselectPrimary(ACPPController& Controller)
	{
		M_Deselected = Cast<ASelectablePawnMaster>(Controller.GetPrimarySelectedUnit());
		if (not M_Deselected.IsValid())
		{
			// Both units died since they were selected.
			CheckPrimary(Controller, TEXT("no_primary_without_units"));
			return;
		}
		SelectUnits(Controller, {M_Deselected.Get()}, true);
		LogSelection(Controller, TEXT("deselect_primary"));
		CheckPrimaryIsSelectedOrNone(Controller);
		CheckPrimary(Controller, TEXT("primary_moves_to_the_unit_still_selected"));
	}

	void FRunner::DestroyDeselected()
	{
		if (M_Deselected.IsValid())
		{
			M_FreedAddress = M_Deselected.Get();
			M_FreedSize = M_Deselected->GetClass()->GetStructureSize();
			M_Deselected->Destroy();
			// Collected at once, or other allocations take the freed block before ReuseFreedMemory does.
			CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS, true);
			ReuseFreedMemory();
		}
	}

	void FRunner::HoverOverLivingUnit(ACPPController& Controller) const
	{
		// As ACPPController::Tick_UpdateHoverCommandIcon, which needs a real mouse over the map to come this far.
		UHoverCommandIconComponent* HoverIcon = Controller.FindComponentByClass<UHoverCommandIconComponent>();
		const UPlayerCommandTypeDecoder* Decoder = Controller.FindComponentByClass<UPlayerCommandTypeDecoder>();
		AActor* HoveredActor = GetLivingSelectedUnit();
		AActor* Primary = Controller.GetPrimarySelectedUnit();
		if (not IsValid(HoverIcon) || Decoder == nullptr || not IsValid(HoveredActor) || not IsValid(Primary))
		{
			UE_LOG(LogSelectionPointerTest, Display, TEXT("RTS_SELECTION_POINTER HOVER skipped round=%d"), M_Round);
			return;
		}
		HoverIcon->HideCommandIcon();
		HoverIcon->UpdateCommandIcon(*Decoder, HoveredActor, Primary, FVector2D::ZeroVector);
		UE_LOG(LogSelectionPointerTest, Display, TEXT("RTS_SELECTION_POINTER HOVER done round=%d"), M_Round);
	}

	void FRunner::ReuseFreedMemory()
	{
		// Without this the freed unit often still reads as a dead object, which hides a stale pointer.
		const int32 ValuesPerBlock = M_FreedSize / static_cast<int32>(sizeof(int32));
		M_bIsMemoryReused = false;
		M_ReuseBlocks.Reset();
		while (M_FreedAddress != nullptr && not M_bIsMemoryReused && M_ReuseBlocks.Num() < MaxReuseBlocks)
		{
			TUniquePtr<int32[]>& Block = M_ReuseBlocks.Add_GetRef(MakeUnique<int32[]>(ValuesPerBlock));
			for (int32 Index = 0; Index < ValuesPerBlock; ++Index)
			{
				Block[Index] = ReusePattern;
			}
			M_bIsMemoryReused = Block.Get() == M_FreedAddress;
		}
		UE_LOG(LogSelectionPointerTest, Display, TEXT("RTS_SELECTION_POINTER REUSE collected=%d same_address=%d blocks=%d unit_bytes=%d round=%d"),
		       M_Deselected.Get(true) == nullptr ? 1 : 0, M_bIsMemoryReused ? 1 : 0, M_ReuseBlocks.Num(), M_FreedSize, M_Round);
	}

	void FRunner::CheckPrimary(const ACPPController& Controller, const TCHAR* Name)
	{
		// Compared by address only: with the bug this pointer is dangling and must not be read.
		Check(Controller.GetPrimarySelectedUnit() == GetLivingSelectedUnit(), Name);
	}

	void FRunner::CheckPrimaryIsSelectedOrNone(const ACPPController& Controller)
	{
		const AActor* Primary = Controller.GetPrimarySelectedUnit();
		const bool bIsSelected = Controller.TSelectedPawnMasters.ContainsByPredicate(
			[Primary](const ASelectablePawnMaster* Pawn) { return Pawn == Primary; });
		Check(Primary == nullptr || bIsSelected, TEXT("primary_is_selected_or_none"));
	}

	void FRunner::LogSelection(const ACPPController& Controller, const TCHAR* Moment) const
	{
		const AActor* Primary = Controller.GetPrimarySelectedUnit();
		const bool bIsOther = Primary != nullptr && Primary == GetLivingSelectedUnit();
		const bool bIsDeselected = Primary != nullptr && Primary == M_Deselected.Get(true);
		UE_LOG(LogSelectionPointerTest, Display, TEXT("RTS_SELECTION_POINTER SELECTION %s units=%d selected=%d primary=%s round=%d"),
		       Moment, M_Units.Num(), Controller.TSelectedPawnMasters.Num(),
		       Primary == nullptr ? TEXT("none") : bIsDeselected ? TEXT("deselected") : bIsOther ? TEXT("living") : TEXT("other"),
		       M_Round);
	}

	ASelectablePawnMaster* FRunner::GetLivingSelectedUnit() const
	{
		for (const TWeakObjectPtr<ASelectablePawnMaster>& Unit : M_Units)
		{
			if (Unit != M_Deselected && RTSFunctionLibrary::RTSIsValid(Unit.Get()))
			{
				return Unit.Get();
			}
		}
		return nullptr;
	}

	void FRunner::GoTo(const EStep Step, const float DelaySeconds)
	{
		M_Step = Step;
		M_SecondsToNextStep = DelaySeconds;
	}

	void FRunner::Check(const bool bPassed, const TCHAR* Name)
	{
		bPassed ? ++M_ChecksPassed : ++M_ChecksFailed;
		UE_LOG(LogSelectionPointerTest, Display, TEXT("RTS_SELECTION_POINTER CHECK %s %s round=%d"),
		       bPassed ? TEXT("PASS") : TEXT("FAIL"), Name, M_Round);
	}

	void FRunner::Finish(const TCHAR* Reason)
	{
		M_Step = EStep::Done;
		const bool bPassed = M_ChecksFailed == 0 && M_Round >= Rounds;
		UE_LOG(LogSelectionPointerTest, Display,
		       TEXT("RTS_SELECTION_POINTER RESULT %s reason=%s rounds=%d interrupted=%d checks_passed=%d checks_failed=%d"),
		       bPassed ? TEXT("PASS") : TEXT("FAIL"), Reason, M_Round, M_InterruptedRounds, M_ChecksPassed, M_ChecksFailed);
		if (bM_ServesGuest)
		{
			// The guest still needs its units; the script ends this game when the guest has finished.
			return;
		}
		FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
	}

	TArray<TUniquePtr<FRunner>> GRunners;

	void HandlePostWorldInitialization(UWorld* World, const UWorld::InitializationValues)
	{
		const bool bIsRequested = FParse::Param(FCommandLine::Get(), TEXT("SelectionPointerTest"));
		if (not bIsRequested || not IsValid(World) || not World->IsGameWorld())
		{
			return;
		}
		GRunners.Add(MakeUnique<FRunner>(*World));
	}

	void HandleWorldCleanup(UWorld* World, bool, bool)
	{
		GRunners.RemoveAll([World](const TUniquePtr<FRunner>& Runner) { return Runner->GetIsForWorld(World); });
	}

	struct FRegistration
	{
		FDelegateHandle PostWorldInitializationHandle;
		FDelegateHandle WorldCleanupHandle;

		FRegistration()
		{
			PostWorldInitializationHandle =
				FWorldDelegates::OnPostWorldInitialization.AddStatic(&HandlePostWorldInitialization);
			WorldCleanupHandle = FWorldDelegates::OnWorldCleanup.AddStatic(&HandleWorldCleanup);
		}

		~FRegistration()
		{
			FWorldDelegates::OnPostWorldInitialization.Remove(PostWorldInitializationHandle);
			FWorldDelegates::OnWorldCleanup.Remove(WorldCleanupHandle);
		}
	};

	FRegistration GRegistration;
}

#endif // RTS_WITH_MAP_TESTS
