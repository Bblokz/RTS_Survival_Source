#include "FRTS_FactionFlags.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"

#include "Components/ChildActorComponent.h"
#include "Components/MeshComponent.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlayerStart.h"
#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirector.h"
#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirectorPlayersSubsystem.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

#include "RTS_Survival/FactionSystem/FactionSelection/FactionPlayerController.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

int32 FRTS_FactionFlags::FlagPrimitiveDataIndex = 0;
int32 FRTS_FactionFlags::BreakThroughFactionAtlasIndex= 1;
int32 FRTS_FactionFlags::StrikeDivisionFactionAtlasIndex= 0;
int32 FRTS_FactionFlags::SovietFactionAtlasIndex= 2;
int32 FRTS_FactionFlags::ItalianFactionAtlasIndex= 3;
int32 FRTS_FactionFlags::ForgeDirectorAtlasIndex = 4;
int32 FRTS_FactionFlags::HarvestDirectorAtlasIndex = 5;

namespace FactionFlagsPrivate
{
	// The mask every flag material reads (MF_TeamColor_Logo); its presence marks a material as a flag.
	const FName EmblemMaskParameter(TEXT("EmblemMask"));
}

void FRTS_FactionFlags::SetupFactionFlagsForActorPrimitives(AActor* ActorToSetDataOn)
{
	if (!IsValid(ActorToSetDataOn))
	{
		return;
	}
	URTSComponent* RTSComp = Cast<URTSComponent>( ActorToSetDataOn->GetComponentByClass(URTSComponent::StaticClass()));
	if (!IsValid(RTSComp))
	{
		return;
	}
	const int32 Owner = RTSComp->GetOwningPlayer();
	const ERTSFaction Faction = FRTSPlayerStates::FactionFor(ActorToSetDataOn, Owner);
	const int32 FactionFlagAtlasIndex = GetFlagIndexOfOwner(ActorToSetDataOn, Faction, Owner);
	
	// Start the recursive tree check on the main vehicle
	SetFlagOnActorAndAllChildren(ActorToSetDataOn, FactionFlagAtlasIndex);
}

void FRTS_FactionFlags::SetupFactionFlagsForOwner(const AActor& Actor, const int32 OwningPlayer)
{
	if (not FRTSPlayers::IsHumanPlayer(OwningPlayer))
	{
		SetFlagOnActorAndAllChildren(&Actor, GetFlagIndexOfDirector(GetDirectorOfPlayer(&Actor, OwningPlayer)));
		return;
	}
	// A test map without a chosen faction, where asking for it is reported as an error.
	const URTSGameInstance* const GameInstance = Cast<URTSGameInstance>(Actor.GetGameInstance());
	if (not FRTSPlayers::HasMatchRoles() && not (IsValid(GameInstance) && GameInstance->GetHasPlayerFaction()))
	{
		return;
	}
	const ERTSFaction Faction = FRTSPlayerStates::FactionFor(&Actor, OwningPlayer);
	if (Faction == ERTSFaction::NotInitialised)
	{
		// A guest that does not know the seats yet.
		return;
	}
	SetFlagOnActorAndAllChildren(&Actor, GetFlagIndexOfOwner(&Actor, Faction, OwningPlayer));
}

void FRTS_FactionFlags::RefreshFactionFlagsOfPlayer(const UWorld& World, const int32 OwningPlayer)
{
	if (FRTSPlayers::IsHumanPlayer(OwningPlayer))
	{
		return;
	}
	const int32 FlagIndex = GetFlagIndexOfDirector(GetDirectorOfPlayer(&World, OwningPlayer));
	for (TActorIterator<ATankMaster> TankIterator(&World); TankIterator; ++TankIterator)
	{
		const URTSComponent* const RTSComponent = TankIterator->FindComponentByClass<URTSComponent>();
		if (IsValid(RTSComponent) && RTSComponent->GetOwningPlayer() == OwningPlayer)
		{
			SetFlagOnActorAndAllChildren(*TankIterator, FlagIndex);
		}
	}
	for (TActorIterator<ACPPTurretsMaster> TurretIterator(&World); TurretIterator; ++TurretIterator)
	{
		if (TurretIterator->GetOwningPlayer() == OwningPlayer)
		{
			SetFlagOnActorAndAllChildren(*TurretIterator, FlagIndex);
		}
	}
}

bool FRTS_FactionFlags::GetIsFlagMesh(const UMeshComponent& Mesh)
{
	for (int32 Slot = 0; Slot < Mesh.GetNumMaterials(); ++Slot)
	{
		const UMaterialInterface* const Material = Mesh.GetMaterial(Slot);
		UTexture* Mask = nullptr;
		if (IsValid(Material) && Material->GetTextureParameterValue(FactionFlagsPrivate::EmblemMaskParameter, Mask))
		{
			return true;
		}
	}
	return false;
}

void FRTS_FactionFlags::PaintFlagMesh(UMeshComponent& FlagMesh, const FLinearColor& TeamColor)
{
	FlagMesh.SetCustomPrimitiveDataVector4(FRTS_TeamColor::TeamColorPrimitiveDataIndex,
	                                       FVector4(TeamColor.R, TeamColor.G, TeamColor.B, TeamColor.A));
}

void FRTS_FactionFlags::PaintFlags(const AActor& Actor, const FLinearColor& TeamColor)
{
	constexpr bool bIncludeChildActors = true;
	Actor.ForEachComponent<UMeshComponent>(bIncludeChildActors, [&TeamColor](UMeshComponent* Mesh)
	{
		if (IsValid(Mesh) && GetIsFlagMesh(*Mesh))
		{
			PaintFlagMesh(*Mesh, TeamColor);
		}
	});
}

EEnemyDirector FRTS_FactionFlags::GetDirectorOfPlayer(const UObject* WorldContextObject, const int32 OwningPlayer)
{
	UWorld* const World = IsValid(WorldContextObject) ? WorldContextObject->GetWorld() : nullptr;
	if (not IsValid(World))
	{
		return EEnemyDirector::DirectorOfShield;
	}
	if (const auto* const Directors = World->GetSubsystem<UEnemyDirectorPlayersSubsystem>())
	{
		const EEnemyDirector OwnDirector = Directors->GetPlayerEnemyDirector(OwningPlayer);
		if (OwnDirector != EEnemyDirector::DirectorOfShield)
		{
			return OwnDirector;
		}
	}
	// Menus and test maps have no mission manager; that is not an error here.
	const TActorIterator<AMissionManager> Manager(World);
	return Manager ? Manager->GetEnemyDirector() : EEnemyDirector::DirectorOfShield;
}

int32 FRTS_FactionFlags::GetFlagIndexOfDirector(const EEnemyDirector Director)
{
	switch (Director)
	{
	case EEnemyDirector::DirectorOfForge: return ForgeDirectorAtlasIndex;
	case EEnemyDirector::DirectorOfHarvest: return HarvestDirectorAtlasIndex;
	default: return SovietFactionAtlasIndex;
	}
}

bool FRTS_FactionFlags::TryGetEmblemDirector(const UObject* WorldContextObject, const int32 OwningPlayer,
                                             EEnemyDirector& OutDirector)
{
	if (not FRTSPlayers::IsHumanPlayer(OwningPlayer))
	{
		OutDirector = GetDirectorOfPlayer(WorldContextObject, OwningPlayer);
		return true;
	}
	if (not ShieldRailPlayerStart::GetPlaysShieldRails(WorldContextObject))
	{
		return false;
	}
	OutDirector = EEnemyDirector::DirectorOfShield;
	return true;
}

int32 FRTS_FactionFlags::GetFlagIndexOfOwner(const UObject* WorldContextObject, const ERTSFaction Faction,
                                             const int32 OwningPlayer)
{
	EEnemyDirector Director = EEnemyDirector::DirectorOfShield;
	return TryGetEmblemDirector(WorldContextObject, OwningPlayer, Director)
		       ? GetFlagIndexOfDirector(Director)
		       : GetPrimitiveDataFlagIndexForFaction(Faction, OwningPlayer);
}

void FRTS_FactionFlags::SetFlagOnActorAndAllChildren(const AActor* TargetActor, const int32 FlagPrimitiveData)
{
	if (!IsValid(TargetActor))
	{
		return;
	}

	// TInlineComponentArray allocates on the CPU stack instead of the heap (very fast for RTS)
	TInlineComponentArray<UActorComponent*> Components(TargetActor);
	for (UActorComponent* EachComponent : Components)
	{
		if (!IsValid(EachComponent))
		{
			continue;
		}

		// 1. Process Primitives on this current actor level
		if (UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(EachComponent))
		{
			Primitive->SetCustomPrimitiveDataFloat(FRTS_FactionFlags::FlagPrimitiveDataIndex, static_cast<float>(FlagPrimitiveData));
			continue; 
		}

		// 2. Process Child Actors (Recursion ensures deeply nested actors work perfectly)
		if (UChildActorComponent* ChildActorComp = Cast<UChildActorComponent>(EachComponent))
		{
			AActor* ActorOfChild = ChildActorComp->GetChildActor();
			if (IsValid(ActorOfChild))
			{
				SetFlagOnActorAndAllChildren(ActorOfChild, FlagPrimitiveData);
			}
		}
	}
}


int32 FRTS_FactionFlags::GetPrimitiveDataFlagIndexForFaction(const ERTSFaction Faction, const int32 OwningPlayer)
{
	// AI and neutral vehicles use the Soviet atlas.
	if (not FRTSPlayers::IsHumanPlayer(OwningPlayer))
	{
		return FRTS_FactionFlags::SovietFactionAtlasIndex;
	}

	switch (Faction)
	{
	case ERTSFaction::GerBreakthroughDoctrine:
		return FRTS_FactionFlags::BreakThroughFactionAtlasIndex;	

	case ERTSFaction::GerStrikeDivision:
		return FRTS_FactionFlags::StrikeDivisionFactionAtlasIndex;

	case ERTSFaction::GerItalianFaction:
		return FRTS_FactionFlags::ItalianFactionAtlasIndex;

	case ERTSFaction::NotInitialised:
		RTSFunctionLibrary::ReportError("Not initialised faction attempted to get primitive data for flag index");
		return FRTS_FactionFlags::StrikeDivisionFactionAtlasIndex;
	}

	RTSFunctionLibrary::ReportError("Could not find the index of faction for the flag primitive data");
	return FRTS_FactionFlags::StrikeDivisionFactionAtlasIndex;
}
