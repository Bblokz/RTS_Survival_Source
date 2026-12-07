// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FieldTrenchSellTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Buildings/FieldTrench/Anchors/FieldTrenchAnchorComponent.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorldSubsystem.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/SellMode/RTSSellRules.h"
#include "RTS_Survival/Player/SquadMovePreview/SquadMovePreviewComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSFieldTrenchSellTest, Log, All);

namespace FieldTrenchSellTestPrivate
{
	constexpr int32 PlayerOwnedTeam = 1;
	// Digging is not what is tested; the trenches are dug fast.
	constexpr float FastDigSecondsPerMetre = 0.02f;
	constexpr float DigTimeoutSeconds = 30.f;
	constexpr float SquadTimeoutSeconds = 60.f;
	// Once the first soldier is in, the rest of the squad gets this long to settle.
	constexpr float SquadSettleSeconds = 8.f;
	// After a sale: the cover is read again the next tick; the soldiers then react within the cover loss tolerance.
	constexpr float AfterSaleSettleSeconds = 3.f;
	constexpr float EvictionTimeoutSeconds = 15.f;
	// A soldier that walks this far after the order back in has obeyed it.
	constexpr float MinObeyMoveCm = 150.f;
	constexpr float ObeyTimeoutSeconds = 20.f;
	constexpr int32 MaxLastStretchSales = 30;
	constexpr int32 FramesBeforeExit = 3;
	// What one piece costs here; paid while digging, a quarter of it is lost when the piece is sold.
	constexpr int32 RadixitePerPiece = 4;
	constexpr int32 StartingRadixite = 400;
	constexpr float PortToleranceCm = 5.f;
	constexpr float PortYawToleranceDegrees = 5.f;
	constexpr float SocketToleranceCm = 5.f;
	// A soldier who left his cover stands on the navigation mesh, not in the air where his socket was.
	constexpr float MaximumOffNavigationCm = 60.f;
	const FVector NavigationProjectionExtent(500.f, 500.f, 1000.f);
	// Where the trench may go, beside a player squad.
	const FVector TrenchOffsetsFromSquad[] = {
		FVector(600.f, -300.f, 0.f), FVector(-600.f, -300.f, 0.f), FVector(600.f, -1500.f, 0.f),
		FVector(-600.f, -1500.f, 0.f), FVector(1500.f, -300.f, 0.f), FVector(-1500.f, -300.f, 0.f)
	};
	// Along +Y from the start: a cap, five straights, a cap; about 22 m.
	const EFieldTrenchPiece MainTrenchStraights[] = {
		EFieldTrenchPiece::Straight_500_A, EFieldTrenchPiece::Straight_250_A, EFieldTrenchPiece::Straight_500_A,
		EFieldTrenchPiece::Straight_250_A, EFieldTrenchPiece::Straight_500_A
	};
	constexpr float TrenchYaw = 90.f;

	bool GetDoPortsJoin(const FFieldTrenchOpenPort& PortA, const FFieldTrenchOpenPort& PortB)
	{
		return FVector2D::Distance(PortA.Location, PortB.Location) <= PortToleranceCm &&
			FMath::Abs(FRotator::NormalizeAxis(PortA.Yaw - PortB.Yaw - 180.f)) <= PortYawToleranceDegrees;
	}

	TArray<FFieldTrenchOpenPort> GetPlacedPorts(const FFieldTrenchPiecePlacement& Placement)
	{
		TArray<FFieldTrenchOpenPort> Ports;
		const int32 PortCount = FieldTrenchLayout::GetPieceDefinition(Placement.Piece).Ports.Num();
		for (int32 PortIndex = 0; PortIndex < PortCount; ++PortIndex)
		{
			if (const TOptional<FFieldTrenchOpenPort> Port = FieldTrenchLayout::GetPlacedPort(Placement, PortIndex))
			{
				Ports.Add(Port.GetValue());
			}
		}
		return Ports;
	}

	bool GetIsFullyDug(const ARTSFieldTrench* Trench)
	{
		return IsValid(Trench) && Trench->GetPieceCount() > 0 && Trench->GetBuiltPieceCount() == Trench->GetPieceCount();
	}

	bool TryProjectToNavigation(UWorld& World, const FVector& Location, FVector& OutLocation)
	{
		UNavigationSystemV1* NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		FNavLocation Projected;
		if (not IsValid(NavigationSystem) ||
			not NavigationSystem->ProjectPointToNavigation(Location, Projected, NavigationProjectionExtent))
		{
			return false;
		}
		OutLocation = Projected.Location;
		return true;
	}

	/** @return Whether the soldier holds a stand-up point of this trench and is protected there. */
	bool GetIsProtectedInTrench(ASquadUnit& Soldier, const URTSCoverFinderWorldSubsystem& CoverSubsystem,
	                            const AActor& Trench)
	{
		const FSquadUnitCoverRuntimeState& CoverState = Soldier.GetCoverRuntimeState();
		return Soldier.IsUnitAlive() && Soldier.GetIsOccupyingCover() &&
			CoverState.State == ESquadUnitCoverState::Protected &&
			CoverState.AssignedCoverPoint.CoverType == ERTSCoverType::TrenchStandUp &&
			CoverSubsystem.ResolveBlockingProvider(CoverState.AssignedCoverPoint) == &Trench;
	}

	/** @return The piece mesh of the trench that has a socket on this spot; null when none has. */
	UPrimitiveComponent* FindPieceWithSocketAt(const ARTSFieldTrench& Trench, const FVector& SocketLocation)
	{
		for (const FFieldTrenchPieceRuntime& Piece : Trench.GetPieces())
		{
			if (not IsValid(Piece.Component))
			{
				continue;
			}
			for (const FName& SocketName : Piece.Component->GetAllSocketNames())
			{
				if (FVector::Dist(Piece.Component->GetSocketLocation(SocketName), SocketLocation) <= SocketToleranceCm)
				{
					return Piece.Component;
				}
			}
		}
		return nullptr;
	}

	int32 CountPieces(const ARTSFieldTrench& Trench, const EFieldTrenchPiece PieceType)
	{
		return Trench.GetPieces().FilterByPredicate([PieceType](const FFieldTrenchPieceRuntime& Piece)
		{
			return Piece.Placement.Piece == PieceType;
		}).Num();
	}
}

bool UFieldTrenchSellTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld() &&
		FParse::Param(FCommandLine::Get(), TEXT("FieldTrenchSellValidate"));
}

TStatId UFieldTrenchSellTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldTrenchSellTestSubsystem, STATGROUP_Tickables);
}

void UFieldTrenchSellTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	++M_CheckCount;
	M_FailedCheckCount += bCondition ? 0 : 1;
	UE_LOG(LogRTSFieldTrenchSellTest, Display, TEXT("RTS_FIELD_TRENCH_SELL_TEST check=%s %s %s"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), *Description, *Details);
}

void UFieldTrenchSellTestSubsystem::EnterStep(const EFieldTrenchSellTestStep NewStep)
{
	M_Step = NewStep;
	M_StepStartSeconds = GetWorld()->GetTimeSeconds();
	bM_HasSoldInStep = false;
}

float UFieldTrenchSellTestSubsystem::GetStepSeconds() const
{
	return GetWorld()->GetTimeSeconds() - M_StepStartSeconds;
}

void UFieldTrenchSellTestSubsystem::Finish(const FString& Reason)
{
	if (not Reason.IsEmpty())
	{
		Check(false, TEXT("test_ran_to_the_end"), Reason);
	}
	UE_LOG(LogRTSFieldTrenchSellTest, Display,
	       TEXT("RTS_FIELD_TRENCH_SELL_TEST RESULT %s checks=%d failed=%d map=%s"),
	       M_FailedCheckCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_CheckCount, M_FailedCheckCount,
	       *GetWorld()->GetName());
	M_Step = EFieldTrenchSellTestStep::Finished;
	M_ExitFramesLeft = FieldTrenchSellTestPrivate::FramesBeforeExit;
}

void UFieldTrenchSellTestSubsystem::Tick(const float DeltaTime)
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	if (M_Step == EFieldTrenchSellTestStep::Finished)
	{
		if (M_ExitFramesLeft >= 0 && --M_ExitFramesLeft < 0)
		{
			FPlatformMisc::RequestExit(false, TEXT("FieldTrenchSellValidate"));
		}
		return;
	}
	URTSCoverFinderWorldSubsystem* CoverSubsystem = World->GetSubsystem<URTSCoverFinderWorldSubsystem>();
	if (not IsValid(CoverSubsystem))
	{
		Finish(TEXT("no cover finder in this world"));
		return;
	}
	switch (M_Step)
	{
	case EFieldTrenchSellTestStep::WaitingForCoverScan:
		TickWaitingForCoverScan(*CoverSubsystem);
		return;
	case EFieldTrenchSellTestStep::DiggingMainTrench:
		TickDiggingMainTrench();
		return;
	case EFieldTrenchSellTestStep::DiggingJoinedTrench:
		TickDiggingJoinedTrench(*CoverSubsystem);
		return;
	case EFieldTrenchSellTestStep::WaitingForSquadInTrench:
		TickWaitingForSquadInTrench(*CoverSubsystem);
		return;
	case EFieldTrenchSellTestStep::CheckingEmptyPieceSale:
		TickCheckingEmptyPieceSale(*CoverSubsystem);
		return;
	case EFieldTrenchSellTestStep::CheckingOccupiedPieceSale:
		TickCheckingOccupiedPieceSale(*CoverSubsystem);
		return;
	case EFieldTrenchSellTestStep::WaitingForSquadToObey:
		TickWaitingForSquadToObey(*CoverSubsystem);
		return;
	case EFieldTrenchSellTestStep::CheckingJoinedEndSale:
		TickCheckingJoinedEndSale();
		return;
	case EFieldTrenchSellTestStep::CheckingEndCapSale:
		TickCheckingEndCapSale();
		return;
	case EFieldTrenchSellTestStep::SellingLastStretches:
		TickSellingLastStretches();
		return;
	default:
		return;
	}
}

void UFieldTrenchSellTestSubsystem::TickWaitingForCoverScan(URTSCoverFinderWorldSubsystem& CoverSubsystem)
{
	// The map boots paused behind the start-game widget.
	ACPPController* PlayerController = FRTS_Statics::GetRTSController(GetWorld());
	if (IsValid(PlayerController) && PlayerController->GetIsGameOnPause())
	{
		PlayerController->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	if (not CoverSubsystem.GetHasCompletedFullScan())
	{
		return;
	}
	if (not SpawnMainTrench())
	{
		Finish(TEXT("the main trench could not be laid"));
		return;
	}
	EnterStep(EFieldTrenchSellTestStep::DiggingMainTrench);
}

bool UFieldTrenchSellTestSubsystem::SpawnMainTrench()
{
	using namespace FieldTrenchSellTestPrivate;
	UWorld& World = *GetWorld();
	// Taken by where they stand: a cooked build iterates actors in another order.
	TArray<ASquadController*> PlayerSquads;
	for (TActorIterator<ASquadController> SquadIterator(&World); SquadIterator; ++SquadIterator)
	{
		const URTSComponent* RTSComponent = IsValid(*SquadIterator) ? SquadIterator->GetRTSComponent() : nullptr;
		if (IsValid(RTSComponent) && RTSComponent->GetOwningPlayer() == PlayerOwnedTeam &&
			USquadMovePreviewComponent::GetCanPlanForSquads({*SquadIterator}))
		{
			PlayerSquads.Add(*SquadIterator);
		}
	}
	PlayerSquads.Sort([](const ASquadController& A, const ASquadController& B)
	{
		const FVector LocationA = A.GetActorLocation();
		const FVector LocationB = B.GetActorLocation();
		return LocationA.X != LocationB.X ? LocationA.X < LocationB.X : LocationA.Y < LocationB.Y;
	});
	FVector TrenchStart = FVector::ZeroVector;
	for (ASquadController* Squad : PlayerSquads)
	{
		for (const FVector& Offset : TrenchOffsetsFromSquad)
		{
			FVector TrenchEnd;
			const FVector Start = Squad->GetActorLocation() + Offset;
			if (TryProjectToNavigation(World, Start, TrenchStart) &&
				TryProjectToNavigation(World, TrenchStart + FVector(0.f, 2200.f, 0.f), TrenchEnd) &&
				FVector::Dist2D(TrenchEnd, TrenchStart + FVector(0.f, 2200.f, 0.f)) < 50.f)
			{
				M_Squad = Squad;
				break;
			}
		}
		if (M_Squad.IsValid())
		{
			break;
		}
	}
	Check(M_Squad.IsValid(), TEXT("player_squad_with_ground_for_a_trench"),
	      FString::Printf(TEXT("squads=%d"), PlayerSquads.Num()));
	if (not M_Squad.IsValid())
	{
		return false;
	}
	M_AliveSoldiersAtStart = CountAliveSquadSoldiers();
	if (UPlayerResourceManager* ResourceManager = FRTS_Statics::GetPlayerResourceManager(&World))
	{
		ResourceManager->RefundCosts(TMap<ERTSResourceType, int32>{{ERTSResourceType::Resource_Radixite, StartingRadixite}});
	}
	TArray<FFieldTrenchPiecePlacement> Pieces;
	FFieldTrenchOpenPort OpenPort;
	OpenPort.Location = FVector2D(TrenchStart);
	// The start cap joins a port facing back out of the trench.
	OpenPort.Yaw = FRotator::NormalizeAxis(TrenchYaw + 180.f);
	FFieldTrenchOpenPort UnusedExit;
	FieldTrenchLayout::PlacePieceOnPort(EFieldTrenchPiece::End, 0, OpenPort, Pieces.AddDefaulted_GetRef(), UnusedExit);
	OpenPort.Yaw = TrenchYaw;
	for (const EFieldTrenchPiece Straight : MainTrenchStraights)
	{
		FieldTrenchLayout::PlacePieceOnPort(Straight, 0, OpenPort, Pieces.AddDefaulted_GetRef(), OpenPort);
	}
	FieldTrenchLayout::PlacePieceOnPort(EFieldTrenchPiece::End, 0, OpenPort, Pieces.AddDefaulted_GetRef(), UnusedExit);
	for (FFieldTrenchPiecePlacement& Piece : Pieces)
	{
		Piece.Location.Z = TrenchStart.Z;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARTSFieldTrench* Trench = World.SpawnActor<ARTSFieldTrench>(
		ARTSFieldTrench::StaticClass(), FTransform(TrenchStart), SpawnParameters);
	Check(IsValid(Trench), TEXT("main_trench_spawned"));
	if (not IsValid(Trench))
	{
		return false;
	}
	M_Trench = Trench;
	Trench->SetDigSecondsPerMetre(FastDigSecondsPerMetre);
	// A map without storage cannot hold the radixite: the trench is then dug for free and refunds nothing.
	TMap<ERTSResourceType, int32> CostPerPiece;
	const bool bCanPay = GetPlayerRadixite() >= RadixitePerPiece * Pieces.Num();
	if (bCanPay)
	{
		CostPerPiece.Add(ERTSResourceType::Resource_Radixite, RadixitePerPiece);
	}
	UE_LOG(LogRTSFieldTrenchSellTest, Display, TEXT("RTS_FIELD_TRENCH_SELL_TEST radixite=%d paid_trench=%d"),
	       GetPlayerRadixite(), bCanPay ? 1 : 0);
	Trench->StartConstruction(Pieces, PlayerOwnedTeam, CostPerPiece);
	UE_LOG(LogRTSFieldTrenchSellTest, Display, TEXT("RTS_FIELD_TRENCH_SELL_TEST main trench at %s pieces=%d squad=%s"),
	       *TrenchStart.ToCompactString(), Pieces.Num(), *GetNameSafe(M_Squad.Get()));

	// While the main trench is still dug it cannot be sold from.
	if (Trench->GetPieceCount() > 1)
	{
		const FRTSSellQuote DiggingQuote = RTSSellRules::MakeQuote(Trench, Trench->GetPieces()[1].Component.Get());
		Check(DiggingQuote.Kind == ERTSSellTargetKind::FieldTrenchPiece &&
		      DiggingQuote.Refusal == ERTSSellRefusal::UnderConstruction, TEXT("trench_being_dug_is_refused"),
		      FString::Printf(TEXT("kind=%d refusal=%d"), static_cast<int32>(DiggingQuote.Kind),
		                      static_cast<int32>(DiggingQuote.Refusal)));
	}
	// A trench nobody dug (set up by script, as a level's) is no player structure.
	ARTSFieldTrench* ScriptTrench = World.SpawnActor<ARTSFieldTrench>(
		ARTSFieldTrench::StaticClass(), FTransform(TrenchStart), SpawnParameters);
	if (IsValid(ScriptTrench))
	{
		const int32 ScriptPiece = ScriptTrench->AddBuiltPiece(Pieces[1]);
		const FRTSSellQuote ScriptQuote = RTSSellRules::MakeQuote(
			RTSSellRules::ResolveSellTarget(ScriptTrench), ScriptTrench->GetPieces()[ScriptPiece].Component.Get());
		Check(not ScriptQuote.GetIsSellable() && not ScriptQuote.GetIsPlayerStructure(),
		      TEXT("trench_without_owner_is_not_sellable"));
		ScriptTrench->Destroy();
	}
	return true;
}

void UFieldTrenchSellTestSubsystem::TickDiggingMainTrench()
{
	using namespace FieldTrenchSellTestPrivate;
	ARTSFieldTrench* Trench = M_Trench.Get();
	if (not GetIsFullyDug(Trench))
	{
		if (GetStepSeconds() > DigTimeoutSeconds)
		{
			Finish(TEXT("the main trench was not dug in time"));
		}
		return;
	}
	const int32 RadixiteAfterDigging = GetPlayerRadixite();
	UFieldTrenchAnchorComponent* Ends = Trench->FindComponentByClass<UFieldTrenchAnchorComponent>();
	Check(IsValid(Ends) && Ends->GetAnchorCount() == 2, TEXT("main_trench_offers_both_ends"),
	      FString::Printf(TEXT("anchors=%d radixite=%d"), IsValid(Ends) ? Ends->GetAnchorCount() : -1,
	                      RadixiteAfterDigging));
	if (not IsValid(Ends) || Ends->GetAnchorCount() != 2)
	{
		Finish(TEXT("main trench ends are missing"));
		return;
	}
	// The far end: the anchor furthest from the trench's start.
	const FVector2D Start(Trench->GetActorLocation());
	M_FarEndAnchorIndex = FVector2D::Distance(Ends->GetAnchorPort(0).Location, Start) >
		FVector2D::Distance(Ends->GetAnchorPort(1).Location, Start) ? 0 : 1;
	const FFieldTrenchOpenPort FarPort = Ends->GetAnchorPort(M_FarEndAnchorIndex);
	M_FarEndPortLocation = FarPort.Location;
	TArray<FFieldTrenchPiecePlacement> Pieces;
	FFieldTrenchOpenPort OpenPort = FarPort;
	FFieldTrenchOpenPort UnusedExit;
	FieldTrenchLayout::PlacePieceOnPort(EFieldTrenchPiece::Straight_500_A, 0, OpenPort, Pieces.AddDefaulted_GetRef(), OpenPort);
	FieldTrenchLayout::PlacePieceOnPort(EFieldTrenchPiece::End, 0, OpenPort, Pieces.AddDefaulted_GetRef(), UnusedExit);
	for (FFieldTrenchPiecePlacement& Piece : Pieces)
	{
		Piece.Location.Z = Ends->GetAnchorLocation(M_FarEndAnchorIndex).Z;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARTSFieldTrench* Joined = GetWorld()->SpawnActor<ARTSFieldTrench>(
		ARTSFieldTrench::StaticClass(), FTransform(FVector(FarPort.Location, Ends->GetAnchorLocation(M_FarEndAnchorIndex).Z)),
		SpawnParameters);
	if (not IsValid(Joined))
	{
		Finish(TEXT("the joined trench did not spawn"));
		return;
	}
	M_JoinedTrench = Joined;
	const int32 MainPiecesBeforeJoin = Trench->GetPieceCount();
	Joined->SetDigSecondsPerMetre(FastDigSecondsPerMetre);
	Joined->SetStartAnchor({Ends, M_FarEndAnchorIndex});
	Joined->StartConstruction(Pieces, PlayerOwnedTeam, {});
	Check(not Ends->GetIsAnchorFree(M_FarEndAnchorIndex) && Trench->GetPieceCount() == MainPiecesBeforeJoin - 1,
	      TEXT("joined_trench_takes_the_far_cap_away"),
	      FString::Printf(TEXT("pieces=%d before=%d"), Trench->GetPieceCount(), MainPiecesBeforeJoin));
	EnterStep(EFieldTrenchSellTestStep::DiggingJoinedTrench);
}

void UFieldTrenchSellTestSubsystem::TickDiggingJoinedTrench(URTSCoverFinderWorldSubsystem& CoverSubsystem)
{
	using namespace FieldTrenchSellTestPrivate;
	if (not GetIsFullyDug(M_JoinedTrench.Get()))
	{
		if (GetStepSeconds() > DigTimeoutSeconds)
		{
			Finish(TEXT("the joined trench was not dug in time"));
		}
		return;
	}
	ARTSFieldTrench* Trench = M_Trench.Get();
	if (not IsValid(Trench) || not M_Squad.IsValid())
	{
		Finish(TEXT("main trench or squad gone"));
		return;
	}
	CheckTrenchClosed(*Trench, TEXT("before_sales_main"));
	CheckTrenchClosed(*M_JoinedTrench, TEXT("before_sales_joined"));
	// Into the trench at its second piece (the first straight), so the far straights stay empty.
	const FVector Target = Trench->GetPieces().IsValidIndex(1)
		? Trench->GetPieces()[1].GroundTransform.GetLocation()
		: Trench->GetActorLocation();
	const FRTSCoverPoint* Nearest = nullptr;
	for (const FRTSCoverPoint& CoverPoint : CoverSubsystem.GetCoverPointsView())
	{
		if (CoverPoint.CoverType == ERTSCoverType::TrenchStandUp &&
			CoverSubsystem.ResolveBlockingProvider(CoverPoint) == Trench &&
			(Nearest == nullptr || FVector::DistSquared(CoverPoint.Location, Target) <
				FVector::DistSquared(Nearest->Location, Target)))
		{
			Nearest = &CoverPoint;
		}
	}
	ACPPController* PlayerController = FRTS_Statics::GetRTSController(GetWorld());
	USquadMovePreviewComponent* Preview = IsValid(PlayerController)
		? PlayerController->FindComponentByClass<USquadMovePreviewComponent>()
		: nullptr;
	Check(Nearest != nullptr && IsValid(Preview), TEXT("main_trench_publishes_cover"));
	if (Nearest == nullptr || not IsValid(Preview))
	{
		Finish(TEXT("no trench cover to send the squad to"));
		return;
	}
	uint32 IssuedCount = 0;
	const bool bIssued = Preview->TryIssuePlannedMove({M_Squad.Get()}, Nearest->Location, false, FRotator::ZeroRotator,
	                                                  false, IssuedCount);
	Check(bIssued && IssuedCount == 1, TEXT("squad_ordered_into_the_trench"));
	EnterStep(EFieldTrenchSellTestStep::WaitingForSquadInTrench);
}

void UFieldTrenchSellTestSubsystem::TickWaitingForSquadInTrench(URTSCoverFinderWorldSubsystem& CoverSubsystem)
{
	using namespace FieldTrenchSellTestPrivate;
	const ARTSFieldTrench* Trench = M_Trench.Get();
	if (not IsValid(Trench))
	{
		Finish(TEXT("main trench gone"));
		return;
	}
	RecordSoldiersInTrench(CoverSubsystem);
	const bool bAllIn = M_Soldiers.Num() > 0 && M_Soldiers.Num() == CountAliveSquadSoldiers();
	// The first soldier in starts the settle time; the step's clock is reset for it.
	if (M_Soldiers.IsEmpty() && GetStepSeconds() < SquadTimeoutSeconds)
	{
		return;
	}
	if (not bAllIn && not M_Soldiers.IsEmpty() && not bM_HasSoldInStep)
	{
		// Reused as "the settle clock runs".
		bM_HasSoldInStep = true;
		M_StepStartSeconds = GetWorld()->GetTimeSeconds();
		return;
	}
	if (not bAllIn && bM_HasSoldInStep && GetStepSeconds() < SquadSettleSeconds)
	{
		return;
	}
	Check(not M_Soldiers.IsEmpty(), TEXT("squad_took_cover_in_the_trench"),
	      FString::Printf(TEXT("in_trench=%d alive=%d"), M_Soldiers.Num(), CountAliveSquadSoldiers()));
	if (M_Soldiers.IsEmpty())
	{
		Finish(TEXT("no soldier reached the trench"));
		return;
	}
	for (const FFieldTrenchSellTestSoldier& Record : M_Soldiers)
	{
		UE_LOG(LogRTSFieldTrenchSellTest, Display, TEXT("RTS_FIELD_TRENCH_SELL_TEST soldier=%s point=%lld piece=%d"),
		       *GetNameSafe(Record.Soldier.Get()), Record.PointId,
		       Trench->FindPieceIndexOfComponent(Record.PieceComponent.Get()));
	}
	EnterStep(EFieldTrenchSellTestStep::CheckingEmptyPieceSale);
}

void UFieldTrenchSellTestSubsystem::RecordSoldiersInTrench(const URTSCoverFinderWorldSubsystem& CoverSubsystem)
{
	using namespace FieldTrenchSellTestPrivate;
	M_Soldiers.Reset();
	const ARTSFieldTrench* Trench = M_Trench.Get();
	if (not IsValid(Trench))
	{
		return;
	}
	for (TActorIterator<ASquadUnit> UnitIterator(GetWorld()); UnitIterator; ++UnitIterator)
	{
		ASquadUnit* Soldier = *UnitIterator;
		if (not IsValid(Soldier) || Soldier->GetSquadControllerChecked() != M_Squad.Get() ||
			not GetIsProtectedInTrench(*Soldier, CoverSubsystem, *Trench))
		{
			continue;
		}
		FFieldTrenchSellTestSoldier& Record = M_Soldiers.AddDefaulted_GetRef();
		Record.Soldier = Soldier;
		Record.PointId = Soldier->GetCoverRuntimeState().AssignedCoverPoint.PointId;
		Record.PieceComponent = FindPieceWithSocketAt(*Trench, Soldier->GetCoverRuntimeState().AssignedCoverPoint.SnapLocation);
	}
}

int32 UFieldTrenchSellTestSubsystem::FindEmptyStraight(const ARTSFieldTrench& Trench) const
{
	TArray<int32> Candidates;
	for (int32 PieceIndex = 0; PieceIndex < Trench.GetPieceCount(); ++PieceIndex)
	{
		const UPrimitiveComponent* Component = Trench.GetPieces()[PieceIndex].Component.Get();
		const bool bHasSoldier = M_Soldiers.ContainsByPredicate([Component](const FFieldTrenchSellTestSoldier& Record)
		{
			return Record.PieceComponent.Get() == Component;
		});
		if (Trench.GetPieces()[PieceIndex].Placement.Piece != EFieldTrenchPiece::End && not bHasSoldier)
		{
			Candidates.Add(PieceIndex);
		}
	}
	if (Candidates.IsEmpty())
	{
		return INDEX_NONE;
	}
	// The middle candidate: a cut with trench on both sides.
	return Candidates[Candidates.Num() / 2];
}

bool UFieldTrenchSellTestSubsystem::SellPieceAndCheck(ARTSFieldTrench& Trench, const int32 PieceIndex, const FString& Label)
{
	using namespace FieldTrenchSellTestPrivate;
	UPrimitiveComponent* PieceComponent = Trench.GetPieces().IsValidIndex(PieceIndex)
		? Trench.GetPieces()[PieceIndex].Component.Get()
		: nullptr;
	FFieldTrenchPieceSale Plan;
	const bool bPlanned = Trench.PlanPieceSale(PieceIndex, Plan);
	// As the sell mode resolves what the cursor is on.
	AActor* Target = RTSSellRules::ResolveSellTarget(&Trench);
	const FRTSSellQuote Quote = RTSSellRules::MakeQuote(Target, PieceComponent);
	const int32 PricePerPiece = Trench.GetCostPerPiece().FindRef(ERTSResourceType::Resource_Radixite);
	const int32 ExpectedRefund = FMath::FloorToInt32(PricePerPiece * RTSSellRules::RefundFraction) *
		Plan.RefundedPieceCount;
	Check(bPlanned && Target == &Trench && Quote.GetIsSellable() && Quote.Kind == ERTSSellTargetKind::FieldTrenchPiece &&
	      not Quote.GetNeedsConfirm() && Quote.TrenchPiecesRemoved == Plan.GetRemovedPieceCount() &&
	      Quote.Refund.FindRef(ERTSResourceType::Resource_Radixite) == ExpectedRefund,
	      Label + TEXT("_quote"),
	      FString::Printf(TEXT("piece=%d sold=%d removed=%d caps=%d retired=%d whole=%d refund=%d expected=%d"),
	                      PieceIndex, Plan.SoldPieceIndex, Plan.GetRemovedPieceCount(), Plan.NewCaps.Num(),
	                      Plan.RetiredEndAnchors.Num(), Plan.bRemovesWholeTrench ? 1 : 0,
	                      Quote.Refund.FindRef(ERTSResourceType::Resource_Radixite), ExpectedRefund));
	TArray<UPrimitiveComponent*> OutlinedComponents;
	RTSSellRules::GatherComponentsSoldWithQuote(Quote, OutlinedComponents);
	Check(OutlinedComponents.Num() == Plan.GetRemovedPieceCount(), Label + TEXT("_outline_covers_the_pieces_that_go"),
	      FString::Printf(TEXT("outlined=%d removed=%d"), OutlinedComponents.Num(), Plan.GetRemovedPieceCount()));
	const int32 PiecesBefore = Trench.GetPieceCount();
	const int32 RadixiteBefore = GetPlayerRadixite();
	FRTSSellQuote PaidQuote;
	const bool bSold = RTSSellRules::ExecuteSale(Target, PieceComponent, PaidQuote);
	const int32 Granted = RTSSellRules::GetGrantedResources(PaidQuote).FindRef(ERTSResourceType::Resource_Radixite);
	Check(bSold && GetPlayerRadixite() - RadixiteBefore == Granted, Label + TEXT("_sold_and_refunded"),
	      FString::Printf(TEXT("sold=%d gained=%d granted=%d"), bSold ? 1 : 0, GetPlayerRadixite() - RadixiteBefore,
	                      Granted));
	if (bSold && not Plan.bRemovesWholeTrench)
	{
		const int32 ExpectedPieces = PiecesBefore - Plan.GetRemovedPieceCount() + Plan.NewCaps.Num();
		Check(IsValid(&Trench) && not Trench.IsActorBeingDestroyed() && Trench.GetPieceCount() == ExpectedPieces &&
		      Trench.GetBuiltPieceCount() == Trench.GetPieceCount(), Label + TEXT("_pieces_after_sale"),
		      FString::Printf(TEXT("pieces=%d expected=%d built=%d"), Trench.GetPieceCount(), ExpectedPieces,
		                      Trench.GetBuiltPieceCount()));
		CheckTrenchClosed(Trench, Label);
	}
	return bSold;
}

void UFieldTrenchSellTestSubsystem::CheckTrenchClosed(const ARTSFieldTrench& Trench, const FString& Label)
{
	using namespace FieldTrenchSellTestPrivate;
	const UFieldTrenchAnchorComponent* Ends = Trench.FindComponentByClass<UFieldTrenchAnchorComponent>();
	const UFieldTrenchAnchorComponent* StartAnchor = Trench.GetStartAnchor().Get();
	TArray<FString> OpenPorts;
	int32 CapsWithoutAnchor = 0;
	const TArray<FFieldTrenchPieceRuntime>& Pieces = Trench.GetPieces();
	for (int32 PieceIndex = 0; PieceIndex < Pieces.Num(); ++PieceIndex)
	{
		for (const FFieldTrenchOpenPort& Port : GetPlacedPorts(Pieces[PieceIndex].Placement))
		{
			bool bIsClosed = false;
			for (int32 OtherIndex = 0; OtherIndex < Pieces.Num() && not bIsClosed; ++OtherIndex)
			{
				if (OtherIndex == PieceIndex)
				{
					continue;
				}
				for (const FFieldTrenchOpenPort& OtherPort : GetPlacedPorts(Pieces[OtherIndex].Placement))
				{
					// A cap joined to a cap closes nothing; it must lie on a length of trench.
					const bool bBothCaps = Pieces[PieceIndex].Placement.Piece == EFieldTrenchPiece::End &&
						Pieces[OtherIndex].Placement.Piece == EFieldTrenchPiece::End;
					bIsClosed |= not bBothCaps && GetDoPortsJoin(Port, OtherPort);
				}
			}
			if (not bIsClosed && IsValid(StartAnchor) &&
				FVector2D::Distance(StartAnchor->GetAnchorPort(Trench.GetStartAnchor().AnchorIndex).Location,
				                    Port.Location) <= PortToleranceCm)
			{
				bIsClosed = true;
			}
			for (int32 AnchorIndex = 0; IsValid(Ends) && not bIsClosed && AnchorIndex < Ends->GetAnchorCount(); ++AnchorIndex)
			{
				bIsClosed = not Ends->GetIsAnchorRetired(AnchorIndex) && IsValid(Ends->GetAnchorOccupant(AnchorIndex)) &&
					FVector2D::Distance(Ends->GetAnchorPort(AnchorIndex).Location, Port.Location) <= PortToleranceCm;
			}
			if (not bIsClosed)
			{
				OpenPorts.Add(FString::Printf(TEXT("%d:%s@%s"), PieceIndex,
				                              *UEnum::GetValueAsString(Pieces[PieceIndex].Placement.Piece),
				                              *Port.Location.ToString()));
			}
		}
		// Every cap is a trench end the player can continue: a free anchor on its port.
		if (Pieces[PieceIndex].Placement.Piece == EFieldTrenchPiece::End && IsValid(Ends))
		{
			const TArray<FFieldTrenchOpenPort> CapPorts = GetPlacedPorts(Pieces[PieceIndex].Placement);
			bool bHasAnchor = false;
			for (int32 AnchorIndex = 0; AnchorIndex < Ends->GetAnchorCount() && not CapPorts.IsEmpty(); ++AnchorIndex)
			{
				bHasAnchor |= Ends->GetIsAnchorFree(AnchorIndex) &&
					FVector2D::Distance(Ends->GetAnchorPort(AnchorIndex).Location, CapPorts[0].Location) <= PortToleranceCm;
			}
			CapsWithoutAnchor += bHasAnchor ? 0 : 1;
		}
	}
	Check(OpenPorts.IsEmpty() && CountPieces(Trench, EFieldTrenchPiece::End) < Trench.GetPieceCount(),
	      Label + TEXT("_every_stretch_is_closed"),
	      FString::Printf(TEXT("pieces=%d caps=%d open=[%s]"), Trench.GetPieceCount(),
	                      CountPieces(Trench, EFieldTrenchPiece::End), *FString::Join(OpenPorts, TEXT(" "))));
	Check(not FRTSPlayers::IsHumanPlayer(Trench.GetOwningPlayer()) || CapsWithoutAnchor == 0,
	      Label + TEXT("_every_cap_is_a_free_trench_end"), FString::Printf(TEXT("caps_without_anchor=%d"), CapsWithoutAnchor));
}

void UFieldTrenchSellTestSubsystem::CheckCoverMatchesPieces(const URTSCoverFinderWorldSubsystem& CoverSubsystem,
                                                            const FString& Label)
{
	using namespace FieldTrenchSellTestPrivate;
	const ARTSFieldTrench* Trench = M_Trench.Get();
	if (not IsValid(Trench))
	{
		return;
	}
	TMap<const UPrimitiveComponent*, int32> PointsPerPiece;
	int32 OrphanPoints = 0;
	for (const FRTSCoverPoint& Point : CoverSubsystem.GetCoverPointsView())
	{
		if (Point.CoverType != ERTSCoverType::TrenchStandUp || not Point.bSnapSoldierToSocket ||
			CoverSubsystem.ResolveBlockingProvider(Point) != Trench || not CoverSubsystem.GetIsCoverPointPublished(Point.PointId))
		{
			continue;
		}
		const UPrimitiveComponent* Piece = FindPieceWithSocketAt(*Trench, Point.SnapLocation);
		OrphanPoints += Piece == nullptr ? 1 : 0;
		++PointsPerPiece.FindOrAdd(Piece);
	}
	TArray<int32> BareStraights;
	for (int32 PieceIndex = 0; PieceIndex < Trench->GetPieceCount(); ++PieceIndex)
	{
		const FFieldTrenchPieceRuntime& Piece = Trench->GetPieces()[PieceIndex];
		if (Piece.Placement.Piece != EFieldTrenchPiece::End && PointsPerPiece.FindRef(Piece.Component.Get()) == 0)
		{
			BareStraights.Add(PieceIndex);
		}
	}
	Check(OrphanPoints == 0, Label + TEXT("_no_cover_left_on_sold_pieces"), FString::Printf(TEXT("orphans=%d"), OrphanPoints));
	Check(BareStraights.IsEmpty(), Label + TEXT("_every_standing_piece_keeps_its_cover"),
	      FString::Printf(TEXT("bare_pieces=[%s]"), *FString::JoinBy(BareStraights, TEXT(" "), [](const int32 Index)
	      {
		      return FString::FromInt(Index);
	      })));
}

void UFieldTrenchSellTestSubsystem::CheckSoldiersKeptCover(const URTSCoverFinderWorldSubsystem& CoverSubsystem,
                                                           const FString& Label, const bool bRequireSoldier)
{
	using namespace FieldTrenchSellTestPrivate;
	const ARTSFieldTrench* Trench = M_Trench.Get();
	int32 Expected = 0;
	TArray<FString> Lost;
	for (const FFieldTrenchSellTestSoldier& Record : M_Soldiers)
	{
		ASquadUnit* Soldier = Record.Soldier.Get();
		// Only soldiers whose piece still stands are expected to stay.
		if (not IsValid(Soldier) || not IsValid(Trench) ||
			Trench->FindPieceIndexOfComponent(Record.PieceComponent.Get()) == INDEX_NONE)
		{
			continue;
		}
		++Expected;
		const bool bKept = GetIsProtectedInTrench(*Soldier, CoverSubsystem, *Trench) &&
			Soldier->GetCoverRuntimeState().AssignedCoverPoint.PointId == Record.PointId &&
			CoverSubsystem.GetIsCoverPointPublished(Record.PointId);
		if (not bKept)
		{
			Lost.Add(FString::Printf(TEXT("%s(state=%s point=%lld was=%lld)"), *Soldier->GetName(),
			                         *UEnum::GetValueAsString(Soldier->GetCoverRuntimeState().State),
			                         Soldier->GetCoverRuntimeState().AssignedCoverPoint.PointId, Record.PointId));
		}
	}
	Check(Lost.IsEmpty() && (Expected > 0 || not bRequireSoldier), Label + TEXT("_soldiers_on_other_pieces_keep_their_cover"),
	      FString::Printf(TEXT("expected=%d lost=[%s]"), Expected, *FString::Join(Lost, TEXT(" "))));
}

void UFieldTrenchSellTestSubsystem::TickCheckingEmptyPieceSale(URTSCoverFinderWorldSubsystem& CoverSubsystem)
{
	using namespace FieldTrenchSellTestPrivate;
	ARTSFieldTrench* Trench = M_Trench.Get();
	if (not IsValid(Trench))
	{
		Finish(TEXT("main trench gone"));
		return;
	}
	if (not bM_HasSoldInStep)
	{
		const int32 PieceIndex = FindEmptyStraight(*Trench);
		Check(PieceIndex != INDEX_NONE, TEXT("empty_piece_found"));
		if (PieceIndex == INDEX_NONE)
		{
			EnterStep(EFieldTrenchSellTestStep::CheckingOccupiedPieceSale);
			return;
		}
		const int32 CapsBefore = CountPieces(*Trench, EFieldTrenchPiece::End);
		SellPieceAndCheck(*Trench, PieceIndex, TEXT("empty_middle_piece"));
		// A cut in the middle closes both new ends.
		Check(CountPieces(*Trench, EFieldTrenchPiece::End) == CapsBefore + 2, TEXT("empty_middle_piece_caps_both_sides"),
		      FString::Printf(TEXT("caps=%d before=%d"), CountPieces(*Trench, EFieldTrenchPiece::End), CapsBefore));
		bM_HasSoldInStep = true;
		M_StepStartSeconds = GetWorld()->GetTimeSeconds();
		return;
	}
	if (GetStepSeconds() < AfterSaleSettleSeconds)
	{
		return;
	}
	CheckSoldiersKeptCover(CoverSubsystem, TEXT("empty_middle_piece"), /*bRequireSoldier=*/ true);
	CheckCoverMatchesPieces(CoverSubsystem, TEXT("empty_middle_piece"));
	EnterStep(EFieldTrenchSellTestStep::CheckingOccupiedPieceSale);
}

void UFieldTrenchSellTestSubsystem::TickCheckingOccupiedPieceSale(URTSCoverFinderWorldSubsystem& CoverSubsystem)
{
	using namespace FieldTrenchSellTestPrivate;
	ARTSFieldTrench* Trench = M_Trench.Get();
	if (not IsValid(Trench))
	{
		Finish(TEXT("main trench gone"));
		return;
	}
	if (not bM_HasSoldInStep)
	{
		// The piece most soldiers hold.
		TMap<UPrimitiveComponent*, int32> SoldiersPerPiece;
		for (const FFieldTrenchSellTestSoldier& Record : M_Soldiers)
		{
			if (Trench->FindPieceIndexOfComponent(Record.PieceComponent.Get()) != INDEX_NONE)
			{
				++SoldiersPerPiece.FindOrAdd(Record.PieceComponent.Get());
			}
		}
		UPrimitiveComponent* Occupied = nullptr;
		for (const TPair<UPrimitiveComponent*, int32>& Pair : SoldiersPerPiece)
		{
			if (Occupied == nullptr || Pair.Value > SoldiersPerPiece[Occupied])
			{
				Occupied = Pair.Key;
			}
		}
		const int32 PieceIndex = Trench->FindPieceIndexOfComponent(Occupied);
		Check(PieceIndex != INDEX_NONE, TEXT("occupied_piece_found"));
		if (PieceIndex == INDEX_NONE)
		{
			EnterStep(EFieldTrenchSellTestStep::CheckingJoinedEndSale);
			return;
		}
		// Every soldier on a piece the sale takes away: the occupied piece and a cap that goes with it.
		FFieldTrenchPieceSale Plan;
		Trench->PlanPieceSale(PieceIndex, Plan);
		TArray<const UPrimitiveComponent*> RemovedComponents;
		for (const int32 RemovedIndex : Plan.RemovedPieceIndices)
		{
			RemovedComponents.Add(Trench->GetPieces()[RemovedIndex].Component.Get());
		}
		M_EvictedSoldiers.Reset();
		for (const FFieldTrenchSellTestSoldier& Record : M_Soldiers)
		{
			if (RemovedComponents.Contains(Record.PieceComponent.Get()))
			{
				M_EvictedSoldiers.Add(Record.Soldier);
			}
		}
		// An end cap picked would sell its neighbour; this step sells the soldier's own piece.
		SellPieceAndCheck(*Trench, PieceIndex, TEXT("occupied_piece"));
		bM_HasSoldInStep = true;
		M_StepStartSeconds = GetWorld()->GetTimeSeconds();
		return;
	}
	// Wait until every soldier of the sold piece left its cover, or the time is up.
	bool bAllLeft = true;
	for (const TWeakObjectPtr<ASquadUnit>& Evicted : M_EvictedSoldiers)
	{
		ASquadUnit* Soldier = Evicted.Get();
		bAllLeft &= not IsValid(Soldier) || not GetIsProtectedInTrench(*Soldier, CoverSubsystem, *Trench) ||
			FindPieceWithSocketAt(*Trench, Soldier->GetCoverRuntimeState().AssignedCoverPoint.SnapLocation) != nullptr;
	}
	if ((not bAllLeft || GetStepSeconds() < AfterSaleSettleSeconds) && GetStepSeconds() < EvictionTimeoutSeconds)
	{
		return;
	}
	TArray<FString> Stuck;
	for (const TWeakObjectPtr<ASquadUnit>& Evicted : M_EvictedSoldiers)
	{
		ASquadUnit* Soldier = Evicted.Get();
		if (not IsValid(Soldier))
		{
			Stuck.Add(TEXT("<gone>"));
			continue;
		}
		const FSquadUnitCoverRuntimeState& CoverState = Soldier->GetCoverRuntimeState();
		// He holds no cover of the sold piece any more: none, or a socket of a piece that still stands.
		const bool bHoldsGoneSocket = Soldier->GetIsOccupyingCover() && CoverState.AssignedCoverPoint.bSnapSoldierToSocket &&
			FindPieceWithSocketAt(*Trench, CoverState.AssignedCoverPoint.SnapLocation) == nullptr;
		FVector OnNavigation;
		const bool bOnNavigation = Soldier->GetIsOccupyingCover() ||
			(TryProjectToNavigation(*GetWorld(), Soldier->GetActorLocation(), OnNavigation) &&
				FVector::Dist2D(OnNavigation, Soldier->GetActorLocation()) <= MaximumOffNavigationCm);
		if (not Soldier->IsUnitAlive() || bHoldsGoneSocket || not bOnNavigation)
		{
			Stuck.Add(FString::Printf(TEXT("%s(alive=%d state=%s gone_socket=%d on_nav=%d at=%s)"), *Soldier->GetName(),
			                          Soldier->IsUnitAlive() ? 1 : 0, *UEnum::GetValueAsString(CoverState.State),
			                          bHoldsGoneSocket ? 1 : 0, bOnNavigation ? 1 : 0,
			                          *Soldier->GetActorLocation().ToCompactString()));
		}
	}
	Check(not M_EvictedSoldiers.IsEmpty() && Stuck.IsEmpty(), TEXT("occupied_piece_soldiers_leave_the_sold_cover"),
	      FString::Printf(TEXT("soldiers=%d stuck=[%s]"), M_EvictedSoldiers.Num(), *FString::Join(Stuck, TEXT(" "))));
	CheckSoldiersKeptCover(CoverSubsystem, TEXT("occupied_piece"), /*bRequireSoldier=*/ false);
	CheckCoverMatchesPieces(CoverSubsystem, TEXT("occupied_piece"));
	Check(CountAliveSquadSoldiers() == M_AliveSoldiersAtStart, TEXT("occupied_piece_no_soldier_died"),
	      FString::Printf(TEXT("alive=%d start=%d"), CountAliveSquadSoldiers(), M_AliveSoldiersAtStart));
	OrderSquadBackIntoTrench(*Trench);
	EnterStep(EFieldTrenchSellTestStep::WaitingForSquadToObey);
}

void UFieldTrenchSellTestSubsystem::OrderSquadBackIntoTrench(const ARTSFieldTrench& Trench)
{
	// The squad still takes orders: back into the trench, to what is left of it.
	ACPPController* PlayerController = FRTS_Statics::GetRTSController(GetWorld());
	USquadMovePreviewComponent* Preview = IsValid(PlayerController)
		? PlayerController->FindComponentByClass<USquadMovePreviewComponent>()
		: nullptr;
	M_LocationsAtOrder.Reset();
	for (const FFieldTrenchSellTestSoldier& Record : M_Soldiers)
	{
		if (const ASquadUnit* Soldier = Record.Soldier.Get())
		{
			M_LocationsAtOrder.Emplace(Record.Soldier, Soldier->GetActorLocation());
		}
	}
	uint32 IssuedCount = 0;
	const bool bIssued = IsValid(Preview) && M_Squad.IsValid() && Trench.GetPieceCount() > 0 &&
		Preview->TryIssuePlannedMove({M_Squad.Get()}, Trench.GetPieces()[0].GroundTransform.GetLocation(), false,
		                             FRotator::ZeroRotator, false, IssuedCount);
	Check(bIssued && IssuedCount == 1, TEXT("occupied_piece_squad_takes_the_order"));
}

void UFieldTrenchSellTestSubsystem::TickWaitingForSquadToObey(URTSCoverFinderWorldSubsystem& CoverSubsystem)
{
	using namespace FieldTrenchSellTestPrivate;
	const ARTSFieldTrench* Trench = M_Trench.Get();
	// Obeyed: a soldier walked off where he stood, or one that had lost his cover holds a trench point again.
	bool bObeyed = false;
	for (const TPair<TWeakObjectPtr<ASquadUnit>, FVector>& Entry : M_LocationsAtOrder)
	{
		ASquadUnit* Soldier = Entry.Key.Get();
		if (not IsValid(Soldier) || not Soldier->IsUnitAlive())
		{
			continue;
		}
		const bool bWasEvicted = M_EvictedSoldiers.Contains(Entry.Key);
		bObeyed |= FVector::Dist2D(Soldier->GetActorLocation(), Entry.Value) >= MinObeyMoveCm ||
			(bWasEvicted && IsValid(Trench) && GetIsProtectedInTrench(*Soldier, CoverSubsystem, *Trench));
	}
	if (not bObeyed && GetStepSeconds() < ObeyTimeoutSeconds)
	{
		return;
	}
	Check(bObeyed, TEXT("occupied_piece_squad_obeys_the_order"),
	      FString::Printf(TEXT("soldiers=%d waited=%.1f"), M_LocationsAtOrder.Num(), GetStepSeconds()));
	EnterStep(EFieldTrenchSellTestStep::CheckingJoinedEndSale);
}

void UFieldTrenchSellTestSubsystem::TickCheckingJoinedEndSale()
{
	using namespace FieldTrenchSellTestPrivate;
	ARTSFieldTrench* Trench = M_Trench.Get();
	ARTSFieldTrench* Joined = M_JoinedTrench.Get();
	UFieldTrenchAnchorComponent* Ends = IsValid(Trench) ? Trench->FindComponentByClass<UFieldTrenchAnchorComponent>() : nullptr;
	if (not IsValid(Trench) || not IsValid(Joined) || not IsValid(Ends))
	{
		Finish(TEXT("main or joined trench gone before the joined end sale"));
		return;
	}
	// The piece whose port is the far end anchor's: next to the joined trench.
	int32 NextToJoin = INDEX_NONE;
	for (int32 PieceIndex = 0; PieceIndex < Trench->GetPieceCount() && NextToJoin == INDEX_NONE; ++PieceIndex)
	{
		for (const FFieldTrenchOpenPort& Port : GetPlacedPorts(Trench->GetPieces()[PieceIndex].Placement))
		{
			if (FVector2D::Distance(Port.Location, M_FarEndPortLocation) <= PortToleranceCm)
			{
				NextToJoin = PieceIndex;
			}
		}
	}
	Check(NextToJoin != INDEX_NONE && Joined->GetStartAnchor().IsSet(), TEXT("piece_next_to_the_join_found"));
	if (NextToJoin == INDEX_NONE)
	{
		EnterStep(EFieldTrenchSellTestStep::CheckingEndCapSale);
		return;
	}
	M_JoinedPiecesBeforeSale = Joined->GetPieceCount();
	SellPieceAndCheck(*Trench, NextToJoin, TEXT("piece_next_to_the_join"));
	const bool bJoinedCapped = Joined->GetPieceCount() == M_JoinedPiecesBeforeSale + 1 &&
		not Joined->GetStartAnchor().IsSet() && Joined->GetPieces().Last().Placement.Piece == EFieldTrenchPiece::End &&
		Joined->GetPieces().Last().State == EFieldTrenchPieceState::Built;
	Check(bJoinedCapped, TEXT("piece_next_to_the_join_joined_trench_caps_its_end"),
	      FString::Printf(TEXT("pieces=%d before=%d start_anchor=%d"), Joined->GetPieceCount(), M_JoinedPiecesBeforeSale,
	                      Joined->GetStartAnchor().IsSet() ? 1 : 0));
	Check(Ends->GetIsAnchorRetired(M_FarEndAnchorIndex) && not Ends->GetIsAnchorFree(M_FarEndAnchorIndex),
	      TEXT("piece_next_to_the_join_retires_the_far_end"));
	CheckTrenchClosed(*Joined, TEXT("piece_next_to_the_join_joined"));
	EnterStep(EFieldTrenchSellTestStep::CheckingEndCapSale);
}

void UFieldTrenchSellTestSubsystem::TickCheckingEndCapSale()
{
	using namespace FieldTrenchSellTestPrivate;
	ARTSFieldTrench* Trench = M_Trench.Get();
	if (not IsValid(Trench))
	{
		Finish(TEXT("main trench gone before the end cap sale"));
		return;
	}
	// A cap on a stretch of at least two straights, so the trench is shortened and not removed.
	int32 CapIndex = INDEX_NONE;
	for (int32 PieceIndex = 0; PieceIndex < Trench->GetPieceCount() && CapIndex == INDEX_NONE; ++PieceIndex)
	{
		FFieldTrenchPieceSale Plan;
		if (Trench->GetPieces()[PieceIndex].Placement.Piece == EFieldTrenchPiece::End &&
			Trench->PlanPieceSale(PieceIndex, Plan) && not Plan.bRemovesWholeTrench && Plan.NewCaps.Num() == 1 &&
			Plan.GetRemovedPieceCount() == 2)
		{
			CapIndex = PieceIndex;
		}
	}
	Check(CapIndex != INDEX_NONE, TEXT("end_cap_on_a_long_stretch_found"));
	if (CapIndex != INDEX_NONE)
	{
		FFieldTrenchPieceSale Plan;
		Trench->PlanPieceSale(CapIndex, Plan);
		Check(Plan.SoldPieceIndex != CapIndex &&
		      Trench->GetPieces()[Plan.SoldPieceIndex].Placement.Piece != EFieldTrenchPiece::End &&
		      Plan.RemovedPieceIndices.Contains(CapIndex), TEXT("end_cap_sells_the_piece_it_closes"));
		const int32 CapsBefore = CountPieces(*Trench, EFieldTrenchPiece::End);
		SellPieceAndCheck(*Trench, CapIndex, TEXT("end_cap"));
		Check(CountPieces(*Trench, EFieldTrenchPiece::End) == CapsBefore, TEXT("end_cap_moves_one_piece_in"));
	}
	EnterStep(EFieldTrenchSellTestStep::SellingLastStretches);
}

void UFieldTrenchSellTestSubsystem::TickSellingLastStretches()
{
	ARTSFieldTrench* Trench = M_Trench.Get();
	if (not IsValid(Trench) || Trench->IsActorBeingDestroyed())
	{
		ARTSFieldTrench* Joined = M_JoinedTrench.Get();
		Check(M_LastStretchSales > 0, TEXT("last_stretches_sold_until_the_trench_is_gone"),
		      FString::Printf(TEXT("sales=%d"), M_LastStretchSales));
		Check(IsValid(Joined) && FieldTrenchSellTestPrivate::GetIsFullyDug(Joined),
		      TEXT("last_stretches_joined_trench_stays"));
		if (IsValid(Joined))
		{
			CheckTrenchClosed(*Joined, TEXT("last_stretches_joined"));
		}
		Check(CountAliveSquadSoldiers() == M_AliveSoldiersAtStart, TEXT("last_stretches_no_soldier_died"),
		      FString::Printf(TEXT("alive=%d start=%d"), CountAliveSquadSoldiers(), M_AliveSoldiersAtStart));
		Finish();
		return;
	}
	if (M_LastStretchSales >= FieldTrenchSellTestPrivate::MaxLastStretchSales)
	{
		Finish(TEXT("the trench was not gone after many sales"));
		return;
	}
	++M_LastStretchSales;
	// One sale a tick: the cover refresh and the destroyed components settle in between.
	SellPieceAndCheck(*Trench, 0, FString::Printf(TEXT("last_stretch_%d"), M_LastStretchSales));
}

int32 UFieldTrenchSellTestSubsystem::CountAliveSquadSoldiers() const
{
	int32 Alive = 0;
	for (TActorIterator<ASquadUnit> UnitIterator(GetWorld()); UnitIterator; ++UnitIterator)
	{
		Alive += IsValid(*UnitIterator) && UnitIterator->IsUnitAlive() &&
			UnitIterator->GetSquadControllerChecked() == M_Squad.Get() ? 1 : 0;
	}
	return Alive;
}

int32 UFieldTrenchSellTestSubsystem::GetPlayerRadixite() const
{
	const UPlayerResourceManager* ResourceManager = FRTS_Statics::GetPlayerResourceManager(GetWorld());
	return IsValid(ResourceManager) ? ResourceManager->GetResourceAmount(ERTSResourceType::Resource_Radixite) : -1;
}

#else

bool UFieldTrenchSellTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UFieldTrenchSellTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UFieldTrenchSellTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldTrenchSellTestSubsystem, STATGROUP_Tickables);
}

#endif
