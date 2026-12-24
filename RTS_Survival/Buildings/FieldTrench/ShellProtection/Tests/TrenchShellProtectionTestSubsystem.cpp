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
	constexpr float BankHeightToleranceCm = 4.f;
	constexpr float BankAgreeingShare = 0.95f;
}

bool UTrenchShellProtectionTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() &&
		FParse::Param(FCommandLine::Get(), TrenchShellProtectionTestPrivate::TestSwitch);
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
			EnterStep(ETrenchShellProtectionTestStep::WaitCover);
		}
		else if (SecondsInStep > SquadTimeoutSeconds)
		{
			Finish(TEXT("squad_not_loaded"));
		}
		return;
	case ETrenchShellProtectionTestStep::WaitCover:
		M_Target = FindTarget();
		if (M_Target.IsValid())
		{
			CheckShield(*M_Target);
			CheckBankEntry(*M_Target);
			FireShell(true);
			EnterStep(ETrenchShellProtectionTestStep::WaitShieldedShell);
		}
		else if (SecondsInStep > CoverTimeoutSeconds)
		{
			Finish(TEXT("no_soldier_took_a_trench_spot"));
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
	default:
		return;
	}
}

void UTrenchShellProtectionTestSubsystem::SetUp()
{
	using namespace TrenchShellProtectionTestPrivate;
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
	return true;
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
		const FSquadUnitCoverRuntimeState& Cover = Soldier->GetCoverRuntimeState();
		if (Cover.State == ESquadUnitCoverState::Protected &&
			Cover.AssignedCoverPoint.CoverType == ERTSCoverType::TrenchStandUp &&
			FMath::Abs(Cover.AssignedCoverPoint.CoverNormal.Y) > 0.9 &&
			Soldier->GetIsHoldingCoverSocketAt(Cover.AssignedCoverPoint.SnapLocation))
		{
			return Soldier;
		}
	}
	return nullptr;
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
			// A nudge towards the middle keeps the vertices on a port plane inside the piece.
			const FVector2D Middle = FieldTrenchLayout::GetPieceDefinition(Piece).Middle;
			const FVector2D Point(Position.X, Position.Y);
			const TOptional<float> Height = Shape.GetHeightAt(Point + (Middle - Point).GetSafeNormal() * 0.5);
			++Compared;
			Missing += Height.IsSet() ? 0 : 1;
			const float Error = FMath::Abs(Height.Get(0.f) - Position.Z);
			LargestError = Height.IsSet() ? FMath::Max(LargestError, Error) : LargestError;
			Agreeing += Height.IsSet() && Error <= BankHeightToleranceCm ? 1 : 0;
		}
	}
	Check(Compared > 0 && Agreeing >= Compared * BankAgreeingShare, Name,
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
	Finish(TEXT("done"));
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
