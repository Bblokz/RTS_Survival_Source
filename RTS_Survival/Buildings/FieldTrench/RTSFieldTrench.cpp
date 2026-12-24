// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSFieldTrench.h"

#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/Buildings/FieldTrench/BankCut/FieldTrenchBankCut.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/RTSTrenchModification.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorldSubsystem.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Net/RTSNetRuntimeActorNotes.h"
#include "RTS_Survival/Player/PlayerError/PlayerError.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"

namespace RTSFieldTrenchPrivate
{
	constexpr float GroundTraceHalfHeight = 2000.0f;
	// The ground is sampled this far to either side of the centreline to lean the piece with a side slope; just
	// inside the outer sandbag row (197.5 cm).
	constexpr float GroundSampleHalfWidth = 175.0f;
	// The end cap lies behind its port; the ground there decides its lean.
	constexpr float EndCapGroundSampleLength = -150.0f;
	const FName PlacementOkayParameter(TEXT("PlacementOkay"));
	const TCHAR* const DefaultBankCutMaterial = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/Trenches/FieldTrench/Materials/M_FieldTrench_BankCut.M_FieldTrench_BankCut");
	const TCHAR* const DefaultPlannedPieceMaterial =
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/ConstructionPreview/Materials/MI_ConstructionPrev.MI_ConstructionPrev");

	// Two ports join where they lie on one spot and point away from each other; the planner puts them there exactly,
	// a stretched closing straight to within a few millimetres.
	constexpr float PortJoinToleranceCm = 5.0f;

	// The cover sockets of the kit pieces (cargo_1, cargo_2, ...): a soldier stands on each.
	const TCHAR* const CoverSocketNamePrefix = TEXT("cargo");
	// Every cover socket lies this far from the trench's centreline (the kit's socket inset); a trench position's
	// post stands on the centreline beside its socket.
	constexpr float CoverSocketInsetCm = 49.5f;
	// The soldier at a trench position walks around its post on a circle of the socket inset; the other sockets
	// this close to the post stay empty so he has room (the two beside it on the far wall lie 80 cm away).
	constexpr float ModificationClearRadiusCm = 100.0f;
	// Two posts stand at least this far apart, so the guns of neighbouring pieces do not turn through each other.
	constexpr float ModificationSpacingCm = 180.0f;

	bool GetIsCoverSocketName(const FName SocketName)
	{
		return SocketName.ToString().StartsWith(CoverSocketNamePrefix, ESearchCase::IgnoreCase);
	}
	constexpr float PortJoinYawToleranceDegrees = 5.0f;

	bool GetDoPortsJoin(const FFieldTrenchOpenPort& PortA, const FFieldTrenchOpenPort& PortB)
	{
		return FVector2D::Distance(PortA.Location, PortB.Location) <= PortJoinToleranceCm &&
			FMath::Abs(FRotator::NormalizeAxis(PortA.Yaw - PortB.Yaw - 180.0f)) <= PortJoinYawToleranceDegrees;
	}

	TArray<FFieldTrenchOpenPort, TInlineAllocator<4>> GetPlacedPorts(const FFieldTrenchPiecePlacement& Placement)
	{
		TArray<FFieldTrenchOpenPort, TInlineAllocator<4>> Ports;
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
}

ARTSFieldTrench::ARTSFieldTrench()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	PieceCollisionTemplate = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PieceCollisionTemplate"));
	PieceCollisionTemplate->SetupAttachment(RootComponent);
	PieceCollisionTemplate->SetHiddenInGame(true);
	PieceCollisionTemplate->SetCanEverAffectNavigation(false);
	// The collision of BP_CargoTrench: traces see the trench, but soldiers and vehicles move through it, so the
	// navigation mesh of the landscape under it stays usable.
	PieceCollisionTemplate->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	PieceCollisionTemplate->SetCollisionObjectType(ECC_WorldStatic);
	PieceCollisionTemplate->SetCollisionResponseToAllChannels(ECR_Ignore);
	PieceCollisionTemplate->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	PieceCollisionTemplate->SetCollisionResponseToChannel(ECC_Camera, ECR_Block);
	PieceCollisionTemplate->SetCollisionResponseToChannel(COLLISION_TRACE_LANDSCAPE, ECR_Block);
	PieceCollisionTemplate->SetCollisionResponseToChannel(COLLISION_TRACE_ENEMY, ECR_Block);
	PieceCollisionTemplate->SetCollisionResponseToChannel(COLLISION_TRACE_PLAYER, ECR_Block);
	PieceCollisionTemplate->SetCollisionResponseToChannel(COLLISION_OBJ_ENEMY_HULL, ECR_Block);
	PlannedPieceMaterial = TSoftObjectPtr<UMaterialInterface>(
		FSoftObjectPath(RTSFieldTrenchPrivate::DefaultPlannedPieceMaterial));
	BankCutMaterial = TSoftObjectPtr<UMaterialInterface>(
		FSoftObjectPath(RTSFieldTrenchPrivate::DefaultBankCutMaterial));
}

void ARTSFieldTrench::BeginPlay()
{
	Super::BeginPlay();
	// Pieces added before the game started are cover too.
	if (GetBuiltPieceCount() > 0)
	{
		ScheduleCoverRefresh();
		ScheduleBankCuts();
	}
}

void ARTSFieldTrench::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearAllTimersForObject(this);
	ReleaseJoin(M_StartJoin);
	ReleaseJoin(M_EndJoin);
	NetCopy_ReleasePorts();
	// The trench positions are actors of their own; they go with the trench they stand in.
	for (FFieldTrenchPieceRuntime& Piece : M_Pieces)
	{
		if (IsValid(Piece.Modification))
		{
			Piece.Modification->ReleaseOperator();
			Piece.Modification->Destroy();
		}
		Piece.Modification = nullptr;
	}
	if (EndPlayReason == EEndPlayReason::Destroyed && (GetBuiltPieceCount() > 0 || not M_PiecesGoneFromBanks.IsEmpty()))
	{
		// The banks beside this trench close again.
		RefreshBankCuts();
	}
	Super::EndPlay(EndPlayReason);
}

void ARTSFieldTrench::SetPlannedPieces(const TArray<FFieldTrenchPiecePlacement>& Pieces)
{
	TArray<int32, TInlineAllocator<64>> UnbuiltIndices;
	for (int32 PieceIndex = 0; PieceIndex < M_Pieces.Num(); ++PieceIndex)
	{
		if (M_Pieces[PieceIndex].State != EFieldTrenchPieceState::Built)
		{
			UnbuiltIndices.Add(PieceIndex);
		}
	}
	for (int32 PlanIndex = 0; PlanIndex < Pieces.Num(); ++PlanIndex)
	{
		const bool bReusesPiece = UnbuiltIndices.IsValidIndex(PlanIndex);
		FFieldTrenchPieceRuntime& Piece = bReusesPiece
			? M_Pieces[UnbuiltIndices[PlanIndex]]
			: M_Pieces.AddDefaulted_GetRef();
		if (bReusesPiece && Piece.State == EFieldTrenchPieceState::Digging)
		{
			RefundPiece();
		}
		EnsurePieceComponents(Piece, Pieces[PlanIndex].Piece);
		Piece.Placement = Pieces[PlanIndex];
		Piece.State = EFieldTrenchPieceState::Planned;
		Piece.bWasPaidFor = false;
		Piece.DigProgress = 0.0f;
		FitPieceToGround(Piece);
		ShowPieceState(Piece);
	}
	// Unbuilt pieces the new plan no longer has; removed from the back so the indices stay valid.
	for (int32 LeftoverIndex = UnbuiltIndices.Num() - 1; LeftoverIndex >= Pieces.Num(); --LeftoverIndex)
	{
		RemovePiece(UnbuiltIndices[LeftoverIndex]);
	}
}

void ARTSFieldTrench::SetStartAnchor(const FFieldTrenchAnchorHandle& Anchor)
{
	SetJoinAnchor(M_StartJoin, Anchor);
}

void ARTSFieldTrench::SetEndAnchor(const FFieldTrenchAnchorHandle& Anchor)
{
	SetJoinAnchor(M_EndJoin, Anchor);
}

void ARTSFieldTrench::SetJoinAnchor(FFieldTrenchEndJoin& Join, const FFieldTrenchAnchorHandle& Anchor)
{
	if (Anchor == Join.Anchor)
	{
		return;
	}
	ReleaseJoin(Join);
	Join.Anchor = Anchor;
	const UFieldTrenchAnchorComponent* AnchorComponent = Anchor.Get();
	Join.GroundIgnoredActor = IsValid(AnchorComponent) ? AnchorComponent->GetOwner() : nullptr;
}

bool ARTSFieldTrench::TryJoinStartToAnchor(const FFieldTrenchAnchorHandle& Anchor)
{
	constexpr float SamePortToleranceCm = 40.0f;
	constexpr float SameYawToleranceDegrees = 5.0f;
	UFieldTrenchAnchorComponent* AnchorComponent = Anchor.Get();
	if (M_StartJoin.Anchor.IsSet() || not IsValid(AnchorComponent) || not AnchorComponent->GetIsAnchorFree(Anchor.AnchorIndex))
	{
		return false;
	}
	// The cap the anchor replaces is the one whose port is the anchor's: a trench started from that anchor would
	// lay its first piece where the cap lies (OnJoinedAnchorLost puts it back the same way).
	const FFieldTrenchOpenPort& AnchorPort = AnchorComponent->GetAnchorPort(Anchor.AnchorIndex);
	const int32 CapIndex = M_Pieces.IndexOfByPredicate([&AnchorPort](const FFieldTrenchPieceRuntime& Piece)
	{
		if (Piece.Placement.Piece != EFieldTrenchPiece::End || Piece.State != EFieldTrenchPieceState::Built)
		{
			return false;
		}
		const TOptional<FFieldTrenchOpenPort> CapPort = FieldTrenchLayout::GetPlacedPort(Piece.Placement, 0);
		return CapPort.IsSet() && FVector2D::Distance(CapPort->Location, AnchorPort.Location) <= SamePortToleranceCm &&
			FMath::Abs(FRotator::NormalizeAxis(CapPort->Yaw - AnchorPort.Yaw)) <= SameYawToleranceDegrees;
	});
	if (CapIndex == INDEX_NONE || M_Pieces.Num() < 2)
	{
		return false;
	}
	RemovePiece(CapIndex);
	SetStartAnchor(Anchor);
	// The trench's first piece is the one the cap closed; it is on the anchor now.
	constexpr bool bIsClosedUntilJoined = false;
	ClaimJoin(M_StartJoin, M_Pieces[0].Component, bIsClosedUntilJoined);
	return M_StartJoin.bHasClaimedAnchor;
}

void ARTSFieldTrench::OnJoinedAnchorLost(const FFieldTrenchOpenPort& AnchorPort, const float AnchorHeight)
{
	FFieldTrenchEndJoin* LostJoin = FindJoinAtPort(AnchorPort);
	if (LostJoin == nullptr)
	{
		return;
	}
	// The anchor already let go of this trench.
	LostJoin->Anchor.Reset();
	LostJoin->Piece.Reset();
	LostJoin->bHasClaimedAnchor = false;
	FFieldTrenchPiecePlacement Cap;
	FFieldTrenchOpenPort UnusedExit;
	FieldTrenchLayout::PlacePieceOnPort(
		EFieldTrenchPiece::End, 0, FieldTrenchLayout::GetReversedPort(AnchorPort), Cap, UnusedExit);
	Cap.Location.Z = AnchorHeight;
	const int32 CapIndex = AddBuiltPiece(Cap);
	// Not every trench offers its ends (only the human's do): no anchors here is no error.
	if (IsValid(M_EndAnchors) && M_Pieces.IsValidIndex(CapIndex))
	{
		OfferEndCapAsAnchor(M_Pieces[CapIndex]);
	}
}

FFieldTrenchEndJoin* ARTSFieldTrench::FindJoinAtPort(const FFieldTrenchOpenPort& Port)
{
	constexpr float SamePortToleranceCm = 1.0f;
	for (FFieldTrenchEndJoin* Join : {&M_StartJoin, &M_EndJoin})
	{
		if (Join->Piece.IsValid() && FVector2D::Distance(Join->Port.Location, Port.Location) <= SamePortToleranceCm)
		{
			return Join;
		}
	}
	return nullptr;
}

void ARTSFieldTrench::ClaimJoins()
{
	if (M_Pieces.IsEmpty())
	{
		return;
	}
	// Both before anything is claimed: a join that is lost puts a cap behind the last piece.
	UStaticMeshComponent* FirstPiece = M_Pieces[0].Component;
	UStaticMeshComponent* LastPiece = M_Pieces.Last().Component;
	// The start first: when both ends open the same trench, the second was planned on what the first leaves.
	ClaimJoin(M_StartJoin, FirstPiece, false);
	ClaimJoin(M_EndJoin, LastPiece, true);
}

void ARTSFieldTrench::ClaimJoin(
	FFieldTrenchEndJoin& Join,
	UStaticMeshComponent* JoinPiece,
	const bool bIsClosedUntilJoined)
{
	const bool bIsSideJoin = Join.SideJoin.Plan.GetJunction() != nullptr;
	const FFieldTrenchOpenPort BranchPort = Join.SideJoin.Plan.BranchPort;
	const float BranchHeight = Join.SideJoin.Height;
	if (bIsSideJoin && not TryOpenJoinedSide(Join, bIsClosedUntilJoined))
	{
		// Sold, or taken by a trench position, since this trench was laid out: it closes this end itself.
		Join.Piece = JoinPiece;
		Join.Port = BranchPort;
		OnJoinedAnchorLost(BranchPort, BranchHeight);
		return;
	}
	UFieldTrenchAnchorComponent* AnchorComponent = Join.Anchor.Get();
	if (Join.bHasClaimedAnchor || not IsValid(AnchorComponent))
	{
		return;
	}
	const int32 AnchorIndex = Join.Anchor.AnchorIndex;
	Join.Piece = JoinPiece;
	Join.Port = AnchorComponent->GetAnchorPort(AnchorIndex);
	if (not AnchorComponent->TryClaimAnchor(AnchorIndex, *this, bIsClosedUntilJoined))
	{
		// Taken or gone since the trench was laid out: the trench closes this end itself.
		const FFieldTrenchOpenPort AnchorPort = Join.Port;
		OnJoinedAnchorLost(AnchorPort, AnchorComponent->GetAnchorLocation(AnchorIndex).Z);
		return;
	}
	Join.bHasClaimedAnchor = true;
	const FFieldTrenchPieceRuntime* Piece = M_Pieces.FindByPredicate([JoinPiece](const FFieldTrenchPieceRuntime& Each)
	{
		return Each.Component == JoinPiece;
	});
	if (Piece != nullptr && Piece->State == EFieldTrenchPieceState::Built)
	{
		ShowJoinOfBuiltPiece(Join, *Piece);
	}
}

void ARTSFieldTrench::ShowJoinOfBuiltPiece(const FFieldTrenchEndJoin& Join, const FFieldTrenchPieceRuntime& Piece) const
{
	UFieldTrenchAnchorComponent* AnchorComponent = Join.Anchor.Get();
	if (Join.bHasClaimedAnchor && IsValid(AnchorComponent) && Join.Piece.Get() == Piece.Component)
	{
		AnchorComponent->SetAnchorJoined(Join.Anchor.AnchorIndex, true);
	}
}

void ARTSFieldTrench::ReleaseJoin(FFieldTrenchEndJoin& Join)
{
	const FFieldTrenchAnchorHandle Released = Join.Anchor;
	const bool bHadClaimedAnchor = Join.bHasClaimedAnchor;
	Join.Anchor.Reset();
	Join.Piece.Reset();
	Join.bHasClaimedAnchor = false;
	if (UFieldTrenchAnchorComponent* AnchorComponent = Released.Get(); bHadClaimedAnchor && IsValid(AnchorComponent))
	{
		AnchorComponent->ReleaseAnchor(Released.AnchorIndex, *this);
	}
}

void ARTSFieldTrench::SetPlanIsValid(const bool bIsValid)
{
	if (IsValid(M_PlannedMaterial) || IsValid(GetPlannedMaterial()))
	{
		M_PlannedMaterial->SetScalarParameterValue(RTSFieldTrenchPrivate::PlacementOkayParameter, bIsValid ? 1.0f : 0.0f);
	}
}

void ARTSFieldTrench::StartConstruction(
	const TArray<FFieldTrenchPiecePlacement>& Pieces,
	const int32 OwningPlayer,
	const TMap<ERTSResourceType, int32>& CostPerPiece)
{
	if (not Pieces.IsEmpty())
	{
		SetPlannedPieces(Pieces);
	}
	SetPlanIsValid(true);
	ClaimJoins();
	M_OwningPlayer = OwningPlayer;
	// The plan was made before the trench had an owner; pieces made from now on are set up in CreatePieceComponent.
	for (const FFieldTrenchPieceRuntime& Piece : M_Pieces)
	{
		if (IsValid(Piece.Component))
		{
			ApplyHumanOwnerWeaponPassThrough(*Piece.Component);
		}
	}
	M_CostPerPiece = CostPerPiece;
	M_TimeUntilResourceRetry = 0.0f;
	OfferEndCapsAsAnchors();
	SetActorTickEnabled(FindPieceToDig() != INDEX_NONE);
	// Networked match: from here on the clients are shown the trench. Returns at once in a standalone game.
	FRTSNetRuntimeActorNotes::NoteLineConstructionStarted(this);
}

void ARTSFieldTrench::OfferEndCapsAsAnchors()
{
	if (not FRTSPlayers::IsHumanPlayer(M_OwningPlayer) || IsValid(M_EndAnchors))
	{
		return;
	}
	M_EndAnchors = NewObject<UFieldTrenchAnchorComponent>(this);
	// Before registering: its BeginPlay must not look for TrenchPort_ sockets on the pieces.
	M_EndAnchors->InitAsPortAnchors(M_OwningPlayer);
	M_EndAnchors->RegisterComponent();
	AddInstanceComponent(M_EndAnchors);
	M_EndAnchors->OnAnchorChanged.AddUObject(this, &ARTSFieldTrench::OnEndAnchorChanged);
	for (const FFieldTrenchPieceRuntime& Piece : M_Pieces)
	{
		if (Piece.Placement.Piece == EFieldTrenchPiece::End)
		{
			OfferEndCapAsAnchor(Piece);
		}
	}
}

void ARTSFieldTrench::OfferEndCapAsAnchor(const FFieldTrenchPieceRuntime& CapPiece)
{
	if (not GetIsValidEndAnchors())
	{
		return;
	}
	const TOptional<FFieldTrenchOpenPort> CapPort = FieldTrenchLayout::GetPlacedPort(CapPiece.Placement, 0);
	if (not CapPort.IsSet())
	{
		return;
	}
	// The cap's port faces back into the trench; a trench that continues this one leaves the other way, from the
	// same spot, so its first piece lies where the cap was.
	const FFieldTrenchOpenPort OpenEnd = FieldTrenchLayout::GetReversedPort(CapPort.GetValue());
	const int32 AnchorIndex = M_EndAnchors->AddPortAnchor(OpenEnd, CapPiece.GroundTransform.GetLocation().Z);
	if (AnchorIndex != M_EndAnchorCaps.Num())
	{
		RTSFunctionLibrary::ReportError("Field trench " + GetName() +
			": its end anchors and their caps are out of step; the new end is not offered.");
		return;
	}
	M_EndAnchorCaps.Add(CapPiece.Placement);
}

bool ARTSFieldTrench::GetIsValidEndAnchors() const
{
	if (IsValid(M_EndAnchors))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_EndAnchors", "GetIsValidEndAnchors", this);
	return false;
}

void ARTSFieldTrench::OnEndAnchorChanged(const int32 AnchorIndex)
{
	const UWorld* World = GetWorld();
	// A trench let go while the world or this trench is torn down leaves nothing to close.
	if (IsActorBeingDestroyed() || not HasActorBegunPlay() || not IsValid(World) || World->bIsTearingDown ||
		not M_EndAnchorCaps.IsValidIndex(AnchorIndex) || not GetIsValidEndAnchors() ||
		M_EndAnchors->GetIsAnchorRetired(AnchorIndex))
	{
		return;
	}
	// Copied: removing or adding a piece below must not read from an element that moved.
	const FFieldTrenchPiecePlacement Cap = M_EndAnchorCaps[AnchorIndex];
	const int32 CapPieceIndex = FindEndCapPiece(Cap);
	if (ARTSFieldTrench* JoinedTrench = M_EndAnchors->GetAnchorOccupant(AnchorIndex))
	{
		if (not M_EndAnchors->GetIsAnchorOpen(AnchorIndex))
		{
			// That trench is still being dug towards this end.
			return;
		}
		// The joined trench's first piece takes the cap's place: the end becomes a stretch of trench. A cap put back
		// later must find the ground, not the joined trench's sandbags.
		M_ExtraGroundIgnoredActors.AddUnique(JoinedTrench);
		RemovePiece(CapPieceIndex);
		return;
	}
	if (CapPieceIndex == INDEX_NONE)
	{
		// The joined trench is gone: this end is open again and is closed as it was.
		AddBuiltPiece(Cap);
	}
}

int32 ARTSFieldTrench::FindEndCapPiece(const FFieldTrenchPiecePlacement& Cap) const
{
	constexpr float SameSpotToleranceCm = 1.0f;
	constexpr float SameYawToleranceDegrees = 1.0f;
	return M_Pieces.IndexOfByPredicate([&Cap](const FFieldTrenchPieceRuntime& Piece)
	{
		return Piece.Placement.Piece == EFieldTrenchPiece::End &&
			FVector::Dist2D(Piece.Placement.Location, Cap.Location) <= SameSpotToleranceCm &&
			FMath::Abs(FRotator::NormalizeAxis(Piece.Placement.Yaw - Cap.Yaw)) <= SameYawToleranceDegrees;
	});
}

int32 ARTSFieldTrench::FindEndAnchorOfCap(const FFieldTrenchPiecePlacement& Cap) const
{
	if (not IsValid(M_EndAnchors))
	{
		return INDEX_NONE;
	}
	constexpr float SameSpotToleranceCm = 1.0f;
	constexpr float SameYawToleranceDegrees = 1.0f;
	for (int32 AnchorIndex = 0; AnchorIndex < M_EndAnchorCaps.Num(); ++AnchorIndex)
	{
		const FFieldTrenchPiecePlacement& OfferedCap = M_EndAnchorCaps[AnchorIndex];
		if (not M_EndAnchors->GetIsAnchorRetired(AnchorIndex) &&
			FVector::Dist2D(OfferedCap.Location, Cap.Location) <= SameSpotToleranceCm &&
			FMath::Abs(FRotator::NormalizeAxis(OfferedCap.Yaw - Cap.Yaw)) <= SameYawToleranceDegrees)
		{
			return AnchorIndex;
		}
	}
	return INDEX_NONE;
}

int32 ARTSFieldTrench::FindPieceJoinedToPort(
	const FFieldTrenchOpenPort& Port,
	const TArray<int32>& ExcludedPieces,
	FFieldTrenchOpenPort& OutJoinedPort) const
{
	for (int32 PieceIndex = 0; PieceIndex < M_Pieces.Num(); ++PieceIndex)
	{
		if (ExcludedPieces.Contains(PieceIndex))
		{
			continue;
		}
		for (const FFieldTrenchOpenPort& PiecePort : RTSFieldTrenchPrivate::GetPlacedPorts(M_Pieces[PieceIndex].Placement))
		{
			if (RTSFieldTrenchPrivate::GetDoPortsJoin(Port, PiecePort))
			{
				OutJoinedPort = PiecePort;
				return PieceIndex;
			}
		}
	}
	return INDEX_NONE;
}

int32 ARTSFieldTrench::FindPieceIndexOfComponent(const UPrimitiveComponent* Component) const
{
	if (Component == nullptr)
	{
		return INDEX_NONE;
	}
	return M_Pieces.IndexOfByPredicate([Component](const FFieldTrenchPieceRuntime& Piece)
	{
		return Piece.Component.Get() == Component || Piece.RampComponent.Get() == Component;
	});
}

bool ARTSFieldTrench::PlanPieceSale(const int32 PieceIndex, FFieldTrenchPieceSale& OutSale) const
{
	OutSale = FFieldTrenchPieceSale();
	if (not M_Pieces.IsValidIndex(PieceIndex) || not FRTSPlayers::IsHumanPlayer(M_OwningPlayer) ||
		GetHasUnbuiltPieces() || IsActorBeingDestroyed())
	{
		return false;
	}
	OutSale.SoldPieceIndex = ResolveSoldPieceIndex(PieceIndex);
	OutSale.RemovedPieceIndices.Add(OutSale.SoldPieceIndex);
	for (const FFieldTrenchOpenPort& SoldPort :
	     RTSFieldTrenchPrivate::GetPlacedPorts(M_Pieces[OutSale.SoldPieceIndex].Placement))
	{
		PlanSaleAtPort(SoldPort, OutSale);
	}
	for (const int32 RemovedIndex : OutSale.RemovedPieceIndices)
	{
		const FFieldTrenchPiecePlacement& Removed = M_Pieces[RemovedIndex].Placement;
		const int32 OfferedAnchor = Removed.Piece == EFieldTrenchPiece::End ? FindEndAnchorOfCap(Removed) : INDEX_NONE;
		if (OfferedAnchor != INDEX_NONE)
		{
			OutSale.RetiredEndAnchors.AddUnique(OfferedAnchor);
		}
	}
	bool bLeavesTrench = false;
	for (int32 EachIndex = 0; EachIndex < M_Pieces.Num() && not bLeavesTrench; ++EachIndex)
	{
		bLeavesTrench = M_Pieces[EachIndex].Placement.Piece != EFieldTrenchPiece::End &&
			not OutSale.RemovedPieceIndices.Contains(EachIndex);
	}
	if (not bLeavesTrench)
	{
		OutSale.bRemovesWholeTrench = true;
		OutSale.NewCaps.Reset();
		for (int32 EachIndex = 0; EachIndex < M_Pieces.Num(); ++EachIndex)
		{
			OutSale.RemovedPieceIndices.AddUnique(EachIndex);
		}
	}
	// Only what was paid for comes back: the caps the trench put down to close itself were free.
	for (const int32 RemovedIndex : OutSale.RemovedPieceIndices)
	{
		OutSale.RefundedPieceCount += M_Pieces[RemovedIndex].bWasPaidFor ? 1 : 0;
	}
	return true;
}

int32 ARTSFieldTrench::ResolveSoldPieceIndex(const int32 PickedIndex) const
{
	// A cap on its own is no length of trench: picking it sells the piece it closes, so the trench gets shorter.
	if (M_Pieces[PickedIndex].Placement.Piece != EFieldTrenchPiece::End)
	{
		return PickedIndex;
	}
	const TArray<FFieldTrenchOpenPort, TInlineAllocator<4>> CapPorts =
		RTSFieldTrenchPrivate::GetPlacedPorts(M_Pieces[PickedIndex].Placement);
	FFieldTrenchOpenPort UnusedPort;
	const int32 ClosedPiece = CapPorts.IsEmpty() ? INDEX_NONE : FindPieceJoinedToPort(CapPorts[0], {PickedIndex}, UnusedPort);
	const bool bClosesTrench = ClosedPiece != INDEX_NONE && M_Pieces[ClosedPiece].Placement.Piece != EFieldTrenchPiece::End;
	return bClosesTrench ? ClosedPiece : PickedIndex;
}

void ARTSFieldTrench::PlanSaleAtPort(const FFieldTrenchOpenPort& SoldPort, FFieldTrenchPieceSale& InOutSale) const
{
	FFieldTrenchOpenPort JoinedPort;
	const int32 JoinedIndex = FindPieceJoinedToPort(SoldPort, InOutSale.RemovedPieceIndices, JoinedPort);
	if (JoinedIndex == INDEX_NONE)
	{
		// Another trench may continue this one here, on an end anchor whose cap it replaced.
		const int32 ContinuedEnd = FindOccupiedEndAnchorAt(SoldPort.Location);
		if (ContinuedEnd != INDEX_NONE)
		{
			InOutSale.RetiredEndAnchors.AddUnique(ContinuedEnd);
		}
		return;
	}
	if (M_Pieces[JoinedIndex].Placement.Piece == EFieldTrenchPiece::End)
	{
		// The cap would close nothing.
		InOutSale.RemovedPieceIndices.AddUnique(JoinedIndex);
		return;
	}
	FFieldTrenchPiecePlacement& Cap = InOutSale.NewCaps.AddDefaulted_GetRef();
	FFieldTrenchOpenPort UnusedExit;
	FieldTrenchLayout::PlacePieceOnPort(EFieldTrenchPiece::End, 0, JoinedPort, Cap, UnusedExit);
	Cap.Location.Z = M_Pieces[JoinedIndex].GroundTransform.GetLocation().Z;
}

int32 ARTSFieldTrench::FindOccupiedEndAnchorAt(const FVector2D& PortLocation) const
{
	if (not IsValid(M_EndAnchors))
	{
		return INDEX_NONE;
	}
	for (int32 AnchorIndex = 0; AnchorIndex < M_EndAnchors->GetAnchorCount(); ++AnchorIndex)
	{
		if (not M_EndAnchors->GetIsAnchorRetired(AnchorIndex) && IsValid(M_EndAnchors->GetAnchorOccupant(AnchorIndex)) &&
			FVector2D::Distance(M_EndAnchors->GetAnchorPort(AnchorIndex).Location, PortLocation) <=
			RTSFieldTrenchPrivate::PortJoinToleranceCm)
		{
			return AnchorIndex;
		}
	}
	return INDEX_NONE;
}

bool ARTSFieldTrench::SellPiece(const int32 PieceIndex)
{
	FFieldTrenchPieceSale Sale;
	if (not PlanPieceSale(PieceIndex, Sale))
	{
		return false;
	}
	if (Sale.bRemovesWholeTrench)
	{
		// EndPlay lets go of the anchors it is joined to, and the end anchors cap the trenches that continue this one.
		Destroy();
		return true;
	}
	// First: the trenches continuing a retired end cap their own end before the pieces next to them go.
	for (const int32 AnchorIndex : Sale.RetiredEndAnchors)
	{
		if (IsValid(M_EndAnchors))
		{
			M_EndAnchors->RetirePortAnchor(AnchorIndex);
		}
	}
	TArray<int32> RemovedIndices = Sale.RemovedPieceIndices;
	// From the back, so the indices still to remove stay valid.
	RemovedIndices.Sort(TGreater<int32>());
	for (const int32 RemovedIndex : RemovedIndices)
	{
		RemovePiece(RemovedIndex);
	}
	for (const FFieldTrenchPiecePlacement& Cap : Sale.NewCaps)
	{
		const int32 CapIndex = AddBuiltPiece(Cap);
		// Not every trench offers its ends (only the human's do): no anchors here is no error.
		if (IsValid(M_EndAnchors) && M_Pieces.IsValidIndex(CapIndex))
		{
			OfferEndCapAsAnchor(M_Pieces[CapIndex]);
		}
	}
	return true;
}

int32 ARTSFieldTrench::AddBuiltPiece(const FFieldTrenchPiecePlacement& Placement)
{
	FFieldTrenchPieceRuntime& Piece = M_Pieces.AddDefaulted_GetRef();
	EnsurePieceComponents(Piece, Placement.Piece);
	Piece.Placement = Placement;
	Piece.State = EFieldTrenchPieceState::Built;
	Piece.DigProgress = 1.0f;
	FitPieceToGround(Piece);
	OnPieceBuilt(Piece);
	return M_Pieces.Num() - 1;
}

void ARTSFieldTrench::RemovePiece(const int32 PieceIndex)
{
	if (not M_Pieces.IsValidIndex(PieceIndex))
	{
		return;
	}
	const FFieldTrenchPieceRuntime RemovedPiece = M_Pieces[PieceIndex];
	M_Pieces.RemoveAt(PieceIndex);
	for (FFieldTrenchEndJoin* Join : {&M_StartJoin, &M_EndJoin})
	{
		if (Join->Piece.IsValid() && Join->Piece.Get() == RemovedPiece.Component)
		{
			// Nothing of the trench is on the anchor any more.
			ReleaseJoin(*Join);
		}
	}
	if (RemovedPiece.State == EFieldTrenchPieceState::Digging)
	{
		RefundPiece();
	}
	DestroyPieceComponents(RemovedPiece);
	ScheduleBankCutsWithout(RemovedPiece);
	if (RemovedPiece.State == EFieldTrenchPieceState::Built)
	{
		ScheduleCoverRefresh();
	}
}

void ARTSFieldTrench::ClearAllPieces()
{
	const bool bHadBuiltPiece = GetBuiltPieceCount() > 0;
	ReleaseJoin(M_StartJoin);
	ReleaseJoin(M_EndJoin);
	for (const FFieldTrenchPieceRuntime& Piece : M_Pieces)
	{
		if (Piece.State == EFieldTrenchPieceState::Digging)
		{
			RefundPiece();
		}
		DestroyPieceComponents(Piece);
		ScheduleBankCutsWithout(Piece);
	}
	M_Pieces.Reset();
	bM_IsWaitingForResources = false;
	if (bHadBuiltPiece)
	{
		ScheduleCoverRefresh();
	}
}

void ARTSFieldTrench::CancelUnbuiltPieces()
{
	for (int32 PieceIndex = M_Pieces.Num() - 1; PieceIndex >= 0; --PieceIndex)
	{
		if (M_Pieces[PieceIndex].State != EFieldTrenchPieceState::Built)
		{
			RemovePiece(PieceIndex);
		}
	}
	bM_IsWaitingForResources = false;
	SetActorTickEnabled(false);
}

int32 ARTSFieldTrench::GetBuiltPieceCount() const
{
	int32 BuiltCount = 0;
	for (const FFieldTrenchPieceRuntime& Piece : M_Pieces)
	{
		BuiltCount += Piece.State == EFieldTrenchPieceState::Built ? 1 : 0;
	}
	return BuiltCount;
}

float ARTSFieldTrench::GetSteepestPlannedSlopeDegrees() const
{
	float SteepestSlope = 0.0f;
	for (const FFieldTrenchPieceRuntime& Piece : M_Pieces)
	{
		if (Piece.State != EFieldTrenchPieceState::Built)
		{
			SteepestSlope = FMath::Max(SteepestSlope, Piece.SlopeDegrees);
		}
	}
	return SteepestSlope;
}

void ARTSFieldTrench::GetUsableCoverSockets(TArray<FRTSActorCoverSocket>& OutCoverSockets) const
{
	for (const FFieldTrenchPieceRuntime& Piece : M_Pieces)
	{
		if (Piece.State != EFieldTrenchPieceState::Built || not IsValid(Piece.Component))
		{
			continue;
		}
		AppendCoverSocketsOfPiece(Piece, OutCoverSockets);
	}
}

void ARTSFieldTrench::AppendCoverSocketsOfPiece(
	const FFieldTrenchPieceRuntime& Piece,
	TArray<FRTSActorCoverSocket>& OutCoverSockets) const
{
	const FVector PieceUp = Piece.GroundTransform.GetRotation().GetUpVector();
	const FVector PieceGround = Piece.GroundTransform.GetLocation();
	const bool bHasModification = IsValid(Piece.Modification);
	// The cover finder keeps the sockets whose names mark cover; the others are passed along unread.
	for (const FName& SocketName : Piece.Component->GetAllSocketNames())
	{
		const FTransform SocketTransform = Piece.Component->GetSocketTransform(SocketName, RTS_World);
		const FVector SocketLocation = SocketTransform.GetLocation();
		const bool bIsOperatorSocket = bHasModification &&
			Piece.Modification->GetSlot().OperatorSocketName == SocketName;
		const bool bIsKeptClear = bHasModification && not bIsOperatorSocket && FVector::Dist2D(
			SocketLocation, Piece.Modification->GetSlot().PivotLocation) < RTSFieldTrenchPrivate::ModificationClearRadiusCm;
		if (bIsKeptClear)
		{
			continue;
		}
		FRTSActorCoverSocket& CoverSocket = OutCoverSockets.AddDefaulted_GetRef();
		CoverSocket.SocketName = SocketName;
		CoverSocket.WorldTransform = SocketTransform;
		CoverSocket.bIsEmplacementOperatorSlot = bIsOperatorSocket;
		if (bIsOperatorSocket)
		{
			CoverSocket.Emplacement = Piece.Modification;
		}
		// The sockets lie on the trench floor, level with its planks; the soldier walks to the ground right under
		// his socket, which the trench leaves to the navigation mesh, and is snapped onto the socket from there.
		CoverSocket.ApproachLocation = SocketLocation + PieceUp * FVector::DotProduct(PieceGround - SocketLocation, PieceUp);
	}
}

void ARTSFieldTrench::OnSoldierCoverSocketChanged(ASquadUnit* SquadUnit, const bool bIsOnSocket)
{
	// A soldier who gives his socket up is noticed by the position itself, also when he dies on it.
	if (not bIsOnSocket || not IsValid(SquadUnit))
	{
		return;
	}
	for (const FFieldTrenchPieceRuntime& Piece : M_Pieces)
	{
		if (IsValid(Piece.Modification))
		{
			Piece.Modification->OnSoldierTookCoverSocket(SquadUnit);
		}
	}
}

ETrenchModificationRefusal ARTSFieldTrench::GetModificationRefusal(const int32 PieceIndex, const int32 Player) const
{
	if (not M_Pieces.IsValidIndex(PieceIndex) || not IsValid(M_Pieces[PieceIndex].Component))
	{
		return ETrenchModificationRefusal::NoTrenchPiece;
	}
	// Plans and trenches set up by script or laid along a spline have no player.
	if (not FRTSPlayers::IsValidPlayer(M_OwningPlayer) || Player != M_OwningPlayer)
	{
		return ETrenchModificationRefusal::NotOwnTrench;
	}
	const FFieldTrenchPieceRuntime& Piece = M_Pieces[PieceIndex];
	if (Piece.State != EFieldTrenchPieceState::Built)
	{
		return ETrenchModificationRefusal::PieceNotBuilt;
	}
	// End caps come and go as trenches are joined and sold, so nothing is set onto them.
	if (Piece.Placement.Piece == EFieldTrenchPiece::End)
	{
		return ETrenchModificationRefusal::PieceTakesNoPosition;
	}
	if (IsValid(Piece.Modification))
	{
		return ETrenchModificationRefusal::PieceAlreadyHasPosition;
	}
	return ETrenchModificationRefusal::None;
}

ETrenchModificationRefusal ARTSFieldTrench::GetModificationRefusalAtSlot(
	const int32 PieceIndex,
	const int32 Player,
	const FTrenchModificationSlot& Slot) const
{
	const ETrenchModificationRefusal PieceRefusal = GetModificationRefusal(PieceIndex, Player);
	if (PieceRefusal != ETrenchModificationRefusal::None)
	{
		return PieceRefusal;
	}
	for (const FFieldTrenchPieceRuntime& Piece : M_Pieces)
	{
		const bool bIsTooClose = IsValid(Piece.Modification) && FVector::Dist2D(
			Piece.Modification->GetSlot().PivotLocation, Slot.PivotLocation) < RTSFieldTrenchPrivate::ModificationSpacingCm;
		if (bIsTooClose)
		{
			return ETrenchModificationRefusal::TooCloseToPosition;
		}
	}
	return ETrenchModificationRefusal::None;
}

float ARTSFieldTrench::FindNearestModificationSlot(
	const FVector& Location,
	const float MaxDistance,
	int32& OutPieceIndex,
	FTrenchModificationSlot& OutSlot) const
{
	// The gun faces the side of the trench the location lies on: the cursor picks which way it looks. Only where no
	// spot looks that way (a piece with cover on one wall) does a spot facing the other way do.
	constexpr bool bOnlyFacingLocation = true;
	const float FacingDistance = FindNearestModificationSlotOnSide(
		Location, MaxDistance, bOnlyFacingLocation, OutPieceIndex, OutSlot);
	if (FacingDistance >= 0.0f)
	{
		return FacingDistance;
	}
	return FindNearestModificationSlotOnSide(Location, MaxDistance, not bOnlyFacingLocation, OutPieceIndex, OutSlot);
}

float ARTSFieldTrench::FindNearestModificationSlotOnSide(
	const FVector& Location,
	const float MaxDistance,
	const bool bOnlyFacingLocation,
	int32& OutPieceIndex,
	FTrenchModificationSlot& OutSlot) const
{
	constexpr float NoSlotFound = -1.0f;
	float NearestDistance = MaxDistance;
	OutPieceIndex = INDEX_NONE;
	for (int32 PieceIndex = 0; PieceIndex < M_Pieces.Num(); ++PieceIndex)
	{
		const UStaticMeshComponent* PieceComponent = M_Pieces[PieceIndex].Component.Get();
		if (not IsValid(PieceComponent))
		{
			continue;
		}
		for (const FName& SocketName : PieceComponent->GetAllSocketNames())
		{
			if (not RTSFieldTrenchPrivate::GetIsCoverSocketName(SocketName))
			{
				continue;
			}
			const FTrenchModificationSlot Slot = MakeModificationSlot(*PieceComponent, SocketName);
			// Measured to the post on the centreline, which the spots of both walls share, so only the side decides.
			const FVector PostToLocation = (Location - Slot.PivotLocation) * FVector(1.0f, 1.0f, 0.0f);
			const float Distance = PostToLocation.Size();
			const bool bLooksAway = FVector::DotProduct(PostToLocation, FRotator(0.0f, Slot.FacingYaw, 0.0f).Vector()) <= 0.0f;
			if (Distance > NearestDistance || (bOnlyFacingLocation && bLooksAway))
			{
				continue;
			}
			NearestDistance = Distance;
			OutPieceIndex = PieceIndex;
			OutSlot = Slot;
		}
	}
	return OutPieceIndex == INDEX_NONE ? NoSlotFound : NearestDistance;
}

FName ARTSFieldTrench::FindNearestCoverSocketOfPiece(
	const int32 PieceIndex,
	const FVector& Location,
	float& InOutNearestDistance) const
{
	FName NearestSocketName = NAME_None;
	const UStaticMeshComponent* PieceComponent = M_Pieces.IsValidIndex(PieceIndex)
		? M_Pieces[PieceIndex].Component.Get()
		: nullptr;
	if (not IsValid(PieceComponent))
	{
		return NearestSocketName;
	}
	for (const FName& SocketName : PieceComponent->GetAllSocketNames())
	{
		const float SocketDistance = FVector::Dist2D(PieceComponent->GetSocketLocation(SocketName), Location);
		if (RTSFieldTrenchPrivate::GetIsCoverSocketName(SocketName) && SocketDistance <= InOutNearestDistance)
		{
			InOutNearestDistance = SocketDistance;
			NearestSocketName = SocketName;
		}
	}
	return NearestSocketName;
}

FTrenchModificationSlot ARTSFieldTrench::MakeModificationSlot(
	const UStaticMeshComponent& PieceComponent,
	const FName SocketName) const
{
	const FTransform SocketTransform = PieceComponent.GetSocketTransform(SocketName, RTS_World);
	// The socket looks over its own wall, with the centreline behind it.
	const FVector TowardWall = SocketTransform.GetRotation().GetForwardVector().GetSafeNormal2D();
	FTrenchModificationSlot Slot;
	Slot.OperatorSocketName = SocketName;
	Slot.OperatorSocketLocation = SocketTransform.GetLocation();
	Slot.PivotLocation = Slot.OperatorSocketLocation - TowardWall * RTSFieldTrenchPrivate::CoverSocketInsetCm;
	// The gun starts looking from the soldier's socket across the post, so he stands behind it from the start.
	Slot.FacingYaw = (-TowardWall).Rotation().Yaw;
	return Slot;
}

ARTSTrenchModification* ARTSFieldTrench::AddModification(
	const int32 PieceIndex,
	const EBuildingExpansionType Type,
	const FVector& NearLocation)
{
	UWorld* World = GetWorld();
	FTrenchModificationSlot Slot;
	if (not IsValid(World) || not TryFindFreeModificationSlot(PieceIndex, NearLocation, Slot))
	{
		return nullptr;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.Owner = this;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARTSTrenchModification* Modification = World->SpawnActor<ARTSTrenchModification>(
		ARTSTrenchModification::StaticClass(), FTransform(Slot.PivotLocation), SpawnParameters);
	if (not IsValid(Modification))
	{
		return nullptr;
	}
	// Before the gun is spawned: it ignores the walls of the trench it stands in from its first shot.
	Modification->SetTrench(this);
	constexpr bool bIsPreview = false;
	Modification->InitTrenchModification(Type, M_OwningPlayer, Slot, bIsPreview);
	M_Pieces[PieceIndex].Modification = Modification;
	Modification->CrewFromOccupiedPiece();
	// The spots around the post are no cover any more, and the socket behind it is the crew's.
	ScheduleCoverRefresh();
	return Modification;
}

bool ARTSFieldTrench::GetCanAddModification(const int32 PieceIndex, const FVector& NearLocation) const
{
	FTrenchModificationSlot Slot;
	return TryFindFreeModificationSlot(PieceIndex, NearLocation, Slot);
}

bool ARTSFieldTrench::TryFindFreeModificationSlot(
	const int32 PieceIndex,
	const FVector& NearLocation,
	FTrenchModificationSlot& OutSlot) const
{
	if (GetModificationRefusal(PieceIndex, M_OwningPlayer) != ETrenchModificationRefusal::None)
	{
		return false;
	}
	float NearestDistance = TNumericLimits<float>::Max();
	const FName NearestSocketName = FindNearestCoverSocketOfPiece(PieceIndex, NearLocation, NearestDistance);
	if (NearestSocketName.IsNone())
	{
		return false;
	}
	OutSlot = MakeModificationSlot(*M_Pieces[PieceIndex].Component, NearestSocketName);
	return GetModificationRefusalAtSlot(PieceIndex, M_OwningPlayer, OutSlot) == ETrenchModificationRefusal::None;
}

void ARTSFieldTrench::RemoveModification(const int32 PieceIndex)
{
	if (not M_Pieces.IsValidIndex(PieceIndex) || not IsValid(M_Pieces[PieceIndex].Modification))
	{
		return;
	}
	M_Pieces[PieceIndex].Modification->ReleaseOperator();
	M_Pieces[PieceIndex].Modification->Destroy();
	M_Pieces[PieceIndex].Modification = nullptr;
	// The spots around the post are cover again.
	ScheduleCoverRefresh();
}

ARTSTrenchModification* ARTSFieldTrench::GetModificationOfPiece(const int32 PieceIndex) const
{
	return M_Pieces.IsValidIndex(PieceIndex) ? M_Pieces[PieceIndex].Modification.Get() : nullptr;
}

int32 ARTSFieldTrench::GetModificationCount() const
{
	int32 ModificationCount = 0;
	for (const FFieldTrenchPieceRuntime& Piece : M_Pieces)
	{
		ModificationCount += IsValid(Piece.Modification) ? 1 : 0;
	}
	return ModificationCount;
}

void ARTSFieldTrench::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TickDigging(DeltaSeconds);
}

UStaticMeshComponent* ARTSFieldTrench::CreatePieceComponent(const EFieldTrenchPiece Piece)
{
	UStaticMeshComponent* PieceComponent = NewObject<UStaticMeshComponent>(this);
	PieceComponent->SetMobility(EComponentMobility::Movable);
	PieceComponent->SetCanEverAffectNavigation(false);
	// Every channel, the project's own included: wrong custom responses put soldiers leaving a socket off their
	// navmesh point.
	PieceComponent->SetCollisionObjectType(PieceCollisionTemplate->GetCollisionObjectType());
	PieceComponent->SetCollisionResponseToChannels(PieceCollisionTemplate->GetCollisionResponseToChannels());
	PieceComponent->SetCollisionEnabled(PieceCollisionTemplate->GetCollisionEnabled());
	PieceComponent->SetGenerateOverlapEvents(PieceCollisionTemplate->GetGenerateOverlapEvents());
	ApplyHumanOwnerWeaponPassThrough(*PieceComponent);
	SetPieceMesh(*PieceComponent, Piece);
	PieceComponent->SetupAttachment(RootComponent);
	RegisterPieceComponent(*PieceComponent);
	return PieceComponent;
}

void ARTSFieldTrench::ApplyHumanOwnerWeaponPassThrough(UStaticMeshComponent& PieceComponent) const
{
	if (FRTSPlayers::HasMatchRoles())
	{
		const uint8 FriendlyMask = FRTSPlayers::GetFriendlyMask(M_OwningPlayer);
		// Keep the unmarked co-op wall when the whole human channel can pass through.
		if (FriendlyMask != 0 && FriendlyMask != FRTSPlayers::CaptureRoles().Human &&
			(FRTSPlayers::IsHumanPlayer(M_OwningPlayer) || FriendlyMask != FRTSPlayers::GetPlayerBit(M_OwningPlayer)))
		{
			FRTSPlayerCollision::SetWeaponHitResponses(&PieceComponent, M_OwningPlayer);
			return;
		}
	}
	if (not FRTSPlayers::IsHumanPlayer(M_OwningPlayer))
	{
		return;
	}
	// No owner bit: a hit on a body with the bit resolves to its owner, and AI firing lanes would then read the trench
	// wall as a hostile unit in the way and count the lane as open. The AI weapon channel stays blocked, so the trench
	// is still cover against enemy fire.
	PieceComponent.SetCollisionResponseToChannel(
		FRTSPlayerCollision::GetWeaponTraceChannel(M_OwningPlayer), ECR_Ignore);
}

UStaticMeshComponent* ARTSFieldTrench::CreateRampComponent(UStaticMeshComponent& PieceComponent,
                                                           const EFieldTrenchPiece Piece)
{
	UStaticMeshComponent* RampComponent = NewObject<UStaticMeshComponent>(this);
	RampComponent->SetMobility(EComponentMobility::Movable);
	// Never drawn: only its collision hulls matter.
	RampComponent->SetVisibility(false);
	RampComponent->SetHiddenInGame(true);
	RampComponent->SetCastShadow(false);
	FRTS_CollisionSetup::SetupVehicleRampCollision(RampComponent);
	// No collision until the piece is dug (ShowPieceState).
	RampComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetRampMesh(*RampComponent, Piece);
	RampComponent->SetupAttachment(&PieceComponent);
	RegisterPieceComponent(*RampComponent);
	return RampComponent;
}

void ARTSFieldTrench::EnsurePieceComponents(FFieldTrenchPieceRuntime& Piece, const EFieldTrenchPiece PieceType)
{
	const bool bPieceTypeChanged = Piece.Placement.Piece != PieceType;
	if (not IsValid(Piece.Component))
	{
		Piece.Component = CreatePieceComponent(PieceType);
	}
	else if (bPieceTypeChanged)
	{
		SetPieceMesh(*Piece.Component, PieceType);
	}
	if (not IsValid(Piece.RampComponent))
	{
		Piece.RampComponent = CreateRampComponent(*Piece.Component, PieceType);
	}
	else if (bPieceTypeChanged)
	{
		SetRampMesh(*Piece.RampComponent, PieceType);
	}
}

void ARTSFieldTrench::RegisterPieceComponent(UStaticMeshComponent& Component)
{
	if (bM_CreatePiecesAsConstructionScriptComponents)
	{
		// Set before registering; the component was filed under the actor as native when it was made, so it is
		// added to the construction script components by hand, which is what saves it with the level.
		Component.CreationMethod = EComponentCreationMethod::UserConstructionScript;
		BlueprintCreatedComponents.AddUnique(&Component);
		Component.RegisterComponent();
		return;
	}
	Component.RegisterComponent();
	AddInstanceComponent(&Component);
}

void ARTSFieldTrench::DestroyPieceComponents(const FFieldTrenchPieceRuntime& Piece) const
{
	// A trench position stands on its piece and goes with it; its soldier is let go first (its EndPlay).
	if (IsValid(Piece.Modification) && Piece.Modification->GetOwner() == this)
	{
		Piece.Modification->ReleaseOperator();
		Piece.Modification->Destroy();
	}
	// A copied or duplicated trench can come with references to the pieces of the trench it was copied from.
	if (IsValid(Piece.RampComponent) && Piece.RampComponent->GetOwner() == this)
	{
		Piece.RampComponent->DestroyComponent();
	}
	if (IsValid(Piece.Component) && Piece.Component->GetOwner() == this)
	{
		Piece.Component->DestroyComponent();
	}
}

void ARTSFieldTrench::SetKit(const EFieldTrenchKit NewKit)
{
	if (Kit == NewKit)
	{
		return;
	}
	Kit = NewKit;
	for (const FFieldTrenchPieceRuntime& Piece : M_Pieces)
	{
		if (IsValid(Piece.Component))
		{
			SetPieceMesh(*Piece.Component, Piece.Placement.Piece);
		}
		if (IsValid(Piece.RampComponent))
		{
			SetRampMesh(*Piece.RampComponent, Piece.Placement.Piece);
		}
	}
}

void ARTSFieldTrench::SetPieceMesh(UStaticMeshComponent& PieceComponent, const EFieldTrenchPiece Piece) const
{
	UStaticMesh* PieceMesh = Cast<UStaticMesh>(FieldTrenchLayout::GetPieceMeshPath(Piece, Kit).TryLoad());
	if (not IsValid(PieceMesh))
	{
		RTSFunctionLibrary::ReportError(
			"Field trench " + GetName() + ": could not load the mesh of piece " + UEnum::GetValueAsString(Piece) +
			" in kit " + UEnum::GetValueAsString(Kit) + ".");
	}
	PieceComponent.SetStaticMesh(PieceMesh);
}

void ARTSFieldTrench::SetRampMesh(UStaticMeshComponent& RampComponent, const EFieldTrenchPiece Piece) const
{
	UStaticMesh* RampMesh = Cast<UStaticMesh>(FieldTrenchLayout::GetPieceRampMeshPath(Piece, Kit).TryLoad());
	if (not IsValid(RampMesh))
	{
		RTSFunctionLibrary::ReportError(
			"Field trench " + GetName() + ": could not load the vehicle ramp of piece " + UEnum::GetValueAsString(Piece) +
			" in kit " + UEnum::GetValueAsString(Kit) + "; vehicles drive through that piece.");
	}
	RampComponent.SetStaticMesh(RampMesh);
}

void ARTSFieldTrench::FitPieceToGround(FFieldTrenchPieceRuntime& Piece) const
{
	using namespace RTSFieldTrenchPrivate;
	const FFieldTrenchPiecePlacement& Placement = Piece.Placement;
	const FFieldTrenchPieceDefinition& Definition = FieldTrenchLayout::GetPieceDefinition(Placement.Piece);
	// Every piece has its first port at its origin; the ground towards the other port gives the lean along it.
	const float SampleLength = (Definition.Ports.Num() >= 2 ? Definition.Ports[1].Location.X : EndCapGroundSampleLength) *
		Placement.LengthScale;
	const FRotator YawRotation(0.0f, Placement.Yaw, 0.0f);
	const FVector2D Origin(Placement.Location);
	auto ToWorld = [&YawRotation, &Origin](const float LocalX, const float LocalY)
	{
		return Origin + FVector2D(YawRotation.RotateVector(FVector(LocalX, LocalY, 0.0f)));
	};
	FVector GroundOrigin;
	FVector GroundAlong;
	FVector GroundLeft;
	FVector GroundRight;
	const float AroundHeight = Placement.Location.Z;
	const bool bHasOrigin = TryTraceGround(Origin, AroundHeight, GroundOrigin);
	const bool bHasSlope = bHasOrigin &&
		TryTraceGround(ToWorld(SampleLength, 0.0f), AroundHeight, GroundAlong) &&
		TryTraceGround(ToWorld(SampleLength * 0.5f, -GroundSampleHalfWidth), AroundHeight, GroundLeft) &&
		TryTraceGround(ToWorld(SampleLength * 0.5f, GroundSampleHalfWidth), AroundHeight, GroundRight);
	FRotator GroundRotation = YawRotation;
	if (bHasSlope)
	{
		const FVector AlongAxis = (GroundAlong - GroundOrigin) * FMath::Sign(SampleLength);
		GroundRotation = FRotationMatrix::MakeFromXY(AlongAxis, GroundRight - GroundLeft).Rotator();
	}
	Piece.GroundTransform = FTransform(GroundRotation, bHasOrigin ? GroundOrigin : Placement.Location,
	                                   FVector(Placement.LengthScale, 1.0f, 1.0f));
	const FVector PieceUp = GroundRotation.Quaternion().GetUpVector();
	Piece.SlopeDegrees = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(PieceUp.Z, -1.0f, 1.0f)));
	// The ground along the centreline and at the sides, measured from the plane the piece lies in.
	Piece.GroundGapCm = 0.0f;
	if (not bHasSlope)
	{
		return;
	}
	for (const FVector2D& LocalSample : {
		     FVector2D(SampleLength * 0.25f, 0.0f), FVector2D(SampleLength * 0.5f, 0.0f),
		     FVector2D(SampleLength * 0.75f, 0.0f), FVector2D(SampleLength, -GroundSampleHalfWidth),
		     FVector2D(SampleLength, GroundSampleHalfWidth), FVector2D(0.0f, -GroundSampleHalfWidth),
		     FVector2D(0.0f, GroundSampleHalfWidth)
	     })
	{
		FVector GroundSample;
		if (TryTraceGround(ToWorld(LocalSample.X, LocalSample.Y), AroundHeight, GroundSample))
		{
			Piece.GroundGapCm = FMath::Max(
				Piece.GroundGapCm, FMath::Abs(FVector::DotProduct(GroundSample - GroundOrigin, PieceUp)));
		}
	}
}

TArray<FFieldTrenchPiecePlacement> ARTSFieldTrench::PlanOnGround(
	const TArray<FVector2D>& DragPath,
	const float MaximumLengthCm,
	const float GroundHeight) const
{
	return PlanOnGround(DragPath, MaximumLengthCm, GroundHeight, FFieldTrenchPlanOptions());
}

TArray<FFieldTrenchPiecePlacement> ARTSFieldTrench::PlanOnGround(
	const TArray<FVector2D>& DragPath,
	const float MaximumLengthCm,
	const float GroundHeight,
	const FFieldTrenchPlanOptions& Options) const
{
	FFieldTrenchOpenPort UnusedOpenEnd;
	return PlanOnGround(DragPath, MaximumLengthCm, GroundHeight, Options, UnusedOpenEnd);
}

TArray<FFieldTrenchPiecePlacement> ARTSFieldTrench::PlanOnGround(
	const TArray<FVector2D>& DragPath,
	const float MaximumLengthCm,
	const float GroundHeight,
	const FFieldTrenchPlanOptions& Options,
	FFieldTrenchOpenPort& OutOpenEnd) const
{
	const float ShortestStraight = FieldTrenchLayout::GetPieceDefinition(EFieldTrenchPiece::Straight_125).LengthCm;
	TArray<FFieldTrenchPiecePlacement> Pieces;
	FFieldTrenchPlanOptions PassOptions = Options;
	for (const float MaximumStraight : {500.0f, 250.0f, 125.0f})
	{
		PassOptions.MaximumStraightLengthCm = FMath::Min(Options.MaximumStraightLengthCm, MaximumStraight);
		Pieces = FieldTrenchLayout::PlanAlongPath(DragPath, MaximumLengthCm, PassOptions, OutOpenEnd);
		bool bStraightsLieOnGround = true;
		for (FFieldTrenchPiecePlacement& Placement : Pieces)
		{
			Placement.Location.Z = GroundHeight;
			// Bends and caps cannot be made shorter; the shortest straight is what is left on rough ground.
			const bool bIsLongStraight = Placement.LengthCm > ShortestStraight &&
				FieldTrenchLayout::GetPieceDefinition(Placement.Piece).Ports.Num() == 2 &&
				FieldTrenchLayout::GetPieceDefinition(Placement.Piece).Ports[1].Yaw == 0.0f;
			if (not bIsLongStraight || not bStraightsLieOnGround)
			{
				continue;
			}
			FFieldTrenchPieceRuntime Probe;
			Probe.Placement = Placement;
			FitPieceToGround(Probe);
			bStraightsLieOnGround = Probe.GroundGapCm <= MaximumGroundGap;
		}
		if (bStraightsLieOnGround)
		{
			return Pieces;
		}
	}
	return Pieces;
}

bool ARTSFieldTrench::TryTraceGround(const FVector2D& GroundPoint, const float AroundHeight, FVector& OutGround) const
{
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	const FVector TraceStart(GroundPoint, AroundHeight + RTSFieldTrenchPrivate::GroundTraceHalfHeight);
	const FVector TraceEnd(GroundPoint, AroundHeight - RTSFieldTrenchPrivate::GroundTraceHalfHeight);
	// The trench blocks the landscape channel itself, for whoever looks for the ground on top of it; so may the
	// walls of what the trench is joined to.
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(FieldTrenchGround), false, this);
	for (const FFieldTrenchEndJoin* Join : {&M_StartJoin, &M_EndJoin})
	{
		if (AActor* JoinedActor = Join->GroundIgnoredActor.Get())
		{
			QueryParams.AddIgnoredActor(JoinedActor);
		}
	}
	for (const TWeakObjectPtr<AActor>& IgnoredActor : M_ExtraGroundIgnoredActors)
	{
		if (AActor* Actor = IgnoredActor.Get())
		{
			QueryParams.AddIgnoredActor(Actor);
		}
	}
	FHitResult GroundHit;
	if (not World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, COLLISION_TRACE_LANDSCAPE, QueryParams))
	{
		return false;
	}
	OutGround = GroundHit.ImpactPoint;
	return true;
}

UMaterialInterface* ARTSFieldTrench::GetPlannedMaterial()
{
	if (IsValid(M_PlannedMaterial))
	{
		return M_PlannedMaterial;
	}
	UMaterialInterface* BaseMaterial = PlannedPieceMaterial.LoadSynchronous();
	if (not IsValid(BaseMaterial))
	{
		return nullptr;
	}
	M_PlannedMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
	M_PlannedMaterial->SetScalarParameterValue(RTSFieldTrenchPrivate::PlacementOkayParameter, 1.0f);
	return M_PlannedMaterial;
}

void ARTSFieldTrench::ShowPieceState(FFieldTrenchPieceRuntime& Piece)
{
	UStaticMeshComponent* PieceComponent = Piece.Component;
	if (not IsValid(PieceComponent))
	{
		return;
	}
	const bool bIsPlanned = Piece.State == EFieldTrenchPieceState::Planned;
	// A planned piece is only a marking on the ground; nothing collides with it yet.
	PieceComponent->SetCollisionEnabled(bIsPlanned
		? ECollisionEnabled::NoCollision
		: PieceCollisionTemplate->GetCollisionEnabled());
	PieceComponent->SetVisibility(not (bIsPlanned && bM_HidePlannedPieces));
	if (IsValid(Piece.RampComponent))
	{
		// Rises with the piece while it is dug, so a vehicle parked on the spot is lifted instead of popped up.
		Piece.RampComponent->SetCollisionEnabled(bIsPlanned
			? ECollisionEnabled::NoCollision
			: ECollisionEnabled::PhysicsOnly);
	}
	ShowPieceMaterials(Piece);
	const float SinkDepth = Piece.State == EFieldTrenchPieceState::Digging
		? (1.0f - Piece.DigProgress) * DigStartDepth
		: 0.0f;
	FTransform ShownTransform = Piece.GroundTransform;
	ShownTransform.AddToTranslation(-Piece.GroundTransform.GetRotation().GetUpVector() * SinkDepth);
	PieceComponent->SetWorldTransform(ShownTransform);
	ScheduleBankCutsFor(Piece);
}

void ARTSFieldTrench::ShowPieceMaterials(const FFieldTrenchPieceRuntime& Piece)
{
	UStaticMeshComponent* PieceComponent = Piece.Component;
	const bool bIsPlanned = Piece.State == EFieldTrenchPieceState::Planned;
	UMaterialInterface* PlannedMaterial = bIsPlanned ? GetPlannedMaterial() : nullptr;
	const int32 MaterialCount = PieceComponent->GetNumMaterials();
	const bool bCutsBank = not bIsPlanned && not Piece.ChannelsInBank.IsEmpty();
	const int32 CutSlot = bCutsBank ? FieldTrenchBankCut::GetBankSlot(*PieceComponent) : INDEX_NONE;
	for (int32 MaterialIndex = 0; MaterialIndex < MaterialCount; ++MaterialIndex)
	{
		// Without an override the slot shows the mesh's own material again.
		PieceComponent->SetMaterial(
			MaterialIndex, MaterialIndex == CutSlot ? BankCutMaterial.LoadSynchronous() : PlannedMaterial);
	}
}

int32 ARTSFieldTrench::FindPieceToDig() const
{
	return M_Pieces.IndexOfByPredicate([](const FFieldTrenchPieceRuntime& Piece)
	{
		return Piece.State != EFieldTrenchPieceState::Built;
	});
}

void ARTSFieldTrench::TickDigging(const float DeltaSeconds)
{
	const int32 PieceIndex = FindPieceToDig();
	if (PieceIndex == INDEX_NONE)
	{
		SetActorTickEnabled(false);
		return;
	}
	FFieldTrenchPieceRuntime& Piece = M_Pieces[PieceIndex];
	if (Piece.State == EFieldTrenchPieceState::Planned)
	{
		M_TimeUntilResourceRetry -= DeltaSeconds;
		if (M_TimeUntilResourceRetry > 0.0f)
		{
			return;
		}
		if (not TryPayForPiece())
		{
			bM_IsWaitingForResources = true;
			ShowInsufficientResourcesText(Piece);
			M_TimeUntilResourceRetry = ResourceRetrySeconds;
			return;
		}
		bM_IsWaitingForResources = false;
		Piece.State = EFieldTrenchPieceState::Digging;
		Piece.bWasPaidFor = not M_CostPerPiece.IsEmpty();
		Piece.DigProgress = 0.0f;
	}
	const float DigSeconds = DigSecondsPerMetre * Piece.Placement.LengthCm / 100.0f;
	Piece.DigProgress = DigSeconds > KINDA_SMALL_NUMBER
		? FMath::Min(1.0f, Piece.DigProgress + DeltaSeconds / DigSeconds)
		: 1.0f;
	if (Piece.DigProgress >= 1.0f)
	{
		Piece.State = EFieldTrenchPieceState::Built;
		OnPieceBuilt(Piece);
		return;
	}
	ShowPieceState(Piece);
}

bool ARTSFieldTrench::TryPayForPiece() const
{
	if (M_CostPerPiece.IsEmpty())
	{
		return true;
	}
	if (not FRTSPlayerStates::HasPlayerState(this, M_OwningPlayer))
	{
		// An AI trench has no resources to pay from: it digs for free and nobody else pays for it.
		return true;
	}
	UPlayerResourceManager* ResourceManager = FRTSPlayerStates::GetResourceManagerOfPlayer(this, M_OwningPlayer);
	if (not IsValid(ResourceManager))
	{
		return false;
	}
	// Checked first: paying reports every shortfall to the player, and a waiting trench asks twice a second.
	if (ResourceManager->GetCanPayForCost(M_CostPerPiece) != EPlayerError::Error_None)
	{
		return false;
	}
	return ResourceManager->PayForCosts(M_CostPerPiece);
}

void ARTSFieldTrench::ShowInsufficientResourcesText(const FFieldTrenchPieceRuntime& Piece)
{
	// The text is feedback for the human about a trench they ordered.
	if (not FRTSPlayers::IsHumanPlayer(M_OwningPlayer) ||
		(FRTSPlayers::HasMatchRoles() && not FRTSPlayers::AreAllied(FRTSPlayerStates::GetLocalPlayer(this), M_OwningPlayer)))
	{
		return;
	}
	const UPlayerResourceManager* ResourceManager =
		FRTSPlayerStates::GetResourceManagerOfPlayer(this, M_OwningPlayer);
	if (not IsValid(ResourceManager))
	{
		return;
	}
	const EPlayerError Shortfall = ResourceManager->GetCanPayForCost(M_CostPerPiece);
	// The missing amount is for the whole rest of the trench: every piece not paid for yet.
	int32 UnpaidPieces = 0;
	for (const FFieldTrenchPieceRuntime& EachPiece : M_Pieces)
	{
		UnpaidPieces += EachPiece.State == EFieldTrenchPieceState::Planned ? 1 : 0;
	}
	TMap<ERTSResourceType, int32> RemainingCost;
	for (const TPair<ERTSResourceType, int32>& EachCost : M_CostPerPiece)
	{
		RemainingCost.Add(EachCost.Key, EachCost.Value * UnpaidPieces);
	}
	const int32 MissingAmount = FInsufficientResourceText::GetMissingAmountToFinish(
		*ResourceManager, Shortfall, RemainingCost);
	// The piece origin is at one end; the text rises from the middle of the piece.
	const FVector PieceMiddle = Piece.GroundTransform.TransformPosition(
		FVector(Piece.Placement.LengthCm * 0.5f, 0.f, 0.f));
	M_InsufficientResourceText.TryShow(this, Shortfall, PieceMiddle, MissingAmount);
}

void ARTSFieldTrench::RefundPiece() const
{
	// The owner that paid gets the piece back; an AI trench paid nothing and has no manager.
	UPlayerResourceManager* ResourceManager = FRTSPlayerStates::GetResourceManagerOfPlayer(this, M_OwningPlayer);
	if (M_CostPerPiece.IsEmpty() || not IsValid(ResourceManager))
	{
		return;
	}
	ResourceManager->RefundCosts(M_CostPerPiece);
}

void ARTSFieldTrench::OnPieceBuilt(FFieldTrenchPieceRuntime& Piece)
{
	ShowPieceState(Piece);
	ShowJoinOfBuiltPiece(M_StartJoin, Piece);
	ShowJoinOfBuiltPiece(M_EndJoin, Piece);
	ScheduleCoverRefresh();
}

void ARTSFieldTrench::ScheduleCoverRefresh()
{
	if (bM_CoverRefreshScheduled || not HasActorBegunPlay())
	{
		return;
	}
	bM_CoverRefreshScheduled = true;
	GetWorldTimerManager().SetTimerForNextTick(this, &ARTSFieldTrench::RefreshCover);
}

void ARTSFieldTrench::RefreshCover()
{
	bM_CoverRefreshScheduled = false;
	const UWorld* World = GetWorld();
	URTSCoverFinderWorldSubsystem* CoverSubsystem = IsValid(World)
		? World->GetSubsystem<URTSCoverFinderWorldSubsystem>()
		: nullptr;
	// No cover finder means a world without infantry cover, such as an editor preview.
	if (IsValid(CoverSubsystem))
	{
		CoverSubsystem->RefreshCoverSocketsOfActor(this);
	}
}
