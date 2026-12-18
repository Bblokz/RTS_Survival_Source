// -SkirmishTrenchMan phases of USkirmishDefenseLineTestSubsystem: once the AI's lines are dug, an attacker no trench
// spot reaches must get attack-moves and no trench order; an attacker in front of a dug line must get an AI squad
// into the trench, onto a trench gun first when that line has one.

#include "SkirmishDefenseLineTestSubsystem.h"

#if RTS_WITH_MAP_TESTS
// The enemy controller headers are not self-contained: these engine types must come first.
#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "EngineUtils.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/RTSTrenchModification.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishBaseDefenseComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishDefenseLineComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverCombatScoring.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorldSubsystem.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSEngagementStance/RTSAggroBehaviour.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

namespace SkirmishTrenchManFixture
{
	constexpr int32 SovietPlayer = 3;
	enum class EPhase : uint8
	{
		WaitForLines,
		WaitForGun,
		FarAttacker,
		Clearing,
		TrenchAttacker
	};
	const TCHAR* const DefenderClassPath = TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	const TCHAR* const AttackerClassPath = TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/Squad_Ger_Mauser.Squad_Ger_Mauser_C");
	// The AI places trench guns on finished lines on a cooldown: a line that has one tests the guns-first rule.
	constexpr double WaitForGunSeconds = 120.0;
	// Behind the base centre, away from the dug line: no trench spot faces it within rifle range.
	constexpr double FarAttackerBehindCentre = 2500.0;
	constexpr double FarDefenderAheadOfCentre = 1500.0;
	// The far case is judged this long after the alert at the latest; earlier once the defender got its order.
	constexpr double FarAttackerSeconds = 50.0;
	constexpr double FarAttackerMinimumSeconds = 12.0;
	// The trench attacker is put back this often when the AI's tanks run it over.
	constexpr int32 MaximumAttackerRespawns = 5;
	// After the far attacker died the alert clears (8 s) and its holders go back to the pool.
	constexpr double ClearingSeconds = 15.0;
	// In front of the dug line, well inside rifle range of its spots.
	// Far enough out that the attacker does not take cover in the AI's own trench, well inside rifle range of it.
	constexpr double TrenchAttackerBeyondLine = 2200.0;
	constexpr double TrenchDefenderBehindCentre = 1500.0;
	constexpr double TrenchAttackerSeconds = 160.0;
	constexpr float KillDamage = 1.0e7f;
	// A trench gun this close to a piece of a home line stands on that line.
	constexpr double GunOnLineDistance = 600.0;
	const FVector ProjectionExtent(3000, 3000, 3000);

	bool TryProjectSpot(UWorld& World, const FVector& Location, FVector& OutLocation)
	{
		const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		FNavLocation Projected;
		if (not IsValid(Navigation) || not Navigation->ProjectPointToNavigation(Location, Projected, ProjectionExtent))
		{
			return false;
		}
		OutLocation = Projected.Location;
		return true;
	}

	FVector GetTrenchCentre(const ARTSFieldTrench& Trench)
	{
		FVector Sum = FVector::ZeroVector;
		for (const FFieldTrenchPieceRuntime& Piece : Trench.GetPieces())
		{
			Sum += Piece.GroundTransform.GetLocation();
		}
		return Trench.GetPieces().IsEmpty() ? Trench.GetActorLocation() : Sum / static_cast<double>(Trench.GetPieces().Num());
	}

	bool GetIsOwnTrenchPoint(const URTSCoverFinderWorldSubsystem& CoverSubsystem, const FRTSCoverPoint& Point)
	{
		if (const ARTSTrenchModification* const Emplacement = Point.Emplacement.Get())
		{
			return Emplacement->GetOwningPlayerOfPosition() == SovietPlayer;
		}
		const ARTSFieldTrench* const Trench = Cast<ARTSFieldTrench>(CoverSubsystem.ResolveBlockingProvider(Point));
		return Point.CoverType == ERTSCoverType::TrenchStandUp && IsValid(Trench) && Trench->GetOwningPlayer() == SovietPlayer;
	}

	/** @return The defender's soldiers sitting in (or entering) the AI's own trench, and how many of them on a gun. */
	int32 CountSoldiersInOwnTrench(ASquadController& Squad, const URTSCoverFinderWorldSubsystem& CoverSubsystem,
		int32& OutOnGun)
	{
		int32 InTrench = 0;
		const TArray<ASquadUnit*> Soldiers = Squad.GetSquadUnitsChecked();
		for (const ASquadUnit* Soldier : Soldiers)
		{
			if (not IsValid(Soldier))
			{
				continue;
			}
			const FSquadUnitCoverRuntimeState& Cover = Soldier->GetCoverRuntimeState();
			if (not Cover.GetIsOccupyingCover() || not GetIsOwnTrenchPoint(CoverSubsystem, Cover.AssignedCoverPoint))
			{
				continue;
			}
			++InTrench;
			OutOnGun += Cover.AssignedCoverPoint.bIsEmplacementOperatorSlot ? 1 : 0;
		}
		return InTrench;
	}

	/** @return The squad's soldiers occupying exactly the points the defence sent them to. */
	int32 CountSoldiersOnAssignedPoints(ASquadController& Squad, const TArray<int64>& PointIds)
	{
		int32 OnAssigned = 0;
		const TArray<ASquadUnit*> Soldiers = Squad.GetSquadUnitsChecked();
		for (const ASquadUnit* Soldier : Soldiers)
		{
			if (not IsValid(Soldier))
			{
				continue;
			}
			const FSquadUnitCoverRuntimeState& Cover = Soldier->GetCoverRuntimeState();
			OnAssigned += Cover.GetIsOccupyingCover() && PointIds.Contains(Cover.AssignedCoverPoint.PointId) ? 1 : 0;
		}
		return OnAssigned;
	}

	/** @return The AI's trench gun slots that face the location within range; OutCrews gets the squads crewing them. */
	int32 CountGunsReaching(const URTSCoverFinderWorldSubsystem& CoverSubsystem, const FVector& Location, const float Range,
		int32& OutManned, TArray<ASquadController*>* OutCrews = nullptr)
	{
		const FRTSCombatCoverSettings Settings = CoverSubsystem.BuildCombatCoverSettings();
		int32 Guns = 0;
		for (const FRTSCoverPoint& Point : CoverSubsystem.FindCoverPointsInRadius(Location, Range))
		{
			const ARTSTrenchModification* const Gun = Point.Emplacement.Get();
			const bool bFacing = FMath::Abs(FRTSCombatCoverScoring::GetYawToLocationDegrees(Point, Location))
				<= Settings.ProtectedHalfAngleDegrees;
			if (not Point.bIsEmplacementOperatorSlot || not IsValid(Gun) || not bFacing
				|| Gun->GetOwningPlayerOfPosition() != SovietPlayer)
			{
				continue;
			}
			++Guns;
			OutManned += Gun->GetIsManned() ? 1 : 0;
			const ASquadUnit* const Crew = CoverSubsystem.GetCoverReservationOwner(Point.PointId);
			if (OutCrews != nullptr && IsValid(Crew))
			{
				OutCrews->AddUnique(Crew->GetSquadControllerChecked().Get());
			}
		}
		return Guns;
	}

	float GetLongestRange(ASquadController& Squad)
	{
		float Range = 0.f;
		const TArray<ASquadUnit*> Soldiers = Squad.GetSquadUnitsChecked();
		for (const ASquadUnit* Soldier : Soldiers)
		{
			const AInfantryWeaponMaster* const Weapon = IsValid(Soldier) ? Soldier->GetInfantryWeapon() : nullptr;
			Range = FMath::Max(Range, IsValid(Weapon) ? Weapon->GetMaxWeaponRange() : 0.f);
		}
		return Range;
	}
}

int32 USkirmishDefenseLineTestSubsystem::UpdateTrenchManning(const bool bLinesDone, FString& OutReason)
{
	using namespace SkirmishTrenchManFixture;
	const double GameTime = GetWorld()->GetTimeSeconds();
	const double PhaseSeconds = GameTime - M_Man.PhaseStartGameTime;
	SetSquadInvulnerable(M_Man.Attacker.Get(), true);
	SetSquadInvulnerable(M_Man.Defender.Get(), true);
	if (static_cast<EPhase>(M_Man.Phase) != EPhase::WaitForLines)
	{
		RemoveMapHostiles();
	}
	switch (static_cast<EPhase>(M_Man.Phase))
	{
	case EPhase::WaitForLines:
		if (bLinesDone)
		{
			StartManningPhase(static_cast<uint8>(EPhase::WaitForGun));
		}
		return 0;
	case EPhase::WaitForGun:
		if (TryPickTrenchForManning() || PhaseSeconds > WaitForGunSeconds)
		{
			SpawnFarAttacker();
		}
		return 0;
	case EPhase::FarAttacker:
		return CheckFarAttacker(OutReason);
	case EPhase::Clearing:
		if (PhaseSeconds > ClearingSeconds)
		{
			SpawnTrenchAttacker();
		}
		return 0;
	case EPhase::TrenchAttacker:
	default:
		return CheckTrenchManned(OutReason);
	}
}

void USkirmishDefenseLineTestSubsystem::StartManningPhase(const uint8 Phase)
{
	M_Man.Phase = Phase;
	M_Man.PhaseStartGameTime = GetWorld()->GetTimeSeconds();
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_TRENCHMAN phase=%d at_game_time=%.0f"), Phase, M_Man.PhaseStartGameTime);
}

bool USkirmishDefenseLineTestSubsystem::TryPickTrenchForManning()
{
	const ASkirmishEnemyController* const Controller = M_Controller.Get();
	const USkirmishDefenseLineComponent* const Lines = IsValid(Controller)
		? Controller->FindComponentByClass<USkirmishDefenseLineComponent>() : nullptr;
	if (not IsValid(Lines) || Lines->GetSites().IsEmpty())
	{
		return false;
	}
	const FSkirmishDefenseSite& Home = Lines->GetSites()[0];
	float LongestLength = -1.f;
	for (const FSkirmishDefenseLine& Line : Home.Lines)
	{
		ARTSFieldTrench* const Trench = Line.Trench.Get();
		if (not IsValid(Trench) || Trench->GetHasUnbuiltPieces())
		{
			continue;
		}
		// A line with a trench gun always wins: it is the only way to see the guns-first rule work.
		const float Score = Trench->GetPieces().Num() + (Trench->GetModificationCount() > 0 ? 1000.f : 0.f);
		if (Score <= LongestLength)
		{
			continue;
		}
		LongestLength = Score;
		M_Man.Trench = Trench;
		M_Man.bTrenchHadGun = Trench->GetModificationCount() > 0;
	}
	const ARTSFieldTrench* const Picked = M_Man.Trench.Get();
	if (not IsValid(Picked))
	{
		return false;
	}
	M_Man.BaseCentre = Home.Centre;
	M_Man.TrenchCentre = SkirmishTrenchManFixture::GetTrenchCentre(*Picked);
	M_Man.bTrenchHadGun = false;
	// The attacker stands in front of a trench gun on a home line when there is one, so the gun is in reach. The
	// AI also digs and arms lines at the map's own Soviet pits far away: those guns do not count.
	for (TActorIterator<ARTSTrenchModification> Gun(GetWorld()); Gun && not M_Man.bTrenchHadGun; ++Gun)
	{
		if (Gun->GetOwningPlayerOfPosition() != SkirmishTrenchManFixture::SovietPlayer)
		{
			continue;
		}
		for (const FSkirmishDefenseLine& Line : Home.Lines)
		{
			ARTSFieldTrench* const LineTrench = Line.Trench.Get();
			const bool bOnLine = IsValid(LineTrench) && LineTrench->GetPieces().ContainsByPredicate(
				[&Gun](const FFieldTrenchPieceRuntime& Piece)
				{
					return FVector::Dist2D(Piece.GroundTransform.GetLocation(), Gun->GetActorLocation())
						<= SkirmishTrenchManFixture::GunOnLineDistance;
				});
			if (bOnLine)
			{
				M_Man.Trench = LineTrench;
				M_Man.TrenchCentre = Gun->GetActorLocation();
				M_Man.bTrenchHadGun = true;
				break;
			}
		}
	}
	M_Man.Outward = (M_Man.TrenchCentre - Home.Centre).GetSafeNormal2D();
	return M_Man.bTrenchHadGun;
}

ASquadController* USkirmishDefenseLineTestSubsystem::SpawnSquad(const TCHAR* ClassPath, const FVector& Wanted,
	const FVector& Facing, const int32 Player)
{
	UClass* const SquadClass = LoadClass<ASquadController>(nullptr, ClassPath);
	FVector Ground = FVector::ZeroVector;
	if (not IsValid(SquadClass) || not SkirmishTrenchManFixture::TryProjectSpot(*GetWorld(), Wanted, Ground))
	{
		return nullptr;
	}
	constexpr double SpawnLift = 100.0;
	ASquadController* const Squad = Cast<ASquadController>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*GetWorld(), SquadClass, FTransform(Facing.Rotation(), Ground + FVector(0, 0, SpawnLift)), static_cast<uint8>(Player)));
	// At once: the base's pits kill a squad within the 4 game seconds before the next update.
	SetSquadInvulnerable(Squad, true);
	return Squad;
}

void USkirmishDefenseLineTestSubsystem::SetSquadInvulnerable(ASquadController* Squad, const bool bInvulnerable) const
{
	const FBoolProperty* const Invulnerable = FindFProperty<FBoolProperty>(UHealthComponent::StaticClass(), TEXT("bIsInvulnerable"));
	if (not IsValid(Squad) || not Invulnerable)
	{
		return;
	}
	const TArray<ASquadUnit*> Soldiers = Squad->GetSquadUnitsChecked();
	for (ASquadUnit* Soldier : Soldiers)
	{
		if (UHealthComponent* const Health = IsValid(Soldier) ? Soldier->FindComponentByClass<UHealthComponent>() : nullptr)
		{
			Invulnerable->SetPropertyValue_InContainer(Health, bInvulnerable);
		}
	}
}

void USkirmishDefenseLineTestSubsystem::KillSquad(ASquadController* Squad) const
{
	if (not IsValid(Squad))
	{
		return;
	}
	SetSquadInvulnerable(Squad, false);
	const TArray<ASquadUnit*> Soldiers = Squad->GetSquadUnitsChecked();
	for (ASquadUnit* Soldier : Soldiers)
	{
		if (not IsValid(Soldier))
		{
			continue;
		}
		FRTSBlastDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBlastDamageEvent(ERTSDamageType::Kinetic,
		                                                                          Soldier->GetActorLocation());
		AActor& SoldierActor = *Soldier;
		SoldierActor.TakeDamage(SkirmishTrenchManFixture::KillDamage, DamageEvent, nullptr,
		                        GetWorld()->GetFirstPlayerController());
	}
}

bool USkirmishDefenseLineTestSubsystem::GetHasTrenchSpotReaching(const FVector& Location, const bool bGunsOnly) const
{
	using namespace SkirmishTrenchManFixture;
	const URTSCoverFinderWorldSubsystem* const CoverSubsystem = GetWorld()->GetSubsystem<URTSCoverFinderWorldSubsystem>();
	ASquadController* const Defender = M_Man.Defender.Get();
	if (not IsValid(CoverSubsystem) || not IsValid(Defender))
	{
		return false;
	}
	const FRTSCombatCoverSettings Settings = CoverSubsystem->BuildCombatCoverSettings();
	for (const FRTSCoverPoint& Point : CoverSubsystem->FindCoverPointsInRadius(Location, GetLongestRange(*Defender)))
	{
		if ((not bGunsOnly || Point.bIsEmplacementOperatorSlot) && GetIsOwnTrenchPoint(*CoverSubsystem, Point)
			&& FMath::Abs(FRTSCombatCoverScoring::GetYawToLocationDegrees(Point, Location)) <= Settings.ProtectedHalfAngleDegrees)
		{
			return true;
		}
	}
	return false;
}

void USkirmishDefenseLineTestSubsystem::SpawnFarAttacker()
{
	using namespace SkirmishTrenchManFixture;
	TryPickTrenchForManning();
	const ASkirmishEnemyController* const Controller = M_Controller.Get();
	const USkirmishBaseDefenseComponent* const Defense = IsValid(Controller)
		? Controller->FindComponentByClass<USkirmishBaseDefenseComponent>() : nullptr;
	UEnemyDirectControlComponent* const DirectControl = IsValid(Controller) ? Controller->GetEnemyDirectControlComponent() : nullptr;
	if (IsValid(Defense))
	{
		M_Man.TrenchOrdersBefore = Defense->GetTrenchCounts().TrenchOrders;
		M_Man.FallbacksBefore = Defense->GetTrenchCounts().NoSpotFallbacks;
	}
	const FVector Behind = M_Man.BaseCentre - M_Man.Outward * FarAttackerBehindCentre;
	M_Man.AttackerSpot = Behind;
	M_Man.Attacker = SpawnSquad(AttackerClassPath, Behind, M_Man.Outward, RTSPlayers::HumanPlayer);
	M_Man.Defender = SpawnSquad(DefenderClassPath, M_Man.BaseCentre + M_Man.Outward * FarDefenderAheadOfCentre,
	                            -M_Man.Outward, SovietPlayer);
	if (M_Man.Attacker.IsValid())
	{
		// Stays where it was put: the defence must answer an attacker that no trench spot reaches.
		M_Man.Attacker->SetAggroStance(ERTSAggroBehaviour::Stance_HoldPosition);
	}
	if (M_Man.Defender.IsValid() && IsValid(DirectControl))
	{
		DirectControl->RegisterDirectControlUnit(M_Man.Defender.Get());
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_TRENCHMAN far attacker=%s at=%s defender=%s trench=%s gun=%d trench_at=%s"),
	       *GetNameSafe(M_Man.Attacker.Get()), *Behind.ToCompactString(), *GetNameSafe(M_Man.Defender.Get()),
	       *GetNameSafe(M_Man.Trench.Get()), M_Man.bTrenchHadGun ? 1 : 0, *M_Man.TrenchCentre.ToCompactString());
	StartManningPhase(static_cast<uint8>(EPhase::FarAttacker));
}

int32 USkirmishDefenseLineTestSubsystem::CheckFarAttacker(FString& OutReason)
{
	using namespace SkirmishTrenchManFixture;
	ASquadController* const Attacker = M_Man.Attacker.Get();
	ASquadController* const Defender = M_Man.Defender.Get();
	const ASkirmishEnemyController* const Controller = M_Controller.Get();
	const USkirmishBaseDefenseComponent* const Defense = IsValid(Controller)
		? Controller->FindComponentByClass<USkirmishBaseDefenseComponent>() : nullptr;
	if (not IsValid(Defender) || not IsValid(Defense))
	{
		OutReason = FString::Printf(TEXT("far_case_setup_failed defender=%d defense=%d"), IsValid(Defender) ? 1 : 0,
		                            IsValid(Defense) ? 1 : 0);
		return -1;
	}
	const double PhaseSeconds = GetWorld()->GetTimeSeconds() - M_Man.PhaseStartGameTime;
	const bool bDefended = Defense->GetWasOrderedToDefendSince(Defender, M_Man.PhaseStartGameTime);
	if (PhaseSeconds < FarAttackerMinimumSeconds || (not bDefended && PhaseSeconds < FarAttackerSeconds))
	{
		return 0;
	}
	const bool bSpotReaches = GetHasTrenchSpotReaching(M_Man.AttackerSpot, false);
	const int32 NewTrenchOrders = Defense->GetTrenchCounts().TrenchOrders - M_Man.TrenchOrdersBefore;
	const int32 NewFallbacks = Defense->GetTrenchCounts().NoSpotFallbacks - M_Man.FallbacksBefore;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_TRENCHMAN far spot_reaches=%d defender_ordered=%d new_trench_orders=%d "
	       "new_no_spot=%d alerts=%d defense_orders=%d range=%.0f"), bSpotReaches ? 1 : 0, bDefended ? 1 : 0, NewTrenchOrders,
	       NewFallbacks, Defense->GetAlertCount(), Defense->GetDefenseOrderCount(), GetLongestRange(*Defender));
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_TRENCHMAN far attacker_alive=%d"), IsValid(Attacker) ? 1 : 0);
	if (not bSpotReaches && (not bDefended || NewTrenchOrders > 0 || NewFallbacks == 0))
	{
		OutReason = FString::Printf(TEXT("far_attacker_not_attack_moved ordered=%d trench_orders=%d no_spot=%d"),
		                            bDefended ? 1 : 0, NewTrenchOrders, NewFallbacks);
		return -1;
	}
	if (bSpotReaches)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_TRENCHMAN far case not checked: a trench spot reaches the attacker"));
	}
	KillSquad(Attacker);
	// Not made invulnerable again by the next update.
	M_Man.Attacker.Reset();
	StartManningPhase(static_cast<uint8>(EPhase::Clearing));
	return 0;
}

void USkirmishDefenseLineTestSubsystem::SpawnTrenchAttacker()
{
	using namespace SkirmishTrenchManFixture;
	const ASkirmishEnemyController* const Controller = M_Controller.Get();
	const USkirmishBaseDefenseComponent* const Defense = IsValid(Controller)
		? Controller->FindComponentByClass<USkirmishBaseDefenseComponent>() : nullptr;
	UEnemyDirectControlComponent* const DirectControl = IsValid(Controller) ? Controller->GetEnemyDirectControlComponent() : nullptr;
	if (IsValid(Defense))
	{
		M_Man.TrenchOrdersBefore = Defense->GetTrenchCounts().TrenchOrders;
		M_Man.GunSpotsBefore = Defense->GetTrenchCounts().EmplacementSpotsAssigned;
	}
	const FVector InFront = M_Man.TrenchCentre + M_Man.Outward * TrenchAttackerBeyondLine;
	M_Man.AttackerSpot = InFront;
	M_Man.Defender = SpawnSquad(DefenderClassPath, M_Man.BaseCentre - M_Man.Outward * TrenchDefenderBehindCentre,
	                            M_Man.Outward, SovietPlayer);
	const int32 FreedGuns = FreeGunsReachingAttacker();
	M_Man.Attacker = SpawnSquad(AttackerClassPath, InFront, -M_Man.Outward, RTSPlayers::HumanPlayer);
	if (M_Man.Attacker.IsValid())
	{
		M_Man.Attacker->SetAggroStance(ERTSAggroBehaviour::Stance_HoldPosition);
	}
	if (M_Man.Defender.IsValid() && IsValid(DirectControl))
	{
		DirectControl->RegisterDirectControlUnit(M_Man.Defender.Get());
	}
	FString SoldierNames;
	if (M_Man.Defender.IsValid())
	{
		const TArray<ASquadUnit*> Soldiers = M_Man.Defender->GetSquadUnitsChecked();
		for (const ASquadUnit* Soldier : Soldiers)
		{
			SoldierNames += TEXT(" ") + GetNameSafe(Soldier);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_TRENCHMAN trench defender soldiers:%s"), *SoldierNames);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_TRENCHMAN trench attacker=%s at=%s defender=%s freed_gun_crews=%d"),
	       *GetNameSafe(M_Man.Attacker.Get()), *InFront.ToCompactString(), *GetNameSafe(M_Man.Defender.Get()), FreedGuns);
	StartManningPhase(static_cast<uint8>(EPhase::TrenchAttacker));
}

int32 USkirmishDefenseLineTestSubsystem::CheckTrenchManned(FString& OutReason)
{
	using namespace SkirmishTrenchManFixture;
	// The defender must still sit in the trench this long after it got there: the defence must not pull it out.
	constexpr double HoldCheckSeconds = 30.0;
	ASquadController* const Defender = M_Man.Defender.Get();
	const ASkirmishEnemyController* const Controller = M_Controller.Get();
	const USkirmishBaseDefenseComponent* const Defense = IsValid(Controller)
		? Controller->FindComponentByClass<USkirmishBaseDefenseComponent>() : nullptr;
	const URTSCoverFinderWorldSubsystem* const CoverSubsystem = GetWorld()->GetSubsystem<URTSCoverFinderWorldSubsystem>();
	if (not M_Man.Attacker.IsValid() && M_Man.AttackerRespawns < MaximumAttackerRespawns)
	{
		++M_Man.AttackerRespawns;
		M_Man.Attacker = SpawnSquad(AttackerClassPath, M_Man.AttackerSpot, -M_Man.Outward, RTSPlayers::HumanPlayer);
		if (M_Man.Attacker.IsValid())
		{
			M_Man.Attacker->SetAggroStance(ERTSAggroBehaviour::Stance_HoldPosition);
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_TRENCHMAN trench attacker run over, respawn %d"), M_Man.AttackerRespawns);
	}
	if (not M_Man.Attacker.IsValid() || not IsValid(Defender) || not IsValid(Defense) || not IsValid(CoverSubsystem))
	{
		OutReason = FString::Printf(TEXT("trench_case_setup_failed attacker=%d defender=%d"), M_Man.Attacker.IsValid() ? 1 : 0,
		                            IsValid(Defender) ? 1 : 0);
		return -1;
	}
	int32 OnGun = 0;
	const int32 InTrench = CountSoldiersInOwnTrench(*Defender, *CoverSubsystem, OnGun);
	// Only the soldiers on the very points the defence sent them to count: automatic cover alone fills a trench too.
	const TArray<int64> AssignedPoints = Defense->GetTrenchHolderPointIds(Defender);
	const int32 OnAssigned = CountSoldiersOnAssignedPoints(*Defender, AssignedPoints);
	int32 MannedGuns = 0;
	const int32 ReachingGuns = CountGunsReaching(*CoverSubsystem, M_Man.AttackerSpot, GetLongestRange(*Defender), MannedGuns);
	const int32 NewTrenchOrders = Defense->GetTrenchCounts().TrenchOrders - M_Man.TrenchOrdersBefore;
	const int32 NewGunSpots = Defense->GetTrenchCounts().EmplacementSpotsAssigned - M_Man.GunSpotsBefore;
	const double GameTime = GetWorld()->GetTimeSeconds();
	const bool bIsHolder = Defense->GetIsTrenchHolder(Defender);
	M_Man.bDefenderWasHolder |= bIsHolder;
	// A gun that faces the attacker within reach must be crewed: the defence sends a squad onto it when it is free
	// (gun_spots), and idle soldiers often take it by themselves first.
	const bool bManned = OnAssigned > 0 && bIsHolder && NewTrenchOrders > 0 && (ReachingGuns == 0 || MannedGuns > 0);
	// A line every 10 game seconds shows which condition holds the scenario up.
	constexpr double StatusLogSeconds = 10.0;
	if (GameTime - M_Man.LastStatusLogGameTime >= StatusLogSeconds)
	{
		M_Man.LastStatusLogGameTime = GameTime;
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_TRENCHMAN status t=%.0f on_assigned=%d/%d in_trench=%d holder=%d "
		       "reaching_guns=%d manned=%d orders=%d"), GameTime - M_Man.PhaseStartGameTime, OnAssigned, AssignedPoints.Num(),
		       InTrench, bIsHolder ? 1 : 0, ReachingGuns, MannedGuns, NewTrenchOrders);
	}
	if (not bManned)
	{
		// Held means held without a break: the 30 s start again when the defender leaves its spots.
		M_Man.FirstMannedGameTime = -1.0;
	}
	else if (M_Man.FirstMannedGameTime < 0.0)
	{
		M_Man.FirstMannedGameTime = GameTime;
	}
	const bool bHeld = bManned && GameTime - M_Man.FirstMannedGameTime >= HoldCheckSeconds;
	const bool bTimedOut = GameTime - M_Man.PhaseStartGameTime > TrenchAttackerSeconds;
	if (not bHeld && not bTimedOut)
	{
		return 0;
	}
	OutReason = FString::Printf(TEXT("%s on_assigned=%d/%d in_trench=%d on_gun=%d holder=%d was_holder=%d "
	                                 "reaching_guns=%d manned=%d had_gun=%d trench_orders=%d gun_spots=%d holders=%d "
	                                 "releases=%d respawns=%d"),
	                            bHeld ? TEXT("trench_manned_and_held") : TEXT("trench_not_manned"), OnAssigned,
	                            AssignedPoints.Num(), InTrench, OnGun, bIsHolder ? 1 : 0, M_Man.bDefenderWasHolder ? 1 : 0,
	                            ReachingGuns, MannedGuns, M_Man.bTrenchHadGun ? 1 : 0, NewTrenchOrders, NewGunSpots,
	                            Defense->GetTrenchHolderCount(), Defense->GetTrenchCounts().Releases, M_Man.AttackerRespawns);
	return bHeld ? 1 : -1;
}
void USkirmishDefenseLineTestSubsystem::RemoveMapHostiles()
{
	using namespace SkirmishTrenchManFixture;
	int32 Removed = 0;
	for (TActorIterator<ASquadController> Squad(GetWorld()); Squad; ++Squad)
	{
		if (*Squad == M_Man.Attacker.Get() || FRTSPlayers::GetOwningPlayerOfActor(*Squad) != RTSPlayers::HumanPlayer
			|| not RTSFunctionLibrary::RTSIsValid(*Squad))
		{
			continue;
		}
		KillSquad(*Squad);
		++Removed;
	}
	Removed += KillCombatVehiclesOf(RTSPlayers::HumanPlayer);
	if (Removed > 0)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_TRENCHMAN removed %d map-placed human units"), Removed);
	}
	if (static_cast<EPhase>(M_Man.Phase) != EPhase::TrenchAttacker)
	{
		return;
	}
	// The AI's tanks attack-move through its own trench at the attacker: idle infantry steps aside for a vehicle
	// (RTSOverlapEvasionComponent), which pulls the holders out of the trench, and the tanks run the attacker over.
	// This scenario judges the infantry alone.
	const int32 RemovedTanks = KillCombatVehiclesOf(SovietPlayer);
	if (RemovedTanks > 0)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_TRENCHMAN removed %d AI combat vehicles"), RemovedTanks);
	}
}

int32 USkirmishDefenseLineTestSubsystem::KillCombatVehiclesOf(const int32 Player) const
{
	int32 Killed = 0;
	for (TActorIterator<ATankMaster> Tank(GetWorld()); Tank; ++Tank)
	{
		if (Tank->IsA<ANomadicVehicle>() || FRTSPlayers::GetOwningPlayerOfActor(*Tank) != Player
			|| not RTSFunctionLibrary::RTSIsValid(*Tank))
		{
			continue;
		}
		FRTSBlastDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBlastDamageEvent(ERTSDamageType::Kinetic,
		                                                                          Tank->GetActorLocation());
		AActor& TankActor = **Tank;
		TankActor.TakeDamage(SkirmishTrenchManFixture::KillDamage, DamageEvent, nullptr,
		                     GetWorld()->GetFirstPlayerController());
		++Killed;
	}
	return Killed;
}

int32 USkirmishDefenseLineTestSubsystem::FreeGunsReachingAttacker() const
{
	using namespace SkirmishTrenchManFixture;
	const URTSCoverFinderWorldSubsystem* const CoverSubsystem = GetWorld()->GetSubsystem<URTSCoverFinderWorldSubsystem>();
	ASquadController* const Defender = M_Man.Defender.Get();
	if (not IsValid(CoverSubsystem) || not IsValid(Defender))
	{
		return 0;
	}
	// Idle soldiers crew the guns by themselves; killing those crews lets the test see the defence send a squad there.
	int32 Manned = 0;
	TArray<ASquadController*> Crews;
	CountGunsReaching(*CoverSubsystem, M_Man.AttackerSpot, GetLongestRange(*Defender), Manned, &Crews);
	for (ASquadController* Crew : Crews)
	{
		if (Crew != Defender)
		{
			KillSquad(Crew);
		}
	}
	return Crews.Num();
}
#endif
