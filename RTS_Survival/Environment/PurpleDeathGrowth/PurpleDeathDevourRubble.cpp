// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathDevourRubble.h"

#include "Algo/AnyOf.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PurpleDeathGrowthSettings.h"
#include "PurpleDeathGrowthSubsystem.h"
#include "PurpleDeathMeshes.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinFallSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogPurpleDeathRubble, Log, All);

namespace PurpleDeathDevourRubble
{
	constexpr int32 ActorsPerTick = 60;
	// Each one is made anew for the renderer; Paris has about 135.
	constexpr int32 PiecesPerTick = 4;
	// The first piece with a mesh asks the renderer for its shaders, up to 2 ms each; no more of them than fit in this.
	constexpr double SecondsPerTick = 0.001;
	// Short, so that the first stone of a kind does not lie bare for long after it lands.
	constexpr float LookSeconds = 0.1f;
	const TCHAR* const CoatName = TEXT("M_PD_RubbleCoat");

	const TCHAR* const Map = TEXT("/Environment/Paris/");
	const TCHAR* const SkirtName = TEXT("/SM_ParisFoot_");
	const TCHAR* const RubbleNames[] = {SkirtName, TEXT("/SM_ParisHaus_Heap_"), TEXT("/SM_ParisHaus_Debris_"),
	                                    TEXT("/SM_ParisFall_Heap_"), TEXT("/SM_Paris_Debris_Stone_"),
	                                    TEXT("/SM_Paris_Remnant_Stones")};
	// Low walls for soldiers, borrowed from the kit of another city.
	const TCHAR* const CoverName = TEXT("/SM_BerlinCover_");
}

bool FPurpleDeathDevourRubble::GetIsRubble(const FString& MeshPath)
{
	using namespace PurpleDeathDevourRubble;
	return MeshPath.Contains(CoverName) || (MeshPath.Contains(Map) && Algo::AnyOf(RubbleNames, [&MeshPath](const TCHAR* const Name)
	{
		return MeshPath.Contains(Name);
	}));
}

float FPurpleDeathDevourRubble::GetCoatDistanceCm(const FString& MeshPath)
{
	const UPurpleDeathGrowthSettings& Settings = UPurpleDeathGrowthSettings::Get();
	return MeshPath.Contains(PurpleDeathDevourRubble::SkirtName) ? Settings.SkirtCoatDistanceCm : Settings.RubbleCoatDistanceCm;
}

float FPurpleDeathDevourRubble::GetCoatDistanceCm(const UStaticMeshComponent& Piece)
{
	// Plain instances, the fallen stones: the renderer measures to the middle of the whole component, and all stones of a mesh share
	// one. With houses down at both ends of the map that middle is far from every stone, and heaps right before the camera lie bare.
	// Hierarchical instances, the skirts of the map: the renderer never looks at the distance, so it has no meaning for them.
	if (Piece.IsA<UInstancedStaticMeshComponent>())
	{
		return 0.f;
	}
	return GetCoatDistanceCm(GetPathNameSafe(Piece.GetStaticMesh()));
}

void FPurpleDeathDevourRubble::Sleep()
{
	M_NextLookTime = 0.f;
	M_Coat.Reset();
	// Nothing ticks any more, so all at once; the cover has long dried up by now.
	M_ToDress.Reset();
	for (const TWeakObjectPtr<UStaticMeshComponent>& Piece : M_Pieces)
	{
		if (Piece.IsValid())
		{
			Dress(*Piece, nullptr);
		}
	}
}

void FPurpleDeathDevourRubble::Reset()
{
	Sleep();
	M_Pieces.Empty();
	M_Warmup.Reset();
	M_ToPrepare.Empty();
	M_NextActor = 0;
	bM_HasSearched = false;
}

void FPurpleDeathDevourRubble::Tick(const UPurpleDeathGrowthSubsystem& Growth)
{
	using namespace PurpleDeathDevourRubble;
	const UWorld* const World = Growth.GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	SearchMap(*World);
	DressSome();
	const float Time = Growth.GetGrowthTime();
	if (Time < M_NextLookTime)
	{
		return;
	}
	M_NextLookTime = Time + LookSeconds;
	AddFallenRubble(*World);
	// The cover makes a new one with every new picture of the ground.
	UMaterialInterface* const Coat = Growth.GetFieldMaterial(CoatName);
	if (Coat != M_Coat.Get())
	{
		M_Coat = Coat;
		M_ToDress = M_Pieces;
	}
}

bool FPurpleDeathDevourRubble::PrepareNext(const UWorld& World)
{
	using namespace PurpleDeathDevourRubble;
	if (not bM_HasSearched)
	{
		SearchMap(World);
		return IsValid(World.PersistentLevel);
	}
	UMaterialInterface* const Coat = M_ToPrepare.IsEmpty() ? nullptr : FPurpleDeathMeshes::FindMaterial(CoatName);
	if (not IsValid(Coat))
	{
		M_ToPrepare.Empty();
		return false;
	}
	const int32 NumNow = FMath::Min(PiecesPerTick, M_ToPrepare.Num());
	for (int32 Count = 0; Count < NumNow; ++Count)
	{
		const TWeakObjectPtr<UStaticMeshComponent> Next = M_ToPrepare[0];
		M_ToPrepare.RemoveAt(0);
		if (Next.IsValid() && not M_Warmup.GetIsReady(*Next, *Coat))
		{
			M_ToPrepare.Add(Next);
		}
	}
	return not M_ToPrepare.IsEmpty();
}

void FPurpleDeathDevourRubble::SearchMap(const UWorld& World)
{
	using namespace PurpleDeathDevourRubble;
	const ULevel* const Level = World.PersistentLevel;
	if (bM_HasSearched || not IsValid(Level))
	{
		return;
	}
	const int32 End = FMath::Min(M_NextActor + ActorsPerTick, Level->Actors.Num());
	const double Until = FPlatformTime::Seconds() + SecondsPerTick;
	for (; M_NextActor < End && FPlatformTime::Seconds() < Until; ++M_NextActor)
	{
		TInlineComponentArray<UStaticMeshComponent*> Meshes(Level->Actors[M_NextActor]);
		for (UStaticMeshComponent* const Mesh : Meshes)
		{
			if (IsValid(Mesh) && IsValid(Mesh->GetStaticMesh()) && GetIsRubble(Mesh->GetStaticMesh()->GetPathName()))
			{
				Add(*Mesh);
			}
		}
	}
	bM_HasSearched = M_NextActor >= Level->Actors.Num();
	if (bM_HasSearched)
	{
		M_ToPrepare = M_Pieces;
		UE_LOG(LogPurpleDeathRubble, Log, TEXT("RTS_PD_RUBBLE found=%d"), M_Pieces.Num());
	}
}

void FPurpleDeathDevourRubble::AddFallenRubble(const UWorld& World)
{
	const URuinFallSubsystem* const Ruins = World.GetSubsystem<URuinFallSubsystem>();
	if (not IsValid(Ruins))
	{
		return;
	}
	TArray<UStaticMeshComponent*> Fallen;
	Ruins->GetRubbleMeshes(Fallen);
	for (UStaticMeshComponent* const Mesh : Fallen)
	{
		if (IsValid(Mesh) && not M_Pieces.Contains(Mesh))
		{
			Add(*Mesh);
		}
	}
}

void FPurpleDeathDevourRubble::Add(UStaticMeshComponent& Piece)
{
	M_Pieces.Add(&Piece);
	M_ToDress.Add(&Piece);
}

void FPurpleDeathDevourRubble::DressSome()
{
	if (M_ToDress.IsEmpty())
	{
		return;
	}
	UMaterialInterface* const Coat = M_Coat.Get();
	const int32 NumNow = FMath::Min(PurpleDeathDevourRubble::PiecesPerTick, M_ToDress.Num());
	const double Until = FPlatformTime::Seconds() + PurpleDeathDevourRubble::SecondsPerTick;
	for (int32 Count = 0; Count < NumNow && FPlatformTime::Seconds() < Until; ++Count)
	{
		const TWeakObjectPtr<UStaticMeshComponent> Next = M_ToDress[0];
		M_ToDress.RemoveAt(0);
		UStaticMeshComponent* const Piece = Next.Get();
		if (IsValid(Piece) && IsValid(Coat) && not M_Warmup.GetIsReady(*Piece, *Coat))
		{
			M_ToDress.Add(Next);
		}
		else if (IsValid(Piece))
		{
			Dress(*Piece, Coat);
		}
	}
	if (M_ToDress.IsEmpty())
	{
		UE_LOG(LogPurpleDeathRubble, Log, TEXT("RTS_PD_RUBBLE pieces=%d coat=%s"), M_Pieces.Num(), *GetNameSafe(Coat));
	}
}

void FPurpleDeathDevourRubble::Dress(UStaticMeshComponent& Piece, UMaterialInterface* const Coat)
{
	if (Piece.GetOverlayMaterial() == Coat)
	{
		return;
	}
	Piece.SetOverlayMaterialMaxDrawDistance(GetCoatDistanceCm(Piece));
	Piece.SetOverlayMaterial(Coat);
}
