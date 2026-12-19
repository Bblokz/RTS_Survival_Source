#include "ApartmentDestructibleActor.h"
#include "RTS_Survival/Game/Net/Garrison/RTSGarrison.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GameUI/RTSPlayerOneUI.h"
#include "RTS_Survival/Environment/Net/RTSWorldEvent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ApartmentDestruction/ApartmentFootprintNavModifier.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ApartmentDestruction/ApartmentGarrisonSelectable.h"
#include "Components/BoxComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "GeometryCollection/GeometryCollection.h"
#include "GeometryCollection/GeometryCollectionAlgo.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "GeometryCollection/GeometryCollectionObject.h"
#include "NavAreas/NavArea_Null.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorldSubsystem.h"
#include "RTS_Survival/Navigation/RTSNavAgents/IRTSNavAgent/IRTSNavAgent.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "TimerManager.h"
void AApartmentDestructibleActor::OnSoldierCoverSocketChanged(ASquadUnit* SquadUnit, const bool bIsOnSocket)
{
	if (not IsValid(SquadUnit))
	{
		return;
	}
	const URTSComponent* SoldierRTSComponent = SquadUnit->GetRTSComponent();
	// A hostile occupant blocks admission too. Only human seats get a selection proxy.
	const bool bMatch = FRTSPlayers::HasMatchRoles();
	if (not IsValid(SoldierRTSComponent) || (not bMatch && SoldierRTSComponent->GetOwningPlayer() != RTSPlayers::HumanPlayer))
	{
		return;
	}
	if (bMatch && not (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsConnectedClient(GetWorld())))
	{
		FRTSGarrison::Publish(*this, *SquadUnit, bIsOnSocket);
	}
	if (bIsOnSocket)
	{
		M_Garrison.M_Soldiers.AddUnique(SquadUnit);
	}
	else
	{
		M_Garrison.M_Soldiers.Remove(SquadUnit);
	}
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	if (not World->GetTimerManager().IsTimerActive(M_Garrison.M_UpdateSelectableTimerHandle))
	{
		M_Garrison.M_UpdateSelectableTimerHandle = World->GetTimerManager().SetTimerForNextTick(
			FTimerDelegate::CreateUObject(this, &AApartmentDestructibleActor::UpdateGarrisonSelectable));
	}
}

AActor* AApartmentDestructibleActor::GetSelectionProxyActor() const
{
	if (FRTSPlayers::HasMatchRoles() && not FRTSPlayerStates::CanLocalControl(
		this, FRTSPlayers::GetOwningPlayerOfActor(M_Garrison.M_Selectable)))
	{
		return nullptr;
	}
	return M_Garrison.M_Selectable;
}

int32 AApartmentDestructibleActor::GetGarrisonedSoldierCount() const
{
	int32 SoldierCount = 0;
	for (const TWeakObjectPtr<ASquadUnit>& Soldier : M_Garrison.M_Soldiers)
	{
		SoldierCount += Soldier.IsValid() ? 1 : 0;
	}
	return SoldierCount;
}

uint8 AApartmentDestructibleActor::ResolveGarrisonOwner() const
{
	if (not FRTSPlayers::HasMatchRoles())
	{
		return M_Garrison.M_Soldiers.IsEmpty() ? RTSPlayers::NeutralOwner : RTSPlayers::HumanPlayer;
	}
	uint8 Occupants = 0;
	for (const TWeakObjectPtr<ASquadUnit>& Soldier : M_Garrison.M_Soldiers)
	{
		const int32 SoldierOwner = FRTSPlayers::GetOwningPlayerOfActor(Soldier.Get());
		if (FRTSPlayers::IsHumanPlayer(SoldierOwner))
		{
			Occupants |= FRTSPlayers::GetPlayerBit(SoldierOwner);
		}
	}
	return RTSPlayerOneUI::GarrisonOwner(Occupants, FRTSPlayerStates::GetLocalPlayer(this));
}

void AApartmentDestructibleActor::UpdateGarrisonSelectable()
{
	M_Garrison.M_Soldiers.RemoveAll([](const TWeakObjectPtr<ASquadUnit>& Soldier)
	{
		return not Soldier.IsValid();
	});
	const uint8 Player = ResolveGarrisonOwner();
	AApartmentGarrisonSelectable* const Existing = M_Garrison.M_Selectable;
	if (IsValid(Existing))
	{
		if (Player != RTSPlayers::NeutralOwner && (not FRTSPlayers::HasMatchRoles()
			|| FRTSPlayers::GetOwningPlayerOfActor(Existing) == Player))
		{
			return;
		}
		// Destroying it also takes it out of the player's selection.
		Existing->Destroy();
		M_Garrison.M_Selectable = nullptr;
	}
	if (Player != RTSPlayers::NeutralOwner)
	{
		SpawnGarrisonSelectable(Player);
	}
}

void AApartmentDestructibleActor::SpawnGarrisonSelectable(const uint8 Player)
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || not GetIsValidCrushSensor())
	{
		return;
	}
	// The crush sensor spans the footprint; the selectable sits on the ground in its middle.
	FVector SelectableLocation = M_CrushSensor->GetComponentLocation();
	SelectableLocation.Z = GetActorLocation().Z;
	const FTransform SpawnTransform(GetActorRotation(), SelectableLocation);
	AApartmentGarrisonSelectable* Selectable = World->SpawnActorDeferred<AApartmentGarrisonSelectable>(
		AApartmentGarrisonSelectable::StaticClass(), SpawnTransform, this, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not IsValid(Selectable))
	{
		RTSFunctionLibrary::ReportError("Could not spawn the garrison selectable of apartment " + GetName());
		return;
	}
	Selectable->InitGarrison(this, M_CrushSensor->GetUnscaledBoxExtent(), Player);
	Selectable->FinishSpawning(SpawnTransform);
	M_Garrison.M_Selectable = Selectable;
}

void AApartmentDestructibleActor::GatherGarrisonedSquads(TArray<ASquadController*>& OutSquads) const
{
	const bool bMatch = FRTSPlayers::HasMatchRoles();
	const int32 Player = bMatch ? FRTSPlayers::GetOwningPlayerOfActor(M_Garrison.M_Selectable) : RTSPlayers::HumanPlayer;
	if (bMatch && not FRTSPlayers::IsHumanPlayer(Player))
	{
		return;
	}
	for (const TWeakObjectPtr<ASquadUnit>& Soldier : M_Garrison.M_Soldiers)
	{
		if (not Soldier.IsValid())
		{
			continue;
		}
		ASquadController* Squad = Soldier->GetSquadControllerChecked();
		if (bMatch && FRTSPlayers::GetOwningPlayerOfActor(Squad) != Player)
		{
			continue;
		}
		if (IsValid(Squad))
		{
			OutSquads.AddUnique(Squad);
		}
	}
}

FVector AApartmentDestructibleActor::GetGarrisonExitLocation(const int32 SquadIndex) const
{
	const float DistanceFromDoor = GarrisonSettings.ExitGatherDistance + GarrisonSettings.ExitSquadSpacing * SquadIndex;
	if (not GarrisonSettings.ExitLocalTransform.Equals(FTransform::Identity))
	{
		const FTransform DoorWorld = GarrisonSettings.ExitLocalTransform * GetActorTransform();
		return DoorWorld.GetLocation() + DoorWorld.GetRotation().GetForwardVector().GetSafeNormal2D() * DistanceFromDoor;
	}
	// No door set: out of the front of the footprint.
	if (not GetIsValidCrushSensor())
	{
		return GetActorLocation();
	}
	const FVector FrontDirection = -GetActorRightVector();
	FVector FootprintCentre = M_CrushSensor->GetComponentLocation();
	FootprintCentre.Z = GetActorLocation().Z;
	return FootprintCentre + FrontDirection * (M_CrushSensor->GetUnscaledBoxExtent().Y + DistanceFromDoor);
}

void AApartmentDestructibleActor::EvacuateGarrison()
{
	if (FRTSPlayers::HasMatchRoles())
	{
		return; // Match requests are resolved from the occupants at the host order boundary.
	}
	// The orders below take soldiers off their sockets, which edits the list of who is inside.
	TArray<ASquadController*> Squads;
	GatherGarrisonedSquads(Squads);
	for (int32 SquadIndex = 0; SquadIndex < Squads.Num(); ++SquadIndex)
	{
		const FVector ExitLocation = GetGarrisonExitLocation(SquadIndex);
		const FRotator FacingAwayFromBuilding = (ExitLocation - GetActorLocation()).GetSafeNormal2D().Rotation();
		Squads[SquadIndex]->MoveToLocation(ExitLocation, true, FacingAwayFromBuilding);
	}
}
