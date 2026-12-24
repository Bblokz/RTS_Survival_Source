// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ForgeMeltActor.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "ForgeMeltLayoutParts.h"
#include "ForgeMeltPieceSet.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "UObject/ConstructorHelpers.h"

namespace ForgeMeltActorPrivate
{
	constexpr double FallbackMeshSize = 100.0;
	constexpr float SecondsBetweenTicks = 1.f / 30.f;
	// After a pause the engine can give the whole time since the last tick.
	constexpr double LongestStep = 0.25;

	constexpr double GateSeconds = 1.5;
	constexpr double SecondsToIdle = 1.5;
	// Only steps of heat that can be seen reach the meshes.
	constexpr double HeatSteps = 50.0;
	constexpr double DistanceTolerance = 1.0;
	constexpr double SmallestWetPart = 0.02;

	// Over this last part of a channel the shown front gets ahead of the real one.
	constexpr double OverrunLength = 600.0;

	// Start and end heat of the melt material.
	constexpr int32 HeatDataCount = 2;

	constexpr double LightHeight = 260.0;
	constexpr double LargestSplitGap = 50.0;

	int32 GetGroupIndex(const FForgeMeltPiece& Piece)
	{
		return static_cast<int32>(Piece.Type) * ForgeMeltKit::LookCount + static_cast<int32>(Piece.Look);
	}

	FLinearColor GetFallbackColour(const EForgeMeltLook Look)
	{
		return Look == EForgeMeltLook::Planned ? FLinearColor(0.2f, 0.55f, 1.f) : FLinearColor(0.9f, 0.06f, 0.03f);
	}

	/** @return Whether a mesh is nothing but metal, so that it is hidden while there is none. */
	bool GetIsOnlyMelt(const EForgeMeltPieceType Type)
	{
		return Type == EForgeMeltPieceType::Melt_400 || Type == EForgeMeltPieceType::PoolMelt ||
			Type == EForgeMeltPieceType::StairBasinMelt || Type == EForgeMeltPieceType::StairPour;
	}

	/** @return Whether a mesh has the melt material anywhere. */
	bool GetHasMelt(const EForgeMeltPieceType Type)
	{
		return GetIsOnlyMelt(Type) || Type == EForgeMeltPieceType::FoundryTap || Type == EForgeMeltPieceType::MouldInlet ||
			Type == EForgeMeltPieceType::StairFoot || Type == EForgeMeltPieceType::StairHead;
	}

	double GetRoundedHeat(const double Heat)
	{
		return FMath::RoundToDouble(FMath::Clamp(Heat, 0.0, 1.0) * HeatSteps) / HeatSteps;
	}

	double MoveTowards(const double Value, const double Target, const double LargestChange)
	{
		return Value + FMath::Clamp(Target - Value, -LargestChange, LargestChange);
	}

	/** @return Where the front of the metal is shown; it runs past the end of a full channel, so that the end gets hot too. */
	double GetShownFront(const FForgeMeltChannelState& Channel)
	{
		constexpr double Overrun = ForgeMeltLayoutParts::FrontReach * 1.5;
		// Grows before the front arrives, so that nothing jumps when the channel is full.
		const double EndShare = 1.0 - FMath::Clamp((Channel.Length - Channel.WetLength) / OverrunLength, 0.0, 1.0);
		return Channel.WetLength + Overrun * EndShare;
	}

	/** @return The first part of a bent piece; the same line, only shorter. */
	FForgeMeltPiece GetFirstPart(const FForgeMeltPiece& Piece, const double Part)
	{
		if (Part >= 1.0)
		{
			return Piece;
		}
		FForgeMeltPiece First = Piece;
		First.End = FMath::CubicInterp(Piece.Start, Piece.StartTangent, Piece.End, Piece.EndTangent, Part);
		First.StartTangent = Piece.StartTangent * Part;
		First.EndTangent = Part * FMath::CubicInterpDerivative(
			Piece.Start, Piece.StartTangent, Piece.End, Piece.EndTangent, Part);
		return First;
	}

	bool GetIsSameHeat(const FForgeMeltShownState& First, const FForgeMeltShownState& Second)
	{
		return First.StartHeat == Second.StartHeat && First.EndHeat == Second.EndHeat;
	}

	/** @return The moment at which all basins of a stair are at rest, at or after another moment. */
	double GetNextRest(const double Seconds)
	{
		constexpr double Tolerance = 1.0e-6;
		return FMath::CeilToDouble(Seconds / ForgeMeltStairMotion::HalfCycleSeconds - Tolerance) *
			ForgeMeltStairMotion::HalfCycleSeconds;
	}
}

AForgeMeltActor::AForgeMeltActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickInterval = ForgeMeltActorPrivate::SecondsBetweenTicks;
	SetCanBeDamaged(false);
	M_Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(M_Root);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> FallbackMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> FallbackMaterial(
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	M_FallbackMesh = FallbackMesh.Object;
	M_FallbackMaterial = FallbackMaterial.Object;
}

bool AForgeMeltActor::GetIsValidFallbackMesh() const
{
	if (IsValid(M_FallbackMesh))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this, TEXT("M_FallbackMesh"), TEXT("AForgeMeltActor::GetIsValidFallbackMesh"), this);
	return false;
}

const UForgeMeltPieceSet& AForgeMeltActor::GetPieceSet() const
{
	return IsValid(M_PieceSet) ? *M_PieceSet : *GetDefault<UForgeMeltPieceSet>();
}

void AForgeMeltActor::ReportMissingPieceSet()
{
	if (IsValid(M_PieceSet) || bM_HasReportedMissingPieceSet)
	{
		return;
	}
	// Once is enough: a preview is shown every frame.
	bM_HasReportedMissingPieceSet = true;
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this, TEXT("M_PieceSet"), TEXT("AForgeMeltActor::ReportMissingPieceSet"), this);
}

void AForgeMeltActor::SetPieceSet(UForgeMeltPieceSet* PieceSet)
{
	M_PieceSet = PieceSet;
}

void AForgeMeltActor::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Seconds = FMath::Clamp(static_cast<double>(DeltaSeconds), 0.0, ForgeMeltActorPrivate::LongestStep);
	M_Flow.Advance(M_Network, Seconds);
	UpdateStates(Seconds);
	ApplyStates(false);
	if (not M_Flow.GetIsMoving() && not bM_IsAnimating)
	{
		SetActorTickEnabled(false);
	}
}

void AForgeMeltActor::SetNetwork(const FForgeMeltNetwork& Network)
{
	M_Network = Network;
	bM_IsShowingPlan = false;
	M_RefusedPieces.Reset();
	// Gives the metal of a channel that was split to both halves.
	M_Flow.Advance(M_Network, 0.0);
	RefreshLayout();
	OnNetworkChanged.Broadcast();
}

void AForgeMeltActor::ShowPlan(const FForgeMeltPlan& Plan)
{
	bM_IsShowingPlan = Plan.GetIsAllowed();
	if (bM_IsShowingPlan)
	{
		M_PlanNetwork = Plan.Network;
		M_RefusedPieces.Reset();
	}
	else
	{
		M_RefusedPieces = ForgeMeltLayout::MakeRefusedLayout(Plan);
	}
	RefreshLayout();
}

void AForgeMeltActor::ClearPlan()
{
	if (not bM_IsShowingPlan && M_RefusedPieces.IsEmpty())
	{
		return;
	}
	bM_IsShowingPlan = false;
	M_RefusedPieces.Reset();
	RefreshLayout();
}

void AForgeMeltActor::SetPartBroken(const int32 ChannelId, const int32 PartIndex, const bool bIsBroken)
{
	M_Network.SetPartBroken(ChannelId, PartIndex, bIsBroken);
	M_Flow.Advance(M_Network, 0.0);
	RefreshLayout();
	OnNetworkChanged.Broadcast();
}

void AForgeMeltActor::SetPumpBroken(const int32 ChannelId, const bool bIsBroken)
{
	M_Network.SetPumpBroken(ChannelId, bIsBroken);
	M_Flow.Advance(M_Network, 0.0);
	RefreshLayout();
}

void AForgeMeltActor::SetGateOpen(const int32 ChannelId, const bool bIsOpen)
{
	M_Network.SetGateOpen(ChannelId, bIsOpen);
	// The flow only knows whether it still moves after it has seen the change.
	M_Flow.Advance(M_Network, 0.0);
	SetActorTickEnabled(true);
}

void AForgeMeltActor::FillAll()
{
	M_Flow.FillAll(M_Network);
	for (const FForgeMeltChannel& Channel : M_Network.GetChannels())
	{
		const FForgeMeltChannelFlow* Flow = M_Flow.Find(Channel.Id);
		if (Channel.Kind != EForgeMeltChannelKind::Stair || Flow == nullptr)
		{
			continue;
		}
		// So late that metal has reached the last step.
		M_ChannelStates.FindOrAdd(Channel.Id).StairSeconds =
			Channel.StepCount * ForgeMeltStairMotion::HalfCycleSeconds;
	}
	MatchStatesToNetwork();
	UpdateStates(0.0);
	ApplyStates(true);
	SetActorTickEnabled(true);
}

void AForgeMeltActor::RefreshLayout()
{
	TArray<FForgeMeltPiece> Pieces = ForgeMeltLayout::MakeLayout(GetShownNetwork());
	Pieces.Append(M_RefusedPieces);
	ShowLayout(Pieces);
	MatchStatesToNetwork();
	UpdateStates(0.0);
	ApplyStates(true);
	// The next tick finds out whether anything has to move.
	SetActorTickEnabled(true);
}

void AForgeMeltActor::ShowLayout(const TArray<FForgeMeltPiece>& Pieces)
{
	using namespace ForgeMeltActorPrivate;
	if (not GetIsValidFallbackMesh())
	{
		return;
	}
	ReportMissingPieceSet();
	TArray<TArray<const FForgeMeltPiece*>> Placed;
	TArray<TArray<const FForgeMeltPiece*>> Bent;
	Placed.SetNum(ForgeMeltKit::PieceTypeCount * ForgeMeltKit::LookCount);
	Bent.SetNum(ForgeMeltKit::PieceTypeCount * ForgeMeltKit::LookCount);
	for (const FForgeMeltPiece& Piece : Pieces)
	{
		(Piece.bIsBent ? Bent : Placed)[GetGroupIndex(Piece)].Add(&Piece);
	}
	for (int32 GroupIndex = 0; GroupIndex < Placed.Num(); ++GroupIndex)
	{
		const EForgeMeltPieceType Type = static_cast<EForgeMeltPieceType>(GroupIndex / ForgeMeltKit::LookCount);
		const EForgeMeltLook Look = static_cast<EForgeMeltLook>(GroupIndex % ForgeMeltKit::LookCount);
		ShowInstances(Type, Look, Placed[GroupIndex]);
		ShowBentPieces(Type, Look, Bent[GroupIndex]);
	}
}

FForgeMeltInstanceGroup* AForgeMeltActor::FindOrAddInstanceGroup(
	const EForgeMeltPieceType Type, const EForgeMeltLook Look, const bool bCanAdd)
{
	FForgeMeltInstanceGroup* Known = M_InstanceGroups.FindByPredicate(
		[Type, Look](const FForgeMeltInstanceGroup& Group) { return Group.Type == Type && Group.Look == Look; });
	const bool bIsUsable = Known != nullptr && IsValid(Known->Component);
	if (bIsUsable || not bCanAdd)
	{
		return bIsUsable ? Known : nullptr;
	}
	UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(this);
	if (not IsValid(Component))
	{
		return nullptr;
	}
	UStaticMesh* Mesh = GetPieceSet().GetMesh(Type);
	Component->SetStaticMesh(IsValid(Mesh) ? Mesh : M_FallbackMesh.Get());
	if (ForgeMeltActorPrivate::GetHasMelt(Type))
	{
		Component->SetNumCustomDataFloats(ForgeMeltActorPrivate::HeatDataCount);
	}
	SetupMeshComponent(*Component, Type, Look);
	FForgeMeltInstanceGroup& Group = Known != nullptr ? *Known : M_InstanceGroups.AddDefaulted_GetRef();
	Group.Component = Component;
	Group.Type = Type;
	Group.Look = Look;
	Group.ShownKeys.Reset();
	return &Group;
}

FTransform AForgeMeltActor::GetInstanceTransform(const EForgeMeltPieceType Type, const FTransform& PieceTransform) const
{
	if (IsValid(GetPieceSet().GetMesh(Type)))
	{
		return PieceTransform;
	}
	const FBox Bounds = UForgeMeltPieceSet::GetPieceBounds(Type);
	const FTransform BlockInPiece(
		FQuat::Identity, Bounds.GetCenter(), Bounds.GetSize() / ForgeMeltActorPrivate::FallbackMeshSize);
	return BlockInPiece * PieceTransform;
}

void AForgeMeltActor::ShowInstances(
	const EForgeMeltPieceType Type, const EForgeMeltLook Look, const TArray<const FForgeMeltPiece*>& Pieces)
{
	FForgeMeltInstanceGroup* Group = FindOrAddInstanceGroup(Type, Look, not Pieces.IsEmpty());
	if (Group == nullptr)
	{
		return;
	}
	TArray<uint64> Keys;
	Keys.Reserve(Pieces.Num());
	// Also when no key changed: a split gives a piece in the same place another channel.
	Group->MovingPieces.Reset();
	for (const FForgeMeltPiece* Piece : Pieces)
	{
		Keys.Add(Piece->GetKey());
		if (Piece->Motion != EForgeMeltMotion::None)
		{
			Group->MovingPieces.Add(*Piece);
		}
	}
	// All pieces of a type and look move or none does; a refused stair is in another group than a built one.
	if (Group->MovingPieces.Num() != Pieces.Num())
	{
		Group->MovingPieces.Reset();
	}
	if (Keys == Group->ShownKeys)
	{
		return;
	}
	TArray<FTransform> Transforms;
	Transforms.Reserve(Pieces.Num());
	Group->ShownStates.Reset();
	for (const FForgeMeltPiece* Piece : Pieces)
	{
		Transforms.Add(GetInstanceTransform(Type, Piece->Transform));
	}
	for (const FForgeMeltPiece& Piece : Group->MovingPieces)
	{
		Group->ShownStates.AddDefaulted_GetRef().Transform = Piece.Transform;
	}
	UInstancedStaticMeshComponent* Component = Group->Component;
	if (Component->GetInstanceCount() == Transforms.Num())
	{
		Component->BatchUpdateInstancesTransforms(0, Transforms, true, false, true);
	}
	else
	{
		Component->ClearInstances();
		Component->AddInstances(Transforms, false, true, false);
	}
	Group->ShownKeys = MoveTemp(Keys);
}

FForgeMeltBentGroup* AForgeMeltActor::FindOrAddBentGroup(
	const EForgeMeltPieceType Type, const EForgeMeltLook Look, const bool bCanAdd)
{
	FForgeMeltBentGroup* Known = M_BentGroups.FindByPredicate(
		[Type, Look](const FForgeMeltBentGroup& Group) { return Group.Type == Type && Group.Look == Look; });
	if (Known != nullptr || not bCanAdd)
	{
		return Known;
	}
	FForgeMeltBentGroup& Group = M_BentGroups.AddDefaulted_GetRef();
	Group.Type = Type;
	Group.Look = Look;
	return &Group;
}

int32 AForgeMeltActor::GetUnusedBentComponent(FForgeMeltBentGroup& Group)
{
	for (int32 ComponentIndex = 0; ComponentIndex < Group.Components.Num(); ++ComponentIndex)
	{
		if (Group.ShownKeys[ComponentIndex] == 0 && IsValid(Group.Components[ComponentIndex]))
		{
			return ComponentIndex;
		}
	}
	USplineMeshComponent* Component = NewObject<USplineMeshComponent>(this);
	if (not IsValid(Component))
	{
		return INDEX_NONE;
	}
	UStaticMesh* Mesh = GetPieceSet().GetMesh(Group.Type);
	Component->SetStaticMesh(IsValid(Mesh) ? Mesh : M_FallbackMesh.Get());
	Component->SetForwardAxis(ESplineMeshAxis::X, false);
	SetupMeshComponent(*Component, Group.Type, Group.Look);
	Group.ShownKeys.Add(0);
	Group.Pieces.AddDefaulted();
	Group.ShownStates.AddDefaulted();
	return Group.Components.Add(Component);
}

void AForgeMeltActor::BendComponent(USplineMeshComponent& Component, const FForgeMeltPiece& Piece) const
{
	if (not IsValid(GetPieceSet().GetMesh(Piece.Type)))
	{
		const FBox Bounds = UForgeMeltPieceSet::GetPieceBounds(Piece.Type);
		const FVector Size = Bounds.GetSize() / ForgeMeltActorPrivate::FallbackMeshSize;
		const FVector2D Scale(Size.Y, Size.Z);
		const FVector2D Offset(Bounds.GetCenter().Y, Bounds.GetCenter().Z);
		Component.SetStartScale(Scale, false);
		Component.SetEndScale(Scale, false);
		Component.SetStartOffset(Offset, false);
		Component.SetEndOffset(Offset, false);
	}
	// Placed at its start, so that the numbers of the bend stay small and its bounds are right.
	Component.SetWorldTransform(FTransform(Piece.Start));
	Component.SetStartAndEnd(FVector::ZeroVector, Piece.StartTangent, Piece.End - Piece.Start, Piece.EndTangent, true);
}

void AForgeMeltActor::ShowBentPieces(
	const EForgeMeltPieceType Type, const EForgeMeltLook Look, const TArray<const FForgeMeltPiece*>& Pieces)
{
	FForgeMeltBentGroup* Group = FindOrAddBentGroup(Type, Look, not Pieces.IsEmpty());
	if (Group == nullptr)
	{
		return;
	}
	TMap<uint64, const FForgeMeltPiece*> Missing;
	for (const FForgeMeltPiece* Piece : Pieces)
	{
		Missing.Add(Piece->GetKey(), Piece);
	}
	TArray<int32> Outdated;
	for (int32 ComponentIndex = 0; ComponentIndex < Group->Components.Num(); ++ComponentIndex)
	{
		uint64& ShownKey = Group->ShownKeys[ComponentIndex];
		if (ShownKey == 0)
		{
			continue;
		}
		const FForgeMeltPiece* Piece = Missing.FindRef(ShownKey);
		if (Piece == nullptr)
		{
			ShownKey = 0;
			Outdated.Add(ComponentIndex);
			continue;
		}
		// The place is the same, but its channel can have another id.
		Group->Pieces[ComponentIndex] = *Piece;
		Missing.Remove(ShownKey);
	}
	TArray<uint64> MissingKeys;
	Missing.GetKeys(MissingKeys);
	for (const uint64 Key : MissingKeys)
	{
		const int32 ComponentIndex = GetUnusedBentComponent(*Group);
		if (ComponentIndex == INDEX_NONE)
		{
			return;
		}
		USplineMeshComponent* Component = Group->Components[ComponentIndex];
		BendComponent(*Component, *Missing[Key]);
		Component->SetVisibility(true);
		Group->ShownKeys[ComponentIndex] = Key;
		Group->Pieces[ComponentIndex] = *Missing[Key];
		Group->ShownStates[ComponentIndex] = FForgeMeltShownState();
	}
	for (const int32 ComponentIndex : Outdated)
	{
		USplineMeshComponent* Component = Group->Components[ComponentIndex];
		if (Group->ShownKeys[ComponentIndex] == 0 && IsValid(Component))
		{
			Component->SetVisibility(false);
		}
	}
}

void AForgeMeltActor::MatchStatesToNetwork()
{
	const FForgeMeltNetwork& Shown = GetShownNetwork();
	for (auto State = M_ChannelStates.CreateIterator(); State; ++State)
	{
		// During a preview the real channels are kept, so that their gates and stairs go on where they were.
		if (Shown.FindChannel(State.Key()) == nullptr && M_Network.FindChannel(State.Key()) == nullptr)
		{
			State.RemoveCurrent();
		}
	}
	for (const FForgeMeltChannel& Channel : Shown.GetChannels())
	{
		FindFlowOfChannel(Channel, M_ChannelStates.FindOrAdd(Channel.Id));
	}
	M_NodeHeats.Reset();
}

void AForgeMeltActor::FindFlowOfChannel(const FForgeMeltChannel& Channel, FForgeMeltChannelState& OutState) const
{
	OutState.FlowChannelId = Channel.Id;
	OutState.FlowOffset = 0.0;
	if (not bM_IsShowingPlan || not Channel.bIsBuilt)
	{
		return;
	}
	const FForgeMeltChannel* RealChannel = M_Network.FindChannel(Channel.Id);
	const double Length = Channel.GetLength();
	if (RealChannel != nullptr &&
		FMath::Abs(RealChannel->GetLength() - Length) < ForgeMeltActorPrivate::DistanceTolerance)
	{
		return;
	}
	// The plan puts a pool in a channel, so this is one of its halves; the metal is still in the whole one.
	double RealDistance = 0.0;
	double Gap = 0.0;
	const int32 RealId = M_Network.FindNearestChannel(Channel.Curve.GetPoint(Length * 0.5), RealDistance, Gap);
	if (RealId != INDEX_NONE && Gap < ForgeMeltActorPrivate::LargestSplitGap)
	{
		OutState.FlowChannelId = RealId;
		OutState.FlowOffset = RealDistance - Length * 0.5;
	}
}

void AForgeMeltActor::UpdateStates(const double Seconds)
{
	using namespace ForgeMeltActorPrivate;
	bM_IsAnimating = false;
	for (const FForgeMeltChannel& Channel : GetShownNetwork().GetChannels())
	{
		FForgeMeltChannelState* State = M_ChannelStates.Find(Channel.Id);
		if (State == nullptr)
		{
			continue;
		}
		State->bHasChanged = false;
		State->Length = Channel.GetLength();
		UpdateMetal(Channel, *State);
		if (Channel.Kind == EForgeMeltChannelKind::Stair)
		{
			UpdateStair(Channel, Seconds, *State);
		}
		// During a preview a gate is where it is in the real network, which can have changed since the plan was made.
		const FForgeMeltChannel* RealChannel = M_Network.FindChannel(Channel.Id);
		const bool bIsGateOpen = RealChannel != nullptr ? RealChannel->bIsGateOpen : Channel.bIsGateOpen;
		const double GateTarget = bIsGateOpen ? 1.0 : 0.0;
		const double OldLift = State->GateLift;
		State->GateLift = State->bIsNew ? GateTarget : MoveTowards(OldLift, GateTarget, Seconds / GateSeconds);
		State->bIsNew = false;
		State->bHasChanged |= State->GateLift != OldLift;
		bM_IsAnimating |= State->GateLift != GateTarget || State->bIsStairMoving;
	}
	UpdateNodes();
	UpdateLights();
}

void AForgeMeltActor::UpdateMetal(const FForgeMeltChannel& Channel, FForgeMeltChannelState& InOutState) const
{
	using namespace ForgeMeltActorPrivate;
	const FForgeMeltChannelFlow* Flow = Channel.bIsBuilt ? M_Flow.Find(InOutState.FlowChannelId) : nullptr;
	const double WetLength = Flow == nullptr
		                         ? 0.0
		                         : FMath::Clamp(Flow->WetLength - InOutState.FlowOffset, 0.0, InOutState.Length);
	const double Heat = Flow == nullptr ? 0.0 : GetRoundedHeat(Flow->Heat);
	InOutState.bHasChanged |= WetLength != InOutState.WetLength || Heat != InOutState.Heat;
	InOutState.WetLength = WetLength;
	InOutState.Heat = Heat;
}

void AForgeMeltActor::UpdateStair(
	const FForgeMeltChannel& Channel, const double Seconds, FForgeMeltChannelState& InOutState) const
{
	using namespace ForgeMeltActorPrivate;
	const FForgeMeltChannelFlow* Flow = M_Flow.Find(InOutState.FlowChannelId);
	InOutState.bIsStairMoving = false;
	if (Flow == nullptr || InOutState.WetLength <= 0.0)
	{
		InOutState.bHasChanged |= InOutState.StairSeconds != ForgeMeltStairMotion::StartSeconds;
		InOutState.StairSeconds = ForgeMeltStairMotion::StartSeconds;
		InOutState.StairIdle = 0.0;
		return;
	}
	// The real channel, because a plan can be older than the damage.
	const FForgeMeltChannel* RealChannel = M_Network.FindChannel(Channel.Id);
	const FForgeMeltChannel& Current = RealChannel != nullptr ? *RealChannel : Channel;
	const bool bRuns = Flow->bIsFed && Flow->Heat >= 1.0 && not Current.bIsPumpBroken && Current.BrokenParts.IsEmpty();
	const double OldSeconds = InOutState.StairSeconds;
	const double OldIdle = InOutState.StairIdle;
	// A stair that stops first lets its basins down.
	InOutState.StairSeconds = bRuns ? OldSeconds + Seconds : FMath::Min(OldSeconds + Seconds, GetNextRest(OldSeconds));
	InOutState.StairIdle = MoveTowards(OldIdle, bRuns ? 0.0 : 1.0, Seconds / SecondsToIdle);
	InOutState.bIsStairMoving = bRuns || InOutState.StairIdle < 1.0 ||
		InOutState.StairSeconds < GetNextRest(InOutState.StairSeconds);
	InOutState.bHasChanged |= InOutState.StairSeconds != OldSeconds || InOutState.StairIdle != OldIdle;
}

void AForgeMeltActor::UpdateNodes()
{
	using namespace ForgeMeltActorPrivate;
	constexpr double NoMetal = -1.0;
	const FForgeMeltNetwork& Shown = GetShownNetwork();
	M_ChangedNodeIds.Reset();
	const auto SetHeat = [this](const int32 NodeId, const double Heat)
	{
		const double* Known = M_NodeHeats.Find(NodeId);
		if (Known != nullptr && *Known == Heat)
		{
			return;
		}
		M_NodeHeats.Add(NodeId, Heat);
		M_ChangedNodeIds.Add(NodeId);
	};
	for (const FForgeMeltNode& Node : Shown.GetNodes())
	{
		if (Node.Kind == EForgeMeltNodeKind::Tap)
		{
			SetHeat(Node.Id, 1.0);
		}
	}
	for (const FForgeMeltChannel& Channel : Shown.GetChannels())
	{
		const FForgeMeltChannelState* State = M_ChannelStates.Find(Channel.Id);
		const bool bIsFull = State != nullptr && State->WetLength > 0.0 &&
			State->WetLength >= State->Length - DistanceTolerance;
		SetHeat(Channel.EndNodeId, bIsFull ? State->Heat : NoMetal);
	}
}

void AForgeMeltActor::ApplyStates(const bool bIsForced)
{
	for (FForgeMeltInstanceGroup& Group : M_InstanceGroups)
	{
		ApplyToInstances(Group, bIsForced);
	}
	for (FForgeMeltBentGroup& Group : M_BentGroups)
	{
		ApplyToBentPieces(Group, bIsForced);
	}
}

void AForgeMeltActor::ApplyToInstances(FForgeMeltInstanceGroup& Group, const bool bIsForced) const
{
	const int32 PieceCount = Group.MovingPieces.Num();
	if (PieceCount == 0 || not IsValid(Group.Component) || Group.ShownStates.Num() != PieceCount)
	{
		return;
	}
	const bool bHasHeat = ForgeMeltActorPrivate::GetHasMelt(Group.Type);
	// Neighbours that move together go to the component in one batch.
	TArray<FTransform> Batch;
	int32 BatchStart = 0;
	const auto SendBatch = [&Group, &Batch, &BatchStart]()
	{
		if (not Batch.IsEmpty())
		{
			Group.Component->BatchUpdateInstancesTransforms(BatchStart, Batch, true, false, false);
			Batch.Reset();
		}
	};
	for (int32 PieceIndex = 0; PieceIndex < PieceCount; ++PieceIndex)
	{
		const FForgeMeltPiece& Piece = Group.MovingPieces[PieceIndex];
		if (not bIsForced && not GetHasPieceChanged(Piece))
		{
			SendBatch();
			continue;
		}
		const FForgeMeltShownState State = GetPieceState(Piece);
		FForgeMeltShownState& Shown = Group.ShownStates[PieceIndex];
		if (bHasHeat && not ForgeMeltActorPrivate::GetIsSameHeat(State, Shown))
		{
			const float Heats[ForgeMeltActorPrivate::HeatDataCount] = {State.StartHeat, State.EndHeat};
			Group.Component->SetCustomData(PieceIndex, MakeArrayView(Heats), false);
		}
		const bool bHasMoved = not State.Transform.Equals(Shown.Transform, UE_KINDA_SMALL_NUMBER);
		Shown = State;
		if (not bHasMoved)
		{
			SendBatch();
			continue;
		}
		BatchStart = Batch.IsEmpty() ? PieceIndex : BatchStart;
		Batch.Add(GetInstanceTransform(Group.Type, State.Transform));
	}
	SendBatch();
}

void AForgeMeltActor::ApplyToBentPieces(FForgeMeltBentGroup& Group, const bool bIsForced) const
{
	using namespace ForgeMeltActorPrivate;
	if (not GetHasMelt(Group.Type))
	{
		return;
	}
	for (int32 ComponentIndex = 0; ComponentIndex < Group.Components.Num(); ++ComponentIndex)
	{
		const FForgeMeltPiece& Piece = Group.Pieces[ComponentIndex];
		USplineMeshComponent* Component = Group.Components[ComponentIndex];
		const bool bIsUsed = Group.ShownKeys[ComponentIndex] != 0 && IsValid(Component);
		if (not bIsUsed || (not bIsForced && not GetHasPieceChanged(Piece)))
		{
			continue;
		}
		const FForgeMeltShownState State = GetPieceState(Piece);
		FForgeMeltShownState& Shown = Group.ShownStates[ComponentIndex];
		if (State.WetPart > 0.0 && not GetIsSameHeat(State, Shown))
		{
			Component->SetCustomPrimitiveDataVector2(0, FVector2D(State.StartHeat, State.EndHeat));
		}
		if (State.WetPart != Shown.WetPart && State.WetPart > 0.0)
		{
			BendComponent(*Component, GetFirstPart(Piece, State.WetPart));
		}
		if ((State.WetPart > 0.0) != (Shown.WetPart > 0.0))
		{
			Component->SetVisibility(State.WetPart > 0.0);
		}
		Shown = State;
	}
}

bool AForgeMeltActor::GetHasPieceChanged(const FForgeMeltPiece& Piece) const
{
	if (Piece.Motion == EForgeMeltMotion::PoolMelt)
	{
		return M_ChangedNodeIds.Contains(Piece.NodeId);
	}
	const FForgeMeltChannelState* Channel = M_ChannelStates.Find(Piece.ChannelId);
	return Channel != nullptr && Channel->bHasChanged;
}

FForgeMeltShownState AForgeMeltActor::GetPieceState(const FForgeMeltPiece& Piece) const
{
	FForgeMeltShownState State;
	State.Transform = Piece.Transform;
	State.StartHeat = 0.f;
	State.EndHeat = 0.f;
	if (Piece.Motion == EForgeMeltMotion::PoolMelt)
	{
		SetPoolState(Piece, State);
		return State;
	}
	const FForgeMeltChannelState* Channel = M_ChannelStates.Find(Piece.ChannelId);
	// Pieces of a refused line belong to no channel and stay at rest.
	if (Channel == nullptr || Piece.Motion == EForgeMeltMotion::None)
	{
		return State;
	}
	switch (Piece.Motion)
	{
	case EForgeMeltMotion::Melt:
		SetMeltState(Piece, *Channel, State);
		return State;
	case EForgeMeltMotion::GateLeaf:
		State.Transform.AddToTranslation(FVector(0.0, 0.0, Channel->GateLift * ForgeMeltKit::GateLift));
		return State;
	default:
		SetStairState(Piece, *Channel, State);
		return State;
	}
}

void AForgeMeltActor::SetMeltState(
	const FForgeMeltPiece& Piece, const FForgeMeltChannelState& Channel, FForgeMeltShownState& OutState) const
{
	using namespace ForgeMeltActorPrivate;
	const bool bIsOnlyMelt = GetIsOnlyMelt(Piece.Type);
	const double Length = FMath::Max(Piece.FlowEnd - Piece.FlowStart, 1.0);
	const double Front = GetShownFront(Channel);
	// The mesh goes on to where the front has set hard, but not over the dry trough ahead of it.
	const double FrontPart = FMath::Clamp(
		(Front + ForgeMeltLayoutParts::FrontReach - Piece.FlowStart) / Length, 0.0, 1.0);
	const bool bIsWet = Channel.WetLength > 0.0 && FrontPart > SmallestWetPart;
	const double WetPart = bIsOnlyMelt ? FrontPart : 1.0;
	if (bIsWet)
	{
		const FVector2D Heats = ForgeMeltLayoutParts::GetMeltHeats(
			Piece.FlowStart, Piece.FlowStart + Length * WetPart, Front, Channel.Heat);
		OutState.StartHeat = static_cast<float>(Heats.X);
		OutState.EndHeat = static_cast<float>(Heats.Y);
	}
	// Metal that is part of the mesh of a foot or head only changes its heat.
	if (not bIsOnlyMelt)
	{
		return;
	}
	OutState.WetPart = bIsWet ? WetPart : 0.0;
	if (Piece.bIsBent)
	{
		return;
	}
	if (not bIsWet)
	{
		OutState.Transform = ForgeMeltLayoutParts::GetHidden(Piece.Transform);
		return;
	}
	OutState.Transform.SetScale3D(Piece.Transform.GetScale3D() * FVector(WetPart, 1.0, 1.0));
}

void AForgeMeltActor::SetPoolState(const FForgeMeltPiece& Piece, FForgeMeltShownState& OutState) const
{
	const double* KnownHeat = M_NodeHeats.Find(Piece.NodeId);
	const bool bHasMetal = KnownHeat != nullptr && *KnownHeat >= 0.0;
	if (bHasMetal)
	{
		OutState.StartHeat = static_cast<float>(*KnownHeat);
		OutState.EndHeat = OutState.StartHeat;
		return;
	}
	if (ForgeMeltActorPrivate::GetIsOnlyMelt(Piece.Type))
	{
		OutState.Transform = ForgeMeltLayoutParts::GetHidden(Piece.Transform);
	}
}

void AForgeMeltActor::SetStairState(
	const FForgeMeltPiece& Piece, const FForgeMeltChannelState& Channel, FForgeMeltShownState& OutState) const
{
	FForgeMeltStepPose Pose = ForgeMeltLayout::GetStepPose(Piece.StepIndex, Piece.StepRise, Channel.StairSeconds);
	const bool bHasMetal = Channel.WetLength > Piece.FlowStart;
	// Basins that wait fill up.
	Pose.Fill = bHasMetal ? FMath::Lerp(Pose.Fill, 1.0, Channel.StairIdle) : 0.0;
	Pose.bIsPouring &= bHasMetal;
	OutState.Transform = ForgeMeltLayout::GetPosedTransform(Piece, Pose);
	OutState.StartHeat = static_cast<float>(Channel.Heat);
	OutState.EndHeat = OutState.StartHeat;
}

void AForgeMeltActor::UpdateLights()
{
	const FForgeMeltNetwork& Shown = GetShownNetwork();
	TArray<FVector> Places;
	for (const FForgeMeltChannel& Channel : Shown.GetChannels())
	{
		const FForgeMeltChannelState* State = M_ChannelStates.Find(Channel.Id);
		if (Channel.Kind == EForgeMeltChannelKind::Stair && State != nullptr && State->bIsStairMoving)
		{
			Places.Add(Channel.GetLocation(State->Length * 0.5));
		}
	}
	for (const FForgeMeltNode& Node : Shown.GetNodes())
	{
		constexpr double SmallestHeat = 0.5;
		if (Node.Kind == EForgeMeltNodeKind::Pool && Node.bIsBuilt && M_NodeHeats.FindRef(Node.Id) > SmallestHeat)
		{
			Places.Add(Node.Location);
		}
	}
	const int32 LightCount = FMath::Clamp(M_LargestLightCount, 0, Places.Num());
	for (int32 LightIndex = 0; LightIndex < FMath::Max(LightCount, M_Lights.Num()); ++LightIndex)
	{
		const bool bIsOn = LightIndex < LightCount;
		UPointLightComponent* Light = GetOrAddLight(LightIndex);
		if (not IsValid(Light))
		{
			return;
		}
		if (bIsOn)
		{
			const FVector Place = Places[LightIndex] + FVector(0.0, 0.0, ForgeMeltActorPrivate::LightHeight);
			// The component skips a move to the same place.
			Light->SetWorldLocation(Place);
		}
		if (Light->IsVisible() != bIsOn)
		{
			Light->SetVisibility(bIsOn);
		}
	}
}

UPointLightComponent* AForgeMeltActor::GetOrAddLight(const int32 LightIndex)
{
	if (M_Lights.IsValidIndex(LightIndex))
	{
		return M_Lights[LightIndex];
	}
	UPointLightComponent* Light = NewObject<UPointLightComponent>(this);
	if (not IsValid(Light))
	{
		return nullptr;
	}
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetCastShadows(false);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(M_LightIntensity);
	Light->SetAttenuationRadius(M_LightRadius);
	Light->SetLightColor(M_LightColour);
	Light->SetupAttachment(M_Root);
	Light->RegisterComponent();
	M_Lights.Add(Light);
	return Light;
}

void AForgeMeltActor::SetupMeshComponent(
	UMeshComponent& Component, const EForgeMeltPieceType Type, const EForgeMeltLook Look)
{
	Component.SetMobility(EComponentMobility::Movable);
	Component.SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component.SetGenerateOverlapEvents(false);
	Component.SetCanEverAffectNavigation(false);
	Component.SetCastShadow(Look == EForgeMeltLook::Built && not ForgeMeltActorPrivate::GetIsOnlyMelt(Type));
	Component.SetupAttachment(M_Root);
	ApplyLook(Component, Look);
	Component.RegisterComponent();
}

void AForgeMeltActor::ApplyLook(UMeshComponent& Component, const EForgeMeltLook Look)
{
	if (Look == EForgeMeltLook::Built)
	{
		return;
	}
	UMaterialInterface* Material = GetPieceSet().GetPreviewMaterial(Look);
	if (not IsValid(Material))
	{
		Material = GetFallbackLookMaterial(Look);
	}
	for (int32 SlotIndex = 0; SlotIndex < Component.GetNumMaterials(); ++SlotIndex)
	{
		Component.SetMaterial(SlotIndex, Material);
	}
}

UMaterialInterface* AForgeMeltActor::GetFallbackLookMaterial(const EForgeMeltLook Look)
{
	const TObjectPtr<UMaterialInstanceDynamic>* Known = M_FallbackLookMaterials.Find(Look);
	if (Known != nullptr && IsValid(*Known))
	{
		return *Known;
	}
	UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(M_FallbackMaterial, this);
	if (not IsValid(Material))
	{
		return nullptr;
	}
	Material->SetVectorParameterValue(TEXT("Color"), ForgeMeltActorPrivate::GetFallbackColour(Look));
	M_FallbackLookMaterials.Add(Look, Material);
	return Material;
}
