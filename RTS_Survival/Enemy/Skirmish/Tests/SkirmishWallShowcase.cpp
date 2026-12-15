#include "SkirmishWallShowcase.h"

#if RTS_WITH_MAP_TESTS
#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Enemy/Skirmish/Tests/SkirmishBaseShowcaseSubsystem.h"
#include "RTS_Survival/Enemy/Skirmish/Walls/SkirmishWallComponent.h"

namespace
{
	constexpr float WallShotFieldOfView = 55.f;
	constexpr double WallTopMargin = 2500.0;
	// Corner pictures: the camera stands out along the corner's diagonal, above the walkway.
	constexpr double CornerShotDistance = 3200.0;
	constexpr double CornerShotHeight = 1500.0;
	constexpr double CornerFocusHeight = 350.0;
	constexpr double GiantShotDistance = 5200.0;
	constexpr double GiantShotHeight = 1300.0;
	constexpr double GiantFocusHeight = 700.0;
	constexpr double GateShotDistance = 3000.0;
	constexpr double GateShotHeight = 900.0;
	constexpr double GateFocusHeight = 400.0;
	// Joint close-ups: from outside and a little along the wall, low.
	constexpr double JointShotOut = 1500.0;
	constexpr double JointShotAlong = 900.0;
	constexpr double JointShotHeight = 650.0;
	constexpr double JointFocusHeight = 380.0;
	constexpr double WallOuterFace = 230.0;
	// The walkway picture: standing on the wall, eye height above the deck, looking along it.
	constexpr double WalkwayEyeHeight = 820.0;
	constexpr double WalkwayLookAhead = 2500.0;
	constexpr double WalkwayInset = 90.0;

	const TCHAR* WallShowcase_GetKindName(const ESkirmishWallPiece Kind)
	{
		switch (Kind)
		{
		case ESkirmishWallPiece::FlagStraight:
			return TEXT("flag_straight");
		case ESkirmishWallPiece::Corner:
			return TEXT("corner");
		case ESkirmishWallPiece::InnerCorner:
			return TEXT("inner_corner");
		case ESkirmishWallPiece::Gate:
			return TEXT("gate");
		case ESkirmishWallPiece::GiantGate:
			return TEXT("giant_gate");
		case ESkirmishWallPiece::HalfStraight:
			return TEXT("half_straight");
		case ESkirmishWallPiece::QuarterStraight:
			return TEXT("quarter_straight");
		default:
			return TEXT("straight");
		}
	}

	const TCHAR* WallShowcase_GetStatusName(const ESkirmishWallPieceStatus Status)
	{
		switch (Status)
		{
		case ESkirmishWallPieceStatus::Building:
			return TEXT("building");
		case ESkirmishWallPieceStatus::Standing:
			return TEXT("standing");
		case ESkirmishWallPieceStatus::Blocked:
			return TEXT("blocked");
		default:
			return TEXT("planned");
		}
	}

	TSharedPtr<FJsonValue> WallShowcase_Numbers(const TArray<double>& Values)
	{
		TArray<TSharedPtr<FJsonValue>> Array;
		for (const double Value : Values)
		{
			// To the millimetre: the alignment check works in centimetres with one decimal.
			Array.Add(MakeShared<FJsonValueNumber>(FMath::RoundToDouble(Value * 10.0) / 10.0));
		}
		return MakeShared<FJsonValueArray>(Array);
	}

	TSharedPtr<FJsonObject> WallShowcase_MakeTransformJson(const FTransform& Transform)
	{
		const TSharedPtr<FJsonObject> Json = MakeShared<FJsonObject>();
		const FVector Location = Transform.GetLocation();
		const FRotator Rotation = Transform.Rotator();
		const FVector Scale = Transform.GetScale3D();
		Json->SetField(TEXT("location"), WallShowcase_Numbers({Location.X, Location.Y, Location.Z}));
		Json->SetField(TEXT("rotation_pyr"), WallShowcase_Numbers({Rotation.Pitch, Rotation.Yaw, Rotation.Roll}));
		Json->SetField(TEXT("scale"), WallShowcase_Numbers({Scale.X, Scale.Y, Scale.Z}));
		return Json;
	}

	/** Adds what stands in the world for the piece: the actor and the building mesh as rendered. */
	void WallShowcase_AddActorJson(const AActor& Actor, FJsonObject& Json)
	{
		Json.SetStringField(TEXT("actor"), Actor.GetName());
		Json.SetStringField(TEXT("class"), Actor.GetClass()->GetName());
		if (const ABuildingExpansion* Building = Cast<ABuildingExpansion>(&Actor))
		{
			Json.SetStringField(TEXT("bxp_status"), UEnum::GetValueAsString(Building->GetBuildingExpansionStatus()));
		}
		Json.SetObjectField(TEXT("actor_transform"), WallShowcase_MakeTransformJson(Actor.GetActorTransform()));
		TInlineComponentArray<UStaticMeshComponent*> Meshes(&Actor);
		for (const UStaticMeshComponent* Mesh : Meshes)
		{
			// Walls draw their BuildingMeshComponent; a gate its frame (the root mesh).
			const bool bPieceMesh = Mesh->GetFName() == TEXT("BuildingMeshComponent") || Mesh == Actor.GetRootComponent();
			if (not bPieceMesh || not IsValid(Mesh->GetStaticMesh()))
			{
				continue;
			}
			Json.SetStringField(TEXT("mesh"), Mesh->GetStaticMesh()->GetPathName());
			Json.SetObjectField(TEXT("mesh_transform"), WallShowcase_MakeTransformJson(Mesh->GetComponentTransform()));
			const FBox Bounds = Mesh->Bounds.GetBox();
			Json.SetField(TEXT("mesh_bounds_min"), WallShowcase_Numbers({Bounds.Min.X, Bounds.Min.Y, Bounds.Min.Z}));
			Json.SetField(TEXT("mesh_bounds_max"), WallShowcase_Numbers({Bounds.Max.X, Bounds.Max.Y, Bounds.Max.Z}));
		}
	}

	TSharedPtr<FJsonValue> WallShowcase_MakePieceJson(const FSkirmishWallPieceState& Piece)
	{
		const TSharedPtr<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetStringField(TEXT("kind"), WallShowcase_GetKindName(Piece.Plan.Kind));
		Json->SetStringField(TEXT("status"), WallShowcase_GetStatusName(Piece.Status));
		Json->SetNumberField(TEXT("side"), Piece.Plan.Side);
		Json->SetField(TEXT("edge"), WallShowcase_Numbers({static_cast<double>(Piece.Plan.EdgeStart.X),
			static_cast<double>(Piece.Plan.EdgeStart.Y), static_cast<double>(Piece.Plan.EdgeDir)}));
		Json->SetField(TEXT("outward"), WallShowcase_Numbers({Piece.Plan.Outward.X, Piece.Plan.Outward.Y}));
		Json->SetField(TEXT("plan_pivot"), WallShowcase_Numbers({Piece.Plan.Pivot.X, Piece.Plan.Pivot.Y}));
		Json->SetNumberField(TEXT("plan_yaw"), Piece.Plan.Yaw);
		Json->SetNumberField(TEXT("plan_scale"), Piece.Plan.Scale);
		Json->SetField(TEXT("inner_start"), WallShowcase_Numbers({Piece.Plan.InnerStart.X, Piece.Plan.InnerStart.Y}));
		Json->SetField(TEXT("inner_end"), WallShowcase_Numbers({Piece.Plan.InnerEnd.X, Piece.Plan.InnerEnd.Y}));
		if (not Piece.Blocker.IsEmpty())
		{
			Json->SetStringField(TEXT("blocker"), Piece.Blocker);
		}
		if (const AActor* Actor = Piece.Actor.Get())
		{
			WallShowcase_AddActorJson(*Actor, *Json);
			if (auto* Turret = Piece.Mount.Turret.Get(); IsValid(Turret) && Turret->IsUnitAlive())
			{
				Json->SetStringField(TEXT("turret"), Turret->GetName());
				Json->SetNumberField(TEXT("turret_owner"), FRTSPlayers::GetOwningPlayerOfActor(Turret));
				Json->SetBoolField(TEXT("attached"), Turret->GetAttachParentActor() == Actor);
				Json->SetObjectField(TEXT("turret_transform"), WallShowcase_MakeTransformJson(Turret->GetActorTransform()));
			}
		}
		return MakeShared<FJsonValueObject>(Json);
	}

	FSkirmishShowcaseShot WallShowcase_MakeLookShot(const FVector& From, const FVector& To, const int32 Player,
	                                                const FString& FilePrefix, const FString& View)
	{
		FSkirmishShowcaseShot Shot;
		Shot.View = View;
		Shot.Player = Player;
		Shot.FieldOfView = WallShotFieldOfView;
		Shot.CameraLocation = From;
		Shot.CameraRotation = (To - From).Rotation();
		Shot.FileName = FString::Printf(TEXT("%s_%s.png"), *FilePrefix, *View);
		return Shot;
	}

	double WallShowcase_GetGroundZ(const FSkirmishWallRingState& Walls)
	{
		if (Walls.GroundZ.IsSet())
		{
			return Walls.GroundZ.GetValue();
		}
		for (const FSkirmishWallPieceState& Piece : Walls.Pieces)
		{
			if (const ABuildingExpansion* Actor = Cast<ABuildingExpansion>(Piece.Actor.Get()))
			{
				return Actor->GetActorLocation().Z;
			}
		}
		return 0.0;
	}

	/** @return A straight-down shot that fits the box (grid frame, screen up = world +X) with the 16:9 aspect. */
	FSkirmishShowcaseShot WallShowcase_MakeTopShot(const FBox2D& Box, const double GroundZ, const int32 Player,
	                                               const FString& FilePrefix, const FString& View)
	{
		const FVector2D Half = Box.GetExtent() + FVector2D(WallTopMargin, WallTopMargin);
		FSkirmishShowcaseShot Top;
		Top.View = View;
		Top.Player = Player;
		Top.FieldOfView = WallShotFieldOfView;
		constexpr double ShotAspect = 9.0 / 16.0;
		const double TanHalf = FMath::Tan(FMath::DegreesToRadians(WallShotFieldOfView * 0.5));
		const double Height = FMath::Max(Half.Y / TanHalf, Half.X / (TanHalf * ShotAspect));
		Top.CameraLocation = FVector(Box.GetCenter(), GroundZ + Height);
		Top.CameraRotation = FRotator(-90.0, 0.0, 0.0);
		Top.FileName = FString::Printf(TEXT("%s_%s.png"), *FilePrefix, *View);
		return Top;
	}

	FBox2D WallShowcase_GetRingBox(const FSkirmishWallRingState& Walls)
	{
		FBox2D Box(ForceInit);
		for (const FVector2D& Corner : SkirmishWallLayout::GetInnerCorners(Walls.Ring))
		{
			Box += Corner;
		}
		return Box;
	}

	const TCHAR* WallShowcase_GetStyleName(const ESkirmishWallRingStyle Style)
	{
		switch (Style)
		{
		case ESkirmishWallRingStyle::Keep:
			return TEXT("keep");
		case ESkirmishWallRingStyle::Annex:
			return TEXT("annex");
		default:
			return TEXT("base");
		}
	}

	const FSkirmishWallPieceState* WallShowcase_FindPiece(const FSkirmishWallRingState& Walls, const ESkirmishWallPiece Kind)
	{
		return Walls.Pieces.FindByPredicate([Kind](const FSkirmishWallPieceState& Piece)
		{
			return Piece.Plan.Kind == Kind;
		});
	}

	void WallShowcase_AddGateShots(const FSkirmishWallPieceState& Gate, const double GroundZ, const int32 Player,
	                               const FString& FilePrefix, const FString& ViewPrefix, const bool bGiant,
	                               TArray<FSkirmishShowcaseShot>& OutShots)
	{
		const FVector2D Outward = Gate.Plan.Outward;
		const FVector2D Walk(-Outward.Y, Outward.X);
		// Gate C's pivot is at one tower: the pictures look at the opening's middle.
		const FVector Pivot((Gate.Plan.InnerStart + Gate.Plan.InnerEnd) * 0.5, GroundZ);
		const double Distance = bGiant ? GiantShotDistance : GateShotDistance;
		const double Height = bGiant ? GiantShotHeight : GateShotHeight;
		const FVector Focus = Pivot + FVector(0.0, 0.0, bGiant ? GiantFocusHeight : GateFocusHeight);
		const FString Name = ViewPrefix + (bGiant ? TEXT("_giant") : TEXT("_gate"));
		OutShots.Add(WallShowcase_MakeLookShot(Pivot + FVector(Outward * Distance, Height), Focus, Player, FilePrefix, Name + TEXT("_out")));
		OutShots.Add(WallShowcase_MakeLookShot(Pivot + FVector(-Outward * Distance, Height), Focus, Player, FilePrefix, Name + TEXT("_in")));
		// Both joints, from outside and a little to the side, low enough to look into a slot.
		int32 JointIndex = 0;
		for (const FVector2D& Joint : {Gate.Plan.InnerStart, Gate.Plan.InnerEnd})
		{
			const double Side = JointIndex == 0 ? -1.0 : 1.0;
			const FVector JointOuter(Joint + Outward * WallOuterFace, GroundZ);
			const FVector From = JointOuter + FVector(Outward * JointShotOut + Walk * (Side * JointShotAlong), JointShotHeight);
			OutShots.Add(WallShowcase_MakeLookShot(From, JointOuter + FVector(0.0, 0.0, JointFocusHeight), Player, FilePrefix,
			                                       FString::Printf(TEXT("%s_joint_%c"), *Name, JointIndex == 0 ? 'a' : 'b')));
			++JointIndex;
		}
	}

	void WallShowcase_AddCornerShots(const FSkirmishWallRingState& Walls, const double GroundZ, const int32 Player,
	                                 const FString& FilePrefix, const FString& ViewPrefix, TArray<FSkirmishShowcaseShot>& OutShots)
	{
		const TArray<FVector2D> Corners = SkirmishWallLayout::GetInnerCorners(Walls.Ring);
		FVector2D Centre = FVector2D::ZeroVector;
		for (const FVector2D& Corner : Corners)
		{
			Centre += Corner / Corners.Num();
		}
		for (int32 Index = 0; Index < Corners.Num(); ++Index)
		{
			const FVector2D Diagonal = (Corners[Index] - Centre).GetSafeNormal();
			const FVector Corner(Corners[Index], GroundZ);
			OutShots.Add(WallShowcase_MakeLookShot(Corner + FVector(Diagonal * CornerShotDistance, CornerShotHeight),
			                                       Corner + FVector(0.0, 0.0, CornerFocusHeight), Player, FilePrefix,
			                                       FString::Printf(TEXT("%s_corner_%d"), *ViewPrefix, Index)));
		}
	}

	void WallShowcase_AddStraightShots(const FSkirmishWallRingState& Walls, const double GroundZ, const int32 Player,
	                                   const FString& FilePrefix, const FString& ViewPrefix, TArray<FSkirmishShowcaseShot>& OutShots)
	{
		// The joint between two straights in the middle of the walls that look away from the giant gate, and their walkway.
		const int32 Back = (Walls.Ring.FrontSide + 2) % 4;
		TArray<const FSkirmishWallPieceState*> Straights;
		for (const FSkirmishWallPieceState& Piece : Walls.Pieces)
		{
			if (Piece.Plan.Side == Back && Piece.Plan.Kind == ESkirmishWallPiece::Straight)
			{
				Straights.Add(&Piece);
			}
		}
		if (Straights.Num() < 2)
		{
			return;
		}
		const FSkirmishWallPieceState& Piece = *Straights[Straights.Num() / 2];
		const FVector2D Outward = Piece.Plan.Outward;
		const FVector2D Walk(-Outward.Y, Outward.X);
		const FVector Joint(Piece.Plan.InnerEnd + Outward * WallOuterFace, GroundZ);
		OutShots.Add(WallShowcase_MakeLookShot(Joint + FVector(Outward * JointShotOut + Walk * JointShotAlong, JointShotHeight),
		                                       Joint + FVector(0.0, 0.0, JointFocusHeight), Player, FilePrefix, ViewPrefix + TEXT("_joint")));
		const FVector Eye(Piece.Plan.InnerStart + Outward * WalkwayInset, GroundZ + WalkwayEyeHeight);
		OutShots.Add(WallShowcase_MakeLookShot(Eye, Eye + FVector(Walk * WalkwayLookAhead, -WalkwayEyeHeight * 0.35), Player,
		                                       FilePrefix, ViewPrefix + TEXT("_walkway")));
	}
}

TSharedPtr<FJsonObject> SkirmishWallShowcase::MakeWallJson(const FSkirmishWallRingState& Walls)
{
	const TSharedPtr<FJsonObject> Json = MakeShared<FJsonObject>();
	const FSkirmishWallRing& Ring = Walls.Ring;
	Json->SetBoolField(TEXT("has_ring"), Walls.bHasRing);
	Json->SetNumberField(TEXT("front_side"), Ring.FrontSide);
	TArray<FSkirmishWallPiecePlan> Plans;
	for (const FSkirmishWallPieceState& Piece : Walls.Pieces)
	{
		Plans.Add(Piece.Plan);
	}
	constexpr double ClosedTolerance = 0.1;
	const double WorstJoint = Plans.IsEmpty() ? 0.0 : SkirmishWallLayout::GetWorstJointGap(Plans);
	Json->SetNumberField(TEXT("worst_joint"), WorstJoint);
	Json->SetBoolField(TEXT("closed"), not Plans.IsEmpty() && WorstJoint < ClosedTolerance);
	// The cells and the gates' edges: Tools/SkirmishAI/Walls/check_wall_ring.py lays the ring out again from these
	// (wall_outline_proto.py) and compares it piece by piece.
	Json->SetField(TEXT("origin"), WallShowcase_Numbers({Ring.Origin.X, Ring.Origin.Y}));
	TArray<TSharedPtr<FJsonValue>> Cells;
	for (const FIntPoint& Cell : Ring.Cells)
	{
		Cells.Add(WallShowcase_Numbers({static_cast<double>(Cell.X), static_cast<double>(Cell.Y)}));
	}
	Json->SetArrayField(TEXT("cells"), Cells);
	TArray<TSharedPtr<FJsonValue>> Gates;
	for (const FSkirmishWallGateSite& Gate : Ring.Gates)
	{
		Gates.Add(WallShowcase_Numbers({static_cast<double>(Gate.EdgeStart.X), static_cast<double>(Gate.EdgeStart.Y),
		                                static_cast<double>(Gate.EdgeDir), Gate.bGiant ? 1.0 : 0.0}));
	}
	Json->SetArrayField(TEXT("gates"), Gates);
	TArray<TSharedPtr<FJsonValue>> Corners;
	for (const FVector2D& Corner : SkirmishWallLayout::GetInnerCorners(Ring))
	{
		Corners.Add(WallShowcase_Numbers({Corner.X, Corner.Y}));
	}
	Json->SetArrayField(TEXT("inner_corners"), Corners);
	TArray<TSharedPtr<FJsonValue>> Pieces;
	for (const FSkirmishWallPieceState& Piece : Walls.Pieces)
	{
		Pieces.Add(WallShowcase_MakePieceJson(Piece));
	}
	Json->SetArrayField(TEXT("pieces"), Pieces);
	Json->SetStringField(TEXT("style"), WallShowcase_GetStyleName(Ring.Style));
	Json->SetStringField(TEXT("name"), Walls.Name);
	return Json;
}

void SkirmishWallShowcase::AddStatsJson(const FSkirmishWallStats& Stats, FJsonObject& OutJson)
{
	OutJson.SetNumberField(TEXT("turrets_started"), Stats.TurretsStarted);
	OutJson.SetNumberField(TEXT("turrets_installed"), Stats.TurretsInstalled);
	OutJson.SetNumberField(TEXT("turrets_lost"), Stats.TurretsLost);
	OutJson.SetNumberField(TEXT("turrets_sold"), Stats.TurretsSold);
	OutJson.SetNumberField(TEXT("plans"), Stats.Plans);
	OutJson.SetNumberField(TEXT("started"), Stats.PiecesStarted);
	OutJson.SetNumberField(TEXT("finished"), Stats.PiecesFinished);
	OutJson.SetNumberField(TEXT("sold"), Stats.PiecesSold);
	OutJson.SetNumberField(TEXT("sides_moved"), Stats.SidesMoved);
}

void SkirmishWallShowcase::AddWallShots(const FSkirmishWallRingState& Walls, const int32 Player, const FString& FilePrefix,
                                        const FString& ViewPrefix, TArray<FSkirmishShowcaseShot>& OutShots,
                                        const bool bDetailShots)
{
	if (not Walls.bHasRing)
	{
		return;
	}
	const double GroundZ = WallShowcase_GetGroundZ(Walls);
	OutShots.Add(WallShowcase_MakeTopShot(WallShowcase_GetRingBox(Walls), GroundZ, Player, FilePrefix, ViewPrefix + TEXT("_top")));
	if (bDetailShots)
	{
		WallShowcase_AddCornerShots(Walls, GroundZ, Player, FilePrefix, ViewPrefix, OutShots);
	}
	if (const FSkirmishWallPieceState* Giant = WallShowcase_FindPiece(Walls, ESkirmishWallPiece::GiantGate))
	{
		WallShowcase_AddGateShots(*Giant, GroundZ, Player, FilePrefix, ViewPrefix, true, OutShots);
	}
	if (const FSkirmishWallPieceState* Gate = WallShowcase_FindPiece(Walls, ESkirmishWallPiece::Gate))
	{
		WallShowcase_AddGateShots(*Gate, GroundZ, Player, FilePrefix, ViewPrefix, false, OutShots);
	}
	if (bDetailShots)
	{
		WallShowcase_AddStraightShots(Walls, GroundZ, Player, FilePrefix, ViewPrefix, OutShots);
		TSet<ESkirmishWallPiece> Pictured;
		for (const auto& Piece : Walls.Pieces)
		{
			if (not Pictured.Contains(Piece.Plan.Kind) && Piece.Mount.Turret.IsValid() && Piece.Mount.Turret->IsUnitAlive())
			{
				const FVector At = Piece.Mount.Turret->GetActorLocation();
				const FVector Eye = At + FVector(Piece.Plan.Outward * 850., 420.);
				OutShots.Add(WallShowcase_MakeLookShot(Eye, At, Player, FilePrefix, ViewPrefix + FString::Printf(TEXT("_turret_%d"), static_cast<int32>(Piece.Plan.Kind))));
				Pictured.Add(Piece.Plan.Kind);
			}
		}
	}
}

void SkirmishWallShowcase::AddOverviewShot(const TArray<const FSkirmishWallRingState*>& Rings, const int32 Player,
                                           const FString& FilePrefix, TArray<FSkirmishShowcaseShot>& OutShots)
{
	FBox2D Box(ForceInit);
	double GroundZ = 0.0;
	bool bHasGround = false;
	for (const FSkirmishWallRingState* Ring : Rings)
	{
		if (Ring == nullptr || not Ring->bHasRing)
		{
			continue;
		}
		Box += WallShowcase_GetRingBox(*Ring);
		GroundZ = bHasGround ? GroundZ : WallShowcase_GetGroundZ(*Ring);
		bHasGround = true;
	}
	if (bHasGround)
	{
		OutShots.Add(WallShowcase_MakeTopShot(Box, GroundZ, Player, FilePrefix, TEXT("wall_overview")));
	}
}

int32 SkirmishWallShowcase::ResolveSide(const FSkirmishWallRingState& Walls, const FString& Word)
{
	const int32 Front = Walls.Ring.FrontSide;
	const TCHAR* const Words[] = {TEXT("front"), TEXT("left"), TEXT("back"), TEXT("right")};
	for (int32 Offset = 0; Offset < 4; ++Offset)
	{
		if (Word.Equals(Words[Offset], ESearchCase::IgnoreCase))
		{
			return (Front + Offset) % 4;
		}
	}
	return FMath::Clamp(FCString::Atoi(*Word), 0, 3);
}
#endif
