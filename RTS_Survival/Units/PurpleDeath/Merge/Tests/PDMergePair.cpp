#include "PDMergePair.h"

#if RTS_WITH_MAP_TESTS
#include "CoreGlobals.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Components/PrimitiveComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/UnrealType.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventTypes.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Game/Net/Players/RTSOwnerSession.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectablePawnMaster.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/GameUI_Utils/AGameUIController.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeActors.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeIntegration.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeNet.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeReplication.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/UI/PDMergePanel.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/PDMerge.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawlerSquad.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDRam.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDQuillWalker.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogPDMergePair, Log, All);

namespace PDMergePairReturnNine
{
	bool Requested();
	bool ReturningGuest(const FRTSMatchStart& Start);
}

namespace PDMergePair
{
	constexpr int32 PackSize = 6;
	constexpr int32 Full = 12;
	constexpr int32 StopPaid = 3;
	constexpr int32 QueuePaid = 9;
	constexpr double StartLimit = 300.0;
	constexpr double WallLimit = 185.0;
	constexpr double StepLimit = 55.0;
	constexpr double HoldSeconds = 2.0;
	constexpr double ExitRadiusCm = 500.0;
	const FVector ExitOffset(1200., 1600., 0.);
	constexpr int32 TakeoverFirstSpawn = 4;
	constexpr int32 TakeoverEndSpawn = 6;
	const FVector TakeoverMoveOffset(0., 650., 0.);

	bool IsMergeReturn()
	{
		static const bool bReturn = []
		{
			FString Value;
			return FParse::Value(FCommandLine::Get(), TEXT("PDMergePass="), Value)
				&& Value.Equals(TEXT("Return"), ESearchCase::CaseSensitive);
		}();
		return bReturn;
	}

	bool IsTakeoverRequested()
	{
		static const bool bTakeover = []
		{
			FString Checkpoint;
			FString Mode;
			return IsMergeReturn()
				&& FParse::Value(FCommandLine::Get(), TEXT("PDMergeReturn="), Checkpoint)
				&& Checkpoint.Equals(TEXT("Takeover"), ESearchCase::CaseSensitive)
				&& FParse::Value(FCommandLine::Get(), TEXT("M3Case="), Mode)
				&& Mode.Equals(TEXT("ResumeTakeover"), ESearchCase::CaseSensitive);
		}();
		return bTakeover;
	}

	const FString& RequestedCase()
	{
		static const FString Case = []
		{
			if (IsTakeoverRequested() || PDMergePairReturnNine::Requested())
			{
				return FString(TEXT("Return"));
			}
			FString Value;
			if (FParse::Value(FCommandLine::Get(), TEXT("PDMergePass="), Value)
				&& (Value.Equals(TEXT("Start"), ESearchCase::CaseSensitive) || Value.Equals(TEXT("Feed"), ESearchCase::CaseSensitive)
					|| Value.Equals(TEXT("StartFeed"), ESearchCase::CaseSensitive) || Value.Equals(TEXT("FeedReverse"), ESearchCase::CaseSensitive)
					|| Value.Equals(TEXT("Contend"), ESearchCase::CaseSensitive) || Value.Equals(TEXT("ContendReverse"), ESearchCase::CaseSensitive)
					|| Value.Equals(TEXT("Continuity"), ESearchCase::CaseSensitive)
					|| Value.Equals(TEXT("TripwireFog"), ESearchCase::CaseSensitive)
					|| Value.Equals(TEXT("Cast"), ESearchCase::CaseSensitive) || Value.Equals(TEXT("CastReverse"), ESearchCase::CaseSensitive)))
			{
				return Value;
			}
			return FString();
		}();
		return Case;
	}

	FVector Pad(const int32 Lane, const int32 Role)
	{
		const FVector Host(-12145.f + 3000.f * Lane, -20000.f, 0.f);
		const FVector Offsets[] = {FVector::ZeroVector, FVector(0., -1600., 0.), FVector(0., 1600., 0.), FVector(1600., 0., 0.)};
		return Host + Offsets[Role];
	}

	FVector OrdinaryGoal(const int32 Lane)
	{
		// Both endpoints use the same live pack as a scale reference beyond the strike.
		static const bool bFanPicture = FParse::Param(FCommandLine::Get(), TEXT("PDMergeFanPicturePad"));
		if (bFanPicture && Lane == 0)
		{
			return Pad(0, 0) + FVector(350., 1150., 0.);
		}
		return Pad(Lane, 3) + FVector(0., 500., 0.);
	}

	bool Centre(AActor* Pack, FVector& Out)
	{
		const ASquadController* Squad = Cast<ASquadController>(Pack);
		if (not IsValid(Squad))
		{
			return false;
		}
		int32 Count = 0;
		Out = FVector::ZeroVector;
		for (const ASquadUnit* Member : Squad->GetSquadUnitsForNetRoster())
		{
			if (IsValid(Member) && not Member->IsActorBeingDestroyed())
			{
				Out += Member->GetActorLocation();
				++Count;
			}
		}
		if (Count)
		{
			Out /= Count;
		}
		return Count != 0;
	}

	uint8 ExpectedPick(const int32 Lane, const int32 Role, const bool bReverse)
	{
		const bool bWalker = (Lane == 1) != bReverse;
		return Role != 0 ? PDMerge::Crawler : bWalker ? PDMerge::QuillWalker : PDMerge::Ram;
	}

	// Merge picks index the design table. Training rows use the game's separate squad and tank enums.
	FTrainingOption TrainingRow(const uint8 Pick)
	{
		switch (Pick)
		{
		case PDMerge::Crawler:
			return {EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_PD_Crawlers)};
		case PDMerge::Ram:
			return {EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PD_Ram)};
		case PDMerge::QuillWalker:
			return {EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PD_QuillWalker)};
		default:
			return {};
		}
	}

	bool HasRole(const AActor& Actor, const int32 Lane, const int32 Role, const bool bReverse)
	{
		return PDMerge::Core::Owner(Actor) == Lane + FRTSMatchSlots::Host
			&& PDMerge::Core::Pick(Actor) == ExpectedPick(Lane, Role, bReverse);
	}

	bool AddRows(ARTSAsyncSpawner& Spawner, TArray<FString>& Added)
	{
		const auto ClassAt = [](const TCHAR* Path)
		{
			return TSoftClassPtr<AActor>(FSoftObjectPath(FString(TEXT("/Game/RTS_Survival/Units/PurpleDeath/")) + Path));
		};
		const auto* Squads = FindFProperty<FArrayProperty>(Spawner.GetClass(), TEXT("SetupGerSquads"));
		const auto* Tanks = FindFProperty<FArrayProperty>(Spawner.GetClass(), TEXT("SetupMediumGerVehicles"));
		if (not Squads || not Tanks)
		{
			return false;
		}
		if (not Spawner.GetHasClassForTrainingOption(TrainingRow(PDMerge::Crawler)))
		{
			Squads->ContainerPtrToValuePtr<TArray<FSquadTrainingOptionSetup>>(&Spawner)->Add(
				{ESquadSubtype::Squad_PD_Crawlers, ClassAt(TEXT("Crawler/Squad_PD_Crawlers.Squad_PD_Crawlers_C"))});
			Added.Add(TEXT("Crawlers"));
		}
		struct FTankRow
		{
			ETankSubtype Subtype;
			const TCHAR* Name;
			const TCHAR* Path;
		};
		const FTankRow Rows[] = {
			{ETankSubtype::Tank_PD_Ram, TEXT("Ram"), TEXT("Ram/BP_PD_Ram.BP_PD_Ram_C")},
			{ETankSubtype::Tank_PD_QuillWalker, TEXT("QuillWalker"), TEXT("QuillWalker/BP_PD_QuillWalker.BP_PD_QuillWalker_C")}};
		for (const auto& Row : Rows)
		{
			if (not Spawner.GetHasClassForTrainingOption(FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(Row.Subtype))))
			{
				Tanks->ContainerPtrToValuePtr<TArray<FTankTrainingOptionSetup>>(&Spawner)->Add({Row.Subtype, ClassAt(Row.Path)});
				Added.Add(Row.Name);
			}
		}
		if (not Added.IsEmpty())
		{
			static_cast<AActor&>(Spawner).PostInitializeComponents();
		}
		return true;
	}

	int32 SelectedSlot(ACPPController& Controller, AActor& Unit, const EAbilityID Ability, const int32 Subtype)
	{
		AGameUIController* UI = Controller.GetGameUIController();
		if (not IsValid(UI) || Controller.GetPrimarySelectedUnit() != &Unit || not PDMergeUI::HasCard(Unit, Ability, Subtype))
		{
			return INDEX_NONE;
		}
		const int32 Index = UI->GetPrimarySelectedAbilityArray().IndexOfByPredicate(
			[Ability, Subtype](const FUnitAbilityEntry& Entry)
			{
				return Entry.AbilityId == Ability && Entry.CustomType == Subtype;
			});
		if (Index == INDEX_NONE)
		{
			return INDEX_NONE;
		}
		const FUnitAbilityEntry Active = UI->GetActiveAbilityEntry(Index);
		return Active.AbilityId == Ability && Active.CustomType == Subtype ? Index : INDEX_NONE;
	}

	bool Press(ACPPController& Controller, AActor& Unit, const EAbilityID Ability)
	{
		const TWeakObjectPtr<AActor> Subject(&Unit);
		const TWeakObjectPtr<ACPPController> Endpoint(&Controller);
		AActor* Clicked = &Unit;
		if (const auto* Squad = Cast<ASquadController>(&Unit))
		{
			Clicked = nullptr;
			for (ASquadUnit* Member : Squad->GetSquadUnitsForNetRoster())
			{
				if (IsValid(Member) && Member->IsUnitAlive())
				{
					Clicked = Member;
					break;
				}
			}
			if (not Clicked)
			{
				return false;
			}
		}
		Controller.SelectSingleUnitFromUI(Clicked);
		AActor* Selected = Subject.Get();
		ACPPController* Local = Endpoint.Get();
		if (not IsValid(Local) || not IsValid(Selected) || Selected->IsActorBeingDestroyed())
		{
			return false;
		}
		const int32 Index = SelectedSlot(*Local, *Selected, Ability, FQueueCommand::DefaultCustomType);
		if (Index == INDEX_NONE)
		{
			return false;
		}
		Local->ActivateActionButton(Index);
		return true;
	}

	float Health(const AActor& Unit)
	{
		const UHealthComponent* HP = Unit.FindComponentByClass<UHealthComponent>();
		return IsValid(HP) ? HP->GetCurrentHealth() : -1.f;
	}

	bool HasOnlyPrimaryPawn(const ACPPController& Controller, const AActor& Host)
	{
		return Controller.GetPrimarySelectedUnit() == &Host && Controller.TSelectedPawnMasters.Num() == 1
			&& Controller.TSelectedPawnMasters[0] == &Host && not PDMergeUI::HasMultipleSelections(Controller);
	}
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergePairTrainingRows, "RTS.PDMerge.Pair.TrainingRows",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergePairTrainingRows::RunTest(const FString&)
{
	for (const bool bReverse : {false, true})
	{
		for (int32 Lane = 0; Lane < 2; ++Lane)
		{
			const auto Tank = (Lane == 1) != bReverse ? ETankSubtype::Tank_PD_QuillWalker : ETankSubtype::Tank_PD_Ram;
			const FTrainingOption Host = PDMergePair::TrainingRow(PDMergePair::ExpectedPick(Lane, 0, bReverse));
			TestTrue(TEXT("Host uses its native tank row"), Host.UnitType == EAllUnitType::UNType_Tank
				&& Host.SubtypeValue == static_cast<uint8>(Tank));
			for (int32 Role = 1; Role <= 3; ++Role)
			{
				const FTrainingOption Pack = PDMergePair::TrainingRow(PDMergePair::ExpectedPick(Lane, Role, bReverse));
				TestTrue(TEXT("Every donor uses the native Crawler row"), Pack.UnitType == EAllUnitType::UNType_Squad
					&& Pack.SubtypeValue == static_cast<uint8>(ESquadSubtype::Squad_PD_Crawlers));
			}
		}
	}
	return true;
}
#endif

bool UPDMergePair::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() && not PDMergePair::RequestedCase().IsEmpty()
		&& UGameplayStatics::GetCurrentLevelName(World) == TEXT("RTS_ToCopySmall");
}

bool UPDMergePair::AllowsSmokeDrop(UWorld& World)
{
	if (not PDMergePair::IsMergeReturn())
	{
		return true;
	}
	const UPDMergePair* Pair = World.GetSubsystem<UPDMergePair>();
	if (PDMergePairReturnNine::Requested())
	{
		return IsValid(Pair) && Pair->ReturnNineCanDrop();
	}
	return PDMergePair::IsTakeoverRequested() && IsValid(Pair) && Pair->bM_Host && not Pair->bM_Finished
		&& Pair->M_Case == TEXT("Return") && Pair->M_Takeover.Step == ETakeoverStep::DropReady;
}

TStatId UPDMergePair::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPDMergePair, STATGROUP_Tickables);
}

void UPDMergePair::Deinitialize()
{
	UnbindGuestPaymentTiming();
	UnbindSpring(true);
	if (M_Case == TEXT("TripwireFog"))
	{
		ReleaseFogWeaponLocks();
	}
	if (M_ReceiptHandle.IsValid())
	{
		FRTSOrderFeedback::Notice.Remove(M_ReceiptHandle);
	}
	if (not M_Case.IsEmpty() && not bM_Finished)
	{
		Finish(TEXT("world_ended_before_evidence"));
	}
	Super::Deinitialize();
}

void UPDMergePair::Log(const TCHAR* Event, const FString& Fields) const
{
	UE_LOG(LogPDMergePair, Display, TEXT("PD_MERGE_EVIDENCE case=%s role=%s seat=%d epoch=%u event=%s %s"),
		*M_Case, bM_Host ? TEXT("host") : TEXT("guest"), M_Seat, M_Epoch, Event, *Fields);
}

void UPDMergePair::EmitBeforeDrop() const
{
	UE_LOG(LogPDMergePair, Display, TEXT("PD_MERGE_PAIR case=Return BEFORE_DROP"));
}

void UPDMergePair::LogPairWait() const
{
	UE_LOG(LogPDMergePair, Display, TEXT("PDMerge wait case=%s role=%s step=%d condition=%s spawn=%d pending=%d lane=%d roleIndex=%d nearestPadCm=%.1f receipt=%d"),
		*M_Case, bM_Host ? TEXT("host") : TEXT("guest"), int32(M_Step), M_PairWait ? M_PairWait : TEXT("see_phase"),
		M_NextSpawn, M_PendingSpawn, M_BindingLane, M_BindingRole, M_BindingDistance, bM_WaitingReceipt);
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const FLane& Lane = M_Lanes[Index];
		UE_LOG(LogPDMergePair, Display, TEXT("PDMerge lane=%d paid=%d ripe=%.2f reserved=%d installed=%d handoff=%d stop=%d nineStop=%d exitOrder=%d peerReady=%d"),
			Index, Lane.LastPaid, Lane.LastRipe, Lane.LastReserved, Lane.LastInstalledPaid, Lane.bSawHandoff,
			Lane.bSawStop, Lane.bSawNineStop, Lane.bSawExitOrder, Lane.bPeerReady);
	}
	if (IsContendCase())
	{
		UE_LOG(LogPDMergePair, Display, TEXT("PDMerge Contend pending=%d paid=%d marker=%d guard=%llu arrived=%d refused=%d race=%d queuedExit=%d"),
			int32(M_Contend.Pending), M_Contend.LastPaid, M_Contend.bMarker, M_Contend.GuardSerial, M_Contend.bGuardArrived,
			M_Contend.bForeignRefused, M_Contend.bRace, M_Contend.bExitQueued);
	}
	if (IsCastCase())
	{
		for (int32 LaneIndex = 0; LaneIndex < 2; ++LaneIndex)
		{
			const auto& Proof = M_CastLanes[LaneIndex];
			UE_LOG(LogPDMergePair, Display, TEXT("PDMerge cast lane=%d step=%d paid=%d stamp=%u serial=%u pending=%d trialEnd=%u armed=%d released=%d fullEnd=%u armed=%d released=%d recovered=%d"),
				LaneIndex, int32(M_CastStep), M_Lanes[LaneIndex].LastPaid, Proof.ObservedStamp, Proof.ObservedSerial, M_CastPendingShot,
				Proof.Shots[0].EndMs, Proof.Shots[0].bArmed, Proof.Shots[0].bReleased, Proof.Shots[1].EndMs,
				Proof.Shots[1].bArmed, Proof.Shots[1].bReleased, Proof.bRecovered);
		}
		if (UsesSpring())
		{
			UE_LOG(LogPDMergePair, Display, TEXT("PDMerge spring step=%d roster=%d live=%u direct=%d venom=%d ticks=%d installed=%u"),
				int32(M_Spring.Step), M_Spring.bRosterShown, M_Spring.LiveMask, M_Spring.DirectHits, M_Spring.NativePoisonCount,
				M_Spring.PoisonTicks, M_Spring.InstalledMs);
		}
	}
	if (M_Case == TEXT("Continuity"))
	{
		UE_LOG(LogPDMergePair, Display, TEXT("PDMerge continuity stage=%d marker=%llu ready=%u accepted=%d spawn=%d pack=%llu frames=%u min=%d peakCandidates=%d"),
			int32(M_Continuity.Step), M_Continuity.MarkerKey, M_Continuity.ReadyRequest, M_Continuity.bReadyAccepted,
			M_Continuity.bSpawnRequested, M_Continuity.PackKey, M_Continuity.Frames, M_Continuity.Minimum, M_Continuity.PeakCandidates);
	}
	if (M_Case == TEXT("Return"))
	{
		UE_LOG(LogPDMergePair, Display, TEXT("PDMerge return orders=%d accepted=%d paid=%d ready=%d cut=%d released=%d"),
			M_ReturnNine.Submitted, M_ReturnNine.Accepted, M_ReturnNine.Paid, M_ReturnNine.bReady, M_ReturnNine.bCut, M_ReturnNine.bReleased);
	}
	if (M_Case == TEXT("TripwireFog"))
	{
		UE_LOG(LogPDMergePair, Display, TEXT("PDMerge fog stage=%d walker=%llu serial=%u due=%u revision=%u"),
			int32(M_Fog.Step), M_Fog.WalkerKey, M_Fog.Serial, M_Fog.DueMs, M_Fog.LastRevision);
	}
}

void UPDMergePair::Finish(const TCHAR* Reason)
{
	if (bM_Finished)
	{
		return;
	}
	if (MeasuresGuestPayments())
	{
		const TCHAR* TimingFailure = FinishGuestPaymentTiming();
		Reason = Reason ? Reason : TimingFailure;
		UnbindGuestPaymentTiming();
	}
	UnbindSpring();
	ReleaseGuestFanCapture();
	if (M_Step == EStep::Start)
	{
		UE_LOG(LogPDMergePair, Display, TEXT("PDMerge startup case=%s role=%s ready=0 elapsed_s=%.3f limit_s=%.0f"),
			*M_Case, bM_Host ? TEXT("host") : TEXT("guest"), FPlatformTime::Seconds() - M_StartWall, PDMergePair::StartLimit);
	}
	bM_Finished = true;
	if (Reason)
	{
		UE_LOG(LogPDMergePair, Error, TEXT("PD_MERGE_PAIR case=%s FAIL reason=%s role=%s step=%u request=%u source_key=%llu host_key=%llu"),
			*M_Case, Reason, bM_Host ? TEXT("host") : TEXT("guest"), static_cast<uint8>(M_Step), M_Request,
			M_ExpectedKey, M_ExpectedTarget);
		return;
	}
	UE_LOG(LogPDMergePair, Display, TEXT("PD_MERGE_PAIR case=%s PASS"), *M_Case);
}

void UPDMergePair::Advance(const EStep Next)
{
	M_StepWall = FPlatformTime::Seconds();
	if (M_Step == EStep::Start)
	{
		// Both seats are ready. The first step and the case get their full budgets from the same instant.
		UE_LOG(LogPDMergePair, Display, TEXT("PDMerge startup case=%s role=%s ready=1 elapsed_s=%.3f limit_s=%.0f"),
			*M_Case, bM_Host ? TEXT("host") : TEXT("guest"), M_StepWall - M_StartWall, PDMergePair::StartLimit);
		M_StartWall = M_StepWall;
	}
	M_Step = Next;
	M_ReleasedAt = -1.0;
}

void UPDMergePair::ClearEnemies()
{
	// In a paired match the standalone AI slot belongs to the guest. Keep both human armies.
	const int32 Enemy = FRTSMatchSlots::Soviet;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		const URTSComponent* RTS = It->FindComponentByClass<URTSComponent>();
		if (IsValid(RTS) && RTS->GetOwningPlayer() == Enemy && not It->IsA<ANomadicVehicle>()
			&& (not UsesSpring() || not ProtectSpringActor(**It))
			&& (M_Case != TEXT("TripwireFog") || not ProtectFogActor(**It)))
		{
			It->Destroy();
		}
	}
}

bool UPDMergePair::PreloadSpawnClass(ARTSAsyncSpawner& Spawner, const FTrainingOption& Option, UClass* Expected)
{
	const TSoftClassPtr<AActor> Asset = Spawner.GetTrainingOptionClass(Option);
	UClass* Loaded = Asset.LoadSynchronous();
	if (not IsValid(Loaded) || not Loaded->IsChildOf(Expected))
	{
		Finish(*FString::Printf(TEXT("spawn_preload_failed subtype=%u path=%s resolved=%s expected=%s"),
			Option.SubtypeValue, *Asset.ToString(), *GetNameSafe(Loaded), *GetNameSafe(Expected)));
		return false;
	}
	M_SpawnClasses.Emplace(Loaded);
	UE_LOG(LogPDMergePair, Display, TEXT("PDMerge preload subtype=%u class=%s"), Option.SubtypeValue, *Asset.ToString());
	return true;
}

void UPDMergePair::WatchSpawn(ARTSAsyncSpawner& Spawner, const FTrainingOption& Option, const int32 Index)
{
	M_PendingClass = Spawner.GetTrainingOptionClass(Option);
	M_PendingSpawn = Index;
	M_SpawnStarted = FPlatformTime::Seconds();
	UE_LOG(LogPDMergePair, Display, TEXT("PDMerge spawn index=%d subtype=%u class=%s loaded=%d"),
		Index, Option.SubtypeValue, *M_PendingClass.ToString(), M_PendingClass.IsValid());
}

bool UPDMergePair::CheckSpawnDeadline(const double Wall)
{
	if (M_PendingSpawn == INDEX_NONE || Wall - M_SpawnStarted < 10.0)
	{
		return true;
	}
	Finish(*FString::Printf(TEXT("spawn_callback_timeout index=%d elapsed=%.3f class=%s loaded=%d pending=%d null=%d"),
		M_PendingSpawn, Wall - M_SpawnStarted, *M_PendingClass.ToString(), M_PendingClass.IsValid(),
		M_PendingClass.IsPending(), M_PendingClass.IsNull()));
	return false;
}

bool UPDMergePair::ReceivedSpawn(AActor* Unit, const int32 Index)
{
	if (bM_Finished || not CheckSpawnDeadline(FPlatformTime::Seconds()))
	{
		return false;
	}
	if (Index != M_PendingSpawn || not IsValid(Unit) || Unit->GetClass() != M_PendingClass.Get())
	{
		Finish(*FString::Printf(TEXT("spawn_identity_mismatch index=%d expected=%d class=%s unit=%s"),
			Index, M_PendingSpawn, *M_PendingClass.ToString(), *GetNameSafe(Unit)));
		return false;
	}
	UE_LOG(LogPDMergePair, Display, TEXT("PDMerge spawned index=%d actor=%s elapsed=%.3f"), Index,
		*GetNameSafe(Unit), FPlatformTime::Seconds() - M_SpawnStarted);
	M_PendingSpawn = INDEX_NONE;
	return true;
}

void UPDMergePair::SpawnNext()
{
	const int32 Index = M_NextSpawn;
	const bool bTakeover = PDMergePair::IsTakeoverRequested();
	if (not bM_Host || M_PendingSpawn != INDEX_NONE || Index >= (bTakeover ? PDMergePair::TakeoverEndSpawn : 8))
	{
		return;
	}
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(Spawner))
	{
		return;
	}
	if (Index == (bTakeover ? PDMergePair::TakeoverFirstSpawn : 0))
	{
		TArray<FString> Added;
		if (not PDMergePair::AddRows(*Spawner, Added))
		{
			Finish(TEXT("missing_spawner_rows"));
			return;
		}
		for (const FString& Row : Added)
		{
			Log(TEXT("temporary_row"), FString::Printf(TEXT("subtype=%s"), *Row));
		}
		if (not PreloadSpawnClass(*Spawner, PDMergePair::TrainingRow(PDMerge::Crawler), APDCrawlerSquad::StaticClass())
			|| not PreloadSpawnClass(*Spawner, PDMergePair::TrainingRow(PDMerge::QuillWalker), APDQuillWalker::StaticClass())
			|| (not bTakeover && not PreloadSpawnClass(*Spawner, PDMergePair::TrainingRow(PDMerge::Ram), APDRam::StaticClass()))
			|| (UsesSpring() && not PreloadSpawnClass(*Spawner,
				FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Rus_Mosin)),
				ASquadController::StaticClass())))
		{
			return;
		}
	}
	const int32 Lane = Index / 4;
	const int32 Role = Index % 4;
	const bool bReverse = M_Case == TEXT("FeedReverse") || M_Case == TEXT("CastReverse") || M_Case == TEXT("ContendReverse");
	const FTrainingOption Option = PDMergePair::TrainingRow(PDMergePair::ExpectedPick(Lane, Role, bReverse));
	FVector Ground;
	if (not GlobalAbilityHelpers::TryFindGroundLocation(this, PDMergePair::Pad(Lane, Role), Ground)
		|| not Spawner->GetHasClassForTrainingOption(Option))
	{
		Finish(TEXT("spawn_pad_or_row_unavailable"));
		return;
	}
	const TWeakObjectPtr<UPDMergePair> WeakThis(this);
	WatchSpawn(*Spawner, Option, Index);
	if (not Spawner->AsyncSpawnOptionAtLocation(Option, Ground, this, Index,
		[WeakThis](const FTrainingOption&, AActor* Unit, const int32 Slot)
		{
			if (UPDMergePair* Pair = WeakThis.Get())
			{
				Pair->OnSpawned(Unit, Slot);
			}
		}, FRotator(0., 90., 0.), Lane + FRTSMatchSlots::Host))
	{
		Finish(TEXT("spawn_request_refused"));
	}
}

void UPDMergePair::OnSpawned(AActor* Unit, const int32 Index)
{
	if (not ReceivedSpawn(Unit, Index))
	{
		return;
	}
	PDMerge::Core::MarkPermanentSpawn(*Unit);
	M_Lanes[Index / 4].Actors[Index % 4] = Unit;
	++M_NextSpawn;
}

bool UPDMergePair::ReadBodies(const FRTSMatchStart& Start, AActor& Pack, uint32& SquadId, TArray<FBody>& Out) const
{
	const ARTSNetStateChannel* Stream = Start.Channel.Get();
	SquadId = 0;
	Out.Reset();
	if (not IsValid(Stream))
	{
		return false;
	}
	if (bM_Host)
	{
		const auto& Host = Stream->GetHostSquads();
		SquadId = Host.FindSquadId(&Pack);
		const uint32 Shown = Host.GetRoster().GetSentShownMask(SquadId);
		const ASquadController* Squad = Cast<ASquadController>(&Pack);
		if (not Squad || not SquadId || FMath::CountBits(Shown) != Squad->GetCurrentAliveSquadUnitCountPure())
		{
			return false;
		}
		for (ASquadUnit* Member : Squad->GetSquadUnitsForNetRoster())
		{
			FRTSNetSquadSlotId Slot;
			bool bSent = false;
			if (not IsValid(Member) || not Member->IsUnitAlive() || Member->IsActorBeingDestroyed())
			{
				continue;
			}
			if (not Host.FindSlotOfSoldier(Member, Slot, bSent) || not bSent || not Slot.GetIsValid()
				|| Slot.SquadId != SquadId || (Shown & (1u << Slot.Slot)) == 0)
			{
				return false;
			}
			const uint32 Generation = Host.GetRoster().GetMergeSlotGeneration(Slot);
			if (not Generation)
			{
				return false;
			}
			Out.Add({Slot.Slot, Generation, Member});
		}
		return Out.Num() == FMath::CountBits(Shown);
	}
	const auto& Guest = Stream->GetClientSquads();
	for (const auto& Entry : Guest.GetRoster().GetSquads())
	{
		if (Guest.FindSquadActor(Entry.Key) != &Pack)
		{
			continue;
		}
		SquadId = Entry.Key;
		const auto& Table = Guest.GetTable();
		for (uint8 Slot = 0; Slot < FRTSNetSquadSlotId::MaxSlots; ++Slot)
		{
			if ((Entry.Value.LiveMask & (1u << Slot)) == 0)
			{
				continue;
			}
			const FRTSNetSquadSlotId Id{SquadId, Slot};
			const int32 Index = Table.FindIndex(Id);
			const uint32 Generation = Guest.GetMergeSlotGeneration(Id);
			if (Index == INDEX_NONE || not Generation || (Entry.Value.HiddenMask & (1u << Slot)) != 0)
			{
				return false;
			}
			const auto& Soldier = Table.GetSoldier(Index);
			ASquadUnit* Puppet = Cast<ASquadUnit>(Soldier.Puppet.Get());
			if (not IsValid(Puppet) || not Soldier.bHasDrawn || Soldier.bIsPuppetHidden || Puppet->IsHidden())
			{
				return false;
			}
			Out.Add({Slot, Generation, Puppet});
		}
		return true;
	}
	return false;
}

bool UPDMergePair::GatherRoster(FRTSMatchStart& Start)
{
	const bool bTakeover = PDMergePair::IsTakeoverRequested();
	if (bM_Host && M_NextSpawn < (bTakeover ? PDMergePair::TakeoverEndSpawn : 8))
	{
		SpawnNext();
		return false;
	}
	ARTSNetStateChannel& Stream = *Start.Channel.Get();
	const bool bReverse = M_Case == TEXT("FeedReverse") || M_Case == TEXT("CastReverse") || M_Case == TEXT("ContendReverse");
	const int32 FirstLane = bTakeover ? 1 : 0;
	for (int32 LaneIndex = FirstLane; LaneIndex < 2; ++LaneIndex)
	{
		FLane& Lane = M_Lanes[LaneIndex];
		for (int32 Role = 0; Role < (bTakeover ? 2 : 4); ++Role)
		{
			M_BindingLane = LaneIndex;
			M_BindingRole = Role;
			M_BindingDistance = -1.;
			M_PairWait = TEXT("actor_binding_at_pad");
			AActor* Actor = Lane.Actors[Role].Get();
			if (not bM_Host && not IsValid(Actor))
			{
				// Identify only bound actors of this seat and class, at the staged lane's spawn pads.
				for (const auto& Entry : Start.Orders->Resolver.Bindings)
				{
					AActor* Candidate = Start.Orders->Resolver.ClientActor(Stream, Entry.Value.Key.Address);
					if (not IsValid(Candidate) || not PDMergePair::HasRole(*Candidate, LaneIndex, Role, bReverse))
					{
						continue;
					}
					const double RangeCm = FVector::Dist2D(Candidate->GetActorLocation(), PDMergePair::Pad(LaneIndex, Role));
					if (M_BindingDistance < 0. || RangeCm < M_BindingDistance)
					{
						M_BindingDistance = RangeCm;
					}
					if (RangeCm > 700.)
					{
						continue;
					}
					if (Actor && Actor != Candidate)
					{
						Finish(TEXT("ambiguous_bound_actor"));
						return false;
					}
					Actor = Candidate;
				}
				Lane.Actors[Role] = Actor;
			}
			FRTSOrderAddress Key;
			if (not IsValid(Actor) || not PDMergePair::HasRole(*Actor, LaneIndex, Role, bReverse)
				|| not Start.Orders->Resolver.Lookup(Stream, Actor, Key))
			{
				return false;
			}
			M_PairWait = Role == 0 ? TEXT("host_snapshot_or_health") : TEXT("six_drawn_originals");
			Lane.Keys[Role] = Key.Address.Key();
			if (Role == 0)
			{
				FPDMergeSnapshot State;
				FPDMergeSettings Settings;
				if (not PDMerge::Read(*Actor, State) || not PDMerge::GetSettings(*Actor, Settings))
				{
					return false;
				}
				if (State.Paid != 0 || State.Ripe != 0.f || State.bTrialSpent || State.Cast.Serial != 0
					|| State.Cast.Shape != EPDGiftShape::None || State.FeedingMember.IsValid()
					|| Settings.Capacity != PDMergePair::Full || Settings.Weight != 1)
				{
					Finish(TEXT("unexpected_initial_intake"));
					return false;
				}
				Lane.InitialHP = PDMergePair::Health(*Actor);
				if (Lane.InitialHP <= 0.f)
				{
					return false;
				}
				continue;
			}
			if (not ReadBodies(Start, *Actor, Lane.SquadIds[Role - 1], Lane.Originals[Role - 1])
				|| Lane.Originals[Role - 1].Num() != PDMergePair::PackSize)
			{
				return false;
			}
		}
	}
	if (bTakeover)
	{
		FLane& Lane = M_Lanes[FirstLane];
		if (not PDMergePair::Centre(Lane.Actors[1].Get(), Lane.MoveStart))
		{
			return false;
		}
		M_Takeover.MoveGoal = PDMergePair::Pad(FirstLane, 1) + PDMergePair::TakeoverMoveOffset;
	}
	if (MeasuresGuestPayments() && not BeginGuestPaymentTiming(Stream))
	{
		return false;
	}
	for (int32 LaneIndex = FirstLane; LaneIndex < 2; ++LaneIndex)
	{
		FLane& Lane = M_Lanes[LaneIndex];
		const AActor* Host = Lane.Actors[0].Get();
		if (not IsValid(Host))
		{
			Finish(TEXT("initial_host_lost"));
			return false;
		}
		Lane.ExitGoal = Host->GetActorLocation() + PDMergePair::ExitOffset;
		for (int32 PackIndex = 0; PackIndex < (bTakeover ? 1 : 3); ++PackIndex)
		{
			for (const FBody& Body : Lane.Originals[PackIndex])
			{
				Log(TEXT("roster"), FString::Printf(TEXT("lane=%d host_key=%llu source_key=%llu squad=%u slot=%u slot_gen=%u shown=1 hp=%.2f paid=0"),
					LaneIndex, Lane.Keys[0], Lane.Keys[PackIndex + 1], Lane.SquadIds[PackIndex], Body.Slot, Body.Generation, Lane.InitialHP));
			}
		}
	}
	return true;
}

bool UPDMergePair::TryReadCursor(const ACPPController& Controller, FHitResult& OutHit)
{
	if (PDMergePair::RequestedCase().IsEmpty())
	{
		return false;
	}
	UWorld* World = Controller.GetWorld();
	UPDMergePair* Pair = World ? World->GetSubsystem<UPDMergePair>() : nullptr;
	AActor* Target = Pair ? Pair->M_ClickTarget.Get() : nullptr;
	if (not IsValid(Target) || Pair->M_ClickController.Get() != &Controller || Pair->bM_Finished)
	{
		return false;
	}
	const FVector Position = Target->GetActorLocation();
	OutHit = FHitResult(Target, Target->FindComponentByClass<UPrimitiveComponent>(), Position, FVector::UpVector);
	OutHit.bBlockingHit = true;
	if (not Pair->bM_ReadCursor)
	{
		Pair->M_CursorFrame = GFrameCounter;
	}
	Pair->bM_ReadCursor = true;
	return true;
}

bool UPDMergePair::TryReadShift(const ACPPController& Controller, bool& bOutHeld)
{
	if (PDMergePair::RequestedCase().IsEmpty())
	{
		return false;
	}
	UWorld* World = Controller.GetWorld();
	UPDMergePair* Pair = World ? World->GetSubsystem<UPDMergePair>() : nullptr;
	if (not Pair || Pair->M_ClickController.Get() != &Controller || Pair->bM_Finished || not Pair->bM_Confirming)
	{
		return false;
	}
	bOutHeld = Pair->bM_ClickShift;
	Pair->bM_ReadShift = true;
	return true;
}

bool UPDMergePair::Expect(AActor& Source, const int32 Type, AActor* Target, const int32 Offer)
{
	FRTSMatchStart* Start = FRTSMatchStart::Find(GetWorld());
	ARTSNetStateChannel* Stream = Start ? Start->Channel.Get() : nullptr;
	FRTSOrderAddress SourceKey;
	FRTSOrderAddress TargetKey;
	if (not IsValid(Stream) || not Start->Orders || not Start->Orders->Resolver.Lookup(*Stream, &Source, SourceKey)
		|| (Target && not Start->Orders->Resolver.Lookup(*Stream, Target, TargetKey)))
	{
		Finish(TEXT("order_binding_lost"));
		return false;
	}
	M_ExpectedKey = SourceKey.Address.Key();
	M_ExpectedTarget = Target ? TargetKey.Address.Key() : 0;
	M_ExpectedType = Type;
	M_ExpectedOffer = Offer;
	M_Request = 0;
	bM_WaitingReceipt = true;
	return true;
}

void UPDMergePair::Receipt(UWorld& World, const FRTSOrderIntent& Intent, const FRTSOrderReceipt& Result)
{
	if (IsCastCase() && Intent.Kind == ERTSUnitOrderKind::PDGift)
	{
		CastReceipt(World, Intent, Result);
		return;
	}
	if (&World != GetWorld() || bM_Finished || not bM_WaitingReceipt || not Result.Id
		|| static_cast<int32>(Intent.Type) != M_ExpectedType || Intent.Sources.Num() != 1
		|| Intent.Sources[0].Address.Key() != M_ExpectedKey || (M_Request && Result.Id != M_Request)
		|| (M_ExpectedTarget && Intent.Target.Address.Key() != M_ExpectedTarget))
	{
		return;
	}
	M_Request = Result.Id;
	if (not Result.Tick && Result.Reason == ERTSOrderReason::None && not Result.Accepted)
	{
		return; // pending notification
	}
	bM_WaitingReceipt = false;
	Log(TEXT("receipt"), FString::Printf(TEXT("request=%u tick=%u viewer_rev=%u type=%u kind=%u flags=%u source_key=%llu source_inc=%u host_key=%llu accepted=%u reason=%u"),
		Result.Id, Result.Tick, Result.Revision, static_cast<uint8>(Intent.Type), static_cast<uint8>(Intent.Kind),
		Intent.Flags, M_ExpectedKey, Intent.Sources[0].Incarnation, M_ExpectedTarget, Result.Accepted, static_cast<uint8>(Result.Reason)));
	if (Result.Status() != ERTSOrderStatus::Accepted || Result.Accepted != 1 || Result.Reason != ERTSOrderReason::None
		|| (not M_ExpectedOffer && Intent.Type == ERTSPlayerCommandType::UnitOrder && Intent.Kind != ERTSUnitOrderKind::StopCommand
			&& (M_Case != TEXT("TripwireFog") || Intent.Kind != ERTSUnitOrderKind::ReverseUnitToLocation)))
	{
		Finish(TEXT("order_receipt_refused"));
		return;
	}
	if (Intent.Type == ERTSPlayerCommandType::MoveUnits)
	{
		const double ErrorCm = FVector::Dist2D(Intent.Point, M_ExpectedMovePoint);
		Log(TEXT("move_point"), FString::Printf(
			TEXT("request=%u source_key=%llu goal_x=%.1f goal_y=%.1f sent_x=%.1f sent_y=%.1f error_cm=%.2f"),
			Result.Id, M_ExpectedKey, M_ExpectedMovePoint.X, M_ExpectedMovePoint.Y, Intent.Point.X, Intent.Point.Y, ErrorCm));
		if (not FMath::IsFinite(ErrorCm) || ErrorCm > 2.0)
		{
			Finish(TEXT("move_receipt_destination_mismatch"));
			return;
		}
	}
	if (M_ExpectedOffer)
	{
		RecordConsent(Intent, Result.Id);
	}
}

void UPDMergePair::RecordConsent(const FRTSOrderIntent& Intent, const uint32 Request)
{
	const int32 LaneIndex = M_Seat - FRTSMatchSlots::Host;
	FLane& Lane = M_Lanes[LaneIndex];
	const auto& Offer = Intent.PDMergeOffer;
	const bool bQueued = M_Step == EStep::QueueMerge;
	const bool bReset = (Intent.Flags & RTSPlayerCommandFlags::ResetQueue) != 0;
	int32 PackIndex = INDEX_NONE;
	for (int32 Index = 0; Index < 3; ++Index)
	{
		if (Lane.Keys[Index + 1] == M_ExpectedKey)
		{
			PackIndex = Index;
			break;
		}
	}
	if (Intent.Kind != ERTSUnitOrderKind::PDMerge || bReset == bQueued || not Offer.IsValid() || PackIndex == INDEX_NONE
		|| Offer->Limit != M_ExpectedOffer || Offer->Members.Num() != M_ExpectedOffer)
	{
		Finish(TEXT("receipt_offer_mismatch"));
		return;
	}
	const FPDMergeOffer* HostOriginals = Offer->HostOriginals.Get();
	const ASquadController* Source = Cast<ASquadController>(Lane.Actors[PackIndex + 1].Get());
	const uint32 SavedSquad = Lane.SquadIds[PackIndex];
	if (bM_Host ? (not HostOriginals || HostOriginals->Limit != M_ExpectedOffer
		|| HostOriginals->Members.Num() != M_ExpectedOffer || not IsValid(Source) || Source->IsActorBeingDestroyed())
		: (HostOriginals || Offer->SquadId != SavedSquad))
	{
		Finish(TEXT("receipt_offer_binding_mismatch"));
		return;
	}
	TArray<FBody, TInlineAllocator<PDMergePair::PackSize>> Resolved;
	TArray<uint8> Slots;
	for (int32 Index = 0; Index < M_ExpectedOffer; ++Index)
	{
		const auto& Member = Offer->Members[Index];
		ASquadUnit* LocalOriginal = bM_Host ? HostOriginals->Members[Index].Get() : nullptr;
		if (bM_Host && (not IsValid(LocalOriginal) || not LocalOriginal->IsUnitAlive() || LocalOriginal->IsActorBeingDestroyed()
			|| not Source->GetSquadUnitsForNetRoster().Contains(LocalOriginal)))
		{
			Finish(TEXT("receipt_offer_lost_host_original"));
			return;
		}
		// The authority's numeric squad, slots and generations are inbox placeholders.
		const FBody* Original = Lane.Originals[PackIndex].FindByPredicate([this, &Member, LocalOriginal](const FBody& Body)
		{
			return bM_Host ? Body.Actor.Get() == LocalOriginal : Body.Slot == Member.Slot && Body.Generation == Member.Generation;
		});
		if (not Original || Slots.Contains(Original->Slot))
		{
			Finish(TEXT("receipt_offer_replaced_original"));
			return;
		}
		Slots.Add(Original->Slot);
		Resolved.Add(*Original);
	}
	Lane.ConsentedSlots = MoveTemp(Slots);
	for (const FBody& Original : Resolved)
	{
		Log(TEXT("consent"), FString::Printf(TEXT("request=%u lane=%d host_key=%llu source_key=%llu squad=%u slot=%u slot_gen=%u limit=%u"),
			Request, LaneIndex, Lane.Keys[0], M_ExpectedKey, SavedSquad, Original.Slot, Original.Generation, Offer->Limit));
	}
}

bool UPDMergePair::Move(ACPPController& Controller, AActor& Pack, const FVector& Goal, const bool bReplace)
{
	FRTSPlayerCommand Command;
	Command.Type = ERTSPlayerCommandType::MoveUnits;
	Command.SetFlag(RTSPlayerCommandFlags::ResetQueue, bReplace);
	FRTSPlayerCommandUnit& Unit = Command.Units.AddDefaulted_GetRef();
	Unit.Unit.Actor = &Pack;
	if (not GlobalAbilityHelpers::TryFindGroundLocation(&Pack, Goal, Unit.Location))
	{
		Finish(TEXT("move_goal_has_no_ground"));
		return false;
	}
	// Co-op resolves a Move from the command point. The local router uses the unit's formation slot.
	Command.Location = Unit.Location;
	M_ExpectedMovePoint = Unit.Location;
	if (not Expect(Pack, static_cast<int32>(Command.Type)))
	{
		return false;
	}
	FRTSPlayerCommandResult Result;
	FRTSPlayerCommandRouter::Submit(Controller, Command, Result);
	if (not Result.PendingId)
	{
		Finish(TEXT("move_router_refused"));
		return false;
	}
	return not bM_Finished;
}

bool UPDMergePair::Stop(ACPPController& Controller, AActor& Unit)
{
	if (not Expect(Unit, static_cast<int32>(ERTSPlayerCommandType::UnitOrder)))
	{
		return false;
	}
	if (not PDMergePair::Press(Controller, Unit, EAbilityID::IdStop) || not M_Request)
	{
		Finish(TEXT("stop_card_no_order"));
		return false;
	}
	return not bM_Finished;
}

bool UPDMergePair::Merge(ACPPController& Controller, AActor& Pack, AActor& Host, const bool bQueue, const int32 Offer)
{
	const TWeakObjectPtr<AActor> SourceIdentity(&Pack);
	const TWeakObjectPtr<AActor> TargetIdentity(&Host);
	const TWeakObjectPtr<ACPPController> Endpoint(&Controller);
	const ASquadController* Squad = Cast<ASquadController>(&Pack);
	if (not Squad || not PDMergeUI::HasCard(Pack, EAbilityID::IdPDMerge, FQueueCommand::DefaultCustomType))
	{
		Finish(TEXT("missing_evidence_merge_card"));
		return false;
	}
	const FPDMergeQuote Quote = PDMerge::Quote(*Squad, Host);
	if (Quote.Result != EPDMergeResult::Allowed || Quote.Offer.Limit != Offer)
	{
		Finish(TEXT("merge_offer_mismatch"));
		return false;
	}
	if (not Controller.FindFunction(TEXT("PrimaryClick")) || not PDMergePair::Press(Controller, Pack, EAbilityID::IdPDMerge))
	{
		Finish(TEXT("missing_evidence_merge_card_input"));
		return false;
	}
	Log(TEXT("merge_card"), FString::Printf(TEXT("lane=%d source=%s offer=%d"), M_Seat - FRTSMatchSlots::Host,
		*GetNameSafe(SourceIdentity.Get()), Offer));
	AActor* Source = SourceIdentity.Get();
	AActor* Target = TargetIdentity.Get();
	if (not IsValid(Source) || not IsValid(Target) || not Endpoint.IsValid()
		|| Source->IsActorBeingDestroyed() || Target->IsActorBeingDestroyed())
	{
		Finish(TEXT("merge_actor_lost_during_arm"));
		return false;
	}
	if (not Expect(*Source, static_cast<int32>(ERTSPlayerCommandType::UnitOrder), Target, Offer))
	{
		return false;
	}
	M_ClickController = Endpoint;
	M_ClickSource = SourceIdentity;
	M_ClickTarget = TargetIdentity;
	bM_ClickShift = bQueue;
	bM_ReadCursor = false;
	M_AimWall = FPlatformTime::Seconds();
	return true;
}

void UPDMergePair::Confirm(ACPPController& Controller)
{
	const AActor* Source = M_ClickSource.Get();
	const AActor* Target = M_ClickTarget.Get();
	if (not IsValid(Source) || not IsValid(Target) || Source->IsActorBeingDestroyed() || Target->IsActorBeingDestroyed()
		|| M_ClickController.Get() != &Controller || Controller.GetPrimarySelectedUnit() != Source)
	{
		Finish(TEXT("lost_merge_cursor_target"));
		return;
	}
	if (not bM_ReadCursor)
	{
		if (FPlatformTime::Seconds() - M_AimWall > 2.0)
		{
			Finish(TEXT("missing_evidence_pair_cursor_join"));
		}
		return;
	}
	if (GFrameCounter <= M_CursorFrame)
	{
		return;
	}
	UFunction* Primary = Controller.FindFunction(TEXT("PrimaryClick"));
	if (not Primary)
	{
		Finish(TEXT("missing_evidence_primary_click"));
		return;
	}
	bM_Confirming = true;
	bM_ReadShift = false;
	bM_ReadCursor = false;
	Controller.ProcessEvent(Primary, nullptr);
	bM_Confirming = false;
	M_ClickController.Reset();
	M_ClickSource.Reset();
	M_ClickTarget.Reset();
	M_AimWall = 0.0;
	if (not bM_ReadCursor)
	{
		Finish(TEXT("missing_evidence_pair_cursor_click"));
	}
	else if (bM_ClickShift && not bM_ReadShift)
	{
		Finish(TEXT("missing_evidence_pair_shift_join"));
	}
	else if (not M_Request)
	{
		Finish(TEXT("merge_card_no_order"));
	}
}

void UPDMergePair::SampleInstalled(const FRTSMatchStart& Start, const AActor& Host, FLane& Lane,
	const int32 LaneIndex, const FPDMergeSnapshot& State)
{
	const ARTSNetStateChannel* Stream = Start.Channel.Get();
	if (not IsValid(Stream) || (Lane.LastInstalledRevision && State.Revision == Lane.LastInstalledCoreRevision))
	{
		return;
	}
	FPDMergeSettings Settings;
	FRTSNetWorldRecord Record;
	Record.Address = Lane.Keys[0];
	Record.Facet = static_cast<uint8>(ERTSNetFacet::PDMerge);
	// An empty body and the current Core revision ask for the last applied host facet.
	Record.Version = static_cast<uint16>(State.Revision);
	PDMerge::Net::FHostState Installed;
	if (not PDMerge::GetSettings(Host, Settings) || not PDMerge::Net::ReadInstalledMergeFacet(*Stream, Record)
		|| not PDMerge::Net::ReadHost(Record.Body, Settings, Installed))
	{
		return;
	}
	const bool bOwn = LaneIndex == M_Seat - FRTSMatchSlots::Host;
	if (not Installed.Header.Revision || Installed.ConnectionGeneration != Start.Slots.Generation
		|| Installed.Paid != State.Paid || (not bOwn && (Installed.bRoom || Installed.Reserved != 0)))
	{
		Finish(TEXT("installed_host_revision_payment_or_privacy_mismatch"));
		return;
	}
	Lane.LastInstalledCoreRevision = State.Revision;
	if (Lane.LastInstalledRevision == Installed.Header.Revision)
	{
		return;
	}
	Lane.LastInstalledRevision = Installed.Header.Revision;
	Lane.LastInstalledPaid = Installed.Paid;
	Log(TEXT("installed"), FString::Printf(TEXT("lane=%d host_key=%llu host_rev=%u core_rev=%u owner_epoch=%u stamp_ms=%u paid=%d ripe_milli=%u room=%d reserved=%u feed_start_ms=%u feed_due_ms=%u"),
		LaneIndex, Lane.Keys[0], Installed.Header.Revision, State.Revision, Installed.Header.Epoch, Installed.Header.StampMs,
		Installed.Paid, Installed.RipeMilliPoints, Installed.bRoom, Installed.Reserved, Installed.FeedStartMs, Installed.FeedDueMs));
}

void UPDMergePair::SampleAuthority(FLane& Lane, const int32 LaneIndex, const FPDMergeSnapshot& State, const double GameSeconds)
{
	if (State.Paid > Lane.LastPaid)
	{
		// Check the previous contact before a new member can replace the sampled identity.
		int32 Alive = 0;
		for (const auto& Group : Lane.Originals)
		{
			for (const FBody& Body : Group)
			{
				ASquadUnit* Original = Cast<ASquadUnit>(Body.Actor.Get());
				Alive += IsValid(Original) && Original->IsUnitAlive() && not Original->IsActorBeingDestroyed() ? 1 : 0;
			}
		}
		ASquadUnit* Original = Cast<ASquadUnit>(Lane.DebitMember.Actor.Get());
		const bool bStillAlive = IsValid(Original) && Original->IsUnitAlive() && not Original->IsActorBeingDestroyed();
		if (Alive != 3 * PDMergePair::PackSize - State.Paid || bStillAlive
			|| Lane.DebitDue <= 0.0 || GameSeconds + 0.001 < Lane.DebitDue)
		{
			Finish(TEXT("debit_original_count_or_cadence_mismatch"));
			return;
		}
		Log(TEXT("debit"), FString::Printf(TEXT("lane=%d host_key=%llu host_rev=%u paid=%d squad=%u slot=%u slot_gen=%u tracked_originals_alive=%d server_game_s=%.3f feed_due=%.3f"),
			LaneIndex, Lane.Keys[0], State.Revision, State.Paid, Lane.DebitSquadId, Lane.DebitMember.Slot,
			Lane.DebitMember.Generation, Alive, GameSeconds, Lane.DebitDue));
		Lane.DebitDue = 0.0;
	}
	if (State.FeedEndSeconds <= 0.0)
	{
		// Cancelled contact is not a debit token.
		Lane.DebitDue = 0.0;
		return;
	}
	const ASquadUnit* Active = State.FeedingMember.Get();
	if (State.FeedEndSeconds == Lane.DebitDue && IsValid(Active) && Lane.DebitMember.Actor.Get() == Active)
	{
		return;
	}
	if (not IsValid(Active) || State.FeedEndSeconds <= State.FeedStartSeconds)
	{
		Finish(TEXT("feed_window_or_original_missing"));
		return;
	}
	for (int32 Group = 0; Group < UE_ARRAY_COUNT(Lane.Originals); ++Group)
	{
		const FBody* Member = Lane.Originals[Group].FindByPredicate([Active](const FBody& Body)
		{
			return Body.Actor.Get() == Active;
		});
		if (not Member)
		{
			continue;
		}
		// Cast feeds two complete packs. Feed stops the second at nine and queues the third.
		const int32 ThirdPackAt = IsCastCase() ? PDMergePair::Full : PDMergePair::QueuePaid;
		const int32 ExpectedGroup = State.Paid < PDMergePair::PackSize ? 0 : State.Paid < ThirdPackAt ? 1 : 2;
		if (Group != ExpectedGroup || State.Paid == PDMergePair::Full)
		{
			Finish(TEXT("feed_original_wrong_pack_or_full"));
			return;
		}
		Lane.bSawFeed = true;
		Lane.DebitDue = State.FeedEndSeconds;
		Lane.DebitMember = *Member;
		Lane.DebitSquadId = Lane.SquadIds[Group];
		Log(TEXT("contact"), FString::Printf(TEXT("lane=%d host_key=%llu source_key=%llu squad=%u slot=%u slot_gen=%u paid=%d feed_start=%.3f feed_due=%.3f"),
			LaneIndex, Lane.Keys[0], Lane.Keys[Group + 1], Lane.DebitSquadId, Member->Slot,
			Member->Generation, State.Paid, State.FeedStartSeconds, State.FeedEndSeconds));
		return;
	}
	Finish(TEXT("feed_window_or_original_missing"));
}

void UPDMergePair::Sample(FRTSMatchStart& Start, ACPPController& Controller)
{
	const int32 LocalLane = M_Seat - FRTSMatchSlots::Host;
	const double GameSeconds = GetWorld()->GetTimeSeconds();
	for (int32 Index = 0; Index < 2; ++Index)
	{
		FLane& Lane = M_Lanes[Index];
		AActor* Host = Lane.Actors[0].Get();
		FPDMergeSnapshot State;
		if (not IsValid(Host))
		{
			Finish(TEXT("host_lost"));
			return;
		}
		if (not PDMerge::Read(*Host, State))
		{
			continue; // a foreign host's facet may be occluded at the guest
		}
		const float HP = PDMergePair::Health(*Host);
		if (not FMath::IsNearlyEqual(HP, Lane.InitialHP) || State.Paid < Lane.LastPaid || State.Paid > PDMergePair::Full
			|| State.bTrialSpent || State.Cast.Serial != 0 || State.Cast.Shape != EPDGiftShape::None
			|| not FMath::IsFinite(State.Ripe) || State.Ripe < 0.f || State.Ripe > State.Paid
			|| (bM_Host && State.Paid > Lane.LastPaid + 1))
		{
			Finish(TEXT("host_health_payment_or_gift_invariant"));
			return;
		}
		const UPDMergeComponent* Intake = PDMerge::Core::Component(*Host);
		int32 Reserved = INDEX_NONE;
		if (bM_Host && IsValid(Intake))
		{
			Reserved = Intake->ReservedPoints();
		}
		else if (not bM_Host && Index == LocalLane)
		{
			int32 Room;
			if (PDMerge::Net::ReadGuestRoom(*Host, Room))
			{
				Reserved = Room;
			}
		}
		if (Reserved != INDEX_NONE && (Reserved < 0 || State.Paid + Reserved > PDMergePair::Full))
		{
			Finish(TEXT("reservation_over_capacity"));
			return;
		}
		if (bM_Host)
		{
			SampleAuthority(Lane, Index, State, GameSeconds);
		}
		else
		{
			SampleInstalled(Start, *Host, Lane, Index, State);
		}
		if (bM_Finished)
		{
			return;
		}
		int32 PackRole = State.Paid < PDMergePair::PackSize ? 1 : State.Paid < PDMergePair::QueuePaid ? 2 : 3;
		ASquadController* Pack = Cast<ASquadController>(Lane.Actors[PackRole].Get());
		FPDMergeSourceSnapshot Source;
		bool bHasSource = IsValid(Pack) && PDMerge::ReadSource(*Pack, Source) && Source.Host.Get() == Host;
		if (not bHasSource && State.Paid == PDMergePair::QueuePaid)
		{
			if (ASquadController* Previous = Cast<ASquadController>(Lane.Actors[2].Get());
				IsValid(Previous) && PDMerge::ReadSource(*Previous, Source) && Source.Host.Get() == Host)
			{
				Pack = Previous;
				PackRole = 2;
				bHasSource = true;
			}
		}
		const bool bFeeding = bHasSource && Source.Phase == EPDMergePhase::Feeding;
		Lane.bSawFeed |= bFeeding && Source.PhaseDueSeconds > Source.PhaseStartSeconds && Source.FeedingMember.IsValid();
		const EAbilityID Active = bM_Host && IsValid(Pack) ? Pack->GetActiveCommandID() : EAbilityID::IdNoAbility;
		const bool bQueuedMerge = bM_Host && IsValid(Pack) && Pack->GetHasCommandInQueue(EAbilityID::IdPDMerge);
		const UCommandData* Commands = bM_Host && IsValid(Pack) ? Pack->GetIsValidCommandData() : nullptr;
		const bool bQueuedExit = PackRole == 3 && Active == EAbilityID::IdPDMerge && IsValid(Commands)
			&& Commands->GetHasQueuedMovementCommandAfterActive();
		const bool bDeferred = PackRole == 3 && State.Paid == PDMergePair::QueuePaid && Active == EAbilityID::IdMove
			&& bQueuedMerge && Reserved == 0 && not bHasSource;
		if (PackRole == 3 && State.Paid == PDMergePair::QueuePaid && Active == EAbilityID::IdMove && bQueuedMerge
			&& (Reserved != 0 || bHasSource))
		{
			Finish(TEXT("queued_merge_claimed_before_execution"));
			return;
		}
		if (bDeferred && not Lane.bSawDeferred)
		{
			Log(TEXT("queue"), FString::Printf(TEXT("lane=%d source_key=%llu host_key=%llu active=move merge_queued=1 reserved=0"),
				Index, Lane.Keys[3], Lane.Keys[0]));
			Lane.bSawDeferred = true;
		}
		if (bQueuedExit && not Lane.bSawExitOrder)
		{
			Log(TEXT("queue"), FString::Printf(TEXT("lane=%d source_key=%llu host_key=%llu active=merge exit_queued=1 reserved=%d"),
				Index, Lane.Keys[3], Lane.Keys[0], Reserved));
			Lane.bSawExitOrder = true;
		}
		if (State.Paid == PDMergePair::StopPaid && Reserved == 0 && not bHasSource)
		{
			Lane.bSawStop = true;
		}
		if (State.Paid == PDMergePair::QueuePaid && Reserved == 0 && not bHasSource)
		{
			Lane.bSawNineStop = true;
		}
		AActor* FirstSource = Lane.Actors[1].Get();
		if (Index == LocalLane && State.Paid == PDMergePair::PackSize && not Lane.bSawHandoff
			&& (not IsValid(FirstSource) || FirstSource->IsActorBeingDestroyed())
			&& PDMergePair::HasOnlyPrimaryPawn(Controller, *Host))
		{
			const int32 GiftSlot = PDMergePair::SelectedSlot(Controller, *Host, EAbilityID::IdPDGift, PDMergeUI::GiftSubtype);
			if (GiftSlot == INDEX_NONE)
			{
				Finish(TEXT("missing_evidence_selected_gift_after_six"));
				return;
			}
			Log(TEXT("gift_card"), FString::Printf(TEXT("lane=%d host_key=%llu paid=%d slot=%d subtype=%d"),
				Index, Lane.Keys[0], State.Paid, GiftSlot, PDMergeUI::GiftSubtype));
			Lane.bSawHandoff = true;
			Log(TEXT("selection"), FString::Printf(TEXT("lane=%d host_key=%llu removed_source_key=%llu handoff=1"),
				Index, Lane.Keys[0], Lane.Keys[1]));
		}
		const uint8 Phase = bHasSource ? static_cast<uint8>(Source.Phase) : 0;
		const bool bRipeChanged = FMath::Abs(State.Ripe - Lane.LastLoggedRipe) >= 0.25f
			|| (State.Ripe == State.Paid && Lane.LastLoggedRipe != State.Ripe);
		if (State.Paid != Lane.LastPaid || State.Revision != Lane.LastRevision || Reserved != Lane.LastReserved || Phase != Lane.LastPhase || bRipeChanged
			|| (bHasSource && (Source.ExecutionSerial != Lane.LastExecution || (bM_Host && Source.PhaseDueSeconds != Lane.LastDue))))
		{
			Log(TEXT("intake"), FString::Printf(TEXT("lane=%d host_key=%llu source_key=%llu host_rev=%u paid=%d ripe=%.3f reserved=%d hp=%.2f sim_ms=%llu server_game_s=%.3f phase=%u execution=%llu feed_duration=%.3f phase_duration=%.3f closed=%u"),
				Index, Lane.Keys[0], Lane.Keys[PackRole], State.Revision, State.Paid, State.Ripe, Reserved, HP,
				bM_Host ? Start.SimulationMs : 0, bM_Host ? GameSeconds : -1., Phase,
				Source.ExecutionSerial, State.FeedEndSeconds - State.FeedStartSeconds,
				Source.PhaseDueSeconds - Source.PhaseStartSeconds, Source.ClosedMembers));
			Lane.LastLoggedRipe = State.Ripe;
		}
		Lane.LastPaid = State.Paid;
		Lane.LastRipe = State.Ripe;
		Lane.LastReserved = Reserved;
		Lane.LastRevision = State.Revision;
		Lane.LastPhase = Phase;
		Lane.LastExecution = Source.ExecutionSerial;
		Lane.LastDue = Source.PhaseDueSeconds;
	}
}

bool UPDMergePair::ReadExit(const FRTSMatchStart& Start, const int32 LaneIndex, TArray<FBody>& Out)
{
	using namespace PDMergePair;
	const FLane& Lane = M_Lanes[LaneIndex];
	AActor* Host = Lane.Actors[0].Get();
	AActor* Surplus = Lane.Actors[3].Get();
	if (not IsValid(Host) || not IsValid(Surplus))
	{
		Finish(TEXT("required_exit_actor_lost"));
		return false;
	}
	const bool bReverse = M_Case == TEXT("FeedReverse");
	if (not HasRole(*Host, LaneIndex, 0, bReverse) || not HasRole(*Surplus, LaneIndex, 3, bReverse))
	{
		Finish(TEXT("exit_actor_owner_or_type_changed"));
		return false;
	}
	FPDMergeSnapshot State;
	if (not PDMerge::Read(*Host, State)
		|| State.Paid != Full || State.Ripe != Full || Lane.LastPaid != Full || Lane.LastRipe != Full
		|| (bM_Host && Lane.LastReserved != 0)
		|| (not bM_Host && (Lane.LastInstalledPaid != Full || Lane.LastInstalledCoreRevision != State.Revision)))
	{
		return false;
	}
	uint32 Squad = 0;
	if (not ReadBodies(Start, *Surplus, Squad, Out))
	{
		return false;
	}
	if (not bM_Host && Squad == Lane.SquadIds[2] && Out.Num() > StopPaid)
	{
		return false; // the independently delivered roster can still be catching up to the final host facet
	}
	if (Squad != Lane.SquadIds[2] || Out.Num() != StopPaid)
	{
		Finish(TEXT("wrong_exit_roster"));
		return false;
	}
	bool bAllAtExit = true;
	for (const FBody& Body : Out)
	{
		const bool bOriginal = Lane.Originals[2].ContainsByPredicate([&Body](const FBody& Original)
		{
			return Original.Slot == Body.Slot && Original.Generation == Body.Generation && Original.Actor == Body.Actor;
		});
		const AActor* Member = Body.Actor.Get();
		if (not bOriginal || not IsValid(Member) || Member->IsActorBeingDestroyed())
		{
			Finish(TEXT("wrong_original_reached_exit"));
			return false;
		}
		bAllAtExit &= FVector::DistSquared2D(Member->GetActorLocation(), Lane.ExitGoal) < FMath::Square(ExitRadiusCm);
	}
	return bAllAtExit;
}

void UPDMergePair::CompleteBothLanes(const FRTSMatchStart& Start, const int32 LocalLane)
{
	using namespace PDMergePair;
	const FLane& Local = M_Lanes[LocalLane];
	const FLane& Peer = M_Lanes[1 - LocalLane];
	TArray<FBody> Left;
	TArray<FBody> PeerLeft;
	if (not ReadExit(Start, LocalLane, Left) || not ReadExit(Start, 1 - LocalLane, PeerLeft) || Local.LastReserved != 0)
	{
		return;
	}
	if (not Local.bSawFeed || not Local.bSawHandoff || not Local.bSawStop || not Local.bSawNineStop
		|| (bM_Host && (not Local.bSawDeferred || not Local.bSawExitOrder
			|| not Peer.bSawDeferred || not Peer.bSawExitOrder || not Peer.bSawStop || not Peer.bSawNineStop || not Peer.bSawFeed)))
	{
		Finish(TEXT("missing_evidence_feed_window_stop_queue_or_handoff"));
		return;
	}
	const AActor* Host = Local.Actors[0].Get();
	const ASquadController* Pack = Cast<ASquadController>(Local.Actors[3].Get());
	FPDMergeSourceSnapshot Source;
	if (not IsValid(Host) || not IsValid(Pack) || (not bM_Host && not PDMerge::Net::ReadGuestSource(*Pack, Source)))
	{
		return;
	}
	const FPDMergeQuote AtCap = PDMerge::Quote(*Pack, *Host);
	if (AtCap.Result != EPDMergeResult::Full || AtCap.Paid != Full || AtCap.Capacity != Full || AtCap.Offer.Limit != 0)
	{
		Finish(TEXT("cap_quote_mismatch"));
		return;
	}
	const uint8 Pick = PDMerge::Core::Pick(*Host);
	if (Pick != ExpectedPick(LocalLane, 0, M_Case == TEXT("FeedReverse")) || Local.ConsentedSlots.Num() != StopPaid
		|| Left.ContainsByPredicate([&Local](const FBody& Body) { return Local.ConsentedSlots.Contains(Body.Slot); }))
	{
		Finish(TEXT("wrong_host_type_or_consented_exit_original"));
		return;
	}
	for (const FBody& Body : Left)
	{
		Log(TEXT("survivor"), FString::Printf(TEXT("lane=%d host_key=%llu source_key=%llu squad=%u slot=%u slot_gen=%u paid=12 reserved=0 exit=1"),
			LocalLane, Local.Keys[0], Local.Keys[3], Local.SquadIds[2], Body.Slot, Body.Generation));
	}
	Log(TEXT("complete"), FString::Printf(TEXT("lane=%d host_key=%llu unit=%s paid=%d ripe=%.3f exit=%d"),
		LocalLane, Local.Keys[0], Pick == PDMerge::Ram ? TEXT("Ram") : TEXT("Walker"), Local.LastPaid, Local.LastRipe, Left.Num()));
	Finish();
}

void UPDMergePair::Drive(FRTSMatchStart& Start, ACPPController& Controller)
{
	using namespace PDMergePair;
	const int32 Index = M_Seat - FRTSMatchSlots::Host;
	FLane& Lane = M_Lanes[Index];
	AActor* Host = Lane.Actors[0].Get();
	AActor* First = Lane.Actors[1].Get();
	AActor* Second = Lane.Actors[2].Get();
	AActor* Surplus = Lane.Actors[3].Get();
	if (not IsValid(Host) || not IsValid(Second) || not IsValid(Surplus))
	{
		Finish(TEXT("required_fixture_actor_lost"));
		return;
	}
	if (M_AimWall > 0.0)
	{
		Confirm(Controller);
		return;
	}
	if (bM_WaitingReceipt)
	{
		return;
	}
	const auto SourceReady = [this](const AActor* Source)
	{
		const ASquadController* Pack = Cast<ASquadController>(Source);
		FPDMergeSourceSnapshot State;
		return IsValid(Pack) && (bM_Host || PDMerge::Net::ReadGuestSource(*Pack, State));
	};
	switch (M_Step)
	{
	case EStep::Move:
	{
		// Guest movement is observable proof it has installed both original rosters before the host moves.
		FVector GuestCentre;
		if (bM_Host && (not Centre(M_Lanes[1].Actors[3].Get(), GuestCentre)
			|| FVector::DistSquared2D(GuestCentre, OrdinaryGoal(1)) > FMath::Square(220.0)))
		{
			return;
		}
		if (Centre(Surplus, Lane.MoveStart))
		{
			Advance(EStep::Stop);
			Move(Controller, *Surplus, OrdinaryGoal(Index), true);
		}
		return;
	}
	case EStep::Stop:
	{
		FVector Now;
		if (Centre(Surplus, Now) && FVector::DistSquared2D(Now, Lane.MoveStart) >= FMath::Square(140.0)
			&& FVector::DistSquared2D(Now, OrdinaryGoal(Index)) < FMath::Square(170.0))
		{
			Advance(EStep::OrdinaryDone);
			Stop(Controller, *Surplus);
		}
		return;
	}
	case EStep::OrdinaryDone:
	{
		Log(TEXT("ordinary"), FString::Printf(TEXT("lane=%d source_key=%llu move_observed=1 stop_request=%u stop_accepted=1"),
			Index, Lane.Keys[3], M_Request));
		Finish();
		return;
	}
	case EStep::Meal:
	{
		// The opposite lane's real Move shows that it has finished its initial roster check.
		FVector OtherCentre;
		Lane.bPeerReady |= Centre(M_Lanes[1 - Index].Actors[3].Get(), OtherCentre)
			&& FVector::DistSquared2D(OtherCentre, OrdinaryGoal(1 - Index)) <= FMath::Square(220.0);
		if (not Lane.bPeerReady)
		{
			return;
		}
		if (Lane.LastReserved == 0 && SourceReady(First))
		{
			Advance(EStep::StopAtThree);
			Merge(Controller, *First, *Host, false, PackSize);
		}
		return;
	}
	case EStep::StopAtThree:
		if (Lane.LastPaid >= StopPaid)
		{
			if (Lane.LastPaid != StopPaid)
			{
				Finish(TEXT("stop_at_three_window_missed"));
				return;
			}
			Advance(EStep::Hold);
			Stop(Controller, *Host);
		}
		return;
	case EStep::Hold:
	case EStep::HoldNine:
	{
		const bool bAtThree = M_Step == EStep::Hold;
		const int32 Checkpoint = bAtThree ? StopPaid : QueuePaid;
		if (Lane.LastPaid != Checkpoint)
		{
			Finish(bAtThree ? TEXT("paid_after_stop_at_three") : TEXT("paid_after_stop_at_nine"));
			return;
		}
		const EStep Next = bAtThree ? EStep::Resume : EStep::QueueMove;
		if (Lane.LastReserved != 0)
		{
			M_ReleasedAt = -1.0;
			return;
		}
		const double Now = GetWorld()->GetTimeSeconds();
		if (M_ReleasedAt < 0.0)
		{
			M_ReleasedAt = Now;
		}
		if (Now - M_ReleasedAt >= HoldSeconds)
		{
			TArray<FBody> Bodies;
			uint32 Squad = 0;
			const int32 PackIndex = bAtThree ? 0 : 1;
			AActor* Stopped = bAtThree ? First : Second;
			if (not IsValid(Stopped) || not ReadBodies(Start, *Stopped, Squad, Bodies))
			{
				return;
			}
			if (Squad != Lane.SquadIds[PackIndex] || Bodies.Num() != StopPaid)
			{
				Finish(TEXT("wrong_stopped_roster"));
				return;
			}
			Log(TEXT("stop"), FString::Printf(TEXT("lane=%d host_key=%llu request=%u paid=%d reserved=0 survivors=%d"),
				Index, Lane.Keys[0], M_Request, Lane.LastPaid, Bodies.Num()));
			Advance(Next);
		}
		return;
	}
	case EStep::Resume:
		if (SourceReady(First))
		{
			Advance(EStep::SecondMeal);
			Merge(Controller, *First, *Host, false, StopPaid);
		}
		return;
	case EStep::SecondMeal:
		if (Lane.LastPaid == PackSize && Lane.LastReserved == 0 && Lane.bSawHandoff && SourceReady(Second))
		{
			if (not HasOnlyPrimaryPawn(Controller, *Host))
			{
				Finish(TEXT("handoff_primary_lost"));
				return;
			}
			Advance(EStep::StopAtNine);
			Merge(Controller, *Second, *Host, false, PackSize);
		}
		return;
	case EStep::StopAtNine:
		if (Lane.LastPaid >= QueuePaid)
		{
			if (Lane.LastPaid != QueuePaid)
			{
				Finish(TEXT("stop_at_nine_window_missed"));
				return;
			}
			Advance(EStep::HoldNine);
			Stop(Controller, *Host);
		}
		return;
	case EStep::QueueMove:
	{
		TArray<FBody> Bodies;
		uint32 Squad = 0;
		if (not ReadBodies(Start, *Surplus, Squad, Bodies))
		{
			return;
		}
		if (Squad != Lane.SquadIds[2] || Bodies.Num() != PackSize)
		{
			Finish(TEXT("surplus_offer_did_not_start_with_six"));
			return;
		}
		Lane.QueueGoal = Host->GetActorLocation() + FVector(1000., -1800., 0.);
		Advance(EStep::QueueMerge);
		Move(Controller, *Surplus, Lane.QueueGoal, true);
		return;
	}
	case EStep::QueueMerge:
		if (M_ExpectedOffer == 0)
		{
			if (SourceReady(Surplus))
			{
				Merge(Controller, *Surplus, *Host, true, StopPaid);
			}
			return;
		}
		Advance(EStep::QueueExit);
		Move(Controller, *Surplus, Lane.ExitGoal, false);
		return;
	case EStep::QueueExit:
		Advance(EStep::Exit);
		return;
	case EStep::Exit:
		CompleteBothLanes(Start, Index);
		return;
	default:
		return;
	}
}

void UPDMergePair::Tick(const float DeltaTime)
{
	if (bM_Finished)
	{
		return;
	}
	using namespace PDMergePair;
	UWorld* World = GetWorld();
	const double Wall = FPlatformTime::Seconds();
	if (not CheckSpawnDeadline(Wall))
	{
		return;
	}
	if (M_Case.IsEmpty())
	{
		M_Case = RequestedCase();
		M_StartWall = Wall;
		bM_Host = World->GetNetMode() == NM_ListenServer;
	}
	const bool bContinuity = M_Case == TEXT("Continuity");
	const bool bReturnNine = PDMergePairReturnNine::Requested();
	const bool bRecoverNine = bReturnNine && not bM_Host && FParse::Param(FCommandLine::Get(), TEXT("NetSmokeRecover"));
	const double CaseLimit = bReturnNine ? 240.0 : WallLimit;
	const double PhaseLimit = bRecoverNine || (bReturnNine && M_ReturnNine.bCut) ? 180.0 : StepLimit;
	const bool bTimedOut = M_Step == EStep::Start
		? Wall - M_StartWall >= StartLimit
		: Wall - M_StartWall >= CaseLimit || (not bContinuity && Wall - M_StepWall >= PhaseLimit);
	if (bTimedOut)
	{
		const TCHAR* Missing = M_Step == EStep::Start ? TEXT("missing_evidence_start_owner_or_seat")
			: bContinuity ? TEXT("continuity_checkpoint_timeout")
			: M_Case == TEXT("TripwireFog") ? TEXT("tripwire_fog_checkpoint_timeout")
			: bM_WaitingReceipt ? TEXT("missing_evidence_order_receipt")
			: bReturnNine ? TEXT("missing_evidence_return_nine_checkpoint")
			: IsTakeoverRequested() && M_Step == EStep::Move ? TakeoverTimeoutReason()
			: M_Step == EStep::Roster ? TEXT("missing_evidence_bound_shown_roster_or_baseline")
			: IsCastCase() ? CastTimeoutReason()
			: M_Step == EStep::SecondMeal ? TEXT("missing_evidence_six_paid_or_handoff")
			: M_Step == EStep::Meal ? TEXT("missing_evidence_peer_ready_or_intake_room")
			: TEXT("missing_evidence_fixture_step");
		LogPairWait();
		Finish(Missing);
		return;
	}
	const bool bPoll = Wall >= M_NextPoll;
	if (bPoll)
	{
		M_NextPoll = Wall + 0.03;
	}
	const bool bTakeover = PDMergePair::IsTakeoverRequested();
	const bool bTakeoverGuestWatching = bTakeover && not bM_Host && M_Takeover.Step == ETakeoverStep::GuestWatching;
	FRTSMatchStart* Start = FRTSMatchStart::Find(World);
	if (not Start)
	{
		if (bTakeoverGuestWatching)
		{
			Finish(TEXT("takeover_guest_match_lost_after_verdict"));
		}
		return;
	}
	if (Start->Failed())
	{
		Finish(TEXT("normal_start_failed"));
		return;
	}
	if (bRecoverNine || (bReturnNine && PDMergePairReturnNine::ReturningGuest(*Start)))
	{
		TickReturnNineReplacement(*Start);
		return;
	}
	if (bReturnNine && bM_Host && M_Step == EStep::Move)
	{
		TickReturnNineHost(*Start);
		return;
	}
	if (bTakeover && bM_Host && M_Step == EStep::Move)
	{
		TickTakeoverHost(*Start);
		return;
	}
	if (not World->HasBegunPlay() || not Start->bReleased || not Start->Orders || not Start->Owner || not Start->Channel.IsValid())
	{
		if (bTakeoverGuestWatching)
		{
			Finish(TEXT("takeover_guest_session_lost_after_verdict"));
		}
		return;
	}
	ACPPController* Controller = Cast<ACPPController>(World->GetFirstPlayerController());
	const FRTSOwnerSession& Owner = *Start->Owner;
	const int32 Seat = bM_Host ? FRTSMatchSlots::Host : FRTSMatchSlots::Guest;
	if (Start->bHost != bM_Host || (not bM_Host && (World->GetNetMode() != NM_Client
		|| not FParse::Param(FCommandLine::Get(), TEXT("NetSmokeJoinerGameController")))))
	{
		Finish(TEXT("not_a_listen_host_and_playing_guest"));
		return;
	}
	if (not IsValid(Controller) || not Controller->IsLocalController() || Owner.Local.Endpoint.Get() != Controller
		|| Owner.Local.Phase != EOwnerPhase::Interactive || Owner.Local.Seat != Seat || not Start->Slots.Ready(World)
		|| FRTSPlayerStates::GetLocalPlayer(World) != Seat || not FRTSPlayerStates::CanControlInMatch(Controller, Seat)
		|| (bM_Host ? (Owner.Remote.Seat != FRTSMatchSlots::Guest || not Owner.Remote.Endpoint.IsValid()
			|| Owner.Remote.Phase != EOwnerPhase::Interactive) : not Owner.Mirror.Ready()))
	{
		if (bTakeoverGuestWatching)
		{
			Finish(TEXT("takeover_guest_owner_lost_after_verdict"));
		}
		return;
	}
	if (M_Step == EStep::Start)
	{
		M_Seat = Seat;
		M_Epoch = Start->Barrier.Proposal.Epoch;
		const int32 PeerSeat = bM_Host ? FRTSMatchSlots::Guest : FRTSMatchSlots::Host;
		if (FRTSPlayerStates::CanControlInMatch(Controller, PeerSeat))
		{
			Finish(TEXT("unexpected_initial_peer_control"));
			return;
		}
		if (not M_Epoch || Start->Barrier.Proposal.Digest.IsEmpty())
		{
			Finish(TEXT("missing_evidence_start_proposal"));
			return;
		}
		Log(TEXT("start"), FString::Printf(TEXT("map=RTS_ToCopySmall build=\"%s\" ready_digest=%s merge_digest=%u connection_gen=%u attempt=%u viewer_rev=%u"),
			*FString(FApp::GetBuildVersion()), *Start->Barrier.Proposal.Digest, PDMerge::CatalogDigest(*World), Start->Slots.Generation,
			Start->Barrier.Proposal.Attempt, bM_Host ? Owner.View.Frame.Revision : Owner.Mirror.Frame().Revision));
		if (bTakeover && bM_Host)
		{
			M_NextSpawn = TakeoverFirstSpawn;
			M_ReceiptHandle = FRTSOrderFeedback::Notice.AddUObject(this, &UPDMergePair::TakeoverReceipt);
		}
		else if (IsContendCase())
		{
			M_ReceiptHandle = FRTSOrderFeedback::Notice.AddUObject(this, &UPDMergePair::ContendReceipt);
		}
		else if (bReturnNine)
		{
			if (not bM_Host)
			{
				M_ReceiptHandle = FRTSOrderFeedback::Notice.AddUObject(this, &UPDMergePair::ReturnNineReceipt);
			}
		}
		else if (bContinuity)
		{
			M_ReceiptHandle = FRTSOrderFeedback::Notice.AddUObject(this, &UPDMergePair::ContinuityReceipt);
		}
		else
		{
			M_ReceiptHandle = FRTSOrderFeedback::Notice.AddUObject(this, &UPDMergePair::Receipt);
		}
		Advance(EStep::Roster);
	}
	if (bContinuity)
	{
		TickContinuity(*Start, *Controller, bPoll);
		return;
	}
	if (bM_Host && Wall >= M_NextClear)
	{
		M_NextClear = Wall + 3.0;
		ClearEnemies();
	}
	if (M_Case == TEXT("TripwireFog"))
	{
		TickFog(*Start, *Controller);
		return;
	}
	if (M_Step == EStep::Roster)
	{
		if (bPoll && GatherRoster(*Start))
		{
			M_PairWait = nullptr;
			Advance(EStep::Move);
		}
		return;
	}
	if (bTakeover)
	{
		if (bPoll)
		{
			TickTakeoverGuest(*Start, *Controller);
		}
		return;
	}
	if (bReturnNine)
	{
		TickReturnNineGuest(*Start, *Controller);
		return;
	}
	if (IsContendCase())
	{
		TickContend(*Start, *Controller, bPoll);
		return;
	}
	if (IsCastCase())
	{
		TickCast(*Start, *Controller, bPoll);
		return;
	}
	if (MeasuresGuestPayments())
	{
		bM_TimingAnchorLost |= not HasTimingAnchor();
	}
	if (bM_Host || bPoll)
	{
		Sample(*Start, *Controller);
	}
	if (not bM_Finished && bPoll)
	{
		if (M_Case != TEXT("Start") && M_Step == EStep::OrdinaryDone && not bM_WaitingReceipt)
		{
			Log(TEXT("ordinary"), FString::Printf(TEXT("lane=%d source_key=%llu move_observed=1 stop_request=%u stop_accepted=1"),
				Seat - FRTSMatchSlots::Host, M_Lanes[Seat - FRTSMatchSlots::Host].Keys[3], M_Request));
			Advance(EStep::Meal);
		}
		Drive(*Start, *Controller);
	}
}

#else
bool UPDMergePair::ShouldCreateSubsystem(UObject*) const { return false; }
void UPDMergePair::Tick(float) {}
TStatId UPDMergePair::GetStatId() const { return {}; }
void UPDMergePair::Deinitialize() { Super::Deinitialize(); }
#endif
