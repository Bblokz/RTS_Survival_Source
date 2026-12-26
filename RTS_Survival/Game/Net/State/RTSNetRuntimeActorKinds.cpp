// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/State/RTSNetRuntimeActorKinds.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTarget.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/Events/RTSNetFeedback.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/RTSTrenchModification.h"
#include "RTS_Survival/Missions/MissionProps/SovietCargoTrain/SovietCargoTrain.h"
#include "RTS_Survival/Player/SellMode/RTSSalePresentation.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Game/Net/State/RTSNetPoolSlots.h"


#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Info.h"
#include "GameFramework/Pawn.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "GeometryCollection/GeometryCollectionObject.h"
#include "RTS_Survival/Buildings/BarbedWireLine/RTSBarbedWireLine.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailCar.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailNetPart.h"
#include "RTS_Survival/Game/Net/Seeding/RTSSeededMapRoll.h"
#include "RTS_Survival/Game/Net/State/RTSNetLinePieces.h"
#include "RTS_Survival/Game/Net/State/RTSNetUnitId.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/AirMinefield/AirDroppedMine.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/Paratroopers/CargoParachuteDescentComponent.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/ResourceDrop/ParachutedResourcePayload.h"
#include "RTS_Survival/PickupItems/Items/ItemsMaster.h"
#include "RTS_Survival/Player/ConstructionPreview/StaticMeshPreview/StaticPreviewMesh.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInWall/DigInWall.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallGate/WallGate.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ModeAbilityComponent/RollingShields/RollingShield.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldConstruction.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/Units/Aircraft/AircraftDeath/AircraftWreckActor.h"
#include "RTS_Survival/Units/Aircraft/GliderDelivery/GliderTankDelivery.h"
#include "RTS_Survival/Units/TeamWeapons/DigIn/TeamWeaponDigInWall.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"

namespace RTSNetRuntimeActorKindsPrivate
{
	// How often an actor whose look changes by itself is read again.
	constexpr double ConstructionReadSeconds = 0.2;
	constexpr double FallReadSeconds = 0.1;
	constexpr double LineBuildingReadSeconds = 0.25;
	// A line that stands: a piece sold or shot away is seen within this time.
	constexpr double LineStandingReadSeconds = 1.0;
	// A wreck or a ruin that a death left is followed while it may still roll and settle.
	constexpr double RemnantSettleSeconds = 8.0;
	constexpr double RemnantReadSeconds = 0.25;
	// A wreck copy is taken away by the host's word; its own clock is only there for a host that went silent.
	constexpr float WreckCopyLifeSeconds = 600.f;
	// The pieces of a wreck copy fall apart where it lies; the speed the host's aircraft hit with is not told.
	constexpr float WreckCopyScatterSpeed = 350.f;
	constexpr uint8 StatusFieldDefenseBit = 0x80;
	constexpr uint8 StatusWaitsBit = 0x40;
	constexpr uint8 StatusConcealedBit = 0x01;
	constexpr uint8 TrenchHidePlannedBit = 0x80;

	bool GetIsUnfinished(const EBuildingExpansionStatus Status)
	{
		return Status == EBuildingExpansionStatus::BXS_BeingBuild || Status == EBuildingExpansionStatus::BXS_BeingUnpacked
			|| Status == EBuildingExpansionStatus::BXS_BeingPackedUp;
	}

	/** @return Whether an expansion in this status is somewhere a player sees it. */
	bool GetIsStandingStatus(const EBuildingExpansionStatus Status)
	{
		return Status == EBuildingExpansionStatus::BXS_Built || GetIsUnfinished(Status);
	}

	bool GetIsFollowerClass(const UClass& Class)
	{
		return Class.IsChildOf(AAirDroppedMine::StaticClass()) || Class.IsChildOf(AParachutedResourcePayload::StaticClass())
			|| Class.IsChildOf(AGliderTankDelivery::StaticClass()) || Class.IsChildOf(AShieldRailCar::StaticClass());
	}

	void WriteLooks(const AActor& Actor, const bool bReadsFirstMaterial, const FRTSNetRuntimeActorReadContext& Context,
	                FRTSNetRuntimeActorState& OutState)
	{
		if (not Context.Paths.GetNumber || Context.PathNumbers == nullptr)
		{
			return;
		}
		TArray<FRTSNetComponentLook> Looks;
		FRTSNetComponentLooks::ReadFrom(Actor, bReadsFirstMaterial, Context.Paths, Looks, *Context.PathNumbers);
		FRTSNetComponentLookWire::Write(Looks, OutState.Extra);
	}

	bool ApplyLooks(AActor& Copy, const FRTSNetRuntimeActorState& State, const FRTSNetRuntimeActorApplyContext& Context, const bool bDressed = false)
	{
		TArray<FRTSNetComponentLook> Looks;
		FRTSNetDressingBlock Block;
		const int32 Size = bDressed ? FRTSNetWreckWire::Read(State.Extra, Block) : State.Extra.Num();
		if (Size <= 0 || not FRTSNetComponentLookWire::TryRead(State.Extra.GetData(), Size, Looks))
		{
			// Bytes that are no looks: nothing to wait for.
			return true;
		}
		return FRTSNetComponentLooks::ApplyTo(Copy, Looks, Context.Paths);
	}

	/** @brief What a harvester left on the ground: the amount it holds, low byte first. */
	double ReadCargoPack(const AActor& Actor, FRTSNetRuntimeActorState& OutState)
	{
		// Harvesting takes from the pack without a word to this table.
		constexpr double PackReadSeconds = 1.0;
		const auto* const Pack = Cast<ACPPResourceMaster>(&Actor);
		const auto* const Resource = Pack ? Pack->FindComponentByClass<UResourceComponent>() : nullptr;
		if (not IsValid(Resource))
		{
			return 0.0;
		}
		const uint16 Amount = uint16(FMath::Clamp(Resource->GetTotalAmount(), 0, int32(MAX_uint16)));
		OutState.Status = uint8(Amount);
		OutState.Progress = uint8(Amount >> 8);
		return PackReadSeconds;
	}

	void ApplyCargoPack(AActor& Copy, const FRTSNetRuntimeActorState& State)
	{
		auto* const Resource = Copy.IsA<ACPPResourceMaster>() ? Copy.FindComponentByClass<UResourceComponent>() : nullptr;
		if (not IsValid(Resource))
		{
			return;
		}
		Resource->NetCopy_SetAmount(State.Status | (int32(State.Progress) << 8));
	}

	double ReadExpansion(const ABuildingExpansion& Expansion, FRTSNetRuntimeActorState& OutState)
	{
		FBxpNetCopyLook Look;
		Expansion.NetCopy_ReadLook(Look);
		Expansion.NetCopy_ReadHQSlot(OutState.Extra);
		OutState.Status = static_cast<uint8>(Look.Status) | (Look.bIsFieldDefense ? StatusFieldDefenseBit : 0)
			| (Look.bIsWaiting ? StatusWaitsBit : 0);
		OutState.Progress = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(Look.Progress * 255.f), 0, 255));
		OutState.LevelPlusOne = static_cast<uint8>(FMath::Clamp(Look.VeterancyLevel + 1, 0, 255));
		OutState.bIsHidden = not GetIsStandingStatus(Look.Status);
		// Dropped by parachute: on its way down until the descent component is gone.
		OutState.bIsMoving = Expansion.FindComponentByClass<UCargoParachuteDescentComponent>() != nullptr;
		if (OutState.bIsMoving)
		{
			return FallReadSeconds;
		}
		return GetIsUnfinished(Look.Status) ? ConstructionReadSeconds : 0.0;
	}

	bool ApplyExpansion(ABuildingExpansion& Copy, const FRTSNetRuntimeActorState& State,
	                    const FRTSNetRuntimeActorState* const PreviousState)
	{
		if (PreviousState == nullptr || PreviousState->bIsHidden != State.bIsHidden)
		{
			Copy.SetActorHiddenInGame(State.bIsHidden);
			Copy.SetActorEnableCollision(not State.bIsHidden);
		}
		FBxpNetCopyLook Look;
		Look.Status = static_cast<EBuildingExpansionStatus>(State.Status & ~(StatusFieldDefenseBit | StatusWaitsBit));
		Look.bIsFieldDefense = (State.Status & StatusFieldDefenseBit) != 0;
		Look.bIsWaiting = (State.Status & StatusWaitsBit) != 0;
		Look.Progress = State.Progress / 255.f;
		Look.VeterancyLevel = static_cast<int32>(State.LevelPlusOne) - 1;
		Copy.NetCopy_ApplyLook(Look);
		return Copy.NetCopy_ApplyHQSlot(State.Extra);
	}

	double ReadWreck(const AAircraftWreckActor& Wreck, const FRTSNetRuntimeActorReadContext& Context,
	                 FRTSNetRuntimeActorState& OutState)
	{
		UGeometryCollectionComponent* const Pieces = Wreck.GetGeometryCollectionComponent();
		const UGeometryCollection* const Collection = IsValid(Pieces) ? Pieces->GetRestCollection() : nullptr;
		if (Collection != nullptr && Context.Paths.GetNumber && Context.PathNumbers != nullptr)
		{
			const uint32 CollectionNumber = Context.Paths.GetNumber(Collection->GetPathName());
			Context.PathNumbers->Add(CollectionNumber);
			uint8 NumberBytes[FRTSNetUnitIdWire::MaxBytes];
			FRTSNetUnitId Number;
			Number.Value = CollectionNumber;
			OutState.Extra.Append(NumberBytes, FRTSNetUnitIdWire::Write(Number, NumberBytes));
			Wreck.NetAppendCrashSource(OutState.Extra);
		}
		// Carried by the falling aircraft until it lets its last piece go.
		OutState.bIsMoving = Wreck.GetHasHeldPieces();
		return OutState.bIsMoving ? FallReadSeconds : 0.0;
	}

	bool ApplyWreck(AAircraftWreckActor& Copy, const FRTSNetRuntimeActorState& State,
	                const FRTSNetRuntimeActorApplyContext& Context)
	{
		if (Copy.GetPieceCount() <= 0)
		{
			FRTSNetUnitId Number;
			int32 NumNumberBytes = 0;
			if (not FRTSNetUnitIdWire::TryRead(State.Extra.GetData(), State.Extra.Num(), Number, NumNumberBytes)
				|| not Context.Paths.FindLoaded)
			{
				return true;
			}
			UGeometryCollection* const Collection =
				Cast<UGeometryCollection>(Context.Paths.FindLoaded(static_cast<uint32>(Number.Value)));
			if (Collection == nullptr)
			{
				return false;
			}
			if (State.bIsMoving)
			{
				Copy.StartCarried(Collection, WreckCopyLifeSeconds, 0.f);
				Copy.NetCopy_BindCrashSource(State.Extra);
				return true;
			}
			Copy.BreakUp(Collection, FVector::ZeroVector, 0.f, WreckCopyScatterSpeed, WreckCopyLifeSeconds);
			return true;
		}
		if (State.bIsMoving)
		{
			Copy.NetCopy_BindCrashSource(State.Extra);
			return true;
		}
		if (not Copy.GetHasHeldPieces())
		{
			return true;
		}
		if (Copy.NetCopy_GetIsStagedHere())
		{
			// It comes apart from the nose back by itself, a moment behind the host.
			return true;
		}
		// The host's wreck hit the ground and came apart: so does the copy, all of it at once.
		for (int32 PieceIndex = 0; PieceIndex < Copy.GetPieces().Num(); ++PieceIndex)
		{
			Copy.ReleasePiece(PieceIndex, FVector::ZeroVector, FVector::ZeroVector);
		}
		return true;
	}

	double ReadTrench(const ARTSFieldTrench& Trench, FRTSNetRuntimeActorState& OutState)
	{
		TArray<FRTSNetLinePiece> Pieces;
		const bool bHidesPlanned = Trench.NetCopy_ReadPieces(Pieces);
		const uint8 Header = static_cast<uint8>(Trench.GetKit()) | (bHidesPlanned ? TrenchHidePlannedBit : 0);
		FRTSNetLinePieceWire::Write(Pieces, Header, OutState.Extra);
		OutState.OwningPlayer = static_cast<uint8>(FMath::Clamp(Trench.GetOwningPlayer(), 0, 255));
		return Trench.GetHasUnbuiltPieces() ? LineBuildingReadSeconds : LineStandingReadSeconds;
	}

	double ReadBarrierLine(const ARTSBarbedWireLine& Line, FRTSNetRuntimeActorState& OutState)
	{
		TArray<FRTSNetLinePiece> Pieces;
		Line.NetCopy_ReadPieces(Pieces);
		FRTSNetLinePieceWire::Write(Pieces, 0, OutState.Extra);
		OutState.OwningPlayer = static_cast<uint8>(FMath::Clamp(Line.GetOwningPlayer(), 0, 255));
		return Line.GetBuiltPieceCount() < Line.GetPieceCount() ? LineBuildingReadSeconds : LineStandingReadSeconds;
	}

	double ReadFollower(const AActor& Actor, const FRTSNetRuntimeActorReadContext& Context,
	                    FRTSNetRuntimeActorState& State)
	{
		// Falls or flies until it destroys itself: followed all its life.
		State.bIsMoving = true;
		if (const auto* Glider = Cast<AGliderTankDelivery>(&Actor))
		{
			Glider->NetCopy_ReadPhase(State);
			State.bIsHidden = Actor.IsHidden() || (FRTSPlayers::IsHostileToHuman(State.OwningPlayer)
				&& not FRTSNetFeedback::Allowed(&Actor));
			return FallReadSeconds;
		}
		if (const auto* const RailCar = Cast<AShieldRailCar>(&Actor))
		{
			State.bIsMoving = RailCar->GetIsDriving();
			State.Status = RailCar->NetCopy_ReadBoom();
			WriteLooks(Actor, false, Context, State);
			return FallReadSeconds;
		}
		const auto* const Crate = Cast<AParachutedResourcePayload>(&Actor);
		const auto* const Mine = Cast<AAirDroppedMine>(&Actor);
		if ((Crate && Crate->NetGetFallsByAbility()) || (Mine && Mine->NetGetFallsByAbility()))
		{
			// The client drops its own from the ability's message; a followed copy would be a second one.
			State.bIsHidden = true;
			return FallReadSeconds;
		}
		WriteLooks(Actor, false, Context, State);
		return FallReadSeconds;
	}

	bool ApplyFollower(AActor& Copy, const FRTSNetRuntimeActorState& State, const FRTSNetRuntimeActorApplyContext& Context)
	{
		if (auto* const RailCar = Cast<AShieldRailCar>(&Copy))
		{
			RailCar->NetCopy_ShowBoom(State.Status);
		}
		auto* const Glider = Cast<AGliderTankDelivery>(&Copy);
		return Glider ? Glider->NetCopy_ShowPhase(State) : ApplyLooks(Copy, State, Context);
	}

	double ReadPosition(const ARTSTrenchModification& Position, const FRTSNetRuntimeActorReadContext& Context,
	                    FRTSNetRuntimeActorState& State)
	{
		Position.NetCopy_ReadPosition(Context.ParentId, State);
		State.bIsHidden = State.Extra.IsEmpty() || not FRTSNetRuntimeActorKinds::CanSendPosition(Position);
		return ConstructionReadSeconds;
	}

	void DisableInteractions(AActor& Copy)
	{
		Copy.SetActorEnableCollision(false);
		Copy.SetCanBeDamaged(false);
		TInlineComponentArray<UPrimitiveComponent*> Components;
		Copy.GetComponents<UPrimitiveComponent>(Components, true);
		for (UPrimitiveComponent* const Component : Components)
		{
			Component->SetGenerateOverlapEvents(false);
			Component->SetCanEverAffectNavigation(false);
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}

	bool ApplyPosition(AActor& Copy, const FRTSNetRuntimeActorState& State, const FRTSNetRuntimeActorApplyContext& Context)
	{
		const bool bReady = CastChecked<ARTSTrenchModification>(&Copy)->NetCopy_ShowPosition(Context, State);
		DisableInteractions(Copy);
		return bReady;
	}

	bool ApplyPlannedSite(AActor& Copy, const FRTSNetRuntimeActorState& State, const FRTSNetRuntimeActorApplyContext& Context)
	{
		if (not ApplyLooks(Copy, State, Context))
		{
			return false;
		}
		// The looks carry the first material only, and a planned site wears the same one on every slot.
		UStaticMeshComponent* const Mesh = CastChecked<AStaticPreviewMesh>(&Copy)->GetPreviewMeshComponent();
		for (int32 Slot = 1; IsValid(Mesh) && Slot < Mesh->GetNumMaterials(); ++Slot)
		{
			Mesh->SetMaterial(Slot, Mesh->GetMaterial(0));
		}
		return true;
	}

	/** @brief A turret stands still, except on a rail car. */
	double ReadTurret(const AActor& Turret, FRTSNetRuntimeActorState& State)
	{
		const auto* const RailCar = Cast<AShieldRailCar>(Turret.GetAttachParentActor());
		State.bIsMoving = RailCar != nullptr && RailCar->GetIsDriving();
		return RailCar != nullptr ? FallReadSeconds : 0.0;
	}

	/** @return Whether a copy of this kind is only looked at: the host alone checks and reserves its place. */
	bool GetIsShownOnly(const AActor& Copy, const ERTSNetRuntimeActorKind Kind)
	{
		return Kind == ERTSNetRuntimeActorKind::CargoTrain || Kind == ERTSNetRuntimeActorKind::TrenchPosition
			|| Kind == ERTSNetRuntimeActorKind::PlannedSite || Copy.IsA<AGliderTankDelivery>();
	}

	void SetOwner(AActor& Copy, const uint8 OwningPlayer)
	{
		URTSComponent* const RTSComponent = Copy.FindComponentByClass<URTSComponent>();
		if (IsValid(RTSComponent) && (OwningPlayer != 0 || FRTSPlayers::HasMatchRoles()) && RTSComponent->GetOwningPlayer() != OwningPlayer)
		{
			RTSComponent->SetOwningPlayerRuntime(OwningPlayer);
		}
	}
}

ERTSNetRuntimeActorKind FRTSNetRuntimeActorKinds::ClassifySpawned(const AActor& Actor)
{
	using namespace RTSNetRuntimeActorKindsPrivate;
	if (Actor.IsNetStartupActor() || Actor.GetIsReplicated() || Actor.ActorHasTag(FRTSNetPoolSlots::CrystalTag())
		|| Actor.ActorHasTag(FRTSSeededMapRoll::SeededSpawnTag()))
	{
		return ERTSNetRuntimeActorKind::None;
	}
	// What an expansion spawned onto itself: the client's copy of the expansion spawns its own.
	const ABuildingExpansion* const ParentExpansion = Cast<ABuildingExpansion>(Actor.GetAttachParentActor());
	if (ParentExpansion != nullptr && ParentExpansion->NetCopy_GetIsBuildingAttachment(Actor))
	{
		return ERTSNetRuntimeActorKind::None;
	}
	const UClass* const Class = Actor.GetClass();
	if (Class->IsChildOf(ABuildingExpansion::StaticClass()))
	{
		return ERTSNetRuntimeActorKind::BuildingExpansion;
	}
	if (Class->IsChildOf(AStandaloneTurret::StaticClass()))
	{
		return ERTSNetRuntimeActorKind::StandaloneTurret;
	}
	if (Class->IsChildOf(AShieldRailNetPart::StaticClass()))
	{
		return ERTSNetRuntimeActorKind::ShieldRailPart;
	}
	if (Class->IsChildOf(ADigInWall::StaticClass()))
	{
		return ERTSNetRuntimeActorKind::DigInWall;
	}
	if (Class->IsChildOf(ATeamWeaponDigInWall::StaticClass()))
	{
		return ERTSNetRuntimeActorKind::TeamWeaponDigInWall;
	}
	if (Class->IsChildOf(ARollingShield::StaticClass()))
	{
		return ERTSNetRuntimeActorKind::RollingShield;
	}
	if (Class->IsChildOf(APurpleDeathTarget::StaticClass()))
	{
		return ERTSNetRuntimeActorKind::PurpleDeathTarget;
	}
	if (Class->IsChildOf(AFieldConstruction::StaticClass()))
	{
		return ERTSNetRuntimeActorKind::FieldConstruction;
	}
	if (Class->IsChildOf(AItemsMaster::StaticClass()))
	{
		return ERTSNetRuntimeActorKind::Pickup;
	}
	if (Class->IsChildOf(AScavengeableObject::StaticClass()) || Class->IsChildOf(ACPPResourceMaster::StaticClass()))
	{
		return ERTSNetRuntimeActorKind::Scavengeable;
	}
	if (Class->IsChildOf(AAircraftWreckActor::StaticClass()))
	{
		return ERTSNetRuntimeActorKind::AircraftWreck;
	}
	if (Class->IsChildOf(ASovietCargoTrain::StaticClass()))
	{
		return ERTSNetRuntimeActorKind::CargoTrain;
	}
	if (Class->IsChildOf(AWallGate::StaticClass()))
	{
		return ERTSNetRuntimeActorKind::WallGate;
	}
	if (Class->IsChildOf(AStaticPreviewMesh::StaticClass()))
	{
		return ERTSNetRuntimeActorKind::PlannedSite;
	}
	if (const auto* Position = Cast<ARTSTrenchModification>(&Actor))
	{
		return Position->GetIsPreview() ? ERTSNetRuntimeActorKind::None : ERTSNetRuntimeActorKind::TrenchPosition;
	}
	if (GetIsFollowerClass(*Class))
	{
		return ERTSNetRuntimeActorKind::Follower;
	}
	return ERTSNetRuntimeActorKind::None;
}

bool FRTSNetRuntimeActorKinds::GetIsClassOfKind(const UClass& Class, const ERTSNetRuntimeActorKind Kind)
{
	using namespace RTSNetRuntimeActorKindsPrivate;
	switch (Kind)
	{
	case ERTSNetRuntimeActorKind::BuildingExpansion: return Class.IsChildOf(ABuildingExpansion::StaticClass());
	case ERTSNetRuntimeActorKind::StandaloneTurret: return Class.IsChildOf(AStandaloneTurret::StaticClass());
	case ERTSNetRuntimeActorKind::ShieldRailPart: return Class.IsChildOf(AShieldRailNetPart::StaticClass());
	case ERTSNetRuntimeActorKind::DigInWall: return Class.IsChildOf(ADigInWall::StaticClass());
	case ERTSNetRuntimeActorKind::TeamWeaponDigInWall: return Class.IsChildOf(ATeamWeaponDigInWall::StaticClass());
	case ERTSNetRuntimeActorKind::FieldConstruction: return Class.IsChildOf(AFieldConstruction::StaticClass());
	case ERTSNetRuntimeActorKind::Pickup: return Class.IsChildOf(AItemsMaster::StaticClass());
	case ERTSNetRuntimeActorKind::Scavengeable:
		return Class.IsChildOf(AScavengeableObject::StaticClass()) || Class.IsChildOf(ACPPResourceMaster::StaticClass());
	case ERTSNetRuntimeActorKind::AircraftWreck: return Class.IsChildOf(AAircraftWreckActor::StaticClass());
	case ERTSNetRuntimeActorKind::FieldTrench: return Class.IsChildOf(ARTSFieldTrench::StaticClass());
	case ERTSNetRuntimeActorKind::BarrierLine: return Class.IsChildOf(ARTSBarbedWireLine::StaticClass());
	case ERTSNetRuntimeActorKind::Follower: return GetIsFollowerClass(Class);
	case ERTSNetRuntimeActorKind::CargoTrain: return Class.IsChildOf(ASovietCargoTrain::StaticClass());
	case ERTSNetRuntimeActorKind::TrenchPosition: return Class.IsChildOf(ARTSTrenchModification::StaticClass());
	case ERTSNetRuntimeActorKind::PlannedSite: return Class.IsChildOf(AStaticPreviewMesh::StaticClass());
	case ERTSNetRuntimeActorKind::WallGate: return Class.IsChildOf(AWallGate::StaticClass());
	case ERTSNetRuntimeActorKind::RollingShield: return Class.IsChildOf(ARollingShield::StaticClass());
	case ERTSNetRuntimeActorKind::PurpleDeathTarget: return Class.IsChildOf(APurpleDeathTarget::StaticClass());
	// Whatever a death left: any actor class, but never one that plays or thinks.
	case ERTSNetRuntimeActorKind::Remnant:
		return Class.IsChildOf(AActor::StaticClass()) && not Class.IsChildOf(APawn::StaticClass())
			&& not Class.IsChildOf(AController::StaticClass()) && not Class.IsChildOf(AInfo::StaticClass());
	default: return false;
	}
}

double FRTSNetRuntimeActorKinds::ReadState(const AActor& Actor, const ERTSNetRuntimeActorKind Kind,
                                           const FRTSNetRuntimeActorReadContext& Context, FRTSNetRuntimeActorState& OutState)
{
	using namespace RTSNetRuntimeActorKindsPrivate;
	OutState = FRTSNetRuntimeActorState();
	FRTSNetRuntimeActorWire::SetTransform(OutState, Actor.GetActorTransform());
	const int32 OwningPlayer = FRTSPlayers::GetOwningPlayerOfActor(&Actor);
	OutState.OwningPlayer = static_cast<uint8>(FMath::Clamp(OwningPlayer, 0, 255));
	switch (Kind)
	{
	case ERTSNetRuntimeActorKind::BuildingExpansion:
		return ReadExpansion(*CastChecked<ABuildingExpansion>(&Actor), OutState);
	case ERTSNetRuntimeActorKind::StandaloneTurret:
		return ReadTurret(Actor, OutState);
	case ERTSNetRuntimeActorKind::ShieldRailPart:
		OutState.Extra = CastChecked<AShieldRailNetPart>(&Actor)->GetBytes();
		OutState.OwningPlayer = static_cast<uint8>(FMath::Clamp(CastChecked<AShieldRailNetPart>(&Actor)->GetOwningPlayer(), 0, 255));
		return 0.0;
	case ERTSNetRuntimeActorKind::DigInWall:
		// The mesh it picked, and the construction material while it is built.
		WriteLooks(Actor, true, Context, OutState);
		CastChecked<ADigInWall>(&Actor)->NetCopy_ReadBuild(OutState.Status, OutState.Progress);
		return 0.0;
	case ERTSNetRuntimeActorKind::TeamWeaponDigInWall:
		{
			// Rises out of the ground while the crew digs.
			WriteLooks(Actor, false, Context, OutState);
			const ATeamWeaponDigInWall* const Wall = CastChecked<ATeamWeaponDigInWall>(&Actor);
			OutState.Progress = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(Wall->GetBuildProgress() * 255.f), 0, 255));
			return Wall->GetIsBuilt() ? 0.0 : ConstructionReadSeconds;
		}
	case ERTSNetRuntimeActorKind::FieldConstruction:
		{
			WriteLooks(Actor, false, Context, OutState);
			// A mine laid out of sight of its enemies has its mesh hidden (AFieldMine::ConcealMine).
			const UStaticMeshComponent* const Mesh = Actor.FindComponentByClass<UStaticMeshComponent>();
			const bool bIsConcealed = Actor.IsA(AFieldMine::StaticClass()) && Mesh != nullptr && Mesh->bHiddenInGame;
			OutState.Status = bIsConcealed || Context.bIsConcealedFromOthers ? StatusConcealedBit : 0;
			return 0.0;
		}
	case ERTSNetRuntimeActorKind::Remnant:
		WriteLooks(Actor, false, Context, OutState);
		OutState.Status = FRTSNetWreckWire::Append(Actor, OutState.Extra) ? 1 : 0;
		OutState.bIsMoving = Context.AgeSeconds < RemnantSettleSeconds;
		return OutState.bIsMoving ? RemnantReadSeconds : 0.0;
	case ERTSNetRuntimeActorKind::AircraftWreck:
		return ReadWreck(*CastChecked<AAircraftWreckActor>(&Actor), Context, OutState);
	case ERTSNetRuntimeActorKind::FieldTrench:
		return ReadTrench(*CastChecked<ARTSFieldTrench>(&Actor), OutState);
	case ERTSNetRuntimeActorKind::BarrierLine:
		return ReadBarrierLine(*CastChecked<ARTSBarbedWireLine>(&Actor), OutState);
	case ERTSNetRuntimeActorKind::Follower:
		return ReadFollower(Actor, Context, OutState);
	case ERTSNetRuntimeActorKind::CargoTrain:
		CastChecked<ASovietCargoTrain>(&Actor)->NetCopy_ReadCars(Context, OutState);
		OutState.bIsHidden = OutState.Extra.IsEmpty();
		return ASovietCargoTrain::NetSampleSeconds;
	case ERTSNetRuntimeActorKind::TrenchPosition:
		return ReadPosition(*CastChecked<ARTSTrenchModification>(&Actor), Context, OutState);
	case ERTSNetRuntimeActorKind::PlannedSite:
		WriteLooks(Actor, true, Context, OutState);
		// The truck hides it once the building rises there.
		OutState.bIsHidden = Actor.IsHidden();
		return LineBuildingReadSeconds;
	case ERTSNetRuntimeActorKind::Pickup:
	case ERTSNetRuntimeActorKind::Scavengeable:
	case ERTSNetRuntimeActorKind::RollingShield:
		WriteLooks(Actor, false, Context, OutState);
		return ReadCargoPack(Actor, OutState);
	default:
		return 0.0;
	}
}

void FRTSNetRuntimeActorKinds::PrepareCopy(AActor& Copy, const ERTSNetRuntimeActorKind Kind,
                                           const FRTSNetRuntimeActorState& State)
{
	// Before BeginPlay: collision, selection and the unit lists are set up there for the owner of that moment.
	if (RTSNetRuntimeActorKindsPrivate::GetIsShownOnly(Copy, Kind))
	{
		Copy.SetActorEnableCollision(false);
		Copy.SetCanBeDamaged(false);
	}
	RTSNetRuntimeActorKindsPrivate::SetOwner(Copy, State.OwningPlayer);
}

void FRTSNetRuntimeActorKinds::SettleCopy(AActor& Copy, const ERTSNetRuntimeActorKind Kind)
{
	if (RTSNetRuntimeActorKindsPrivate::GetIsShownOnly(Copy, Kind))
	{
		Copy.SetActorTickEnabled(false);
		RTSNetRuntimeActorKindsPrivate::DisableInteractions(Copy);
		return;
	}
	if (Kind == ERTSNetRuntimeActorKind::Follower || Kind == ERTSNetRuntimeActorKind::TeamWeaponDigInWall)
	{
		// Its fall or its rise is the host's: the copy is moved and shown, it never moves, lands, delivers or
		// finishes building by itself.
		Copy.SetActorTickEnabled(false);
		return;
	}
	if (Kind != ERTSNetRuntimeActorKind::Remnant)
	{
		return;
	}
	// A wreck that simulates would roll its own way; the copy lies where the host's lies.
	TInlineComponentArray<UPrimitiveComponent*> Components(&Copy);
	for (UPrimitiveComponent* const Component : Components)
	{
		if (Component->IsSimulatingPhysics())
		{
			Component->SetSimulatePhysics(false);
		}
	}
}

bool FRTSNetRuntimeActorKinds::ApplyState(AActor& Copy, const ERTSNetRuntimeActorKind Kind,
                                          const FRTSNetRuntimeActorState& State,
                                          const FRTSNetRuntimeActorState* const PreviousState,
                                          const FRTSNetRuntimeActorApplyContext& Context)
{
	using namespace RTSNetRuntimeActorKindsPrivate;
	if (Context.bIsFirstState || (PreviousState != nullptr && PreviousState->OwningPlayer != State.OwningPlayer))
	{
		SetOwner(Copy, State.OwningPlayer);
	}
	switch (Kind)
	{
	case ERTSNetRuntimeActorKind::BuildingExpansion:
		return ApplyExpansion(*CastChecked<ABuildingExpansion>(&Copy), State, PreviousState);
	case ERTSNetRuntimeActorKind::AircraftWreck:
		return ApplyWreck(*CastChecked<AAircraftWreckActor>(&Copy), State, Context);
	case ERTSNetRuntimeActorKind::ShieldRailPart:
		CastChecked<AShieldRailNetPart>(&Copy)->NetCopy_SetBytes(State.OwningPlayer, State.Extra);
		return true;
	case ERTSNetRuntimeActorKind::FieldTrench:
		{
			TArray<FRTSNetLinePiece> Pieces;
			uint8 Header = 0;
			if (FRTSNetLinePieceWire::TryRead(State.Extra.GetData(), State.Extra.Num(), Pieces, Header))
			{
				CastChecked<ARTSFieldTrench>(&Copy)->NetCopy_ShowPieces(
					Pieces, static_cast<EFieldTrenchKit>(Header & ~TrenchHidePlannedBit), (Header & TrenchHidePlannedBit) != 0,
					State.OwningPlayer);
			}
			return true;
		}
	case ERTSNetRuntimeActorKind::BarrierLine:
		{
			TArray<FRTSNetLinePiece> Pieces;
			uint8 Header = 0;
			if (FRTSNetLinePieceWire::TryRead(State.Extra.GetData(), State.Extra.Num(), Pieces, Header))
			{
				CastChecked<ARTSBarbedWireLine>(&Copy)->NetCopy_ShowPieces(Pieces, State.OwningPlayer);
			}
			return true;
		}
	case ERTSNetRuntimeActorKind::FieldConstruction:
		{
			const bool bAllApplied = ApplyLooks(Copy, State, Context);
			AFieldMine* const Mine = Cast<AFieldMine>(&Copy);
			const bool bIsToldConcealed = (State.Status & StatusConcealedBit) != 0;
			if (Mine != nullptr && bIsToldConcealed && Context.LocalPlayer != State.OwningPlayer)
			{
				Mine->ConcealMine();
			}
			return bAllApplied;
		}
	case ERTSNetRuntimeActorKind::DigInWall:
		CastChecked<ADigInWall>(&Copy)->NetCopy_ShowBuild(State.Status, State.Progress);
		if (State.Status == 0)
		{
			CastChecked<ADigInWall>(&Copy)->NetCopy_ShowBuilt();
		}
		return ApplyLooks(Copy, State, Context);
	case ERTSNetRuntimeActorKind::Scavengeable:
		ApplyCargoPack(Copy, State);
		return ApplyLooks(Copy, State, Context);
	case ERTSNetRuntimeActorKind::Follower:
		return ApplyFollower(Copy, State, Context);
	case ERTSNetRuntimeActorKind::CargoTrain:
		return CastChecked<ASovietCargoTrain>(&Copy)->NetCopy_ShowCars(Context, State);
	case ERTSNetRuntimeActorKind::TrenchPosition:
		return ApplyPosition(Copy, State, Context);
	case ERTSNetRuntimeActorKind::PlannedSite:
		return ApplyPlannedSite(Copy, State, Context);
	case ERTSNetRuntimeActorKind::StandaloneTurret:
	case ERTSNetRuntimeActorKind::WallGate:
	case ERTSNetRuntimeActorKind::PurpleDeathTarget:
		return true;
	case ERTSNetRuntimeActorKind::Remnant:
		return ApplyLooks(Copy, State, Context, State.Status == 1);
	default:
		return ApplyLooks(Copy, State, Context);
	}
}

void FRTSNetRuntimeActorKinds::MoveCopy(AActor& Copy, const ERTSNetRuntimeActorKind Kind, const FTransform& Transform)
{
	if (Kind == ERTSNetRuntimeActorKind::AircraftWreck)
	{
		AAircraftWreckActor* const Wreck = CastChecked<AAircraftWreckActor>(&Copy);
		if (Wreck->GetHasHeldPieces() && not Wreck->NetCopy_GetIsStagedHere())
		{
			// Waits by itself until the pieces' physics exists.
			Wreck->FollowTransform(Transform);
		}
		// Loose pieces lie where they fell: the actor is not moved under them.
		return;
	}
	Copy.SetActorTransform(Transform, false, nullptr, ETeleportType::TeleportPhysics);
}

void FRTSNetRuntimeActorKinds::PrepareRemoval(AActor& Copy, const ERTSNetRuntimeActorKind Kind)
{
	if (Kind == ERTSNetRuntimeActorKind::BuildingExpansion)
	{
		URTSSalePresentation::BeforeRemoval(Copy);
		CastChecked<ABuildingExpansion>(&Copy)->NetCopy_PrepareRemoval();
		return;
	}
	if (Kind == ERTSNetRuntimeActorKind::TrenchPosition)
	{
		CastChecked<ARTSTrenchModification>(&Copy)->NetCopy_Unlink();
		return;
	}
	if (Kind != ERTSNetRuntimeActorKind::StandaloneTurret)
	{
		return;
	}
	// A standalone turret leaves the unit manager's lists only in its death code, which a removed copy never
	// runs: the same call is made here, and nothing else of that code.
	const URTSComponent* const RTSComponent = Copy.FindComponentByClass<URTSComponent>();
	if (IsValid(RTSComponent) && RTSComponent->GetAddToGameState())
	{
		RTSComponent->DeregisterFromGameState();
	}
}

bool FRTSNetRuntimeActorKinds::AdvanceCopy(AActor& Copy, const ERTSNetRuntimeActorKind Kind, const float DeltaSeconds)
{
	if (Kind == ERTSNetRuntimeActorKind::CargoTrain)
	{
		return CastChecked<ASovietCargoTrain>(&Copy)->NetCopy_Advance(DeltaSeconds);
	}
	if (auto* const Glider = Cast<AGliderTankDelivery>(&Copy))
	{
		return Glider->NetCopy_SpinProps(DeltaSeconds);
	}
	if (Kind == ERTSNetRuntimeActorKind::FieldTrench)
	{
		return CastChecked<ARTSFieldTrench>(&Copy)->NetCopy_Advance(DeltaSeconds);
	}
	if (Kind == ERTSNetRuntimeActorKind::BarrierLine)
	{
		return CastChecked<ARTSBarbedWireLine>(&Copy)->NetCopy_Advance(DeltaSeconds);
	}
	return false;
}

bool FRTSNetRuntimeActorKinds::CanSendPosition(const AActor& Actor)
{
	const auto* const Position = Cast<ARTSTrenchModification>(&Actor);
	return IsValid(Position) && not Position->IsHidden()
		&& (FRTSPlayers::IsHumanPlayer(Position->GetOwningPlayerOfPosition()) || FRTSNetFeedback::Allowed(Position));
}

// WeaponMounts addresses a child turret directly unless its parent is a tank or expansion.
// Use the position's one lifetime for both polling the gun and resolving its bursts.
AActor* FRTSNetRuntimeActorKinds::EventTarget(AActor* Actor)
{
	const auto* const Position = Cast<ARTSTrenchModification>(Actor);
	if (IsValid(Position) && IsValid(Position->GetGun()))
	{
		return Position->GetGun();
	}
	return Actor;
}

const AActor& FRTSNetRuntimeActorKinds::AddressOwner(const AActor& Actor)
{
	const auto* const Position = Cast<ARTSTrenchModification>(Actor.GetParentActor());
	if (IsValid(Position) && Position->GetGun() == &Actor)
	{
		return *Position;
	}
	return Actor;
}

void FRTSNetRuntimeActorKinds::Proof(const AActor& Actor, const FRTSNetRuntimeActorState& State,
                                    const FRTSNetRuntimeActorState* Previous)
{
	// A new place alone does not change the phase the player sees.
	if (not FRTSNetCues::GetIsProofOn() || (Previous && Previous->Status == State.Status
		&& Previous->Progress == State.Progress && Previous->OwningPlayer == State.OwningPlayer))
	{
		return;
	}
	if (Actor.IsA<ASovietCargoTrain>())
	{
		FRTSNetCues::Proof(&Actor, TEXT("cargo_train"), FString::Printf(TEXT("%d/%d"), State.Status, State.Progress));
		return;
	}
	if (Actor.IsA<ARTSTrenchModification>())
	{
		FRTSNetCues::Proof(&Actor, TEXT("trench_position"), FString::Printf(TEXT("%d/%d"), State.OwningPlayer, State.Status));
		return;
	}
	if (Actor.IsA<AGliderTankDelivery>())
	{
		FRTSNetCues::Proof(&Actor, TEXT("glider"), FString::Printf(TEXT("%d/%d"), State.Status, State.Progress));
	}
}
