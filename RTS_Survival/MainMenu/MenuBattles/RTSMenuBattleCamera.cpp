// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSMenuBattleCamera.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "RTSMenuBattleArena.h"
#include "RTSMenuBattleVista.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSMenuBattleCamera, Log, All);

namespace RTSMenuBattleCameraPrivate
{
	// Long, slow shots: the moves ease in and out (GetEasedShotSeconds) like crane and dolly moves on a set.
	constexpr float MinShotSeconds = 6.5f;
	constexpr float MaxShotSeconds = 10.f;
	constexpr float FocusEaseSpeed = 1.2f;
	constexpr float ChaseEaseSpeed = 2.5f;
	constexpr float GroundTraceHalfHeightCm = 20000.f;
	constexpr float MinGroundClearanceCm = 250.f;
	// The ground under the camera is searched from this far above it, so a roof or bridge over it does not pop the
	// camera on top of it.
	constexpr float GroundSearchAboveCameraCm = 400.f;

	// After this many battle shots a cutaway to another site's landmark may follow, at this chance per cut.
	constexpr int32 CutawayMinBattleShots = 3;
	constexpr float CutawayChance = 0.35f;

	// Battle shots tried before the high overview is taken whatever blocks it.
	constexpr int32 MaxShotAttempts = 8;
	// A running shot whose view stays blocked this long is cut away from (a ruin slid between camera and battle).
	constexpr float BlockedViewCutSeconds = 1.f;
	// A view counts as blocked when this many of its three sight lines (to the aim, and to points this far beside and
	// above it) are blocked: a lamp post or a tree trunk in one line does not cut the shot, a wall across all does.
	constexpr int32 BlockedSightLinesForCut = 2;
	constexpr float SightLineSpreadCm = 450.f;
	// The camera must stand this free of buildings, ruins and the ground.
	constexpr float CameraFreeRadiusCm = 150.f;
	constexpr float ViewSweepRadiusCm = 60.f;
	// The view is tested to this point above the aim (body height of the units) and stops this share short of it, so
	// cover right next to the units does not count as blocking.
	constexpr float ViewTargetLiftCm = 250.f;
	constexpr float ViewTestStopShort = 0.12f;

	// Below this alignment of an axis with the inward direction either side of the arena is as good.
	constexpr float MinInwardAlignment = 0.25f;

	// Framing distance grows with the spread of the fighting so a battle that has grown still fits the frame.
	constexpr float MinDistanceScale = 0.75f;
	// The lines are wide: past this the camera frames part of the fight instead of shrinking every unit to a dot.
	constexpr float MaxFramingDistanceCm = 13000.f;
	constexpr float SpreadToDistance = 1.35f;
	constexpr float SpreadEaseSpeed = 0.6f;

	constexpr float OrbitDegreesPerSecond = 3.5f;
	constexpr float OrbitStartSpreadDegrees = 45.f;
	constexpr float OrbitFieldOfView = 55.f;

	constexpr float FlankDistanceScale = 0.85f;
	constexpr float FlankStartBackScale = 0.35f;
	constexpr float FlankHeightScale = 0.6f;
	constexpr float FlankDollyCmPerSecond = 200.f;
	constexpr float FlankFieldOfView = 50.f;

	constexpr float BehindLineBackCm = 2400.f;
	constexpr float BehindLineSideCm = 800.f;
	constexpr float BehindLineHeightCm = 750.f;
	constexpr float BehindLinePushCmPerSecond = 160.f;
	constexpr float BehindLineFieldOfView = 60.f;

	constexpr float ChaseBackCm = 1900.f;
	constexpr float ChaseSideCm = 750.f;
	// High enough to look over rubble and low walls in the city.
	constexpr float ChaseHeightCm = 1300.f;
	constexpr float ChaseLookAheadCm = 900.f;
	constexpr float ChaseFieldOfView = 65.f;

	constexpr float ColumnSideCm = 2800.f;
	constexpr float ColumnBackCm = 700.f;
	constexpr float ColumnHeightCm = 1150.f;
	constexpr float ColumnLookAheadCm = 1300.f;
	constexpr float ColumnFieldOfView = 55.f;

	constexpr float OverviewBackScale = 0.9f;
	constexpr float OverviewSideScale = 0.55f;
	constexpr float OverviewHeightScale = 2.4f;
	constexpr float OverviewDriftCmPerSecond = 140.f;
	constexpr float OverviewFieldOfView = 55.f;

	bool GetIsAlive(const TWeakObjectPtr<AActor>& Unit)
	{
		return Unit.IsValid() && Unit->IsUnitAlive();
	}
}

ARTSMenuBattleCamera::ARTSMenuBattleCamera()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	// The menu UI may pause the world; the camera keeps filming the frozen battle smoothly.
	PrimaryActorTick.bTickEvenWhenPaused = true;
	if (UCameraComponent* Camera = GetCameraComponent())
	{
		Camera->bConstrainAspectRatio = false;
		Camera->SetFieldOfView(RTSMenuBattleCameraPrivate::OverviewFieldOfView);
	}
}

void ARTSMenuBattleCamera::BeginCoverage(ARTSMenuBattleArena& Arena, const int32 Seed, const FVector& MapCentre,
                                         const TArray<ARTSMenuBattleVista*>& Vistas)
{
	// The menu opened on this site's landmark move before the battle's units loaded: the move plays on.
	const bool bContinuesEstablishing = bM_IsCovering && M_Arena.Get() == &Arena
		&& M_ShotState.Shot == ERTSMenuBattleShot::Vista && M_ShotState.Vista.IsValid()
		&& M_ShotState.Vista->GetRegion() == Arena.GetSettings().Region;
	M_Arena = &Arena;
	M_InwardDirection = (MapCentre - Arena.GetActorLocation()).GetSafeNormal2D();
	M_ShotStream.Initialize(Seed);
	M_GermanSubjects.Reset();
	M_SovietSubjects.Reset();
	M_SmoothedFocus = Arena.GetActorLocation();
	M_Vistas.Reset();
	for (ARTSMenuBattleVista* Vista : Vistas)
	{
		if (IsValid(Vista))
		{
			M_Vistas.Add(Vista);
		}
	}
	M_ShotsSinceCutaway = 0;
	bM_IsCovering = true;
	if (bContinuesEstablishing)
	{
		return;
	}
	// Opening shot: the site's landmark move while the columns drive in, else alongside a column driving up. A move the
	// menu has just shown of this site (while the first battle loaded) is not played again.
	ARTSMenuBattleVista* Establishing = PickVista(true);
	if (Establishing != nullptr && Establishing == M_LastEstablishingVista.Get())
	{
		Establishing = nullptr;
	}
	M_LastEstablishingVista = Establishing;
	if (Establishing != nullptr)
	{
		StartVistaShot(*Establishing);
		UE_LOG(LogRTSMenuBattleCamera, Display, TEXT("RTS_MENU_BATTLE_SHOT shot=Establishing vista=%s region=%s"),
		       *Establishing->GetName(), *Establishing->GetRegion().ToString());
	}
	else
	{
		StartClearBattleShot();
	}
	UpdateShot(0.f);
}

void ARTSMenuBattleCamera::SetSubjects(const TArray<TWeakObjectPtr<AActor>>& GermanUnits,
                                       const TArray<TWeakObjectPtr<AActor>>& SovietUnits)
{
	const bool bHadSubjects = GetHasAliveSubject();
	M_GermanSubjects = GermanUnits;
	M_SovietSubjects = SovietUnits;
	if (bHadSubjects)
	{
		return;
	}
	// The first units arrived: centre on them at once instead of easing in from the arena origin.
	FVector Centre;
	if (GetSubjectsCentre(nullptr, Centre))
	{
		M_SmoothedFocus = Centre;
		M_ShotState.bIsCut = true;
	}
}

void ARTSMenuBattleCamera::StopCoverage()
{
	bM_IsCovering = false;
	M_GermanSubjects.Reset();
	M_SovietSubjects.Reset();
}

void ARTSMenuBattleCamera::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (not bM_IsCovering || not GetIsValidArena())
	{
		return;
	}
	const float ShotSeconds = GetTimeSeconds() - M_ShotState.StartTimeSeconds;
	const bool bChaseLost = M_ShotState.Shot == ERTSMenuBattleShot::ChaseUnit && not M_ShotState.ChaseTarget.IsValid();
	const bool bBlocked = GetShouldCutForBlockedView(
		GetActorLocation(), GetActorLocation() + GetActorForwardVector() * FVector::Dist(GetActorLocation(), M_SmoothedFocus));
	if (bBlocked)
	{
		UE_LOG(LogRTSMenuBattleCamera, Display, TEXT("RTS_MENU_BATTLE_SHOT_BLOCKED shot=%s after=%.1fs"),
		       *UEnum::GetValueAsString(M_ShotState.Shot), ShotSeconds);
	}
	if (ShotSeconds >= M_ShotState.DurationSeconds || bChaseLost || bBlocked)
	{
		StartNextShot();
	}
	UpdateShot(DeltaSeconds);
}

bool ARTSMenuBattleCamera::GetIsValidArena() const
{
	if (M_Arena.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_Arena", "GetIsValidArena", this);
	return false;
}

float ARTSMenuBattleCamera::GetTimeSeconds() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetRealTimeSeconds() : 0.f;
}

void ARTSMenuBattleCamera::StartShot(const ERTSMenuBattleShot Shot)
{
	using namespace RTSMenuBattleCameraPrivate;
	M_ShotState = FRTSMenuBattleShotState();
	M_ShotState.Shot = Shot;
	M_ShotState.StartTimeSeconds = GetTimeSeconds();
	M_ShotState.DurationSeconds = M_ShotStream.FRandRange(MinShotSeconds, MaxShotSeconds);
	const FVector Forward = M_Arena.IsValid() ? M_Arena->GetBattleForward() : FVector::ForwardVector;
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
	// The camera stands on the arena's outer side and looks toward the map, never at the landscape's edge.
	const bool bFreeSide = Shot == ERTSMenuBattleShot::Orbit || Shot == ERTSMenuBattleShot::ChaseUnit;
	M_ShotState.SideSign = bFreeSide
		                       ? (M_ShotStream.FRand() < 0.5f ? -1.f : 1.f)
		                       : PickOutwardSign(Right);
	const float OutwardYaw = (-M_InwardDirection).Rotation().Yaw;
	M_ShotState.OrbitStartYaw = M_InwardDirection.IsNearlyZero()
		                            ? M_ShotStream.FRandRange(0.f, 360.f)
		                            : OutwardYaw + M_ShotStream.FRandRange(-OrbitStartSpreadDegrees, OrbitStartSpreadDegrees);
	// German line looks along Forward: film from behind the line whose view runs inward.
	M_ShotState.LineSide = PickOutwardSign(Forward) < 0.f ? ERTSMenuBattleSide::German : ERTSMenuBattleSide::Soviet;
	M_ShotState.bIsCut = true;
	if (Shot == ERTSMenuBattleShot::ColumnTrack)
	{
		// Either column; the camera still keeps to the arena's outer flank (SideSign).
		M_ShotState.LineSide = M_ShotStream.FRand() < 0.5f ? ERTSMenuBattleSide::German : ERTSMenuBattleSide::Soviet;
		FVector Centre;
		const bool bGerman = M_ShotState.LineSide == ERTSMenuBattleSide::German;
		M_ShotState.ChaseAnchor = GetSubjectsCentre(bGerman ? &M_GermanSubjects : &M_SovietSubjects, Centre)
			                          ? Centre
			                          : M_Arena->GetLineCenter(M_ShotState.LineSide);
	}
	if (Shot == ERTSMenuBattleShot::ChaseUnit)
	{
		AActor* Target = PickChaseTarget();
		M_ShotState.ChaseTarget = Target;
		M_ShotState.ChaseAnchor = IsValid(Target) ? Target->GetActorLocation() : M_SmoothedFocus;
	}
}

void ARTSMenuBattleCamera::StartNextShot()
{
	using namespace RTSMenuBattleCameraPrivate;
	const bool bWasVista = M_ShotState.Shot == ERTSMenuBattleShot::Vista;
	if (not GetHasAliveSubject() && StartVistaWhileNoBattle())
	{
		return;
	}
	if (not bWasVista)
	{
		++M_ShotsSinceCutaway;
	}
	const bool bCutawayDue = M_ShotsSinceCutaway >= CutawayMinBattleShots && M_ShotStream.FRand() < CutawayChance;
	if (bCutawayDue && GetHasAliveSubject())
	{
		if (ARTSMenuBattleVista* Cutaway = PickVista(false))
		{
			M_ShotsSinceCutaway = 0;
			StartVistaShot(*Cutaway);
			UE_LOG(LogRTSMenuBattleCamera, Display, TEXT("RTS_MENU_BATTLE_SHOT shot=Cutaway vista=%s region=%s"),
			       *Cutaway->GetName(), *Cutaway->GetRegion().ToString());
			return;
		}
	}
	StartClearBattleShot();
}

bool ARTSMenuBattleCamera::StartVistaWhileNoBattle()
{
	// Nothing to film yet (the first roster still loads, or the next wave has not arrived): landmark moves instead of a
	// battle shot of an empty square, alternating between this site and the others so a long load does not repeat one
	// site's two moves.
	const bool bLastShowedThisSite = M_ShotState.Shot == ERTSMenuBattleShot::Vista && M_ShotState.Vista.IsValid()
		&& M_Arena.IsValid() && M_ShotState.Vista->GetRegion() == M_Arena->GetSettings().Region;
	ARTSMenuBattleVista* Vista = PickVista(not bLastShowedThisSite);
	if (Vista == nullptr)
	{
		Vista = PickVista(bLastShowedThisSite);
	}
	if (Vista == nullptr)
	{
		return false;
	}
	StartVistaShot(*Vista);
	UE_LOG(LogRTSMenuBattleCamera, Display, TEXT("RTS_MENU_BATTLE_SHOT shot=Waiting vista=%s region=%s"),
	       *Vista->GetName(), *Vista->GetRegion().ToString());
	return true;
}

void ARTSMenuBattleCamera::StartClearBattleShot()
{
	using namespace RTSMenuBattleCameraPrivate;
	for (int32 Attempt = 0; Attempt < MaxShotAttempts; ++Attempt)
	{
		StartShot(PickNextShot());
		if (GetIsShotViewClear())
		{
			UE_LOG(LogRTSMenuBattleCamera, Display, TEXT("RTS_MENU_BATTLE_SHOT shot=%s attempts=%d"),
			       *UEnum::GetValueAsString(M_ShotState.Shot), Attempt + 1);
			return;
		}
	}
	// High above the roofs; whatever still blocks it, the battle is filmed from there.
	StartShot(ERTSMenuBattleShot::HighOverview);
	UE_LOG(LogRTSMenuBattleCamera, Display, TEXT("RTS_MENU_BATTLE_SHOT shot=HighOverviewFallback attempts=%d"),
	       MaxShotAttempts);
}

ARTSMenuBattleVista* ARTSMenuBattleCamera::PickVista(const bool bEstablishing)
{
	if (not M_Arena.IsValid())
	{
		return nullptr;
	}
	const FName ArenaRegion = M_Arena->GetSettings().Region;
	const ARTSMenuBattleVista* LastVista = M_ShotState.Vista.Get();
	TArray<ARTSMenuBattleVista*> Candidates;
	TArray<FName> CutawayRegions;
	for (const TWeakObjectPtr<ARTSMenuBattleVista>& Vista : M_Vistas)
	{
		if (not Vista.IsValid() || (Vista.Get() == LastVista && M_Vistas.Num() > 1))
		{
			continue;
		}
		const bool bSameRegion = Vista->GetRegion() == ArenaRegion;
		const bool bFits = bEstablishing
			                   ? bSameRegion && Vista->GetIsEstablishingShot()
			                   : not bSameRegion && Vista->GetIsCutaway();
		if (bFits)
		{
			Candidates.Add(Vista.Get());
			CutawayRegions.AddUnique(Vista->GetRegion());
		}
	}
	if (Candidates.IsEmpty())
	{
		return nullptr;
	}
	if (not bEstablishing)
	{
		// Every other site equally likely, however many landmark moves it has.
		const FName Region = CutawayRegions[M_ShotStream.RandRange(0, CutawayRegions.Num() - 1)];
		Candidates.RemoveAll([Region](const ARTSMenuBattleVista* Vista) { return Vista->GetRegion() != Region; });
	}
	return Candidates[M_ShotStream.RandRange(0, Candidates.Num() - 1)];
}

void ARTSMenuBattleCamera::StartVistaShot(ARTSMenuBattleVista& Vista)
{
	M_ShotState = FRTSMenuBattleShotState();
	M_ShotState.Shot = ERTSMenuBattleShot::Vista;
	M_ShotState.StartTimeSeconds = GetTimeSeconds();
	M_ShotState.DurationSeconds = Vista.GetDurationSeconds();
	M_ShotState.Vista = &Vista;
	M_ShotState.bIsCut = true;
}

bool ARTSMenuBattleCamera::GetIsShotViewClear()
{
	const FRTSMenuBattleShotState ShotToTest = M_ShotState;
	// Moves that follow a unit are only tested where they start; the others at their start, middle and end.
	const bool bFollowsUnit = ShotToTest.Shot == ERTSMenuBattleShot::ChaseUnit
		|| ShotToTest.Shot == ERTSMenuBattleShot::ColumnTrack;
	const int32 Samples = bFollowsUnit ? 1 : 3;
	bool bIsClear = true;
	for (int32 Sample = 0; Sample < Samples && bIsClear; ++Sample)
	{
		const float SampleSeconds = Samples > 1 ? ShotToTest.DurationSeconds * Sample / (Samples - 1) : 0.f;
		FVector Location;
		FVector LookAt;
		ComputeShot(SampleSeconds, 0.f, Location, LookAt);
		bIsClear = GetIsViewClear(KeepAboveGround(Location), LookAt);
		// ComputeShot moves the chase anchor: every sample starts from the untouched shot.
		M_ShotState = ShotToTest;
	}
	return bIsClear;
}

bool ARTSMenuBattleCamera::GetIsViewClear(const FVector& Location, const FVector& LookAt) const
{
	using namespace RTSMenuBattleCameraPrivate;
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return true;
	}
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(MenuBattleCameraView), false, this);
	if (World->OverlapAnyTestByObjectType(Location, FQuat::Identity, Objects,
	                                      FCollisionShape::MakeSphere(CameraFreeRadiusCm), QueryParams))
	{
		return false;
	}
	const FVector Target = LookAt + FVector::UpVector * ViewTargetLiftCm;
	const FVector Side = FVector::CrossProduct(FVector::UpVector, (Target - Location).GetSafeNormal2D());
	const FVector Targets[] = {
		Target, Target + Side * SightLineSpreadCm, Target - Side * SightLineSpreadCm + FVector::UpVector * SightLineSpreadCm
	};
	int32 BlockedLines = 0;
	for (const FVector& LineTarget : Targets)
	{
		const FVector End = FMath::Lerp(Location, LineTarget, 1.f - ViewTestStopShort);
		const bool bLineBlocked = World->SweepTestByObjectType(Location, End, FQuat::Identity, Objects,
		                                                       FCollisionShape::MakeSphere(ViewSweepRadiusCm), QueryParams)
			|| World->LineTraceTestByChannel(Location, End, ECC_Visibility, QueryParams);
		BlockedLines += bLineBlocked ? 1 : 0;
	}
	return BlockedLines < BlockedSightLinesForCut;
}

bool ARTSMenuBattleCamera::GetShouldCutForBlockedView(const FVector& Location, const FVector& LookAt)
{
	using namespace RTSMenuBattleCameraPrivate;
	// Landmark moves are authored, and the high overview is where blocked shots end up.
	const bool bExempt = M_ShotState.Shot == ERTSMenuBattleShot::Vista
		|| M_ShotState.Shot == ERTSMenuBattleShot::HighOverview;
	if (bExempt || GetIsViewClear(Location, LookAt))
	{
		M_ShotState.BlockedSinceSeconds = -1.f;
		return false;
	}
	const float Now = GetTimeSeconds();
	if (M_ShotState.BlockedSinceSeconds < 0.f)
	{
		M_ShotState.BlockedSinceSeconds = Now;
		return false;
	}
	return Now - M_ShotState.BlockedSinceSeconds >= BlockedViewCutSeconds;
}

float ARTSMenuBattleCamera::PickOutwardSign(const FVector& Axis) const
{
	const float InwardAmount = FVector::DotProduct(Axis.GetSafeNormal2D(), M_InwardDirection);
	if (FMath::Abs(InwardAmount) < RTSMenuBattleCameraPrivate::MinInwardAlignment)
	{
		return M_ShotStream.FRand() < 0.5f ? -1.f : 1.f;
	}
	return InwardAmount > 0.f ? -1.f : 1.f;
}

ERTSMenuBattleShot ARTSMenuBattleCamera::PickNextShot() const
{
	// Slow, wide moves only: shots that follow one unit (ChaseUnit, ColumnTrack) lose it behind the city's ruins within
	// a second or two, so Berlin films the fighting from around and above.
	static const ERTSMenuBattleShot Shots[] = {
		ERTSMenuBattleShot::Orbit, ERTSMenuBattleShot::Orbit, ERTSMenuBattleShot::Orbit,
		ERTSMenuBattleShot::FlankDolly, ERTSMenuBattleShot::FlankDolly, ERTSMenuBattleShot::FlankDolly,
		ERTSMenuBattleShot::BehindLine, ERTSMenuBattleShot::BehindLine,
		ERTSMenuBattleShot::HighOverview, ERTSMenuBattleShot::HighOverview
	};
	constexpr int32 ShotCount = UE_ARRAY_COUNT(Shots);
	// Never the same shot twice in a row, and no chase without a vehicle to chase.
	for (int32 Attempt = 0; Attempt < ShotCount * 2; ++Attempt)
	{
		const ERTSMenuBattleShot Candidate = Shots[M_ShotStream.RandRange(0, ShotCount - 1)];
		const bool bRepeats = Candidate == M_ShotState.Shot;
		const bool bNeedsSubject = Candidate == ERTSMenuBattleShot::ChaseUnit || Candidate == ERTSMenuBattleShot::ColumnTrack;
		const bool bChaseWithoutSubject = bNeedsSubject && not GetHasAliveSubject();
		if (not bRepeats && not bChaseWithoutSubject)
		{
			return Candidate;
		}
	}
	return ERTSMenuBattleShot::Orbit;
}

bool ARTSMenuBattleCamera::GetHasAliveSubject() const
{
	using namespace RTSMenuBattleCameraPrivate;
	for (const TArray<TWeakObjectPtr<AActor>>* Side : {&M_GermanSubjects, &M_SovietSubjects})
	{
		for (const TWeakObjectPtr<AActor>& Unit : *Side)
		{
			if (GetIsAlive(Unit))
			{
				return true;
			}
		}
	}
	return false;
}

AActor* ARTSMenuBattleCamera::PickChaseTarget()
{
	using namespace RTSMenuBattleCameraPrivate;
	TArray<AActor*> Candidates;
	for (const TArray<TWeakObjectPtr<AActor>>* Side : {&M_GermanSubjects, &M_SovietSubjects})
	{
		for (const TWeakObjectPtr<AActor>& Unit : *Side)
		{
			if (GetIsAlive(Unit))
			{
				Candidates.Add(Unit.Get());
			}
		}
	}
	return Candidates.Num() > 0 ? Candidates[M_ShotStream.RandRange(0, Candidates.Num() - 1)] : nullptr;
}

bool ARTSMenuBattleCamera::GetSubjectsCentre(const TArray<TWeakObjectPtr<AActor>>* OnlySide, FVector& OutCentre) const
{
	using namespace RTSMenuBattleCameraPrivate;
	FVector Sum = FVector::ZeroVector;
	int32 Count = 0;
	for (const TArray<TWeakObjectPtr<AActor>>* Side : {&M_GermanSubjects, &M_SovietSubjects})
	{
		if (OnlySide != nullptr && OnlySide != Side)
		{
			continue;
		}
		for (const TWeakObjectPtr<AActor>& Unit : *Side)
		{
			if (GetIsAlive(Unit))
			{
				Sum += Unit->GetActorLocation();
				++Count;
			}
		}
	}
	if (Count == 0)
	{
		return false;
	}
	OutCentre = Sum / static_cast<float>(Count);
	return true;
}

FVector ARTSMenuBattleCamera::GetFocusTarget() const
{
	FVector Centre;
	if (GetSubjectsCentre(nullptr, Centre))
	{
		return Centre;
	}
	// After the last unit died the camera keeps looking where the fighting ended.
	return M_SmoothedFocus;
}

void ARTSMenuBattleCamera::UpdateShot(const float DeltaSeconds)
{
	const FVector FocusTarget = GetFocusTarget();
	const float SpreadTarget = GetSubjectsSpread(FocusTarget);
	M_SmoothedSpread = M_ShotState.bIsCut || M_SmoothedSpread <= 0.f
		                   ? SpreadTarget
		                   : FMath::FInterpTo(M_SmoothedSpread, SpreadTarget, DeltaSeconds,
		                                      RTSMenuBattleCameraPrivate::SpreadEaseSpeed);
	// A cut frames the fighting where it is now; within a shot the centre eases along.
	M_SmoothedFocus = M_ShotState.bIsCut
		                  ? FocusTarget
		                  : FMath::VInterpTo(M_SmoothedFocus, FocusTarget, DeltaSeconds,
		                                     RTSMenuBattleCameraPrivate::FocusEaseSpeed);
	FVector Location;
	FVector LookAt;
	const float ShotSeconds = GetTimeSeconds() - M_ShotState.StartTimeSeconds;
	const float FieldOfView = ComputeShot(ShotSeconds, DeltaSeconds, Location, LookAt);
	Location = KeepAboveGround(Location);
	SetActorLocationAndRotation(Location, (LookAt - Location).Rotation());
	if (UCameraComponent* Camera = GetCameraComponent())
	{
		Camera->SetFieldOfView(FieldOfView);
	}
	if (M_ShotState.bIsCut)
	{
		MarkCameraCutForRenderer();
	}
	M_ShotState.bIsCut = false;
}

void ARTSMenuBattleCamera::MarkCameraCutForRenderer() const
{
	// Occlusion results of the previous shot would hide the landscape behind what stood in front of that camera,
	// a one-frame flash of bare sky on the new shot.
	const APlayerController* PlayerController = GetWorld()->GetFirstPlayerController();
	if (not IsValid(PlayerController) || not IsValid(PlayerController->PlayerCameraManager))
	{
		return;
	}
	PlayerController->PlayerCameraManager->SetGameCameraCutThisFrame();
}

float ARTSMenuBattleCamera::ComputeShot(const float ShotSeconds, const float DeltaSeconds, FVector& OutLocation,
                                        FVector& OutLookAt)
{
	switch (M_ShotState.Shot)
	{
	case ERTSMenuBattleShot::Orbit:
		return ComputeOrbit(ShotSeconds, OutLocation, OutLookAt);
	case ERTSMenuBattleShot::FlankDolly:
		return ComputeFlankDolly(ShotSeconds, OutLocation, OutLookAt);
	case ERTSMenuBattleShot::BehindLine:
		return ComputeBehindLine(ShotSeconds, OutLocation, OutLookAt);
	case ERTSMenuBattleShot::ChaseUnit:
		return ComputeChase(DeltaSeconds, OutLocation, OutLookAt);
	case ERTSMenuBattleShot::HighOverview:
		return ComputeHighOverview(ShotSeconds, OutLocation, OutLookAt);
	case ERTSMenuBattleShot::ColumnTrack:
		return ComputeColumnTrack(DeltaSeconds, OutLocation, OutLookAt);
	case ERTSMenuBattleShot::Vista:
		return ComputeVista(ShotSeconds, OutLocation, OutLookAt);
	}
	return ComputeHighOverview(ShotSeconds, OutLocation, OutLookAt);
}

float ARTSMenuBattleCamera::ComputeOrbit(const float ShotSeconds, FVector& OutLocation, FVector& OutLookAt) const
{
	using namespace RTSMenuBattleCameraPrivate;
	const float Distance = GetFramingDistance();
	const float Height = GetFramingHeight();
	const float Yaw = M_ShotState.OrbitStartYaw
		+ M_ShotState.SideSign * OrbitDegreesPerSecond * GetEasedShotSeconds(ShotSeconds);
	const FVector Direction = FRotator(0.f, Yaw, 0.f).Vector();
	OutLocation = M_SmoothedFocus + Direction * Distance + FVector::UpVector * Height;
	OutLookAt = M_SmoothedFocus;
	return OrbitFieldOfView;
}

float ARTSMenuBattleCamera::ComputeFlankDolly(const float ShotSeconds, FVector& OutLocation, FVector& OutLookAt) const
{
	using namespace RTSMenuBattleCameraPrivate;
	const float Distance = GetFramingDistance();
	const float Height = GetFramingHeight();
	const FVector Forward = M_Arena->GetBattleForward();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
	// Starts level with one end of the fighting and slides along the battle axis toward the other.
	const float AlongStart = -FlankStartBackScale * Distance * M_ShotState.SideSign;
	const float Along = AlongStart + M_ShotState.SideSign * FlankDollyCmPerSecond * GetEasedShotSeconds(ShotSeconds);
	OutLocation = M_SmoothedFocus + Right * M_ShotState.SideSign * Distance * FlankDistanceScale
		+ Forward * Along + FVector::UpVector * Height * FlankHeightScale;
	OutLookAt = M_SmoothedFocus;
	return FlankFieldOfView;
}

float ARTSMenuBattleCamera::ComputeBehindLine(const float ShotSeconds, FVector& OutLocation, FVector& OutLookAt) const
{
	using namespace RTSMenuBattleCameraPrivate;
	const bool bGermanLine = M_ShotState.LineSide == ERTSMenuBattleSide::German;
	const TArray<TWeakObjectPtr<AActor>>* Line = bGermanLine ? &M_GermanSubjects : &M_SovietSubjects;
	FVector LineCentre;
	if (not GetSubjectsCentre(Line, LineCentre))
	{
		LineCentre = M_Arena->GetLineCenter(M_ShotState.LineSide);
	}
	const FVector Forward = M_Arena->GetBattleForward();
	const FVector TowardEnemy = bGermanLine ? Forward : -Forward;
	const FVector Right = FVector::CrossProduct(FVector::UpVector, TowardEnemy);
	OutLocation = LineCentre - TowardEnemy * (BehindLineBackCm - BehindLinePushCmPerSecond * GetEasedShotSeconds(ShotSeconds))
		+ Right * M_ShotState.SideSign * BehindLineSideCm + FVector::UpVector * BehindLineHeightCm;
	// Over the line's shoulders at the fighting.
	OutLookAt = M_SmoothedFocus;
	return BehindLineFieldOfView;
}

float ARTSMenuBattleCamera::ComputeChase(const float DeltaSeconds, FVector& OutLocation, FVector& OutLookAt)
{
	using namespace RTSMenuBattleCameraPrivate;
	const AActor* Target = M_ShotState.ChaseTarget.Get();
	if (not IsValid(Target))
	{
		return ComputeOrbit(0.f, OutLocation, OutLookAt);
	}
	M_ShotState.ChaseAnchor = M_ShotState.bIsCut
		                          ? Target->GetActorLocation()
		                          : FMath::VInterpTo(M_ShotState.ChaseAnchor, Target->GetActorLocation(), DeltaSeconds,
		                                             ChaseEaseSpeed);
	const FVector TargetForward = Target->GetActorForwardVector().GetSafeNormal2D();
	const FVector TargetRight = FVector::CrossProduct(FVector::UpVector, TargetForward);
	OutLocation = M_ShotState.ChaseAnchor - TargetForward * ChaseBackCm + TargetRight * M_ShotState.SideSign * ChaseSideCm
		+ FVector::UpVector * ChaseHeightCm;
	OutLookAt = M_ShotState.ChaseAnchor + TargetForward * ChaseLookAheadCm;
	return ChaseFieldOfView;
}

float ARTSMenuBattleCamera::ComputeColumnTrack(const float DeltaSeconds, FVector& OutLocation, FVector& OutLookAt)
{
	using namespace RTSMenuBattleCameraPrivate;
	const bool bGerman = M_ShotState.LineSide == ERTSMenuBattleSide::German;
	FVector ColumnCentre;
	if (not GetSubjectsCentre(bGerman ? &M_GermanSubjects : &M_SovietSubjects, ColumnCentre))
	{
		return ComputeOrbit(0.f, OutLocation, OutLookAt);
	}
	// Moves with the column at its pace: the anchor eases after the column's centre like the chase camera.
	M_ShotState.ChaseAnchor = M_ShotState.bIsCut
		                          ? ColumnCentre
		                          : FMath::VInterpTo(M_ShotState.ChaseAnchor, ColumnCentre, DeltaSeconds, ChaseEaseSpeed);
	const FVector Forward = M_Arena->GetBattleForward();
	const FVector TowardEnemy = bGerman ? Forward : -Forward;
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
	OutLocation = M_ShotState.ChaseAnchor + Right * M_ShotState.SideSign * ColumnSideCm - TowardEnemy * ColumnBackCm
		+ FVector::UpVector * ColumnHeightCm;
	OutLookAt = M_ShotState.ChaseAnchor + TowardEnemy * ColumnLookAheadCm;
	return ColumnFieldOfView;
}

float ARTSMenuBattleCamera::ComputeHighOverview(const float ShotSeconds, FVector& OutLocation, FVector& OutLookAt) const
{
	using namespace RTSMenuBattleCameraPrivate;
	const float Distance = GetFramingDistance();
	const float Height = GetFramingHeight();
	const FVector Forward = M_Arena->GetBattleForward();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
	const FVector Back = M_ShotState.LineSide == ERTSMenuBattleSide::German ? -Forward : Forward;
	OutLocation = M_SmoothedFocus + Back * Distance * OverviewBackScale
		+ Right * M_ShotState.SideSign * (Distance * OverviewSideScale
			- OverviewDriftCmPerSecond * GetEasedShotSeconds(ShotSeconds))
		+ FVector::UpVector * Height * OverviewHeightScale;
	OutLookAt = M_SmoothedFocus;
	return OverviewFieldOfView;
}

float ARTSMenuBattleCamera::ComputeVista(const float ShotSeconds, FVector& OutLocation, FVector& OutLookAt) const
{
	const ARTSMenuBattleVista* Vista = M_ShotState.Vista.Get();
	if (not IsValid(Vista))
	{
		return ComputeHighOverview(ShotSeconds, OutLocation, OutLookAt);
	}
	Vista->GetPose(ShotSeconds / FMath::Max(0.1f, M_ShotState.DurationSeconds), OutLocation, OutLookAt);
	return Vista->GetFieldOfView();
}

float ARTSMenuBattleCamera::GetEasedShotSeconds(const float ShotSeconds) const
{
	const float Duration = FMath::Max(0.1f, M_ShotState.DurationSeconds);
	return Duration * FMath::SmoothStep(0.f, 1.f, FMath::Clamp(ShotSeconds / Duration, 0.f, 1.f));
}

float ARTSMenuBattleCamera::GetSubjectsSpread(const FVector& Centre) const
{
	using namespace RTSMenuBattleCameraPrivate;
	float Spread = 0.f;
	for (const TArray<TWeakObjectPtr<AActor>>* Side : {&M_GermanSubjects, &M_SovietSubjects})
	{
		for (const TWeakObjectPtr<AActor>& Unit : *Side)
		{
			if (GetIsAlive(Unit))
			{
				Spread = FMath::Max(Spread, FVector::Dist2D(Unit->GetActorLocation(), Centre));
			}
		}
	}
	return Spread;
}

float ARTSMenuBattleCamera::GetFramingDistance() const
{
	using namespace RTSMenuBattleCameraPrivate;
	const float BaseDistance = M_Arena->GetSettings().CameraDistance;
	return FMath::Max(BaseDistance * MinDistanceScale, FMath::Min(M_SmoothedSpread * SpreadToDistance, MaxFramingDistanceCm));
}

float ARTSMenuBattleCamera::GetFramingHeight() const
{
	const FRTSMenuBattleArenaSettings& Settings = M_Arena->GetSettings();
	// Same downward angle as the arena's base framing, at whatever distance the spread asks for.
	return Settings.CameraHeight * GetFramingDistance() / FMath::Max(1.f, Settings.CameraDistance);
}

FVector ARTSMenuBattleCamera::KeepAboveGround(const FVector& Location) const
{
	using namespace RTSMenuBattleCameraPrivate;
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return Location;
	}
	FHitResult GroundHit;
	const FVector TraceEnd = Location - FVector::UpVector * GroundTraceHalfHeightCm;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(MenuBattleCameraGround), false, this);
	// Searched from just above the camera, so a roof over it does not lift it on top; only a camera under the ground
	// (nothing below it) searches from high up.
	const bool bFoundBelow = World->LineTraceSingleByChannel(
		GroundHit, Location + FVector::UpVector * GroundSearchAboveCameraCm, TraceEnd, ECC_WorldStatic, QueryParams);
	if (not bFoundBelow && not World->LineTraceSingleByChannel(
		GroundHit, Location + FVector::UpVector * GroundTraceHalfHeightCm, TraceEnd, ECC_WorldStatic, QueryParams))
	{
		return Location;
	}
	const float MinZ = GroundHit.ImpactPoint.Z + MinGroundClearanceCm;
	return Location.Z >= MinZ ? Location : FVector(Location.X, Location.Y, MinZ);
}
