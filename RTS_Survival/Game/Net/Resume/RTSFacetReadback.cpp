#include "RTSFacetReadback.h"
#include "../Garrison/RTSGarrison.h"
#include "Engine/World.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Enemy/TrainingAndUnitCreation/EnemyBuildingTrainer/EnemyBuildingTrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/Paratroopers/CargoParachuteDescentComponent.h"
#include "RTS_Survival/Environment/Net/RTSWorldEvent.h"
#include "RTS_Survival/Environment/Net/RTSWorldCodecs.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallDamageShared.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Environment/Net/RTSNetWorldPlayers.h"
#include "RTS_Survival/Environment/Splines/ProceduralDestructibleSpline/ProceduralDestructibleSplineSpawner.h"
#include "RTS_Survival/Environment/Net/RTSWorldTimers.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ApartmentDestruction/ApartmentDestructibleActor.h"
#include "RTS_Survival/Environment/Splines/DestructibleSpline/DestructibleSplineActor.h"
#include "RTS_Survival/Environment/BellTower/BellTower.h"
#include "RTS_Survival/Environment/DestructableEnvActor/InstancedDestructables/InstancedDestrucablesEnvActor.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallChunkDamageComponent.h"
#include "RTS_Survival/Environment/FrozenLake/FrozenLakeIceSubsystem.h"
#include "RTS_Survival/Resources/ResourceDepletion/ResourceDepletionComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinSectionComponent.h"

namespace RTSWorldHoles
{
	TInlineComponentArray<UWallHoleDamageComponent*> OrderedParts(const AActor* Owner);
}

bool FRTSFacetReadback::Read(AActor& Actor, const ERTSNetFacet Facet, TArray<uint8>& Out)
{
	using E = ERTSNetFacet;
	Out.Reset();
	if (Facet == E::Dead)
	{
		auto* const Prop = Cast<ADestructableEnvActor>(&Actor);
		if (not Prop || Prop->IsUnitAlive() || not Prop->M_NetDeath.Flags)
		{
			return false;
		}
		// A ruin in sections keeps what is left of it, so it knows itself what its death looks like.
		const auto* const Ruin = Prop->FindComponentByClass<URuinSectionComponent>();
		const bool bIsRuin = IsValid(Ruin) && Ruin->GetIsUsable();
		if (bIsRuin ? not Ruin->GetFitsDeath() : Prop->GetActorEnableCollision())
		{
			return false;
		}
		Out = {Prop->M_NetDeath.Flags, Prop->M_NetDeath.Yaw};
		return true;
	}
	if (Facet == E::Amount)
	{
		return Amount(Actor, Out);
	}
	if (Facet == E::Holes || Facet == E::MoreHoles || Facet == E::Breaches)
	{
		return Wall(Actor, Facet, Out);
	}
	if (Facet == E::Garrison)
	{
		return FRTSGarrison::Observe(Actor, Out);
	}
	if (Facet == E::SoldierWeapon || Facet == E::Parachute)
	{
		const auto* const Soldier = Cast<ASquadUnit>(&Actor);
		if (not Soldier || (Facet == E::SoldierWeapon && not IsValid(Soldier->GetInfantryWeapon())))
		{
			return false;
		}
		const FString Path = Facet == E::Parachute ? Soldier->M_NetVisual.GetParachuteText()
			: Soldier->GetInfantryWeapon()->GetClass()->GetPathName();
		const FTCHARToUTF8 Bytes(*Path);
		Out.Append(reinterpret_cast<const uint8*>(Bytes.Get()), Bytes.Length());
		return Out.Num() > 0;
	}
	if (Facet == E::Canopies)
	{
		UCargoParachuteDescentComponent::NetCopy_Read(Actor, Out);
		return true;
	}
	if (Facet == E::Effects)
	{
		const auto* const Behaviours = Actor.FindComponentByClass<UBehaviourComp>();
		Out.Append(Behaviours ? Behaviours->NetCopy_GetEffects() : TConstArrayView<uint8>());
		return Behaviours != nullptr;
	}
	if (Facet == E::Training)
	{
		return Training(Actor, Out);
	}
	return Pieces(Actor, Facet, Out);
}

bool FRTSFacetReadback::Training(AActor& Actor, TArray<uint8>& Out)
{
	if (const auto* const Enemy = Actor.FindComponentByClass<UEnemyBuildingTrainerComponent>())
	{
		Out.Add(uint8(Enemy->GetIsActivityOn()));
		return true;
	}
	const auto* const Trainer = Actor.FindComponentByClass<UTrainerComponent>();
	Out = Trainer ? Trainer->NetCopy_GetTraining() : TArray<uint8>();
	return Trainer != nullptr;
}

bool FRTSFacetReadback::Amount(AActor& Actor, TArray<uint8>& Out)
{
	const auto* const Resource = Actor.FindComponentByClass<UResourceDepletionComponent>();
	if (not Resource || not Resource->M_InstalledAmount)
	{
		return false;
	}
	const uint8 Left = *Resource->M_InstalledAmount;
	const float Harvest = 1.f - float(Left) / MAX_uint8;
	for (const auto& Chunk : Resource->M_Chunks)
	{
		if (not Resource->M_MeshStates.IsValidIndex(Chunk.MeshState)
			|| (not Resource->M_MeshStates[Chunk.MeshState].bCollapsed && Chunk.bIsHidden != (Harvest >= Chunk.Threshold)))
		{
			return false;
		}
	}
	Out.Add(Left);
	return true;
}

bool FRTSFacetReadback::Wall(AActor& Actor, const ERTSNetFacet Facet, TArray<uint8>& Out)
{
	const auto Parts = RTSWorldHoles::OrderedParts(&Actor);
	if (Parts.IsEmpty())
	{
		return false;
	}
	if (Facet == ERTSNetFacet::Breaches)
	{
		const auto* const Component = Actor.FindComponentByClass<UWallHoleDamageComponent>();
		if (not Component || Component->M_Breaches.Num() != Component->M_NetBreachDirections.Num())
		{
			return false;
		}
		for (int32 Index = 0; Index < Component->M_Breaches.Num(); ++Index)
		{
			RTSWorldBreaches::Append(Out, Component->M_Breaches[Index], Component->M_NetBreachDirections[Index]);
		}
		return true;
	}
	constexpr int32 Page = 150;
	const int32 First = Facet == ERTSNetFacet::MoreHoles ? Page : 0;
	for (const auto* Part : Parts)
	{
		const auto& Holes = Part->M_Holes;
		const int32 End = Parts.Num() > 1 ? Holes.Num() : FMath::Min(First + Page, Holes.Num());
		Out.Add(uint8(FMath::Max(0, End - First)));
		if (not First && not Part->GetIsFieldMode())
		{
			Out.Append(RTSWorldEvent::Mask(WallHoleMask::MaxGridCells, [Part](const int32 Index)
			{
				return Part->GetIsCellHidden(Index);
			}));
		}
		for (int32 Index = First; Index < End; ++Index)
		{
			Part->NetPackHole(Out, Holes[Index]);
		}
	}
	return true;
}

TArray<uint8> FRTSFacetReadback::Mask(const ADestructibleSplineActor& Spline)
{
	return RTSWorldEvent::Mask(Spline.M_Segments.Num(), [&Spline](const int32 Index)
	{
		return Spline.M_Segments[Index].bIsCollapsing;
	});
}

bool FRTSFacetReadback::Segments(AActor& Actor, TArray<uint8>& Out)
{
	if (auto* const Spline = Cast<ADestructibleSplineActor>(&Actor))
	{
		Out = Mask(*Spline);
		return true;
	}
	const auto* const Spawner = Actor.FindComponentByClass<UProceduralDestructibleSplineSpawner>();
	if (not Spawner)
	{
		return false;
	}
	for (const auto& Weak : Spawner->M_NetConnections)
	{
		const auto* const Child = Weak.Get();
		auto Bytes = Child ? Mask(*Child) : TArray<uint8>();
		if (FMemory::MemIsZero(Bytes.GetData(), Bytes.Num()))
		{
			Bytes.Reset();
		}
		RTSWorldEvent::Write16(Out, Bytes.Num());
		Out.Append(Bytes);
	}
	return true;
}

bool FRTSFacetReadback::Pieces(AActor& Actor, const ERTSNetFacet Facet, TArray<uint8>& Out)
{
	using E = ERTSNetFacet;
	if (Facet == E::Segments)
	{
		return Segments(Actor, Out);
	}
	if (const auto* const Tower = Cast<ABellTower>(&Actor); Tower && Facet == E::Stage)
	{
		Out.Add(uint8(Tower->M_DamageStagesReached));
		return true;
	}
	if (const auto* const Apartment = Cast<AApartmentDestructibleActor>(&Actor); Apartment && Facet == E::Slots)
	{
		Out = RTSWorldEvent::Mask(Apartment->M_Slots.Num(), [Apartment](const int32 Index)
		{
			return Apartment->M_Slots[Index].bBroken;
		});
		return true;
	}
	if (const auto* const Ruin = Actor.FindComponentByClass<URuinSectionComponent>(); Ruin && Facet == E::ChunkMask)
	{
		Out = Ruin->NetPackState();
		return true;
	}
	if (const auto* const Wall = Actor.FindComponentByClass<UWallChunkDamageComponent>(); Wall && Facet == E::ChunkMask)
	{
		constexpr int32 WallChunks = 100;
		Out = RTSWorldEvent::Mask(WallChunks, [Wall](const int32 Index)
		{
			return Wall->M_Chunks.IsValidIndex(Index) && Wall->GetIsChunkHidden(Index);
		});
		return true;
	}
	if (const auto* const Props = Cast<AInstancedDestrucablesEnvActor>(&Actor); Props && Facet == E::Instances)
	{
		auto Indices = Props->M_NetDestroyed;
		Indices.Sort();
		int32 Previous = 0;
		for (const int32 Index : Indices)
		{
			RTSWorldPieces::AppendIndex(Out, Index - Previous);
			Previous = Index;
		}
		return true;
	}
	if (Facet != E::IceHoles || not Actor.GetWorld())
	{
		return false;
	}
	const auto* const Ice = Actor.GetWorld()->GetSubsystem<UFrozenLakeIceSubsystem>();
	if (not Ice)
	{
		return false;
	}
	for (const auto& Hole : Ice->M_Holes)
	{
		RTSWorldPieces::AppendDisc(Out, Hole);
	}
	return true;
}
