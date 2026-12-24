// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TrenchShellProtectionTestSubsystem.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Behaviours/Derived/Suppression/BehSquadKnockedDown.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/Tests/TrenchPositionTestHelpers.h"
#include "RTS_Survival/Buildings/FieldTrench/ShellProtection/FieldTrenchEarthBank.h"
#include "RTS_Survival/Buildings/FieldTrench/ShellProtection/FieldTrenchShellProtectionSettings.h"
#include "RTS_Survival/Buildings/FieldTrench/ShellProtection/TrenchBlastShield.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorldSubsystem.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/AOE/FRTS_AOE.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/Projectile/Projectile.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/SmallArmsProjectileManager.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponShellType/WeaponShellType.h"
#include "StaticMeshResources.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSTrenchShellTest, Log, All);

namespace TrenchShellProtectionTestPrivate
{
	const TCHAR* const TestSwitch = TEXT("TrenchShellProtectionTest");
	const TCHAR* const MapTestSwitch = TEXT("TrenchShellProtectionMapTest");
	const TCHAR* const SquadClassPath = TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	// The flat field the HE shell knockdown test uses on RTS_ToCopySmall.
	const FVector ArenaLocation(16796.f, -15808.f, 0.f);
	const FName BankSlotName(TEXT("FieldTrench_Bank"));
	constexpr uint8 HostileShooter = 2;
	constexpr int32 StraightCount = 3;
	constexpr float TrenchLengthCm = StraightCount * 500.f;

	constexpr double HudBuildSeconds = 5.0;
	constexpr float SquadTimeoutSeconds = 40.f;
	constexpr float CoverTimeoutSeconds = 90.f;
	constexpr float SquadSettleSeconds = 3.f;
	constexpr float OrderIntervalSeconds = 4.f;
	constexpr float ShellFlightSeconds = 1.5f;

	constexpr float OwnedTrenchAsideCm = 4000.f;
	constexpr float RecoverMarginSeconds = 1.f;
	constexpr float SurveyAgreeingShare = 0.95f;

	bool GetIsMapTest()
	{
		return FParse::Param(FCommandLine::Get(), MapTestSwitch);
	}

	constexpr int32 ShellCalibreMm = 105;
	constexpr float ShellSplashDamage = 120.f;
	constexpr float ShellSplashRadiusCm = 500.f;
	constexpr int32 ShellParticles = 20;
	constexpr float ShellSpeed = 6000.f;
	constexpr float ShellStartCm = 3000.f;
	// Below the German crest, so a level flight ends on the slope of the bank.
	constexpr float ShellHeightCm = 60.f;
	constexpr float LossToleranceShare = 0.05f;

	// Vertices this flat and this high belong to the top of the bank, not to its caps and skirts.
	constexpr float BankTopNormalZ = 0.6f;
	constexpr float BankTopLowestCm = 5.f;
	constexpr float BankAboveCrestCm = 0.5f;
	constexpr float BankHeightToleranceCm = 4.f;
	constexpr double BankSidewaysToleranceCm = 0.5;
	// A bend is computed as straight chords, which moves its bank up to this far sideways. The edge at the channel stays
	// inside the bags.
	constexpr double BankSidewaysToleranceOfBendCm = 10.0;
	constexpr int32 BankSideCount = 16;
	constexpr float BankAgreeingShare = 0.95f;
	// The mesh of a 45 degree junction eases into the next pieces' profile near its ports; that is not computed.
	constexpr float BankAgreeingShareOfYJunction = 0.85f;
}

bool UTrenchShellProtectionTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() &&
		(FParse::Param(FCommandLine::Get(), TrenchShellProtectionTestPrivate::TestSwitch) ||
			TrenchShellProtectionTestPrivate::GetIsMapTest());
}

TStatId UTrenchShellProtectionTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTrenchShellProtectionTestSubsystem, STATGROUP_Tickables);
}

void UTrenchShellProtectionTestSubsystem::Tick(const float DeltaTime)
{
	using namespace TrenchShellProtectionTestPrivate;
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay() || M_Step == ETrenchShellProtectionTestStep::Done)
	{
		return;
	}
	const double RealSeconds = FPlatformTime::Seconds();
	M_StartRealSeconds = M_StartRealSeconds < 0.0 ? RealSeconds : M_StartRealSeconds;
	if (RealSeconds - M_StartRealSeconds < HudBuildSeconds)
	{
		return;
	}
	TrenchPositionTestHelpers::StartGameIfWaiting(*World);
	TickStep(GetGameSeconds() - M_StepStartSeconds);
}

void UTrenchShellProtectionTestSubsystem::TickStep(const float SecondsInStep)
{
	using namespace TrenchShellProtectionTestPrivate;
	switch (M_Step)
	{
	case ETrenchShellProtectionTestStep::StartGame:
		SetUp();
		return;
	case ETrenchShellProtectionTestStep::WaitSquad:
		if (SecondsInStep > SquadSettleSeconds && M_Squad.IsValid() && M_Squad->GetIsSquadFullyLoadedAndInitialized())
		{
			EnterStep(GetIsMapTest()
				          ? ETrenchShellProtectionTestStep::SurveyMap
				          : ETrenchShellProtectionTestStep::WaitCover);
		}
		else if (SecondsInStep > SquadTimeoutSeconds)
		{
			Finish(TEXT("squad_not_loaded"));
		}
		return;
	case ETrenchShellProtectionTestStep::WaitCover:
		M_Target = GetIsWholeSquadInTrench() ? FindTarget() : nullptr;
		if (M_Target.IsValid())
		{
			LogSoldiers(TEXT("in_trench"));
			CheckShield(*M_Target);
			CheckBankEntry(*M_Target);
			CheckOwnedBank();
			FireShell(true);
			EnterStep(ETrenchShellProtectionTestStep::WaitShieldedShell);
		}
		else if (SecondsInStep > CoverTimeoutSeconds)
		{
			LogSoldiers(TEXT("timeout"));
			Finish(TEXT("squad_did_not_man_the_trench"));
		}
		else
		{
			OrderSquadIntoTrench();
		}
		return;
	case ETrenchShellProtectionTestStep::WaitShieldedShell:
		if (SecondsInStep > ShellFlightSeconds)
		{
			OnShieldedShellLanded();
		}
		return;
	case ETrenchShellProtectionTestStep::WaitOpenShell:
		if (SecondsInStep > ShellFlightSeconds)
		{
			OnOpenShellLanded();
		}
		return;
	case ETrenchShellProtectionTestStep::WaitUnprotectedSplash:
		if (SecondsInStep > ShellFlightSeconds)
		{
			OnUnprotectedSplash();
		}
		return;
	case ETrenchShellProtectionTestStep::WaitRecovered:
		if (SecondsInStep > UBehSquadKnockedDown::GetKnockedDownSeconds() +
			UBehSquadKnockedDown::GetRecoveryWindowSeconds() + RecoverMarginSeconds)
		{
			Check(not GetIsSquadSuppressed(), TEXT("squad_up_again"), TEXT(""));
			PutSquadmateInTheOpen();
			FireShell(true);
			EnterStep(ETrenchShellProtectionTestStep::WaitSquadmateShell);
		}
		return;
	case ETrenchShellProtectionTestStep::WaitSquadmateShell:
		if (SecondsInStep > ShellFlightSeconds)
		{
			LogSoldiers(TEXT("after_squadmate_shell"));
			Check(GetIsSquadSuppressed(), TEXT("squadmate_in_the_open_suppresses_squad"), TEXT(""));
			Finish(TEXT("done"));
		}
		return;
	case ETrenchShellProtectionTestStep::SurveyMap:
		SurveyMapTrenches();
		return;
	default:
		return;
	}
}

void UTrenchShellProtectionTestSubsystem::SetUp()
{
	using namespace TrenchShellProtectionTestPrivate;
	if (GetIsMapTest())
	{
		if (TrySetUpSurvey())
		{
			EnterStep(ETrenchShellProtectionTestStep::WaitSquad);
		}
		return;
	}
	CheckBankShapes();
	FRTSPlayers::ResetToFreeForAll();
	UClass* const SquadClass = LoadClass<AActor>(nullptr, SquadClassPath);
	if (not IsValid(SquadClass) || not TrySpawnTrench())
	{
		Finish(TEXT("set_up_failed"));
		return;
	}
	constexpr float SquadBesideTrenchCm = 700.f;
	constexpr float SpawnLiftCm = 150.f;
	const FVector SquadLocation = M_Arena + FVector(TrenchLengthCm * 0.5f, SquadBesideTrenchCm, SpawnLiftCm);
	M_Squad = Cast<ASquadController>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*GetWorld(), SquadClass, FTransform(SquadLocation), RTSPlayers::HumanPlayer));
	EnterStep(ETrenchShellProtectionTestStep::WaitSquad);
}

bool UTrenchShellProtectionTestSubsystem::TrySpawnTrench()
{
	using namespace TrenchShellProtectionTestPrivate;
	if (not TrenchPositionTestHelpers::TryProjectToNavigation(*GetWorld(), ArenaLocation, M_Arena))
	{
		return false;
	}
	FHitResult Ground;
	constexpr float TraceHalfHeightCm = 2000.f;
	const FVector Up(0.f, 0.f, TraceHalfHeightCm);
	if (GetWorld()->LineTraceSingleByChannel(Ground, M_Arena + Up, M_Arena - Up, COLLISION_TRACE_LANDSCAPE))
	{
		M_Arena.Z = Ground.ImpactPoint.Z;
	}
	ARTSFieldTrench* const Trench = GetWorld()->SpawnActor<ARTSFieldTrench>(
		ARTSFieldTrench::StaticClass(), FTransform(M_Arena));
	if (not IsValid(Trench))
	{
		return false;
	}
	for (const FFieldTrenchPiecePlacement& Piece :
	     TrenchPositionTestHelpers::MakeStraightTrench(M_Arena, 0.f, StraightCount))
	{
		Trench->AddBuiltPiece(Piece);
	}
	M_Trench = Trench;
	// The dig ends long before the squad has manned the other trench.
	M_OwnedTrench = TrenchPositionTestHelpers::SpawnStraightTrench(
		*GetWorld(), M_Arena + FVector(OwnedTrenchAsideCm, 0.f, 0.f), 0.f, StraightCount, RTSPlayers::HumanPlayer,
		TrenchPositionTestHelpers::FastDigSecondsPerMetre);
	return true;
}

void UTrenchShellProtectionTestSubsystem::CheckOwnedBank()
{
	using namespace TrenchShellProtectionTestPrivate;
	constexpr uint8 AllyPlayer = 3;
	FRTSPlayers::SetPlayerTeam(AllyPlayer, RTSPlayers::HumanPlayer);
	Check(TrenchPositionTestHelpers::GetIsFullyDug(M_OwnedTrench.Get()), TEXT("owned_trench_dug"), TEXT(""));
	const FVector End = M_Arena + FVector(OwnedTrenchAsideCm + TrenchLengthCm * 0.5f, 0.f, ShellHeightCm);
	const FVector Start = End + FVector(0.f, ShellStartCm, 0.f);
	const auto GetIsStoppedFor = [&](const int32 Shooter)
	{
		FFieldTrenchBankHit Hit;
		return FieldTrenchEarthBank::TryFindShellEntry(*GetWorld(), Start, End, Shooter, Hit) &&
			Hit.Trench == M_OwnedTrench;
	};
	Check(GetIsStoppedFor(HostileShooter), TEXT("owned_bank_stops_hostile_shell"), TEXT("player 2"));
	Check(not GetIsStoppedFor(RTSPlayers::HumanPlayer), TEXT("owned_bank_passes_own_shell"), TEXT("player 1"));
	Check(not GetIsStoppedFor(AllyPlayer), TEXT("owned_bank_passes_allied_shell"), TEXT("player 3"));

	// Along the trench inside the slope, from one piece into the next: the bank goes on, so nothing is entered.
	const FVector InSlope(0.f, 250.f, -40.f);
	FFieldTrenchBankHit Hit;
	Check(not FieldTrenchEarthBank::TryFindShellEntry(
		      *GetWorld(), End + InSlope, End + InSlope + FVector(500.f, 0.f, 0.f), HostileShooter, Hit),
	      TEXT("bank_not_entered_at_seam"), Hit.Location.ToCompactString());
}

void UTrenchShellProtectionTestSubsystem::PutSquadmateInTheOpen()
{
	// Beside the line of flight, or the shell would hit him.
	constexpr float BesideBurstCm = 100.f;
	for (ASquadUnit* const Soldier : M_Squad->GetSquadUnitsChecked())
	{
		if (not IsValid(Soldier) || Soldier == M_Target.Get())
		{
			continue;
		}
		const float AwayFromTrench = FMath::Sign(M_BurstLocation.Y - M_Arena.Y);
		FVector Spot = M_BurstLocation + FVector(BesideBurstCm, AwayFromTrench * BesideBurstCm, 0.f);
		Spot.Z = M_Arena.Z + Soldier->GetSimpleCollisionHalfHeight() + 5.f;
		(void)Soldier->SetCoverState(ESquadUnitCoverState::None);
		Soldier->SetActorLocation(Spot, false, nullptr, ETeleportType::TeleportPhysics);
		Soldier->GetHealthComponent()->SetCurrentHealth(Soldier->GetHealthComponent()->GetMaxHealth());
		return;
	}
}

bool UTrenchShellProtectionTestSubsystem::TrySetUpSurvey()
{
	using namespace TrenchShellProtectionTestPrivate;
	const URTSCoverFinderWorldSubsystem* const CoverFinder = GetWorld()->GetSubsystem<URTSCoverFinderWorldSubsystem>();
	if (not IsValid(CoverFinder) || not CoverFinder->GetHasCompletedFullScan())
	{
		return false;
	}
	const FRTSCoverPoint* const FirstPoint = CoverFinder->GetCoverPointsView().FindByPredicate(
		[](const FRTSCoverPoint& Point) { return Point.CoverType == ERTSCoverType::TrenchStandUp; });
	UClass* const SquadClass = LoadClass<AActor>(nullptr, SquadClassPath);
	if (FirstPoint == nullptr || not IsValid(SquadClass))
	{
		Finish(TEXT("no_trench_spots_on_this_map"));
		return false;
	}
	constexpr float SpawnLiftCm = 150.f;
	M_Squad = Cast<ASquadController>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*GetWorld(), SquadClass, FTransform(FirstPoint->Location + FVector(0.f, 0.f, SpawnLiftCm)),
		RTSPlayers::HumanPlayer));
	return true;
}

void UTrenchShellProtectionTestSubsystem::SurveyMapTrenches()
{
	using namespace TrenchShellProtectionTestPrivate;
	struct FCounts
	{
		int32 Spots = 0;
		int32 InFront = 0;
		int32 Behind = 0;
		int32 AtFeet = 0;
		int32 Overhead = 0;
		FVector Example = FVector::ZeroVector;
	};
	const URTSCoverFinderWorldSubsystem* const CoverFinder = GetWorld()->GetSubsystem<URTSCoverFinderWorldSubsystem>();
	ASquadUnit* Soldier = nullptr;
	for (ASquadUnit* const Candidate : M_Squad->GetSquadUnitsChecked())
	{
		Soldier = IsValid(Candidate) ? Candidate : Soldier;
	}
	if (not IsValid(CoverFinder) || not IsValid(Soldier))
	{
		Finish(TEXT("no_soldier"));
		return;
	}
	TMap<FString, FCounts> CountsByClass;
	const TArray<FRTSCoverPoint> Points = CoverFinder->GetCoverPointsView();
	for (const FRTSCoverPoint& Point : Points)
	{
		const AActor* const Provider = CoverFinder->ResolveBlockingProvider(Point);
		if (Point.CoverType != ERTSCoverType::TrenchStandUp || (IsValid(Provider) && Provider->IsA<ARTSFieldTrench>()))
		{
			continue;
		}
		const FVector Feet = Point.GetHoldLocation();
		const FVector Wall = -Point.CoverNormal.GetSafeNormal2D();
		(void)Soldier->SetCoverAssignment(Point, ESquadUnitCoverUseReason::AfterMoveCommand);
		(void)Soldier->SetCoverState(ESquadUnitCoverState::Protected);
		Soldier->SetActorLocation(Feet + FVector(0.f, 0.f, Soldier->GetSimpleCollisionHalfHeight()), false, nullptr,
		                          ETeleportType::TeleportPhysics);
		FCounts& Counts = CountsByClass.FindOrAdd(IsValid(Provider) ? Provider->GetClass()->GetName() : TEXT("no_provider"));
		++Counts.Spots;
		Counts.InFront += FTrenchBlastShield::GetIsShielded(*Soldier, Feet + Wall * 250.f + FVector(0.f, 0.f, 20.f));
		Counts.Behind += FTrenchBlastShield::GetIsShielded(*Soldier, Feet - Wall * 350.f + FVector(0.f, 0.f, 20.f));
		const bool bAtFeet = FTrenchBlastShield::GetIsShielded(*Soldier, Feet - Wall * 40.f + FVector(0.f, 0.f, 5.f));
		Counts.AtFeet += bAtFeet;
		Counts.Overhead += FTrenchBlastShield::GetIsShielded(*Soldier, Feet + FVector(0.f, 0.f, 350.f));
		Counts.Example = Feet;
	}
	for (const TPair<FString, FCounts>& Pair : CountsByClass)
	{
		const FCounts& Counts = Pair.Value;
		Check(Counts.InFront >= Counts.Spots * SurveyAgreeingShare &&
		      Counts.AtFeet <= Counts.Spots * (1.f - SurveyAgreeingShare) &&
		      Counts.Overhead <= Counts.Spots * (1.f - SurveyAgreeingShare), TEXT("map_trench_") + Pair.Key,
		      FString::Printf(TEXT("spots=%d shielded_from: front=%d behind=%d at_feet=%d overhead=%d example=%s"),
		                      Counts.Spots, Counts.InFront, Counts.Behind, Counts.AtFeet, Counts.Overhead,
		                      *Counts.Example.ToCompactString()));
	}
	int32 KitTrenches = 0;
	int32 KitPieces = 0;
	for (TActorIterator<ARTSFieldTrench> Trench(GetWorld()); Trench; ++Trench)
	{
		++KitTrenches;
		KitPieces += Trench->GetPieces().Num();
	}
	const double StartSeconds = FPlatformTime::Seconds();
	constexpr int32 TimedCalls = 1000;
	FFieldTrenchBankHit Hit;
	for (int32 Call = 0; Call < TimedCalls; ++Call)
	{
		(void)FieldTrenchEarthBank::TryFindShellEntry(*GetWorld(), Points[0].Location + FVector(0.f, 0.f, 500.f),
		                                              Points[0].Location + FVector(300.f, 0.f, 450.f), HostileShooter, Hit);
	}
	UE_LOG(LogRTSTrenchShellTest, Display,
	       TEXT("RTS_TRENCH_SHELL_TEST kit_trenches=%d kit_pieces=%d bank_check_us=%.2f"), KitTrenches, KitPieces,
	       (FPlatformTime::Seconds() - StartSeconds) * 1000000.0 / TimedCalls);
	Finish(TEXT("done"));
}

void UTrenchShellProtectionTestSubsystem::OrderSquadIntoTrench()
{
	using namespace TrenchShellProtectionTestPrivate;
	const URTSCoverFinderWorldSubsystem* const CoverFinder = GetWorld()->GetSubsystem<URTSCoverFinderWorldSubsystem>();
	if (not IsValid(CoverFinder) || not M_Squad.IsValid() || GetGameSeconds() < M_NextOrderSeconds)
	{
		return;
	}
	M_NextOrderSeconds = GetGameSeconds() + OrderIntervalSeconds;
	TArray<int64> PointIds;
	for (const FRTSCoverPoint& Point : CoverFinder->GetCoverPointsView())
	{
		if (Point.CoverType == ERTSCoverType::TrenchStandUp && FMath::Abs(Point.CoverNormal.Y) > 0.9 &&
			CoverFinder->ResolveBlockingProvider(Point) == M_Trench.Get())
		{
			PointIds.Add(Point.PointId);
		}
	}
	for (ASquadUnit* const Soldier : M_Squad->GetSquadUnitsChecked())
	{
		if (not IsValid(Soldier) || Soldier->GetCoverRuntimeState().GetHasAssignment())
		{
			continue;
		}
		PointIds.RemoveAll([Soldier](const int64 PointId) { return Soldier->TryMoveToCoverPoint(PointId); });
	}
}

ASquadUnit* UTrenchShellProtectionTestSubsystem::FindTarget() const
{
	if (not M_Squad.IsValid())
	{
		return nullptr;
	}
	for (ASquadUnit* const Soldier : M_Squad->GetSquadUnitsChecked())
	{
		if (not IsValid(Soldier))
		{
			continue;
		}
		if (GetIsInTrenchSpot(*Soldier) &&
			FMath::Abs(Soldier->GetCoverRuntimeState().AssignedCoverPoint.CoverNormal.Y) > 0.9)
		{
			return Soldier;
		}
	}
	return nullptr;
}

bool UTrenchShellProtectionTestSubsystem::GetIsInTrenchSpot(const ASquadUnit& Soldier)
{
	const FSquadUnitCoverRuntimeState& Cover = Soldier.GetCoverRuntimeState();
	return Cover.State == ESquadUnitCoverState::Protected &&
		Cover.AssignedCoverPoint.CoverType == ERTSCoverType::TrenchStandUp &&
		Soldier.GetIsHoldingCoverSocketAt(Cover.AssignedCoverPoint.SnapLocation);
}

bool UTrenchShellProtectionTestSubsystem::GetIsWholeSquadInTrench() const
{
	int32 InTrench = 0;
	int32 Alive = 0;
	if (not M_Squad.IsValid())
	{
		return false;
	}
	for (ASquadUnit* const Soldier : M_Squad->GetSquadUnitsChecked())
	{
		const bool bIsAlive = IsValid(Soldier) && Soldier->IsUnitAlive();
		Alive += bIsAlive ? 1 : 0;
		InTrench += bIsAlive && GetIsInTrenchSpot(*Soldier) ? 1 : 0;
	}
	return Alive > 0 && InTrench == Alive;
}

void UTrenchShellProtectionTestSubsystem::LogSoldiers(const TCHAR* const Moment) const
{
	if (not M_Squad.IsValid())
	{
		return;
	}
	for (ASquadUnit* const Soldier : M_Squad->GetSquadUnitsChecked())
	{
		if (not IsValid(Soldier))
		{
			continue;
		}
		UE_LOG(LogRTSTrenchShellTest, Display,
		       TEXT("RTS_TRENCH_SHELL_TEST soldier %s %s cover=%d in_spot=%d burst_cm=%.0f shielded=%d at=%s"), Moment,
		       *Soldier->GetName(), static_cast<int32>(Soldier->GetCoverRuntimeState().State),
		       GetIsInTrenchSpot(*Soldier) ? 1 : 0, FVector::Dist(Soldier->GetActorLocation(), M_BurstLocation),
		       FTrenchBlastShield::GetIsShielded(*Soldier, M_BurstLocation) ? 1 : 0,
		       *Soldier->GetActorLocation().ToCompactString());
	}
}

void UTrenchShellProtectionTestSubsystem::CheckBankShapes()
{
	for (int32 KitIndex = 0; KitIndex <= static_cast<int32>(EFieldTrenchKit::Steppe); ++KitIndex)
	{
		for (int32 PieceIndex = 1; PieceIndex <= static_cast<int32>(EFieldTrenchPiece::Bend_45_Tight); ++PieceIndex)
		{
			CheckBankShape(KitIndex, PieceIndex);
		}
	}
}

void UTrenchShellProtectionTestSubsystem::CheckBankShape(const int32 KitIndex, const int32 PieceIndex)
{
	using namespace TrenchShellProtectionTestPrivate;
	const EFieldTrenchPiece Piece = static_cast<EFieldTrenchPiece>(PieceIndex);
	const EFieldTrenchKit Kit = static_cast<EFieldTrenchKit>(KitIndex);
	const UStaticMesh* const Mesh = Cast<UStaticMesh>(FieldTrenchLayout::GetPieceMeshPath(Piece, Kit).TryLoad());
	const int32 BankSlot = IsValid(Mesh) ? Mesh->GetMaterialIndex(BankSlotName) : INDEX_NONE;
	const FString Name = FString::Printf(TEXT("bank_shape_kit%d_piece%d"), KitIndex, PieceIndex);
	if (BankSlot == INDEX_NONE || Mesh->GetRenderData() == nullptr)
	{
		Check(false, Name, TEXT("no bank in the mesh"));
		return;
	}
	const FFieldTrenchBankShape Shape(Piece, Kit);
	const bool bIsBend = FString(FieldTrenchLayout::GetPieceDefinition(Piece).MeshName).Contains(TEXT("Bend"));
	const double SidewaysCm = bIsBend ? BankSidewaysToleranceOfBendCm : BankSidewaysToleranceCm;
	const FStaticMeshLODResources& Lod = Mesh->GetRenderData()->LODResources[0];
	int32 Compared = 0;
	int32 Agreeing = 0;
	int32 Missing = 0;
	float LargestError = 0.f;
	for (const FStaticMeshSection& Section : Lod.Sections)
	{
		if (Section.MaterialIndex != BankSlot)
		{
			continue;
		}
		for (uint32 Vertex = Section.MinVertexIndex; Vertex <= Section.MaxVertexIndex; ++Vertex)
		{
			const FVector3f Position = Lod.VertexBuffers.PositionVertexBuffer.VertexPosition(Vertex);
			if (Position.Z < BankTopLowestCm ||
				Lod.VertexBuffers.StaticMeshVertexBuffer.VertexTangentZ(Vertex).Z < BankTopNormalZ)
			{
				continue;
			}
			// The Steppe kit heaps a lip on its bank; that has a core with collision and is not computed.
			if (Position.Z > Shape.GetCrestHeight() + BankAboveCrestCm)
			{
				continue;
			}
			// Vertices on the inner edge or a port plane can be just outside: the best of a few points round them counts.
			TOptional<float> Error;
			for (int32 Side = 0; Side < BankSideCount; ++Side)
			{
				const FVector2D Aside = FVector2D(1.0, 0.0).GetRotated(360.0 * (Side + 0.5) / BankSideCount);
				const TOptional<float> Height = Shape.GetHeightAt(
					FVector2D(Position.X, Position.Y) + Aside * SidewaysCm);
				if (Height.IsSet())
				{
					const float NudgedError = FMath::Abs(Height.GetValue() - Position.Z);
					Error = FMath::Min(NudgedError, Error.Get(NudgedError));
				}
			}
			++Compared;
			Missing += Error.IsSet() ? 0 : 1;
			if (not Error.IsSet() || Error.GetValue() > BankHeightToleranceCm)
			{
				UE_LOG(LogRTSTrenchShellTest, Display, TEXT("RTS_TRENCH_SHELL_TEST differs %s at=%s error=%.1f"), *Name,
				       *Position.ToString(), Error.Get(-1.f));
			}
			LargestError = FMath::Max(LargestError, Error.Get(0.f));
			Agreeing += Error.IsSet() && Error.GetValue() <= BankHeightToleranceCm ? 1 : 0;
		}
	}
	const bool bIsYJunction = Piece == EFieldTrenchPiece::Y_45 || Piece == EFieldTrenchPiece::Y_45_Back;
	const float NeededShare = bIsYJunction ? BankAgreeingShareOfYJunction : BankAgreeingShare;
	Check(Compared > 0 && Agreeing >= Compared * NeededShare, Name,
	      FString::Printf(TEXT("vertices=%d agreeing=%d missing=%d largest_error_cm=%.1f"), Compared, Agreeing, Missing,
	                      LargestError));
}

void UTrenchShellProtectionTestSubsystem::CheckShield(ASquadUnit& Soldier)
{
	const FRTSCoverPoint Point = Soldier.GetCoverRuntimeState().AssignedCoverPoint;
	const FVector Feet = Point.GetHoldLocation();
	const FVector Wall = -Point.CoverNormal.GetSafeNormal2D();
	const FVector Along = FVector::CrossProduct(FVector::UpVector, Wall);
	struct FBurst
	{
		const TCHAR* Name;
		float WallCm;
		float AlongCm;
		float HeightCm;
		float ExpectedMlt;
	};
	// The soldier stands 49.5 cm from the centreline: the bags in front of him reach from 33 to about 90 cm.
	const FBurst Bursts[] = {
		{TEXT("ground_outside"), 350.f, 0.f, 0.f, 0.25f},
		{TEXT("bank_slope"), 200.f, 0.f, 50.f, 0.25f},
		{TEXT("outer_bags_under_rim"), 105.f, 0.f, 95.f, 0.25f},
		{TEXT("outside_slantwise"), 200.f, 250.f, 40.f, 0.25f},
		{TEXT("outside_behind_him"), -300.f, 0.f, 40.f, 0.25f},
		{TEXT("floor_beside_him"), 0.f, 150.f, 5.f, 1.f},
		{TEXT("floor_far_along"), -40.f, 300.f, 5.f, 1.f},
		{TEXT("opposite_wall_inside"), -125.f, 60.f, 70.f, 1.f},
		{TEXT("overhead"), 0.f, 0.f, 350.f, 1.f},
		{TEXT("air_burst_outside"), 250.f, 0.f, 450.f, 1.f},
	};
	for (const FBurst& Burst : Bursts)
	{
		const FVector Location = Feet + Wall * Burst.WallCm + Along * Burst.AlongCm + FVector::UpVector * Burst.HeightCm;
		const float DamageMlt = FTrenchBlastShield::GetSplashDamageMlt(Soldier, Location);
		Check(FMath::IsNearlyEqual(DamageMlt, Burst.ExpectedMlt), FString(TEXT("shield_")) + Burst.Name,
		      FString::Printf(TEXT("mlt=%.2f expected=%.2f"), DamageMlt, Burst.ExpectedMlt));
	}
	const FVector Outside = Feet + Wall * 200.f + FVector::UpVector * 50.f;
	(void)Soldier.SetCoverState(ESquadUnitCoverState::Exposed);
	const float StandingMlt = FTrenchBlastShield::GetSplashDamageMlt(Soldier, Outside);
	(void)Soldier.SetCoverState(ESquadUnitCoverState::MovingToCover);
	const float WalkingMlt = FTrenchBlastShield::GetSplashDamageMlt(Soldier, Outside);
	(void)Soldier.SetCoverState(ESquadUnitCoverState::Protected);
	Check(FMath::IsNearlyEqual(StandingMlt, 0.5f), TEXT("shield_standing"), FString::SanitizeFloat(StandingMlt));
	Check(FMath::IsNearlyEqual(WalkingMlt, 1.f), TEXT("shield_not_while_walking"), FString::SanitizeFloat(WalkingMlt));
}

void UTrenchShellProtectionTestSubsystem::CheckBankEntry(const ASquadUnit& Soldier)
{
	using namespace TrenchShellProtectionTestPrivate;
	const FRTSCoverPoint& Point = Soldier.GetCoverRuntimeState().AssignedCoverPoint;
	const FVector Wall = -Point.CoverNormal.GetSafeNormal2D();
	FVector Target = Point.GetHoldLocation();
	Target.Z = M_Arena.Z + ShellHeightCm;
	const FVector Start = Target + Wall * ShellStartCm;
	FFieldTrenchBankHit Hit;
	const bool bIsStopped = FieldTrenchEarthBank::TryFindShellEntry(*GetWorld(), Start, Target, HostileShooter, Hit);
	M_BurstLocation = Hit.Location;
	// Profile of the German bank: 172.5 cm to the edge of the crest, then 250 cm down to the ground.
	const float ExpectedCm = 172.5f + 250.f * (1.f - ShellHeightCm / 74.4f);
	const float FromCentrelineCm = FMath::Abs(Hit.Location.Y - M_Arena.Y);
	Check(bIsStopped && FMath::Abs(FromCentrelineCm - ExpectedCm) < 3.f && Hit.Normal.Z > 0.9f, TEXT("bank_stops_low_shell"),
	      FString::Printf(TEXT("centreline_cm=%.1f expected=%.1f normal=%s"), FromCentrelineCm, ExpectedCm,
	                      *Hit.Normal.ToCompactString()));
	const FVector Higher(0.f, 0.f, 40.f);
	Check(not FieldTrenchEarthBank::TryFindShellEntry(*GetWorld(), Start + Higher, Target + Higher, HostileShooter, Hit),
	      TEXT("bank_passes_shell_over_crest"), TEXT("100 cm over the ground"));
	Check(not FieldTrenchEarthBank::TryFindShellEntry(*GetWorld(), Target, Start, HostileShooter, Hit),
	      TEXT("bank_passes_shell_leaving_channel"), TEXT("from the soldier outwards"));
	Check(FieldTrenchEarthBank::TryFindShellEntry(*GetWorld(), Start, Target, RTSPlayers::HumanPlayer, Hit),
	      TEXT("bank_of_unowned_trench_stops_everyone"), TEXT("player 1"));
}

void UTrenchShellProtectionTestSubsystem::FireShell(const bool bWallsShield)
{
	using namespace TrenchShellProtectionTestPrivate;
	GetMutableDefault<UFieldTrenchShellProtectionSettings>()->bWallsShieldFromSplash = bWallsShield;
	const TActorIterator<ASmallArmsProjectileManager> Manager(GetWorld());
	AProjectile* const Shell = Manager ? Manager->GetDormantTankProjectile() : nullptr;
	if (not IsValid(Shell) || not M_Target.IsValid())
	{
		Check(false, TEXT("shell_fired"), TEXT("no projectile or no target"));
		return;
	}
	UHealthComponent* const Health = M_Target->GetHealthComponent();
	Health->SetCurrentHealth(Health->GetMaxHealth());
	const FVector Wall = -M_Target->GetCoverRuntimeState().AssignedCoverPoint.CoverNormal.GetSafeNormal2D();
	FVector Start = M_Target->GetActorLocation() + Wall * ShellStartCm;
	Start.Z = M_Arena.Z + ShellHeightCm;
	TMap<ERTSSurfaceType, FRTSSurfaceImpactData> ImpactData;
	ImpactData.Add(ERTSSurfaceType::Sand);
	FProjectileVfxSettings VfxSettings;
	VfxSettings.ShellType = EWeaponShellType::Shell_HE;
	VfxSettings.WeaponCaliber = ShellCalibreMm;
	Shell->SetupProjectileForNewLaunch(
		nullptr, ERTSDamageType::Kinetic, ShellStartCm * 2.f, 1.f, 1.f, 1.f, ShellParticles, ShellSplashRadiusCm,
		ShellSplashDamage, 1.f, HostileShooter, ImpactData, nullptr, nullptr, FVector::OneVector, FVector::OneVector,
		ShellSpeed, Start, (-Wall).Rotation(), nullptr, nullptr, VfxSettings, EWeaponShellType::Shell_HE, {},
		ShellCalibreMm);
	Shell->OverwriteGravityScale(0.f);
}

void UTrenchShellProtectionTestSubsystem::OnShieldedShellLanded()
{
	M_HealthLostShielded = TakeHealthLost();
	Check(M_HealthLostShielded > 0.f, TEXT("shell_reaches_shielded_soldier"),
	      FString::Printf(TEXT("health_lost=%.1f"), M_HealthLostShielded));
	LogSoldiers(TEXT("after_shielded_shell"));
	Check(not GetIsSquadSuppressed(), TEXT("shielded_squad_not_suppressed"), TEXT(""));
	FireShell(false);
	EnterStep(ETrenchShellProtectionTestStep::WaitOpenShell);
}

void UTrenchShellProtectionTestSubsystem::OnOpenShellLanded()
{
	using namespace TrenchShellProtectionTestPrivate;
	M_HealthLostOpen = TakeHealthLost();
	const float Share = M_HealthLostOpen > 0.f ? M_HealthLostShielded / M_HealthLostOpen : 0.f;
	Check(FMath::Abs(Share - 0.25f) < LossToleranceShare, TEXT("wall_takes_three_quarters_of_shell_splash"),
	      FString::Printf(TEXT("with=%.1f without=%.1f share=%.2f"), M_HealthLostShielded, M_HealthLostOpen, Share));
	Check(GetIsSquadSuppressed(), TEXT("same_shell_suppresses_without_the_wall"), TEXT(""));

	// The wall check is on again, but this explosion does not ask for it, as a grenade or a bomb does not.
	GetMutableDefault<UFieldTrenchShellProtectionSettings>()->bWallsShieldFromSplash = true;
	if (M_Target.IsValid())
	{
		M_Target->GetHealthComponent()->SetCurrentHealth(M_Target->GetHealthComponent()->GetMaxHealth());
	}
	FRTS_AOE::DealDamageVsRearArmorInRadiusAsync(
		M_Trench.Get(), M_BurstLocation, ShellSplashRadiusCm, ShellSplashDamage, 1.f, 1.f, 1.f, 1.f,
		ERTSDamageType::Kinetic, FAoeInstigator::HostilesOf(HostileShooter), EShieldDamageSource::AreaOfEffect);
	EnterStep(ETrenchShellProtectionTestStep::WaitUnprotectedSplash);
}

void UTrenchShellProtectionTestSubsystem::OnUnprotectedSplash()
{
	const float HealthLost = TakeHealthLost();
	Check(HealthLost > M_HealthLostShielded * 2.f, TEXT("other_explosions_ignore_the_wall"),
	      FString::Printf(TEXT("health_lost=%.1f shell_behind_wall=%.1f"), HealthLost, M_HealthLostShielded));
	EnterStep(ETrenchShellProtectionTestStep::WaitRecovered);
}

float UTrenchShellProtectionTestSubsystem::TakeHealthLost() const
{
	if (not M_Target.IsValid())
	{
		return 0.f;
	}
	const UHealthComponent* const Health = M_Target->GetHealthComponent();
	return Health->GetMaxHealth() - Health->GetCurrentHealth();
}

bool UTrenchShellProtectionTestSubsystem::GetIsSquadSuppressed() const
{
	const UBehaviourComp* const Behaviours = M_Squad.IsValid() ? M_Squad->GetBehaviourComponentOfSquad() : nullptr;
	return IsValid(Behaviours) && IsValid(Behaviours->GetBehaviourByClass(UBehSquadKnockedDown::StaticClass()));
}

void UTrenchShellProtectionTestSubsystem::EnterStep(const ETrenchShellProtectionTestStep Step)
{
	M_Step = Step;
	M_StepStartSeconds = GetGameSeconds();
}

void UTrenchShellProtectionTestSubsystem::Check(const bool bCondition, const FString& Name, const FString& Detail)
{
	(bCondition ? M_Passed : M_Failed)++;
	UE_LOG(LogRTSTrenchShellTest, Display, TEXT("RTS_TRENCH_SHELL_TEST CHECK %s %s %s"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), *Name, *Detail);
}

void UTrenchShellProtectionTestSubsystem::Finish(const FString& Reason)
{
	M_Step = ETrenchShellProtectionTestStep::Done;
	const bool bPass = M_Failed == 0 && M_Passed > 0 && Reason == TEXT("done");
	UE_LOG(LogRTSTrenchShellTest, Display, TEXT("RTS_TRENCH_SHELL_TEST RESULT %s reason=%s passed=%d failed=%d"),
	       bPass ? TEXT("PASS") : TEXT("FAIL"), *Reason, M_Passed, M_Failed);
	FPlatformMisc::RequestExit(false, TEXT("TrenchShellProtectionTest"));
}

float UTrenchShellProtectionTestSubsystem::GetGameSeconds() const
{
	return IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() : 0.f;
}

#else

bool UTrenchShellProtectionTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UTrenchShellProtectionTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UTrenchShellProtectionTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTrenchShellProtectionTestSubsystem, STATGROUP_Tickables);
}

#endif
