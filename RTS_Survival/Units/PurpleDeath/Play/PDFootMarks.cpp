// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDFootMarks.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Environment/TankTrails/TankTrailSubsystem.h"

namespace PDFootMarksStatics
{
	// Twice in the shortest stand of a claw.
	constexpr float LookEverySeconds = 0.05f;
	// A claw in the air moves faster than the body: at least 20 cm between two looks at walking speed.
	constexpr double StandsStillCm = 10.0;
	// Nearer to its last mark it still stands in it.
	constexpr double NewMarkCm = 40.0;
	// As the legs read their skeleton: leg_01_tip and on.
	constexpr int32 MostLegs = 12;
}

bool FPDFootMark::GetHasLanded(const FVector2D& Place)
{
	using namespace PDFootMarksStatics;
	const bool bStands = bM_HasLastPlace && FVector2D::Distance(Place, M_LastPlace) < StandsStillCm;
	M_LastPlace = Place;
	bM_HasLastPlace = true;
	if (not bStands || (bM_HasLastMark && FVector2D::Distance(Place, M_LastMark) < NewMarkCm))
	{
		return false;
	}
	M_LastMark = Place;
	bM_HasLastMark = true;
	return true;
}

void FPDFootMarks::Setup(const USkeletalMeshComponent* Mesh, const float WidthCm)
{
	M_Claws.Reset();
	M_Mesh = Mesh;
	M_WidthCm = WidthCm;
	if (not IsValid(Mesh) || WidthCm <= 0.f)
	{
		return;
	}
	for (int32 Number = 0; Number <= PDFootMarksStatics::MostLegs; ++Number)
	{
		const FName Bone(*FString::Printf(TEXT("leg_%02d_tip"), Number));
		if (Mesh->GetBoneIndex(Bone) != INDEX_NONE)
		{
			M_Claws.Add({Bone, FPDFootMark()});
		}
	}
}

void FPDFootMarks::Update(const float DeltaSeconds)
{
	const USkeletalMeshComponent* const Mesh = M_Mesh.Get();
	M_SecondsToLook -= DeltaSeconds;
	if (M_Claws.IsEmpty() || M_SecondsToLook > 0.f || not IsValid(Mesh))
	{
		return;
	}
	M_SecondsToLook = PDFootMarksStatics::LookEverySeconds;
	const UWorld* const World = Mesh->GetWorld();
	UTankTrailSubsystem* const Ground = IsValid(World) ? World->GetSubsystem<UTankTrailSubsystem>() : nullptr;
	for (FClaw& Claw : M_Claws)
	{
		const FVector2D Place(Mesh->GetBoneLocation(Claw.Bone));
		if (not Claw.Mark.GetHasLanded(Place))
		{
			continue;
		}
		++M_NumLanded;
		if (IsValid(Ground))
		{
			Ground->AddMark(Place, M_WidthCm);
		}
	}
}
