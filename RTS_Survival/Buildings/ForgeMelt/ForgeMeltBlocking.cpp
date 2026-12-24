// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ForgeMeltBlocking.h"

#include "AI/Navigation/NavigationRelevantData.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "ForgeMeltActor.h"
#include "ForgeMeltCrossings.h"
#include "ForgeMeltLayout.h"
#include "ForgeMeltRoute.h"
#include "GameFramework/Actor.h"
#include "Hash/CityHash.h"
#include "NavAreas/NavArea_Null.h"
#include "RTS_Survival/Navigation/VehicleNavFootprint/RTSVehicleNavFootprintSubsystem.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"

namespace ForgeMeltBlockingPrivate
{
	// A change makes at most this much of a channel again, on both sides of it.
	constexpr double SliceLength = 1600.0;
	constexpr double ChunkLength = 400.0;
	constexpr double SmallestChunk = 1.0;

	// The navmesh lies a little under or over the ground; the block reaches past it on both sides.
	constexpr double NavDepth = 200.0;
	constexpr double NavHeight = 150.0;

	double GetHalfWidth(const FForgeMeltChannel& Channel)
	{
		return Channel.Kind == EForgeMeltChannelKind::Stair ? ForgeMeltKit::StairHalfWidth : ForgeMeltKit::FoundationHalfWidth;
	}

	/** @return The overlap of a range with each of some other ranges, cut into chunks. */
	TArray<FVector2D> GetChunks(const FVector2D& Range, const TArray<FVector2D>& Within)
	{
		TArray<FVector2D> Chunks;
		for (const FVector2D& Other : Within)
		{
			const double From = FMath::Max(Range.X, Other.X);
			const double To = FMath::Min(Range.Y, Other.Y);
			if (To - From < SmallestChunk)
			{
				continue;
			}
			const int32 Count = FMath::Max(1, FMath::CeilToInt32((To - From) / ChunkLength));
			for (int32 Index = 0; Index < Count; ++Index)
			{
				Chunks.Add(FVector2D(FMath::Lerp(From, To, static_cast<double>(Index) / Count),
				                     FMath::Lerp(From, To, static_cast<double>(Index + 1) / Count)));
			}
		}
		return Chunks;
	}

	/** @return The parts of a channel that stand; a stair keeps standing with destroyed steps. */
	TArray<FVector2D> GetStandingRanges(const FForgeMeltChannel& Channel)
	{
		TArray<FVector2D> Ranges;
		double From = 0.0;
		if (Channel.Kind == EForgeMeltChannelKind::Flow)
		{
			for (const int32 BrokenPart : Channel.BrokenParts)
			{
				const FVector2D Broken = Channel.GetPartRange(BrokenPart);
				Ranges.Add(FVector2D(From, Broken.X));
				From = Broken.Y;
			}
		}
		Ranges.Add(FVector2D(From, Channel.GetLength()));
		return Ranges;
	}

	FForgeMeltNavBlock MakeNavBlock(const FForgeMeltChannel& Channel, const FVector2D& Chunk)
	{
		const double HalfWidth = GetHalfWidth(Channel);
		const FVector2D From = Channel.Curve.GetPoint(Chunk.X);
		const FVector2D To = Channel.Curve.GetPoint(Chunk.Y);
		const FVector2D FromSide = ForgeMeltMath::GetRight(Channel.Curve.GetYawAt(Chunk.X)) * HalfWidth;
		const FVector2D ToSide = ForgeMeltMath::GetRight(Channel.Curve.GetYawAt(Chunk.Y)) * HalfWidth;
		const double FromGround = ForgeMeltRoute::GetGround(Channel.Knots, Chunk.X);
		const double ToGround = ForgeMeltRoute::GetGround(Channel.Knots, Chunk.Y);
		FForgeMeltNavBlock Block;
		Block.Corners = {From - FromSide, To - ToSide, To + ToSide, From + FromSide};
		Block.MinZ = FMath::Min(FromGround, ToGround) - NavDepth;
		Block.MaxZ = FMath::Max(FromGround, ToGround) + NavHeight;
		return Block;
	}

	/** @brief A box along a chunk of a channel, with the slope of its bed. */
	struct FChunkFrame
	{
		FTransform Transform = FTransform::Identity;
		double HalfLength = 0.0;
		// How much further the box has to reach on the outside of a bend, per centimetre from the middle.
		double Fan = 0.0;
	};

	FChunkFrame GetChunkFrame(const FForgeMeltChannel& Channel, const FVector2D& Chunk)
	{
		const FVector From = Channel.GetLocation(Chunk.X);
		const FVector To = Channel.GetLocation(Chunk.Y);
		const double Turn = ForgeMeltMath::WrapAngle(Channel.Curve.GetYawAt(Chunk.Y) - Channel.Curve.GetYawAt(Chunk.X));
		FChunkFrame Frame;
		Frame.Transform = FTransform(
			FRotationMatrix::MakeFromXZ(To - From, FVector::UpVector).ToQuat(), (From + To) * 0.5);
		Frame.HalfLength = FVector::Distance(From, To) * 0.5;
		Frame.Fan = FMath::Abs(Turn) * 0.5;
		return Frame;
	}

	FForgeMeltBox MakeBody(const FForgeMeltChannel& Channel, const FVector2D& Chunk)
	{
		const FChunkFrame Frame = GetChunkFrame(Channel, Chunk);
		const double HalfWidth = GetHalfWidth(Channel);
		const double Middle = (Chunk.X + Chunk.Y) * 0.5;
		const double Gap =
			ForgeMeltRoute::GetBed(Channel.Knots, Middle) - ForgeMeltRoute::GetGround(Channel.Knots, Middle);
		// A stair is solid down to the ground.
		const double Depth = Channel.Kind == EForgeMeltChannelKind::Stair
			                     ? FMath::Clamp(Gap, ForgeMeltKit::RaisedUnderside, ForgeMeltKit::StairBaseDepth)
			                     : ForgeMeltKit::RaisedUnderside;
		FForgeMeltBox Box;
		Box.HalfExtent = FVector(
			Frame.HalfLength + Frame.Fan * HalfWidth, HalfWidth, (ForgeMeltKit::RimHeight + Depth) * 0.5);
		Box.Transform = FTransform(FVector(0.0, 0.0, (ForgeMeltKit::RimHeight - Depth) * 0.5)) * Frame.Transform;
		return Box;
	}

	/** Adds a flat deck and a ramp to the ground on each side. */
	void AddCrossingBoxes(const FForgeMeltChannel& Channel, const FVector2D& Chunk, TArray<FForgeMeltBox>& OutBoxes)
	{
		constexpr double FootDepth = 40.0;
		constexpr double HalfThickness = 20.0;
		constexpr double Deck = ForgeMeltKit::LidDeckHalfWidth;
		constexpr double Foot = ForgeMeltKit::LidFootHalfWidth;
		constexpr double Rise = ForgeMeltKit::LidTop + FootDepth;
		const FChunkFrame Frame = GetChunkFrame(Channel, Chunk);
		const double HalfLength = Frame.HalfLength + Frame.Fan * Foot;

		FForgeMeltBox DeckBox;
		DeckBox.Use = EForgeMeltBoxUse::Crossing;
		DeckBox.HalfExtent = FVector(HalfLength, Deck, HalfThickness);
		DeckBox.Transform = FTransform(FVector(0.0, 0.0, ForgeMeltKit::LidTop - HalfThickness)) * Frame.Transform;
		OutBoxes.Add(DeckBox);

		const double RampLength = FMath::Sqrt(FMath::Square(Foot - Deck) + FMath::Square(Rise));
		for (const double Side : {-1.0, 1.0})
		{
			const FVector Across = FVector(0.0, Foot - Deck, -Side * Rise) / RampLength;
			const FVector Up = FVector(0.0, Side * Rise, Foot - Deck) / RampLength;
			const FVector TopMiddle(0.0, Side * (Foot + Deck) * 0.5, (ForgeMeltKit::LidTop - FootDepth) * 0.5);
			FForgeMeltBox RampBox;
			RampBox.Use = EForgeMeltBoxUse::Crossing;
			RampBox.HalfExtent = FVector(HalfLength, RampLength * 0.5, HalfThickness);
			RampBox.Transform = FTransform(
				FRotationMatrix::MakeFromYZ(Across, Up).ToQuat(), TopMiddle - Up * HalfThickness) * Frame.Transform;
			OutBoxes.Add(RampBox);
		}
	}

	FForgeMeltNavBlock MakeNavBox(const FTransform& Transform, const FVector2D& HalfExtent)
	{
		const FForgeMeltObstacle Area = FForgeMeltObstacle::MakeBox(
			FVector2D(Transform.GetLocation()), Transform.Rotator().Yaw, HalfExtent);
		FForgeMeltNavBlock Block;
		Block.Corners = Area.Corners;
		Block.MinZ = Transform.GetLocation().Z - NavDepth;
		Block.MaxZ = Transform.GetLocation().Z + NavHeight;
		return Block;
	}

	void AddChannelSlices(
		const FForgeMeltChannel& Channel, const TArray<FVector2D>& ClosedRanges, TArray<FForgeMeltBlockingSlice>& OutSlices)
	{
		const TArray<FVector2D> StandingRanges = GetStandingRanges(Channel);
		const double Length = Channel.GetLength();
		for (double From = 0.0; From < Length; From += SliceLength)
		{
			const FVector2D Range(From, FMath::Min(From + SliceLength, Length));
			FForgeMeltBlockingSlice Slice;
			for (const FVector2D& Chunk : GetChunks(Range, ClosedRanges))
			{
				Slice.NavBlocks.Add(MakeNavBlock(Channel, Chunk));
			}
			for (const FVector2D& Chunk : GetChunks(Range, StandingRanges))
			{
				Slice.Boxes.Add(MakeBody(Channel, Chunk));
			}
			OutSlices.Add(MoveTemp(Slice));
		}
		for (const double Centre : Channel.LidCentres)
		{
			const FVector2D Range(Centre - ForgeMeltKit::LidLength * 0.5, Centre + ForgeMeltKit::LidLength * 0.5);
			FForgeMeltBlockingSlice Slice;
			for (const FVector2D& Chunk : GetChunks(Range, StandingRanges))
			{
				AddCrossingBoxes(Channel, Chunk, Slice.Boxes);
			}
			OutSlices.Add(MoveTemp(Slice));
		}
	}

	FForgeMeltBlockingSlice MakePoolSlice(const FForgeMeltNode& Node)
	{
		constexpr int32 CornerCount = 12;
		constexpr double ColumnRadius = 150.0;
		const bool bIsHigh = Node.Location.Z - Node.Ground >= ForgeMeltRules::UnderpassBedHeight;
		const double Radius = bIsHigh ? ColumnRadius : ForgeMeltKit::PoolRadius;
		FForgeMeltNavBlock Block;
		for (int32 CornerIndex = 0; CornerIndex < CornerCount; ++CornerIndex)
		{
			const double Yaw = UE_DOUBLE_TWO_PI * CornerIndex / CornerCount;
			Block.Corners.Add(FVector2D(Node.Location) + ForgeMeltMath::GetDirection(Yaw) * Radius);
		}
		Block.MinZ = Node.Ground - NavDepth;
		Block.MaxZ = Node.Ground + NavHeight;

		// Of the same area as the round pool.
		constexpr double BodyHalfWidth = ForgeMeltKit::PoolRadius * 0.886;
		constexpr double BodyHeight = ForgeMeltKit::RimHeight + ForgeMeltKit::PoolBaseDepth;
		FForgeMeltBox Body;
		Body.HalfExtent = FVector(BodyHalfWidth, BodyHalfWidth, BodyHeight * 0.5);
		Body.Transform = FTransform(
			Node.Location + FVector(0.0, 0.0, (ForgeMeltKit::RimHeight - ForgeMeltKit::PoolBaseDepth) * 0.5));

		FForgeMeltBlockingSlice Slice;
		Slice.NavBlocks.Add(Block);
		Slice.Boxes.Add(Body);
		return Slice;
	}

	/** Adds what stands on the ground beside or below the channels: piers and pump houses. */
	void AddPieceSlices(const FForgeMeltNetwork& Network, TArray<FForgeMeltBlockingSlice>& OutSlices)
	{
		const FVector2D PierHalfExtent(128.0, 178.0);
		const FVector PumpHalfExtent(230.0, 150.0, 190.0);
		for (const FForgeMeltPiece& Piece : ForgeMeltLayout::MakeLayout(Network))
		{
			const bool bIsPump =
				Piece.Type == EForgeMeltPieceType::StairPump || Piece.Type == EForgeMeltPieceType::StairPumpBroken;
			if (not bIsPump && Piece.Type != EForgeMeltPieceType::PierFoot)
			{
				continue;
			}
			const FForgeMeltChannel* Channel = Network.FindChannel(Piece.ChannelId);
			if (Channel == nullptr || not Channel->bIsBuilt)
			{
				continue;
			}
			FForgeMeltBlockingSlice Slice;
			Slice.NavBlocks.Add(MakeNavBox(Piece.Transform, bIsPump ? FVector2D(PumpHalfExtent) : PierHalfExtent));
			if (bIsPump)
			{
				FForgeMeltBox Body;
				Body.HalfExtent = PumpHalfExtent;
				Body.Transform = FTransform(FVector(0.0, 0.0, PumpHalfExtent.Z)) * Piece.Transform;
				Slice.Boxes.Add(Body);
			}
			OutSlices.Add(MoveTemp(Slice));
		}
	}

	FBox GetBounds(const TArray<FForgeMeltNavBlock>& Blocks)
	{
		FBox Bounds(ForceInit);
		for (const FForgeMeltNavBlock& Block : Blocks)
		{
			for (const FVector2D& Corner : Block.Corners)
			{
				Bounds += FVector(Corner, Block.MinZ);
				Bounds += FVector(Corner, Block.MaxZ);
			}
		}
		return Bounds;
	}

	void AddToKey(const FVector& Vector, const double Unit, TArray<int32>& OutNumbers)
	{
		OutNumbers.Add(FMath::RoundToInt32(Vector.X / Unit));
		OutNumbers.Add(FMath::RoundToInt32(Vector.Y / Unit));
		OutNumbers.Add(FMath::RoundToInt32(Vector.Z / Unit));
	}
}

uint64 FForgeMeltBlockingSlice::GetKey() const
{
	using namespace ForgeMeltBlockingPrivate;
	constexpr double Centimetre = 1.0;
	constexpr double DirectionUnit = 0.001;
	TArray<int32> Numbers;
	Numbers.Add(NavBlocks.Num());
	for (const FForgeMeltNavBlock& Block : NavBlocks)
	{
		for (const FVector2D& Corner : Block.Corners)
		{
			AddToKey(FVector(Corner, Block.MinZ), Centimetre, Numbers);
		}
		Numbers.Add(FMath::RoundToInt32(Block.MaxZ));
	}
	for (const FForgeMeltBox& Box : Boxes)
	{
		Numbers.Add(static_cast<int32>(Box.Use));
		AddToKey(Box.Transform.GetLocation(), Centimetre, Numbers);
		AddToKey(Box.Transform.GetUnitAxis(EAxis::X), DirectionUnit, Numbers);
		AddToKey(Box.Transform.GetUnitAxis(EAxis::Z), DirectionUnit, Numbers);
		AddToKey(Box.HalfExtent, Centimetre, Numbers);
	}
	return CityHash64(reinterpret_cast<const char*>(Numbers.GetData()), Numbers.Num() * sizeof(int32));
}

TArray<FForgeMeltBlockingSlice> ForgeMeltBlocking::MakeSlices(const FForgeMeltNetwork& Network)
{
	using namespace ForgeMeltBlockingPrivate;
	TMap<int32, TArray<FVector2D>> ClosedRanges;
	for (const FForgeMeltBarrier& Barrier : ForgeMeltCrossings::GetBarriers(Network))
	{
		ClosedRanges.FindOrAdd(Barrier.ChannelId).Add(FVector2D(Barrier.StartDistance, Barrier.EndDistance));
	}
	TArray<FForgeMeltBlockingSlice> Slices;
	for (const FForgeMeltChannel& Channel : Network.GetChannels())
	{
		if (Channel.bIsBuilt)
		{
			AddChannelSlices(Channel, ClosedRanges.FindRef(Channel.Id), Slices);
		}
	}
	for (const FForgeMeltNode& Node : Network.GetNodes())
	{
		if (Node.bIsBuilt && Node.Kind == EForgeMeltNodeKind::Pool)
		{
			Slices.Add(MakePoolSlice(Node));
		}
	}
	AddPieceSlices(Network, Slices);
	return Slices;
}

UForgeMeltNavBlockComponent::UForgeMeltNavBlockComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = false;
	// Closed for soldiers too, unlike the vehicle area of the buildings. The navmesh keeps each agent's own radius clear of it.
	AreaClass = UNavArea_Null::StaticClass();
	bAttachToOwnersRoot = false;
	bNavigationRelevant = true;
	bIncludeAgentHeight = true;
}

void UForgeMeltNavBlockComponent::CalcAndCacheBounds() const
{
	// Not the parent's, which follows the root of the owner.
	CalculateBounds();
}

void UForgeMeltNavBlockComponent::CalculateBounds() const
{
	ComponentBounds.Reset();
	Bounds = ForgeMeltBlockingPrivate::GetBounds(M_Blocks);
	if (not Bounds.IsValid)
	{
		// The navigation system needs a valid box, also when there is nothing in it.
		const AActor* Owner = GetOwner();
		Bounds = FBox::BuildAABB(IsValid(Owner) ? Owner->GetActorLocation() : FVector::ZeroVector, FVector(1.0));
	}
}

void UForgeMeltNavBlockComponent::GetNavigationData(FNavigationRelevantData& Data) const
{
	for (const FForgeMeltNavBlock& Block : M_Blocks)
	{
		TArray<FVector> Points;
		Points.Reserve(Block.Corners.Num() * 2);
		for (const FVector2D& Corner : Block.Corners)
		{
			Points.Add(FVector(Corner, Block.MinZ));
			Points.Add(FVector(Corner, Block.MaxZ));
		}
		FAreaNavModifier AreaModifier(Points, ENavigationCoordSystem::Unreal, FTransform::Identity, AreaClass);
		AreaModifier.SetIncludeAgentHeight(bIncludeAgentHeight);
		Data.Modifiers.Add(AreaModifier);
	}
}

UForgeMeltBlockingComponent::UForgeMeltBlockingComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UForgeMeltBlockingComponent* UForgeMeltBlockingComponent::AddTo(AForgeMeltActor& MeltActor)
{
	if (UForgeMeltBlockingComponent* Existing = MeltActor.FindComponentByClass<UForgeMeltBlockingComponent>())
	{
		return Existing;
	}
	UForgeMeltBlockingComponent* Blocking = NewObject<UForgeMeltBlockingComponent>(&MeltActor);
	Blocking->RegisterComponent();
	MeltActor.AddInstanceComponent(Blocking);
	MeltActor.OnNetworkChanged.AddUObject(Blocking, &UForgeMeltBlockingComponent::OnMeltNetworkChanged);
	Blocking->OnMeltNetworkChanged();
	return Blocking;
}

void UForgeMeltBlockingComponent::OnMeltNetworkChanged()
{
	const AForgeMeltActor* MeltActor = Cast<AForgeMeltActor>(GetOwner());
	if (IsValid(MeltActor))
	{
		SetNetwork(MeltActor->GetNetwork());
	}
}

void UForgeMeltBlockingComponent::SetNetwork(const FForgeMeltNetwork& Network)
{
	TMap<uint64, FForgeMeltBlockingSlice> Wanted;
	for (FForgeMeltBlockingSlice& Slice : ForgeMeltBlocking::MakeSlices(Network))
	{
		if (not Slice.GetIsEmpty())
		{
			const uint64 Key = Slice.GetKey();
			Wanted.Add(Key, MoveTemp(Slice));
		}
	}
	for (auto Iterator = M_Slices.CreateIterator(); Iterator; ++Iterator)
	{
		if (not Wanted.Contains(Iterator.Key()))
		{
			DestroyParts(Iterator.Value());
			Iterator.RemoveCurrent();
		}
	}
	for (const TPair<uint64, FForgeMeltBlockingSlice>& Slice : Wanted)
	{
		if (not M_Slices.Contains(Slice.Key))
		{
			AddSlice(Slice.Key, Slice.Value);
		}
	}
}

void UForgeMeltBlockingComponent::AddSlice(const uint64 Key, const FForgeMeltBlockingSlice& Slice)
{
	AActor* Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return;
	}
	FForgeMeltBlockingParts& Parts = M_Slices.Add(Key);
	for (const FForgeMeltBox& Box : Slice.Boxes)
	{
		AddBox(Box, false, Parts);
		if (Box.Use == EForgeMeltBoxUse::Crossing)
		{
			AddBox(Box, true, Parts);
		}
	}
	if (Slice.NavBlocks.IsEmpty())
	{
		return;
	}
	UForgeMeltNavBlockComponent* NavBlock = NewObject<UForgeMeltNavBlockComponent>(Owner);
	NavBlock->SetBlocks(Slice.NavBlocks);
	NavBlock->RegisterComponent();
	Parts.Components.Add(NavBlock);
	SendUnitsRound(Slice);
}

void UForgeMeltBlockingComponent::AddBox(
	const FForgeMeltBox& Box, const bool bIsForVehicles, FForgeMeltBlockingParts& InOutParts)
{
	AActor* Owner = GetOwner();
	UBoxComponent* Component = NewObject<UBoxComponent>(Owner);
	Component->SetMobility(EComponentMobility::Movable);
	Component->InitBoxExtent(Box.HalfExtent);
	Component->SetGenerateOverlapEvents(false);
	Component->SetCanEverAffectNavigation(false);
	if (bIsForVehicles)
	{
		FRTS_CollisionSetup::SetupVehicleRampCollision(Component);
	}
	else if (Box.Use == EForgeMeltBoxUse::Crossing)
	{
		SetupSoldierDeckCollision(*Component);
	}
	else
	{
		SetupBodyCollision(*Component);
	}
	Component->SetupAttachment(Owner->GetRootComponent());
	// The boxes are in world space, wherever the owner stands.
	Component->SetUsingAbsoluteLocation(true);
	Component->SetUsingAbsoluteRotation(true);
	Component->SetUsingAbsoluteScale(true);
	Component->SetRelativeTransform(Box.Transform);
	Component->RegisterComponent();
	InOutParts.Components.Add(Component);
}

void UForgeMeltBlockingComponent::SetupBodyCollision(UBoxComponent& Box)
{
	// As the mesh of a building expansion, but every player's weapons hit it. It must not block the landscape trace, or units and
	// previews would take the rim for the ground.
	Box.SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box.SetCollisionObjectType(ECC_WorldStatic);
	Box.SetCollisionResponseToAllChannels(ECR_Ignore);
	Box.SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Box.SetCollisionResponseToChannel(COLLISION_OBJ_BUILDING_PLACEMENT, ECR_Overlap);
	FRTSPlayerCollision::SetWeaponHitResponsesForAllPlayers(&Box);
}

void UForgeMeltBlockingComponent::SetupSoldierDeckCollision(UBoxComponent& Box)
{
	// Soldiers sweep with their capsule and do not see the vehicle ramps. The placement of buildings has to see the lid.
	Box.SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box.SetCollisionObjectType(ECC_WorldStatic);
	Box.SetCollisionResponseToAllChannels(ECR_Ignore);
	Box.SetCollisionResponseToChannel(COLLISION_OBJ_PLAYER, ECR_Block);
	Box.SetCollisionResponseToChannel(COLLISION_OBJ_ENEMY, ECR_Block);
	Box.SetCollisionResponseToChannel(COLLISION_OBJ_BUILDING_PLACEMENT, ECR_Overlap);
}

void UForgeMeltBlockingComponent::DestroyParts(const FForgeMeltBlockingParts& Parts)
{
	for (UActorComponent* Component : Parts.Components)
	{
		if (IsValid(Component))
		{
			Component->DestroyComponent();
		}
	}
}

void UForgeMeltBlockingComponent::SendUnitsRound(const FForgeMeltBlockingSlice& Slice) const
{
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->IsGameWorld())
	{
		return;
	}
	URTSVehicleNavFootprintSubsystem* Subsystem = World->GetSubsystem<URTSVehicleNavFootprintSubsystem>();
	if (not IsValid(Subsystem))
	{
		return;
	}
	// Units do not notice by themselves that the navmesh on their way has changed.
	const FBox Bounds = ForgeMeltBlockingPrivate::GetBounds(Slice.NavBlocks);
	Subsystem->OnFootprintChanged(Bounds);
	Subsystem->OnInfantryCrossingClosed(Bounds);
}
