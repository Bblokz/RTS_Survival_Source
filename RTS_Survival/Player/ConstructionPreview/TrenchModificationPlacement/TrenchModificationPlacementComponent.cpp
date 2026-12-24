// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TrenchModificationPlacementComponent.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/ConstructionPreview/CPPConstructionPreview.h"
#include "RTS_Survival/Player/ConstructionPreview/PlacementPanel/W_PlacementPanel.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/Player/PlayerError/PlayerError.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

UTrenchModificationPlacementComponent::UTrenchModificationPlacementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bTickEvenWhenPaused = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UTrenchModificationPlacementComponent::StartPlacement(
	UTrainerComponent* Trainer,
	const EBuildingExpansionType Type,
	const TMap<ERTSResourceType, int32>& Cost)
{
	CancelPlacement();
	if (TrenchModifications::FindDefinition(Type) == nullptr)
	{
		RTSFunctionLibrary::ReportError("Not a trench position type: " + Global_GetBxpTypeEnumAsString(Type) +
			"\n See UTrenchModificationPlacementComponent::StartPlacement");
		return;
	}
	M_Trainer = Trainer;
	M_Type = Type;
	M_Cost = Cost;
	bM_IsPlacing = true;
	SetComponentTickEnabled(true);
	// Shown at once, not only from the next tick.
	UpdatePreview();
	UpdatePlacementPanel(0.0f);
}

bool UTrenchModificationPlacementComponent::OnPrimaryClick(const FVector& ClickedLocation)
{
	ACPPController* PlayerController = GetPlayerController();
	if (not GetIsPlacing() || not IsValid(PlayerController))
	{
		return true;
	}
	// What the ghost shows is what the click sets: the spot is picked again from the cursor, not from the click.
	UpdatePreview();
	ARTSFieldTrench* Trench = M_Target.Trench.Get();
	if (not IsValid(Trench) || not M_Target.GetCanBeSet())
	{
		PlayerController->DisplayErrorMessage(EPlayerError::Error_CannotBuildHere);
		return false;
	}
	if (FRTSPlayers::HasMatchRoles())
	{
		FRTSPlayerCommand Intent;
		Intent.Type = ERTSPlayerCommandType::SetTrenchModification;
		Intent.Target.Actor = Trench;
		Intent.PieceIndex = M_Target.PieceIndex;
		Intent.CustomType = int32(M_Type);
		Intent.Location = M_Target.Slot.OperatorSocketLocation;
		FRTSPlayerCommandResult Pending;
		FRTSPlayerCommandRouter::Submit(*PlayerController, Intent, Pending);
		return false;
	}
	const UPlayerResourceManager* ResourceManager = PlayerController->GetPlayerResourceManager();
	if (not IsValid(ResourceManager))
	{
		return false;
	}
	const EPlayerError PaymentError = ResourceManager->GetCanPayForCost(M_Cost);
	if (PaymentError != EPlayerError::Error_None)
	{
		PlayerController->DisplayErrorMessage(PaymentError);
		return false;
	}
	ARTSTrenchModification* Position = SetAndPayForPosition(*Trench);
	if (not IsValid(Position))
	{
		PlayerController->DisplayErrorMessage(EPlayerError::Error_CannotBuildHere);
		return false;
	}
	M_LastPlaced = Position;
	CancelPlacement();
	return true;
}

void UTrenchModificationPlacementComponent::CancelPlacement()
{
	M_WeaponRangeRing.Hide(*this);
	if (IsValid(M_Preview))
	{
		M_Preview->Destroy();
	}
	M_Preview = nullptr;
	ResetPlacement();
}

void UTrenchModificationPlacementComponent::TickComponent(
	const float DeltaTime,
	const ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (not GetIsPlacing())
	{
		SetComponentTickEnabled(false);
		return;
	}
	const UTrainerComponent* Trainer = M_Trainer.Get();
	if (not IsValid(Trainer) || not Trainer->GetIsAbleToTrain())
	{
		// The HQ died or packed up while the player was picking a trench piece.
		if (ACPPController* PlayerController = GetPlayerController())
		{
			PlayerController->StopTrenchModificationPlacement();
		}
		else
		{
			CancelPlacement();
		}
		return;
	}
	UpdatePreview();
	UpdatePlacementPanel(DeltaTime);
}

ACPPController* UTrenchModificationPlacementComponent::GetPlayerController() const
{
	return Cast<ACPPController>(GetOwner());
}

bool UTrenchModificationPlacementComponent::TryGetCursorGround(FVector& OutGround) const
{
#if RTS_WITH_MAP_TESTS
	if (M_MapTestCursorOverride.IsSet())
	{
		OutGround = M_MapTestCursorOverride.GetValue();
		return true;
	}
#endif
	const ACPPController* PlayerController = GetPlayerController();
	if (not IsValid(PlayerController))
	{
		return false;
	}
	bool bIsValidCursor = false;
	OutGround = PlayerController->GetCursorWorldPosition(DeveloperSettings::UIUX::SightDistanceMouse, bIsValidCursor);
	return bIsValidCursor;
}

FTrenchModificationPlacementTarget UTrenchModificationPlacementComponent::FindTarget(const FVector& Location) const
{
	FTrenchModificationPlacementTarget Target;
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return Target;
	}
	float NearestDistance = SnapRadius;
	for (TActorIterator<ARTSFieldTrench> TrenchIterator(World); TrenchIterator; ++TrenchIterator)
	{
		const ARTSFieldTrench* Trench = *TrenchIterator;
		int32 PieceIndex = INDEX_NONE;
		FTrenchModificationSlot Slot;
		const float SlotDistance = Trench->FindNearestModificationSlot(Location, NearestDistance, PieceIndex, Slot);
		const bool bIsNearer = SlotDistance >= 0.0f && SlotDistance <= NearestDistance;
		if (not bIsNearer)
		{
			continue;
		}
		NearestDistance = SlotDistance;
		Target.Trench = const_cast<ARTSFieldTrench*>(Trench);
		Target.PieceIndex = PieceIndex;
		Target.Slot = Slot;
		Target.Refusal = Trench->GetModificationRefusalAtSlot(PieceIndex, FRTSPlayerStates::GetLocalPlayer(this), Slot);
	}
	return Target;
}

bool UTrenchModificationPlacementComponent::EnsurePreview(const FTrenchModificationSlot& Slot)
{
	if (IsValid(M_Preview))
	{
		return true;
	}
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// A new ghost gets a ring of its own.
	M_WeaponRangeRing.Hide(*this);
	M_Preview = World->SpawnActor<ARTSTrenchModification>(
		ARTSTrenchModification::StaticClass(), FTransform(Slot.PivotLocation), SpawnParameters);
	if (not IsValid(M_Preview))
	{
		return false;
	}
	constexpr bool bIsPreview = true;
	M_Preview->InitTrenchModification(M_Type, FRTSPlayerStates::GetLocalPlayer(this), Slot, bIsPreview);
	return true;
}

void UTrenchModificationPlacementComponent::UpdatePreview()
{
	FVector CursorGround = FVector::ZeroVector;
	if (not TryGetCursorGround(CursorGround))
	{
		return;
	}
	M_Target = FindTarget(CursorGround);
	FTrenchModificationSlot ShownSlot = M_Target.Slot;
	if (not M_Target.GetIsOnTrench())
	{
		// No trench near the cursor: the ghost follows the cursor, red.
		ShownSlot.OperatorSocketLocation = CursorGround;
		ShownSlot.PivotLocation = CursorGround;
	}
	if (not EnsurePreview(ShownSlot))
	{
		return;
	}
	M_Preview->MoveToSlot(ShownSlot);
	M_Preview->SetPreviewIsValid(M_Target.GetCanBeSet());
	EnsureWeaponRangeRing();
}

void UTrenchModificationPlacementComponent::EnsureWeaponRangeRing()
{
	// Unlike an expansion's preview the ghost carries the real gun, so its weapons tell their range themselves.
	ACPPTurretsMaster* Gun = IsValid(M_Preview) ? M_Preview->GetGun() : nullptr;
	if (not IsValid(Gun) || M_WeaponRangeRing.GetWeaponRange().GetHasWeapon())
	{
		return;
	}
	FLongestWeaponRange GunRange;
	BxpWeaponRange::AddWeaponsOfTurret(*Gun, GunRange);
	// The soldier walks around the post with his gun, so every position covers the full circle, also the mortar whose
	// turret has a yaw limit from its half-track.
	GunRange.TurretYawLimit = 0.0f;
	M_WeaponRangeRing.Show(*M_Preview, GunRange);
}

void UTrenchModificationPlacementComponent::ResetPlacement()
{
	M_Trainer.Reset();
	M_Cost.Reset();
	M_Target = FTrenchModificationPlacementTarget();
	M_Type = EBuildingExpansionType::BXT_Invalid;
	bM_IsPlacing = false;
	SetComponentTickEnabled(false);
	HidePlacementPanel();
}

ARTSTrenchModification* UTrenchModificationPlacementComponent::SetAndPayForPosition(ARTSFieldTrench& Trench)
{
	ACPPController* PlayerController = GetPlayerController();
	UPlayerResourceManager* ResourceManager = IsValid(PlayerController)
		                                          ? PlayerController->GetPlayerResourceManager()
		                                          : nullptr;
	if (not IsValid(ResourceManager))
	{
		return nullptr;
	}
	// The command sets the position, takes the price (checked right before) and remembers it on the position; it
	// takes the position off again when the price cannot be taken after all.
	FRTSPlayerCommand SetPositionCommand;
	SetPositionCommand.Type = ERTSPlayerCommandType::SetTrenchModification;
	SetPositionCommand.Target.Actor = &Trench;
	SetPositionCommand.PieceIndex = M_Target.PieceIndex;
	SetPositionCommand.CustomType = static_cast<int32>(M_Type);
	SetPositionCommand.Location = M_Target.Slot.OperatorSocketLocation;
	SetPositionCommand.ResourceCosts = M_Cost;
	SetPositionCommand.SubObject.Owner.Actor = PlayerController;
	SetPositionCommand.SubObject.LocalObjectPointer = ResourceManager;
	FRTSPlayerCommandResult SetPositionResult;
	FRTSPlayerCommandRouter::Submit(*PlayerController, SetPositionCommand, SetPositionResult);
	constexpr bool bEvenIfPendingKill = true;
	return Cast<ARTSTrenchModification>(SetPositionResult.SpawnedActor.Get(bEvenIfPendingKill));
}

UW_PlacementPanel* UTrenchModificationPlacementComponent::GetPlacementPanel() const
{
	const ACPPController* PlayerController = GetPlayerController();
	const ACPPConstructionPreview* ConstructionPreview = IsValid(PlayerController)
		                                                     ? PlayerController->CPPConstructionPreviewRef
		                                                     : nullptr;
	return IsValid(ConstructionPreview) ? ConstructionPreview->GetPlacementPanel() : nullptr;
}

void UTrenchModificationPlacementComponent::UpdatePlacementPanel(const float DeltaTime) const
{
	UW_PlacementPanel* PlacementPanel = GetPlacementPanel();
	if (not IsValid(PlacementPanel) || not GetIsPlacing())
	{
		return;
	}
	PlacementPanel->ShowPanel();
	PlacementPanel->SetContent(MakePlacementPanelContent());
	// Docked beside the ghost, never over the trench piece being picked.
	constexpr bool bIncludeNonColliding = true;
	PlacementPanel->UpdateDocking(IsValid(M_Preview)
		                              ? M_Preview->GetComponentsBoundingBox(bIncludeNonColliding)
		                              : FBox(ForceInit), DeltaTime);
}

FPlacementPanelContent UTrenchModificationPlacementComponent::MakePlacementPanelContent() const
{
	FPlacementPanelContent Content;
	Content.Title = FText::FromString(TEXT("SET ") + Global_GetBxpDisplayString(M_Type).ToUpper());
	if (M_Target.GetCanBeSet())
	{
		Content.Status = EPlacementPanelStatus::Ready;
		Content.StatusText = NSLOCTEXT("PlacementPanel", "TrenchPositionReady", "Click to set it here");
	}
	else
	{
		Content.Status = EPlacementPanelStatus::Blocked;
		Content.StatusText = TrenchModifications::GetRefusalText(M_Target.Refusal);
	}
	if (not M_Cost.IsEmpty())
	{
		Content.Stats.Add({NSLOCTEXT("PlacementPanel", "TrenchPositionCostLabel", "Cost"), MakeCostText(), false});
	}
	Content.Stats.Add({
		NSLOCTEXT("PlacementPanel", "TrenchPositionCrewLabel", "Crew"),
		NSLOCTEXT("PlacementPanel", "TrenchPositionCrew", "Soldier behind it"),
		false
	});
	Content.Stats.Add({
		NSLOCTEXT("PlacementPanel", "TrenchPositionFacingLabel", "Facing"),
		NSLOCTEXT("PlacementPanel", "TrenchPositionFacing", "Your cursor's side"),
		false
	});
	Content.KeyHints.Add({{NSLOCTEXT("PlacementPanel", "PrimaryKey", "LMB")},
		NSLOCTEXT("PlacementPanel", "TrenchPositionSetAction", "Set")});
	Content.KeyHints.Add({{NSLOCTEXT("PlacementPanel", "SecondaryKey", "RMB")},
		NSLOCTEXT("PlacementPanel", "CancelAction", "Cancel")});
	return Content;
}

FText UTrenchModificationPlacementComponent::MakeCostText() const
{
	TArray<FString> CostParts;
	for (const TPair<ERTSResourceType, int32>& Cost : M_Cost)
	{
		CostParts.Add(FString::Printf(TEXT("%d %s"), Cost.Value, *Global_GetResourceTypeDisplayString(Cost.Key)));
	}
	return FText::FromString(FString::Join(CostParts, TEXT(", ")));
}

void UTrenchModificationPlacementComponent::HidePlacementPanel() const
{
	if (UW_PlacementPanel* PlacementPanel = GetPlacementPanel())
	{
		PlacementPanel->HidePanel();
	}
}
