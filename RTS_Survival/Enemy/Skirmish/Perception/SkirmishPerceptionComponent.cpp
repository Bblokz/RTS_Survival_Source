// Copyright (C) Bas Blokzijl - All rights reserved.
#include "SkirmishPerceptionComponent.h"
#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/AirMinefield/GA_AirMinefield.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/AircraftBombing/GA_AircraftBombing.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/AircraftStrafing/GA_AircraftStrafing.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/Barrage/GA_Barrage.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/FireStrikes/GA_IncendiaryAirStrike.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/ReconFlight/GlobalAbilityVisionBubble.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/Aircraft/VTOLDropship/VTOLDropshipAircraft.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/BombComponent/BombComponent.h"
namespace SkirmishPerceptionObservation
{
	const TCHAR* const DefaultSettingsPath =
		TEXT("/Game/RTS_Survival/Blueprints/Player/EnemySkirmish/DA_SkirmishPerception.DA_SkirmishPerception");
	constexpr float FirstThinkDelaySeconds = 4.f;
	// Below this the air attacks are forgotten and so is where they fell.
	constexpr float ForgottenAirAttackScore = 0.25f;
	using FVisionCircle = TPair<FVector, double>;
	// Same idea as the scouting component's vision: every own thing with fog-of-war vision sees a circle.
	void AddVision(const AActor* Unit, TArray<FVisionCircle>& Vision)
	{
		if (not IsValid(Unit))
		{
			return;
		}
		const UFowComp* const Fog = Unit->FindComponentByClass<UFowComp>();
		if (IsValid(Fog) && Fog->GetVisionRadius() > 0.f)
		{
			Vision.Emplace(Unit->GetActorLocation(), FMath::Square(static_cast<double>(Fog->GetVisionRadius())));
		}
	}
	bool IsInVision(const FVector& Location, const TArray<FVisionCircle>& Vision)
	{
		return Vision.ContainsByPredicate([&Location](const FVisionCircle& Observer)
		{
			return FVector::DistSquared2D(Observer.Key, Location) <= Observer.Value;
		});
	}
	bool IsArtilleryTank(const ETankSubtype Subtype)
	{
		switch (Subtype)
		{
		case ETankSubtype::Tank_BM13:
		case ETankSubtype::Tank_Wespe:
		case ETankSubtype::Tank_Sdkfz251_Mortar:
		case ETankSubtype::Tank_Panzerwerfer:
		case ETankSubtype::Tank_T44_155:
		case ETankSubtype::Tank_PzI_15cm:
		case ETankSubtype::Tank_SturmTiger:
			return true;
		default:
			return false;
		}
	}
	bool IsArtillerySquad(const ESquadSubtype Subtype)
	{
		switch (Subtype)
		{
		case ESquadSubtype::Squad_Ger_LefH18:
		case ESquadSubtype::Squad_Ger_210MM_Morser:
		case ESquadSubtype::Squad_Ger_SFH18_150mm:
		case ESquadSubtype::Squad_Ger_Nebelwerfer:
		case ESquadSubtype::Squad_Rus_M1938_122mm:
		case ESquadSubtype::Squad_Rus_B4_203mm:
		case ESquadSubtype::Squad_Rus_ML20_152mm:
			return true;
		default:
			return false;
		}
	}
	/** @return The tank's armour points; 0 for what is no fighting tank (harvesters, trucks). */
	float GetArmourPoints(const ETankSubtype Subtype, const FSkirmishPerceptionTuning& Tuning, bool& bOutHeavy)
	{
		bOutHeavy = Global_GetIsHeavyTank(Subtype);
		if (bOutHeavy)
		{
			return Tuning.HeavyTankPoints;
		}
		if (Global_GetIsMediumTank(Subtype) || Global_GetIsTankDestroyer(Subtype))
		{
			return Tuning.MediumTankPoints;
		}
		if (Global_GetIsLightTank(Subtype) || Global_GetIsArmoredCar(Subtype))
		{
			return Tuning.LightTankPoints;
		}
		return 0.f;
	}
	bool IsAirStrikeAbility(const UGlobalAbility& Ability)
	{
		return Ability.IsA<UGA_AircraftStrafing>() || Ability.IsA<UGA_AircraftBombing>()
			|| Ability.IsA<UGA_IncendiaryAirStrike>() || Ability.IsA<UGA_AirMinefield>();
	}

	/**
	 * @return Whether the aircraft is flying an attack with something to attack with. Transports flying a drop carry
	 * guns too, and their Blueprint's default owner can be another player than the one they fly for: only an attack
	 * order tells them from an attacker.
	 */
	bool IsAttackingAircraft(const AAircraftMaster& Aircraft)
	{
		return Aircraft.GetMovementStateForTests() == EAircraftMovementState::AttackMove
			&& (IsValid(Aircraft.GetBombComponent()) || not Aircraft.GetAllAircraftWeapons().IsEmpty());
	}
}

USkirmishPerceptionComponent::USkirmishPerceptionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	Settings = TSoftObjectPtr<USkirmishPerceptionSettings>(
		FSoftObjectPath(SkirmishPerceptionObservation::DefaultSettingsPath));
}

void USkirmishPerceptionComponent::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_LoadTuning();
	const ASkirmishEnemyController* const Controller = GetController();
	UWorld* const World = GetWorld();
	if (not IsValid(Controller) || not IsValid(World) || not Controller->HasAuthority() || FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	using namespace SkirmishPerceptionObservation;
	World->GetTimerManager().SetTimer(M_ThinkTimer, this, &USkirmishPerceptionComponent::Think,
	                                 M_Tuning.ThinkIntervalSeconds, true, FirstThinkDelaySeconds);
	World->GetTimerManager().SetTimer(M_TrainingTimer, this, &USkirmishPerceptionComponent::ReviewTraining,
	                                 M_Tuning.TrainingReviewSeconds, true);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_PERCEPTION player=%d start %s"), Controller->GetControlledPlayer(),
	       *M_Tuning.Describe());
}

void USkirmishPerceptionComponent::BeginPlay_LoadTuning()
{
	M_Tuning = FSkirmishPerceptionTuning();
	// A missing asset is the normal case until one is made: the code defaults stand.
	if (Settings.IsNull() || not FPackageName::DoesPackageExist(Settings.GetLongPackageName()))
	{
		return;
	}
	const USkirmishPerceptionSettings* const Loaded = Settings.LoadSynchronous();
	if (IsValid(Loaded))
	{
		M_Tuning = Loaded->Tuning;
	}
}

void USkirmishPerceptionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ThinkTimer);
		World->GetTimerManager().ClearTimer(M_TrainingTimer);
	}
	UnbindHumanAbilities();
	Super::EndPlay(EndPlayReason);
}

ASkirmishEnemyController* USkirmishPerceptionComponent::GetController() const
{
	return Cast<ASkirmishEnemyController>(GetOwner());
}

double USkirmishPerceptionComponent::GetNow() const
{
	const UWorld* const World = GetWorld();
	return IsValid(World) ? World->GetTimeSeconds() : 0.0;
}

const FSkirmishPerceptionTuning& USkirmishPerceptionComponent::GetTuning() const
{
	return M_Tuning;
}

float USkirmishPerceptionComponent::GetNeedScore(const ESkirmishPerceivedNeed Need) const
{
	return M_Record.GetNeedScore(Need, GetNow(), M_Tuning);
}

int32 USkirmishPerceptionComponent::GetNeedLevel(const ESkirmishPerceivedNeed Need) const
{
	return M_Record.GetNeedLevel(Need, GetNow(), M_Tuning);
}

int32 USkirmishPerceptionComponent::GetWantedAntiAirPositions() const
{
	return GetNeedLevel(ESkirmishPerceivedNeed::AntiAir);
}

TOptional<FVector> USkirmishPerceptionComponent::GetAirAttackHotSpot() const
{
	return bM_HasHotSpot ? TOptional<FVector>(M_HotSpot) : TOptional<FVector>();
}

int32 USkirmishPerceptionComponent::GetTrainingTopUps(const ESkirmishPerceivedNeed Need) const
{
	return Need < ESkirmishPerceivedNeed::Count ? M_Counters.TrainingTopUps[static_cast<int32>(Need)] : 0;
}

#if RTS_WITH_MAP_TESTS
void USkirmishPerceptionComponent::MapTest_ObserveStrength(const int32 HostilePlayer,
	const ESkirmishPerceivedThreat Threat, const float Amount)
{
	const double Now = GetNow();
	M_Record.ObserveStrength(HostilePlayer, Threat, Amount, Now, M_Tuning);
	LogNeedChanges(Now);
}
#endif

void USkirmishPerceptionComponent::ReportAirAttack(const int32 HostilePlayer, const FVector& Location,
	const float Evidence, const TCHAR* Source)
{
	const ASkirmishEnemyController* const Controller = GetController();
	if (not IsValid(Controller) || Evidence <= 0.f)
	{
		return;
	}
	const int32 Player = Controller->GetControlledPlayer();
	if (not FRTSPlayers::IsPlayerInMask(HostilePlayer, FRTSPlayers::GetActiveHostileMask(Player)))
	{
		return;
	}
	const double Now = GetNow();
	M_Record.AddEvidence(HostilePlayer, ESkirmishPerceivedThreat::AirAttack, Evidence, Now, M_Tuning);
	BlendHotSpot(Location);
	UE_LOG(LogTemp, Display,
	       TEXT("RTS_SKIRMISH_PERCEPTION player=%d event=air_attack by=%d source=%s at=(%.0f,%.0f) evidence=%.2f score=%.2f wanted_anti_air=%d"),
	       Player, HostilePlayer, Source, Location.X, Location.Y, Evidence,
	       M_Record.GetNeedScore(ESkirmishPerceivedNeed::AntiAir, Now, M_Tuning), GetWantedAntiAirPositions());
	LogNeedChanges(Now);
}

void USkirmishPerceptionComponent::ReportBarrage(const int32 HostilePlayer, const FVector& Location,
	const float Evidence)
{
	const ASkirmishEnemyController* const Controller = GetController();
	if (not IsValid(Controller) || Evidence <= 0.f)
	{
		return;
	}
	const int32 Player = Controller->GetControlledPlayer();
	if (not FRTSPlayers::IsPlayerInMask(HostilePlayer, FRTSPlayers::GetActiveHostileMask(Player)))
	{
		return;
	}
	const double Now = GetNow();
	M_Record.AddEvidence(HostilePlayer, ESkirmishPerceivedThreat::Artillery, Evidence, Now, M_Tuning);
	UE_LOG(LogTemp, Display,
	       TEXT("RTS_SKIRMISH_PERCEPTION player=%d event=barrage by=%d at=(%.0f,%.0f) evidence=%.2f score=%.2f"),
	       Player, HostilePlayer, Location.X, Location.Y, Evidence,
	       M_Record.GetNeedScore(ESkirmishPerceivedNeed::CounterArtillery, Now, M_Tuning));
	LogNeedChanges(Now);
}

void USkirmishPerceptionComponent::BlendHotSpot(const FVector& Location)
{
	// Half old, half new: the spot follows the attacks without jumping to every single one.
	constexpr float NewAttackShare = 0.5f;
	M_HotSpot = bM_HasHotSpot ? FMath::Lerp(M_HotSpot, Location, NewAttackShare) : Location;
	bM_HasHotSpot = true;
}

void USkirmishPerceptionComponent::Think()
{
	if (FCoopEnemyPolicy::AppliesTo(this) && not FCoopEnemyPolicy::Active->War())
	{
		return;
	}
	const ASkirmishEnemyController* const Controller = GetController();
	if (not IsValid(Controller) || not IsValid(GetWorld()))
	{
		return;
	}
	const UGameUnitManager* const UnitManager = FRTS_Statics::GetGameUnitManager(Controller);
	if (not IsValid(UnitManager))
	{
		return;
	}
	TryBindHumanAbilities();
	const int32 Player = Controller->GetControlledPlayer();
	const uint8 HostileMask = FRTSPlayers::GetActiveHostileMask(Player);
	const double Now = GetNow();
	M_Record.KeepOnlyPlayers(HostileMask);
	M_StrikeMarkers.RemoveAll([this, Now](const FStrikeMarker& Marker)
	{
		return Now - Marker.Time > M_Tuning.StrikeMergeSeconds;
	});

	const FOwnAssets Assets = GatherOwnAssets(*UnitManager, Player);
	ObserveAircraft(Assets, HostileMask, Now);
	ObserveArmy(*UnitManager, Player, HostileMask, Now);

	using namespace SkirmishPerceptionObservation;
	if (bM_HasHotSpot && M_Record.GetNeedScore(ESkirmishPerceivedNeed::AntiAir, Now, M_Tuning) < ForgottenAirAttackScore)
	{
		bM_HasHotSpot = false;
	}
	LogNeedChanges(Now);
	LogStatus(Now);
}

USkirmishPerceptionComponent::FOwnAssets USkirmishPerceptionComponent::GatherOwnAssets(
	const UGameUnitManager& UnitManager, const int32 Player) const
{
	FOwnAssets Assets;
	const uint8 PlayerIndex = static_cast<uint8>(Player);
	for (ABuildingExpansion* const Building : UnitManager.GetPlayerBxps(PlayerIndex))
	{
		if (IsValid(Building) && Building->IsUnitAlive())
		{
			Assets.Structures.Add(Building->GetActorLocation());
		}
	}
	for (ATankMaster* const Tank : UnitManager.GetTanksOfPlayerView(PlayerIndex))
	{
		if (not IsValid(Tank) || not Tank->IsUnitAlive())
		{
			continue;
		}
		// The Strike Division's base is its deployed trucks.
		TArray<FVector>& Kind = Tank->IsA<ANomadicVehicle>() ? Assets.Structures : Assets.Units;
		Kind.Add(Tank->GetActorLocation());
	}
	for (const ASquadUnit* const Soldier : UnitManager.GetSquadUnitsOfPlayerView(PlayerIndex))
	{
		if (IsValid(Soldier))
		{
			Assets.Units.Add(Soldier->GetActorLocation());
		}
	}
	return Assets;
}

float USkirmishPerceptionComponent::GetEvidenceShare(const FOwnAssets& Assets, const FVector& LineStart,
	const FVector& LineEnd, FVector& OutNearest) const
{
	const FVector2D Start(LineStart);
	const FVector2D End(LineEnd);
	const auto FindNearest = [&](const TArray<FVector>& Positions, const float Radius, FVector& OutPoint)
	{
		double BestSquared = FMath::Square(static_cast<double>(Radius));
		bool bFound = false;
		for (const FVector& Position : Positions)
		{
			const FVector2D OnStrip = FMath::ClosestPointOnSegment2D(FVector2D(Position), Start, End);
			const double DistanceSquared = FVector2D::DistSquared(OnStrip, FVector2D(Position));
			if (DistanceSquared <= BestSquared)
			{
				BestSquared = DistanceSquared;
				OutPoint = FVector(OnStrip, Position.Z);
				bFound = true;
			}
		}
		return bFound;
	};
	constexpr float FullShare = 1.f;
	if (FindNearest(Assets.Structures, M_Tuning.StructureRadius, OutNearest))
	{
		return FullShare;
	}
	return FindNearest(Assets.Units, M_Tuning.UnitRadius, OutNearest) ? M_Tuning.UnitEvidenceShare : 0.f;
}

void USkirmishPerceptionComponent::TryBindHumanAbilities()
{
	if (FCoopEnemyPolicy::AppliesTo(this) || M_HumanAbilityHandle.IsValid())
	{
		return;
	}
	const ACPPController* const Human = FRTS_Statics::GetRTSController(this);
	UGlobalAbilitiesManager* const Manager = IsValid(Human) ? Human->GetGlobalAbilitiesManager() : nullptr;
	if (not IsValid(Manager))
	{
		return;
	}
	M_HumanAbilityManager = Manager;
	M_HumanAbilityHandle = Manager->OnPlayerAbilityAimed.AddUObject(this, &USkirmishPerceptionComponent::OnHumanAbilityAimed);
}

void USkirmishPerceptionComponent::UnbindHumanAbilities()
{
	// The manager may be gone before this component at level teardown: nothing is left to unbind then.
	UGlobalAbilitiesManager* const Manager = M_HumanAbilityManager.Get();
	if (IsValid(Manager) && M_HumanAbilityHandle.IsValid())
	{
		Manager->OnPlayerAbilityAimed.Remove(M_HumanAbilityHandle);
	}
	M_HumanAbilityHandle.Reset();
	M_HumanAbilityManager.Reset();
}

void USkirmishPerceptionComponent::OnHumanAbilityAimed(UGlobalAbility* Ability, const FVector& LineStart,
	const FVector& LineEnd)
{
	const ASkirmishEnemyController* const Controller = GetController();
	if (not IsValid(Ability) || not IsValid(Controller))
	{
		return;
	}
	using namespace SkirmishPerceptionObservation;
	const bool bAirStrike = IsAirStrikeAbility(*Ability);
	const bool bBarrage = Ability->IsA<UGA_Barrage>();
	const int32 Player = Controller->GetControlledPlayer();
	const UGameUnitManager* const UnitManager = FRTS_Statics::GetGameUnitManager(Controller);
	const int32 EvidenceOwner = FCoopEnemyPolicy::AppliesTo(this) ? FCoopEnemyPolicy::Active->EvidenceOwner() : RTSPlayers::HumanPlayer;
	if ((not bAirStrike && not bBarrage) || not IsValid(UnitManager)
		|| not FRTSPlayers::IsPlayerInMask(EvidenceOwner, FRTSPlayers::GetActiveHostileMask(Player)))
	{
		return;
	}
	// Only what falls on this AI is perceived: the same strike on another player's base tells this one nothing.
	FVector Nearest = LineStart;
	const float Share = GetEvidenceShare(GatherOwnAssets(*UnitManager, Player), LineStart, LineEnd, Nearest);
	if (Share <= 0.f)
	{
		return;
	}
	if (bBarrage)
	{
		++M_Counters.BarrageAbilities;
		ReportBarrage(EvidenceOwner, Nearest, M_Tuning.BarrageAbilityEvidence * Share);
		return;
	}
	++M_Counters.AirStrikeAbilities;
	M_StrikeMarkers.Add({EvidenceOwner, Nearest, GetNow()});
	ReportAirAttack(EvidenceOwner, Nearest, M_Tuning.AirStrikeAbilityEvidence * Share, TEXT("ability"));
}

void USkirmishPerceptionComponent::ObserveAircraft(const FOwnAssets& Assets, const uint8 HostileMask, const double Now)
{
	for (auto It = M_AircraftNextCountTime.CreateIterator(); It; ++It)
	{
		if (not It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
	if (HostileMask == 0)
	{
		return;
	}
	for (TActorIterator<AAircraftMaster> Aircraft(GetWorld()); Aircraft; ++Aircraft)
	{
		if (FRTSNetRole::GetIsLingeringDeadPawn(*Aircraft))
		{
			continue;
		}
		int32 Owner = INDEX_NONE;
		const float Evidence = GetAircraftSightingEvidence(**Aircraft, Assets, HostileMask, Now, Owner);
		if (Evidence <= 0.f)
		{
			continue;
		}
		++M_Counters.AircraftSightings;
		ReportAirAttack(Owner, Aircraft->GetActorLocation(), Evidence, *FString::Printf(TEXT("aircraft:%s"), *Aircraft->GetName()));
	}
}

float USkirmishPerceptionComponent::GetAircraftSightingEvidence(AAircraftMaster& Aircraft, const FOwnAssets& Assets,
	const uint8 HostileMask, const double Now, int32& OutOwner)
{
	constexpr float NoEvidence = 0.f;
	// Resource shuttles are no combat aircraft: anti-air cannot target them, so they call for none.
	if (not Aircraft.IsUnitAlive() || not Aircraft.GetIsAircraftAirborne() || Aircraft.IsA<AVTOLDropshipAircraft>())
	{
		return NoEvidence;
	}
	// An aircraft with no known owner (drop aircraft may be spawned without one) is never hostile.
	OutOwner = FRTSPlayers::GetOwningPlayerOfActor(&Aircraft);
	if (not FRTSPlayers::IsPlayerInMask(OutOwner, HostileMask)
		|| not SkirmishPerceptionObservation::IsAttackingAircraft(Aircraft))
	{
		return NoEvidence;
	}
	const FVector Location = Aircraft.GetActorLocation();
	FVector Nearest = Location;
	const float Share = GetEvidenceShare(Assets, Location, Location, Nearest);
	if (Share <= 0.f || Now < M_AircraftNextCountTime.FindRef(&Aircraft))
	{
		return NoEvidence;
	}
	M_AircraftNextCountTime.Add(&Aircraft, Now + M_Tuning.AircraftRecountSeconds);
	if (GetIsPartOfCountedStrike(OutOwner, Location, Now))
	{
		return NoEvidence;
	}
	const float DiveMultiplier = Aircraft.GetIsFlyingAttackDive() ? M_Tuning.AttackDiveMultiplier : 1.f;
	return M_Tuning.AircraftSightingEvidence * DiveMultiplier * Share;
}

bool USkirmishPerceptionComponent::GetIsPartOfCountedStrike(const int32 Player, const FVector& Location,
	const double Now) const
{
	return M_StrikeMarkers.ContainsByPredicate([&](const FStrikeMarker& Marker)
	{
		return Marker.Player == Player && Now - Marker.Time <= M_Tuning.StrikeMergeSeconds
			&& FVector::DistSquared2D(Marker.Location, Location) <= FMath::Square(M_Tuning.StrikeMergeRadius);
	});
}

void USkirmishPerceptionComponent::ObserveArmy(const UGameUnitManager& UnitManager, const int32 Player,
	const uint8 HostileMask, const double Now)
{
	using namespace SkirmishPerceptionObservation;
	if (HostileMask == 0)
	{
		return;
	}
	TArray<FVisionCircle> Vision;
	const uint8 PlayerIndex = static_cast<uint8>(Player);
	for (const ASquadUnit* const Soldier : UnitManager.GetSquadUnitsOfPlayerView(PlayerIndex))
	{
		AddVision(Soldier, Vision);
	}
	for (const ATankMaster* const Tank : UnitManager.GetTanksOfPlayerView(PlayerIndex))
	{
		AddVision(Tank, Vision);
	}
	for (const ABuildingExpansion* const Building : UnitManager.GetPlayerBxps(PlayerIndex))
	{
		AddVision(Building, Vision);
	}
	const TArray<FVisionCircle> ReconVision = AddReconVision(Player, Vision);
	if (Vision.IsEmpty())
	{
		return;
	}
	for (auto It = M_KnownStructures.CreateIterator(); It; ++It)
	{
		if (not It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
	for (int32 Opponent = RTSPlayers::HumanPlayer; Opponent <= RTSPlayers::MaxPlayers; ++Opponent)
	{
		if (not FRTSPlayers::IsPlayerInMask(Opponent, HostileMask))
		{
			continue;
		}
		ObserveArmyOfPlayer(UnitManager, Opponent, Vision, Now);
		ObserveStructuresOfPlayer(UnitManager, Opponent, Vision, ReconVision);
		CountSeenThroughRecon(UnitManager, Opponent, ReconVision);
	}
}

TArray<TPair<FVector, double>> USkirmishPerceptionComponent::AddReconVision(
	const int32 Player, TArray<TPair<FVector, double>>& InOutVision) const
{
	using namespace SkirmishPerceptionObservation;
	TArray<FVisionCircle> ReconVision;
	UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return ReconVision;
	}
	// A recon flight leaves vision bubbles along its strip: they see for this AI like its own units do.
	for (TActorIterator<AGlobalAbilityVisionBubble> Bubble(World); Bubble; ++Bubble)
	{
		if (Bubble->GetOwningPlayer() == Player)
		{
			AddVision(*Bubble, ReconVision);
		}
	}
	InOutVision.Append(ReconVision);
	return ReconVision;
}

void USkirmishPerceptionComponent::ObserveStructuresOfPlayer(const UGameUnitManager& UnitManager,
	const int32 HostilePlayer, const TArray<TPair<FVector, double>>& Vision,
	const TArray<TPair<FVector, double>>& ReconVision)
{
	using namespace SkirmishPerceptionObservation;
	const uint8 HostileIndex = static_cast<uint8>(HostilePlayer);
	TArray<AActor*> Structures;
	for (ABuildingExpansion* const Building : UnitManager.GetPlayerBxps(HostileIndex))
	{
		Structures.Add(Building);
	}
	for (ATankMaster* const Tank : UnitManager.GetTanksOfPlayerView(HostileIndex))
	{
		if (IsValid(Tank) && Tank->IsA<ANomadicVehicle>())
		{
			Structures.Add(Tank);
		}
	}
	for (AActor* const Structure : Structures)
	{
		if (not IsValid(Structure) || not Structure->IsUnitAlive() || not IsInVision(Structure->GetActorLocation(), Vision))
		{
			continue;
		}
		const bool bIsNew = not M_KnownStructures.Contains(Structure);
		M_KnownStructures.Add(Structure, Structure->GetActorLocation());
		const bool bByRecon = IsInVision(Structure->GetActorLocation(), ReconVision);
		M_Counters.SeenThroughRecon += bByRecon ? 1 : 0;
		if (bIsNew)
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_PERCEPTION player=%d structure_seen=%s owner=%d known=%d recon=%d"),
			       GetController() ? GetController()->GetControlledPlayer() : INDEX_NONE, *Structure->GetName(),
			       HostilePlayer, M_KnownStructures.Num(), bByRecon ? 1 : 0);
		}
	}
}

void USkirmishPerceptionComponent::CountSeenThroughRecon(const UGameUnitManager& UnitManager, const int32 HostilePlayer,
	const TArray<TPair<FVector, double>>& ReconVision)
{
	using namespace SkirmishPerceptionObservation;
	if (ReconVision.IsEmpty())
	{
		return;
	}
	const uint8 HostileIndex = static_cast<uint8>(HostilePlayer);
	for (ATankMaster* const Tank : UnitManager.GetTanksOfPlayerView(HostileIndex))
	{
		const bool bSeen = IsValid(Tank) && not Tank->IsA<ANomadicVehicle>()
			&& IsInVision(Tank->GetActorLocation(), ReconVision);
		M_Counters.SeenThroughRecon += bSeen ? 1 : 0;
	}
	for (const ASquadUnit* const Soldier : UnitManager.GetSquadUnitsOfPlayerView(HostileIndex))
	{
		M_Counters.SeenThroughRecon += IsValid(Soldier) && IsInVision(Soldier->GetActorLocation(), ReconVision) ? 1 : 0;
	}
}

TArray<FVector> USkirmishPerceptionComponent::GetKnownHostileStructureLocations() const
{
	TArray<FVector> Locations;
	const ASkirmishEnemyController* const Controller = GetController();
	if (not IsValid(Controller))
	{
		return Locations;
	}
	for (const TPair<TWeakObjectPtr<AActor>, FVector>& Known : M_KnownStructures)
	{
		AActor* const Structure = Known.Key.Get();
		if (IsValid(Structure) && Structure->IsUnitAlive()
			&& FRTSPlayers::IsActorHostileToPlayer(Structure, Controller->GetControlledPlayer()))
		{
			Locations.Add(Known.Value);
		}
	}
	return Locations;
}

void USkirmishPerceptionComponent::ObserveArmyOfPlayer(const UGameUnitManager& UnitManager, const int32 HostilePlayer,
	const TArray<TPair<FVector, double>>& Vision, const double Now)
{
	using namespace SkirmishPerceptionObservation;
	const uint8 HostileIndex = static_cast<uint8>(HostilePlayer);
	float ArmourPoints = 0.f;
	int32 HeavyTanks = 0;
	int32 Artillery = 0;
	for (ATankMaster* const Tank : UnitManager.GetTanksOfPlayerView(HostileIndex))
	{
		if (not IsValid(Tank) || not Tank->IsUnitAlive() || Tank->IsA<ANomadicVehicle>()
			|| not IsValid(Tank->GetRTSComponent()) || not IsInVision(Tank->GetActorLocation(), Vision))
		{
			continue;
		}
		const ETankSubtype Subtype = Tank->GetRTSComponent()->GetSubtypeAsTankSubtype();
		if (IsArtilleryTank(Subtype))
		{
			++Artillery;
			continue;
		}
		bool bHeavy = false;
		ArmourPoints += GetArmourPoints(Subtype, M_Tuning, bHeavy);
		HeavyTanks += bHeavy ? 1 : 0;
	}
	// A squad counts once, however many of its soldiers are in view.
	TSet<const ASquadController*> SquadsInView;
	for (const ASquadUnit* const Soldier : UnitManager.GetSquadUnitsOfPlayerView(HostileIndex))
	{
		if (IsValid(Soldier) && Soldier->GetHasSquadController() && IsInVision(Soldier->GetActorLocation(), Vision))
		{
			SquadsInView.Add(Soldier->GetSquadControllerChecked());
		}
	}
	int32 InfantrySquads = 0;
	for (const ASquadController* const Squad : SquadsInView)
	{
		if (not IsValid(Squad) || not IsValid(Squad->GetRTSComponent()))
		{
			continue;
		}
		const bool bArtillery = IsArtillerySquad(Squad->GetRTSComponent()->GetSubtypeAsSquadSubtype());
		Artillery += bArtillery ? 1 : 0;
		InfantrySquads += bArtillery ? 0 : 1;
	}
	M_Record.ObserveStrength(HostilePlayer, ESkirmishPerceivedThreat::Armour, ArmourPoints, Now, M_Tuning);
	M_Record.ObserveStrength(HostilePlayer, ESkirmishPerceivedThreat::HeavyArmour, static_cast<float>(HeavyTanks), Now, M_Tuning);
	M_Record.ObserveStrength(HostilePlayer, ESkirmishPerceivedThreat::Infantry, static_cast<float>(InfantrySquads), Now, M_Tuning);
	M_Record.ObserveStrength(HostilePlayer, ESkirmishPerceivedThreat::Artillery, static_cast<float>(Artillery), Now, M_Tuning);
}

void USkirmishPerceptionComponent::ReviewTraining()
{
	const ESkirmishPerceivedNeed TrainedNeeds[] = {ESkirmishPerceivedNeed::AntiTank, ESkirmishPerceivedNeed::AntiInfantry};
	for (const ESkirmishPerceivedNeed Need : TrainedNeeds)
	{
		const int32 Level = GetNeedLevel(Need);
		if (Level > 0)
		{
			TopUpTrainingPressure(Need, Level);
		}
	}
}

void USkirmishPerceptionComponent::TopUpTrainingPressure(const ESkirmishPerceivedNeed Need, const int32 Level)
{
	const ASkirmishEnemyController* const Controller = GetController();
	// The Strike Division trains nothing through the strategic AI's pressure buckets.
	if (not IsValid(Controller) || Controller->GetIsStrikeDivision())
	{
		return;
	}
	UEnemyStrategicAIComponent* const Strategy = Controller->GetEnemyStrategicAIComponent();
	if (not IsValid(Strategy))
	{
		return;
	}
	const EAITrainingFocusSpecialty Specialty = Need == ESkirmishPerceivedNeed::AntiTank
		? EAITrainingFocusSpecialty::AntiTank
		: EAITrainingFocusSpecialty::AntiInfantry;
	FEnemyStrategicTrainingState& Training = Strategy->GetEditableEnemyTrainingState();
	// Topped up to a level, never added blindly: the bucket cannot grow past what the need asks for.
	const float Wanted = static_cast<float>(Level) * M_Tuning.TrainingPressurePerLevel;
	const float Missing = Wanted - Training.TrainingBuckets.SpecialtyBuckets.FindRef(Specialty);
	if (Missing <= 0.f)
	{
		return;
	}
	FEnemyStrategicTrainingPressureContribution Contribution;
	Contribution.SpecialtyPressure = Specialty;
	Contribution.PressureAmount = Missing;
	Contribution.SourceDebugName = TEXT("Skirmish perception");
	Training.AddTrainingPressureContribution(Contribution);
	const int32 TopUps = ++M_Counters.TrainingTopUps[static_cast<int32>(Need)];
	UE_LOG(LogTemp, Log, TEXT("RTS_SKIRMISH_PERCEPTION player=%d training=%s level=%d pressure_added=%.2f to=%.2f top_ups=%d"),
	       Controller->GetControlledPlayer(), SkirmishPerception::GetNeedName(Need), Level, Missing, Wanted, TopUps);
}

void USkirmishPerceptionComponent::LogNeedChanges(const double Now)
{
	const ASkirmishEnemyController* const Controller = GetController();
	if (not IsValid(Controller))
	{
		return;
	}
	for (int32 Index = 0; Index < static_cast<int32>(ESkirmishPerceivedNeed::Count); ++Index)
	{
		const ESkirmishPerceivedNeed Need = static_cast<ESkirmishPerceivedNeed>(Index);
		const int32 Level = M_Record.GetNeedLevel(Need, Now, M_Tuning);
		if (Level == M_LoggedNeedLevels[Index])
		{
			continue;
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_PERCEPTION player=%d need=%s level=%d->%d score=%.2f"),
		       Controller->GetControlledPlayer(), SkirmishPerception::GetNeedName(Need), M_LoggedNeedLevels[Index], Level,
		       M_Record.GetNeedScore(Need, Now, M_Tuning));
		M_LoggedNeedLevels[Index] = Level;
	}
}

void USkirmishPerceptionComponent::LogStatus(const double Now)
{
	const ASkirmishEnemyController* const Controller = GetController();
	if (not IsValid(Controller) || Now < M_NextStatusLogTime)
	{
		return;
	}
	M_NextStatusLogTime = Now + M_Tuning.StatusLogSeconds;
	constexpr float WorthLogging = 0.1f;
	float Highest = 0.f;
	FString Scores;
	for (int32 Index = 0; Index < static_cast<int32>(ESkirmishPerceivedThreat::Count); ++Index)
	{
		const ESkirmishPerceivedThreat Threat = static_cast<ESkirmishPerceivedThreat>(Index);
		const float Score = M_Record.GetThreatScore(Threat, Now, M_Tuning);
		Highest = FMath::Max(Highest, Score);
		Scores += FString::Printf(TEXT(" %s=%.2f"), SkirmishPerception::GetThreatName(Threat), Score);
	}
	if (Highest < WorthLogging)
	{
		return;
	}
	UE_LOG(LogTemp, Display,
	       TEXT("RTS_SKIRMISH_PERCEPTION player=%d status%s needs anti_air=%d anti_tank=%d anti_infantry=%d counter_artillery=%d "
		       "strikes=%d barrages=%d sightings=%d"),
	       Controller->GetControlledPlayer(), *Scores, M_Record.GetNeedLevel(ESkirmishPerceivedNeed::AntiAir, Now, M_Tuning),
	       M_Record.GetNeedLevel(ESkirmishPerceivedNeed::AntiTank, Now, M_Tuning),
	       M_Record.GetNeedLevel(ESkirmishPerceivedNeed::AntiInfantry, Now, M_Tuning),
	       M_Record.GetNeedLevel(ESkirmishPerceivedNeed::CounterArtillery, Now, M_Tuning), M_Counters.AirStrikeAbilities,
	       M_Counters.BarrageAbilities, M_Counters.AircraftSightings);
}
