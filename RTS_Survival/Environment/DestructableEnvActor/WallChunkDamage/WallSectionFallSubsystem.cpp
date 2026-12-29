// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WallSectionFallSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Components/SlateWrapperTypes.h"
#include "GameFramework/DamageType.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinSectionSet.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "WallFallSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogWallSectionFall, Log, All);

// The clock of the falling pieces. What they look and sound like is in WallSectionFallEffects.cpp.

namespace WallSectionFallConstants
{
	// Every piece draws the whole wall mesh once.
	constexpr int32 MaxPieces = 72;
	constexpr float SquareMetre = 10000.f;
	constexpr float TankReach = 350.f;
	// Hull length for its width; the measured box includes the gun.
	constexpr float HullLengthShare = 1.8f;
	// The turret stands on the hull; shares of the height and the half width.
	constexpr float HullHeightShare = 0.62f;
	constexpr float TurretShare = 0.65f;
	// Every third texel is traced.
	constexpr int32 MasonryStep = 3;
	constexpr float ToppledCrackSeconds = 0.25f;
	constexpr float LooseCrackSeconds = 0.45f;
	// The sounds of a second blow of one section come at least this much later.
	constexpr float NextImpactSeconds = 0.22f;
	constexpr float LoudPieceArea = 2.f;
}

TStatId UWallSectionFallSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWallSectionFallSubsystem, STATGROUP_Tickables);
}

int32 UWallSectionFallSubsystem::GetFreePieces() const
{
	int32 Used = 0;
	for (const FWallActiveFall& Fall : M_Falls)
	{
		for (int32 Piece = 0; Piece < Fall.Meshes.Num(); ++Piece)
		{
			// Pieces that already sink away are as good as gone.
			Used += IsValid(Fall.Meshes[Piece]) && not Fall.Motion.GetIsSinking(Piece) ? 1 : 0;
		}
	}
	return FMath::Max(0, WallSectionFallConstants::MaxPieces - Used);
}

int32 UWallSectionFallSubsystem::GetPieceShare(const int32 Wanted, const int32 Free)
{
	// Half of what is free: the next wall that falls in the same moment needs pieces as well.
	return FMath::Min(Wanted, (Free + 1) / 2);
}

int32 UWallSectionFallSubsystem::GetRubbleCount() const
{
	int32 Count = 0;
	for (const TPair<TObjectPtr<UStaticMesh>, TObjectPtr<UInstancedStaticMeshComponent>>& Pair : M_Rubble)
	{
		Count += IsValid(Pair.Value) ? Pair.Value->GetInstanceCount() : 0;
	}
	return Count;
}

AActor* UWallSectionFallSubsystem::GetStage()
{
	if (IsValid(M_Stage))
	{
		return M_Stage;
	}
	FActorSpawnParameters Parameters;
	Parameters.ObjectFlags |= RF_Transient;
	M_Stage = GetWorld()->SpawnActor<AActor>(Parameters);
	if (not IsValid(M_Stage))
	{
		return nullptr;
	}
	USceneComponent* const Root = NewObject<USceneComponent>(M_Stage, TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	M_Stage->SetRootComponent(Root);
	Root->RegisterComponent();
	return M_Stage;
}

void UWallSectionFallSubsystem::StartFall(const FWallSectionFallRequest& Request)
{
	using namespace WallSectionFallConstants;
	if (not IsValid(Request.Wall) || not IsValid(Request.Look) || Request.Pieces.IsEmpty() || GetStage() == nullptr)
	{
		return;
	}
	const FTransform Wall = Request.Wall->GetComponentTransform();
	FBox StoodIn(ForceInit);
	TArray<float> Ground;
	float Area = 0.f;
	for (int32 Index = 0; Index < Request.Pieces.Num(); ++Index)
	{
		const FBox Box = Request.Pieces[Index].TransformBy(Wall);
		StoodIn += Box;
		// Where it lands: a high piece of a toppling wall comes down as far away as it stood high.
		const float Fallback = static_cast<float>(Request.Wall->Bounds.GetBox().Min.Z);
		FVector Below = Box.GetCenter();
		if (Request.Kind == EWallFallKind::Toppled)
		{
			Below += Request.Direction * FMath::Max(0., Box.GetCenter().Z - Fallback) * 0.6;
		}
		Ground.Add(FindGround(Below, Fallback));
		Area += Request.Areas[Index] / SquareMetre;
	}
	++M_Started[int32(Request.Kind)];
	UE_LOG(LogWallSectionFall, Display, TEXT("RTS_WALL_SECTION fall %s kind=%d pieces=%d area=%.1f m2 hidden=%d"),
	       *GetNameSafe(Request.Wall->GetOwner()), int32(Request.Kind), Request.Pieces.Num(), Area,
	       Request.Wall->GetOwner()->IsHidden() ? 1 : 0);
	UE_LOG(LogWallSectionFall, Verbose, TEXT("RTS_WALL_SECTION ground %s from %.0f to %.0f cm over the foot of the wall"),
	       *GetNameSafe(Request.Wall->GetOwner()), FMath::Min(Ground) - Request.Wall->Bounds.GetBox().Min.Z,
	       FMath::Max(Ground) - Request.Wall->Bounds.GetBox().Min.Z);
	FRandomStream Random(Request.Seed);
	if (Request.Wall->GetOwner()->IsHidden())
	{
		// Fog of war: neither dust nor noise may give the wall away.
		LeaveRubble(*Request.Look, StoodIn, Area, Request.RubbleShare, Random);
		return;
	}
	FWallActiveFall& Fall = M_Falls.AddDefaulted_GetRef();
	Fall.Look = Request.Look;
	Fall.Kind = Request.Kind;
	Fall.Areas = Request.Areas;
	Fall.StoodIn = StoodIn;
	Fall.Direction = Request.Direction;
	Fall.Area = Area;
	Fall.RubbleShare = Request.RubbleShare;
	Fall.Seed = Request.Seed;
	Fall.HasRubble.Init(false, Request.Pieces.Num());
	FindTanks(Fall);
	FWallSectionFallMotion::FSetup Setup;
	Setup.Kind = Request.Kind;
	Setup.Wall = Wall;
	Setup.Direction = Request.Direction;
	Setup.Seed = Request.Seed;
	Setup.CrackSeconds = Request.Kind == EWallFallKind::Toppled ? ToppledCrackSeconds
	                     : Request.Kind == EWallFallKind::Loose ? LooseCrackSeconds : 0.f;
	TArray<FWallFallHull> Hulls;
	GetHulls(Fall, Hulls);
	for (const FWallFallHull& Hull : Hulls)
	{
		// The fastest one that drives the way the wall is pushed.
		const bool bPushes = (Hull.Velocity | Request.Direction) > (Setup.PushVelocity | Request.Direction);
		Setup.PushVelocity = bPushes ? FVector(Hull.Velocity.X, Hull.Velocity.Y, 0.) : Setup.PushVelocity;
	}
	Fall.Motion.Start(Request.Pieces, Ground, Setup);
	const FCustomPrimitiveData& Tint = Request.Wall->GetCustomPrimitiveData();
	for (int32 Index = 0; Index < Request.Pieces.Num(); ++Index)
	{
		UStaticMeshComponent* const Mesh = NewObject<UStaticMeshComponent>(M_Stage, NAME_None, RF_Transient);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetStaticMesh(Request.Wall->GetStaticMesh());
		for (int32 Slot = 0; Slot < Request.Materials[Index].Num(); ++Slot)
		{
			Mesh->SetMaterial(Slot, Request.Materials[Index][Slot]);
		}
		for (int32 Data = 0; Data < Tint.Data.Num(); ++Data)
		{
			Mesh->SetCustomPrimitiveDataFloat(Data, Tint.Data[Data]);
		}
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetReceivesDecals(false);
		Mesh->SetupAttachment(M_Stage->GetRootComponent());
		Mesh->SetUsingAbsoluteLocation(true);
		Mesh->SetUsingAbsoluteRotation(true);
		Mesh->SetUsingAbsoluteScale(true);
		Mesh->SetRelativeTransform(Fall.Motion.GetMeshTransform(Index));
		Mesh->RegisterComponent();
		Fall.Meshes.Add(Mesh);
	}
	PlayLayer(*Fall.Look, Area, &FRuinFallSounds::Crack, Fall.Look->CrackConcurrency, StoodIn.GetCenter(), 1.f);
}

void UWallSectionFallSubsystem::FindTanks(FWallActiveFall& Fall) const
{
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(COLLISION_OBJ_PLAYER);
	Objects.AddObjectTypesToQuery(COLLISION_OBJ_ENEMY);
	TArray<FOverlapResult> Overlaps;
	const FBox Box = Fall.StoodIn.ExpandBy(WallSectionFallConstants::TankReach);
	GetWorld()->OverlapMultiByObjectType(Overlaps, Box.GetCenter(), FQuat::Identity, Objects, FCollisionShape::MakeBox(Box.GetExtent()),
	                                     FCollisionQueryParams(SCENE_QUERY_STAT(WallSectionTanks), false));
	for (const FOverlapResult& Overlap : Overlaps)
	{
		if (ATankMaster* const Tank = Cast<ATankMaster>(Overlap.GetActor()))
		{
			Fall.Tanks.AddUnique(Tank);
		}
	}
}

void UWallSectionFallSubsystem::GetHulls(const FWallActiveFall& Fall, TArray<FWallFallHull>& OutHulls)
{
	for (const TWeakObjectPtr<ATankMaster>& Tank : Fall.Tanks)
	{
		if (not Tank.IsValid())
		{
			continue;
		}
		const FNavAgentProperties& Agent = Tank->GetNavAgentPropertiesRef();
		if (Agent.AgentRadius <= 0.f || Agent.AgentHeight <= 0.f)
		{
			continue;
		}
		using namespace WallSectionFallConstants;
		FWallFallHull Hull;
		Hull.HalfSize = FVector(Agent.AgentRadius * HullLengthShare, Agent.AgentRadius, Agent.AgentHeight * HullHeightShare * 0.5f);
		Hull.Centre = Tank->GetActorLocation() + FVector(0., 0., Hull.HalfSize.Z);
		Hull.Forward = Tank->GetActorForwardVector().GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
		Hull.Velocity = Tank->GetVelocity();
		FWallFallHull Turret = Hull;
		Turret.HalfSize = FVector(Agent.AgentRadius * TurretShare, Agent.AgentRadius * TurretShare, Agent.AgentHeight * 0.5f);
		Turret.Centre.Z = Tank->GetActorLocation().Z + Turret.HalfSize.Z;
		OutHulls.Add(Turret);
		OutHulls.Add(Hull);
	}
}

void UWallSectionFallSubsystem::Deinitialize()
{
	M_GroundSmokeQueue.Reset();
	M_GroundSmokeExpiries.Reset();
	Super::Deinitialize();
}

void UWallSectionFallSubsystem::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	for (FWallActiveFall& Fall : M_Falls)
	{
		TickFall(Fall, DeltaTime);
	}
	for (int32 Index = M_Falls.Num() - 1; Index >= 0; --Index)
	{
		if (M_Falls[Index].Motion.GetIsDone())
		{
			EndFall(M_Falls[Index]);
			M_Falls.RemoveAt(Index);
		}
	}
	TickGroundSmoke();
}

void UWallSectionFallSubsystem::TickFall(FWallActiveFall& Fall, const float DeltaTime)
{
	Fall.Seconds += DeltaTime;
	TArray<FWallFallHull> Hulls;
	GetHulls(Fall, Hulls);
	TArray<FWallFallHit> Hits;
	Fall.Motion.Advance(DeltaTime, Hulls, Hits);
	if (not Fall.bHasMoved && not Fall.Motion.GetIsCracking())
	{
		Fall.bHasMoved = true;
		PlayLayer(*Fall.Look, Fall.Area, &FRuinFallSounds::Fall, Fall.Look->CrackConcurrency, Fall.StoodIn.GetCenter(), 1.f);
	}
	TickDust(Fall, DeltaTime);
	for (const FWallFallHit& Hit : Hits)
	{
		OnPieceHit(Fall, Hit);
	}
	for (int32 Piece = 0; Piece < Fall.Meshes.Num(); ++Piece)
	{
		UStaticMeshComponent* const Mesh = Fall.Meshes[Piece];
		if (not IsValid(Mesh))
		{
			continue;
		}
		if (Fall.Motion.GetIsGone(Piece))
		{
			Mesh->DestroyComponent();
			Fall.Meshes[Piece] = nullptr;
			continue;
		}
		Mesh->SetWorldTransform(Fall.Motion.GetMeshTransform(Piece));
		if (Fall.Motion.GetIsSinking(Piece) && not Fall.HasRubble[Piece])
		{
			Fall.HasRubble[Piece] = true;
			FRandomStream Random(Fall.Seed + Piece * 31);
			LeaveRubble(*Fall.Look, Fall.Motion.GetWorldBox(Piece), Fall.Areas[Piece] / WallSectionFallConstants::SquareMetre,
			            Fall.RubbleShare, Random);
		}
	}
}

void UWallSectionFallSubsystem::OnPieceHit(FWallActiveFall& Fall, const FWallFallHit& Hit)
{
	using namespace WallSectionFallConstants;
	const FBox Box = Fall.Motion.GetWorldBox(Hit.Piece);
	const float GroundZ = Fall.Motion.GetGroundZ(Hit.Piece);
	const float Area = Fall.Areas[Hit.Piece] / SquareMetre;
	const URuinFallSettings& Look = *Fall.Look;
	const bool bIsLoud = Fall.Seconds - Fall.LastImpact >= NextImpactSeconds;
	constexpr bool bIsLarge = true;
	if (not Hit.bOnHull)
	{
		const EWallGroundSmokeImpact Impact = Hit.bIsSlam ? EWallGroundSmokeImpact::Slam : EWallGroundSmokeImpact::Landing;
		SpawnGroundSmoke(*Fall.Look, Box, GroundZ, Area, Fall.Area, Hit.Speed, Impact, Fall.GroundSmokeOwed);
	}
	if (Hit.bOnHull)
	{
		SpawnDust(Look, Look.CrackPuff, Box.GetCenter(), 1.3f, not bIsLarge);
		ThrowStones(Look, Box, static_cast<float>(Box.Min.Z), Area * 0.6f, Fall.Direction);
	}
	else if (not Fall.bHasHit)
	{
		// The first blow carries the sound and the shake of the whole section.
		Fall.bHasHit = true;
		PlayLayer(Look, Fall.Area, &FRuinFallSounds::Trickle, Look.TrickleConcurrency, Box.GetCenter(), 1.f);
		Shake(Fall.StoodIn, Fall.Area);
		PlayLayer(Look, Fall.Area, &FRuinFallSounds::Impact, Look.ImpactConcurrency, Box.GetCenter(), 1.f);
		Fall.LastImpact = Fall.Seconds;
		SpawnBank(Look, Box, GroundZ, 2, 1.f);
		ThrowStones(Look, Box, GroundZ, Area, Fall.Direction);
		return;
	}
	else
	{
		SpawnBank(Look, Box, GroundZ, Hit.bIsSlam ? 1 : 2, Hit.bIsSlam ? 0.7f : 1.f);
		ThrowStones(Look, Box, GroundZ, Hit.bIsSlam ? Area * 0.4f : Area, Fall.Direction);
	}
	if (bIsLoud && Area >= LoudPieceArea * 0.4f)
	{
		Fall.LastImpact = Fall.Seconds;
		// A single piece sounds like its own size, not like the whole wall.
		PlayLayer(Look, Area, &FRuinFallSounds::Impact, Look.ImpactConcurrency, Box.GetCenter(), Area >= LoudPieceArea ? 0.8f : 0.55f);
	}
}

void UWallSectionFallSubsystem::EndFall(FWallActiveFall& Fall)
{
	for (UStaticMeshComponent* const Mesh : Fall.Meshes)
	{
		if (IsValid(Mesh))
		{
			Mesh->DestroyComponent();
		}
	}
	Fall.Meshes.Reset();
}

TSharedPtr<const TBitArray<>> UWallSectionFallSubsystem::FindMasonry(const UStaticMeshComponent& Wall, const int32 Columns, const int32 Rows,
                                                                     const TFunctionRef<void(int32, FVector&, FVector&)> GetSpan)
{
	using namespace WallSectionFallConstants;
	const TObjectKey<UStaticMesh> Key(Wall.GetStaticMesh());
	if (const TSharedPtr<const TBitArray<>>* const Known = M_Masonry.Find(Key))
	{
		// Another component can lay its field over the same mesh with other settings.
		if (not Known->IsValid() || (*Known)->Num() == Columns * Rows)
		{
			return *Known;
		}
	}
	const TSharedRef<TBitArray<>> Found = MakeShared<TBitArray<>>(false, Columns * Rows);
	const FTransform Place = Wall.GetComponentTransform();
	constexpr bool bComplex = true;
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(WallMasonry), bComplex);
	// Only for the trace; it answers to no channel.
	UStaticMeshComponent& Traced = const_cast<UStaticMeshComponent&>(Wall);
	int32 Hits = 0;
	for (int32 Row = 0; Row < Rows; Row += MasonryStep)
	{
		for (int32 Column = 0; Column < Columns; Column += MasonryStep)
		{
			const int32 MiddleColumn = FMath::Min(Column + MasonryStep / 2, Columns - 1);
			const int32 MiddleRow = FMath::Min(Row + MasonryStep / 2, Rows - 1);
			FVector From;
			FVector To;
			GetSpan(MiddleColumn + MiddleRow * Columns, From, To);
			FHitResult Hit;
			if (not Traced.LineTraceComponent(Hit, Place.TransformPosition(From), Place.TransformPosition(To), Query))
			{
				continue;
			}
			++Hits;
			for (int32 Y = Row; Y < FMath::Min(Row + MasonryStep, Rows); ++Y)
			{
				Found->SetRange(Column + Y * Columns, FMath::Min(MasonryStep, Columns - Column), true);
			}
		}
	}
	UE_LOG(LogWallSectionFall, Display, TEXT("RTS_WALL_SECTION masonry %s hits=%d of %d"), *GetNameSafe(Wall.GetStaticMesh()), Hits,
	       FMath::DivideAndRoundUp(Rows, MasonryStep) * FMath::DivideAndRoundUp(Columns, MasonryStep));
	// No complex collision at all: every texel counts.
	TSharedPtr<const TBitArray<>> Result;
	if (Hits > 0)
	{
		Result = Found;
	}
	M_Masonry.Add(Key, Result);
	return Result;
}
