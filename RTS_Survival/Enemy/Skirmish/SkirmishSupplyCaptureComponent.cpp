#include "SkirmishSupplyCaptureComponent.h"
#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"

// The enemy controller headers are not self-contained: these engine types must come first.
#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "EngineUtils.h"
#include "SkirmishBaseDefenseComponent.h"
#include "SkirmishEnemyController.h"
#include "SkirmishUnitOrders.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "TimerManager.h"

const FName SkirmishSupplyCapture::CapturerTag(TEXT("SkirmishSupplyCapturer"));

namespace SkirmishSupplyCaptureConstants
{
	constexpr float UpdateIntervalSeconds = 5.f;
	// Before the first scout and search patrol (10 s) take the starting units: the nearest point is worth one of them.
	constexpr float FirstUpdateDelaySeconds = 6.f;
	constexpr double RefreshIntervalSeconds = 30.0;
	// Units out capturing at the same time; the rest of the pool stays free to attack and defend.
	constexpr int32 MaxConcurrentCaptures = 2;
	// From the order: walk there, lower a foreign flag and raise the own one, with time to fight for it.
	constexpr double CaptureTimeoutSeconds = 240.0;
	constexpr double RetryAfterFailureSeconds = 60.0;
	// Where the capturer is sent, as fractions of the capture radius around the point: first well inside, else
	// (the point's own footprint has no navmesh) anywhere inside.
	constexpr double StandExtentFraction = 0.35;
	constexpr double WideStandExtentFraction = 0.7;
	// An idle capturer further out than this fraction of the radius stopped short and is sent again.
	constexpr double OutsideRadiusFraction = 0.9;
	constexpr int32 MaxReorders = 3;
}

namespace
{
	bool GetIsHeldBySide(const ASupplyPoint& SupplyPoint, const int32 Player)
	{
		const int32 PointOwner = SupplyPoint.GetOwningPlayer();
		return PointOwner == Player || (FRTSPlayers::IsValidPlayer(PointOwner) && FRTSPlayers::AreAllied(PointOwner, Player));
	}

	ESkirmishOrderResult SendCapturerToPoint(AActor& Capturer, const ASupplyPoint& SupplyPoint)
	{
		using namespace SkirmishSupplyCaptureConstants;
		const double CaptureRadius = SupplyPoint.GetSupplyPointSettings().CaptureRadius;
		const FVector PointLocation = SupplyPoint.GetActorLocation();
		const ESkirmishOrderResult Result = SkirmishUnitOrders::IssueAttackMove(
			Capturer, PointLocation, CaptureRadius * StandExtentFraction);
		if (Result != ESkirmishOrderResult::OffNavmesh)
		{
			return Result;
		}
		return SkirmishUnitOrders::IssueAttackMove(Capturer, PointLocation, CaptureRadius * WideStandExtentFraction);
	}

	/** The free unit to send: the nearest squad, else the nearest vehicle. */
	AActor* PickCapturer(const TArray<AActor*>& FreeUnits, const FVector& PointLocation)
	{
		AActor* BestUnit = nullptr;
		bool bBestIsSquad = false;
		double BestDistanceSquared = TNumericLimits<double>::Max();
		for (AActor* Unit : FreeUnits)
		{
			if (not IsValid(Unit))
			{
				continue;
			}
			const bool bIsSquad = Unit->IsA<ASquadController>();
			const double DistanceSquared = FVector::DistSquared2D(SkirmishUnitOrders::GetUnitLocation(*Unit), PointLocation);
			const bool bBetterKind = bIsSquad && not bBestIsSquad;
			const bool bSameKindCloser = bIsSquad == bBestIsSquad && DistanceSquared < BestDistanceSquared;
			if (bBetterKind || bSameKindCloser)
			{
				BestUnit = Unit;
				bBestIsSquad = bIsSquad;
				BestDistanceSquared = DistanceSquared;
			}
		}
		return BestUnit;
	}
}

void USkirmishSupplyCaptureComponent::BeginPlay()
{
	Super::BeginPlay();
	UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	using namespace SkirmishSupplyCaptureConstants;
	World->GetTimerManager().SetTimer(M_UpdateTimer, this, &USkirmishSupplyCaptureComponent::UpdateCapture,
	                                  UpdateIntervalSeconds, true, FirstUpdateDelaySeconds);
}

void USkirmishSupplyCaptureComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_UpdateTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void USkirmishSupplyCaptureComponent::UpdateCapture()
{
	if (FCoopEnemyPolicy::AppliesTo(this) && not FCoopEnemyPolicy::Active->War())
	{
		return;
	}
	const ASkirmishEnemyController* const Controller = Cast<ASkirmishEnemyController>(GetOwner());
	UEnemyDirectControlComponent* const DirectControl = IsValid(Controller)
		                                                    ? Controller->GetEnemyDirectControlComponent()
		                                                    : nullptr;
	if (not IsValid(DirectControl))
	{
		return;
	}
	const int32 Player = Controller->GetControlledPlayer();
	if (GetWorld()->GetTimeSeconds() >= M_NextRefreshAt)
	{
		RefreshSupplyPoints(Player);
	}
	if (M_SupplyPoints.IsEmpty())
	{
		return;
	}
	for (int32 AssignmentIndex = M_Assignments.Num() - 1; AssignmentIndex >= 0; --AssignmentIndex)
	{
		if (TryFinishAssignment(M_Assignments[AssignmentIndex], *DirectControl, Player))
		{
			M_Assignments.RemoveAtSwap(AssignmentIndex);
		}
	}
	// No unit leaves for a flag while the base defence holds units home.
	const USkirmishBaseDefenseComponent* const BaseDefense = Controller->FindComponentByClass<USkirmishBaseDefenseComponent>();
	const bool bIsHeldHome = IsValid(BaseDefense) && BaseDefense->GetIsHoldingUnitsHome();
	if (bIsHeldHome || M_Assignments.Num() >= SkirmishSupplyCaptureConstants::MaxConcurrentCaptures)
	{
		return;
	}
	ASupplyPoint* const SupplyPoint = FindPointToCapture(Controller->GetActorLocation(), Player);
	if (IsValid(SupplyPoint))
	{
		TryStartCapture(*Controller, *DirectControl, *SupplyPoint);
	}
}

void USkirmishSupplyCaptureComponent::RefreshSupplyPoints(const int32 Player)
{
	M_NextRefreshAt = GetWorld()->GetTimeSeconds() + SkirmishSupplyCaptureConstants::RefreshIntervalSeconds;
	for (TActorIterator<ASupplyPoint> It(GetWorld()); It; ++It)
	{
		ASupplyPoint* const SupplyPoint = *It;
		if (not IsValid(SupplyPoint) || M_SupplyPoints.Contains(SupplyPoint))
		{
			continue;
		}
		M_SupplyPoints.Add(SupplyPoint);
		FSupplyPointSettings Settings = SupplyPoint->GetSupplyPointSettings();
		const bool bWasHumanOnly = not Settings.bEnemyCanCapture;
		if (bWasHumanOnly)
		{
			Settings.bEnemyCanCapture = true;
			SupplyPoint->SetSupplyPointSettings(Settings);
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_SUPPLY player=%d found point=%s owner=%d at=(%.0f,%.0f) ai_capture_enabled=%d"),
		       Player, *SupplyPoint->GetName(), SupplyPoint->GetOwningPlayer(), SupplyPoint->GetActorLocation().X,
		       SupplyPoint->GetActorLocation().Y, bWasHumanOnly ? 1 : 0);
	}
	M_SupplyPoints.RemoveAll([](const TWeakObjectPtr<ASupplyPoint>& SupplyPoint)
	{
		return not SupplyPoint.IsValid();
	});
}

bool USkirmishSupplyCaptureComponent::TryFinishAssignment(FSkirmishSupplyCaptureAssignment& Assignment,
	UEnemyDirectControlComponent& DirectControl, const int32 Player)
{
	using namespace SkirmishSupplyCaptureConstants;
	const double Now = GetWorld()->GetTimeSeconds();
	ASupplyPoint* const SupplyPoint = Assignment.SupplyPoint.Get();
	AActor* const Capturer = Assignment.Capturer.Get();
	const bool bCapturerAlive = RTSFunctionLibrary::RTSIsValid(Capturer);
	if (not IsValid(SupplyPoint))
	{
		ReleaseCapturer(bCapturerAlive ? Capturer : nullptr, DirectControl);
		return true;
	}
	const TCHAR* Outcome = nullptr;
	if (GetIsHeldBySide(*SupplyPoint, Player))
	{
		Outcome = TEXT("captured");
		++M_PointsCapturedCount;
	}
	else if (not bCapturerAlive)
	{
		Outcome = TEXT("capturer_lost");
		M_RetryAfter.Add(SupplyPoint, Now + RetryAfterFailureSeconds);
	}
	else if (Now - Assignment.OrderedAt > CaptureTimeoutSeconds || Assignment.ReorderCount > MaxReorders)
	{
		Outcome = TEXT("gave_up");
		M_RetryAfter.Add(SupplyPoint, Now + RetryAfterFailureSeconds);
	}
	if (not Outcome)
	{
		KeepCapturerInRadius(Assignment);
		return false;
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_SUPPLY player=%d %s point=%s unit=%s after=%.0fs owner=%d progress=%.2f"),
	       Player, Outcome, *SupplyPoint->GetName(), *GetNameSafe(Capturer), Now - Assignment.OrderedAt,
	       SupplyPoint->GetOwningPlayer(), SupplyPoint->GetCaptureProgress());
	ReleaseCapturer(bCapturerAlive ? Capturer : nullptr, DirectControl);
	return true;
}

void USkirmishSupplyCaptureComponent::KeepCapturerInRadius(FSkirmishSupplyCaptureAssignment& Assignment) const
{
	AActor* const Capturer = Assignment.Capturer.Get();
	const ASupplyPoint* const SupplyPoint = Assignment.SupplyPoint.Get();
	ICommands* const Commands = Cast<ICommands>(Capturer);
	if (not Commands || not IsValid(SupplyPoint) || not Commands->GetIsUnitIdle())
	{
		return;
	}
	const double Distance = FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Capturer), SupplyPoint->GetActorLocation());
	const double CaptureRadius = SupplyPoint->GetSupplyPointSettings().CaptureRadius;
	if (Distance <= CaptureRadius * SkirmishSupplyCaptureConstants::OutsideRadiusFraction)
	{
		return;
	}
	++Assignment.ReorderCount;
	const ESkirmishOrderResult Result = SendCapturerToPoint(*Capturer, *SupplyPoint);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_SUPPLY unit=%s stopped %.0f cm from point=%s (radius %.0f): sent again, %s"),
	       *Capturer->GetName(), Distance, *SupplyPoint->GetName(), CaptureRadius, SkirmishUnitOrders::ToString(Result));
}

ASupplyPoint* USkirmishSupplyCaptureComponent::FindPointToCapture(const FVector& From, const int32 Player) const
{
	const double Now = GetWorld()->GetTimeSeconds();
	ASupplyPoint* NearestPoint = nullptr;
	double NearestDistanceSquared = TNumericLimits<double>::Max();
	for (const TWeakObjectPtr<ASupplyPoint>& KnownPoint : M_SupplyPoints)
	{
		ASupplyPoint* const SupplyPoint = KnownPoint.Get();
		if (not IsValid(SupplyPoint) || GetIsHeldBySide(*SupplyPoint, Player))
		{
			continue;
		}
		const double* const RetryAfter = M_RetryAfter.Find(KnownPoint);
		const bool bIsAssigned = M_Assignments.ContainsByPredicate([SupplyPoint](const FSkirmishSupplyCaptureAssignment& Assignment)
		{
			return Assignment.SupplyPoint.Get() == SupplyPoint;
		});
		const double DistanceSquared = FVector::DistSquared2D(From, SupplyPoint->GetActorLocation());
		if (bIsAssigned || (RetryAfter && Now < *RetryAfter) || DistanceSquared >= NearestDistanceSquared)
		{
			continue;
		}
		NearestDistanceSquared = DistanceSquared;
		NearestPoint = SupplyPoint;
	}
	return NearestPoint;
}

bool USkirmishSupplyCaptureComponent::TryStartCapture(const ASkirmishEnemyController& Controller,
	UEnemyDirectControlComponent& DirectControl, ASupplyPoint& SupplyPoint)
{
	const int32 Player = Controller.GetControlledPlayer();
	const TArray<AActor*> FreeUnits = SkirmishUnitOrders::GetFreePoolUnits(DirectControl, Player);
	AActor* const Capturer = PickCapturer(FreeUnits, SupplyPoint.GetActorLocation());
	if (not IsValid(Capturer))
	{
		return false;
	}
	const ESkirmishOrderResult Result = SendCapturerToPoint(*Capturer, SupplyPoint);
	if (Result != ESkirmishOrderResult::Issued)
	{
		M_RetryAfter.Add(&SupplyPoint, GetWorld()->GetTimeSeconds() + SkirmishSupplyCaptureConstants::RetryAfterFailureSeconds);
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_SUPPLY player=%d capture failed point=%s unit=%s reason=%s"), Player,
		       *SupplyPoint.GetName(), *Capturer->GetName(), SkirmishUnitOrders::ToString(Result));
		return false;
	}
	// Out of the pool and tagged while it stands at the point: it comes back through ReleaseCapturer.
	DirectControl.DeregisterDirectControlUnit(Capturer);
	Capturer->Tags.AddUnique(SkirmishSupplyCapture::CapturerTag);
	FSkirmishSupplyCaptureAssignment& Assignment = M_Assignments.AddDefaulted_GetRef();
	Assignment.SupplyPoint = &SupplyPoint;
	Assignment.Capturer = Capturer;
	Assignment.OrderedAt = GetWorld()->GetTimeSeconds();
	++M_CaptureOrderCount;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_SUPPLY player=%d capture point=%s owner=%d unit=%s at=(%.0f,%.0f)"), Player,
	       *SupplyPoint.GetName(), SupplyPoint.GetOwningPlayer(), *Capturer->GetName(), SupplyPoint.GetActorLocation().X,
	       SupplyPoint.GetActorLocation().Y);
	return true;
}

void USkirmishSupplyCaptureComponent::ReleaseCapturer(AActor* Capturer, UEnemyDirectControlComponent& DirectControl) const
{
	if (not IsValid(Capturer))
	{
		return;
	}
	Capturer->Tags.Remove(SkirmishSupplyCapture::CapturerTag);
	DirectControl.RegisterDirectControlUnit(Capturer);
}
