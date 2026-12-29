// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Environment/Net/RTSNetWorldPlayers.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.h"
#include "RTS_Survival/Environment/Splines/ProceduralDestructibleSpline/ProceduralDestructibleSplineSpawner.h"
#include "RTS_Survival/Environment/Net/RTSWorldTimers.h"
#include "RTS_Survival/Audio/RTSNoticeRouting.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ApartmentDestruction/ApartmentDestructibleActor.h"
#include "RTS_Survival/Environment/Splines/DestructibleSpline/DestructibleSplineActor.h"
#include "RTS_Survival/Environment/BellTower/BellTower.h"
#include "RTS_Survival/Environment/DestructableEnvActor/InstancedDestructables/InstancedDestrucablesEnvActor.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallChunkDamageComponent.h"
#include "RTS_Survival/Environment/FrozenLake/FrozenLakeIceSubsystem.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Resources/ResourceDepletion/ResourceDepletionComponent.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/PickupItems/Items/ResourcePickup/ResourcePickup.h"
#include "RTS_Survival/Resources/UnloadStation/ResourceUnloadStation.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinSectionComponent.h"

namespace RTSNetWorldPlayers
{
	using namespace RTSWorldEvent;

	template<typename T>
	void ApplyPiece(T* const Piece, const FBytes Bytes, const bool bDelta, const bool bEffects)
	{
		if (not IsValid(Piece))
		{
			return;
		}
		Piece->NetCopy_ApplyBreak(Bytes, bDelta, bEffects);
	}

	void ApplyWall(AActor& Actor, const EFacet Facet, const FBytes Bytes, const bool bDelta, const bool bEffects)
	{
		auto* const Wall = Actor.FindComponentByClass<UWallHoleDamageComponent>();
		if (not IsValid(Wall))
		{
			return;
		}
		if (Facet == EFacet::Breaches)
		{
			Wall->NetCopy_ApplyBreaches(Bytes, bDelta, bEffects);
			return;
		}
		Wall->NetCopy_ApplyHoles(Bytes, bDelta, bEffects, Facet == EFacet::MoreHoles);
	}

	void ApplySegments(AActor& Actor, const FBytes Bytes, const bool bDelta, const bool bEffects)
	{
		if (auto* const Spline = Cast<ADestructibleSplineActor>(&Actor))
		{
			return ApplyPiece(Spline, Bytes, bDelta, bEffects);
		}
		auto* const Spawner = Actor.FindComponentByClass<UProceduralDestructibleSplineSpawner>();
		if (not IsValid(Spawner))
		{
			return;
		}
		Spawner->NetCopy_Connections(Bytes, bDelta, bEffects);
	}

	void Apply(AActor& Actor, const EFacet Facet, const FBytes Bytes, const bool bDelta, const bool bEffects)
	{
		switch (Facet)
		{
		case EFacet::Holes:
		case EFacet::MoreHoles:
		case EFacet::Breaches:
			return ApplyWall(Actor, Facet, Bytes, bDelta, bEffects);
		case EFacet::ChunkMask:
			if (auto* const Sections = Actor.FindComponentByClass<URuinSectionComponent>())
			{
				return ApplyPiece(Sections, Bytes, bDelta, bEffects);
			}
			return ApplyPiece(Actor.FindComponentByClass<UWallChunkDamageComponent>(), Bytes, bDelta, bEffects);
		case EFacet::Slots:
			return ApplyPiece(Cast<AApartmentDestructibleActor>(&Actor), Bytes, bDelta, bEffects);
		case EFacet::Instances:
			return ApplyPiece(Cast<AInstancedDestrucablesEnvActor>(&Actor), Bytes, bDelta, bEffects);
		case EFacet::Segments:
			return ApplySegments(Actor, Bytes, bDelta, bEffects);
		case EFacet::Stage:
			return ApplyPiece(Cast<ABellTower>(&Actor), Bytes, bDelta, bEffects);
		case EFacet::IceHoles:
			return ApplyPiece(Actor.GetWorld()->GetSubsystem<UFrozenLakeIceSubsystem>(), Bytes, bDelta, bEffects);
		default:
			return;
		}
	}

	void PlayBreak(const FRTSNetEventPlayArgs& Args)
	{
		if (not IsValid(Args.Target) || Args.NumBytes <= BreakHeader)
		{
			return;
		}
		Apply(*Args.Target, EFacet(Args.Body[0]), FBytes(Args.Body + BreakHeader, Args.NumBytes - BreakHeader),
		      true, not Args.bEndStateOnly);
	}

	template<EFacet Facet>
	void Snapshot(AActor& Actor, const uint16 Version, const FBytes Bytes)
	{
		Apply(Actor, Facet, Bytes, false, false);
	}

	void Dead(AActor& Actor, const uint16 Version, const FBytes Bytes)
	{
		auto* const Prop = Cast<ADestructableEnvActor>(&Actor);
		if (not IsValid(Prop))
		{
			return;
		}
		Prop->NetCopy_ApplyDead(Bytes);
	}

	void Amount(AActor& Actor, const uint16 Version, const FBytes Bytes)
	{
		if (auto* const Resource = Actor.FindComponentByClass<UResourceComponent>(); Resource && Bytes.Num() == 1)
		{
			Resource->NetCopy_SetFractionLeft(float(Bytes[0]) / MAX_uint8);
		}
		auto* const Depletion = Actor.FindComponentByClass<UResourceDepletionComponent>();
		if (Bytes.Num() != 1 || not IsValid(Depletion))
		{
			return;
		}
		Depletion->NetCopy_Amount(Bytes[0]);
	}

	void PlayOneShot(const FRTSNetEventPlayArgs& Args)
	{
		if (not IsValid(Args.Target) || Args.bEndStateOnly || not FRTSNetRole::GetIsConnectedClient(Args.World))
		{
			return;
		}
		FRTSNetEventBytes Reader(Args.Body, Args.NumBytes);
		const auto Kind = ERTSNetOneShot(Reader.Take());
		const uint8 Param = uint8(Reader.Take());
		const FVector Point = Reader.ReadPoint();
		if (not Reader.Good())
		{
			return;
		}
		if (Kind == ERTSNetOneShot::EngineStart)
		{
			if (auto* const Tank = Cast<ATrackedTankMaster>(Args.Target))
			{
				Tank->PlayEngineGasSoundEffect(Args.LateSeconds);
			}
			return;
		}
		if (Kind == ERTSNetOneShot::MineTrigger)
		{
			if (auto* const Mine = Cast<AFieldMine>(Args.Target))
			{
				Mine->NetCopy_Trigger();
			}
			return;
		}
		if (auto* const Supply = Cast<ASupplyPoint>(Args.Target); Supply && Kind == ERTSNetOneShot::LoadingStarted)
		{
			Supply->NetCopy_Supply(Param, Point, Args.LateSeconds);
			return;
		}
		if (auto* const Item = Cast<AResourcePickup>(Args.Target); Item && Kind == ERTSNetOneShot::PickupTaken)
		{
			Item->NetCopy_Pickup(Param);
			return;
		}
		if (auto* const Object = Cast<AScavengeableObject>(Args.Target); Object && Kind == ERTSNetOneShot::Reward)
		{
			Object->NetCopy_RewardReady(Param);
			return;
		}
		if (Kind != ERTSNetOneShot::Docked)
		{
			return;
		}
		auto* const Drop = Args.Target->FindComponentByClass<UResourceDropOff>();
		auto* const Station = IsValid(Drop) ? Drop->GetUnloadStation() : nullptr;
		if (IsValid(Station))
		{
			Station->NetCopy_Dock(Param, Point);
		}
	}

	bool Register()
	{
		using EKind = ERTSNetAddressKind;
		using EType = ERTSNetEventType;
		for (const EKind Kind : {EKind::Map, EKind::Runtime, EKind::Pawn, EKind::Soldier})
		{
			FRTSNetEventPlayers::Register(EType::PlayerNotice, Kind, RTSNoticeRouting::Play);
			FRTSNetEventPlayers::Register(EType::Break, Kind, PlayBreak);
		}
		FRTSNetEventPlayers::Register(EType::OneShot, EKind::Map, PlayOneShot);
		// Laid mines and dropped pickups appear during the match.
		FRTSNetEventPlayers::Register(EType::OneShot, EKind::Runtime, PlayOneShot);
		FRTSNetLookFields::Register(ERTSNetLookField::Timer, FRTSWorldTimers::Read, FRTSWorldTimers::Apply);
		FRTSNetFacetHandlers::Register(EFacet::Dead, Dead);
		FRTSNetFacetHandlers::Register(EFacet::Amount, Amount);
		FRTSNetFacetHandlers::Register(EFacet::Holes, Snapshot<EFacet::Holes>);
		FRTSNetFacetHandlers::Register(EFacet::MoreHoles, Snapshot<EFacet::MoreHoles>);
		FRTSNetFacetHandlers::Register(EFacet::Breaches, Snapshot<EFacet::Breaches>);
		FRTSNetFacetHandlers::Register(EFacet::ChunkMask, Snapshot<EFacet::ChunkMask>);
		FRTSNetFacetHandlers::Register(EFacet::Slots, Snapshot<EFacet::Slots>);
		FRTSNetFacetHandlers::Register(EFacet::Instances, Snapshot<EFacet::Instances>);
		FRTSNetFacetHandlers::Register(EFacet::Segments, Snapshot<EFacet::Segments>);
		FRTSNetFacetHandlers::Register(EFacet::Stage, Snapshot<EFacet::Stage>);
		FRTSNetFacetHandlers::Register(EFacet::IceHoles, Snapshot<EFacet::IceHoles>);
		return true;
	}

	const bool Registered = Register();
}
