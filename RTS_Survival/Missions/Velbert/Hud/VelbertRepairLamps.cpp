// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertRepairLamps.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "Engine/StaticMesh.h"
#include "ProceduralMeshComponent.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertShellMarks.h"
#include "RTS_Survival/Missions/Velbert/Hud/VelbertHudModel.h"
#include "RTS_Survival/Missions/Velbert/Rules/VelbertRules.h"

namespace VelbertRepairLampsPrivate
{
	// State of VEL_Mill_1 to 3.
	constexpr int32 MillIsLit = 0;

	constexpr double LampRadiusCm = 17.0;
	constexpr double LampEveryCm = 52.0;
	constexpr double LampHeightCm = 112.0;
	// Before the eaves and the hoist beam, so the lamps are seen from above.
	constexpr double WallGapCm = 60.0;
	constexpr double RailHalfCm = 5.0;
	constexpr double PostHalfCm = 6.0;
	// Lamps of the row that stand over a post, from each end.
	constexpr int32 PostLamp = 1;

	constexpr int32 StandSection = 0;
	constexpr int32 DarkSection = 1;
	constexpr int32 LitSection = 2;

	// Green, because the yard itself is lit in amber. The material has no light of the world on it.
	const FLinearColor LitColour(0.30f, 1.50f, 0.42f);
	const FLinearColor DarkColour(0.030f, 0.045f, 0.035f);
	const FLinearColor StandColour(0.012f, 0.012f, 0.014f);

	double GetAlong(const int32 Lamp)
	{
		// The row looks into the yard, so its y runs to the left for somebody who stands there.
		constexpr double MiddleLamp = 0.5 * (VelbertRepairLamps::LampCount - 1);
		return (MiddleLamp - Lamp) * LampEveryCm;
	}

	/** @brief Adds the triangle so that it is seen from outside. @param Middle Of the convex body it belongs to. */
	void AddTriangle(FVelbertLampMesh& Mesh, const FVector& Middle, const int32 A, const int32 B, const int32 C)
	{
		const FVector Corner = Mesh.Vertices[A];
		const FVector Face = FVector::CrossProduct(Mesh.Vertices[B] - Corner, Mesh.Vertices[C] - Corner);
		// The engine draws the side against the cross product (see GenerateBoxMesh).
		const bool bIsSeen = FVector::DotProduct(Face, Corner - Middle) < 0.0;
		Mesh.Triangles.Append({A, bIsSeen ? B : C, bIsSeen ? C : B});
	}

	void AddQuad(FVelbertLampMesh& Mesh, const FVector& Middle, const int32 A, const int32 B, const int32 C, const int32 D)
	{
		AddTriangle(Mesh, Middle, A, B, C);
		AddTriangle(Mesh, Middle, A, C, D);
	}

	void AddBox(FVelbertLampMesh& Mesh, const FVector& Middle, const FVector& Half)
	{
		constexpr int32 Corners = 8;
		const int32 First = Mesh.Vertices.Num();
		for (int32 Corner = 0; Corner < Corners; ++Corner)
		{
			const FVector Side((Corner & 1) ? 1.0 : -1.0, (Corner & 2) ? 1.0 : -1.0, (Corner & 4) ? 1.0 : -1.0);
			Mesh.Vertices.Add(Middle + Side * Half);
		}
		constexpr int32 Faces[][4] = {{0, 1, 3, 2}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 3, 7, 6}, {0, 2, 6, 4}, {1, 3, 7, 5}};
		for (const int32 (&Face)[4] : Faces)
		{
			AddQuad(Mesh, Middle, First + Face[0], First + Face[1], First + Face[2], First + Face[3]);
		}
	}

	/** Two poles and three rings between them: round enough for a lamp of this size. */
	void AddBall(FVelbertLampMesh& Mesh, const FVector& Middle, const double Radius)
	{
		constexpr int32 Rings = 3;
		constexpr int32 Sides = 8;
		const int32 Top = Mesh.Vertices.Add(Middle + FVector::UpVector * Radius);
		const int32 Bottom = Mesh.Vertices.Add(Middle - FVector::UpVector * Radius);
		const int32 First = Mesh.Vertices.Num();
		for (int32 Index = 0; Index < Rings * Sides; ++Index)
		{
			const double Down = UE_DOUBLE_PI * (Index / Sides + 1) / (Rings + 1);
			const double Round = UE_DOUBLE_TWO_PI * (Index % Sides) / Sides;
			const FVector Way(FMath::Sin(Down) * FMath::Cos(Round), FMath::Sin(Down) * FMath::Sin(Round), FMath::Cos(Down));
			Mesh.Vertices.Add(Middle + Way * Radius);
		}
		for (int32 Side = 0; Side < Sides; ++Side)
		{
			const int32 Here = First + Side;
			const int32 Next = First + (Side + 1) % Sides;
			constexpr int32 ToLastRing = (Rings - 1) * Sides;
			AddTriangle(Mesh, Middle, Top, Here, Next);
			AddTriangle(Mesh, Middle, Bottom, Here + ToLastRing, Next + ToLastRing);
			for (int32 Down = 0; Down < ToLastRing; Down += Sides)
			{
				AddQuad(Mesh, Middle, Here + Down, Next + Down, Next + Down + Sides, Here + Down + Sides);
			}
		}
	}

	/** @return The box of the tallest mesh in the frame of the actor: ruin, lights and nets of a mill are all lower than the house. */
	FBox FindHouse(const AActor& Mill, const FTransform& Frame)
	{
		TArray<UStaticMeshComponent*> Parts;
		Mill.GetComponents(Parts);
		FBox Tallest(ForceInit);
		for (const UStaticMeshComponent* const Part : Parts)
		{
			const UStaticMesh* const Mesh = IsValid(Part) ? Part->GetStaticMesh() : nullptr;
			if (not IsValid(Mesh))
			{
				continue;
			}
			const FBox Box = Mesh->GetBoundingBox().TransformBy(Part->GetComponentTransform().GetRelativeTransform(Frame));
			if (not Tallest.IsValid || Box.GetSize().Z > Tallest.GetSize().Z)
			{
				Tallest = Box;
			}
		}
		return Tallest;
	}
}

int32 VelbertRepairLamps::CountLit(const FVelbertRules& Rules, const int32 Mill)
{
	const bool bIsWorking = Rules.GetRepairRate() > 0.f && Rules.GetState().GetMillState(Mill) == VelbertRepairLampsPrivate::MillIsLit;
	return bIsWorking ? VelbertHudModel::CountFull(Rules.GetRepairShare(), LampCount) : 0;
}

FTransform VelbertRepairLamps::MakePlace(const FBox& House, const FVector& Yard, const double AsideCm)
{
	const FVector Middle = House.GetCenter();
	const FVector Half = House.GetExtent();
	const FVector ToYard = Yard - Middle;
	const bool bIsWallAlongY = Half.X < Half.Y;
	const FVector Out = bIsWallAlongY ? FVector(ToYard.X < 0.0 ? -1.0 : 1.0, 0.0, 0.0) : FVector(0.0, ToYard.Y < 0.0 ? -1.0 : 1.0, 0.0);
	const FVector RightFromYard(Out.Y, -Out.X, 0.0);
	const double FromMiddle = (bIsWallAlongY ? Half.X : Half.Y) + VelbertRepairLampsPrivate::WallGapCm;
	FVector Place = Middle + Out * FromMiddle + RightFromYard * AsideCm;
	Place.Z = House.Min.Z;
	return FTransform(Out.Rotation(), Place);
}

FVelbertLampMesh VelbertRepairLamps::BuildLamps(const int32 First, const int32 End)
{
	using namespace VelbertRepairLampsPrivate;
	FVelbertLampMesh Mesh;
	for (int32 Lamp = FMath::Max(0, First); Lamp < FMath::Min(End, LampCount); ++Lamp)
	{
		AddBall(Mesh, FVector(0.0, GetAlong(Lamp), LampHeightCm), LampRadiusCm);
	}
	return Mesh;
}

FVelbertLampMesh VelbertRepairLamps::BuildStand()
{
	using namespace VelbertRepairLampsPrivate;
	constexpr double RailHeightCm = LampHeightCm - LampRadiusCm;
	FVelbertLampMesh Mesh;
	AddBox(Mesh, FVector(0.0, 0.0, RailHeightCm), FVector(RailHalfCm, GetAlong(0) + LampRadiusCm, RailHalfCm));
	for (const int32 Lamp : {PostLamp, LampCount - 1 - PostLamp})
	{
		// As far into the ground as out of it, for a yard that is not flat.
		AddBox(Mesh, FVector(0.0, GetAlong(Lamp), 0.0), FVector(PostHalfCm, PostHalfCm, RailHeightCm));
	}
	return Mesh;
}

AVelbertRepairLamps::AVelbertRepairLamps()
{
	PrimaryActorTick.bCanEverTick = false;
	M_Row = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Row"));
	SetRootComponent(M_Row);
	M_Row->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Row->SetCanEverAffectNavigation(false);
	M_Row->SetCastShadow(false);
	M_Row->SetReceivesDecals(false);
}

AVelbertRepairLamps* AVelbertRepairLamps::PlaceAt(const AActor& Mill, const FVector& Yard, const double AsideCm,
                                                  UMaterialInterface* const Material)
{
	UWorld* const World = Mill.GetWorld();
	const FTransform Frame(Mill.GetActorQuat(), Mill.GetActorLocation());
	const FBox House = VelbertRepairLampsPrivate::FindHouse(Mill, Frame);
	if (not IsValid(World) || not House.IsValid)
	{
		return nullptr;
	}
	const FTransform Place = VelbertRepairLamps::MakePlace(House, Frame.InverseTransformPosition(Yard), AsideCm) * Frame;
	const FVector Ground = AVelbertShellMark::FindGround(*World, Place.GetLocation());
	AVelbertRepairLamps* const Lamps = World->SpawnActor<AVelbertRepairLamps>(Ground, Place.Rotator());
	if (IsValid(Lamps))
	{
		Lamps->Build(Material);
	}
	return Lamps;
}

void AVelbertRepairLamps::Build(UMaterialInterface* const Material)
{
	using namespace VelbertRepairLampsPrivate;
	bM_HasMaterial = IsValid(Material);
	if (bM_HasMaterial)
	{
		const auto SetLook = [this, Material](const int32 Section, const FLinearColor& Colour)
		{
			UMaterialInstanceDynamic* const Look = UMaterialInstanceDynamic::Create(Material, this);
			Look->SetVectorParameterValue(TEXT("Color"), Colour);
			M_Row->SetMaterial(Section, Look);
		};
		SetLook(StandSection, StandColour);
		SetLook(DarkSection, DarkColour);
		SetLook(LitSection, LitColour);
		SetSection(StandSection, VelbertRepairLamps::BuildStand());
	}
	Show(0);
}

void AVelbertRepairLamps::Show(const int32 LitLamps)
{
	using namespace VelbertRepairLampsPrivate;
	if (LitLamps == M_LitLamps)
	{
		return;
	}
	M_LitLamps = LitLamps;
	SetSection(LitSection, VelbertRepairLamps::BuildLamps(0, LitLamps));
	if (bM_HasMaterial)
	{
		SetSection(DarkSection, VelbertRepairLamps::BuildLamps(LitLamps, VelbertRepairLamps::LampCount));
	}
}

void AVelbertRepairLamps::SetSection(const int32 Section, const FVelbertLampMesh& Mesh) const
{
	if (Mesh.Triangles.IsEmpty())
	{
		M_Row->ClearMeshSection(Section);
		return;
	}
	constexpr bool bHasCollision = false;
	M_Row->CreateMeshSection(Section, Mesh.Vertices, Mesh.Triangles, TArray<FVector>(), TArray<FVector2D>(), TArray<FColor>(),
	                         TArray<FProcMeshTangent>(), bHasCollision);
}
