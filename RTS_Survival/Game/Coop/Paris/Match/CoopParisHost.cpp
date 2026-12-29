// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisHost.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "Components/SlateWrapperTypes.h"
#include "CoopParisMap.h"
#include "CoopParisStatus.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTarget.h"
#include "RTS_Survival/Game/Coop/Paris/Data/CoopParisData.h"
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisEnemyController.h"
#include "RTS_Survival/Game/Coop/Paris/Films/CoopParisFilms.h"
#include "RTS_Survival/Game/Coop/Paris/Gifts/CoopParisGifts.h"
#include "RTS_Survival/Game/Coop/Players/Arrival/CoopArrivalDirector.h"
#include "RTS_Survival/Game/Difficulty/GameDifficultySettings/RTSGameDifficultySettings.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderTypes.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Skirmish/SkirmishMapDefinition.h"
#include "RTS_Survival/Skirmish/SkirmishMatchSubsystem.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogCoopParis, Log, All);

namespace CoopParisHostPrivate
{
	/** @return Whether this is a test match with the nests as they were before the spines, to compare the balance. */
	bool GetWantsOldNests()
	{
#if UE_BUILD_SHIPPING
		return false;
#else
		return FParse::Param(FCommandLine::Get(), TEXT("ParisOldNests"));
#endif
	}

	constexpr int64 ObserveMs = 250;
	// The Soviet plan counts in seconds.
	constexpr int64 ObserveEnemyMs = 1000;
	constexpr int32 Players = 2;
	constexpr float CrownRadiusCm = 1200.f;
	// The front counts as near a crown when growth shows in a circle this wide.
	constexpr float CrownWarningRadiusCm = 2700.f;
	constexpr float NearShare = 0.01f;
	// A swallowed crown comes back a little later than it went, so it cannot flicker at the limit.
	constexpr float ReturnMargin = 0.05f;
	constexpr int64 AttackShownMs = 6000;
	constexpr float Percent = 100.f;
	constexpr float TankWarningSeconds = 3.f;
	// About three squads.
	constexpr int32 LostPostSoldiers = 15;
	// Moments of the films, from Docs/Campaign/ParisCoopCinematics.md.
	constexpr int64 SealBreaksMs = 1500;
	constexpr int64 HeartOpensMs = 8300;

	/**
	 * Soldiers took cover beside the box of the nest that they burned, and fired past it from there. Heard at every spawn,
	 * because the growth makes its boils by itself.
	 */
	void GiveNoCover(AActor* const Spawned)
	{
		if (APurpleDeathTarget* const Target = Cast<APurpleDeathTarget>(Spawned); IsValid(Target))
		{
			Target->Tags.AddUnique(RTSCoverFinderConstants::NoCoverActorTag);
		}
	}

	ECoopParisFilm GetTurnFilm(const ECoopParisCrown Crown)
	{
		switch (Crown)
		{
		case ECoopParisCrown::Arc: return ECoopParisFilm::TurnArc;
		case ECoopParisCrown::Invalides: return ECoopParisFilm::TurnInvalides;
		default: return ECoopParisFilm::TurnTower;
		}
	}

	ECoopParisFilm GetEndFilm(const FCoopParisRules& Rules)
	{
		if (Rules.GetResult() == ECoopParisResult::Victory)
		{
			return ECoopParisFilm::Victory;
		}
		return Rules.GetLostHeadquarters() == 1 ? ECoopParisFilm::DefeatSouth : ECoopParisFilm::DefeatNorth;
	}

	FCoopParisTuning MakeTuning(const UCoopParisData& Data, const FCoopParisLevel& Level)
	{
		FCoopParisTuning Tuning;
		Tuning.Hold = Level.Hold;
		Tuning.LossOfTwo = Data.Hold.LossOfTwoCrowns;
		Tuning.LossOfThree = Data.Hold.LossOfThreeCrowns;
		Tuning.LossOfHeadquarters = Data.Hold.LossOfSovietHeadquarters;
		Tuning.Thresholds[0] = Data.Hold.FirstNest;
		Tuning.Thresholds[1] = Data.Hold.SecondNest;
		Tuning.Thresholds[2] = Data.Hold.ThirdNest;
		Tuning.WarningMs = static_cast<int64>(Data.Hold.NestWarningSeconds * CoopParis::MsPerSecond);
		Tuning.SpacingMs = static_cast<int64>(Data.Hold.SecondsBetweenNests * CoopParis::MsPerSecond);
		// The parameter turns it on for a test match without a change of the data asset.
		Tuning.bDrainsBesideOldNest = Data.Hold.bDrainsBesideOldNest || FParse::Param(FCommandLine::Get(), TEXT("ParisOldNestDrain"));
		Tuning.OldNestMs = static_cast<int64>(Data.Hold.OldNestSeconds * CoopParis::MsPerSecond);
		Tuning.LossBesideOldNest = Data.Hold.LossBesideOldNest;
		return Tuning;
	}

	const FCoopParisLevel& GetLevel(const UWorld& World, const UCoopParisData& Data)
	{
		const FRTSCoopMatchSetup* const Setup = URTSLobbyService::Frozen(&World);
		return Data.GetLevel(Setup ? Setup->Shared.Difficulty : ERTSGameDifficulty::Normal);
	}
}

FCoopParisHost::~FCoopParisHost()
{
	if (UPurpleDeathGrowthSubsystem* const Growth = M_Parts.Growth.Get())
	{
		Growth->OnKilled.Remove(M_KilledHandle);
	}
	if (UWorld* const World = M_Parts.World.Get())
	{
		World->RemoveOnActorSpawnedHandler(M_SpawnedHandle);
	}
}

bool FCoopParisHost::GetHasParts() const
{
	return M_Parts.World.IsValid() && M_Parts.Data.IsValid() && M_Parts.ArrivalUnits.IsValid() && M_Parts.Status.IsValid()
		&& M_Parts.Films.IsValid() && M_Parts.Gifts.IsValid() && M_Parts.Growth.IsValid()
		&& M_Parts.Definition.IsValid() && M_Parts.Map;
}

bool FCoopParisHost::Start(const FCoopParisHostParts& Parts, FRTSMatchStart& Match)
{
	M_Parts = Parts;
	if (not GetHasParts())
	{
		Stop(TEXT("a part of the match is missing"));
		return false;
	}
	UWorld& World = *M_Parts.World;
	const UCoopParisData& Data = *M_Parts.Data;
	M_Rules = FCoopParisRules(CoopParisHostPrivate::MakeTuning(Data, CoopParisHostPrivate::GetLevel(World, Data)));
	M_Metro.Start(World, *M_Parts.Map, Data);
	M_KilledHandle = M_Parts.Growth->OnKilled.AddRaw(this, &FCoopParisHost::OnGrowthKilled);
	M_SpawnedHandle = World.AddOnActorSpawnedHandler(
		FOnActorSpawned::FDelegate::CreateStatic(&CoopParisHostPrivate::GiveNoCover));
	Match.CustomCoop->ReceiveFilmVote =
		[Films = M_Parts.Films](const FRTSControlHeader& Header, FRTSStartWire& Body)
		{
			return not Films.IsValid() || Films->ReceiveVote(Header, Body);
		};
	M_Parts.Films->Request(ECoopParisFilm::Opening);
	return true;
}

void FCoopParisHost::Stop(const FString& Reason)
{
	if (GetIsOver())
	{
		return;
	}
	RTSFunctionLibrary::ReportError(TEXT("Coop Paris stopped: ") + Reason);
	M_Snapshot.Phase = ECoopParisPhase::Over;
	M_Snapshot.Result = ECoopParisResult::Stopped;
	if (ACoopParisStatus* const Status = M_Parts.Status.Get())
	{
		Status->SetSnapshot(M_Snapshot);
	}
}

void FCoopParisHost::Abandon()
{
	ACoopParisStatus* const Status = M_Parts.Status.Get();
	if (GetIsOver() || not IsValid(Status))
	{
		return;
	}
	M_Snapshot.Phase = ECoopParisPhase::Over;
	M_Snapshot.Result = ECoopParisResult::HostLeft;
	Status->SetSnapshot(M_Snapshot);
}

void FCoopParisHost::Step(FRTSMatchStart& Match, const int64 Now)
{
	if (GetIsOver() || not GetHasParts())
	{
		return;
	}
	StepArrival(Match, Now);
	if (GetIsOver())
	{
		return;
	}
	if (Now >= M_NextObserveAt)
	{
		M_NextObserveAt = Now + CoopParisHostPrivate::ObserveMs;
		Observe(Now);
	}
	RememberFilms(Now);
	TArray<FCoopParisOrder> Orders;
	M_Rules.Step(MakeFacts(Now), Orders);
	M_DrainedPoints = 0.0;
	for (const FCoopParisOrder& Order : Orders)
	{
		Execute(Order, Now);
	}
	OpenBurstNests(Now);
	StepEnd(Match);
	Publish(Now);
	Speak(Now);
}

// --------------------------------------------------------------------------------------------------------- Arrival

bool FCoopParisHost::StartArrival(const int64 Now)
{
	UWorld& World = *M_Parts.World;
	const FCoopParisLevel& Level = CoopParisHostPrivate::GetLevel(World, *M_Parts.Data);
	TArray<FCoopStartArea> Areas;
	FString Error;
	if (not M_Parts.Map->MakeStartAreas(World, *M_Parts.ArrivalUnits, Areas, Error))
	{
		Stop(Error);
		return false;
	}
	M_Arrival = MakeShared<FCoopArrivalDirector>();
	M_Arrival->Resources = {Level.Radixite, Level.Metal, Level.VehicleParts};
	if (not M_Arrival->Start(World, *M_Parts.ArrivalUnits, Areas, Now))
	{
		Stop(TEXT("arrival refused ") + M_Arrival->Failure);
		return false;
	}
	UE_LOG(LogCoopParis, Display, TEXT("RTS_PARIS arrival started"));
	return true;
}

void FCoopParisHost::StepArrival(FRTSMatchStart& Match, const int64 Now)
{
	if (not M_Arrival.IsValid() && not StartArrival(Now))
	{
		return;
	}
	if (not M_Arrival->Step(Now))
	{
		Stop(TEXT("arrival failed ") + M_Arrival->Failure);
		return;
	}
	for (const uint8 Player : {FRTSMatchSlots::Host, FRTSMatchSlots::Guest})
	{
		const FCoopOpening* const Opening = M_Arrival->Seat(Player);
		if (Opening && (Opening->bGranted || Opening->Phase == ECoopHQPhase::Destroyed))
		{
			Match.CustomCoop->SetSettled(Player);
		}
	}
	if (not bM_HasStartedEnemy && M_Arrival->OpeningReady())
	{
		StartEnemy();
	}
}

void FCoopParisHost::StartEnemy()
{
	bM_HasStartedEnemy = true;
	UWorld& World = *M_Parts.World;
	const FRTSCoopMatchSetup* const Setup = URTSLobbyService::Frozen(&World);
	if (not Setup)
	{
		Stop(TEXT("the Soviets have no match to join"));
		return;
	}
	ApplyDifficulty();
	ShareStarts();
	// Before the first Soviet building looks for its site.
	M_ClosedGround.Start(World);
	M_Enemy = ACoopParisEnemyController::Join(World, *M_Parts.Map, CoopParisHostPrivate::GetLevel(World, *M_Parts.Data),
	                                          Setup->Shared.Personality);
	if (not M_Enemy.IsValid())
	{
		Stop(TEXT("the Soviet base could not be made"));
		return;
	}
	UE_LOG(LogCoopParis, Display, TEXT("RTS_PARIS enemy joined"));
}

void FCoopParisHost::ApplyDifficulty() const
{
	const FRTSCoopMatchSetup* const Setup = URTSLobbyService::Frozen(M_Parts.World.Get());
	const ERTSGameDifficulty Level = Setup->Shared.Difficulty;
	const int32* const Percentage = GetDefault<URTSGameDifficultySettings>()->DifficultyPercentageByLevel.Find(Level);
	FRTSGameDifficulty Difficulty;
	Difficulty.DifficultyLevel = Level;
	Difficulty.DifficultyPercentage = Percentage ? *Percentage : Difficulty.DifficultyPercentage;
	Difficulty.bIsInitialized = true;
	if (URTSGameInstance* const GameInstance = FRTS_Statics::GetRTSGameInstance(M_Parts.World.Get()))
	{
		GameInstance->SetSelectedGameDifficulty(Difficulty);
	}
	if (AMissionManager* const Manager = FRTS_Statics::GetGameMissionManager(M_Parts.World.Get()))
	{
		Manager->SetMissionDifficulty(Difficulty.DifficultyPercentage, Level);
	}
}

void FCoopParisHost::ShareStarts() const
{
	USkirmishMatchSubsystem* const Match = M_Parts.World->GetSubsystem<USkirmishMatchSubsystem>();
	if (not IsValid(Match))
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: the Soviets do not know the start positions."));
		return;
	}
	constexpr int32 PlayersTeam = 1;
	constexpr int32 SovietTeam = 2;
	TArray<FSkirmishResolvedPlayer> Players;
	for (const uint8 Seat : {FRTSMatchSlots::Host, FRTSMatchSlots::Guest, FRTSMatchSlots::Soviet})
	{
		FSkirmishResolvedPlayer& Player = Players.AddDefaulted_GetRef();
		Player.Player = Seat;
		Player.StartPosition = Seat - 1;
		Player.bIsHuman = Seat != FRTSMatchSlots::Soviet;
		Player.RelationTeam = Player.bIsHuman ? PlayersTeam : SovietTeam;
	}
	Match->ShareStarts(*M_Parts.Definition, Players);
}

// ---------------------------------------------------------------------------------------------------------- Observe

void FCoopParisHost::Observe(const int64 Now)
{
	ObserveCrowns();
	ObserveHeadquarters(Now);
	ObserveEnemy(Now);
	M_ShaftGuard.Step(*M_Parts.World, *M_Parts.Map);
	M_ClosedGround.Step();
	const bool bIsMetroLost = M_Rules.GetStage(ECoopParisStage::LastMetro) == ECoopParisStageState::Failed;
	if (M_Rules.GetPhase() != ECoopParisPhase::Arriving)
	{
		M_Metro.Step(Now, bIsMetroLost);
	}
	M_Snapshot.Metro = M_Metro.GetState();
	M_Snapshot.MetroHeldMs = M_Metro.GetHeldMs();
}

void FCoopParisHost::ObserveCrowns()
{
	using namespace CoopParisHostPrivate;
	const UPurpleDeathGrowthSubsystem& Growth = *M_Parts.Growth;
	const float Limit = M_Parts.Data->Hold.SwallowedShare;
	uint8 PlayerFlags = 0;
	uint8 SovietFlags = 0;
	uint8 Swallowed = 0;
	uint8 Attacked = 0;
	M_GrowthNear = 0;
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		const ECoopParisCrown Crown = CoopParis::CrownAt(Index);
		const uint8 Bit = CoopParis::Bit(Crown);
		ASupplyPoint* const Point = M_Parts.Map->GetCrown(Crown);
		if (not IsValid(Point))
		{
			continue;
		}
		const bool bWasSwallowed = (M_Snapshot.Swallowed & Bit) != 0;
		const FVector& Centre = M_Parts.Map->GetCrownLocation(Crown);
		const bool bIsSwallowed =
			Growth.GetCoveredFraction(Centre, CrownRadiusCm) > (bWasSwallowed ? Limit - ReturnMargin : Limit);
		Point->SetIsCapturePaused(bIsSwallowed);
		const uint8 Holder = Point->GetOwningPlayer();
		PlayerFlags |= FRTSPlayers::IsHumanPlayer(Holder) ? Bit : 0;
		SovietFlags |= Holder == FRTSMatchSlots::Soviet ? Bit : 0;
		Swallowed |= bIsSwallowed ? Bit : 0;
		Attacked |= Point->GetIsHolderAttacked() ? Bit : 0;
		const bool bIsNear = not bIsSwallowed && Growth.GetCoveredFraction(Centre, CrownWarningRadiusCm) > NearShare;
		M_GrowthNear |= bIsNear ? Bit : 0;
	}
	M_Snapshot.PlayerFlags = PlayerFlags;
	M_Snapshot.SovietFlags = SovietFlags;
	M_Snapshot.Swallowed = Swallowed;
	M_Snapshot.AttackedCrowns = Attacked;
}

void FCoopParisHost::ObserveHeadquarters(const int64 Now)
{
	using namespace CoopParisHostPrivate;
	M_Snapshot.AttackedHeadquarters = 0;
	for (int32 Index = 0; Index < Players; ++Index)
	{
		const uint8 Player = static_cast<uint8>(Index + 1);
		const FCoopOpening* const Opening = M_Arrival->Seat(Player);
		const ANomadicVehicle* const Base = Opening ? Opening->Base.Get() : nullptr;
		const UHealthComponent* const Health = IsValid(Base) ? Base->GetHealthComponent() : nullptr;
		if (not IsValid(Health))
		{
			continue;
		}
		FHeadquartersWatch& Watch = M_Headquarters[Index];
		const float Share = Health->GetHealthPercentage();
		Watch.AttackedUntil = Share < Watch.Health ? Now + AttackShownMs : Watch.AttackedUntil;
		Watch.Health = Share;
		Watch.Location = Base->GetActorLocation();
		M_Snapshot.HeadquartersPercent[Index] = static_cast<uint8>(FMath::Clamp(FMath::CeilToInt32(Share * Percent), 0, 100));
		M_Snapshot.AttackedHeadquarters |= Now < Watch.AttackedUntil ? CoopParis::PlayerBit(Player) : 0;
	}
}

void FCoopParisHost::RequestEndFilm() const
{
	const ECoopParisFilm Film = CoopParisHostPrivate::GetEndFilm(M_Rules);
	const int32 Lost = M_Rules.GetLostHeadquarters() - 1;
	const bool bIsKnown = Lost >= 0 && Lost < CoopParisHostPrivate::Players && M_Headquarters[Lost].Location.IsSet();
	if (Film != ECoopParisFilm::Victory && bIsKnown)
	{
		// The shots were made for the start of the player.
		M_Parts.Films->SetShift(Film, M_Headquarters[Lost].Location.GetValue() - M_Parts.Map->Starts[Lost].GetLocation());
	}
	M_Parts.Films->Request(Film);
}

void FCoopParisHost::ObserveEnemy(const int64 Now)
{
	ACoopParisEnemyController* const Enemy = M_Enemy.Get();
	if (not IsValid(Enemy) || Now < M_NextEnemyAt)
	{
		return;
	}
	M_NextEnemyAt = Now + CoopParisHostPrivate::ObserveEnemyMs;
	if (M_Snapshot.SovietHeadquartersGoneAt == 0 && Enemy->GetHasLostHeadquarters())
	{
		M_Snapshot.SovietHeadquartersGoneAt = Now;
		UE_LOG(LogCoopParis, Display, TEXT("RTS_PARIS soviet hq gone"));
	}
	FCoopParisEnemyView View;
	View.SovietFlags = M_Snapshot.SovietFlags;
	View.PlayerFlags = M_Snapshot.PlayerFlags;
	View.Swallowed = M_Snapshot.Swallowed;
	View.NestsOpened = M_NestsOpened;
	View.PlayerCrowns = FCoopParisRules::CountCrowns(M_Snapshot.GetCountedCrowns());
	View.bHasHoldFallen = M_Snapshot.Hold < 1.f;
	for (const FCoopParisNestRow& Nest : M_Snapshot.Nests)
	{
		const bool bIsDanger = Nest.Phase == ECoopParisNestPhase::Warned || Nest.Phase == ECoopParisNestPhase::Alive;
		View.Nests |= bIsDanger ? CoopParis::Bit(Nest.Crown) : 0;
	}
	Enemy->Observe(View);
}

FCoopParisFacts FCoopParisHost::MakeFacts(const int64 Now) const
{
	const UCoopParisFilms& Films = *M_Parts.Films;
	FCoopParisFacts Facts;
	Facts.Now = Now;
	Facts.PlayerFlags = M_Snapshot.PlayerFlags;
	Facts.Swallowed = M_Snapshot.Swallowed;
	Facts.DeadNests = M_DeadNests;
	Facts.CutArteries = M_CutArteries;
	Facts.LivingHeadquarters = M_Arrival->AliveMask();
	Facts.bHasArrived = bM_HasStartedEnemy && Films.GetIsFinished(ECoopParisFilm::Opening);
	Facts.bIsFilmRunning = Films.GetHoldsScreens();
	Facts.bIsSovietHeadquartersGone = M_Snapshot.SovietHeadquartersGoneAt != 0;
	Facts.bIsBreakOver = Films.GetIsFinished(ECoopParisFilm::Break);
	Facts.bMayOpenHeart = Facts.bIsBreakOver
		|| GetHasReached(ECoopParisFilm::Break, CoopParisHostPrivate::HeartOpensMs, Now);
	Facts.bIsHeartDead = bM_IsHeartDead;
	Facts.bIsMetroFreed = M_Metro.GetState() == ECoopParisMetroState::Freed;
	Facts.DrainedPoints = M_DrainedPoints;
	return Facts;
}

bool FCoopParisHost::GetHasReached(const ECoopParisFilm Film, const int64 OffsetMs, const int64 Now) const
{
	const int64 StartedAt = M_Parts.Films->GetStartedAt(Film);
	return M_Parts.Films->GetIsFinished(Film) || (StartedAt != 0 && Now >= StartedAt + OffsetMs);
}

// ---------------------------------------------------------------------------------------------------------- Execute

void FCoopParisHost::Execute(const FCoopParisOrder& Order, const int64 Now)
{
	UE_LOG(LogCoopParis, Display, TEXT("RTS_PARIS order=%d crown=%s hold=%.0f now=%lld"),
	       static_cast<int32>(Order.Command), CoopParis::Name(Order.Crown), M_Rules.GetHold(), Now);
	switch (Order.Command)
	{
	case ECoopParisCommand::WarnNest:
		WarnNest(Order.Crown);
		break;
	case ECoopParisCommand::BurstNest:
		BurstNest(Order.Crown);
		break;
	case ECoopParisCommand::BreakSoviets:
		if (M_Enemy.IsValid())
		{
			M_Enemy->BeginRetreat();
		}
		M_Parts.Films->Request(ECoopParisFilm::Break);
		break;
	case ECoopParisCommand::OpenArtery:
		OpenArtery(Order.Crown);
		break;
	case ECoopParisCommand::OpenHeart:
		OpenHeart(Now);
		break;
	case ECoopParisCommand::ExposeHeart:
		M_Parts.Growth->SetHeartVulnerable(CoopParis::HeartId(), true);
		break;
	case ECoopParisCommand::Win:
	case ECoopParisCommand::Lose:
		RequestEndFilm();
		break;
	default:
		break;
	}
}

void FCoopParisHost::WarnNest(const ECoopParisCrown Crown) const
{
	// Spines, eaten ruins and swallowed vehicles, for this map only. The guest gets it with the state of the growth.
	M_Parts.Growth->SetDangerous(not CoopParisHostPrivate::GetWantsOldNests());
	UE_LOG(LogCoopParis, Display, TEXT("RTS_PARIS warn_nest %s dangerous=%d"), CoopParis::Name(Crown), M_Parts.Growth->GetIsDangerous() ? 1 : 0);
	M_Parts.Growth->WarnNest(CoopParis::NestId(Crown), M_Parts.Map->GetNest(Crown), M_Parts.Data->Hold.NestWarningSeconds);
}

void FCoopParisHost::BurstNest(const ECoopParisCrown Crown)
{
	++M_NestsOpened;
	M_WaitingBursts.Add(Crown);
	// Only the first nest of the match has a film; the break has one of its own.
	if (M_TurnFilm == ECoopParisFilm::None && M_Rules.GetPhase() == ECoopParisPhase::Crowns)
	{
		M_TurnFilm = CoopParisHostPrivate::GetTurnFilm(Crown);
		M_Parts.Films->Request(M_TurnFilm);
	}
}

void FCoopParisHost::OpenBurstNests(const int64 Now)
{
	const FCoopParisLevel& Level = CoopParisHostPrivate::GetLevel(*M_Parts.World, *M_Parts.Data);
	const TArray<ECoopParisCrown> Waiting = MoveTemp(M_WaitingBursts);
	M_WaitingBursts.Reset();
	for (const ECoopParisCrown Crown : Waiting)
	{
		const bool bHasFilm = CoopParisHostPrivate::GetTurnFilm(Crown) == M_TurnFilm;
		if (bHasFilm && not GetHasReached(M_TurnFilm, CoopParisHostPrivate::SealBreaksMs, Now))
		{
			M_WaitingBursts.Add(Crown);
			continue;
		}
		const bool bIsOpen = M_Parts.Growth->OpenNest(CoopParis::NestId(Crown), M_Parts.Map->GetNest(Crown),
		                                              M_Parts.Data->Growth.NestReachCm, Level.FrontCmPerSecond);
		if (not bIsOpen)
		{
			// Without its nest the artery would live for ever and nobody could win.
			RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Coop Paris: nest %s did not open."), CoopParis::Name(Crown)));
			M_DeadNests |= CoopParis::Bit(Crown);
		}
	}
}

void FCoopParisHost::OpenHeart(const int64 Now)
{
	const FCoopParisGrowthNumbers& Numbers = M_Parts.Data->Growth;
	const bool bIsOpen = M_Parts.Growth->OpenHeart(CoopParis::HeartId(), M_Parts.Map->Heart, Numbers.HeartReachCm,
	                                               Numbers.SurgeStepCm, Numbers.SurgeCapCm, Numbers.SurgeSeconds);
	if (not bIsOpen)
	{
		Stop(TEXT("the mother nest did not open"));
		return;
	}
	M_HeartOpenedAt = Now;
	M_Snapshot.bIsHeartOpen = true;
}

void FCoopParisHost::OpenArtery(const ECoopParisCrown Crown) const
{
	const bool bIsOpen = M_Parts.Growth->OpenArtery(CoopParis::ArteryId(Crown), M_Parts.Map->GetArtery(Crown),
	                                                M_Parts.Map->GetWeakSpot(Crown));
	if (not bIsOpen)
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Coop Paris: artery %s did not open."), CoopParis::Name(Crown)));
		// Its nest dies with it through the seam, and the mother nest stays beatable.
		M_Parts.Growth->KillGrowth(CoopParis::NestId(Crown));
	}
}

void FCoopParisHost::OnGrowthKilled(const FName Id, const int32 KillerPlayer)
{
	UE_LOG(LogCoopParis, Display, TEXT("RTS_PARIS killed=%s by=%d"), *Id.ToString(), KillerPlayer);
	if (Id == CoopParis::HeartId())
	{
		bM_IsHeartDead = true;
		return;
	}
	const TOptional<ECoopParisCrown> Crown = CoopParis::FindCrown(Id);
	if (not Crown.IsSet())
	{
		return;
	}
	const uint8 Bit = CoopParis::Bit(Crown.GetValue());
	M_CutArteries |= Bit;
	M_DeadNests |= CoopParis::GetIsNest(Id) ? Bit : 0;
}

// -------------------------------------------------------------------------------------------------------------- Show

void FCoopParisHost::RememberFilms(const int64 Now)
{
	const UCoopParisFilms& Films = *M_Parts.Films;
	const auto Remember = [&Films, Now](const ECoopParisFilm Film, int64& At)
	{
		At = At == 0 && Film != ECoopParisFilm::None && Films.GetIsFinished(Film) ? Now : At;
	};
	Remember(ECoopParisFilm::Opening, M_OpeningOverAt);
	Remember(M_TurnFilm, M_TurnOverAt);
	Remember(ECoopParisFilm::Break, M_BreakOverAt);
}

void FCoopParisHost::StepEnd(FRTSMatchStart& Match)
{
	if (M_Rules.GetResult() == ECoopParisResult::Running)
	{
		return;
	}
	// Nobody gives orders any more, but the result only shows after the last film.
	Match.CustomCoop->bIsFinished = true;
	if (M_Parts.Films->GetIsFinished(CoopParisHostPrivate::GetEndFilm(M_Rules)))
	{
		M_Snapshot.Result = M_Rules.GetResult();
		UE_LOG(LogCoopParis, Display, TEXT("RTS_PARIS ended result=%d"), static_cast<int32>(M_Snapshot.Result));
	}
}

void FCoopParisHost::Publish(const int64 Now)
{
	if (M_Snapshot.Result == ECoopParisResult::Stopped)
	{
		return;
	}
	M_Snapshot.Phase = M_Rules.GetPhase();
	M_Snapshot.LostHeadquarters = M_Rules.GetLostHeadquarters();
	// A tenth of a percent is finer than the bar, and keeps the row from changing every frame.
	constexpr double Steps = 1000.0;
	M_Snapshot.Hold = static_cast<float>(FMath::CeilToDouble(M_Rules.GetHold() / M_Rules.GetTuning().Hold * Steps) / Steps);
	M_Snapshot.Loss = static_cast<float>(M_Rules.GetLoss());
	for (int32 Ordinal = 0; Ordinal < CoopParis::CrownCount; ++Ordinal)
	{
		const FCoopParisNest& Nest = M_Rules.GetNest(Ordinal);
		FCoopParisNestRow& Row = M_Snapshot.Nests[Ordinal];
		Row.Phase = Nest.Phase;
		Row.Crown = Nest.Crown;
		Row.BurstAt = Nest.BurstAt;
		Row.HealthPercent = GetGrowthPercent(CoopParis::NestId(Nest.Crown));
		Row.Roots = Nest.Phase == ECoopParisNestPhase::Alive ? CountRoots(CoopParis::NestId(Nest.Crown)) : 0;
	}
	M_Snapshot.LivingArteries = M_Rules.GetLivingArteries();
	M_Snapshot.bIsHeartExposed = M_Rules.GetIsHeartExposed();
	M_Snapshot.HeartPercent = GetGrowthPercent(CoopParis::HeartId());
	PublishSurge(Now);
	for (int32 Index = 0; Index < CoopParis::StageCount; ++Index)
	{
		M_Snapshot.Stages[Index] = M_Rules.GetStage(static_cast<ECoopParisStage>(Index + 1));
	}
	M_Parts.Status->SetSnapshot(M_Snapshot);
}

bool FCoopParisHost::GetHasHazmatInfantry() const
{
	const UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(M_Parts.Growth->GetWorld());
	if (not IsValid(Units))
	{
		return false;
	}
	for (const uint8 Player : {FRTSMatchSlots::Host, FRTSMatchSlots::Guest})
	{
		const bool bHasSuit = Units->GetSquadUnitsOfPlayerView(Player).ContainsByPredicate([](ASquadUnit* const Soldier)
		{
			const UHealthComponent* const Health = RTSFunctionLibrary::RTSIsValid(Soldier) ? Soldier->GetHealthComponent() : nullptr;
			return IsValid(Health) && Health->GetMatchTargetIcon() == ETargetTypeIcon::HazmatInfantryArmor;
		});
		if (bHasSuit)
		{
			return true;
		}
	}
	return false;
}

void FCoopParisHost::FillGrowthFacts(FCoopParisSpeechFacts& Facts) const
{
	const UPurpleDeathGrowthSubsystem& Growth = *M_Parts.Growth;
	Facts.SurgeCount = Growth.GetSurgeCount(CoopParis::HeartId());
	Facts.bHasHeartImmuneHits = not M_Snapshot.bIsHeartExposed && Growth.GetHasBeenHit(CoopParis::HeartId());
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		Facts.bHasArteryBeenHit |= Growth.GetHasBeenHit(CoopParis::ArteryId(CoopParis::CrownAt(Index)));
	}
	for (const uint8 Player : {FRTSMatchSlots::Host, FRTSMatchSlots::Guest})
	{
		Facts.bHasLostInfantryToGrowth |= Growth.GetInfantryLost(Player) > 0;
		Facts.bHasGrowthOnTanks |= Growth.GetVehicleDamageSeconds(Player) >= CoopParisHostPrivate::TankWarningSeconds;
	}
	// The question only comes up after the first loss.
	Facts.bHasHazmatInfantry = Facts.bHasLostInfantryToGrowth && GetHasHazmatInfantry();
	Facts.bHasHarvestLostPost = (M_Snapshot.SovietFlags & M_Snapshot.Swallowed) != 0
		|| Growth.GetInfantryLost(FRTSMatchSlots::Soviet) >= CoopParisHostPrivate::LostPostSoldiers;
	Facts.bHasRetreatLeftMap = M_Enemy.IsValid() && M_Enemy->GetRetreatedUnits() > 0;
}

uint8 FCoopParisHost::TakeNestHitter(const ECoopParisCrown Crown)
{
	FNestWatch& Watch = M_NestWatches[static_cast<int32>(Crown)];
	const FPurpleDeathBody* const Body = M_Parts.Growth->FindBody(CoopParis::NestId(Crown));
	const APurpleDeathTarget* const Target = Body ? Body->Target.Get() : nullptr;
	if (not IsValid(Target))
	{
		Watch = FNestWatch();
		return 0;
	}
	const FNestWatch Before = Watch;
	Watch = {Target->GetHealth(), Target->GetMaxHealth()};
	// A root that dies takes health too, but then the maximum changes with it.
	const bool bIsHurt = Watch.Most == Before.Most && Watch.Health < Before.Health;
	const int32 Attacker = Target->GetLastAttacker();
	const bool bIsPlayer = Attacker == FRTSMatchSlots::Host || Attacker == FRTSMatchSlots::Guest;
	return bIsHurt && bIsPlayer ? CoopParis::PlayerBit(static_cast<uint8>(Attacker)) : 0;
}

uint8 FCoopParisHost::GetGrowthPercent(const FName Id) const
{
	const float Share = M_Parts.Growth->GetHealthShare(Id);
	const int32 Percent = FMath::CeilToInt32(Share * CoopParisHostPrivate::Percent);
	return Share < 0.f ? CoopParis::UnknownPercent : static_cast<uint8>(FMath::Clamp(Percent, 0, 100));
}

uint8 FCoopParisHost::CountRoots(const FName NestId) const
{
	const UPurpleDeathGrowthSubsystem& Growth = *M_Parts.Growth;
	uint8 Count = 0;
	for (const FPurpleDeathSpine& Spine : Growth.GetSpines().GetAll())
	{
		const bool bIsStanding = Spine.bIsRoot && not Spine.GetIsDying();
		Count += bIsStanding && Growth.FindBodyOfSource(Spine.Source) == NestId ? 1 : 0;
	}
	return Count;
}

void FCoopParisHost::PublishSurge(const int64 Now)
{
	const float Seconds = M_Parts.Growth->GetSecondsToSurge(CoopParis::HeartId());
	const int64 At = Seconds < 0.f ? 0 : Now + static_cast<int64>(Seconds * CoopParis::MsPerSecond);
	// The growth counts in its own steps; small differences are the same surge and need no new row.
	constexpr int64 SameSurgeMs = 500;
	const bool bIsSame = At != 0 && FMath::Abs(At - M_Snapshot.NextSurgeAt) < SameSurgeMs;
	M_Snapshot.NextSurgeAt = bIsSame ? M_Snapshot.NextSurgeAt : At;
}

void FCoopParisHost::Speak(const int64 Now)
{
	FCoopParisSpeechFacts Facts;
	Facts.Now = Now;
	Facts.Snapshot = &M_Snapshot;
	Facts.bIsFilmRunning = M_Parts.Films->GetHoldsScreens();
	Facts.OpeningOverAt = M_OpeningOverAt;
	Facts.TurnOverAt = M_TurnOverAt;
	Facts.BreakOverAt = M_BreakOverAt;
	Facts.GrowthNearCrowns = M_GrowthNear;
	Facts.bHasLivingBurrowers = M_Metro.GetHasLivingBurrowers();
	Facts.ConcordeOrders = M_BridgeWatch.Look(*M_Parts.World, M_Parts.Map->Bridges, Now);
	FillGrowthFacts(Facts);
	for (int32 Row = 0; Row < CoopParis::CrownCount; ++Row)
	{
		// The rows of nests that sleep have no crown yet.
		const FCoopParisNestRow& Nest = M_Snapshot.Nests[Row];
		Facts.NestHitters[Row] = Nest.Phase == ECoopParisNestPhase::Alive ? TakeNestHitter(Nest.Crown) : 0;
	}
	for (const uint8 Player : {FRTSMatchSlots::Host, FRTSMatchSlots::Guest})
	{
		// Nobody speaks during a film, and the news can be taken only once: it waits.
		const bool bIsNews = not Facts.bIsFilmRunning && M_Parts.Gifts->TakeStrikeRecharged(Player);
		Facts.StrikeRecharged |= bIsNews ? CoopParis::PlayerBit(Player) : 0;
	}
	TArray<FCoopParisSpokenCue> Cues;
	M_Speech.Step(Facts, Cues);
	for (const FCoopParisSpokenCue& Cue : Cues)
	{
		M_Parts.Status->AddCue(Cue.Cue, Now, Cue.Audience);
	}
}
