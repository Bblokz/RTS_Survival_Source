// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/InheritableComponentHandler.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"

namespace RTSUnitOwnerSpawningPrivate
{
	void CollectComponentTemplates(UClass* UnitClass, TArray<UActorComponent*>& OutTemplates)
	{
		for (UClass* Class = UnitClass; Class != nullptr; Class = Class->GetSuperClass())
		{
			UBlueprintGeneratedClass* BlueprintClass = Cast<UBlueprintGeneratedClass>(Class);
			if (BlueprintClass == nullptr)
			{
				continue;
			}
			if (BlueprintClass->SimpleConstructionScript != nullptr)
			{
				for (const USCS_Node* Node : BlueprintClass->SimpleConstructionScript->GetAllNodes())
				{
					OutTemplates.Add(Node != nullptr ? Node->ComponentTemplate : nullptr);
				}
			}
			if (UInheritableComponentHandler* Handler = BlueprintClass->GetInheritableComponentHandler(false))
			{
				for (auto RecordIterator = Handler->CreateRecordIterator(); RecordIterator; ++RecordIterator)
				{
					OutTemplates.Add(RecordIterator->ComponentTemplate);
				}
			}
		}
	}

	// Blueprint-added RTS components copy their template at spawn; the template carries the owner until restored.
	void OverrideRTSComponentTemplateOwners(UClass* UnitClass, const uint8 OwningPlayer,
	                                        TArray<TPair<TWeakObjectPtr<UObject>, uint8>>& OutRestore)
	{
		const FByteProperty* OwnerProperty = FindFProperty<FByteProperty>(URTSComponent::StaticClass(), TEXT("OwningPlayer"));
		if (OwnerProperty == nullptr)
		{
			return;
		}
		TArray<UActorComponent*> Templates;
		CollectComponentTemplates(UnitClass, Templates);
		for (UActorComponent* Template : Templates)
		{
			if (not IsValid(Template) || not Template->IsA<URTSComponent>())
			{
				continue;
			}
			uint8* OwnerValue = OwnerProperty->ContainerPtrToValuePtr<uint8>(Template);
			OutRestore.Emplace(Template, *OwnerValue);
			*OwnerValue = OwningPlayer;
		}
	}

	// Some unit Blueprints (tracked tanks, assault tanks, trains) have an int variable of this name of their own;
	// their construction script copies it to the RTS component when it is not zero.
	const TCHAR* const ActorOwningPlayerVariableName = TEXT("OwningPlayer");

	/**
	 * @brief Gives the unit's own Blueprint owner variable the forced owner, so a construction script that copies
	 * that variable to the RTS component (and defaults it to a player) cannot undo the owner inside FinishSpawning.
	 * Does nothing for classes without such an int variable.
	 * @param Unit Deferred-spawned unit whose construction script has not run yet.
	 * @param OwningPlayer Player the unit is spawned for.
	 */
	void SetActorOwningPlayerVariable(AActor& Unit, const uint8 OwningPlayer)
	{
		// A Blueprint int is an FIntProperty; a variable of that name with another type is left alone.
		const FIntProperty* OwnerVariable = FindFProperty<FIntProperty>(Unit.GetClass(), ActorOwningPlayerVariableName);
		if (OwnerVariable == nullptr)
		{
			return;
		}
		OwnerVariable->SetPropertyValue_InContainer(&Unit, OwningPlayer);
	}

	void RestoreRTSComponentTemplateOwners(const TArray<TPair<TWeakObjectPtr<UObject>, uint8>>& Restore)
	{
		const FByteProperty* OwnerProperty = FindFProperty<FByteProperty>(URTSComponent::StaticClass(), TEXT("OwningPlayer"));
		for (const TPair<TWeakObjectPtr<UObject>, uint8>& Entry : Restore)
		{
			if (OwnerProperty != nullptr && Entry.Key.IsValid())
			{
				*OwnerProperty->ContainerPtrToValuePtr<uint8>(Entry.Key.Get()) = Entry.Value;
			}
		}
	}
	AActor* SpawnWithTemplateOwner(UWorld& World, UClass* UnitClass, const FTransform& Transform, const uint8 OwningPlayer,
	                               const ESpawnActorCollisionHandlingMethod CollisionHandling,
	                               TFunctionRef<void(AActor&)> BeforeFinishSpawning, const bool bOverrideOwner)
	{
		const bool bMatch = FRTSPlayers::HasMatchRoles();
		if (bMatch && not FRTSMatchSlots::ValidOwner(OwningPlayer))
		{
			return nullptr;
		}
		TArray<TPair<TWeakObjectPtr<UObject>, uint8>> TemplateOwnersToRestore;
		if (bOverrideOwner)
		{
			OverrideRTSComponentTemplateOwners(UnitClass, OwningPlayer, TemplateOwnersToRestore);
		}
		AActor* const Unit = World.SpawnActorDeferred<AActor>(UnitClass, Transform, nullptr, nullptr, CollisionHandling);
		if (not IsValid(Unit))
		{
			RestoreRTSComponentTemplateOwners(TemplateOwnersToRestore);
			return nullptr;
		}
		if (bOverrideOwner)
		{
			// Components the C++ class creates exist already; Blueprint-added ones took the template value above.
			if (URTSComponent* RTSComponent = Unit->FindComponentByClass<URTSComponent>())
			{
				RTSComponent->SetOwningPlayerRuntime(OwningPlayer);
			}
			// Before the construction script runs in FinishSpawning.
			SetActorOwningPlayerVariable(*Unit, OwningPlayer);
		}
		BeforeFinishSpawning(*Unit);
		if (bMatch && not IsValid(Unit))
		{
			RestoreRTSComponentTemplateOwners(TemplateOwnersToRestore);
			return nullptr;
		}
		Unit->FinishSpawning(Transform);
		if (bMatch && bOverrideOwner && IsValid(Unit))
		{
			FRTS_TeamColor::RefreshTeamColorForOwningPlayer(Unit, OwningPlayer);
		}
		RestoreRTSComponentTemplateOwners(TemplateOwnersToRestore);
		return Unit;
	}
}

AActor* FRTSUnitOwnerSpawning::SpawnHostDrivenCopy(UWorld& World, UClass* UnitClass, const FTransform& Transform,
                                                   const uint8 OwningPlayer, TFunctionRef<void(AActor&)> MarkCopy)
{
	if (not FRTSNetRole::GetIsConnectedClient(&World) || not IsValid(UnitClass))
	{
		return nullptr;
	}
	return RTSUnitOwnerSpawningPrivate::SpawnWithTemplateOwner(World, UnitClass, Transform, OwningPlayer,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn, MarkCopy, OwningPlayer != 0);
}

AActor* FRTSUnitOwnerSpawning::SpawnUnitForPlayer(UWorld& World, UClass* UnitClass, const FTransform& Transform,
                                                  const uint8 OwningPlayer,
                                                  const ESpawnActorCollisionHandlingMethod CollisionHandling)
{
	return SpawnUnitForPlayer(World, UnitClass, Transform, OwningPlayer, CollisionHandling, [](AActor&) {});
}

AActor* FRTSUnitOwnerSpawning::SpawnUnitForPlayer(UWorld& World, UClass* UnitClass, const FTransform& Transform,
                                                  const uint8 OwningPlayer,
                                                  const ESpawnActorCollisionHandlingMethod CollisionHandling,
                                                  TFunctionRef<void(AActor&)> BeforeFinishSpawning)
{
	using namespace RTSUnitOwnerSpawningPrivate;
	if (not IsValid(UnitClass))
	{
		return nullptr;
	}
	// A client spawns no unit of its own: units come from the host. Null is the answer for a class that cannot
	// be spawned.
	if (FRTSNetRole::GetIsConnectedClient(&World))
	{
		return nullptr;
	}
	AActor* const Unit = SpawnWithTemplateOwner(World, UnitClass, Transform, OwningPlayer, CollisionHandling,
	                                            BeforeFinishSpawning, true);
	APawn* Pawn = Cast<APawn>(Unit);
	if (IsValid(Pawn) && not IsValid(Pawn->GetController()))
	{
		Pawn->SpawnDefaultController();
	}
	return Unit;
}

int32 FRTSUnitOwnerSpawning::GetOwnerOverrideForAIPlayer(const int32 OwningPlayer)
{
	if (FRTSPlayers::HasMatchRoles())
	{
		// Ability callers also pass explicit human owners here. Enemy defaults are resolved at their source.
		return FRTSMatchSlots::ValidOwner(OwningPlayer) && OwningPlayer != RTSPlayers::NeutralOwner
			? OwningPlayer : FRTSMatchSlots::Soviet;
	}
	const bool bIsLaterAIPlayer = FRTSPlayers::IsValidAIPlayer(OwningPlayer)
		&& OwningPlayer != RTSPlayers::FirstAIPlayer;
	return bIsLaterAIPlayer ? OwningPlayer : INDEX_NONE;
}

void FRTSUnitOwnerSpawning::MatchSoldierToSquadOwner(ASquadUnit* Soldier, const uint8 SquadOwner)
{
	if (FRTSPlayers::HasMatchRoles() && not FRTSMatchSlots::ValidOwner(SquadOwner))
	{
		return;
	}
	URTSComponent* SoldierRTS = IsValid(Soldier) ? Soldier->FindComponentByClass<URTSComponent>() : nullptr;
	if (SoldierRTS == nullptr || SoldierRTS->GetOwningPlayer() == SquadOwner)
	{
		return;
	}
	SoldierRTS->SetOwningPlayerRuntime(SquadOwner);
	FRTS_CollisionSetup::SetupInfantryCapsuleCollision(Soldier->GetCapsuleComponent(), SquadOwner);
	TArray<AActor*> Attached;
	Soldier->GetAttachedActors(Attached, true, true);
	for (AActor* Child : Attached)
	{
		if (AInfantryWeaponMaster* Weapon = Cast<AInfantryWeaponMaster>(Child))
		{
			Weapon->SetOwningPlayer(SquadOwner);
		}
	}
	if (AInfantryWeaponMaster* Weapon = Soldier->GetInfantryWeapon())
	{
		Weapon->SetOwningPlayer(SquadOwner);
	}
}
