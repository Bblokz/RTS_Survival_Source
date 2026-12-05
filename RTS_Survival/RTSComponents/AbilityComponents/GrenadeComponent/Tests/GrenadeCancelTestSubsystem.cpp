// Copyright (C) Bas Blokzijl - All rights reserved.

#include "GrenadeCancelTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "GrenadeTestHelpers.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/GrenadeComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSGrenadeCancelTest, Log, All);

namespace GrenadeCancelTestPrivate
{
	const TCHAR* const ValidateSwitch = TEXT("GrenadeCancelValidate");
	const TCHAR* const LocationSwitch = TEXT("GrenadeCancelAt=");

	// A player squad known to carry a grenade component (the molotov).
	const TCHAR* const GrenadeSquadClassPath = TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	constexpr uint8 PlayerIndex = 1;
	const FVector NavSearchExtent(20000.f, 20000.f, 5000.f);

	constexpr double HudBuildSeconds = 5.0;
	constexpr double MaxStartSeconds = 60.0;
	constexpr float MaxSquadLoadSeconds = 60.f;
	constexpr int32 MinLivingSoldiers = 2;
	constexpr float SquadSettleSeconds = 3.f;
	// Long enough for the order to start and the squad to set off, far too short to reach the throw spot.
	constexpr float WalkSecondsBeforeCancel = 1.f;
	constexpr float SecondsAfterCancel = 1.f;
	constexpr float OutOfRangeExtraDistance = 2500.f;
	constexpr float InRangeFraction = 0.5f;
	constexpr float TargetTraceHeight = 1000.f;
	// Throw montage plus flight; the grenade must have left a hand by then.
	constexpr float MaxSecondsUntilGrenadeReleased = 8.f;

	bool GetIsGrenadeButton(const EAbilityID AbilityId)
	{
		return AbilityId == EAbilityID::IdThrowGrenade || AbilityId == EAbilityID::IdCancelThrowGrenade ||
			AbilityId == EAbilityID::IdGrenadesResupplying;
	}
}

bool UGrenadeCancelTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), GrenadeCancelTestPrivate::ValidateSwitch);
}

void UGrenadeCancelTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	RTSFunctionLibrary::PushModalDialogSuppression();
	bM_IsSuppressingErrorDialogs = true;
	EnterPhase(EGrenadeCancelTestPhase::WaitingForGameStart);
	UE_LOG(LogRTSGrenadeCancelTest, Display, TEXT("RTS_GRENADE_CANCEL_TEST started"));
}

void UGrenadeCancelTestSubsystem::Deinitialize()
{
	if (bM_IsSuppressingErrorDialogs)
	{
		RTSFunctionLibrary::PopModalDialogSuppression();
		bM_IsSuppressingErrorDialogs = false;
	}
	Super::Deinitialize();
}

void UGrenadeCancelTestSubsystem::Tick(float DeltaTime)
{
	if (M_Phase == EGrenadeCancelTestPhase::Inactive || M_Phase == EGrenadeCancelTestPhase::Done)
	{
		return;
	}
	if (M_Phase != EGrenadeCancelTestPhase::WaitingForGameStart)
	{
		FGrenadeTestHelpers::KeepGameRunning(*GetWorld(), M_PlayerController.Get());
	}
	switch (M_Phase)
	{
	case EGrenadeCancelTestPhase::WaitingForGameStart:
		TickWaitingForGameStart();
		break;
	case EGrenadeCancelTestPhase::WaitingForSquad:
		TickWaitingForSquad();
		break;
	case EGrenadeCancelTestPhase::WalkingThenCancelButton:
		TickWalkingThenCancel(false);
		break;
	case EGrenadeCancelTestPhase::AfterCancelButton:
		TickAfterCancel(EGrenadeCancelTestPhase::WalkingThenMoveOrder, TEXT("cancel button"));
		break;
	case EGrenadeCancelTestPhase::WalkingThenMoveOrder:
		TickWalkingThenCancel(true);
		break;
	case EGrenadeCancelTestPhase::AfterMoveOrder:
		TickAfterCancel(EGrenadeCancelTestPhase::ThrowingInRange, TEXT("move order"));
		break;
	case EGrenadeCancelTestPhase::ThrowingInRange:
		TickThrowingInRange();
		break;
	default:
		break;
	}
}

TStatId UGrenadeCancelTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGrenadeCancelTestSubsystem, STATGROUP_Tickables);
}

void UGrenadeCancelTestSubsystem::EnterPhase(const EGrenadeCancelTestPhase NewPhase)
{
	M_Phase = NewPhase;
	M_PhaseStartGameSeconds = IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() : 0.f;
	M_PhaseStartRealSeconds = FPlatformTime::Seconds();
}

float UGrenadeCancelTestSubsystem::GetGameSecondsInPhase() const
{
	return IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() - M_PhaseStartGameSeconds : 0.f;
}

void UGrenadeCancelTestSubsystem::Check(const bool bCondition, const TCHAR* Description, const FString& Details)
{
	M_FailedCheckCount += bCondition ? 0 : 1;
	UE_LOG(LogRTSGrenadeCancelTest, Display, TEXT("RTS_GRENADE_CANCEL_TEST check=%s %s %s"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), Description, *Details);
}

void UGrenadeCancelTestSubsystem::Finish()
{
	M_Phase = EGrenadeCancelTestPhase::Done;
	UE_LOG(LogRTSGrenadeCancelTest, Display, TEXT("RTS_GRENADE_CANCEL_TEST RESULT %s failed_checks=%d"),
	       M_FailedCheckCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FailedCheckCount);
	FPlatformMisc::RequestExit(false, TEXT("GrenadeCancelTest"));
}

void UGrenadeCancelTestSubsystem::TickWaitingForGameStart()
{
	using namespace GrenadeCancelTestPrivate;
	const double RealSecondsInPhase = FPlatformTime::Seconds() - M_PhaseStartRealSeconds;
	if (RealSecondsInPhase > MaxStartSeconds)
	{
		Check(false, TEXT("the game started on a spot with navmesh"));
		Finish();
		return;
	}
	if (RealSecondsInPhase < HudBuildSeconds || not FGrenadeTestHelpers::TryStartGame(*GetWorld(), M_PlayerController))
	{
		return;
	}
	if (not FGrenadeTestHelpers::FindTestSpot(*GetWorld(), LocationSwitch, M_TestLocation) ||
		not FGrenadeTestHelpers::ProjectOntoNavMesh(*GetWorld(), M_TestLocation, NavSearchExtent))
	{
		return;
	}
	M_Squad = Cast<ASquadController>(FGrenadeTestHelpers::SpawnUnitForPlayer(
		*GetWorld(), GrenadeSquadClassPath, FTransform(M_TestLocation), PlayerIndex));
	if (not M_Squad.IsValid())
	{
		Check(false, TEXT("grenade squad spawned"));
		Finish();
		return;
	}
	EnterPhase(EGrenadeCancelTestPhase::WaitingForSquad);
}

void UGrenadeCancelTestSubsystem::TickWaitingForSquad()
{
	using namespace GrenadeCancelTestPrivate;
	const bool bIsSquadReady = M_Squad.IsValid() && M_Squad->GetIsSquadFullyLoadedAndInitialized() &&
		FGrenadeTestHelpers::GetLivingSoldierCount(*M_Squad) >= MinLivingSoldiers;
	if (not bIsSquadReady || GetGameSecondsInPhase() < SquadSettleSeconds)
	{
		if (GetGameSecondsInPhase() > MaxSquadLoadSeconds)
		{
			Check(false, TEXT("the squad loaded its soldiers"));
			Finish();
		}
		return;
	}
	if (not IsValid(GetGrenadeComponent()))
	{
		Check(false, TEXT("the squad has a grenade component"));
		Finish();
		return;
	}
	LogCard(TEXT("start"));
	CheckReadyToThrow(TEXT("start"));
	if (not OrderThrowOutOfRange())
	{
		Finish();
		return;
	}
	EnterPhase(EGrenadeCancelTestPhase::WalkingThenCancelButton);
}

UGrenadeComponent* UGrenadeCancelTestSubsystem::GetGrenadeComponent() const
{
	return M_Squad.IsValid() ? M_Squad->FindComponentByClass<UGrenadeComponent>() : nullptr;
}

bool UGrenadeCancelTestSubsystem::OrderThrowOutOfRange()
{
	using namespace GrenadeCancelTestPrivate;
	const UGrenadeComponent* GrenadeComponent = GetGrenadeComponent();
	FVector Target = M_Squad->GetActorLocation() + FVector::UpVector * TargetTraceHeight +
		FVector::ForwardVector * (GrenadeComponent->GetThrowRange() + OutOfRangeExtraDistance);
	FGrenadeTestHelpers::DropToGround(*GetWorld(), Target);
	const ECommandQueueError OrderResult = M_Squad->ThrowGrenade(Target, true, GrenadeComponent->GetGrenadeAbilityType());
	Check(OrderResult == ECommandQueueError::NoError, TEXT("out-of-range grenade order accepted"),
	      FString::Printf(TEXT("result=%d target=%s"), static_cast<int32>(OrderResult), *Target.ToCompactString()));
	return OrderResult == ECommandQueueError::NoError;
}

void UGrenadeCancelTestSubsystem::TickWalkingThenCancel(const bool bCancelWithMoveOrder)
{
	using namespace GrenadeCancelTestPrivate;
	if (not M_Squad.IsValid() || GetGameSecondsInPhase() < WalkSecondsBeforeCancel)
	{
		return;
	}
	LogCard(TEXT("walking"));
	const bool bShowsCancel = M_Squad->GetUnitAbilityEntries().ContainsByPredicate(
		[](const FUnitAbilityEntry& Entry) { return Entry.AbilityId == EAbilityID::IdCancelThrowGrenade; });
	Check(bShowsCancel, TEXT("walking to the throw spot: the card shows the cancel button"));
	const EGrenadeAbilityType GrenadeType = GetGrenadeComponent()->GetGrenadeAbilityType();
	if (bCancelWithMoveOrder)
	{
		const ECommandQueueError Result = M_Squad->MoveToLocation(M_Squad->GetActorLocation(), true, FRotator::ZeroRotator);
		Check(Result == ECommandQueueError::NoError, TEXT("move order accepted"),
		      FString::Printf(TEXT("result=%d"), static_cast<int32>(Result)));
		EnterPhase(EGrenadeCancelTestPhase::AfterMoveOrder);
		return;
	}
	const ECommandQueueError Result = M_Squad->CancelThrowingGrenade(true, GrenadeType);
	Check(Result == ECommandQueueError::NoError, TEXT("cancel order accepted"),
	      FString::Printf(TEXT("result=%d"), static_cast<int32>(Result)));
	EnterPhase(EGrenadeCancelTestPhase::AfterCancelButton);
}

void UGrenadeCancelTestSubsystem::TickAfterCancel(const EGrenadeCancelTestPhase NextPhase, const TCHAR* CancelName)
{
	using namespace GrenadeCancelTestPrivate;
	if (not M_Squad.IsValid() || GetGameSecondsInPhase() < SecondsAfterCancel)
	{
		return;
	}
	LogCard(CancelName);
	CheckReadyToThrow(CancelName);
	if (NextPhase == EGrenadeCancelTestPhase::WalkingThenMoveOrder)
	{
		if (not OrderThrowOutOfRange())
		{
			Finish();
			return;
		}
		EnterPhase(NextPhase);
		return;
	}
	// Last: a real throw in range, which must leave a hand and put the grenade on cooldown.
	const UGrenadeComponent* GrenadeComponent = GetGrenadeComponent();
	FVector Target = M_Squad->GetActorLocation() + FVector::UpVector * TargetTraceHeight +
		FVector::ForwardVector * GrenadeComponent->GetThrowRange() * InRangeFraction;
	FGrenadeTestHelpers::DropToGround(*GetWorld(), Target);
	const ECommandQueueError Result = M_Squad->ThrowGrenade(Target, true, GrenadeComponent->GetGrenadeAbilityType());
	Check(Result == ECommandQueueError::NoError, TEXT("in-range grenade order after the cancels accepted"),
	      FString::Printf(TEXT("result=%d"), static_cast<int32>(Result)));
	EnterPhase(NextPhase);
}

void UGrenadeCancelTestSubsystem::TickThrowingInRange()
{
	using namespace GrenadeCancelTestPrivate;
	bool bIsGrenadeReleased = false;
	for (TActorIterator<AGrenadeActor> It(GetWorld()); It; ++It)
	{
		const EGrenadeActorState State = It->GetGrenadeState();
		bIsGrenadeReleased |= State == EGrenadeActorState::Flying || State == EGrenadeActorState::Fusing ||
			State == EGrenadeActorState::Burning;
	}
	const bool bIsTimedOut = GetGameSecondsInPhase() > MaxSecondsUntilGrenadeReleased;
	if (not bIsGrenadeReleased && not bIsTimedOut)
	{
		return;
	}
	LogCard(TEXT("in-range throw"));
	Check(bIsGrenadeReleased, TEXT("in-range throw: a grenade left a hand"),
	      FString::Printf(TEXT("after %.1f s"), GetGameSecondsInPhase()));
	const UGrenadeComponent* GrenadeComponent = GetGrenadeComponent();
	Check(IsValid(GrenadeComponent) && not GrenadeComponent->GetCanThrowGrenadeNow(),
	      TEXT("in-range throw: the squad cannot throw again until the cooldown ends"));
	Finish();
}

void UGrenadeCancelTestSubsystem::LogCard(const TCHAR* Moment) const
{
	const UGrenadeComponent* GrenadeComponent = GetGrenadeComponent();
	FString Card;
	for (const FUnitAbilityEntry& Entry : M_Squad->GetUnitAbilityEntries())
	{
		if (GrenadeCancelTestPrivate::GetIsGrenadeButton(Entry.AbilityId))
		{
			Card += FString::Printf(TEXT(" [%s type=%d cd=%d/%d]"), *Global_GetAbilityIDAsString(Entry.AbilityId),
			                        Entry.CustomType, Entry.CooldownRemaining, Entry.CooldownDuration);
		}
	}
	UE_LOG(LogRTSGrenadeCancelTest, Display, TEXT("RTS_GRENADE_CANCEL_TEST card at %s:%s can_throw_now=%d"), Moment,
	       *Card, IsValid(GrenadeComponent) && GrenadeComponent->GetCanThrowGrenadeNow());
}

void UGrenadeCancelTestSubsystem::CheckReadyToThrow(const TCHAR* CancelName)
{
	int32 GrenadeButtonCount = 0;
	const FUnitAbilityEntry* ThrowEntry = nullptr;
	const TArray<FUnitAbilityEntry> Card = M_Squad->GetUnitAbilityEntries();
	for (const FUnitAbilityEntry& Entry : Card)
	{
		GrenadeButtonCount += GrenadeCancelTestPrivate::GetIsGrenadeButton(Entry.AbilityId) ? 1 : 0;
		ThrowEntry = Entry.AbilityId == EAbilityID::IdThrowGrenade ? &Entry : ThrowEntry;
	}
	Check(GrenadeButtonCount == 1 && ThrowEntry != nullptr,
	      *FString::Printf(TEXT("after %s: exactly one grenade button, the throw button"), CancelName),
	      FString::Printf(TEXT("grenade buttons=%d"), GrenadeButtonCount));
	Check(ThrowEntry != nullptr && ThrowEntry->CooldownRemaining == 0,
	      *FString::Printf(TEXT("after %s: the throw button is not on cooldown"), CancelName),
	      FString::Printf(TEXT("cooldown remaining=%d"), ThrowEntry ? ThrowEntry->CooldownRemaining : -1));
	const UGrenadeComponent* GrenadeComponent = GetGrenadeComponent();
	Check(IsValid(GrenadeComponent) && GrenadeComponent->GetCanThrowGrenadeNow(),
	      *FString::Printf(TEXT("after %s: the squad can throw now"), CancelName));
}

#else

bool UGrenadeCancelTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UGrenadeCancelTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
}

void UGrenadeCancelTestSubsystem::Deinitialize()
{
	Super::Deinitialize();
}

void UGrenadeCancelTestSubsystem::Tick(float DeltaTime)
{
}

TStatId UGrenadeCancelTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGrenadeCancelTestSubsystem, STATGROUP_Tickables);
}

#endif
